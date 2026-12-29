/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - Processes with independent address spaces
 *  Build 010: Preemptive multi-process scheduling
 *
 *  Each process owns a page directory (CR3), a private data page,
 *  and a KERNEL stack holding its saved interrupt frame.  The PIT
 *  timer preempts ring-3 user processes; the ISR saves the current
 *  frame + CR3, round-robins to the next process, switches CR3 and
 *  TSS.esp0, then returns the next process's saved ESP so that
 *  `popad + iret` resumes it transparently.
 * ============================================================ */
#include "process.h"
#include "pmm.h"
#include "gdt.h"
#include "sched.h"
#include "syscall.h"   /* USER_STACK_BASE / USER_STACK_TOP（ring3 地址布局） */

struct process_space {
    unsigned int pd[1024] __attribute__((aligned(4096)));   /* page directory */
    unsigned int pt[1024] __attribute__((aligned(4096)));   /* page table 0-4MB */
    unsigned int private_phys;                              /* physical page for 0x40000 */
    unsigned int kernel_stack_top;                          /* top of this proc's kernel stack */
    unsigned int saved_esp;                                 /* saved ESP (interrupt frame) */
    unsigned int switches;                                  /* times scheduled */
    unsigned int fault_vec;                                 /* Build 013: last fault */
    unsigned int fault_err;
    unsigned int fault_eip;
    unsigned int respawns;                                  /* Build 014: times revived */
    unsigned int heap_brk;                                   /* Build 018: program break */
    unsigned int heap_pages[USER_HEAP_MAX_PAGES];            /* physical pages backing heap */
    int state;                                               /* Build 023: enum proc_state */
    unsigned int exit_code;                                  /* Build 023: 退出码 */
};

static struct process_space spaces[MAX_PROCESSES];
/* Build 019: ONE physical page shared by every process at USER_SHM_VADDR. */
static unsigned int shm_phys = 0;
static unsigned int kernel_cr3 = 0;
static int current_proc = 0;
int process_mode = 0;                     /* 1 while preempting user processes */
/* Build 014: 待重生的进程槽位（-1 = 无）。异常返回时仍站在死进程的内核栈上，
 * 不能当场 reset；延迟到下一次 timer tick（已切到别的栈）安全重生。 */
static int respawn_pending = -1;
/* Build 023: 待回收的进程槽位（-1 = 无）。正常退出时我们同样站在自己的
 * 内核栈上，释放内核栈槽与私有页必须推迟到别的栈上做。
 * 与 respawn_pending 互斥：崩溃走重生，主动退出走回收。 */
static int reclaim_pending = -1;
/* Build 023: 累计计数器（只增不减，掉电清零）。 */
static unsigned int lifecycle_exited = 0;      /* 进入 PS_EXITED 的次数 */
static unsigned int lifecycle_reclaimed = 0;   /* 完成回收（-> PS_EMPTY）的次数 */
static unsigned int lifecycle_spawned = 0;     /* Build 024: 复用 PS_EMPTY 的次数 */

/* Build 023: 状态判定唯一出处 —— `alive` 不再作为独立字段存在。 */
static int ps_alive(const struct process_space *s)
{
    return s->state == PS_ALIVE;
}

/* Assembly helper: load an ESP and `popad + iret` into the frame. */
extern void start_first_task(unsigned int esp);

/* --- CR3 helpers --- */
static unsigned int read_cr3(void)
{
    unsigned int cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}
static void write_cr3(unsigned int cr3)
{
    __asm__ volatile ("mov %0, %%cr3" :: "r"(cr3));
}

/* --- minimal VGA text output (kernel side, for scheduler stats) --- */
static volatile unsigned short *vga = (volatile unsigned short *)0xB8000;
static void putc(int row, int col, char c, unsigned char color)
{
    vga[row * 80 + col] = ((unsigned short)color << 8) | (unsigned char)c;
}
static void puts_at(int row, int col, const char *s, unsigned char color)
{
    /* 列上限硬裁剪：VGA 文本模式写到第 79 列之后会绕到下一行，
     * 那会破坏 R6 定下的「状态行独占一行」。 */
    while (*s && col < 80) putc(row, col++, *s++, color);
}
static __attribute__((unused)) void putdec(int row, int col, unsigned int v, unsigned char color)
{
    char buf[12];
    int n = 0;
    if (!v) buf[n++] = '0';
    while (v) { buf[n++] = '0' + (v % 10); v /= 10; }
    for (int i = 0; i < n; i++) putc(row, col + i, buf[n - 1 - i], color);
}
static __attribute__((unused)) void puthex8(int row, int col, unsigned int v, unsigned char color)
{
    const char h[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++) putc(row, col + i, h[(v >> (28 - i * 4)) & 0xF], color);
}

/* Virtual pages accessible from ring 3 in every process. */
/* Build 013 boot fix: ring3 shell 的 prompt/cmdline 放在链接脚本的
 * .userdata 段里。原来这张表把页号写死成 0x12000，Build 013 的 .text
 * 一长，字符串就漂到 0x133xx（不在表里）-> ring3 写 cmdline 立刻 #PF。
 * 改成按链接器符号判定，代码再长也不会踩同一个坑。 */
