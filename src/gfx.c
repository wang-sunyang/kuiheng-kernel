/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - VGA 13h 位图引导页 (Build 013 / 0007)
 *
 *  为什么需要直接写 VGA 寄存器：
 *    内核此时已在 32 位保护模式，BIOS int 10h 不可用，没有实模式
 *    返回路径（改启动流程属红线）。只能按 VGA 标准寄存器序列自己
 *    切 320x200x256 与 80x25 文本模式。
 *
 *  为什么要在切模式前后保存/恢复字形：
 *    13h 是 chain-4 线性显存，清屏 64000 字节会连带写穿 plane 2
 *    （BIOS 8x16 字库所在），不恢复的话切回 03h 后 shell 全是乱码。
 *    这一步只有真启动才暴露，属于实测才发现的必修项。
 *
 *  本文件不含任何中断/异常/调度/syscall 代码。
 * ============================================================ */

#include "gfx.h"
#include "gfxfont.h"

#if !KH_BANNER_RELEASE

/* 开发版：引导页仍是文本模式一行（原样不动），图形路径不编进来。 */
void kh_gfx_banner(void) { }

#else


#define VGA_FB       ((volatile unsigned char *)0xA0000u)
#define VGA_TEXT     ((volatile unsigned short *)0xB8000u)
#define FB_BYTES     64000u
#define FONT_BYTES   8192u

/* ------------------------------------------------------------
 *  端口 IO
 * ------------------------------------------------------------ */
static inline void outb(unsigned short port, unsigned char val)
{
    __asm__ volatile ("outb %0, %1" :: "a"(val), "Nd"(port));
}

static inline unsigned char inb(unsigned short port)
{
    unsigned char v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void wreg(unsigned short ip, unsigned short dp, int idx, unsigned char val)
{
    outb(ip, (unsigned char)idx);
    outb(dp, val);
}

/* ------------------------------------------------------------
 *  VGA 模式表（标准 VGA 寄存器序列）
 * ------------------------------------------------------------ */
static const unsigned char seq13[5]  = { 0x01, 0x01, 0x0F, 0x00, 0x0E };
static const unsigned char crtc13[25] = {
    0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0x00,0x41,0x00,0x00,0x00,
    0x00,0x00,0x00,0x9C,0x0E,0x8F,0x28,0x40,0x96,0xB9,0xA3,0xFF
};
static const unsigned char gc13[9]   = { 0x00,0x00,0x00,0x00,0x00,0x40,0x05,0x0F,0xFF };
static const unsigned char ac13[21]  = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,
    0x0D,0x0E,0x0F,0x41,0x00,0x0F,0x00,0x00
};

static const unsigned char seq03[5]  = { 0x03, 0x00, 0x03, 0x00, 0x02 };
static const unsigned char crtc03[25] = {
    0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0x00,0x4F,0x0D,0x0E,0x00,
    0x00,0x00,0x00,0x9C,0x0E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF
};
static const unsigned char gc03[9]   = { 0x00,0x00,0x00,0x00,0x00,0x10,0x0E,0x00,0xFF };
static const unsigned char ac03[21]  = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,
    0x0D,0x0E,0x0F,0x0C,0x00,0x0F,0x08,0x00
};

/* ------------------------------------------------------------
 *  字库保护
 * ------------------------------------------------------------ */
static unsigned char font_copy[FONT_BYTES];

/* 必须在已进入 13h（chain4）之后、第一次写显存之前调用：
 * 此时关掉 chain4，A0000 就是一个可按 plane 选通的线性窗口，
 * 读 GC 读映射=2 即可原样拿到 BIOS 8x16 字库。 */
static void font_save(void)
{
    int i;
    wreg(0x3C4, 0x3C5, 4, 0x06);            /* 关 chain4 / 关 odd-even */
    wreg(0x3CE, 0x3CF, 4, 0x02);            /* GC 读 plane 2 = 字库 */
    for (i = 0; i < (int)FONT_BYTES; i++) font_copy[i] = VGA_FB[i];
    wreg(0x3CE, 0x3CF, 4, 0x00);
    wreg(0x3C4, 0x3C5, 4, 0x0E);            /* 恢复 chain4，进入正常 13h 写 */
}

static void font_restore(void)
{
    int i;
    wreg(0x3C4, 0x3C5, 4, 0x06);            /* 关 chain4 */
    wreg(0x3CE, 0x3CF, 4, 0x00);
    wreg(0x3CE, 0x3CF, 5, 0x00);            /* 写模式 0 */
    wreg(0x3CE, 0x3CF, 8, 0xFF);            /* 位掩码全开 */
    wreg(0x3C4, 0x3C5, 2, 0x04);            /* map mask: 只写 plane 2 */
    for (i = 0; i < (int)FONT_BYTES; i++) VGA_FB[i] = font_copy[i];
    wreg(0x3C4, 0x3C5, 2, 0x0F);
}

