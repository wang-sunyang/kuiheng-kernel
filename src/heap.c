/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - Kernel heap (kmalloc / kfree)
 *  Build 004
 *
 *  Simple first-fit allocator built on top of PMM pages.
 *  Each block has an 8-byte header:
 *    [ size : 4 bytes ][ flags: 4 bytes ]  then payload.
 *  flag bit 0 = used. Adjacent free blocks are coalesced on free.
 * ============================================================ */
#include "heap.h"
#include "pmm.h"

struct block_header {
    unsigned int size;      /* payload size in bytes */
    unsigned int flags;     /* bit 0 = allocated */
};
#define BLOCK_USED    0x1
#define HEADER_SIZE   sizeof(struct block_header)
#define ALIGN4(x)     (((x) + 3) & ~3u)

static unsigned int heap_used   = 0;
static unsigned int heap_total  = 0;

/* The block table tracks every heap block (one entry per split/grown block).
 * Fixed-size table keeps the allocator simple and predictable. */
#define MAX_HEAP_PAGES 256
static struct block_header *heap_blocks[MAX_HEAP_PAGES];
static unsigned int heap_block_count = 0;

void heap_init(void)
{
    /* Allocate the first heap page. */
    void *page = pmm_alloc_page();
    if (!page) return;

    struct block_header *h = (struct block_header *)page;
    h->size  = PAGE_SIZE - HEADER_SIZE;
    h->flags = 0;
    heap_blocks[0] = h;
    heap_block_count = 1;
    heap_total = PAGE_SIZE;
    heap_used  = 0;
}

void *kmalloc(unsigned int size)
{
    /* 修复 M2：一次分配最多「一页减去块头」。原来没有上限，size 大到
     * 超过 PAGE_SIZE 时，扩页分支会把 h->size 设成一个比整页还大的值，
     * 之后 free/merge 按这个长度算边界，直接越出该页踩到下一页。
     * 先判上限再 ALIGN4，顺带保证 ALIGN4 不会回绕。 */
    if (size > PAGE_SIZE - HEADER_SIZE) return 0;
    size = ALIGN4(size);
    if (size == 0) size = 4;

    /* First-fit: scan existing blocks for a free one big enough. */
    for (unsigned int i = 0; i < heap_block_count; i++) {
        struct block_header *h = heap_blocks[i];
        if (!(h->flags & BLOCK_USED) && h->size >= size) {
            /* Split if remaining space is large enough for a header + 4 bytes.
             * 修复 M1：分裂要往 heap_blocks[] 里插一项，表满时再插就越界写。
             * 表满就不分裂 —— 整块给出去（浪费一点，但不会写坏内存）。 */
            if (heap_block_count < MAX_HEAP_PAGES &&
                h->size >= size + HEADER_SIZE + 4) {
                struct block_header *rest =
                    (struct block_header *)((char *)h + HEADER_SIZE + size);
                rest->size  = h->size - size - HEADER_SIZE;
                rest->flags = 0;
                /* Insert rest right after h in the table */
                for (unsigned int j = heap_block_count; j > i + 1; j--) {
                    heap_blocks[j] = heap_blocks[j - 1];
                }
                heap_blocks[i + 1] = rest;
                heap_block_count++;
                h->size = size;
            }
            h->flags |= BLOCK_USED;
            heap_used += h->size;
            return (char *)h + HEADER_SIZE;
        }
    }

    /* No fit: grow the heap by a fresh page and allocate from it. */
    void *page = pmm_alloc_page();
    if (!page) return 0;
    if (heap_block_count >= MAX_HEAP_PAGES) { pmm_free_page(page); return 0; }

    struct block_header *h = (struct block_header *)page;
    h->size  = size;
    h->flags = BLOCK_USED;
    heap_blocks[heap_block_count++] = h;
    heap_total += PAGE_SIZE;
    heap_used  += size;

    /* 修复 E2：新页里 size 之后剩下的空间原来直接丢掉（不成块，永远用不上）。
     * 现在只要够一个块头 + 4 字节，并且块表还有空位，就补一个 free 块。 */
    unsigned int slack = PAGE_SIZE - HEADER_SIZE - size;
    if (slack >= HEADER_SIZE + 4 && heap_block_count < MAX_HEAP_PAGES) {
        struct block_header *rest =
            (struct block_header *)((char *)h + HEADER_SIZE + size);
        rest->size  = slack - HEADER_SIZE;
        rest->flags = 0;
        heap_blocks[heap_block_count++] = rest;
    }
    return (char *)h + HEADER_SIZE;
}

void kfree(void *ptr)
{
    if (!ptr) return;
    struct block_header *h =
        (struct block_header *)((char *)ptr - HEADER_SIZE);

    /* 修复 M5-a：先确认这个指针真的是堆里的块。
     * 原来直接 ptr-HEADER_SIZE 当块头用，野指针 / 已归还页上的指针都会
     * 被当成合法块去读 flags、改 size，等于任意地址写。 */
    int owned = 0;
    for (unsigned int i = 0; i < heap_block_count; i++) {
        if (heap_blocks[i] == h) { owned = 1; break; }
    }
    if (!owned) return;

    if (!(h->flags & BLOCK_USED)) return;    /* double free guard */
    h->flags &= ~BLOCK_USED;
    if (heap_used >= h->size) heap_used -= h->size;

    /* 修复 M5-b：原来只做一遍「相邻两块都空就合并」的顺序扫描，
     * 单趟不回溯 —— 释放中间块时要合并三次才连成一片，一趟只并一次，
     * 于是链上残留一堆本可合并的小洞，长期运行后大块分配开始失败。
     * 改成「并一次就重扫」，直到没有可并的相邻块。 */
    int merged = 1;
    while (merged) {
        merged = 0;
        for (unsigned int i = 0; i + 1 < heap_block_count; i++) {
            struct block_header *a = heap_blocks[i];
            struct block_header *b = heap_blocks[i + 1];
            if (!(a->flags & BLOCK_USED) && !(b->flags & BLOCK_USED) &&
                ((char *)a + HEADER_SIZE + a->size == (char *)b)) {
                a->size += HEADER_SIZE + b->size;
                for (unsigned int j = i + 1; j + 1 < heap_block_count; j++) {
                    heap_blocks[j] = heap_blocks[j + 1];
                }
                heap_block_count--;
                merged = 1;
                break;                       /* 表变了，重头再扫 */
            }
        }
    }

    /* If a whole page became free, return it to PMM. */
    for (unsigned int i = 0; i < heap_block_count; i++) {
        struct block_header *h2 = heap_blocks[i];
        if (!(h2->flags & BLOCK_USED) &&
            h2->size == PAGE_SIZE - HEADER_SIZE &&
            ((unsigned long)h2 & (PAGE_SIZE - 1)) == 0) {
            pmm_free_page(h2);
            heap_total -= PAGE_SIZE;
            for (unsigned int j = i; j + 1 < heap_block_count; j++) {
                heap_blocks[j] = heap_blocks[j + 1];
            }
            heap_block_count--;
            break;
        }
    }
}

unsigned int heap_used_bytes(void)  { return heap_used; }
unsigned int heap_total_bytes(void) { return heap_total; }