/* 用户段的起止由 linker.ld 给出（.usertext / .userdata），不再硬编码页号。 */
extern char kh_user_text_start[], kh_user_text_end[];
extern char kh_user_data_start[], kh_user_data_end[];

/* 段落是否覆盖该虚拟页；落则返回该段应有的 PTE 权限。
 * 段尾未页对齐时，最后一页也算在内（vaddr 是页首且 vaddr < end）。 */
static unsigned int segment_pte_flags(char *seg_start, char *seg_end,
                                      unsigned int vaddr, unsigned int flags)
{
    unsigned int s = (unsigned int)(unsigned long)seg_start & ~0xFFFu;
    unsigned int e = (unsigned int)(unsigned long)seg_end;
    if (e > s && vaddr >= s && vaddr < e) return flags;
    return 0;
}

/* 安全修复 S1：ring3 页权限的唯一出处。
 * 内核页表（kernel.c setup_paging）和每个进程的页表（process_init）都只
 * 调用这里，不再各自维护一份硬编码地址白名单 —— 历史缺陷正是两处漂移：
 * 白名单把 0x10000 整页开给 ring3，而 0x10000 正是内核 .text 的首页。
 *   返回 0    = 该页不给 ring3（U/S=0，内核专用）
 *        0x05 = ring3 只读（用户代码段 .usertext）
 *        0x07 = ring3 可读写（用户数据 .userdata / 用户栈） */
unsigned int user_page_pte_flags(unsigned int vaddr)
{
    unsigned int f;

    f = segment_pte_flags(kh_user_text_start, kh_user_text_end, vaddr, 0x05);
    if (f) return f;

    f = segment_pte_flags(kh_user_data_start, kh_user_data_end, vaddr, 0x07);
    if (f) return f;

    /* 用户栈两页（0x93000 / 0x94000）。 */
    if (vaddr == USER_STACK_BASE || vaddr == USER_STACK_TOP - 0x1000u) return 0x07;

    return 0;
}

/* Build an initial ring-3 interrupt frame on a kernel stack so that
 * `popad + iret` enters user mode with IF=1 (timer can preempt).
 * Layout (low->high): EDI ESI EBP ESPdummy EBX EDX ECX EAX |
 *                     EIP CS EFLAGS userESP userSS */
static unsigned int build_initial_frame(unsigned int stack_top,
                                        unsigned int user_eip,
                                        unsigned int user_esp)
{
    unsigned int *top = (unsigned int *)(unsigned long)stack_top;
    *(--top) = 0x23;          /* SS  (user data, RPL3) */
    *(--top) = user_esp;      /* ESP (user stack) */
    *(--top) = 0x202;         /* EFLAGS: IF=1 -> timer can preempt ring3 */
    *(--top) = 0x1B;          /* CS  (user code, RPL3) */
    *(--top) = user_eip;      /* EIP = user program entry */
    /* pushad frame: after popad these land in EDI..EAX (all zero) */
    *(--top) = 0;             /* EAX */
    *(--top) = 0;             /* ECX */
    *(--top) = 0;             /* EDX */
    *(--top) = 0;             /* EBX */
    *(--top) = 0;             /* ESP dummy (skipped by popad) */
    *(--top) = 0;             /* EBP */
    *(--top) = 0;             /* ESI */
    *(--top) = 0;             /* EDI  <- ESP points here */
    return (unsigned int)(unsigned long)top;
}

extern void user_program(void);
extern void shell_program(void);

/* Build 014: reset ONE process slot into a fresh runnable state.  Reusable
 * by both first-time init and post-crash respawn.  Caller must ensure it is
 * safe to rewrite this slot's kernel stack (i.e. we are not running on it). */