/* ------------------------------------------------------------
 *  模式切换
 * ------------------------------------------------------------ */
static void set_mode13(void)
{
    int i;
    outb(0x3C2, 0x63);                      /* misc: 25MHz, 彩色 */
    wreg(0x3C4, 0x3C5, 0, 0x01);            /* 同步复位 */
    for (i = 0; i < 5; i++) wreg(0x3C4, 0x3C5, i, seq13[i]);
    outb(0x3D4, 0x11); outb(0x3D5, (unsigned char)(inb(0x3D5) & 0x7F));
    for (i = 0; i < 25; i++) wreg(0x3D4, 0x3D5, i, crtc13[i]);
    for (i = 0; i < 9; i++)  wreg(0x3CE, 0x3CF, i, gc13[i]);
    for (i = 0; i < 21; i++) {
        (void)inb(0x3DA);                   /* 复位 AC 触发器 */
        outb(0x3C0, (unsigned char)i);
        outb(0x3C0, ac13[i]);
    }
    (void)inb(0x3DA);
    outb(0x3C0, 0x20);                      /* 打开视频输出 */
}

static void set_mode03(void)
{
    int i;
    outb(0x3C2, 0x67);                      /* misc: 28MHz, 彩色文本 */
    wreg(0x3C4, 0x3C5, 0, 0x01);
    for (i = 0; i < 5; i++) wreg(0x3C4, 0x3C5, i, seq03[i]);
    outb(0x3D4, 0x11); outb(0x3D5, (unsigned char)(inb(0x3D5) & 0x7F));
    for (i = 0; i < 25; i++) wreg(0x3D4, 0x3D5, i, crtc03[i]);
    for (i = 0; i < 9; i++)  wreg(0x3CE, 0x3CF, i, gc03[i]);
    for (i = 0; i < 21; i++) {
        (void)inb(0x3DA);
        outb(0x3C0, (unsigned char)i);
        outb(0x3C0, ac03[i]);
    }
    (void)inb(0x3DA);
    outb(0x3C0, 0x20);

    /* 清空文本缓冲并把光标回左上 */
    for (i = 0; i < 80 * 25; i++) VGA_TEXT[i] = 0x0720;
    wreg(0x3D4, 0x3D5, 14, 0x00);
    wreg(0x3D4, 0x3D5, 15, 0x00);
}

/* 自定义调色板（DAC 为 6 bit）：0 深底 / 1 强调青 / 2 正文绿 */
static void set_palette(void)
{
    outb(0x3C8, 0x00);
    outb(0x3C9, 0x00); outb(0x3C9, 0x00); outb(0x3C9, 0x02);
    outb(0x3C9, 0x00); outb(0x3C9, 0x38); outb(0x3C9, 0x38);
    outb(0x3C9, 0x15); outb(0x3C9, 0x3F); outb(0x3C9, 0x15);
}

/* 回到文本模式后要恢复标准 16 色 DAC，否则属性 0/1/2 会沿用
 * 引导页那三个自定义色，shell 的颜色就不对了。 */
static void set_text_palette(void)
{
    static const unsigned char pal[16][3] = {
        {0x00,0x00,0x00},{0x00,0x00,0x2A},{0x00,0x2A,0x00},{0x00,0x2A,0x2A},
        {0x2A,0x00,0x00},{0x2A,0x00,0x2A},{0x2A,0x15,0x00},{0x2A,0x2A,0x2A},
        {0x15,0x15,0x15},{0x15,0x15,0x3F},{0x15,0x3F,0x15},{0x15,0x3F,0x3F},
        {0x3F,0x15,0x15},{0x3F,0x15,0x3F},{0x3F,0x3F,0x15},{0x3F,0x3F,0x3F}
    };
    int i;
    outb(0x3C8, 0x00);
    for (i = 0; i < 16; i++) {
        outb(0x3C9, pal[i][0]);
        outb(0x3C9, pal[i][1]);
        outb(0x3C9, pal[i][2]);
    }
}

/* ------------------------------------------------------------
 *  字形查找与 blit
 * ------------------------------------------------------------ */
static const kh_cjk_glyph_t *find_cjk(unsigned short cp)
{
    int i;
    for (i = 0; i < kh_cjk_font_count; i++)
        if (kh_cjk_font[i].cp == cp) return &kh_cjk_font[i];
    return 0;
}

static const kh_asc_glyph_t *find_asc(char ch)
{
    int i;
    for (i = 0; i < kh_asc_font_count; i++)
        if (kh_asc_font[i].ch == ch) return &kh_asc_font[i];
    return 0;
}

