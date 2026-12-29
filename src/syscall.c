/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - System call dispatcher + ring3 launcher
 *  Build 007: Ring 3 user mode
 * ============================================================ */
#include "syscall.h"
#include "gdt.h"
#include "sched.h"
#include "process.h"
#include "keyboard.h"
#include "fs.h"
#include "heap.h"
#include "pmm.h"
#include "version.h"
/* Build 022: 地址空间隔离验证（只读页表 + CR3 切换实测）。 */
#include "isolation.h"

/* Print callback provided by the kernel (VGA output). */
static print_fn kprint = 0;
static putc_fn  kputc  = 0;

void syscall_set_print(print_fn fn) { kprint = fn; }
void syscall_set_putc(putc_fn fn)  { kputc = fn; }

/* ============================================================
 *  Build 015: syscall audit counters.  Every syscall_dispatch call
 *  bumps its slot once; the kernel never exposes these for writing.
 * ============================================================ */
/* Build 021: grew 16 -> 32.  SYS_SLEEP is 15; the old table was full. */
#define SYSCALL_AUDIT_SLOTS 32
static unsigned int syscall_counts[SYSCALL_AUDIT_SLOTS];

/* ============================================================
 *  Build 021: millisecond sleep via PIT channel 2 one-shot.
 *
 *  Deliberately a PRIVATE copy of the PIT-ch2 primitive rather than reusing
 *  kernel.c's kh_delay_ms(): that one is #if'd for the release banner whose
 *  framebuffer sha256 is locked by CI.  Touching it risks a CI regression.
 *  Semantics: "sleep AT LEAST ms" — preemption may lengthen it, never shorten.
 * ============================================================ */
static inline void slp_outb(unsigned short port, unsigned char v)
{
    __asm__ volatile ("outb %0, %1" :: "a"(v), "d"(port));
}
static inline unsigned char slp_inb(unsigned short port)
{
    unsigned char v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "d"(port));
    return v;
}
static void sys_sleep_ms(unsigned int ms)
{
    while (ms > 0) {
        unsigned int chunk = ms > 50 ? 50 : ms;
        unsigned int div = (1193182u / 1000u) * chunk;
        unsigned char lo = slp_inb(0x61);
        slp_outb(0x61, (unsigned char)(lo & 0xFC));            /* gate LOW first */
        slp_outb(0x43, 0xB0);                                  /* ch2, mode 0, lo/hi */
        slp_outb(0x42, (unsigned char)(div & 0xFF));
        slp_outb(0x42, (unsigned char)((div >> 8) & 0xFF));
        slp_outb(0x61, (unsigned char)((lo & 0xFC) | 0x01));  /* gate HIGH: rising edge starts count */
        while (!(slp_inb(0x61) & 0x20)) { }                   /* terminal count */
        slp_outb(0x61, (unsigned char)(lo & 0xFC));            /* gate off */
        ms -= chunk;
    }
}

/* ============================================================
 *  Build 017: one-slot IPC mailbox.
 *  A single kernel-owned text slot, ring3 -> ring3.  Deliberately
 *  minimal: one message at a time, no queue, no blocking, no sync.
 *  SEND validates the user buffer before copying; RECV copies out
 *  and clears the slot atomically enough for our cooperative demo.
 * ============================================================ */
#define IPC_MSG_MAX 64
struct ipc_slot {
    unsigned int from_pid;
    unsigned int len;
    char data[IPC_MSG_MAX + 1];          /* +1 for NUL terminator */
    int valid;
};
static struct ipc_slot ipc_mailbox = { 0, 0, {0}, 0 };

static void print_uint(unsigned int v)
{
    char b[12]; int n = 0;
    if (!v) b[n++] = '0';
    while (v) { b[n++] = '0' + (v % 10); v /= 10; }
    while (n) kprint(&b[--n], 1);
}

/* Build 022: 8 位小写十六进制，带 0x 前缀（页表项/物理地址用）。 */
static void print_hex(unsigned int v)
{
    static const char digits[] = "0123456789abcdef";
    char b[8];
    for (int i = 0; i < 8; i++) b[i] = digits[(v >> ((7 - i) * 4)) & 0xFu];
    kprint("0x", 2);
    kprint(b, 8);
}

/* Build 018: `mem` — show each process's brk heap layout. */
static void cmd_mem(void)
{
    static const char title[] = "\nHEAP (brk) per process\n";
    kprint(title, sizeof(title) - 1);
    for (int i = 0; i < MAX_PROCESSES; i++) {
        struct heap_info hi;
        process_heap_info(i, &hi);
        kprint("  proc", 6);
        print_uint((unsigned int)(i + 1));
        kprint("  brk=0x", 8);
        /* print hex via kprint of a small formatted string */
        const char hx[] = "0123456789ABCDEF";
        char h[8]; int n = 0;
        for (int b = 28; b >= 0; b -= 4) h[n++] = hx[(hi.brk >> b) & 0xF];
        kprint(h, n);
        kprint("  pages=", 8);
        print_uint(hi.pages);
        kprint("/", 1);
        print_uint(USER_HEAP_MAX_PAGES);
        kprint("  used=", 7);
        print_uint(hi.brk - hi.start);
        kprint("B\n", 2);
    }
}

/* Build 019: dump the shared page.  Both processes write to the SAME
 * physical page at virtual 0xB0000; seeing both markers + one counter
 * proves real shared memory (not the copy-based IPC mailbox). */
static void cmd_shm(void)
{
    static const char title[] = "\nSHARED PAGE @0xB0000 (one physical page)\n";
    kprint(title, sizeof(title) - 1);
    char *sp = process_shm_page();
    if (!sp) { kprint("  not allocated\n", 16); return; }
    kprint("  shell[S]=", 11);
    char s[2] = { sp[0] ? sp[0] : '.', 0 };
    kprint(s, 1);
    kprint("  bg[B]=", 8);
    char b[2] = { sp[1] ? sp[1] : '.', 0 };
    kprint(b, 1);
    kprint("  shared_counter=", 17);
    unsigned int c = *(unsigned int *)(void *)(sp + 4);
    print_uint(c);
    kprint("\n", 1);
}