static void process_reset(int p)
{
    struct process_space *s = &spaces[p];
    unsigned int *kpd = (unsigned int *)(unsigned long)kernel_cr3;

    /* If a previous incarnation owned a private page, give it back first. */
    if (s->private_phys) {
        pmm_free_page((void *)(unsigned long)s->private_phys);
        s->private_phys = 0;
    }
    /* Build 018: return any heap pages from a previous incarnation. */
    for (unsigned int h = 0; h < USER_HEAP_MAX_PAGES; h++) {
        if (s->heap_pages[h]) {
            pmm_free_page((void *)(unsigned long)s->heap_pages[h]);
            s->heap_pages[h] = 0;
        }
    }
    s->heap_brk = USER_HEAP_VADDR;

    /* Copy kernel PD (identity mappings for kernel + high RAM). */
    for (int i = 0; i < 1024; i++) s->pd[i] = kpd[i];

    /* Distinct physical page for this process's private data.
     * 安全修复 M4：分配失败（PMM 池空）就标为不可调度，绝不往物理 0 写。 */
    void *page = pmm_alloc_page();
    s->private_phys = (unsigned int)(unsigned long)page;
    if (page) {
        unsigned char *pp = (unsigned char *)page;
        for (int i = 0; i < 4096; i++) pp[i] = 0;
        pp[0] = (unsigned char)('A' + p);
        pp[1] = '\0';
    }

    /* Build page table for first 4MB. */
    for (int i = 0; i < 1024; i++) {
        unsigned int vaddr = i * 4096;
        unsigned int phys  = vaddr;
        unsigned int flags = 0x03;               /* supervisor by default */
            if (vaddr == PROC_PRIVATE_VADDR) {
                phys = s->private_phys;
                flags = s->private_phys ? 0x07 : 0x03;
            } else if (vaddr == USER_SHM_VADDR) {
                phys = shm_phys;                     /* Build 019: SAME physical page */
                flags = shm_phys ? 0x07 : 0x03;      /* user RW */
            } else {
                unsigned int uflags = user_page_pte_flags(vaddr);
                if (uflags) flags = uflags;          /* 用户代码段只读；数据/栈可写 */
            }
        s->pt[i] = phys | flags;
    }
    s->pd[0] = (unsigned int)(unsigned long)s->pt | 0x07;  /* PDE0 -> our PT */

    /* Own kernel stack + initial ring3 frame. */
    s->kernel_stack_top = PROC_KERNEL_STACK_BASE +
                          p * PROC_KERNEL_STACK_SIZE + PROC_KERNEL_STACK_SIZE;
    unsigned int entry = (p == 0) ? (unsigned int)(unsigned long)shell_program
                                  : (unsigned int)(unsigned long)user_program;
    s->saved_esp = build_initial_frame(s->kernel_stack_top, entry, PROC_USER_STACK);
    s->switches   = 0;
    /* Build 023: state 是唯一的存活真源。分配不到私有页就没有可跑的用户
     * 空间，标 PS_EMPTY（而不是旧代码那种 alive=0 的二态假装）。
     * 配套：PS_EMPTY 槽必须 saved_esp == 0（selftest 第 9 项的不变量），
     * 所以分配失败时把刚才建好的初始帧地址作废，不留一个可跳转的帧。 */
    s->state      = page ? PS_ALIVE : PS_EMPTY;
    if (!page) s->saved_esp = 0;
    s->exit_code  = 0;
    s->fault_vec  = 0;
    s->fault_err  = 0;
    s->fault_eip  = 0;
    /* respawns is intentionally preserved across resets. */
}

void process_init(void)
{
    kernel_cr3 = read_cr3();

    /* Build 019: allocate the single shared physical page once, before any
     * process page table is built.  process_reset() maps it into each PT. */
    void *shm = pmm_alloc_page();
    shm_phys = shm ? (unsigned int)(unsigned long)shm : 0;
    if (shm) {
        unsigned char *sp = (unsigned char *)shm;
        for (int i = 0; i < 4096; i++) sp[i] = 0;   /* zero-filled */
    }

    for (int p = 0; p < MAX_PROCESSES; p++) {
        spaces[p].respawns = 0;
        process_reset(p);
    }
}

/* Display per-process scheduling statistics (proof of preemption).
 * R6: 这行原来写死在 VGA 第 16 行，而终端窗口是 base+4..24 —— 第 16 行
 * 在窗口正中间，于是 100Hz 的状态刷新把 shell 的回显反复擦掉
 * （实测 "shell GETPID=1" 被打成 "shSHELL=proc0 ... ur245t_pr"）。
 * 现在改成由 kernel.c 指定一行"窗口之外的专用状态行"，并把整行补空格，
 * 避免数字变短时留下旧字符。 */
static int stats_row = 16;
void process_set_stats_row(int row) { stats_row = row; }

