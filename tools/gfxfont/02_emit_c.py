#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""glyphs.json + 逐字锁定的文案 -> src/gfxfont.c 与配套 src/gfxfont.h

    python3 tools/gfxfont/02_emit_c.py [glyphs.json] [src/gfxfont.c] [src/gfxfont.h]

第三个参数省略时，头文件写到第二个参数所在目录下的 gfxfont.h（即与 .c 同目录），
不再使用任何写死的绝对路径。
"""
import json, os, textwrap

import sys
GEN = sys.argv[1] if len(sys.argv) > 1 else "glyphs.json"
OUT = sys.argv[2] if len(sys.argv) > 2 else "src/gfxfont.c"
H_PATH = (sys.argv[3] if len(sys.argv) > 3
          else os.path.join(os.path.dirname(OUT) or ".", "gfxfont.h"))
G = json.load(open(GEN))
WIDE, NARROW = G["wide"], G["narrow"]

L1 = "nightglean presents"
L3 = "夔衡 Kuiheng 0.1.0"
L4 = "a nightglean kernel · 长夜拾星"
L5 = "夔鼓一响，雷霆有律。"
L6 = "2026 — redefining the OS."
LINES = [(L1,1),(" ",1),(L3,2),(L4,2),(L5,2),(L6,2)]   # 1=accent,2=fg；空行=1 个空格（无 ink）

used_wide=[]; used_narrow=[]
for s,_ in LINES:
    for ch in s:
        if ch==" ": continue
        if ch in WIDE and ch not in used_wide: used_wide.append(ch)
        elif ch in NARROW and ch not in used_narrow: used_narrow.append(ch)
        elif ch not in WIDE and ch not in NARROW: raise SystemExit("MISSING GLYPH %r"%ch)

H=[]
H.append("/* SPDX-License-Identifier: MIT */")
H.append("/* ============================================================")
H.append(" *  夔衡 Kuiheng - 图形模式引导页字模 (Build 013 / 0007)")
H.append(" *")
H.append(" *  字模来源：")
H.append(" *    汉字/全角标点  Noto Sans CJK SC，FreeType 在 30x30 像素格上")
H.append(" *                    直接整数像素光栅化（非缩放采样），阈值二值化为 1bpp。")
H.append(" *    半角 ASCII    DejaVu Sans Mono 8x16。")
H.append(" *  只收录引导页文案实际用到的字形，共 %d 个汉字/全角 + %d 个半角。" % (len(used_wide), len(used_narrow)))
H.append(" *")
H.append(" *  位序：每行从高位到低位、由左至右；汉字每行 %d 字节（%d 位有效）。" % (4,30))
H.append(" * ============================================================ */")
H.append("#ifndef KH_GFXFONT_H")
H.append("#define KH_GFXFONT_H")
H.append("")
H.append("#define KH_CJK_W         30")
H.append("#define KH_CJK_H         30")
H.append("#define KH_CJK_ROWBYTES  4")
H.append("#define KH_ASC_W         8")
H.append("#define KH_ASC_H         16")
H.append("/* ASCII 在 30px 行内的纵向偏移（基线与汉字底部对齐） */")
H.append("#define KH_ASC_YOFF      14")
H.append("")
H.append("typedef struct {")
H.append("    unsigned short cp;")
H.append("    unsigned char  bm[KH_CJK_H * KH_CJK_ROWBYTES];")
H.append("} kh_cjk_glyph_t;")
H.append("")
H.append("typedef struct {")
H.append("    char          ch;")
H.append("    unsigned char bm[KH_ASC_H];")
H.append("} kh_asc_glyph_t;")
H.append("")
H.append("/* 引导页一行：码位序列 + 颜色索引 */")
H.append("typedef struct {")
H.append("    const unsigned short *cps;")
H.append("    unsigned short        len;")
H.append("    unsigned char         color;   /* 1 = 强调色, 2 = 正文色 */")
H.append("    unsigned char         y;       /* 行顶像素坐标 */")
H.append("} kh_banner_line_t;")
H.append("")
H.append("extern const kh_cjk_glyph_t kh_cjk_font[];")
H.append("extern const int kh_cjk_font_count;")
H.append("extern const kh_asc_glyph_t kh_asc_font[];")
H.append("extern const int kh_asc_font_count;")
H.append("extern const kh_banner_line_t kh_banner_lines[];")
H.append("extern const int kh_banner_line_count;")
H.append("")
H.append("#endif /* KH_GFXFONT_H */")
os.makedirs(os.path.dirname(H_PATH) or ".", exist_ok=True)
open(H_PATH,"w").write("\n".join(H)+"\n")
print("written:", OUT, H_PATH)

C=[]
C.append("/* SPDX-License-Identifier: MIT */")
C.append("/* 自动生成：引导页点阵字模与文案码位表。改文案要重跑 tools/gfxfont/gen_gfxfont.py。 */")
C.append("#include \"gfxfont.h\"")
C.append("")
C.append("/* --- 汉字 / 全角标点 (%d 个 x %d B = %d B) --- */" % (len(used_wide), 120, len(used_wide)*120))
C.append("const kh_cjk_glyph_t kh_cjk_font[] = {")
for ch in used_wide:
    b=WIDE[ch]
    C.append("    { 0x%04X, {  /* %s */" % (ord(ch), ch))
    for r in range(30):
        row=b[r*4:(r+1)*4]
        C.append("        "+", ".join("0x%02X"%v for v in row)+(("," if r<29 else "")))
    C.append("    } },")
C.append("};")
C.append("const int kh_cjk_font_count = %d;" % len(used_wide))
C.append("")
C.append("/* --- 半角 ASCII (%d 个 x %d B = %d B) --- */" % (len(used_narrow),16,len(used_narrow)*16))
C.append("const kh_asc_glyph_t kh_asc_font[] = {")
for ch in used_narrow:
    b=NARROW[ch]
    nm = "'\\\\'" if False else ch
    lit = ("(char)0x%02X" % ord(ch)) if ord(ch) > 127 else ("'\\''" if ch == "'" else "'%s'" % ch)
    C.append("    { %s, { %s } },  /* U+%04X */" % (lit, ", ".join("0x%02X"%v for v in b), ord(ch)))
C.append("};")
C.append("const int kh_asc_font_count = %d;" % len(used_narrow))
C.append("")
C.append("/* --- 引导页文案（逐字锁定，与 src/version.h 的定稿一致） --- */")
for i,(s,_) in enumerate(LINES,1):
    cps=", ".join("0x%04X"%ord(c) for c in s)
    C.append("/* L%d: %s */" % (i, s))
    C.append("static const unsigned short bl%d[] = { %s };" % (i, cps))
C.append("")
C.append("const kh_banner_line_t kh_banner_lines[] = {")
for i,(s,col) in enumerate(LINES):
    y = 4 + 32*i
    C.append("    { bl%d, %d, %d, %3d },  /* %s */" % (i+1, len(s), col, y, s))
C.append("};")
C.append("const int kh_banner_line_count = %d;" % len(LINES))
body = "\n".join(C) + "\n"
# 只有发布版引导页走图形模式；dev 版保持原样，故整份字模不编进 dev 内核。
body = body.replace('#include "gfxfont.h"',
                    '#include "gfxfont.h"\n\n#if KH_BANNER_RELEASE', 1)
open(OUT,"w").write(body + "\n#endif /* KH_BANNER_RELEASE */\n")

print("wide", len(used_wide), "narrow", len(used_narrow))
print("wide list", "".join(used_wide))
print("narrow list", used_narrow)
