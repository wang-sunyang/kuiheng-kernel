/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - Process / address-space interface
 *  Build 010: Preemptive multi-process scheduling
 * ============================================================ */
#ifndef NG_PROCESS_H
#define NG_PROCESS_H

#define MAX_PROCESSES          2
/* Must be ABOVE kernel .bss (_kernel_end ~0x41000) so remapping this page
 * in the process PT cannot alias kernel globals (kprint/kputc/etc at 0x40060),
 * and must NOT overlap kernel stacks (0x80000/0x81000) or user stack (0x94000).
 * 0x60000 is a safe unused window. */
#define PROC_PRIVATE_VADDR     0x60000u
/* Build 018: per-process growable heap (virtual window, 16 pages max). */
#define USER_HEAP_VADDR        0xA0000u   /* 640KB: below kernel stacks, in PDE0 */
#define USER_HEAP_MAX_PAGES    16u
#define USER_HEAP_MAX          (USER_HEAP_MAX_PAGES * 0x1000u)
/* Build 019: one physical page shared by all processes, mapped U/S=1 RW
 * at the SAME virtual address in every page table.  0xB0000 is the gap
 * between the heap window (<=0xAFFFF) and VGA (0xB8000), inside PDE0. */
#define USER_SHM_VADDR         0xB0000u

#define PROC_KERNEL_STACK_BASE 0x80000u   /* kernel stacks: 0x80000, 0x81000 */
#define PROC_KERNEL_STACK_SIZE 0x1000u
#define PROC_USER_STACK        0x94000u

/* Set up page directories, private data pages and initial kernel frames. */
void process_init(void);

/* 安全修复 S1：ring3 页权限的唯一出处（process.c 实现）。
 * 返回 0 = 内核专用，0x05 = ring3 只读（用户代码段），0x07 = ring3 可读写。
 * kernel.c 的内核页表与每个进程的页表都调用它，避免地址白名单两处漂移。 */
unsigned int user_page_pte_flags(unsigned int vaddr);

/* Switch to process idx's address space (loads its CR3). */
void process_switch(int idx);

unsigned int process_kernel_cr3(void);

/* R4: 当前在跑的进程号（1 起算，0 保留给内核）。只读，不影响调度。 */
int process_current_pid(void);
char *process_private_page(int idx);

/* --- Build 015: observability (read-only snapshot) --- */
struct proc_info {
    int  alive;
    int  is_current;
    unsigned int switches;
    unsigned int respawns;
    unsigned int fault_vec;
    unsigned int fault_eip;
};
/* Fill *out with a snapshot of process idx. Returns 0 on success. */
int process_info(int idx, struct proc_info *out);

/* --- Build 018: growable heap (brk) --- */
struct heap_info {
    unsigned int start;        /* heap window base (USER_HEAP_VADDR) */
    unsigned int brk;          /* current program break */
    unsigned int limit;        /* hard upper bound */
    unsigned int pages;        /* physical pages mapped so far */
};
/* newbrk==0: query only.  Otherwise grow/shrink the heap to newbrk,
 * mapping/freeing physical pages and flushing TLB. Returns resulting brk,
 * or 0 on error (out of range / allocation failure). */
unsigned int process_brk(int idx, unsigned int newbrk);
void process_heap_info(int idx, struct heap_info *out);

/* --- Build 019: shared memory page (kernel-side identity view) --- */
char *process_shm_page(void);

/* --- Build 022: address-space inspection (read-only, 阶段 A1) ---
 * 只读导出进程地址空间的关键页表事实，供 isolation.c 做隔离验证。
 * 不改任何映射、不改调度、不分配内存。 */
struct space_info {
    unsigned int cr3;             /* 页目录物理地址（即该进程的 CR3 值） */
    unsigned int pde0_flags;      /* PDE0 原始值（含权限位） */
    unsigned int pt0;             /* PDE0 指向的页表物理地址 */
    unsigned int private_vaddr;   /* PROC_PRIVATE_VADDR */
    unsigned int private_pte;     /* 该 VA 的 PTE 原始值 */
    unsigned int private_phys;    /* 该 VA 实际落到的物理页 */
    unsigned int shared_vaddr;    /* USER_SHM_VADDR */
    unsigned int shared_phys;     /* 该 VA 实际落到的物理页 */
};
/* 返回 0 成功；idx 越界或 out 为空返回 -1。 */
int process_space_info(int idx, struct space_info *out);

/* --- Build 010: preemptive scheduling --- */
/* Set process_mode and iret into process 0 (never returns). */
void process_sched_start(void);

/* Called by timer_isr when a user process is running.  Saves current
 * process frame, round-robins to next, switches CR3, returns next ESP. */
unsigned int process_timer_tick(unsigned int current_esp);

/* 1 while user processes are being preemptively scheduled. */
extern int process_mode;

/* R6: 调度状态行写在 VGA 的哪一行（由 kernel_main 按引导页高度指定）。
 * 只影响显示位置，不影响调度。 */
void process_set_stats_row(int row);

/* ============================================================
 *  Build 013: 用户态崩溃隔离
 *  异常处理程序（#PF / #GP / ...）把完整中断帧交给
 *  exception_isr()，由它判断出错时的 CPL：
 *    - CPL 3（用户态）: 杀掉当前进程、回收资源、切到下一个存活
 *                        进程继续跑，内核不受影响；
 *    - CPL 0（内核态）: 保留原有 panic 路径，不掩盖真 bug。
 * ============================================================ */

/* Called from exc_common (interrupt.asm).  `frame` points at the pushad
 * frame; the CPU's vector/err/EIP/CS are at frame[8..11].
 * NEVER returns 0: it either returns another process's saved ESP or halts. */
unsigned int exception_isr(unsigned int *frame);

/* Kill the currently running user process and return the next live
 * process's saved ESP (so exc_common can `mov esp, eax; popad; iret`). */
unsigned int process_kill_current(unsigned int vec, unsigned int err,
                                  unsigned int eip);

/* Test hook: make process `idx` fault at an unmapped address on its next
 * run (used by the `killbg` shell command to demo fault isolation).
 * Returns 1 on success, 0 if the index is invalid or the process is dead. */
int process_inject_fault(int idx);

#endif