static int u2s(char *d, unsigned int v)
{
    char tmp[12];
    int k = 0, n = 0;
    if (!v) tmp[k++] = '0';
    while (v) { tmp[k++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (k) d[n++] = tmp[--k];
    return n;
}

/* 读某个进程私有页里的 64 位计数器（低 32 位 offset 4，高 32 位 offset 8）。
 * 写方是 ring3 的用户循环，这里在中断/内核上下文读，写方已被抢占，
 * 高低两半天然是同一时刻的值。 */
static unsigned long long read_counter(int idx)
{
    const volatile unsigned int *p =
        (const volatile unsigned int *)(process_private_page(idx) + 4);
    unsigned int hi = p[1];
    unsigned int lo = p[0];
    return ((unsigned long long)hi << 32) | lo;
}

/* 64 位十进制：高半用现有 u2s（32 位），低半固定补 10 位。
 * 不用 64 位除法，省下几百字节代码（镜像扇区预算很紧）。 */
static int u2s64(char *d, unsigned long long v)
{
    unsigned int hi = (unsigned int)(v >> 32);
    unsigned int lo = (unsigned int)v;
    int n;
    if (!hi) return u2s(d, lo);
    n = u2s(d, hi);
    for (int i = 9; i >= 0; i--) { d[n + i] = (char)('0' + (lo % 10u)); lo /= 10u; }
    return n + 10;
}

static void show_stats(int active)
{
    /* Read each process's PRIVATE counter (virtual 0x60004 mapped to a
     * different physical page per process).  Both growing => both processes
     * are actually executing the same loop under preemption.
     * 计数器是 64 位（0x60004 低 / 0x60008 高）。原来按单字节读、用户程序
     * 也是 inc byte，256 次自增就回绕，屏上跳回 0（32 位也撑不住，实测
     * 约 42 秒一圈）。 */
    unsigned long long cb = (spaces[1].state == PS_ALIVE && spaces[1].private_phys)
                            ? read_counter(1) : 0;

    char line[96];
    int n = 0;
    const char *p = "SHELL=proc0  BG=proc1  bg_counter=";
    while (*p && n < 66) line[n++] = *p++;
    n += u2s64(line + n, cb);
    p = "  sw=";
    while (*p && n < 70) line[n++] = *p++;
    n += u2s(line + n, spaces[0].switches);
    if (n < 74) line[n++] = '/';
    n += u2s(line + n, spaces[1].switches);
    /* Build 014: 显示后台进程被崩溃后自动重生的次数。 */
    p = "  rs=";
    while (*p && n < 78) line[n++] = *p++;
    n += u2s(line + n, spaces[1].respawns);
    if (n > 76) n = 76;                      /* 行宽硬上限：第 4 列起最多 76 字 */
    while (n < 72) line[n++] = ' ';          /* 补齐，盖掉上一帧的残留 */
    line[n] = 0;
    puts_at(stats_row, 4, line, 0x0B);
    (void)active;
}

static void kpanic_puts(int row, const char *s, unsigned char color);

void process_sched_start(void)
{
    process_mode = 1;

    /* 安全修复 M4 配套：进程 0 可能因为 pmm_alloc_page() 返回 0 被标成
     * 不可调度（saved_esp 也就没建）。原来这里无条件 iret 到
     * spaces[0].saved_esp，那就是跳 0 跑飞。现在挑第一个可跑进程，
     * 一个都没有就在屏上报错停住。 */
    int first = -1;
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (ps_alive(&spaces[i])) { first = i; break; }
    }
    if (first < 0) {
        kpanic_puts(24, "no runnable process: pmm out of pages", 0x4F);
        for (;;) __asm__ volatile ("cli; hlt");
    }
    current_proc = first;
    show_stats(first);

    /* Load the chosen process's CR3 and its kernel stack as esp0. */
    write_cr3((unsigned int)(unsigned long)spaces[first].pd);
    tss_set_kernel_stack(spaces[first].kernel_stack_top - 16, KERNEL_DS);

    /* popad + iret into ring 3 (never returns). */
    start_first_task(spaces[first].saved_esp);
}

unsigned int process_timer_tick(unsigned int current_esp)
{
    /* Save the interrupted process's frame. */
    spaces[current_proc].saved_esp = current_esp;

    /* Build 014: 处理延迟重生。此刻我们在"当前进程"的内核栈上（timer ISR
     * 的 pushad 帧在这里），pending 是上一个被 kill 的进程，两者不同 ——
     * 可以安全地重置它的页表/私有页/初始帧。重生后它 alive=1，会被下面
     * 的轮转自然调度到，于是崩溃进程自动复活。 */
    if (respawn_pending >= 0 && respawn_pending != current_proc) {
        int rp = respawn_pending;
        respawn_pending = -1;
        process_reset(rp);
        spaces[rp].respawns++;
    }

    /* Build 023: 处理延迟回收。此刻已在 current_proc 的内核栈上，
     * 而 reclaim_pending 指向的是主动退出时的那个进程，两者不同 ——
     * 可以安全地释放它的私有页/堆页并清掉 pd/pt 与 saved_esp。
     * 与 respawn_pending 互斥：崩溃重生不回收，主动退出只回收不重生。 */
    if (reclaim_pending >= 0 && reclaim_pending != current_proc) {
        process_reclaim_pending();
    }

    /* Build 013 boot fix: 只切到还活着的进程。
     * 原来是固定 round-robin 到 (current+1)%N，被 #PF 杀掉的进程
     * 照样会被切过去 —— 实测 killbg 之后同一地址的 #PF 反复刷了
     * 527 次，进程"死了又活"，隔离形同虚设。这里只做最小改动：
     * 找下一个 alive 的；找不到（只剩自己）就不切。 */
    int next = current_proc;
    for (int k = 1; k <= MAX_PROCESSES; k++) {
        int n = (current_proc + k) % MAX_PROCESSES;
        if (ps_alive(&spaces[n])) { next = n; break; }
    }
    if (next == current_proc) {
        if (ps_alive(&spaces[current_proc])) return current_esp;  /* 只有自己在跑 */
        kpanic_puts(24, "no runnable process - system idle", 0x4F);
        for (;;) __asm__ volatile ("cli; hlt");
    }
    current_proc = next;
    spaces[next].switches++;

    /* Switch to the next process's address space. */
    write_cr3((unsigned int)(unsigned long)spaces[next].pd);
    tss_set_kernel_stack(spaces[next].kernel_stack_top - 16, KERNEL_DS);

    show_stats(next);
    return spaces[next].saved_esp;
}

void process_switch(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return;
    write_cr3((unsigned int)(unsigned long)spaces[idx].pd);
}
unsigned int process_kernel_cr3(void) { return kernel_cr3; }

/* R4: 只读访问器 —— 返回当前在跑的进程号（1 起算）。
 * 不改任何调度决策，只是把 current_proc 这个已有状态读出来。
 * 0 保留给内核（用户进程永远不会拿到 0）。 */
int process_current_pid(void) { return current_proc + 1; }

/* Build 015: read-only process snapshot for the `ps` syscall. */
int process_info(int idx, struct proc_info *out)
{
    if (idx < 0 || idx >= MAX_PROCESSES || !out) return -1;
    struct process_space *s = &spaces[idx];
    out->alive      = ps_alive(s) ? 1 : 0;
    out->state      = s->state;
    out->exit_code  = s->exit_code;
    out->is_current = (idx == current_proc) ? 1 : 0;
    out->switches   = s->switches;
    out->respawns   = s->respawns;
    out->fault_vec  = s->fault_vec;
    out->fault_eip  = s->fault_eip;
    return 0;
}

/* ============================================================
 *  Build 018: growable per-process heap via brk.
 *
 *  The heap window [USER_HEAP_VADDR, +64KB) lives in PDE0 of each
 *  process page table.  Pages are NOT mapped at reset (PTE=0), so any
 *  access before brk raises #PF.  process_brk allocates physical pages
 *  from PMM, installs them as user RW PTEs, and reloads CR3 to flush the
 *  TLB -- essential because the caller is usually running IN this space.
 * ============================================================ */
unsigned int process_brk(int idx, unsigned int newbrk)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return 0;
    struct process_space *s = &spaces[idx];

    if (newbrk == 0) return s->heap_brk;         /* query */

    unsigned int limit = USER_HEAP_VADDR + USER_HEAP_MAX;
    if (newbrk < USER_HEAP_VADDR || newbrk > limit) return 0;  /* out of range */

    unsigned int old_page = (s->heap_brk - USER_HEAP_VADDR) / 4096;
    unsigned int new_page = (newbrk - USER_HEAP_VADDR + 4095) / 4096;

    if (new_page > USER_HEAP_MAX_PAGES) return 0;

    if (new_page > old_page) {
        /* Grow: map each newly covered page into this process's PT. */
        for (unsigned int pg = old_page; pg < new_page; pg++) {
            unsigned int vaddr = USER_HEAP_VADDR + pg * 4096;
            void *phys = pmm_alloc_page();
            if (!phys) return 0;                  /* alloc failed: no partial commit */
            unsigned int pp = (unsigned int)(unsigned long)phys;
            unsigned char *p = (unsigned char *)phys;
            for (int i = 0; i < 4096; i++) p[i] = 0;   /* zero the page */
            s->heap_pages[pg] = pp;
            s->pt[vaddr / 4096] = pp | 0x07;     /* Present + RW + User */
        }
        /* Flush TLB: reload CR3 with this process's PD. */
        write_cr3((unsigned int)(unsigned long)s->pd);
    } else if (new_page < old_page) {
        /* Shrink: unmap and free pages no longer needed. */
        for (unsigned int pg = new_page; pg < old_page; pg++) {
            if (s->heap_pages[pg]) {
                pmm_free_page((void *)(unsigned long)s->heap_pages[pg]);
                s->heap_pages[pg] = 0;
            }
            unsigned int vaddr = USER_HEAP_VADDR + pg * 4096;
            s->pt[vaddr / 4096] = 0;              /* unmapped */
        }
        write_cr3((unsigned int)(unsigned long)s->pd);
    }

    s->heap_brk = newbrk;
    return newbrk;
}

