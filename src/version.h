/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - 版本与命名常量（唯一真源）
 *  Build 013: naming ladder + version single source of truth
 *
 *  Naming ladder — three layers, never mixed:
 *    VENDOR    厂牌   : nightglean / 长夜拾星
 *                       -> GitHub org, 出品方署名 (presents / kernel 署名)
 *    PRODUCT   产品   : 夔衡 / Kuiheng
 *                       -> 内核名、repo 名、uname -s
 *    SIGNATURE 内核署名: a nightglean kernel · 长夜拾星
 *
 *  Rules enforced by this header:
 *    - `uname -s` must print KH_SYSNAME ("kuiheng"), never the vendor.
 *    - The vendor name never appears as the product name in the banner's
 *      product line, the repo name, or uname.
 * ============================================================ */
#ifndef KH_VERSION_H
#define KH_VERSION_H

/* --- 版本号：全仓库唯一定义处 --- */
#define KH_VERSION          "0.1.0"
#define KH_VERSION_MAJOR    0
#define KH_VERSION_MINOR    1
#define KH_VERSION_PATCH    0

/* --- 产品层：夔衡 / Kuiheng --- */
#define KH_SYSNAME          "kuiheng"        /* uname -s */
#define KH_PRODUCT_ASCII    "Kuiheng"        /* 纯 ASCII 产品名 */
#define KH_PRODUCT_CJK      "夔衡"            /* 中文产品名 (U+5914 U+8861) */

/* --- 厂牌层：nightglean / 长夜拾星 --- */
#define KH_VENDOR_ASCII     "nightglean"
#define KH_VENDOR_CJK       "长夜拾星"

/* --- 内核署名层 --- */
#define KH_SIGNATURE_CJK    "a nightglean kernel · 长夜拾星"
#define KH_SIGNATURE_ASCII  "a nightglean kernel"

/* --- 发布版引导页文案（slogan 不得新增/改写） --- */
#define KH_SLOGAN_CJK       "夔鼓一响，雷霆有律。"
#define KH_TAGLINE          "2026 — redefining the OS."

/* --- 片头节奏（Build 016）---
 * 发布版在 "nightglean presents" 与产品行之间的那一拍静默。
 * 空行是空间留白，延时是时间留白 —— 长夜拾星要有夜的长度。
 * 200-500ms 是"仪式"，超过 1s 就变成"卡住"。单一真源，可审计。 */
#define KH_BANNER_DELAY_MS   350u

/* --- 交互提示符 --- */
#define KH_PROMPT           "kuiheng> "
#define KH_PROMPT_LEN       9            /* sizeof(KH_PROMPT) - 1 */

#endif /* KH_VERSION_H */
