/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - Address-space isolation verification (Build 022)
 *
 *  阶段 A1 的最小可验证切片：不新增映射能力，只把「每个进程拥有
 *  独立页表」这件事变成可以当场跑、当场看的证据。
 *
 *  三条证据链：
 *    1. 结构证据 —— 两个进程的 CR3、PDE0 页表、私有页物理页互不相同。
 *    2. 漫游证据 —— 同一个虚拟地址 PROC_PRIVATE_VADDR 在两个地址空间里
 *       经页表漫游落到不同物理页；在内核地址空间里它是 identity。
 *    3. 行为证据 —— 切换 CR3 后向该 VA 写入标记，另一个地址空间同址
 *       读到的字节不受影响；随即复原，不留副作用。
 *
 *  对照项：共享页 USER_SHM_VADDR 在两个地址空间里指向同一物理页，
 *  用来证明「不同」是设计选择而不是页表写坏的巧合。
 * ============================================================ */
#include "isolation.h"
#include "process.h"

#define ISO_VA_MASK       0xFFFFF000u
#define ISO_4M_MASK       0xFFC00000u

/* 页内探测偏移：用户程序只用页首 0..15 字节（初始数据）与 4/8 字节
 * （后台计数器），0xE00 落在同一页的空闲尾部。 */
#define ISO_PROBE_OFFSET  0xE00u

/* 写隔离标记：高位借 Build 号（0220），便于在截图上认出是谁写的。 */
#define ISO_MARKER        0x0220C0DEu

static unsigned int iso_read_cr3(void)
{
    unsigned int v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v));
    return v;
}

static void iso_write_cr3(unsigned int v)
{
    __asm__ volatile ("mov %0, %%cr3" :: "r"(v) : "memory");
}

/* 页表漫游。pd_phys 是页目录物理地址；内核运行在 identity 映射下，
 * 物理地址可以直接当指针用。返回 0 表示该虚拟地址未映射。 */
static unsigned int iso_walk(unsigned int pd_phys, unsigned int va)
{
    unsigned int pde, pte;
    const unsigned int *pd;
    const unsigned int *pt;

    if (!pd_phys) return 0;
    pd = (const unsigned int *)(unsigned long)pd_phys;
    pde = pd[va >> 22];
    if (!(pde & 1u)) return 0;
    /* 4MB 大页（PSE）：本仓库只在帧缓冲 aperture 上用，这里顺手支持。 */
    if (pde & 0x80u) return (pde & ISO_4M_MASK) | (va & 0x3FFFFFu);
    pt = (const unsigned int *)(unsigned long)(pde & ISO_VA_MASK);
    pte = pt[(va >> 12) & 0x3FFu];
    if (!(pte & 1u)) return 0;
    return (pte & ISO_VA_MASK) | (va & 0xFFFu);
}

static void iso_mark(struct iso_report *r, int bit, int ok)
{
    r->checks++;
    if (!ok) {
        r->failures++;
        r->fail_mask |= (1u << bit);
    }
}