void process_heap_info(int idx, struct heap_info *out)
{
    if (idx < 0 || idx >= MAX_PROCESSES || !out) return;
    struct process_space *s = &spaces[idx];
    out->start = USER_HEAP_VADDR;
    out->brk   = s->heap_brk;
    out->limit = USER_HEAP_VADDR + USER_HEAP_MAX;
    out->pages = (s->heap_brk - USER_HEAP_VADDR + 4095) / 4096;
}

char *process_private_page(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return 0;
    return (char *)(unsigned long)spaces[idx].private_phys;
}

/* Build 019: kernel identity view of the shared page (same physical page
 * that every process sees at USER_SHM_VADDR). */
char *process_shm_page(void)
{
    return shm_phys ? (char *)(unsigned long)shm_phys : 0;
}

/* Build 022: 只读导出地址空间事实，供 isolation.c 验证隔离。
 * 这里只做「读」：读 sp->pd[]、sp->pt[] 与两个物理页字段，
 * 不改映射、不分配、不切 CR3。
 * 关于 PDE0：process_reset() 里写的是 s->pd[0] = s->pt | 0x07，
 * 其中 0x07 是 Present|RW|U/S —— 每个进程的 PDE0 都必须带 U/S，
 * 才能让 ring3 走到页表里由 PTE 决定权限（安全修复 S1 的做法）。 */
int process_space_info(int idx, struct space_info *out)
{
    struct process_space *s;

    if (idx < 0 || idx >= MAX_PROCESSES || !out) return -1;
    s = &spaces[idx];

    out->cr3           = (unsigned int)(unsigned long)s->pd;
    out->pde0_flags    = s->pd[0];
    out->pt0           = s->pd[0] & 0xFFFFF000u;
    out->private_vaddr = PROC_PRIVATE_VADDR;
    out->private_pte   = s->pt[PROC_PRIVATE_VADDR >> 12];
    out->private_phys  = out->private_pte & 0xFFFFF000u;
    out->shared_vaddr  = USER_SHM_VADDR;
    out->shared_phys   = s->pt[USER_SHM_VADDR >> 12] & 0xFFFFF000u;
    return 0;
}