/* Forward decls (defined just below) for the IPC self-test. */
static int ipc_send(unsigned int from_pid, const char *src, unsigned int len);
static int ipc_recv(char *dst, unsigned int maxlen);

/* ============================================================
 *  Build 020: integrated self-test.  Exercises every shipped subsystem
 *  with NO lasting side effects (temp files deleted, IPC consumed, brk
 *  grown then shrunk).  Prints a PASS/FAIL line per subsystem + a total.
 * ============================================================ */
static int st_pass, st_fail;
static void st_check(const char *name, int ok)
{
    kprint("  [", 3);
    if (ok) { kprint("PASS", 4); st_pass++; }
    else    { kprint("FAIL", 4); st_fail++; }
    kprint("] ", 2);
    unsigned int nl = 0; while (nl < 32 && name[nl]) nl++;
    kprint(name, nl);
    kprint("\n", 1);
}

static void cmd_selftest(void)
{
    static const char title[] = "\n=== KUIHENG SELFTEST ===\n";
    kprint(title, sizeof(title) - 1);
    st_pass = 0; st_fail = 0;

    /* 1. PMM: free pages available. */
    st_check("PMM free pages", pmm_free_pages() > 0);

    /* 2. HEAP: kmalloc -> write/read -> kfree. */
    int heap_ok = 0;
    void *mem = kmalloc(32);
    if (mem) {
        unsigned char *p = (unsigned char *)mem;
        p[0] = 0x5A; p[31] = 0xA5;
        heap_ok = (p[0] == 0x5A && p[31] == 0xA5);
        kfree(mem);
    }
    st_check("HEAP alloc/free", heap_ok);

    /* 3. NGFS: create/write/read/compare/delete temp file. */
    int fs_ok = 0;
    fs_delete("SELFTEST.TXT");
    int fd = fs_create("SELFTEST.TXT");
    if (fd >= 0) {
        const char msg[] = "kuiheng selftest";
        int w = fs_write(fd, msg, sizeof(msg) - 1);
        char buf[32];
        int r = fs_read(fd, buf, sizeof(buf));
        fs_ok = (w == (int)(sizeof(msg) - 1) && r == w);
        for (int i = 0; fs_ok && i < r; i++) if (buf[i] != msg[i]) fs_ok = 0;
        fs_delete("SELFTEST.TXT");
        if (fs_lookup("SELFTEST.TXT") >= 0) fs_ok = 0;
    }
    st_check("NGFS CRUD", fs_ok);

    /* 4. IPC: send then recv, verify round-trip (consumed, no residue). */
    int ipc_ok = 0;
    const char ping[] = "PING";
    if (ipc_send(1, ping, 4) == 4) {
        char rb[8];
        int n = ipc_recv(rb, sizeof(rb));
        ipc_ok = (n == 4 && rb[0]=='P' && rb[1]=='I' && rb[2]=='N' && rb[3]=='G');
    }
    st_check("IPC send/recv", ipc_ok);

    /* 5. BRK: query -> grow by one page -> verify -> shrink back.
     * NOTE: proc0 already has a page from the boot malloc demo, so assert
     * the PAGE DELTA (+1), not an absolute page count. */
    int brk_ok = 0;
    unsigned int base = process_brk(0, 0);
    if (base) {
        struct heap_info before; process_heap_info(0, &before);
        unsigned int grown = process_brk(0, base + 4096);
        struct heap_info hi; process_heap_info(0, &hi);
        brk_ok = (grown == base + 4096 && hi.brk == grown
                  && hi.pages == before.pages + 1);
        process_brk(0, base);              /* shrink back, frees the page */
    }
    st_check("BRK grow/shrink", brk_ok);

    /* 6. SHM: shared page allocated and both processes alive. */
    char *sp = process_shm_page();
    struct proc_info p0, p1;
    process_info(0, &p0); process_info(1, &p1);
    st_check("SHM page + 2 procs", sp && p0.alive && p1.alive);

    /* 7. SCHED: both processes have been scheduled. */
    st_check("SCHED round-robin", p0.switches > 0 && p1.switches > 0);

    /* 8. Build 022: 地址空间隔离 —— 独立页目录/独立页表/不同物理页，
     * 跨空间写互不影响，共享页仍指向同一物理页。详见 `iso` 命令。 */
    st_check("ADDR SPACE ISOLATION", isolation_selftest());

    /* 9. Build 023: 进程生命周期结构一致性 + 零泄漏。
     *
     * 口径受 D3 约束：MAX_PROCESSES=2 启动即两槽常驻，不存在第 3 个空槽，
     * 所以这里不做「临时占一个槽 -> 退出 -> 回收 -> 断言 PMM 净变化 0」，
     * 改为断言**在任何状态下都成立的不变量**（启动态、退出态、崩溃重生后态
     * 都通过）。真退出路径由 tools/verify/boot_verify.py 发 exitbg / iso 2
     * 驱动验收，不进 selftest。
     */
    int lc_ok = 1;
    unsigned int lc_ex = 0, lc_rc = 0, lc_fs = 0, lc_empty = 0;
    unsigned int free_before = pmm_free_pages();
    process_lifecycle_stats(&lc_ex, &lc_rc, &lc_fs);
    for (int i = 0; i < MAX_PROCESSES; i++) {
        struct proc_info pi;
        struct proc_lifecycle lc;
        if (process_info(i, &pi) != 0 || process_lifecycle_info(i, &lc) != 0) {
            lc_ok = 0;
            continue;
        }
        /* 9.1 alive 必须严格等于 (state == PS_ALIVE)，两个视图不得分叉。 */
        if ((pi.alive != 0) != (pi.state == PS_ALIVE)) lc_ok = 0;
        if (lc.state != pi.state || lc.exit_code != pi.exit_code) lc_ok = 0;
        /* 9.2 PS_EMPTY 槽位必须零残留：私有页、堆页、saved_esp 全为 0。 */
        if (lc.state == PS_EMPTY) {
            lc_empty++;
            if (lc.private_phys || lc.heap_pages_used || lc.saved_esp) lc_ok = 0;
        }
        /* 9.3 非 EMPTY 槽位必须真的持有可调度上下文。 */
        if (lc.state == PS_ALIVE && !lc.saved_esp) lc_ok = 0;
    }
    /* 9.4 累计不变量（Build 024 推广）：每回收一个槽位，它要么仍是 EMPTY，
     *    要么已被 spawnbg 重新占用 —— reclaimed == lc_empty + spawned。
     *    Build 023 的 reclaimed == lc_empty 是 spawned==0 时的特例。
     *    另 exited >= reclaimed（崩溃重生只增 exited 不增 reclaimed）。 */
    if (lc_rc != lc_empty + process_lifecycle_spawned()) lc_ok = 0;
    if (lc_ex < lc_rc) lc_ok = 0;
    if (lc_fs != lc_empty) lc_ok = 0;
    /* 9.5 探针本身零副作用：前后 PMM 空闲页数必须一致。 */
    if (pmm_free_pages() != free_before) lc_ok = 0;
    st_check("PROC LIFECYCLE", lc_ok);

    kprint("  -------------------------\n", 28);
    kprint("  RESULT: ", 10);
    print_uint((unsigned int)st_pass);
    kprint(" passed, ", 9);
    print_uint((unsigned int)st_fail);
    kprint(" failed\n", 8);
}

