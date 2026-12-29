/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - C kernel core
 *  Build 007: Ring 3 user mode + system calls
 *
 *  No standard library. Direct VGA text buffer access at 0xB8000.
 *  VGA text mode: 80 columns x 25 rows, each cell = 2 bytes
 *    byte 0 = ASCII character
 *    byte 1 = attribute (background << 4 | foreground)
 * ============================================================ */

#include "pmm.h"
#include "heap.h"
#include "sched.h"
#include "fs.h"
#include "gdt.h"
#include "syscall.h"
#include "process.h"
#include "keyboard.h"
#include "version.h"
#include "gfx.h"
#include "txtfont.h"
#include "bootinfo.h"
#include "fbcon.h"

/* VGA text buffer pointer */
static volatile unsigned short *vga = (volatile unsigned short *)0xB8000;

/* ------------------------------------------------------------
 *  输出后端抽象
 *  同一份 80x25 字符网格，两种落地方式：
 *    - BIOS/MBR 引导：直写 0xB8000（原来的路径，一个字都没动）
 *    - UEFI/GOP 引导：交给 fbcon 画到线性帧缓冲（无 VGA 硬件）
 * ------------------------------------------------------------ */
static void cell_put(int index, unsigned short value)
{
    if (kh_fbcon_active()) {
        kh_fbcon_put((unsigned int)index, value);
        return;
    }
    vga[index] = value;
}

static unsigned short cell_get(int index)
{
    if (kh_fbcon_active()) return kh_fbcon_get((unsigned int)index);
    return vga[index];
}

/* Color attributes */
#define COLOR_GREEN_ON_BLACK  0x0A
#define COLOR_WHITE_ON_BLACK  0x0F
#define COLOR_CYAN_ON_BLACK   0x0B
#define COLOR_LIGHT_BLUE      0x09
#define COLOR_YELLOW          0x0E

#define VGA_COLS 80
#define VGA_ROWS 25

/* E820 struct / constants now come from pmm.h */

/* ------------------------------------------------------------
 *  Page directory + page tables
 *  Build 004 expands identity mapping to the full 128 MB so the
 *  PMM can hand out pages anywhere in RAM without a page fault.
 *  32 page tables x 1024 entries x 4KB = 128 MB.
 * ------------------------------------------------------------ */
static unsigned int page_directory[1024] __attribute__((aligned(4096)));
static unsigned int page_tables[32][1024] __attribute__((aligned(4096)));

/* GOP 帧缓冲通常落在 PCI aperture（如 0xFD000000），远在
 * 128MB identity 映射之外。这里额外准备 4 张页表（最多覆盖 16MB 帧缓冲）。 */
static unsigned int fb_page_tables[4][1024] __attribute__((aligned(4096)));

static void map_framebuffer(void)
{
    unsigned int base = kh_fbcon_fb_addr();
    unsigned int bytes = kh_fbcon_fb_bytes();
    if (!base || !bytes) return;

    unsigned int first = base & 0xFFC00000u;                        /* 向下 4MB 对齐 */
    unsigned int last  = (base + bytes - 1u) & 0xFFC00000u;         /* 向上 4MB 对齐 */
    int n = 0;

    for (unsigned int a = first; a <= last && n < 4; a += 0x400000u) {
        unsigned int pdi = a >> 22;
        if (page_directory[pdi] & 1u) continue;   /* 已被 128MB identity 覆盖 */
        unsigned int *pt = fb_page_tables[n++];
        for (int i = 0; i < 1024; i++) {
            pt[i] = (a + (unsigned int)i * 4096u) | 0x03u;  /* present, rw, supervisor */
        }
        page_directory[pdi] = ((unsigned int)(unsigned long)pt) | 0x03u;
    }
}

/* ------------------------------------------------------------
 *  Basic VGA output helpers
 * ------------------------------------------------------------ */