/* ============================================================
 *  Build 013: 用户态崩溃隔离
 * ============================================================ */

static volatile unsigned short *kvga = (volatile unsigned short *)0xB8000;

static void kpanic_puts(int row, const char *s, unsigned char color)
{
    int col = 0;
    while (*s && col < 80) kvga[row * 80 + col++] = (unsigned short)((color << 8) | (unsigned char)*s++);
}

/* 8 位十六进制，直接写 VGA 的 (row, col)。只给 panic 用。 */
static void kpanic_hex(int row, int col, unsigned int v)
{
    const char *hex = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++) {
        kvga[row * 80 + col++] = (unsigned short)((0x4F << 8) | hex[(v >> (28 - 4 * i)) & 0xF]);
    }
}

/* Kernel-mode fault: keep the original panic behaviour (print + halt).
 * We never silently continue on a kernel bug.
 *
 * Build 013 R3：原来只打 vector/err/eip，帧里的 CS 拿不到 —— ring0 出错时
 * 分不清是内核自己的 bug（cs=0x08）还是例外地从 ring3 漏进来（cs=0x1b）。
 * 这里只增加输出，不动异常分发、帧布局、调度与启动逻辑。 */
static void kh_panic(unsigned int vec, unsigned int err, unsigned int eip,
                     unsigned int cs)
{
    kpanic_puts(24, "KERNEL PANIC - exception in ring 0, system halted", 0x4F);
    kpanic_puts(23, "vector/err/eip:", 0x4F);
    kpanic_hex(23, 16, vec);
    kpanic_hex(23, 25, err);
    kpanic_hex(23, 34, eip);
    kpanic_puts(22, "cs:", 0x4F);
    kpanic_hex(22, 16, cs);
    for (;;) __asm__ volatile ("cli; hlt");
}

/* ============================================================
 *  Build 013 boot fix: 帧形状对齐（只有真机启动才会暴露的问题）
 *
 *  exc_common (interrupt.asm) 的入口帧是：
 *      [pushad 32B][vector][err][EIP][CS][EFLAGS][userESP][userSS]
 *  收尾是 `popad; add esp,8; iret`，即 add esp,8 专门吃掉 vector+err。
 *
 *  但 spaces[].saved_esp 里存的帧来自 build_initial_frame() 和 irq0_stub，
 *  形状是 [pushad 32B][EIP][CS][EFLAGS][userESP][userSS]，没有 vector/err。
 *  实测（Build 013 第一次上机）：ring3 一个 #PF 走 exception_isr ->
 *  process_kill_current 返回邻居进程的旧帧 -> exc_common 的 iret 把
 *  EFLAGS 当 EIP、把 userESP 当 CS，在 ring0 里补出 #GP(e=0x4000)
 *  EIP=0x10131（正是那条 iret），内核 panic —— 隔离变成了自杀。
 *
 *  修法：把该帧整体下移 8 字节，空出 [vector][err] 两格，形状就与
 *  exc_common 的收尾一致；EIP/CS/EFLAGS/ESP/SS 原位不动（正好落在
 *  新帧的 [10..14]）。下移而不是上移，才不会写出内核栈顶。
 * ============================================================ */
static unsigned int frame_to_exc_shape(unsigned int saved_esp,
                                       unsigned int vec, unsigned int err)
{
    unsigned int *f = (unsigned int *)(unsigned long)saved_esp;
    for (int i = 0; i < 8; i++) f[i - 2] = f[i];   /* pushad 下移 8 字节 */
    f[6] = vec;                                    /* 新帧 [8] = vector */
    f[7] = err;                                    /* 新帧 [9] = err    */
    return saved_esp - 8;
}

unsigned int process_kill_current(unsigned int vec, unsigned int err,
                                  unsigned int eip)
{
    int dead = current_proc;
    struct process_space *me = &spaces[dead];
    /* Build 023: 崩溃也是「退出」，只是走延迟重生（respawn_pending）而不是
     * 回收。这里同样置 PS_EXITED，好让 `ps` 如实显示 X 态与退出码；
     * 重生时 process_reset() 会把它推回 PS_ALIVE。 */
    if (me->state == PS_ALIVE) lifecycle_exited++;
    me->state     = PS_EXITED;
    me->exit_code = PROC_EXIT_FAULT;
    me->fault_vec = vec;
    me->fault_err = err;
    me->fault_eip = eip;

    /* 私有物理页交还 PMM（重生时 process_reset 会重新分配）。内核栈此刻
     * 我们不能动 —— 正站在上面。 */
    if (me->private_phys) {
        pmm_free_page((void *)(unsigned long)me->private_phys);
        me->private_phys = 0;
    }
    respawn_pending = dead;          /* 延迟重生，别在自家栈上 reset */

    /* 选下一个存活进程。 */
    for (int k = 1; k <= MAX_PROCESSES; k++) {
        int n = (dead + k) % MAX_PROCESSES;
        if (ps_alive(&spaces[n]) && spaces[n].saved_esp) {
            current_proc = n;
            write_cr3((unsigned int)(unsigned long)spaces[n].pd);
            tss_set_kernel_stack(spaces[n].kernel_stack_top - 16, KERNEL_DS);
            spaces[n].switches++;
            show_stats(n);
            /* Build 013 boot fix: 见 frame_to_exc_shape() 的注释。 */
            spaces[n].saved_esp = frame_to_exc_shape(spaces[n].saved_esp,
                                                     vec, err);
            return spaces[n].saved_esp;
        }
    }

    /* 所有进程都死了：没有可恢复的上下文。 */
    kpanic_puts(24, "all user processes died - system idle", 0x4F);
    for (;;) __asm__ volatile ("cli; hlt");
    return 0;   /* unreachable */
}

