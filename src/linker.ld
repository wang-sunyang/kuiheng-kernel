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
