/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - 文本模式中文兜底 (Build 013 / 0012)
 *
 *  为什么是「烧字库」这条路：
 *    80x25 文本模式一个字符格 = 8x16 像素，字库在 plane 2（卡上 64KB
 *    窗口里的一块），256 个 CP437 字形全部占满。想让「夔」这种 23 画的
 *    字在文本模式出现，唯一不改硬件模式的办法就是接手几个没人用的
 *    字形槽位。CP437 的控制码 0x01..0x05 在屏幕上不会有任何正常输出，
 *    正好拿来当容器，制表符、字母、方块一个都不动。
 *
 *  为什么汉字占两格：
 *    一格的宽度只有 8 像素，16x16 的点阵必须横跨两个字符格才装得下。
 *    屏幕上 9-dot 模式下每格 9 像素宽，所以两格 = 18 像素装 16 像素的
 *    字形（实测多出的两列落在字形内部/右缘，见报告的像素对照）。
 *
 *  为什么写之前要改寄存器：
 *    文本模式下 CPU 看到的 A0000 不是 plane 2，直接写会写到字符/属性
 *    平面上去（把屏幕写坏）。标准做法是临时把显存窗口移到 A0000、
 *    关掉 odd-even/chain4、map mask 只选 plane 2，写完再原样恢复。
 *    这几步只影响显存寻址，不影响 CRTC 时序，屏幕不会闪。
 *
 *  为什么 13h 引导页不会把它冲掉：
 *    gfx.c 的 font_save() 在 13h 清屏之前把整个 8192 字节 plane 2 存进
 *    RAM，font_restore() 再逐字节写回。所以只要在切 13h 之前烧好字库，
 *    走一圈图形模式回来字形还在（报告的 verify 证据就是这个）。
 *
 *  本文件不含任何中断/异常/调度/syscall 代码。
 * ============================================================ */

#include "txtfont.h"
#include "txtfont_glyphs.h"

#define VGA_MEM  ((volatile unsigned char *)0xA0000u)

static inline void outb(unsigned short port, unsigned char v)
{
    __asm__ volatile ("outb %0, %1" :: "a"(v), "Nd"(port));
}

static void wreg(unsigned short ip, unsigned short dp, int idx, unsigned char v)
{
    outb(ip, (unsigned char)idx);
    outb(dp, v);
}

void kh_text_font_install(void)
{
    int i;

    /* 1) A0000 变成一个可按 plane 选通的顺序窗口（只寻址，不改时序） */
    wreg(0x3C4, 0x3C5, 4, 0x06);   /* seq: 关 chain4、关 odd-even */
    wreg(0x3CE, 0x3CF, 6, 0x00);   /* GC : 显存窗口 A0000..BFFFF */
    wreg(0x3CE, 0x3CF, 5, 0x00);   /* GC : 写模式 0、非 odd-even */
    wreg(0x3CE, 0x3CF, 8, 0xFF);   /* GC : 位掩码全开 */
    wreg(0x3C4, 0x3C5, 2, 0x04);   /* seq: map mask 只写 plane 2 = 字库 */

    /* 2) 逐槽写 32 字节；槽位 0（空白）跳过，所以从 0x20 开始 */
    for (i = 0; i < KH_TXT_SLOTS * KH_TXT_SLOT_B; i++) {
        VGA_MEM[KH_TXT_SLOT_B + i] = kh_txt_font[i];
    }

    /* 3) 恢复 03h 文本模式寄存器，屏幕其它内容一个字节没动 */
    wreg(0x3C4, 0x3C5, 2, 0x03);   /* map mask: plane 0/1 */
    wreg(0x3C4, 0x3C5, 4, 0x02);   /* odd-even 回开 */
    wreg(0x3CE, 0x3CF, 5, 0x10);   /* GC : 文本模式 odd-even */
    wreg(0x3CE, 0x3CF, 6, 0x0E);   /* GC : 窗口回 B8000..BFFFF */
}
