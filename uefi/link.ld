/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - UEFI 应用链接脚本（PE32+ / x86_64）
 *
 *  用 GNU ld 的 i386pep 目标直接产出 PE32+，不依赖 objcopy 二次转换，
 *  因此 PE 头、段表、重定位表都由链接器按规范生成。
 *
 *  Entry 指向 entry.asm 的 _start；kernel.bin 以 -I binary 的形式
 *  嵌在 .data 里（只当数据用，不会被执行）。
 * ============================================================ */
ENTRY(_start)

SECTIONS
{
    /* 与 --image-base 一致：段 VMA 必须落在 ImageBase 之上，否则 ld 报
       "section below image base"。第一段留出 0x1000 给 PE 头 —— 段 RVA
       从 0x1000 起步，是固件加载器最保险的布局（RVA 0 会与 PE 头重叠）。 */
    . = 0x10000000 + 0x1000;

    .text ALIGN(0x1000) : {
        *(.text)
        *(.text.*)
    }

    .data ALIGN(0x1000) : {
        *(.rdata)
        *(.rdata.*)
        *(.rodata)
        *(.rodata.*)
        *(.data)
        *(.data.*)
    }

    .bss ALIGN(0x1000) : {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