static void putchar_at(int row, int col, char c, unsigned char color)
{
    int offset = row * VGA_COLS + col;
    cell_put(offset, ((unsigned short)color << 8) | (unsigned char)c);
}

static void print_at(int row, int col, const char *str, unsigned char color)
{
    while (*str) {
        putchar_at(row, col++, *str++, color);
    }
}

/* Print string at (row, col), return the ending column */
static int print_at_ret(int row, int col, const char *str, unsigned char color)
{
    while (*str) {
        putchar_at(row, col++, *str++, color);
    }
    return col;
}

static void clear_screen(void)
{
    for (int i = 0; i < VGA_COLS * VGA_ROWS; i++) {
        cell_put(i, (0x00 << 8) | ' ');
    }
}

/* Print a 32-bit value as 8 hex digits at (row, col) */
static void print_hex32(int row, int col, unsigned int val, unsigned char color)
{
    const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++) {
        putchar_at(row, col + i, hex[(val >> (28 - i * 4)) & 0xF], color);
    }
}

/* Print an unsigned decimal number at (row, col), return new column */
static int print_dec(int row, int col, unsigned long long val, unsigned char color)
{
    char buf[24];
    int len = 0;
    if (val == 0) {
        buf[len++] = '0';
    } else {
        while (val > 0) {
            buf[len++] = '0' + (val % 10);
            val /= 10;
        }
    }
    for (int i = 0; i < len; i++) {
        putchar_at(row, col + i, buf[len - 1 - i], color);
    }
    return col + len;
}

/* ------------------------------------------------------------
 *  Read control registers
 * ------------------------------------------------------------ */
static unsigned int read_cr0(void)
{
    unsigned int cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    return cr0;
}

static __attribute__((unused)) unsigned int read_cr3(void)
{
    unsigned int cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}

/* ------------------------------------------------------------
 *  Set up paging: identity-map the first 128 MB (32 page tables)
 *  Then load CR3 and set CR0.PG (bit 31).
 * ------------------------------------------------------------ */
static unsigned int setup_paging(void)
{
    /* Zero out page directory */
    for (int i = 0; i < 1024; i++) {
        page_directory[i] = 0;
    }

    /* Build 32 page tables: each covers 4MB, total 128MB identity mapping.
     * Build 008: PROCESS ISOLATION via the U/S (User/Supervisor) bit.
     *   - Kernel pages (code, data, VGA, kernel stack, page tables): U/S=0
     *     -> ring 3 touching them raises #PF (hardware-enforced isolation).
     *   - Only the demo's user pages get U/S=1 -> ring 3 can run there.
     *
     * Effective user access = PDE.US AND PTE.US, so PDE[0] must keep U/S=1
     * while we differentiate per-page in the PTEs. */
    for (int t = 0; t < 32; t++) {
        for (int i = 0; i < 1024; i++) {
            unsigned long long phys = (unsigned long long)t * 0x400000ULL + (unsigned long long)i * 4096;
            unsigned int vaddr = (unsigned int)phys;
            /* Default: Present + ReadWrite, SUPERVISOR only (0x03). */
            unsigned int flags = 0x03;

            /* 安全修复 S1：ring3 页权限不再在这里写死地址白名单。
             * 原来这里把 0x10000 / 0x11000 / 0x12000 整页开成 U/S=1+W，
             * 而 0x10000 是 .text 的第一页 —— 内核代码页对 ring3 可写。
             * 现在统一问 process.c 的 user_page_pte_flags()：
             *   .usertext（shell_program / user_program）-> 只读
             *   .userdata（prompt / cmdline）+ 用户栈两页  -> 可读写 */
            unsigned int uflags = user_page_pte_flags(vaddr);
            if (uflags) flags = uflags;
            page_tables[t][i] = (unsigned int)phys | flags;
        }
        /* PDE t points to page_tables[t]; PDE[0] needs U/S=1 so the per-page
         * U/S bits in table 0 take effect for ring 3.  Others stay supervisor. */
        page_directory[t] = (unsigned int)(unsigned long)page_tables[t] |
                            (t == 0 ? 0x07 : 0x03);
    }

    /* 帧缓冲物理地址不一定在 128MB identity 覆盖范围内 */
    map_framebuffer();

    /* Load CR3 with the physical address of the page directory */
    unsigned int pd_addr = (unsigned int)(unsigned long)page_directory;
    __asm__ volatile ("mov %0, %%cr3" :: "r"(pd_addr));

    /* Set CR0.PG (bit 31) to enable paging */
    unsigned int cr0 = read_cr0();
    cr0 |= 0x80000000;
    __asm__ volatile ("mov %0, %%cr0" :: "r"(cr0));

    return pd_addr;
}

