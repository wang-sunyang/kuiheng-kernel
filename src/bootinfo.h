/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - 引导信息块（bootloader -> kernel ABI）
 *  UEFI 引导
 *
 *  两种引导方式共用同一份内核二进制：
 *    - BIOS/MBR：src/boot.asm 只填 E820（0x8000 / 0x8F00），本块保持全零
 *    - UEFI/GOP ：uefi/main.c 填 E820 + 本块（magic 有效），内核据此
 *                 切换到线性帧缓冲输出，不再触碰 0xB8000/VGA 端口
 *
 *  物理地址 0x9000 选在这里的原因：内核栈在 0x90000 向下增长，
 *  E820 缓冲在 0x8000，0x9000 这一段两边都不碰。
 * ============================================================ */
#ifndef KH_BOOTINFO_H
#define KH_BOOTINFO_H

#define KH_BOOTINFO_ADDR    0x9000
#define KH_BOOTINFO_MAGIC   0x4B484249u   /* 'KHBI' */
#define KH_BOOTINFO_VERSION 1u

#define KH_BOOTINFO_FLAG_FB   0x00000001u  /* 帧缓冲信息有效 */
#define KH_BOOTINFO_FLAG_UEFI 0x00000002u  /* 由 UEFI 应用引导 */

/* GOP pixel format 归一化：0 = RGB 顺序，1 = BGR 顺序 */
#define KH_FBFMT_RGB 0u
#define KH_FBFMT_BGR 1u

struct kh_bootinfo {
    unsigned int magic;
    unsigned int version;
    unsigned int flags;

    unsigned int fb_addr;      /* 帧缓冲物理基址 */
    unsigned int fb_pitch;     /* 每扫描行字节数（可能大于 width*bpp/8） */
    unsigned int fb_width;
    unsigned int fb_height;
    unsigned int fb_bpp;       /* 24 或 32 */
    unsigned int fb_format;    /* KH_FBFMT_RGB / KH_FBFMT_BGR */

    unsigned int fb_red_pos;   /* 各通道位移，由 GOP mask 推出 */
    unsigned int fb_green_pos;
    unsigned int fb_blue_pos;

    unsigned int mem_upper_kb; /* 仅供参考；内核以 E820 为准 */
};

/* 内核侧读取入口（物理地址直读，未开分页前也安全） */
static inline const struct kh_bootinfo *kh_bootinfo(void)
{
    return (const struct kh_bootinfo *)KH_BOOTINFO_ADDR;
}

static inline int kh_bootinfo_has_fb(void)
{
    const struct kh_bootinfo *bi = kh_bootinfo();
    return (bi->magic == KH_BOOTINFO_MAGIC &&
            bi->version == KH_BOOTINFO_VERSION &&
            (bi->flags & KH_BOOTINFO_FLAG_FB) != 0);
}

#endif /* KH_BOOTINFO_H */
