/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - 图形模式引导页字模 (Build 013 / 0007)
 *
 *  字模来源：
 *    汉字/全角标点  Noto Sans CJK SC，FreeType 在 30x30 像素格上
 *                    直接整数像素光栅化（非缩放采样），阈值二值化为 1bpp。
 *    半角 ASCII    DejaVu Sans Mono 8x16。
 *  只收录引导页文案实际用到的字形，共 16 个汉字/全角 + 24 个半角。
 *
 *  位序：每行从高位到低位、由左至右；汉字每行 4 字节（30 位有效）。
 * ============================================================ */
#ifndef KH_GFXFONT_H
#define KH_GFXFONT_H

#define KH_CJK_W         30
#define KH_CJK_H         30
#define KH_CJK_ROWBYTES  4
#define KH_ASC_W         8
#define KH_ASC_H         16
/* ASCII 在 30px 行内的纵向偏移（基线与汉字底部对齐） */
#define KH_ASC_YOFF      14

typedef struct {
    unsigned short cp;
    unsigned char  bm[KH_CJK_H * KH_CJK_ROWBYTES];
} kh_cjk_glyph_t;

typedef struct {
    char          ch;
    unsigned char bm[KH_ASC_H];
} kh_asc_glyph_t;

/* 引导页一行：码位序列 + 颜色索引 */
typedef struct {
    const unsigned short *cps;
    unsigned short        len;
    unsigned char         color;   /* 1 = 强调色, 2 = 正文色 */
    unsigned char         y;       /* 行顶像素坐标 */
} kh_banner_line_t;

extern const kh_cjk_glyph_t kh_cjk_font[];
extern const int kh_cjk_font_count;
extern const kh_asc_glyph_t kh_asc_font[];
extern const int kh_asc_font_count;
extern const kh_banner_line_t kh_banner_lines[];
extern const int kh_banner_line_count;

#endif /* KH_GFXFONT_H */