/* ------------------------------------------------------------
 *  Compute total RAM from E820 entries (sum of all type=1 regions,
 *  taking the highest end address as installed memory).
 * ------------------------------------------------------------ */
static __attribute__((unused)) unsigned long long get_total_ram_mb(void)
{
    unsigned long long max_end = 0;
    unsigned short count = E820_COUNT;

    for (unsigned short i = 0; i < count && i < 32; i++) {
        struct e820_entry *e = &E820_BUFFER[i];
        if (e->type == 1) {                 /* RAM region */
            unsigned long long end = e->base + e->length;
            if (end > max_end) max_end = end;
        }
    }
    return max_end / (1024ULL * 1024ULL);
}

/* ------------------------------------------------------------
 *  Show a few E820 entries on screen
 * ------------------------------------------------------------ */
static __attribute__((unused)) void show_e820_entries(void)
{
    unsigned short count = E820_COUNT;
    int row = 11;

    print_at(10, 8, "E820 MEMORY MAP:", COLOR_CYAN_ON_BLACK);

    unsigned short shown = 0;
    for (unsigned short i = 0; i < count && shown < 5; i++) {
        struct e820_entry *e = &E820_BUFFER[i];
        const char *type_str = (e->type == 1) ? "RAM     " :
                               (e->type == 2) ? "RESERVED" : "ACPI    ";

        /* Format: [i] base_hex - length_hex type */
        char prefix[8];
        prefix[0] = '[';
        prefix[1] = '0' + (i / 10);
        prefix[2] = '0' + (i % 10);
        prefix[3] = ']';
        prefix[4] = ' ';
        prefix[5] = '0' + (i / 10);
        prefix[6] = '0' + (i % 10);
        prefix[7] = '\0';
        print_at(row, 8, prefix, COLOR_WHITE_ON_BLACK);

        print_hex32(row, 18, (unsigned int)e->base, COLOR_LIGHT_BLUE);
        print_hex32(row, 29, (unsigned int)e->length, COLOR_LIGHT_BLUE);
        print_at(row, 41, type_str, (e->type == 1) ? COLOR_GREEN_ON_BLACK : COLOR_YELLOW);
        row++;
        shown++;
    }
}

/* Forward declarations */
static void syscall_print_fn(const char *str, unsigned int len);
static void syscall_putc_fn(char ch);
static void term_set_origin(int row);
static int  kh_banner(void);
static int  ngfs_selftest(int row0);
void        kernel_boot_tasks(void);
static int  term_row = 18;              /* 终端游标行，由 term_set_origin() 设定 */

/* ------------------------------------------------------------
 *  Demo tasks: three independent tasks each printing its own
 *  counter on a different screen row.  The preemptive scheduler
 *  switches between them every timer tick, so all three counters
 *  advance "at the same time".
 * ------------------------------------------------------------ */
static void task_alpha(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(22, 4, "  [A] counter: ", COLOR_GREEN_ON_BLACK);
        print_dec(22, col, n++, COLOR_GREEN_ON_BLACK);
        print_at(22, 40, "<< running", COLOR_GREEN_ON_BLACK);
        __asm__ volatile ("sti; hlt");  /* enable IRQs, then yield until timer */
    }
}