int isolation_probe(struct iso_report *r)
{
    struct space_info si0, si1;
    struct space_info *si[2];
    unsigned int saved_flags, home, before0, backup1, wrote, after0, restored;
    volatile unsigned int *probe;
    unsigned char *raw;
    unsigned int i;

    if (!r) return -1;

    raw = (unsigned char *)r;
    for (i = 0; i < sizeof(*r); i++) raw[i] = 0;

    /* Build 023 防护：本探针的前提是**两个槽位都在跑**。
     * `exitbg` 把 proc2 回收后，它的 pd/pt 已按 ADR-0004 的 D2 顺序清零；
     * 此时若照旧往下走，第 7/8 步会 `iso_write_cr3(r->cr3[1])` 切进一个
     * 全 0 的页目录 —— 内核代码页当场不可访问，ring0 取指即 #PF。
     * 所以先确认状态，不在就判定探针不可用，让上层打提示。
     * （对照：process_space_info 只读字段，不检查 state，不足以防住这一点。） */
    {
        struct proc_info pi;
        if (process_info(0, &pi) != 0 || pi.state != PS_ALIVE) return -1;
        if (process_info(1, &pi) != 0 || pi.state != PS_ALIVE) return -1;
    }

    if (process_space_info(0, &si0) != 0) return -1;
    if (process_space_info(1, &si1) != 0) return -1;
    si[0] = &si0;
    si[1] = &si1;

    r->kernel_cr3 = process_kernel_cr3();
    r->priv_va    = si0.private_vaddr;
    r->shm_va     = si0.shared_vaddr;
    {
        char *shm = process_shm_page();
        r->shm_phys = shm ? (unsigned int)(unsigned long)shm : 0;
    }

    for (i = 0; i < 2; i++) {
        r->cr3[i]      = si[i]->cr3;
        r->pt0[i]      = si[i]->pt0;
        r->priv_pa[i]  = si[i]->private_phys;
        r->priv_pte[i] = si[i]->private_pte;
        r->shm_pa[i]   = si[i]->shared_phys;
        r->walk_pa[i]  = iso_walk(si[i]->cr3, r->priv_va);
    }
    r->kern_walk_pa = iso_walk(r->kernel_cr3, r->priv_va);

    /* 1. 两个进程的 CR3 必须是不同的页目录物理页。 */
    iso_mark(r, 0, r->cr3[0] != 0 && r->cr3[1] != 0 && r->cr3[0] != r->cr3[1]);

    /* 2. PDE0 指向的页表也必须各有一张。 */
    iso_mark(r, 1, r->pt0[0] != 0 && r->pt0[1] != 0 && r->pt0[0] != r->pt0[1]);

    /* 3. 私有页落在不同的物理页上。 */
    iso_mark(r, 2, r->priv_pa[0] != 0 && r->priv_pa[1] != 0 &&
                  r->priv_pa[0] != r->priv_pa[1]);

    /* 4. 漫游结果 == 页表记录的物理页，且该 PTE 是 ring3 可读写（0x07）。 */
    iso_mark(r, 3, r->walk_pa[0] == r->priv_pa[0] &&
                  r->walk_pa[1] == r->priv_pa[1] &&
                  (r->priv_pte[0] & 0x07u) == 0x07u &&
                  (r->priv_pte[1] & 0x07u) == 0x07u);

    /* 5. 同一 VA 在内核地址空间里仍是 identity 映射 —— 说明用户侧那个
     *    0x60000 确实被换成了自己的物理页，而不是内核映射漏进来的。 */
    iso_mark(r, 4, r->kernel_cr3 != 0 && r->kern_walk_pa == r->priv_va);

    /* 6. 对照项：共享页在两个地址空间指向同一个物理页。 */
    iso_mark(r, 5, r->shm_phys != 0 &&
                  r->shm_pa[0] == r->shm_phys && r->shm_pa[1] == r->shm_phys);

    /* 7/8. 跨地址空间写测试。
     *      int 0x80 门已清 IF；这里再显式关中断，避免 PIT 抢占在两次
     *      CR3 写入之间插进第三个地址空间。结束时无条件恢复原 CR3 与 IF。 */
    __asm__ volatile ("pushf; pop %0" : "=r"(saved_flags));
    __asm__ volatile ("cli" ::: "memory");
    home = iso_read_cr3();
    probe = (volatile unsigned int *)(unsigned long)(r->priv_va + ISO_PROBE_OFFSET);

    if (r->cr3[0] && r->cr3[1]) {
        iso_write_cr3(r->cr3[0]);
        before0 = *probe;

        iso_write_cr3(r->cr3[1]);
        backup1 = *probe;
        *probe  = ISO_MARKER;
        wrote   = *probe;

        iso_write_cr3(r->cr3[0]);
        after0 = *probe;

        iso_write_cr3(r->cr3[1]);
        *probe   = backup1;              /* 复原 proc1 侧原值 */
        restored = *probe;

        iso_write_cr3(home);

        r->probe_before0  = before0;
        r->probe_after0   = after0;
        r->probe_backup1  = backup1;
        r->probe_marker   = wrote;
        r->probe_restored = restored;

        /* 7. 写进当前空间后立刻能读回标记。 */
        iso_mark(r, 6, wrote == ISO_MARKER);
        /* 8. 另一个空间同址不受影响，且被改动的那一侧已复原。 */
        iso_mark(r, 7, after0 == before0 && restored == backup1);
    } else {
        iso_mark(r, 6, 0);
        iso_mark(r, 7, 0);
        iso_write_cr3(home);
    }

    __asm__ volatile ("push %0; popf" :: "r"(saved_flags) : "memory", "cc");
    return 0;
}

int isolation_selftest(void)
{
    struct iso_report r;
    if (isolation_probe(&r) != 0) return 0;
    return r.failures == 0;
}