/* ============================================================
 *  Build 022 (阶段 A1): `iso` —— 地址空间隔离探针。
 *
 *  只读页表 + 一次可复原的跨空间写。不是新能力，是把「每个进程
 *  有独立页表」从口头断言变成当场可看的数字：
 *    - 两个进程 CR3 / PDE0 页表 / 私有页物理页互不相同；
 *    - 同一 VA(0x60000) 在两个空间落到不同物理页，在内核空间仍是 identity；
 *    - 对照项：共享页 0xB0000 在两个空间指向同一物理页；
 *    - 行为项：切到 proc2 的空间写标记，proc1 同址读到的字节不变。
 * ============================================================ */
#define KPS(lit) kprint((lit), (unsigned int)(sizeof(lit) - 1))

static void cmd_iso(const char *arg, unsigned int arglen)
{
    struct iso_report r;
    int i;

    static const char title[] = "\n=== ADDRESS SPACE ISOLATION (Build 023) ===\n";
    KPS(title);

    /* Build 023（D5 更正）：`iso <pid>` —— 只看一个槽位。
     * 已回收（PS_EMPTY）时输出 space: destroyed，这是 exitbg 的验收判据。 */
    if (arg && arglen > 0) {
        unsigned int pid = 0;
        int bad = 0;
        for (unsigned int k = 0; k < arglen; k++) {
            if (arg[k] == ' ') continue;
            if (arg[k] < '0' || arg[k] > '9') { bad = 1; break; }
            pid = pid * 10u + (unsigned int)(arg[k] - '0');
            if (pid > 100u) { bad = 1; break; }
        }
        if (bad || pid == 0 || pid > (unsigned int)MAX_PROCESSES) {
            KPS("  Usage: iso [pid]  (pid = 1..");
            print_uint((unsigned int)MAX_PROCESSES);
            KPS(")\n");
            return;
        }
        {
            struct proc_info pi;
            if (process_info((int)(pid - 1), &pi) != 0) {
                KPS("  probe failed: space info unavailable\n");
                return;
            }
            KPS("  proc");
            print_uint(pid);
            if (pi.state == PS_EMPTY) {
                KPS("  state=EMPTY\n");
                KPS("  space: destroyed\n");
                return;
            }
            KPS(pi.state == PS_ALIVE ? "  state=ALIVE\n"
                                     : "  state=EXITED (awaiting reclaim)\n");
            {
                struct space_info si;
                if (process_space_info((int)(pid - 1), &si) == 0) {
                    KPS("  cr3=");
                    print_hex(si.cr3);
                    KPS("  pt=");
                    print_hex(si.pt0);
                    KPS("  va=");
                    print_hex(si.private_vaddr);
                    KPS(" -> pa=");
                    print_hex(si.private_phys);
                    KPS("\n");
                }
            }
        }
        return;
    }

    /* 全量探针要求两个槽位都在跑（Build 022 的前提）。exitbg 之后
     * proc2 的 pd/pt 已清零，isolation_probe() 会返回 -1；这里先说清楚
     * 原因，免得看到 "probe failed" 猜不出是槽位没了。 */
    {
        struct proc_info pa, pb;
        if (process_info(0, &pa) == 0 && process_info(1, &pb) == 0 &&
            (pa.state != PS_ALIVE || pb.state != PS_ALIVE)) {
            KPS("  full probe needs both slots ALIVE; use `iso <pid>` for one slot\n");
            return;
        }
    }

    if (isolation_probe(&r) != 0) {
        KPS("  probe failed: space info unavailable\n");
        return;
    }

    for (i = 0; i < 2; i++) {
        KPS("  proc");
        print_uint((unsigned int)(i + 1));
        KPS("  cr3=");
        print_hex(r.cr3[i]);
        KPS("  pt=");
        print_hex(r.pt0[i]);
        KPS("\n        va=");
        print_hex(r.priv_va);
        KPS(" -> pa=");
        print_hex(r.walk_pa[i]);
        KPS("  pte=");
        print_hex(r.priv_pte[i]);
        KPS("\n");
    }

    KPS("  kernel va=");
    print_hex(r.priv_va);
    KPS(" -> pa=");
    print_hex(r.kern_walk_pa);
    KPS(" (identity, supervisor)\n");

    KPS("  shm    va=");
    print_hex(r.shm_va);
    KPS(" -> pa=");
    print_hex(r.shm_pa[0]);
    KPS(" / ");
    print_hex(r.shm_pa[1]);
    KPS(" (same page)\n");

    KPS("  cross-write: proc2 wrote ");
    print_hex(r.probe_marker);
    KPS(", proc1 still ");
    print_hex(r.probe_after0);
    KPS("\n  restored proc2 byte -> ");
    print_hex(r.probe_restored);
    KPS(" (was ");
    print_hex(r.probe_backup1);
    KPS(")\n");

    KPS("  -------------------------\n");
    KPS("  RESULT: ");
    print_uint((unsigned int)(r.checks - r.failures));
    KPS(" passed, ");
    print_uint((unsigned int)r.failures);
    KPS(" failed\n");
    if (r.failures > 0) {
        KPS("  fail_mask=");
        print_hex(r.fail_mask);
        KPS("\n");
    }
}