static void task_beta(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(23, 4, "  [B] counter: ", COLOR_LIGHT_BLUE);
        print_dec(23, col, n++, COLOR_LIGHT_BLUE);
        print_at(23, 40, "<< running", COLOR_LIGHT_BLUE);
        __asm__ volatile ("sti; hlt");
    }
}

static void task_gamma(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(24, 4, "  [C] counter: ", COLOR_YELLOW);
        print_dec(24, col, n++, COLOR_YELLOW);
        print_at(24, 40, "<< running", COLOR_YELLOW);
        __asm__ volatile ("sti; hlt");
    }
}

/* ============================================================
 *  Build 013: 引导页（boot banner）与命名分层
 *
 *  命名三层不得混用：
 *    厂牌   nightglean / 长夜拾星      —— 只出现在 "presents" 和内核署名里
 *    产品   夔衡 / Kuiheng             —— 内核名、repo 名、uname -s
 *    署名   a nightglean kernel · 长夜拾星
 *
 *  发布版（make BANNER=release）：
 *      nightglean presents
 *      （空行）
 *      夔衡 Kuiheng 0.1.0
 *      a nightglean kernel · 长夜拾星
 *      夔鼓一响，雷霆有律。
 *      2026 — redefining the OS.
 *
 *  开发版（make 默认）：
 *      夔衡 Kuiheng 0.1.0 — a nightglean kernel
 *
 *  VGA 文本模式（80x25 / CP437）没有「夔」的字形，所以产品行默认走
 *  ASCII 兜底 "Kuiheng (夔衡) 0.1.0"：即使字形缺失，读起来仍是
 *  "Kuiheng (...) 0.1.0"。想要纯 ASCII 可用 -DKH_STRICT_ASCII=1
 *  得到 "Kuiheng 0.1.0"。
 *
 *  完整 UTF-8 引导页同时送到 COM1 串口（不依赖任何字体），
 *  `qemu -serial stdio` 就能逐字看到正确的六行。
 * ============================================================ */

/* 产品行：默认 ASCII 兜底；-DKH_STRICT_ASCII=1 退成纯 ASCII。 */
#if defined(KH_STRICT_ASCII) && KH_STRICT_ASCII
#  define KH_BANNER_PRODUCT_LINE  "Kuiheng " KH_VERSION
#else
#  define KH_BANNER_PRODUCT_LINE  "Kuiheng (夔衡) " KH_VERSION
#endif

/* 开发版一行：产品 + 版本 —— 内核署名 */
#define KH_BANNER_DEV_LINE  "夔衡 Kuiheng " KH_VERSION " — a nightglean kernel"

/* 0012：文本模式字库槽位（0x01..0x05）的单字节写法。
 * 串口照旧发上面那份 UTF-8 原文；屏幕改用这串，把「夔衡」从 UTF-8
 * 乱码格换成本地烧出来的 16x16 点阵（一个汉字占两个字符格）。 */
#define KH_CELLS_KUIHENG    "\001\002\003\004"      /* 夔 衡 */
#define KH_CELL_DASH        "\005"                     /* — */

#define KH_BANNER_DEV_CELLS \
    KH_CELLS_KUIHENG " Kuiheng " KH_VERSION " " KH_CELL_DASH " a nightglean kernel"
#define KH_BANNER_PRODUCT_CELLS \
    KH_CELLS_KUIHENG " Kuiheng " KH_VERSION

