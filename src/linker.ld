/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - linker script
 *  Build 004: Export _kernel_end for the PMM
 * ============================================================ */

ENTRY(_kernel_entry)

SECTIONS
{
    . = 0x10000;

    .text : {
        *(.text)
    }

    .rodata : {
        *(.rodata)
    }

    .data : {
        *(.data)
    }

    /* 安全修复 S1：ring3 真正执行的用户代码（syscall_asm.asm 的
     * shell_program / user_program）单独成段，起止由链接器符号给出。
     * 原来用户汇编就混在 .text 里，而 .text 的首页正好是用户程序地址
     * 0x10000，页表只能整页授予 U/S=1 —— 于是内核代码页对 ring3 可写。
     * 现在用户代码独占页，内核 .text 不再被授予用户权限。 */
    . = ALIGN(4096);
    .usertext : {
        kh_user_text_start = .;
        *(.usertext*)
        kh_user_text_end = .;
    }

    /* Build 013 boot fix: ring3 shell 的 prompt / cmdline 单独放在一段，
     * 段的起止由链接器符号给出，内核代码增长时页号变化不会把 ring3
     * 要用的字符串挤出用户可写页（本次实测：.text 增长后 .rodata 从
     * 0x12000 漂到 0x13000，ring3 一写 cmdline 就 #PF）。 */
    . = ALIGN(4096);
    .userdata : {
        kh_user_data_start = .;
        *(.userdata*)
        kh_user_data_end = .;
    }

    /* 安全修复 S2：.userdata 之后必须 4KB 对齐再开始 .bss。
     * .userdata 只有 prompt + cmdline 几十个字节，原来 .bss 紧贴其后
     * 落在同一页 —— 而页权限是整页粒度，`.userdata` 那页既然要给 ring3
     * 可写，紧邻的 .bss 头部（页表、PMM 位图这些）就一并暴露给了用户态。
     * 加一道 ALIGN(4096)，让 .bss 从新的页开始，用户可写页里不再混内核数据。 */
    . = ALIGN(4096);
    .bss : {
        *(.bss)
        *(COMMON)
    }

    /* 4KB-align the end so the PMM can reserve whole pages */
    . = ALIGN(4096);
    _kernel_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
