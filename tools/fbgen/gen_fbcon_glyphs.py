#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# ============================================================
#  夔衡 Kuiheng - GOP framebuffer console 8x16 ASCII 字库生成器
#
#  UEFI/GOP 下没有 VGA 文本模式，也没有 BIOS 8x16 字库可借，所以
#  fbcon 需要自带一份 8x16 点阵。这里用 DejaVu Sans Mono 光栅化
#  ASCII 0x20..0x7E（95 个可打印字符）得到 1bpp 位图。
#
#  输出格式与 VGA 8x16 字库一致：
#    每个字形 16 字节，每字节一行，bit7 = 最左像素
#  这样 fbcon 渲染器可以同时吃这份 ASCII 表和仓库里已有的
#  txtfont_glyphs.h（夔/衡/— 等 5 个 16x16 半角槽）而无分支差异。
#
#  用法: python3 tools/fbgen/gen_fbcon_glyphs.py > src/fbcon_glyphs.h
# ============================================================
import sys
from PIL import Image, ImageDraw, ImageFont

FONT_CANDIDATES = [
    "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
]
FONT_SIZE = 14          # 8x16 格内可辨识的最大等宽字号
CELL_W, CELL_H = 8, 16
FIRST, LAST = 0x20, 0x7E


def load_font():
    for p in FONT_CANDIDATES:
        try:
            return ImageFont.truetype(p, FONT_SIZE)
        except OSError:
            continue
    raise SystemExit("找不到 DejaVuSansMono.ttf，无法生成字库")


def glyph_rows(font, ch):
    img = Image.new("L", (CELL_W, CELL_H), 0)
    d = ImageDraw.Draw(img)
    # anchor="la" 左对齐顶部；上移 2px 让字身占满 16 行、降部（g/p/y）仍落在格内
    d.text((0, -2), ch, fill=255, font=font, anchor="la")
    rows = []
    px = img.load()
    for y in range(CELL_H):
        b = 0
        for x in range(CELL_W):
            if px[x, y] >= 100:
                b |= 0x80 >> x
        rows.append(b)
    return rows


def main():
    font = load_font()
    out = []
    out.append("/* SPDX-License-Identifier: MIT */")
    out.append("/* 自动生成，勿手改。/tools/fbgen/gen_fbcon_glyphs.py")
    out.append(" *")
    out.append(" *  fbcon 8x16 ASCII 点阵（0x20..0x7E），DejaVu Sans Mono 光栅化。")
    out.append(" *  每字形 16 字节，每字节一行，bit7 = 最左像素（与 VGA 8x16 同布局）。")
    out.append(" */")
    out.append("#ifndef KH_FBCON_GLYPHS_H")
    out.append("#define KH_FBCON_GLYPHS_H")
    out.append("")
    out.append("#define KH_FB_ASCII_FIRST 0x%02X" % FIRST)
    out.append("#define KH_FB_ASCII_LAST  0x%02X" % LAST)
    out.append("")
    out.append("static const unsigned char kh_fb_ascii[%d][16] = {" % (LAST - FIRST + 1))
    for code in range(FIRST, LAST + 1):
        rows = glyph_rows(font, chr(code))
        esc = chr(code)
        label = esc if 32 <= code < 127 else "?"
        out.append("    { /* 0x%02X '%s' */" % (code, label))
        for i in range(0, 16, 8):
            out.append("        " + ", ".join("0x%02X" % b for b in rows[i:i + 8]) + ",")
        out.append("    },")
    out.append("};")
    out.append("")
    out.append("#endif /* KH_FBCON_GLYPHS_H */")
    sys.stdout.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