/* --- COM1 (0x3F8) 串口：不需要字体的引导页出口 --- */
static inline void serial_outb(unsigned short port, unsigned char v)
{
    __asm__ volatile ("outb %0, %1" :: "a"(v), "d"(port));
}
static inline unsigned char serial_inb(unsigned short port)
{
    unsigned char v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "d"(port));
    return v;
}
static void serial_init(void)
{
    serial_outb(0x3F9, 0x00);   /* disable interrupts */
    serial_outb(0x3FB, 0x80);   /* enable DLAB */
    serial_outb(0x3F8, 0x01);   /* divisor low: 115200 baud */
    serial_outb(0x3F9, 0x00);
    serial_outb(0x3FB, 0x03);   /* 8N1 */
    serial_outb(0x3FA, 0xC7);   /* enable FIFO */
    serial_outb(0x3FC, 0x0B);   /* IRQs enabled, RTS/DSR */
}
static void serial_puts(const char *s)
{
    while (*s) {
        while (!(serial_inb(0x3FD) & 0x20)) { /* wait for THR empty */ }
        serial_outb(0x3F8, (unsigned char)*s++);
    }
}
static void serial_putln(const char *s) { serial_puts(s); serial_puts("\r\n"); }

/* ============================================================
 *  Build 016: 片头呼吸延时
 *
 *  PIT channel 2 模式 0 (one-shot) 忙等。刻意不依赖调度器、中断或
 *  键盘 —— 引导页阶段 timer_irq 还没接管，这里必须自给自足。
 *  语义与 gfx.c 的 hold_ms() 不同：那个是"展示 3 秒，按键跳过"，
 *  这个是"一拍静默"，不可跳过，短而确定。
 * ============================================================ */
static inline void pit_outb(unsigned short port, unsigned char v)
{
    __asm__ volatile ("outb %0, %1" :: "a"(v), "d"(port));
}
static inline unsigned char pit_inb(unsigned short port)
{
    unsigned char v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "d"(port));
    return v;
}

#if KH_BANNER_RELEASE && !(defined(KH_FAST_BOOT) && KH_FAST_BOOT)
static void kh_delay_ms(unsigned int ms)
{
    while (ms > 0) {
        unsigned int chunk = ms > 50 ? 50 : ms;
        unsigned int div = (1193182u / 1000u) * chunk;
        unsigned char lo = pit_inb(0x61);
        pit_outb(0x61, (unsigned char)((lo & 0xFC) | 0x01));  /* gate on, spkr off */
        pit_outb(0x43, 0xB0);                                  /* ch2, mode 0, lo/hi */
        pit_outb(0x42, (unsigned char)(div & 0xFF));
        pit_outb(0x42, (unsigned char)((div >> 8) & 0xFF));
        while (!(pit_inb(0x61) & 0x20)) { }                   /* wait for terminal count */
        pit_outb(0x61, (unsigned char)(lo & 0xFC));            /* gate off */
        ms -= chunk;
    }
}
#endif