/* 修复 G1：帧缓冲写入统一走这里，越界像素直接丢。
 * 原来 blit_* 直接算 VGA_FB[(y0+r)*320 + x0 + c]：一旦 x0 为负（居中算出
 * 负偏移）或 y0+r 超出 200，就会写到 VGA_FB 之外（帧缓冲只有 64000 字节），
 * 而 VGA_FB 是 0xA0000 的显存窗口 —— 那一片后面不是可随便写的地方。 */
static void fb_pixel(int x, int y, unsigned char col)
{
    if (x < 0 || y < 0 || x >= 320 || y >= 200) return;
    VGA_FB[y * 320 + x] = col;
}

/* 修复 G1：行范围先裁一次，避免每像素重复判 y。 */
static void blit_wide(int x0, int y0, const unsigned char *bm, unsigned char col)
{
    int r, c;
    for (r = 0; r < KH_CJK_H; r++) {
        int y = y0 + r;
        const unsigned char *row = bm + r * KH_CJK_ROWBYTES;
        unsigned int v = ((unsigned int)row[0] << 24) | ((unsigned int)row[1] << 16) |
                         ((unsigned int)row[2] << 8)  |  (unsigned int)row[3];
        if (!v) continue;
        if (y < 0 || y >= 200) continue;
        for (c = 0; c < KH_CJK_W; c++) {
            if (v & (1u << (31 - c))) fb_pixel(x0 + c, y, col);
        }
    }
}

static void blit_asc(int x0, int y0, const unsigned char *bm, unsigned char col)
{
    int r, c;
    for (r = 0; r < KH_ASC_H; r++) {
        int y = y0 + r;
        unsigned char v = bm[r];
        if (!v) continue;
        if (y < 0 || y >= 200) continue;
        for (c = 0; c < KH_ASC_W; c++) {
            if (v & (0x80u >> c)) fb_pixel(x0 + c, y, col);
        }
    }
}

static int line_width(const kh_banner_line_t *ln)
{
    int k, w = 0;
    for (k = 0; k < (int)ln->len; k++) {
        unsigned short cp = ln->cps[k];
        w += find_cjk(cp) ? KH_CJK_W : KH_ASC_W;
    }
    return w;
}

static void draw_banner(void)
{
    unsigned int i;
    int l, k;
    for (i = 0; i < FB_BYTES; i++) VGA_FB[i] = 0;
    for (l = 0; l < kh_banner_line_count; l++) {
        const kh_banner_line_t *ln = &kh_banner_lines[l];
        /* 修复 G1 配套：行宽超过 320 时 (320 - w) 变负，x 也变负，
         * 于是整行从屏幕左侧外面开始画（并且旧 blit 会写到缓冲外）。
         * clamp 到 0，超宽的行就从左边缘开始、右边截掉。 */
        int lw = line_width(ln);
        int x = (lw >= 320) ? 0 : (320 - lw) / 2;
        for (k = 0; k < (int)ln->len; k++) {
            unsigned short cp = ln->cps[k];
            const kh_cjk_glyph_t *g = find_cjk(cp);
            if (g) {
                blit_wide(x, ln->y, g->bm, ln->color);
                x += KH_CJK_W;
            } else {
                const kh_asc_glyph_t *a = find_asc((char)cp);
                if (a) blit_asc(x, ln->y + KH_ASC_YOFF, a->bm, ln->color);
                x += KH_ASC_W;
            }
        }
    }
}

/* ------------------------------------------------------------
 *  停留：PIT 通道 2 每 50ms 一次，按键可提前结束
 * ------------------------------------------------------------ */
static void hold_ms(int ms)
{
    while (ms > 0) {
        int chunk = ms > 50 ? 50 : ms;
        unsigned int div = (1193182u / 1000u) * (unsigned int)chunk;
        unsigned char lo = inb(0x61);
        outb(0x61, (unsigned char)((lo & 0xFC) | 0x01));   /* 开门、喇叭静音 */
        outb(0x43, 0xB0);                                  /* ch2, 模式0, lo/hi */
        outb(0x42, (unsigned char)(div & 0xFF));
        outb(0x42, (unsigned char)((div >> 8) & 0xFF));
        while (!(inb(0x61) & 0x20)) {
            if (inb(0x64) & 0x01) {          /* 有按键 -> 吞掉并提前返回 */
                (void)inb(0x60);
                outb(0x61, (unsigned char)(lo & 0xFC));
                return;
            }
        }
        outb(0x61, (unsigned char)(lo & 0xFC));
        ms -= chunk;
    }
}

/* ------------------------------------------------------------
 *  对外入口
 * ------------------------------------------------------------ */
void kh_gfx_banner(void)
{
    set_mode13();
    font_save();            /* 必须在清屏前存字库：13h 清屏会写穿 plane 2 */
    set_palette();
    draw_banner();
    hold_ms(3000);          /* 引导页可见；按任意键可跳过 */
    font_restore();
    set_mode03();
    set_text_palette();
}

#endif /* KH_BANNER_RELEASE */