/* Build 017: post a message into the single IPC slot.  `src` may be a user
 * pointer (validated) or a kernel buffer (from the command interpreter). */
static int ipc_send(unsigned int from_pid, const char *src, unsigned int len)
{
    if (!src || len == 0 || len > IPC_MSG_MAX) return -1;
    for (unsigned int i = 0; i < len; i++) ipc_mailbox.data[i] = src[i];
    ipc_mailbox.len = len;
    ipc_mailbox.from_pid = from_pid;
    ipc_mailbox.data[len] = 0;             /* NUL terminator (buffer is MAX+1 safe) */
    ipc_mailbox.valid = 1;
    return (int)len;
}

/* Build 017: drain the slot into a user buffer. Returns byte count (0=none). */
static int ipc_recv(char *dst, unsigned int maxlen)
{
    if (!ipc_mailbox.valid) return 0;
    unsigned int n = ipc_mailbox.len;
    if (n > maxlen) n = maxlen;
    for (unsigned int i = 0; i < n; i++) dst[i] = ipc_mailbox.data[i];
    ipc_mailbox.valid = 0;                 /* consume */
    return (int)n;
}

/* `ps`: dump the process table through kprint. */
static void cmd_ps(void)
{
    static const char hdr[] = "\n PID  ST  SWITCH  RS  FAULT  EIP      XC\n";
    unsigned int exited = 0, reclaimed = 0, free_slots = 0;

    kprint(hdr, sizeof(hdr) - 1);
    for (int i = 0; i < MAX_PROCESSES; i++) {
        struct proc_info pi;
        if (process_info(i, &pi) != 0) continue;
        kprint("  ", 2);
        print_uint((unsigned int)(i + 1));
        kprint(pi.is_current ? "  *" : "   ", 3);
        /* Build 023（D5 更正）：三态取代原来的 R/D 二态 ——
         *   R = 可调度，X = 已退出待回收，- = 槽位空闲（资源已交还）。 */
        if (pi.state == PS_ALIVE)       kprint(" R ", 3);
        else if (pi.state == PS_EXITED) kprint(" X ", 3);
        else                            kprint(" - ", 3);
        print_uint(pi.switches); kprint("  ", 2);
        print_uint(pi.respawns); kprint("  ", 2);
        print_uint(pi.fault_vec); kprint("  ", 2);
        print_uint(pi.fault_eip); kprint("  ", 2);
        /* 崩溃退出码是 0xFFFFFFFF，打十位数字没意义，用 -- 表示。 */
        if (pi.exit_code == PROC_EXIT_FAULT) kprint("--", 2);
        else print_uint(pi.exit_code);
        kprint("\n", 1);
    }

    /* Build 023（Q2 决议）：生命周期三项汇总放 ps 末尾。
     * 不塞进 stats —— stats 是 Build 015 的 syscall 审计表，
     * 进程计数混进去语义会串，且 EXIT 槽本就被 .do_exit 钉死为 0（D4）。 */
    process_lifecycle_stats(&exited, &reclaimed, &free_slots);
    kprint("  -------------------------\n", 28);
    kprint("  lifecycle: exited=", 20);
    print_uint(exited);
    kprint(" reclaimed=", 11);
    print_uint(reclaimed);
    kprint(" stk_free=", 10);
    print_uint(free_slots);
    kprint("/", 1);
    print_uint((unsigned int)MAX_PROCESSES);
    kprint("\n", 1);
}

/* `stats`: per-syscall call counts.  Names are fixed, never user strings. */
static void cmd_stats(void)
{
    static const char names[SYSCALL_AUDIT_SLOTS][10] = {
        "PRINT", "GETPID", "EXIT", "GETC", "PUTC", "EXEC",
        "LS", "CAT", "WRITE", "PS", "UPTIME", "STATS", "SEND", "RECV", "BRK",
        "SLEEP"
    };
    static const char title[] = "\nSYSCALL AUDIT (calls since boot)\n";
    kprint(title, sizeof(title) - 1);
    for (int i = 0; i < SYSCALL_AUDIT_SLOTS; i++) {
        if (!syscall_counts[i]) continue;
        kprint("  ", 2);
        const char *nm = names[i][0] ? names[i] : "?";
        unsigned int nlen = 0;
        while (nlen < 9 && nm[nlen]) nlen++;
        kprint(nm, nlen);
        kprint("  ", 2);
        print_uint(syscall_counts[i]);
        kprint("\n", 1);
    }
}

/* --- tiny command interpreter for the user shell (Build 011) --- */
static int str_eq(const char *a, const char *b, unsigned int n)
{
    for (unsigned int i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
        if (!b[i]) return 0;
    }
    return b[n] == 0;
}

/* Print an NGFS filename (up to FS_FILENAME_LEN chars) then a suffix. */
static void print_fname(const char *name, unsigned int maxlen)
{
    unsigned int n = 0;
    while (n < maxlen && name[n]) n++;
    if (kprint) kprint(name, n);
}

/* 无符号十进制打印，缓冲按 uint32 上限（10 位）定长，与业务常量无关。
 * 修复 E1：cmd_ls 原来用 char[8] 手工倒序攒数字，位数上限与 FS_* 隐式耦合。 */
