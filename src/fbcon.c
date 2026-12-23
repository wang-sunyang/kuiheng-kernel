/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - GOP framebuffer text console
 *  UEFI boot support
 *
 *  设计要点
 *  - 虚拟屏幕仍是 80x25 字符格，每格 8x16，与 VGA 文本模式一致，
 *    所以 kernel.c 里所有按行/列定位的排版代码一行都不用改。
 *  - 字符 -> 点阵走两张表：ASCII 0x20..0x7E 用 fbcon_glyphs.h，
 *    引导页的「夔/衡/—」等槽位 0x01..0x05 复用 txtfont_glyphs.h 里
 *    那 5 份 16x16 半角点阵（VGA 32 字节布局，取前 16 字节即 8 列）。
 *  - 像素格式由 bootinfo 里的 GOP masks 决定，24/32bpp、RGB/BGR 都吃。
 *  - 整数倍放大：scale = min(w/640, h/400)（至少 1），内容居中，
 *    避免在 1280x800 之类的屏上把字挤在左上角。
 * ============================================================ */

#include "bootinfo.h"
#include "fbcon.h"
#include "fbcon_glyphs.h"
#include "txtfont_glyphs.h"

#define CELL_W 8
#define CELL_H 16
#define NCells (KH_FB_COLS * KH_FB_ROWS)

static unsigned short shadow[NCells];
static int state;              /* 0 未探测 / 1 可用 / 2 不可用 */
static unsigned int fb_base, fb_pitch, fb_w, fb_h, fb_bpp;
static unsigned int scale = 1, org_x, org_y;
static unsigned int rgb_shift[3];
static unsigned int rgb_max[3];
static unsigned int palette[16];   /* VGA 属性 -> 帧缓冲像素值 */

/* 标准 VGA 16 色调色板 */
static const unsigned char vga_rgb[16][3] = {
    {  0,   0,   0}, {  0,   0, 170}, {  0, 170,   0}, {  0, 170, 170},
    {170,   0,   0}, {170,   0, 170}, {170,  85,   0}, {170, 170, 170},
    { 85,  85,  85}, { 85,  85, 255}, { 85, 255,  85}, { 85, 255, 255},
    {255,  85,  85}, {255,  85, 255}, {255, 255,  85}, {255, 255, 255},
};

static const unsigned char blank_glyph[16] = {0};

static unsigned int mask_shift(unsigned int m)
{
    unsigned int s = 0;
    if (!m) return 0;
    while (!(m & 1u)) { m >>= 1; s++; }
    return s;
}

static unsigned int mask_bits(unsigned int m)
{
    unsigned int b = 0;
    while (m) { b += (m & 1u); m >>= 1; }
    return b;
}

static void probe(void)
{
    const struct kh_bootinfo *bi = kh_bootinfo();

    state = 2;
    if (bi->magic != KH_BOOTINFO_MAGIC) return;
    if (bi->version != KH_BOOTINFO_VERSION) return;
    if (!(bi->flags & KH_BOOTINFO_FLAG_FB)) return;
    if (bi->fb_bpp != 32 && bi->fb_bpp != 24) return;
    if (!bi->fb_addr || !bi->fb_width || !bi->fb_height || !bi->fb_pitch) return;

    fb_base  = bi->fb_addr;
    fb_pitch = bi->fb_pitch;
    fb_w     = bi->fb_width;
    fb_h     = bi->fb_height;
    fb_bpp   = bi->fb_bpp;

    /* 通道位移/位宽：GOP 给的 masks 是权威，format 只作兜底 */
    unsigned int masks[3];
    masks[0] = bi->fb_red_pos;    /* 这里字段语义是 mask（见 uefi/main.c） */
    masks[1] = bi->fb_green_pos;
    masks[2] = bi->fb_blue_pos;
    if (!masks[0] || !masks[1] || !masks[2]) {
        if (bi->fb_format == KH_FBFMT_BGR) {
            masks[0] = 0x00FF0000u; masks[1] = 0x0000FF00u; masks[2] = 0x000000FFu;
        } else {
            masks[0] = 0x000000FFu; masks[1] = 0x0000FF00u; masks[2] = 0x00FF0000u;
        }
    }
    for (int c = 0; c < 3; c++) {
        rgb_shift[c] = mask_shift(masks[c]);
        unsigned int bits = mask_bits(masks[c]);
        if (bits == 0 || bits > 8) bits = 8;
        rgb_max[c] = (1u << bits) - 1u;
    }
    for (int i = 0; i < 16; i++) {
        unsigned int v = 0;
        for (int c = 0; c < 3; c++) {
            unsigned int q = (unsigned int)vga_rgb[i][c] * rgb_max[c] / 255u;
            v |= q << rgb_shift[c];
        }
        palette[i] = v;
    }

    unsigned int sx = fb_w / (KH_FB_COLS * CELL_W);
    unsigned int sy = fb_h / (KH_FB_ROWS * CELL_H);
    scale = (sx < sy) ? sx : sy;
    if (scale < 1) scale = 1;
    org_x = (fb_w - KH_FB_COLS * CELL_W * scale) / 2u;
    org_y = (fb_h - KH_FB_ROWS * CELL_H * scale) / 2u;

    for (unsigned int i = 0; i < NCells; i++) shadow[i] = 0x0720;  /* 黑底白空格 */

    state = 1;

    /* 先整屏刷成黑色，避免固件留下的画面/雪花 */
    unsigned int pixels = fb_pitch * fb_h;
    if (fb_bpp == 32) {
        volatile unsigned int *p = (volatile unsigned int *)(unsigned long)fb_base;
        for (unsigned int i = 0; i < pixels; i += fb_pitch) {
            for (unsigned int x = 0; x < fb_pitch / 4u; x++) p[i / 4u + x] = 0;
        }
    } else {
        volatile unsigned char *p = (volatile unsigned char *)(unsigned long)fb_base;
        for (unsigned int i = 0; i < pixels; i++) p[i] = 0;
    }
}