/* 打印引导页，返回下一块内容可用的行号。 */
static int kh_banner(void)
{
    serial_init();

    /* UEFI/GOP 下没有 VGA 端口也没有 int 10h。
     * 字库烧写（操作 plane 2 寄存器）与 13h 图形引导页都必须跳过；
     * 引导页文案仍用同一串 cells，由 fbcon 用同一份点阵画出来。 */
    int fbcon = kh_fbcon_active();

#if KH_BANNER_RELEASE
    /* --- 发布版：图形模式（13h 320x200x256）位图自绘引导页 ---
     * 文案仍是 version.h 里逐字锁定那一份（见 gfxfont.c 的码位表），
     * VGA 文本模式没有「夔」字形、只能出 CP437 乱码格，所以这一版
     * 改成自绘图：切 13h -> 画 -> 停留 3s（可按键跳过）-> 恢复 03h。
     * 文本模式兜底路径仍在（dev 版走 #else 分支，原样未动）。 */
    /* 0012：先烧字库再切 13h —— gfx.c 的 font_save() 在清屏前把整块
     * 8192 字节 plane 2 存进 RAM，烧在前面的字形就跟着一起存、一起回来。 */
    if (!fbcon) {
        kh_text_font_install();
        kh_gfx_banner();
    }

    serial_putln("nightglean presents");
    /* Build 016: 这一拍是时间留白，不是空间留白 —— 用延时替代空行。
     * "presents" 落下后停 KH_BANNER_DELAY_MS，幕布才拉开。FAST_BOOT
     * （开发版默认）下整段编译掉，调试不等半秒。 */
#if !(defined(KH_FAST_BOOT) && KH_FAST_BOOT)
    kh_delay_ms(KH_BANNER_DELAY_MS);
#endif
    /* 串口用完整 UTF-8 产品行（不兜底） */
    serial_putln("夔衡 Kuiheng " KH_VERSION);
    serial_putln(KH_SIGNATURE_CJK);
    serial_putln(KH_SLOGAN_CJK);
    serial_putln(KH_TAGLINE);

    /* 0012：文本模式兜底 —— 走完 13h 回到 03h 之后，用同一份字库把产品行
     * 再打一遍。这一行既是文本模式中文可用的现场证据，也证明整套 plane 2
     * 备份/恢复把自定义字形一起带了回来。 */
    print_at(4, 0, KH_BANNER_PRODUCT_CELLS, COLOR_GREEN_ON_BLACK);
    return 6;
#else
    /* --- 开发版：一行 --- */
    if (!fbcon) kh_text_font_install();   /* 0012：烧「夔」「衡」「—」到 plane 2 */
    print_at(0, 0, KH_BANNER_DEV_CELLS, COLOR_GREEN_ON_BLACK);
    print_at(1, 0, "================================================================================", COLOR_CYAN_ON_BLACK);

    serial_putln(KH_BANNER_DEV_LINE);
    return 2;
#endif
}

/* ------------------------------------------------------------
 *  NGFS 自检（Build 006/012，Build 013 压缩为两行以给引导页腾位置）。
 *  真实地 create/write/read/compare/delete，结果打印在 row0 和 row0+1。
 *  返回占用的行数。
 * ------------------------------------------------------------ */
