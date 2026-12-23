/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - Physical Memory Manager
 *  Build 004
 *
 *  Bitmap-based page frame allocator.
 *  Bit = 1 -> page is used/reserved, bit = 0 -> page is free.
 *  All RAM regions from E820 are initially marked free, then
 *  the kernel image and low 1MB are marked used.
 * ============================================================ */
#include "pmm.h"

/* Kernel end symbol provided by linker.ld (4KB-aligned). */
extern unsigned char _kernel_end[];

/* 内核镜像起始物理地址：与 boot.asm 里 MBR 把内核读到 0x10000、以及
 * linker.ld 的 . = 0x10000 保持一致。抽成常量，pmm_init 与 pmm_free_page
 * 共用同一口径，避免两处各写一个 0x10000 然后漂移。 */
#define KH_KERNEL_PHYS_START 0x10000u

/* Bitmap: one bit per physical page. MAX_PAGES/8 = 4096 bytes = 1 page. */
static unsigned char page_bitmap[MAX_PAGES / 8];
static unsigned int total_pages = 0;
static unsigned int free_pages  = 0;
static unsigned int used_pages  = 0;

/* --- bitmap helpers --- */
static void bitmap_set(unsigned int p)    { page_bitmap[p >> 3] |=  (1u << (p & 7)); }
static void bitmap_clear(unsigned int p)  { page_bitmap[p >> 3] &= ~(1u << (p & 7)); }
static int  bitmap_test(unsigned int p)   { return (page_bitmap[p >> 3] >> (p & 7)) & 1; }

/* Mark one physical address's page as used */
static void mark_used_page(unsigned long long addr)
{
    unsigned int p = (unsigned int)(addr / PAGE_SIZE);
    if (p < MAX_PAGES && !bitmap_test(p)) {
        bitmap_set(p);
        free_pages--;
        used_pages++;
    }
}

void pmm_init(void)
{
    /* Initially mark every page as used (non-RAM included). */
    for (unsigned int i = 0; i < MAX_PAGES / 8; i++) {
        page_bitmap[i] = 0xFF;
    }
    total_pages = 0;
    free_pages  = 0;
    used_pages  = 0;

    /* Walk E820: for each RAM region, mark its pages as free. */
    unsigned short count = E820_COUNT;
    for (unsigned short i = 0; i < count && i < 32; i++) {
        struct e820_entry *e = &E820_BUFFER[i];
        if (e->type != 1) continue;             /* only RAM */

        /* Round base up and end down to page boundaries. */
        unsigned long long base = (e->base + PAGE_SIZE - 1) & ~((unsigned long long)PAGE_SIZE - 1);
        unsigned long long end  = e->base + e->length;

        for (unsigned long long a = base; a + PAGE_SIZE <= end; a += PAGE_SIZE) {
            unsigned int p = (unsigned int)(a / PAGE_SIZE);
            if (p >= MAX_PAGES) break;
            if (bitmap_test(p)) {                /* was used/non-existent -> now free */
                bitmap_clear(p);
                free_pages++;
                if (used_pages) used_pages--;
            }
            total_pages++;
        }
    }

    /* Reserve the low 1 MB (BIOS, bootloader, real-mode IVT, etc.).
     * Mark pages 0..255 as used regardless of their E820 type. */
    for (unsigned int p = 0; p < 256 && p < MAX_PAGES; p++) {
        if (!bitmap_test(p)) {
            bitmap_set(p);
            free_pages--;
            used_pages++;
        }
    }

    /* Reserve the kernel image: KH_KERNEL_PHYS_START up to _kernel_end. */
    unsigned long long kstart = KH_KERNEL_PHYS_START;
    unsigned long long kend   = (unsigned long long)(unsigned long)_kernel_end;
    for (unsigned long long a = kstart; a < kend; a += PAGE_SIZE) {
        mark_used_page(a);
    }

    /* Reserve the page bitmap itself (it lives inside the kernel .bss,
     * already covered above, but be explicit for safety). */
}

void *pmm_alloc_page(void)
{
    /* Find the first free page (skip page 0 to avoid NULL ambiguity). */
    for (unsigned int p = 1; p < MAX_PAGES; p++) {
        if (!bitmap_test(p)) {
            bitmap_set(p);
            free_pages--;
            used_pages++;
            return (void *)(unsigned long)(p * PAGE_SIZE);
        }
    }
    return 0;   /* out of memory */
}

void pmm_free_page(void *addr)
{
    unsigned long a = (unsigned long)addr;

    /* 修复 M3：原来 a/PAGE_SIZE 直接取整 —— 非页对齐地址会被算到"所在页"
     * 上然后静默释放掉一整页别人的内存（kfree 传进来的可是块指针，虽然
     * 现在已有归属校验，但接口本身不该这么脆）。非对齐一律拒绝。 */
    if (a & (PAGE_SIZE - 1)) return;

    unsigned int p = (unsigned int)(a / PAGE_SIZE);
    if (p == 0 || p >= MAX_PAGES) return;

    /* 保留区不许归还：低 1MB（实模式 IVT/BDA、MBR 及引导加载器）和
     * 内核镜像本体（0x10000 起，到 _kernel_end）。这些页一旦被 pmm
     * 判成 free，下一次 pmm_alloc_page 就会把它交给堆/进程，踩内核。 */
    if (p < 256) return;
    {
        unsigned int ks = (unsigned int)((unsigned long)KH_KERNEL_PHYS_START / PAGE_SIZE);
        unsigned int ke = (unsigned int)((unsigned long)_kernel_end / PAGE_SIZE);
        if (p >= ks && p <= ke) return;
    }

    if (bitmap_test(p)) {
        bitmap_clear(p);
        free_pages++;
        used_pages--;
    }
}

unsigned int pmm_total_pages(void) { return total_pages; }
unsigned int pmm_free_pages(void)  { return free_pages; }
unsigned int pmm_used_pages(void)  { return used_pages; }
