/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - System call interface
 *  Build 008: Process isolation + syscall argument validation
 *
 *  User <-> kernel ABI:
 *    EAX = syscall number
 *    EBX = arg1
 *    ECX = arg2
 *    EDX = arg3
 *    int 0x80
 *    result returned in EAX
 * ============================================================ */
#ifndef NG_SYSCALL_H
#define NG_SYSCALL_H

/* Syscall numbers */
#define SYS_PRINT   0          /* EBX = char* str, ECX = length */
#define SYS_GETPID  1          /* returns current task id */
#define SYS_EXIT    2          /* EBX = exit code - do not return */
#define SYS_GETC    3          /* returns next keyboard char (0 = none) */
#define SYS_PUTC    4          /* EBX = char value -> echo one char */
#define SYS_EXEC    5          /* EBX = char* cmdline, ECX = len -> run command */
#define SYS_LS      6          /* list NGFS directory (kernel prints) */
#define SYS_CAT     7          /* EBX = char* name, ECX = namelen -> print file */
#define SYS_WRITE   8          /* EBX = char* "name text", ECX = len -> write file */
#define SYS_PS      9          /* print process table */
#define SYS_UPTIME 10          /* returns uptime in seconds */
#define SYS_STATS  11          /* print syscall audit counters */
#define SYS_SEND   12          /* EBX = char* msg, ECX = len -> post to IPC slot */
#define SYS_RECV   13          /* EBX = char* buf, ECX = maxlen -> bytes, 0=none */
#define SYS_BRK    14          /* EBX = newbrk (0=query) -> resulting brk, 0=err */
#define SYS_SLEEP  15          /* EBX = milliseconds -> busy-wait sleep (min duration) */

/* ============================================================
 *  Build 013: 统一错误返回
 *  所有对用户态的错误返回都用 -errno（32 位补码），不再混用
 *  0xFFFFFFFF / 0xFFFFFFFE 这类魔法值。
 * ============================================================ */
#define SYS_EPERM   ((unsigned int)-1)     /* -EPERM    */
#define SYS_EFAULT  ((unsigned int)-14)    /* -EFAULT   越界/不可访问的用户指针 */
#define SYS_EINVAL  ((unsigned int)-22)    /* -EINVAL   非法参数 */
#define SYS_ENOSYS  ((unsigned int)-38)    /* -ENOSYS  未知系统调用号 */

/* 单个参数的长度上限：一轮 syscall 最多搬运一页。 */
#define SYSCALL_MAX_LEN   0x1000u

/* 一次调用的合法参数区间数上限（防止枚举被滥用）。 */
#define SYSCALL_MAX_RANGES 8

/* 命令行长度的硬上限（与 syscall_asm.asm 里 `cmdline times 64` 一致）。 */
#define CMDLINE_MAX       64

/* --- User address-space layout ---
 * 安全修复 S1/S2：用户代码段与用户数据段的位置**不再硬编码**。
 * 它们由 linker.ld 单独成段并导出符号：
 *   .usertext -> kh_user_text_start / kh_user_text_end（ring3 只读）
 *   .userdata -> kh_user_data_start / kh_user_data_end（ring3 可读写）
 * 页权限统一由 process.c 的 user_page_pte_flags() 给出。
 * 下面只剩栈地址仍是常量（栈是运行期约定，不是镜像布局）。 */
#define USER_STACK_BASE  0x93000u
#define USER_STACK_TOP   0x95000u

/* Validate that [ptr, ptr+len) lies entirely within user-accessible pages.
 * Returns 1 if valid, 0 if the pointer escapes into kernel space. */
int syscall_valid_user_range(unsigned int ptr, unsigned int len);

/* Install the int 0x80 gate in the IDT (must be called after idt_init). */
void syscall_init(void);

/* C dispatcher called from assembly syscall stub.
 * Returns the value placed in EAX on return to user mode. */
unsigned int syscall_dispatch(unsigned int num, unsigned int a,
                              unsigned int b, unsigned int c);

/* Register a print callback so sys_print can output without depending
 * on kernel.c internals. */
typedef void (*print_fn)(const char *, unsigned int);
void syscall_set_print(print_fn fn);

/* Single-character output callback (terminal-aware: handles \n and \b). */
typedef void (*putc_fn)(char);
void syscall_set_putc(putc_fn fn);

/* The user-mode demo entry (assembly, runs in ring 3). */
extern void user_program(void);

/* Launch the ring 3 demo. Never returns to the caller in the normal sense
 * (the user program eventually calls SYS_EXIT which jumps back to kernel). */
void syscall_launch_user(void);

/* Build 009: switch to process idx's CR3 and iret into the ring3 program. */
void syscall_launch_process(int idx);

#endif