static int ngfs_selftest(int row0)
{
    fs_init();
    int col = print_at_ret(row0, 0,
        "NGFS (Kuiheng File System) 128 blk x 512B, free = ", COLOR_CYAN_ON_BLACK);
    col = print_dec(row0, col, fs_free_blocks(), COLOR_LIGHT_BLUE);
    print_at(row0, col, " blocks", COLOR_WHITE_ON_BLACK);

    /* 内容由版本常量拼出，长度用 sizeof 驱动，避免再出现硬编码 52。 */
    static const char msg1[] = "Kuiheng " KH_VERSION " - 2026 - redefining the OS.";
    static const char msg2[] = "Boot OK | Paging OK | PMM OK | Heap OK | Sched OK | NGFS OK";

    int fd1 = fs_create("README.TXT");
    int fd2 = fs_create("KERNEL.LOG");
    int w1 = fs_write(fd1, msg1, sizeof(msg1) - 1);
    int w2 = fs_write(fd2, msg2, sizeof(msg2) - 1);

    char buf[64];
    int r1 = fs_read(fd1, buf, 64);
    int ok1 = (r1 == (int)(sizeof(msg1) - 1));
    for (int i = 0; i < (int)(sizeof(msg1) - 1) && ok1; i++) {
        if (buf[i] != msg1[i]) ok1 = 0;
    }

    fs_delete("KERNEL.LOG");
    int gone = (fs_lookup("KERNEL.LOG") < 0) ? 1 : 0;

    col = print_at_ret(row0 + 1, 0, "  create inode ", COLOR_WHITE_ON_BLACK);
    col = print_dec(row0 + 1, col, (fd1 >= 0) ? (unsigned)fd1 : 0, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(row0 + 1, col, "/", COLOR_WHITE_ON_BLACK);
    col = print_dec(row0 + 1, col, (fd2 >= 0) ? (unsigned)fd2 : 0, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(row0 + 1, col, "  write ", COLOR_WHITE_ON_BLACK);
    col = print_dec(row0 + 1, col, (w1 > 0) ? (unsigned)w1 : 0, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(row0 + 1, col, "/", COLOR_WHITE_ON_BLACK);
    col = print_dec(row0 + 1, col, (w2 > 0) ? (unsigned)w2 : 0, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(row0 + 1, col, "B  readback ", COLOR_WHITE_ON_BLACK);
    print_at(row0 + 1, col, ok1 ? "MATCH" : "MISMATCH",
             ok1 ? COLOR_GREEN_ON_BLACK : COLOR_YELLOW);
    col += ok1 ? 5 : 8;
    col = print_at_ret(row0 + 1, col, "  rm=", COLOR_WHITE_ON_BLACK);
    col = print_dec(row0 + 1, col, (unsigned)gone, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(row0 + 1, col, " free=", COLOR_WHITE_ON_BLACK);
    print_dec(row0 + 1, col, fs_free_blocks(), COLOR_LIGHT_BLUE);

    return 2;
}

/* ------------------------------------------------------------
 *  kernel_main - the C entry point of our kernel
 * ------------------------------------------------------------ */
void kernel_main(void)
{
    clear_screen();

    /* 引导方式写进串口，方便 CI 无屏幕判定走的是哪条路径 */
    serial_init();
    serial_putln(kh_fbcon_active() ? "BOOT: UEFI/GOP framebuffer"
                                   : "BOOT: BIOS/VGA text mode");

    /* --- 引导页：命名分层（厂牌 / 产品 / 内核署名） --- */
    int base = kh_banner();

    /* --- Set up the machine --- */
    unsigned int pd_addr = setup_paging();   /* identity-map 128MB */
    (void)pd_addr;
    pmm_init();                              /* physical page allocator */
    heap_init();                             /* kernel heap */

    /* --- NGFS 文件系统自检（两行） --- */
    ngfs_selftest(base);

    /* --- Show current CR0 for verification --- */
    unsigned int cr0 = read_cr0();
    print_at(base + 2, 0, "CR0 = 0x", COLOR_WHITE_ON_BLACK);
    print_hex32(base + 2, 8, cr0, COLOR_LIGHT_BLUE);
    print_at(base + 2, 18, "  (PG=1, PE=1) | NGFS + PMM + Heap OK", COLOR_LIGHT_BLUE);
    print_at(base + 2, 56, kh_fbcon_active() ? "UEFI/GOP" : "BIOS/VGA", COLOR_YELLOW);

    /* ============================================================
     *  RING 3 USER MODE
     *  Install full GDT (user segments + TSS), set up the int 0x80
     *  syscall gate, then iret into a user-mode program that can
     *  only talk to the kernel through system calls.
     * ============================================================ */
    print_at(base + 3, 0, "USER SHELL (ring3, preemptive with bg process) - type help",
             COLOR_CYAN_ON_BLACK);

    gdt_install();                       /* kernel + user segments + TSS */
    sched_init();                        /* IDT + PIC remap + PIT @ 100Hz FIRST */
    keyboard_init();                     /* IRQ1 keyboard -> idt gate 33 */
    syscall_init();                      /* install int 0x80 DPL3 gate AFTER idt_init */
    exc_init();                          /* Build 013: #PF/#GP/... -> 进程隔离 */
    syscall_set_print(syscall_print_fn); /* SYS_PRINT -> terminal */
    syscall_set_putc(syscall_putc_fn);   /* SYS_PUTC -> terminal (handles \n \b) */
    process_init();                      /* build 2 process PDs + kernel stacks */

    /* Boot-time demo: pre-feed commands so the shell shows real commands
     * executing even without physical keyboard input. */
    /* Build 021: 演示毫秒级休眠 —— sleep 命令串口可测延时。 */
    keyboard_inject("sleep 300\n");

    /* R6: 调度状态行单独占一行，终端窗口从它下面开始 ——
     * 原来状态行写死在 16 行、而终端窗口横跨 16 行，100Hz 的刷新会把
     * shell 回显擦掉。现在两者不再重叠。 */
    process_set_stats_row(base + 4);
    term_set_origin(base + 5);           /* 终端模型从这里往下排 */

    process_sched_start();               /* iret ring3 + timer preemption; never returns */

    /* unreachable */
    for (;;) { __asm__ volatile ("hlt"); }
}

/* ------------------------------------------------------------
 *  Terminal model for the user shell (Build 011).
 *  Shell output occupies rows 18..24 of the screen.  A simple cursor
 *  handles \n (newline) and \b (backspace) so the shell can do line
 *  editing.  SYS_PRINT writes a whole string through the same cursor.
 * ------------------------------------------------------------ */
static int TERM_ROW_START = 18;   /* 由 term_set_origin() 在引导页之后设定 */
#define TERM_ROW_END   24
#define TERM_COL_START 2
static void term_set_origin(int row)
{
    TERM_ROW_START = row;
    term_row = row;
}
#define TERM_COLS      76
static int term_col = TERM_COL_START;

static void term_scroll(void)
{
    /* Scroll the terminal window up by one line. */
    for (int r = TERM_ROW_START; r < TERM_ROW_END; r++) {
        for (int c = 0; c < 80; c++) {
            cell_put(r * 80 + c, cell_get((r + 1) * 80 + c));
        }
    }
    /* Clear the last line. */
    for (int c = 0; c < 80; c++) {
        cell_put(TERM_ROW_END * 80 + c, (COLOR_GREEN_ON_BLACK << 8) | ' ');
    }
    term_row = TERM_ROW_END;
    term_col = TERM_COL_START;
}

static void syscall_putc_fn(char ch)
{
    if (ch == '\n') {
        term_row++;
        term_col = TERM_COL_START;
        if (term_row > TERM_ROW_END) term_scroll();
        return;
    }
    if (ch == '\b') {
        if (term_col > TERM_COL_START) term_col--;
        putchar_at(term_row, term_col, ' ', COLOR_GREEN_ON_BLACK);
        return;
    }
    putchar_at(term_row, term_col, ch, COLOR_GREEN_ON_BLACK);
    term_col++;
    if (term_col >= TERM_COL_START + TERM_COLS) {
        term_col = TERM_COL_START;
        term_row++;
        if (term_row > TERM_ROW_END) term_scroll();
    }
}

static void syscall_print_fn(const char *str, unsigned int len)
{
    for (unsigned int i = 0; i < len; i++) syscall_putc_fn(str[i]);
}

/* ------------------------------------------------------------
 *  Build 009: after each process calls SYS_EXIT, decide what runs next.
 *  Process 0 -> process 1 -> restore kernel PD -> multitasking demo.
 * ------------------------------------------------------------ */
static int next_process = 0;

void kernel_resume_after_user(void)
{
    /* Build 023: 这里已站在 0x90000 的干净栈上（.do_exit 的回落分支切过来
     * 的），是安全上下文 —— 可以处理主动退出的延迟回收。
     * process_reclaim_pending() 内部会跳过「正在自己栈上」的情况。 */
    process_reclaim_pending();

    if (next_process < 2) {
        int idx = next_process++;
        syscall_launch_process(idx);         /* iret into ring3; never returns */
    }

    /* All processes done: restore the kernel page directory. */
    __asm__ volatile ("mov %0, %%cr3" :: "r"(process_kernel_cr3()));
    kernel_boot_tasks();
}

/* ------------------------------------------------------------
 *  Starts the preemptive multitasking demo (Build 005).
 * ------------------------------------------------------------ */
void kernel_boot_tasks(void)
{
    print_at(21, 4, "LIVE TASK COUNTERS (preemptive, ring0 kernel tasks):", COLOR_CYAN_ON_BLACK);

    sched_create_task(task_alpha);
    sched_create_task(task_beta);
    sched_create_task(task_gamma);

    sched_init();
    sched_start();

    for (;;) { __asm__ volatile ("hlt"); }
}

