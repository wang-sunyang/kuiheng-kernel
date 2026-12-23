/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - Address-space isolation verification (Build 022)
 *
 *  这一层只做「验证」，不改任何映射策略：读每个进程的页目录 /
 *  页表，按页表漫游算出同一虚拟地址在各地址空间里的物理落点，
 *  再用「切换 CR3 后读写」给出硬件级别的隔离证据。
 * ============================================================ */
#ifndef KH_ISOLATION_H
#define KH_ISOLATION_H

/* 一次探针的完整结果。全部字段只读，调用方只负责显示。 */
struct iso_report {
    unsigned int kernel_cr3;      /* 内核页目录物理地址 */
    unsigned int cr3[2];          /* 每个进程的页目录物理地址（CR3 值） */
    unsigned int pt0[2];          /* 每个进程 PDE0 指向的页表物理地址 */
    unsigned int priv_va;         /* 私有页虚拟地址（PROC_PRIVATE_VADDR） */
    unsigned int priv_pa[2];      /* 私有页在各地址空间里的物理页 */
    unsigned int priv_pte[2];     /* 私有页 PTE 原始值（含权限位） */
    unsigned int walk_pa[2];      /* 按页表漫游算出的物理落点 */
    unsigned int kern_walk_pa;    /* 内核地址空间下同一 VA 的物理落点 */
    unsigned int shm_va;          /* 共享页虚拟地址（USER_SHM_VADDR） */
    unsigned int shm_phys;        /* 共享页物理页（内核视角） */
    unsigned int shm_pa[2];       /* 共享页在各地址空间里的物理落点 */
    unsigned int probe_before0;   /* 跨空间写测试：proc0 侧原值 */
    unsigned int probe_after0;    /* 跨空间写测试：proc1 写后 proc0 侧的值 */
    unsigned int probe_backup1;   /* 跨空间写测试：proc1 侧原值 */
    unsigned int probe_marker;    /* 跨空间写测试：proc1 侧写入后的回读值 */
    unsigned int probe_restored;  /* 跨空间写测试：复原后的回读值 */
    int checks;                   /* 检查项总数 */
    int failures;                 /* 未通过项数 */
    unsigned int fail_mask;       /* 未通过项的位图（bit0..bit7） */
};

/* 跑一遍隔离探针并填充 *out。返回 0 成功，-1 参数/取信息失败。
 * 副作用：会临时切换 CR3 并在用户私有页的一个页内偏移处写入 4 字节标记，
 * 随即复原原值；调用时需处于关中断上下文（int 0x80 门已清 IF）。 */
int isolation_probe(struct iso_report *out);

/* 给 selftest 用的布尔版：全部检查通过返回 1，否则 0。 */
int isolation_selftest(void);

#endif /* KH_ISOLATION_H */