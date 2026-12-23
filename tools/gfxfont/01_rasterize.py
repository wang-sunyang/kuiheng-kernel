#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""把引导页文案里的每个字光栅化成 1 bit 点阵 -> glyphs.json

依赖：ImageMagick 6/7 的 convert、Noto Sans CJK SC、DejaVu Sans Mono。
这不是构建步骤，只有改文案/换字体时才需要重跑；产物已提交为 src/gfxfont.c。

    python3 tools/gfxfont/01_rasterize.py            # -> glyphs.json
"""
import subprocess, zlib, struct, json

CJKF = "Noto-Sans-CJK-SC"
MONO = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"

def gray(args):
    out = subprocess.run(["convert"]+args+["-depth","8","pgm:-"],capture_output=True,check=True).stdout
    assert out[:2] == b'P5'
    i=2; vals=[]
    while len(vals)<3:
        while out[i:i+1].isspace(): i+=1
        s=b''
        while not out[i:i+1].isspace():
            s+=out[i:i+1]; i+=1
        vals.append(int(s))
    i+=1; W,H,_=vals; data=out[i:i+W*H]
    return W,H,[[1 if data[y*W+x]>127 else 0 for x in range(W)] for y in range(H)]

def cjk(ch, size=30):
    return gray(["-size","%dx%d"%(size,size),"-background","black","-fill","white",
                 "-font",CJKF,"-pointsize",str(size),"+antialias",
                 "-gravity","center","label:"+ch])

def asc(ch, w=8, h=16, pts=13, base=12):
    esc = ch.replace('\\','\\\\').replace("'","")
    return gray(["-size","%dx%d"%(w,h),"xc:black","-fill","white","-font",MONO,
                 "-pointsize",str(pts),"+antialias",
                 "-draw","text 0,%d '%s'"%(base, esc)])

WIDE = "夔衡长夜拾星鼓一响雷霆有律，。—"
NARROW = "abcdefghiklmnoprstuKOS0126. ·"

def pack_wide(px, w=30, h=30, rowbytes=4):
    out=[]
    for y in range(h):
        v=0
        for x in range(w): v=(v<<1)|px[y][x]
        v <<= (rowbytes*8-w)
        out += [(v>>24)&0xff,(v>>16)&0xff,(v>>8)&0xff,v&0xff]
    return out

def pack_narrow(px, w=8, h=16):
    out=[]
    for y in range(h):
        v=0
        for x in range(w): v=(v<<1)|px[y][x]
        out.append(v)
    return out

wide = {ch: pack_wide(cjk(ch)[2]) for ch in WIDE}
narrow = {ch: pack_narrow(asc(ch)[2]) for ch in NARROW}
json.dump({"wide":{k:v for k,v in wide.items()},"narrow":narrow}, open("glyphs.json","w"))
print("wide", len(wide), len(wide)*120, "B; narrow", len(narrow), len(narrow)*16, "B; total", len(wide)*120+len(narrow)*16, "B")
