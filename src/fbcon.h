/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - GOP 帧缓冲文本控制台（Build 13）
 *
 *  只在 UEFI/GOP 引导时启用：把 80x25 字符网格绘制到线性帧缓冲，
 *  让内核原有的 putchar_at()/print_at() 语义原样可用。
 *  未启用时（BIOS 引导）内核继续直接写 0xB8000，本模块不参与。
 * ============================================================ */
#ifndef KH_FBCON_H
#define KH_FBCON_H

#define KH_FB_COLS 80
#define KH_FB_ROWS 25

/* 帧缓冲控制台是否可用（读 0x9000 引导信息块判定，幂等） */
int kh_fbcon_active(void);

/* 按 row*80+col 索引写/读一个字符格（低字节字符，高字节 VGA 属性） */
void         kh_fbcon_put(unsigned int index, unsigned short cell);
unsigned short kh_fbcon_get(unsigned int index);

/* 全屏重绘（用于 scroll 之后一次性刷新） */
void kh_fbcon_redraw(void);

/* 帧缓冲物理范围，供分页建立额外映射 */
unsigned int kh_fbcon_fb_addr(void);
unsigned int kh_fbcon_fb_bytes(void);

#endif /* KH_FBCON_H */