int kh_fbcon_active(void)
{
    if (!state) probe();
    return state == 1;
}

unsigned int kh_fbcon_fb_addr(void)  { return kh_fbcon_active() ? fb_base : 0; }
unsigned int kh_fbcon_fb_bytes(void) { return kh_fbcon_active() ? fb_pitch * fb_h : 0; }

static void putpix(unsigned int x, unsigned int y, unsigned int color)
{
    if (x >= fb_w || y >= fb_h) return;
    if (fb_bpp == 32) {
        volatile unsigned int *p = (volatile unsigned int *)(unsigned long)fb_base;
        p[(y * fb_pitch + x * 4u) >> 2] = color;
    } else {
        volatile unsigned char *p = (volatile unsigned char *)(unsigned long)fb_base;
        unsigned int off = y * fb_pitch + x * 3u;
        p[off + 0] = (unsigned char)(color & 0xFF);
        p[off + 1] = (unsigned char)((color >> 8) & 0xFF);
        p[off + 2] = (unsigned char)((color >> 16) & 0xFF);
    }
}

static void fill(unsigned int x, unsigned int y, unsigned int color)
{
    for (unsigned int dy = 0; dy < scale; dy++)
        for (unsigned int dx = 0; dx < scale; dx++)
            putpix(x + dx, y + dy, color);
}

static const unsigned char *glyph_for(unsigned char ch)
{
    if (ch >= KH_FB_ASCII_FIRST && ch <= KH_FB_ASCII_LAST)
        return kh_fb_ascii[ch - KH_FB_ASCII_FIRST];
    /* 引导页字库槽位：0x01..0x05（夔/衡/—），VGA 布局每槽 32 字节 */
    if (ch >= 0x01 && ch <= KH_TXT_SLOTS)
        return &kh_txt_font[(ch - 1) * KH_TXT_SLOT_B];
    if (ch == 0)
        return blank_glyph;
    return kh_fb_ascii[(unsigned char)'?' - KH_FB_ASCII_FIRST];
}

static void render(unsigned int index)
{
    unsigned int row = index / KH_FB_COLS;
    unsigned int col = index % KH_FB_COLS;
    unsigned short cell = shadow[index];
    unsigned char ch = (unsigned char)(cell & 0xFF);
    unsigned char attr = (unsigned char)(cell >> 8);
    const unsigned char *bm = glyph_for(ch);
    unsigned int fg = palette[attr & 0x0F];
    unsigned int bg = palette[(attr >> 4) & 0x0F];
    unsigned int px = org_x + col * CELL_W * scale;
    unsigned int py = org_y + row * CELL_H * scale;

    for (unsigned int gy = 0; gy < CELL_H; gy++) {
        unsigned char bits = bm[gy];
        for (unsigned int gx = 0; gx < CELL_W; gx++) {
            unsigned int color = (bits & (0x80u >> gx)) ? fg : bg;
            fill(px + gx * scale, py + gy * scale, color);
        }
    }
}

void kh_fbcon_put(unsigned int index, unsigned short cell)
{
    if (index >= NCells) return;
    if (shadow[index] == cell) return;   /* 不变就别重画 */
    shadow[index] = cell;
    render(index);
}

unsigned short kh_fbcon_get(unsigned int index)
{
    return (index < NCells) ? shadow[index] : 0;
}

void kh_fbcon_redraw(void)
{
    if (!kh_fbcon_active()) return;
    for (unsigned int i = 0; i < NCells; i++) render(i);
}