unsigned int exception_isr(unsigned int *frame)
{
    unsigned int vec = frame[8];
    unsigned int err = frame[9];
    unsigned int eip = frame[10];
    unsigned int cs  = frame[11];

    if ((cs & 3) == 3) {
        /* 用户态崩溃 -> 隔离 */
        return process_kill_current(vec, err, eip);
    }

    /* 内核态异常 -> 保留 panic 路径 */
    kh_panic(vec, err, eip, cs);
    return 0;   /* unreachable */
}

int process_inject_fault(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return 0;
    if (!ps_alive(&spaces[idx]) || !spaces[idx].saved_esp) return 0;
    /* saved_esp points at EDI: [0..7] = pushad, [8] = EIP, [9] = CS,
     * [10] = EFLAGS.  Build 013 boot fix: 原来写的是 f[10]，实际改的是
     * EFLAGS（IF 被清掉，后台进程再也不被抢占），EIP 一点没动。 */
    unsigned int *f = (unsigned int *)(unsigned long)spaces[idx].saved_esp;
    f[8] = 0xDEADBEEF;               /* 未映射地址 -> 用户态 #PF */
    return 1;
}

/* ============================================================
 *  Build 023: 进程生命周期闭环（退出 -> 回收 -> 槽位复用）
 *
 *  与 Build 013 崩溃隔离的分工，两条路互斥：
 *    崩溃（#PF/#GP）：process_kill_current -> respawn_pending -> 重生
 *                     槽位留着复用，respawns++；
 *    主动退出：       PS_EXITED -> reclaim_pending（或 terminate 当场）
 *                     -> space_destroy -> PS_EMPTY，资源全部交还 PMM。
 *
 *  为什么回收必须换栈：主动退出发生在 int 0x80 里，我们正站在
 *  「退出者自己的内核栈」上。释放它的私有页还勉强安全，但清它的
 *  pd/pt 与栈槽就等于把自己脚下的地板拆了。所以统一走延迟回收。
 * ============================================================ */

/* 把该槽位占用的物理内存交还 PMM。
 * 更正 D2：pd[]/pt[] 是 spaces[] 的内嵌静态数组（落在内核 .bss），
 * 不是 PMM 分配的页 —— 这里不 free 它们，只解除 PT 里的悬挂映射，
 * 交还两样真东西：private_phys（PROC_PRIVATE_VADDR 的备份页）
 * 与 heap_pages[]（Build 018 堆页）。 */
static void space_release_pages(struct process_space *s)
{
    unsigned int i;

    if (s->private_phys) {
        s->pt[PROC_PRIVATE_VADDR >> 12] = 0;          /* 解除悬挂映射 */
        pmm_free_page((void *)(unsigned long)s->private_phys);
        s->private_phys = 0;
    }
    for (i = 0; i < USER_HEAP_MAX_PAGES; i++) {
        if (s->heap_pages[i]) {
            unsigned int vaddr = USER_HEAP_VADDR + i * 0x1000u;
            s->pt[vaddr >> 12] = 0;
            pmm_free_page((void *)(unsigned long)s->heap_pages[i]);
            s->heap_pages[i] = 0;
        }
    }
    s->heap_brk = USER_HEAP_VADDR;
}

/* 回收一个已退出（或本来就空闲）的槽位，推到 PS_EMPTY 可复用。
 *
 * 前提：调用者不能站在 s 自己的内核栈/地址空间上。所有调用点都满足：
 *   process_terminate()      —— 目标是别的进程；
 *   process_reclaim_pending() —— 从 timer tick（已在下一个进程的栈）
 *                                或 kernel 的 0x90000 干净栈进入。
 *
 * 顺序按 ADR-0004（经 D2 更正）：
 *   私有页 -> 堆页 -> 清 pd/pt 内容 -> 清 saved_esp -> 标 PS_EMPTY。 */