static void print_dec(unsigned int v)
{
    char buf[10];
    int n = 0;
    if (!v) buf[n++] = '0';
    while (v && n < 10) { buf[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    for (int k = n - 1; k >= 0; k--) kprint(&buf[k], 1);
}

/* Build 012: list NGFS directory contents via the real fs_* API. */
static void cmd_ls(void)
{
    kprint("\n", 1);
    kprint("  Name         Size  Block\n", 26);
    kprint("  ----         ----  -----\n", 26);
    int count = 0;
    for (int i = 0; i < FS_MAX_FILES; i++) {
        struct fs_inode *in = fs_get_inode(i);
        if (in && (in->flags & FS_INODE_USED)) {
            kprint("  ", 2);
            print_fname(in->name, FS_FILENAME_LEN);
            kprint("  ", 2);
            /* Pad name field for alignment */
            unsigned int namelen = 0;
            while (namelen < FS_FILENAME_LEN && in->name[namelen]) namelen++;
            for (unsigned int p = namelen; p < FS_FILENAME_LEN; p++) kprint(" ", 1);
            /* size / block (decimal)
             * 修复 E1：原来用 char sz[8] / char b[8] 手工倒序攒数字，
             * 位数上限和 FS_* 常量是隐式耦合的（一旦块大小或块号变大就写越界）。
             * 改成 helper 用一个 uint32 定长缓冲（最多 10 位）打印。 */
            print_dec(in->size);
            kprint("     ", 5);
            print_dec(in->block);
            kprint("\n", 1);
            count++;
        }
    }
    char msg[40];
    int n = 0; const char *p = "  "; while (*p) msg[n++]=*p++;
    msg[n++]='0'+count; const char *q=" file(s)\n"; while(*q) msg[n++]=*q++;
    kprint(msg, n);
}

/* Build 012: cat a file given its NAME (no command prefix).
 * Returns 1 on success, 0 on error. */
static int do_cat(const char *name, unsigned int namelen)
{
    char fname[FS_FILENAME_LEN + 1];
    unsigned int n = namelen < FS_FILENAME_LEN ? namelen : FS_FILENAME_LEN;
    for (unsigned int i = 0; i < n; i++) fname[i] = name[i];
    fname[n] = 0;

    int fd = fs_lookup(fname);
    /* Build 013: fd 有效性 + 枚举合法性（fs_lookup 只会返回 -1 或 [0,FS_MAX_FILES)）*/
    if (fd < 0 || fd >= FS_MAX_FILES) {
        kprint("\ncat: ", 5); kprint(fname, n); kprint(": No such file\n", 15);
        return 0;
    }

    char buf[FS_MAX_FILESIZE + 1];
    int r = fs_read(fd, buf, FS_MAX_FILESIZE);
    if (r < 0) { kprint("\ncat: read error\n", 16); return 0; }
    kprint("\n", 1);
    kprint(buf, (unsigned int)r);
    kprint("\n", 1);
    return 1;
}

/* Build 012: write "name text" (name, space, text) into NGFS.
 * Returns 1 on success, 0 on error. */
static int do_write(const char *rest, unsigned int restlen)
{
    /* find the space separating filename and text */
    unsigned int split = 0;
    while (split < restlen && rest[split] != ' ') split++;
    if (split == 0 || split >= restlen) return 0;

    char fname[FS_FILENAME_LEN + 1];
    unsigned int n = split < FS_FILENAME_LEN ? split : FS_FILENAME_LEN;
    for (unsigned int i = 0; i < n; i++) fname[i] = rest[i];
    fname[n] = 0;

    const char *text = rest + split + 1;
    unsigned int textlen = restlen - split - 1;
    /* 修复 Y2：原来超长就直接截到 FS_MAX_FILESIZE 然后照常回 "Wrote N"，
     * 调用方（ring3 程序）无从知道后面半截被丢了 —— 静默数据丢失。
     * 现在明确报错并返回 0，由用户自己决定要不要切短再写。 */
    if (textlen > FS_MAX_FILESIZE) {
        static const char msg[] = "write: text too long, nothing written\n";
        kprint(msg, sizeof(msg) - 1);
        return 0;
    }

    int fd = fs_lookup(fname);
    if (fd < 0) fd = fs_create(fname);
    /* Build 013: enum 合法性 —— 越界索引一律拒绝，绝不进 fs_* */
    if (fd < 0 || fd >= FS_MAX_FILES) { kprint("\nwrite: cannot create file\n", 27); return 0; }

    int w = fs_write(fd, text, textlen);
    if (w < 0) { kprint("\nwrite: error\n", 14); return 0; }
    kprint("\nWrote ", 7);
    char num[8]; int k = 0; unsigned int v = (unsigned int)w;
    if (!v) num[k++]='0';
    while (v) { num[k++]='0'+(v%10); v/=10; }
    for (int j = k-1; j>=0; j--) kprint(&num[j], 1);
    kprint(" bytes to ", 10);
    kprint(fname, n);
    kprint("\n", 1);
    return 1;
}

static unsigned int sys_exec(const char *cmd, unsigned int len)
{
    if (!kprint) return 0;

    if (str_eq(cmd, "help", len)) {
        static const char s[] =
            "\nCommands: help  uname  ver  whoami  ls  cat <file>\n"
            "          write <file> <text>  echo <text>  killbg (respawn demo)\n"
            "          ps  uptime  stats  mem  shm  iso [pid]  selftest  sleep <ms>\n"
            "          exitbg (proc2 exits)  spawnbg (reuse its slot)\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    /* Build 013: `uname` / `uname -s` 输出产品名 "kuiheng"（不是厂牌）。 */
    /* 修复 Y1：原判定 (len>=4 && cmd[0..3]=="unam" && len>=6 && cmd[5]==' ')
     * 有三个毛病：① 没校验 cmd[4]，"unamX 任意" 也算 uname；
     * ② 偏移错一位 —— "uname -s" 的第 6 个字符是 '-'(cmd[5])，
     *    真正的空格在 cmd[4] 之后；③ len>=4 被 len>=6 完全覆盖，是死条件。
     * 正确写法：完整 5 字母 "uname"，且后面要么结束、要么空格再带参数。 */
    if (str_eq(cmd, "uname", len) ||
        (len >= 7 && cmd[0]=='u' && cmd[1]=='n' && cmd[2]=='a' &&
         cmd[3]=='m' && cmd[4]=='e' && cmd[5]==' ')) {
        static const char s[] = KH_SYSNAME "\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    if (str_eq(cmd, "ver", len)) {
        static const char s[] =
            "\n" KH_PRODUCT_CJK " " KH_PRODUCT_ASCII " " KH_VERSION
            " - Build 023 - ring3 shell + NGFS + respawn + audit + IPC + heap + shm + iso + selftest + sleep + lifecycle\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    if (str_eq(cmd, "whoami", len)) {
        static const char s[] = "\nuser@" KH_SYSNAME " (uid 1000, ring 3)\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    /* Build 015: observability commands. */
    if (str_eq(cmd, "ps", len)) { cmd_ps(); return 1; }
    if (str_eq(cmd, "mem", len)) { cmd_mem(); return 1; }
    if (str_eq(cmd, "shm", len)) { cmd_shm(); return 1; }
    /* Build 022: `iso` —— 地址空间隔离探针（阶段 A1）。
     * Build 023: 支持 `iso <pid>` 单槽视图，已回收槽位输出 space: destroyed。 */
    if (str_eq(cmd, "iso", len)) { cmd_iso(0, 0); return 1; }
    if (len >= 4 && cmd[0]=='i' && cmd[1]=='s' && cmd[2]=='o' && cmd[3]==' ') {
        cmd_iso(cmd + 4, len - 4);
        return 1;
    }
    /* Build 023（Q1 决议）：`exitbg` —— 让后台进程（proc2）主动退出并当场回收。
     * 这是 ADR-0004 第六节三项验证的驱动命令：退出后 `ps` 汇总行应见
     * exited=1 reclaimed=1，`iso 2` 应见 space: destroyed。
     * 注意：退出后 selftest 第 6/7 项（要求两个进程都在跑）不再成立，
     * 所以验收顺序必须 selftest 在前、exitbg 在后。 */
    if (str_eq(cmd, "exitbg", len)) {
        int r = process_terminate(1, 0);
        if (r == 1) {
            unsigned int ex = 0, rc = 0, fsl = 0;
            process_lifecycle_stats(&ex, &rc, &fsl);
            KPS("\nexitbg: proc2 -> PS_EXITED, space reclaimed\n");
            KPS("  lifecycle: exited=");
            print_uint(ex);
            KPS(" reclaimed=");
            print_uint(rc);
            KPS(" stk_free=");
            print_uint(fsl);
            KPS("/");
            print_uint((unsigned int)MAX_PROCESSES);
            KPS("\n");
        } else if (r == 0) {
            KPS("\nexitbg: proc2 already gone (nothing to do)\n");
        } else if (r == -2) {
            KPS("\nexitbg: refused - that is the current process\n");
        } else {
            KPS("\nexitbg: invalid pid\n");
        }
        return 1;
    }
    /* Build 024: `spawnbg` — reuse the PS_EMPTY slot freed by exitbg. */
    if (str_eq(cmd, "spawnbg", len)) {
        int r = process_spawn(1);
        if (r == 1) {
            unsigned int ex = 0, rc = 0, fsl = 0;
            process_lifecycle_stats(&ex, &rc, &fsl);
            KPS("\nspawnbg: proc2 -> PS_ALIVE (space rebuilt)\n");
            KPS("  lifecycle: exited=");
            print_uint(ex);
            KPS(" reclaimed=");
            print_uint(rc);
            KPS(" stk_free=");
            print_uint(fsl);
            KPS("/");
            print_uint((unsigned int)MAX_PROCESSES);
            KPS("\n");
        } else if (r == 0) {
            KPS("\nspawnbg: proc2 already ALIVE (nothing to do)\n");
        } else {
            KPS("\nspawnbg: cannot spawn proc2 (slot busy or alloc failed)\n");
        }
        return 1;
    }
    if (str_eq(cmd, "selftest", len)) { cmd_selftest(); return 1; }
    /* Build 021: `sleep <ms>` — decimal argument, capped by SYS_SLEEP. */
    if (len >= 6 && cmd[0]=='s' && cmd[1]=='l' && cmd[2]=='e' &&
        cmd[3]=='e' && cmd[4]=='p' && cmd[5]==' ') {
        unsigned int ms = 0;
        for (unsigned int i = 6; i < len; i++) {
            if (cmd[i] < '0' || cmd[i] > '9') { ms = 0; break; }
            if (ms > 500) { ms = 6000; break; }     /* overflow guard */
            ms = ms * 10 + (unsigned int)(cmd[i] - '0');
        }
        if (ms > 0 && ms <= 5000) {
            kprint("\nsleep ", 7);
            print_uint(ms);
            kprint("ms ...", 6);
            /* NOTE: timer_ticks is frozen here — int 0x80 gates clear IF,
             * so no IRQ0 fires during the syscall.  Don't print an elapsed
             * value from it; verify the pause with an external wall clock. */
            sys_sleep_ms(ms);
            kprint(" done\n", 6);
        } else {
            kprint("\nUsage: sleep <ms> (1..5000)\n", 29);
        }
        return 1;
    }
    if (str_eq(cmd, "stats", len)) { cmd_stats(); return 1; }
    /* Build 017: `say <text>` posts a message to the IPC slot.  cmd points at
     * the shell's validated user line; strip the "say " prefix. */
    if (len >= 4 && cmd[0]=='s' && cmd[1]=='a' && cmd[2]=='y' && cmd[3]==' ') {
        int r = ipc_send((unsigned int)process_current_pid(), cmd + 4, len - 4);
        if (r > 0) {
            kprint("\n[IPC] posted: ", 15);
            kprint(cmd + 4, len - 4);
            kprint("\n", 1);
        } else {
            kprint("\n[IPC] mailbox full or empty message\n", 37);
        }
        return 1;
    }
    if (str_eq(cmd, "uptime", len)) {
        kprint("\nup ", 4);
        print_uint(timer_ticks / 100u);
        kprint("s\n", 2);
        return 1;
    }
    /* Build 013 验收 / Build 014 自愈演示：让后台进程下一次运行时 #PF。
     * Build 014 起它会被内核隔离并自动重生，watch 状态行的 rs= 计数。 */
    if (str_eq(cmd, "killbg", len)) {
        if (process_inject_fault(1)) {
            static const char s[] =
                "\nkillbg: fault injected into proc1 - watch rs= auto-respawn\n";
            kprint(s, sizeof(s) - 1);
        } else {
            static const char s[] = "\nkillbg: proc1 not injectable right now\n";
            kprint(s, sizeof(s) - 1);
        }
        return 1;
    }
    if (str_eq(cmd, "ls", len)) { cmd_ls(); return 1; }
    if (len >= 4 && cmd[0]=='c' && cmd[1]=='a' && cmd[2]=='t' && cmd[3]==' ') {
        return do_cat(cmd + 4, len - 4);
    }
    if (len >= 6 && cmd[0]=='w' && cmd[1]=='r' && cmd[2]=='i' && cmd[3]=='t' && cmd[4]=='e' && cmd[5]==' ') {
        return do_write(cmd + 6, len - 6);
    }
    if (len >= 5 && cmd[0]=='e' && cmd[1]=='c' && cmd[2]=='h' && cmd[3]=='o' && cmd[4]==' ') {
        kprint("\n", 1);
        kprint(cmd + 5, len - 5);
        kprint("\n", 1);
        return 1;
    }
    if (len > 0) {
        static const char s[] = "\nUnknown command. Type 'help'.\n";
        kprint(s, sizeof(s) - 1);
        return 0;
    }
    return 0;
}

/* sched.c provides the IDT gate installer */
/* Assembly-provided helpers (in syscall_asm.asm) */
extern void syscall_stub(void);              /* int 0x80 handler entry */
/* 修复 Y3：第三个参数是进 ring3 后的 EFLAGS。
 * 原实现把 EFLAGS 写死成 0x002（IF=0），于是这条路径进去的 ring3 任务
 * 关中断跑 —— 与 build_initial_frame 给的 0x202 不一致，时钟抢占失效。 */
extern void switch_to_user(unsigned int user_eip, unsigned int user_esp,
                           unsigned int user_eflags);

/* 0xEE = present, DPL3, 32-bit interrupt gate (callable from ring 3). */
#define IDT_GATE_DPL3 0xEE

void syscall_init(void)
{
    /* Install int 0x80 as a DPL=3 interrupt gate so ring 3 can invoke it. */
    idt_set_gate(0x80, (unsigned int)(unsigned long)syscall_stub,
                 KERNEL_CS, IDT_GATE_DPL3);
    /* CRITICAL: actually load the IDT into the CPU.  Without lidt the
     * user-mode int 0x80 hits the BIOS/stale IDT -> #GP(0x402). */
    idt_load();
}

/* Build 008: validate that a userspace-supplied buffer really belongs to
 * the user address space.  Prevents ring 3 from tricking the kernel into
 * reading/writing arbitrary kernel memory through a syscall. */
/* Build 013: one whitelisted user range, checked without pointer
 * arithmetic overflow.  Returns 1 if [ptr, ptr+len) lies inside
 * [base, base+0x1000). */
static int range_ok(unsigned int base, unsigned int ptr, unsigned int len)
{
    if (ptr < base) return 0;                   /* below the range */
    if (len > 0x1000u) return 0;                /* longer than a page */
    /* ptr >= base, so (ptr - base) cannot underflow, and
     * (ptr - base) + len <= 0x1000 cannot overflow 32 bits (len <= 0x1000). */
    return (ptr - base) + len <= 0x1000u;
}

/* Build 013 boot fix: ring3 shell 的 prompt/cmdline 所在页由链接脚本
 * 的 .userdata 段决定（kh_user_data_start/end），不再写死 0x12000。
 * 内核代码一长，页号就会变，写死的那份白名单会把 ring3 自己的缓冲区
 * 判成非法 -> SYS_PRINT 直接 EFAULT、SYS_EXEC 永远拒绝。 */
extern char kh_user_text_start[], kh_user_text_end[];   /* .usertext（ring3 代码段） */
extern char kh_user_data_start[], kh_user_data_end[];   /* .userdata（prompt / cmdline） */

/* 安全修复 S2：按「段的真实起止」判定，而不是按页枚举。
 * 原实现把 [kh_user_data_start 所在页, kh_user_data_end) 逐页试，只要有
 * 一页 range_ok 就放行；.userdata 只有 prompt + cmdline，段尾之后同一页
 * 紧接 .bss（supervisor-only），于是"按页成立"等于把内核 .bss 一起授权。
 * 现在要求 [ptr, ptr+len) 完整落在段内（起止都未对齐，按字节算）。 */
static int in_segment(char *seg_start, char *seg_end, unsigned int ptr, unsigned int len)
{
    unsigned int s = (unsigned int)(unsigned long)seg_start;
    unsigned int e = (unsigned int)(unsigned long)seg_end;
    if (e <= s) return 0;                       /* 空段（例如 .usertext 未生成） */
    if (ptr < s) return 0;
    return (ptr - s) + len <= (e - s);          /* ptr >= s，不会下溢 */
}

int syscall_valid_user_range(unsigned int ptr, unsigned int len)
{
    /* Build 013: hard limits first — a syscall may never ask the kernel
     * to touch more than one page, and the length must not wrap. */
    if (len == 0) return 1;
    if (len > SYSCALL_MAX_LEN) return 0;
    if (ptr > 0xFFFFFFFFu - len) return 0;      /* ptr + len wraps */

    /* A buffer that spans two pages is rejected even if both pages are
     * user-accessible: the second page is not validated here, so allowing
     * it would let a user process read/write past the end of its own
     * mapping (e.g. straight into the kernel stack page). */
    if ((ptr & 0xFFFu) + len > 0x1000u) return 0;

    /* 安全修复 S1/S2：用户代码段与用户数据段改为按链接器符号判定，
     * 不再用 0x10000 / 0x11000 / 0x12000 这些硬编码页号。 */
    return in_segment(kh_user_text_start, kh_user_text_end, ptr, len)
        || in_segment(kh_user_data_start, kh_user_data_end, ptr, len)
        || range_ok(USER_STACK_BASE,      ptr, len)
        || range_ok(USER_STACK_TOP - 0x1000u, ptr, len)   /* 用户栈第二页 */
        || range_ok(PROC_PRIVATE_VADDR,   ptr, len)
        /* Build 018: heap window.  Not-yet-brk'd pages are unmapped in the
         * user PT, so a pointer there #PFs for kernel too — no privilege leak. */
        || (ptr >= USER_HEAP_VADDR && (ptr + len - 1) < USER_HEAP_VADDR + USER_HEAP_MAX);
}

unsigned int syscall_dispatch(unsigned int num, unsigned int a,
                              unsigned int b, unsigned int c)
{
    (void)c;
    /* Build 015: audit every call before dispatch (including unknown ones). */
    if (num < SYSCALL_AUDIT_SLOTS) syscall_counts[num]++;

    switch (num) {
    case SYS_PRINT:
        /* Reject pointers that escape the user address space.  Returning
         * 0xFFFFFFFF signals an error to the caller without dereferencing
         * the bad pointer (which could be VGA, kernel data, or a page table). */
        if (!syscall_valid_user_range(a, b)) {
            return SYS_EFAULT;                  /* -EFAULT: bad user buffer */
        }
        if (kprint) kprint((const char *)a, b);
        return b;

    case SYS_GETPID:
        /* R4: 这里原来返回 sched.c 的 current_task（ring0 内核任务下标），
         * 而 int 0x80 的调用方永远是 ring3 用户进程，两者不是一回事 ——
         * 内核任务下标在用户进程跑的时候恒为 0，于是 GETPID 无论谁调用都回 0。
         * 改成返回"真正的调用者"：process.c 里记录的在跑进程号，1 起算
         * （proc0 = shell = 1，proc1 = bg = 2）。只读访问器，不改调度决策。 */
        return (unsigned int)process_current_pid();

    case SYS_GETC:
        /* Non-blocking: returns 0 when no key is pending. */
        return (unsigned char)keyboard_getc();

    case SYS_PUTC:
        /* EBX holds the character VALUE (not a pointer). Terminal-aware. */
        if (kputc) kputc((char)(a & 0xFF));
        return 1;

    case SYS_EXEC:
        /* Kernel-side command interpreter (the shell hands us the line). */
        if (!syscall_valid_user_range(a, b)) return SYS_EFAULT;
        if (b > CMDLINE_MAX) return SYS_EINVAL;   /* 长度上限 */
        return sys_exec((const char *)a, b);

    case SYS_LS:
        /* List NGFS directory (kernel prints directly). */
        cmd_ls();
        return 1;

    case SYS_CAT:
        /* EBX = user filename, ECX = namelen. */
        if (!syscall_valid_user_range(a, b)) return SYS_EFAULT;
        if (b == 0 || b > FS_FILENAME_LEN) return SYS_EINVAL;  /* 枚举/长度 */
        return do_cat((const char *)a, b);

    case SYS_WRITE:
        /* EBX = user "name text" buffer, ECX = len. */
        if (!syscall_valid_user_range(a, b)) return SYS_EFAULT;
        if (b == 0 || b > FS_FILENAME_LEN + 1 + FS_MAX_FILESIZE) return SYS_EINVAL;
        return do_write((const char *)a, b);

    case SYS_PS:
        cmd_ps();
        return 0;

    case SYS_UPTIME:
        /* timer_ticks is the PIT 100Hz counter since boot. */
        return timer_ticks / 100u;

    case SYS_STATS:
        cmd_stats();
        return 0;

    case SYS_SEND:
        /* EBX = user msg ptr, ECX = len.  Validate before kernel reads it. */
        if (!syscall_valid_user_range(a, b)) return SYS_EFAULT;
        {
            int r = ipc_send((unsigned int)process_current_pid(), (const char *)a, b);
            return (r < 0) ? SYS_EINVAL : (unsigned int)r;
        }

    case SYS_RECV:
        /* EBX = user buf, ECX = maxlen.  Validate before kernel writes it. */
        if (!syscall_valid_user_range(a, b)) return SYS_EFAULT;
        return (unsigned int)ipc_recv((char *)a, b);

    case SYS_BRK:
        /* EBX = newbrk (0 = query).  process_brk operates on THIS pid. */
        return process_brk(process_current_pid() - 1, a);

    case SYS_SLEEP:
        /* EBX = milliseconds.  Cap at 5000 to avoid a runaway busy-loop. */
        if (a == 0) return 0;
        if (a > 5000) return SYS_EINVAL;
        sys_sleep_ms(a);
        return a;

    case SYS_EXIT:
        /* Build 023（D1 更正）：本分支**不可达**，不是"执行了但没回收"。
         * syscall_asm.asm 的 syscall_stub 在 `call syscall_dispatch` 之前
         * 就用 `cmp esi, 2 / je .do_exit` 把 SYS_EXIT 截走了，真正的退出
         * 语义在 .do_exit -> process_exit_current() 里。保留此分支只为
         * syscall 编号表完整；返回 0 不代表"退出成功"，而是永远没有
         * 调用者能看到这个值（这也是 `stats` 的 EXIT 槽恒为 0 的原因）。 */
        return 0;

    default:
        return SYS_ENOSYS;      /* unknown syscall number */
    }
}

/* Common launcher used by both builds.  Switches to the given address
 * space (CR3) then irets into the shared ring3 user program. */
void syscall_launch_process(int idx)
{
    /* Kernel stack for ring3->ring0 transitions (same for all processes). */
    tss_set_kernel_stack(0x90000, KERNEL_DS);

    /* Load this process's page directory -> its private page mapping. */
    process_switch(idx);

    /* Dedicated user stack (every process maps this page for ring3).
     * 保持原有语义：ESP 从 0x94000 起向下长，用 0x93000 那一页。 */
    unsigned int user_stack_top = USER_STACK_BASE + 0x1000u;

    /* IF=1：PIC 在 kernel.c 里已重映射、中断已开，与 build_initial_frame
     * 的 0x202 保持一致，ring3 任务可被时钟抢占。 */
    switch_to_user((unsigned int)(unsigned long)user_program, user_stack_top, 0x202u);
}

void syscall_launch_user(void)
{
    syscall_launch_process(0);
}

