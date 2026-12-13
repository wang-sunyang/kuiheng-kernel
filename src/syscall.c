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
#include "version.h"

/* Print callback provided by the kernel (VGA output). */
static print_fn kprint = 0;
static putc_fn  kputc  = 0;

void syscall_set_print(print_fn fn) { kprint = fn; }
void syscall_set_putc(putc_fn fn)  { kputc = fn; }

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
            /* size (decimal) */
            char sz[8]; int n = 0; unsigned int v = in->size;
            if (!v) sz[n++] = '0';
            while (v) { sz[n++] = '0' + (v % 10); v /= 10; }
            for (int k = n - 1; k >= 0; k--) kprint(&sz[k], 1);
            kprint("     ", 5);
            char b[8]; int m = 0; v = in->block;
            if (!v) b[m++] = '0';
            while (v) { b[m++] = '0' + (v % 10); v /= 10; }
            for (int k = m - 1; k >= 0; k--) kprint(&b[k], 1);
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
    if (textlen > FS_MAX_FILESIZE) textlen = FS_MAX_FILESIZE;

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
            "          write <file> <text>  echo <text>  killbg\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    /* Build 013: `uname` / `uname -s` 输出产品名 "kuiheng"（不是厂牌）。 */
    if (str_eq(cmd, "uname", len) ||
        (len >= 4 && cmd[0]=='u' && cmd[1]=='n' && cmd[2]=='a' && cmd[3]=='m' &&
         len >= 6 && cmd[5]==' ')) {
        static const char s[] = KH_SYSNAME "\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    if (str_eq(cmd, "ver", len)) {
        static const char s[] =
            "\n" KH_PRODUCT_CJK " " KH_PRODUCT_ASCII " " KH_VERSION
            " - Build 013 - ring3 shell + NGFS file commands\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    if (str_eq(cmd, "whoami", len)) {
        static const char s[] = "\nuser@" KH_SYSNAME " (uid 1000, ring 3)\n";
        kprint(s, sizeof(s) - 1);
        return 1;
    }
    /* Build 013 验收用：让后台进程下一次运行时空指针崩溃（#PF），
     * 证明用户态崩溃只杀进程、shell 存活。 */
    if (str_eq(cmd, "killbg", len)) {
        if (process_inject_fault(1)) {
            static const char s[] = "\nkillbg: process 1 will fault on its next slice\n";
            kprint(s, sizeof(s) - 1);
        } else {
            static const char s[] = "\nkillbg: process 1 already dead\n";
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
extern void switch_to_user(unsigned int user_eip, unsigned int user_esp);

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
extern char kh_user_data_start[], kh_user_data_end[];

static int user_data_ok(unsigned int ptr, unsigned int len)
{
    unsigned int s = (unsigned int)(unsigned long)kh_user_data_start & ~0xFFFu;
    unsigned int e = (unsigned int)(unsigned long)kh_user_data_end;
    for (unsigned int p = s; p < e; p += 0x1000u) {
        if (range_ok(p, ptr, len)) return 1;
    }
    return 0;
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

    return range_ok(USER_CODE_PAGE,    ptr, len)
        || range_ok(USER_DATA_PAGE,    ptr, len)
        || range_ok(USER_DATA_PAGE2,   ptr, len)
        || range_ok(USER_STACK_BASE,   ptr, len)
        || range_ok(PROC_PRIVATE_VADDR, ptr, len)
        || user_data_ok(ptr, len);          /* Build 013 boot fix */
}

unsigned int syscall_dispatch(unsigned int num, unsigned int a,
                              unsigned int b, unsigned int c)
{
    (void)c;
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

    case SYS_EXIT:
        /* The assembly stub handles the actual ring3->ring0 return.
         * We simply mark the current task as finished here. */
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

    /* Dedicated user stack virtual address (mapped user in every process). */
    unsigned int user_stack_top = 0x94000;

    switch_to_user((unsigned int)(unsigned long)user_program, user_stack_top);
}

void syscall_launch_user(void)
{
    syscall_launch_process(0);
}