static void space_destroy(int idx)
{
    struct process_space *s = &spaces[idx];
    int i;

    if (s->state == PS_EMPTY && !s->saved_esp) return;   /* 已回收，幂等 */

    /* 防御：CR3 若仍是它，说明我们正站在它的地址空间上，清 pd/pt 会
     * 当场把自己拆掉。调用点已保证不会，这里兜一层而不是硬着头皮清。 */
    if (read_cr3() == (unsigned int)(unsigned long)s->pd) return;

    space_release_pages(s);

    for (i = 0; i < 1024; i++) {
        s->pt[i] = 0;
        s->pd[i] = 0;
    }

    s->saved_esp = 0;
    s->state     = PS_EMPTY;
    s->exit_code = 0;
    lifecycle_reclaimed++;
}

/* 终止指定进程。调用方不是它自己（自己退出走 process_exit_current）。
 * 目标不是当前进程，所以回收可以当场完成 —— 这正是 `exitbg` 能立刻
 * 看到 exited=1 / reclaimed=1 的原因。 */
int process_terminate(int idx, unsigned int code)
{
    struct process_space *s;

    if (idx < 0 || idx >= MAX_PROCESSES) return -1;
    if (idx == current_proc) return -2;             /* 自己退出走 .do_exit */
    s = &spaces[idx];
    if (s->state != PS_ALIVE) return 0;             /* 幂等：本来就不在跑 */

    s->state     = PS_EXITED;
    s->exit_code = code;
    lifecycle_exited++;
    space_destroy(idx);
    return 1;
}

/* 当前进程主动退出，由 syscall_asm.asm 的 `.do_exit` 调用。
 * 返回下一个 PS_ALIVE 进程的 saved_esp（标准 pushad 帧形状），
 * 没有可跑进程时返回 0，由汇编回落 kernel_resume_after_user()。 */
unsigned int process_exit_current(unsigned int code)
{
    int dead = current_proc;
    struct process_space *me = &spaces[dead];

    if (me->state == PS_ALIVE) {
        me->state     = PS_EXITED;
        me->exit_code = code;
        lifecycle_exited++;
    }
    /* 关键：不在这里释放私有页/堆页，也不清栈 —— 我们正踩在上面。 */
    reclaim_pending = dead;

    for (int k = 1; k <= MAX_PROCESSES; k++) {
        int n = (dead + k) % MAX_PROCESSES;
        if (ps_alive(&spaces[n]) && spaces[n].saved_esp) {
            current_proc = n;
            write_cr3((unsigned int)(unsigned long)spaces[n].pd);
            tss_set_kernel_stack(spaces[n].kernel_stack_top - 16, KERNEL_DS);
            spaces[n].switches++;
            show_stats(n);
            /* 帧形状：saved_esp 来自 irq0_stub 的 pushad 帧，与 syscall_stub
             * 的 `popad; iret` 收尾同形（两者都没有 vector/err 两格），
             * 所以这里绝不能套 frame_to_exc_shape()。 */
            return spaces[n].saved_esp;
        }
    }
    return 0;   /* 没有可跑进程 */
}

void process_reclaim_pending(void)
{
    int rp = reclaim_pending;

    if (rp < 0) return;
    if (rp == current_proc) return;    /* 还在它自己的栈上，等下一次 */
    reclaim_pending = -1;
    space_destroy(rp);
}

/* Build 024: resurrect a PS_EMPTY slot into a fresh PS_ALIVE process.
 * Closes the loop left open by Build 023: PS_ALIVE -> PS_EXITED ->
 * PS_EMPTY -> PS_ALIVE.  process_reset() is reentrant and already frees any
 * stale private/heap pages, rebuilds PD/PT (including the shared page),
 * allocates a new private page, and installs a fresh ring3 frame on the
 * slot's kernel stack.  Caller must not be idx itself. */
int process_spawn(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return -1;
    if (idx == current_proc) return -2;
    struct process_space *s = &spaces[idx];
    if (s->state != PS_EMPTY) return 0;

    process_reset(idx);
    /* process_reset() may fail to allocate a private page (PMM empty), in
     * which case it leaves state == PS_EMPTY and saved_esp == 0. */
    if (s->state == PS_ALIVE) {
        lifecycle_spawned++;
        return 1;
    }
    return -3;
}

void process_lifecycle_stats(unsigned int *exited, unsigned int *reclaimed,
                             unsigned int *free_slots)
{
    unsigned int f = 0;

    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (spaces[i].state == PS_EMPTY) f++;
    }
    if (exited)     *exited     = lifecycle_exited;
    if (reclaimed)  *reclaimed  = lifecycle_reclaimed;
    if (free_slots) *free_slots = f;
}

/* Build 024: how many PS_EMPTY slots have been spawned back to PS_ALIVE. */
unsigned int process_lifecycle_spawned(void)
{
    return lifecycle_spawned;
}

int process_lifecycle_info(int idx, struct proc_lifecycle *out)
{
    struct process_space *s;
    unsigned int used = 0;

    if (idx < 0 || idx >= MAX_PROCESSES || !out) return -1;
    s = &spaces[idx];
    for (unsigned int i = 0; i < USER_HEAP_MAX_PAGES; i++) {
        if (s->heap_pages[i]) used++;
    }
    out->state           = s->state;
    out->exit_code       = s->exit_code;
    out->saved_esp       = s->saved_esp;
    out->private_phys    = s->private_phys;
    out->heap_pages_used = used;
    return 0;
}
