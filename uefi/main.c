/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - UEFI 引导器（Build 13）
 *
 *  做的事：
 *    1. 从 GOP 拿线性帧缓冲，写进 0x9000 的 bootinfo（内核据此渲染）
 *    2. 把 UEFI 内存映射翻译成 E820 表写进 0x8000 / 0x8F00，
 *       内核 pmm_init() 因此不用改一行代码
 *    3. 把内嵌的 kernel.bin 拷到 0x10000
 *    4. ExitBootServices，铺好 64->32 位垫片，跳进内核
 *
 *  kernel.bin 由 Makefile 用 objcopy -I binary 嵌进本 PE，符号名固定为
 *  _binary_kernel_bin_start / _end，所以不需要 SimpleFileSystem 支持。
 * ============================================================ */

#include "efi.h"
#include "../src/bootinfo.h"

#define KH_TRAMP_ADDR      0x7000u     /* 与 uefi/entry.asm 的 TRAMPOLINE_BASE 一致 */
#define KH_KERNEL_ADDR     0x10000u
#define KH_KERNEL_MAX      65536u      /* 128 扇区，与 boot.asm / Makefile 对齐 */
#define KH_E820_ADDR       0x8000u
#define KH_E820_COUNT_ADDR 0x8F00u
#define KH_E820_MAX        200u

extern char kh_tramp_start[];
extern const u32 kh_tramp_size;

extern char _binary_kernel_bin_start[];
extern char _binary_kernel_bin_end[];

static efi_boot_services *BS;
static efi_simple_text_output *ConOut;

/* ---------------- COM1 串口（给 CI 当判据用） ----------------
 * 屏幕输出固件能看见，但 GitHub Actions 没有屏幕。把同样的字符镜像到
 * COM1，QEMU 的 -serial file/stdio 就能抓到，uefi_verify.py 据此断言
 * 「UEFI loader 的确跑起来了、内核的确进了 GOP 路径」。
 * 初始化 115200 8N1，与内核 serial.c 的配置一致。 */
static inline void outb(u16 port, u8 val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline u8 inb(u16 port)
{
    u8 v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void serial_init(void)
{
    outb(0x3F9, 0x00);   /* 关中断 */
    outb(0x3FB, 0x80);   /* DLAB=1 */
    outb(0x3F8, 0x01);   /* 除数低字节：115200 */
    outb(0x3F9, 0x00);   /* 除数高字节 */
    outb(0x3FB, 0x03);   /* 8N1 */
    outb(0x3FA, 0xC7);   /* FIFO */
    outb(0x3FC, 0x0B);   /* DTR/RTS/OUT2 */
}

static void serial_putc(char c)
{
    while (!(inb(0x3FD) & 0x20)) { }
    outb(0x3F8, (u8)c);
}

/* ---------------- 小工具（无 libc） ---------------- */
static void mem_copy(void *dst, const void *src, u64 n)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--) *d++ = *s++;
}

static void put_str(const char *s)
{
    char16 buf[192];
    int i = 0;
    while (*s && i < 190) {
        char c = *s++;
        if (c == '\n') buf[i++] = '\r';
        buf[i++] = (char16)c;
    }
    buf[i] = 0;
    if (ConOut) {
        /* 只走 ConOut：固件自己会把 ConsoleOut 镜像到串口终端（OVMF 的
         * TerminalDxe 就是这样），这里再直写 COM1 会让同一行出现两份，
         * 而且两边时序交错，把 "GOP : 1280x800 @ 32bpp" 拼成
         * "12801280xx800800 @  @ 3232bpp"，CI 的正则一行都匹配不上。 */
        ConOut->OutputString(ConOut, buf);
    } else {
        /* 没有 ConsoleOut 的极端情况下退回直写 COM1，至少留下日志。 */
        for (int k = 0; k < i; k++) {
            serial_putc((buf[k] == '\r') ? '\n' : (char)buf[k]);
        }
    }
}

static void put_hex32(u32 v)
{
    static const char hex[] = "0123456789ABCDEF";
    char out[11];
    out[0] = '0'; out[1] = 'x';
    for (int i = 0; i < 8; i++) out[2 + i] = hex[(v >> ((7 - i) * 4)) & 0xF];
    out[10] = 0;
    put_str(out);
}

static void put_dec(u64 v)
{
    char tmp[24];
    int n = 0;
    if (!v) tmp[n++] = '0';
    while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    char out[25];
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0;
    put_str(out);
}

/* ---------------- E820 翻译 ---------------- */
static u32 e820_type(u32 efi_type)
{
    switch (efi_type) {
    case EFI_CONVENTIONAL_MEMORY:
    case EFI_LOADER_CODE:
    case EFI_LOADER_DATA:
    case EFI_BOOT_SERVICES_CODE:
    case EFI_BOOT_SERVICES_DATA:
        return 1;                    /* 可用内存 */
    case 9:                          /* EFI_ACPI_RECLAIM_MEMORY */
        return 3;
    case EFI_ACPI_MEMORY_NVS:
        return 4;
    default:
        return 2;                    /* 保留 */
    }
}

struct e820_entry_packed {
    u64 base;
    u64 length;
    u32 type;
    u32 acpi;
} __attribute__((packed));

/* ---------------- 主流程 ---------------- */
efi_status EFIAPI efi_main(efi_handle image_handle, efi_system_table *st)
{
    BS = st->BootServices;
    ConOut = st->ConOut;
    serial_init();

    BS->SetWatchdogTimer(0, 0, 0, (char16 *)0);
    ConOut->SetAttribute(ConOut, 0x0F);
    ConOut->ClearScreen(ConOut);

    put_str("Kuiheng / UEFI loader (Build 13)\n");
    put_str("nightglean - 32-bit kernel via GOP framebuffer\n\n");

    /* ---- 1. GOP ---- */
    efi_gop *gop = (efi_gop *)0;
    efi_handle *handles = (efi_handle *)0;
    unsigned long nhandles = 0;
    if (BS->LocateHandleBuffer(2 /*ByProtocol*/, &GOP_GUID, (void *)0,
                               &nhandles, &handles) == EFI_SUCCESS) {
        for (unsigned long i = 0; i < nhandles && !gop; i++) {
            efi_gop *cand = (efi_gop *)0;
            if (BS->HandleProtocol(handles[i], &GOP_GUID, (void **)&cand) == EFI_SUCCESS &&
                cand && cand->Mode && cand->Mode->Info) {
                gop = cand;
            }
        }
    }
    if (!gop) {
        put_str("No GOP found: firmware offers no graphics output.\n");
        BS->Stall(3000000);
        return 1;
    }

    efi_gop_protocol_mode *pmode = gop->Mode;
    efi_gop_mode_info *info = pmode->Info;

    if (info->PixelFormat == 3 /*BltOnly*/ || !info->HorizontalResolution) {
        put_str("GOP is BltOnly (no linear framebuffer) - cannot boot.\n");
        BS->Stall(3000000);
        return 1;
    }
    if (pmode->FrameBufferBase == 0 || pmode->FrameBufferBase >= 0x100000000ULL) {
        put_str("Framebuffer address above 4 GB - 32-bit kernel cannot map it.\n");
        BS->Stall(3000000);
        return 1;
    }

    u32 bpp = 32;
    u32 pitch = info->PixelsPerScanLine * (bpp / 8u);

    put_str("GOP      : ");
    put_dec(info->HorizontalResolution); put_str("x");
    put_dec(info->VerticalResolution);   put_str(" @ ");
    put_dec(bpp); put_str("bpp, pitch ");
    put_dec(pitch); put_str("\n");
    put_str("fb base  : "); put_hex32((u32)pmode->FrameBufferBase);
    put_str(" ("); put_dec(pmode->FrameBufferSize >> 20); put_str(" MB)\n");

    /* ---- 2. 内存映射 -> E820 ---- */
    static u8 map_buf[16384] __attribute__((aligned(16)));
    unsigned long map_size = sizeof(map_buf);
    unsigned long map_key = 0;
    unsigned long desc_size = 0;
    u32 desc_ver = 0;

    if (BS->GetMemoryMap(&map_size, map_buf, &map_key, &desc_size, &desc_ver) != EFI_SUCCESS) {
        put_str("GetMemoryMap failed.\n");
        BS->Stall(3000000);
        return 1;
    }

    struct e820_entry_packed *e820 = (struct e820_entry_packed *)(u64)KH_E820_ADDR;
    u32 ecount = 0;
    for (u8 *p = map_buf; p < map_buf + map_size && ecount < KH_E820_MAX; p += desc_size) {
        efi_memory_desc *d = (efi_memory_desc *)p;
        if (!d->NumberOfPages) continue;
        u64 base = d->PhysicalStart;
        u64 bytes = d->NumberOfPages << 12;
        if (base >= 0x100000000ULL) continue;                 /* 32 位内核够不着 */
        if (base + bytes > 0x100000000ULL) bytes = 0x100000000ULL - base;
        e820[ecount].base = base;
        e820[ecount].length = bytes;
        e820[ecount].type = e820_type(d->Type);
        e820[ecount].acpi = 0;
        ecount++;
    }
    *(volatile u16 *)(u64)KH_E820_COUNT_ADDR = (u16)ecount;

    put_str("E820     : "); put_dec(ecount); put_str(" entries at 0x8000\n");

    /* ---- 3. 内核映像检查 + 拷贝 ---- */
    u64 ksize = (u64)(_binary_kernel_bin_end - _binary_kernel_bin_start);
    put_str("kernel   : "); put_dec(ksize); put_str(" bytes -> 0x10000\n");
    if (ksize == 0 || ksize > KH_KERNEL_MAX) {
        put_str("Kernel image size out of range (max 64 KB).\n");
        BS->Stall(3000000);
        return 1;
    }
    /* 0x10000 是传统低内存。拷内核之前必须确认这段没被固件征用
     * （运行时服务 / ACPI / MMIO 都动不得），也不能盖住正在跑的 loader 自己。 */
    u64 dst_lo = KH_KERNEL_ADDR;
    u64 dst_hi = KH_KERNEL_ADDR + ksize;
    u64 self = (u64)(void *)&efi_main;
    u64 self_end = self + 0x10000;                 /* 保守上界，PE 本体约 36 KB */
    if (self < dst_hi && self_end > dst_lo) {
        put_str("Kernel target 0x10000 overlaps the loader image - refusing.\n");
        BS->Stall(3000000);
        return 1;
    }
    for (u8 *p = map_buf; p < map_buf + map_size; p += desc_size) {
        efi_memory_desc *d = (efi_memory_desc *)p;
        u64 lo = d->PhysicalStart;
        u64 hi = lo + (d->NumberOfPages << 12);
        if (hi <= dst_lo || lo >= dst_hi) continue;
        if (d->Type == 5 || d->Type == 6 ||                 /* RuntimeServicesCode/Data */
            d->Type == 8 || d->Type == 9 || d->Type == 10 || /* Unusable/ACPI Reclaim/NVS */
            d->Type == 11 || d->Type == 12 || d->Type == 13) { /* MMIO / MMIO Port / Pal */
            put_str("Low memory at 0x10000 is claimed by firmware (type ");
            put_dec(d->Type);
            put_str(") - refusing to overwrite.\n");
            BS->Stall(3000000);
            return 1;
        }
    }

    mem_copy((void *)(u64)KH_KERNEL_ADDR, _binary_kernel_bin_start, ksize);

    /* ---- 4. bootinfo（0x9000） ---- */
    volatile u8 *raw = (volatile u8 *)(u64)KH_BOOTINFO_ADDR;
    for (unsigned int i = 0; i < sizeof(struct kh_bootinfo); i++) raw[i] = 0;

    volatile struct kh_bootinfo *bi = (volatile struct kh_bootinfo *)(u64)KH_BOOTINFO_ADDR;
    bi->magic        = KH_BOOTINFO_MAGIC;
    bi->version      = KH_BOOTINFO_VERSION;
    bi->flags        = KH_BOOTINFO_FLAG_FB | KH_BOOTINFO_FLAG_UEFI;
    bi->fb_addr      = (u32)pmode->FrameBufferBase;
    bi->fb_pitch     = pitch;
    bi->fb_width     = info->HorizontalResolution;
    bi->fb_height    = info->VerticalResolution;
    bi->fb_bpp       = bpp;
    bi->fb_format    = (info->PixelFormat == 1) ? KH_FBFMT_BGR : KH_FBFMT_RGB;
    bi->fb_red_pos   = (info->PixelFormat == 2) ? (u8)__builtin_ctz(info->PixelInformation.RedMask) : 0;
    bi->fb_green_pos = (info->PixelFormat == 2) ? (u8)__builtin_ctz(info->PixelInformation.GreenMask) : 0;
    bi->fb_blue_pos  = (info->PixelFormat == 2) ? (u8)__builtin_ctz(info->PixelInformation.BlueMask) : 0;
    bi->mem_upper_kb = 0;

    /* ---- 5. 铺 64 -> 32 位垫片 ---- */
    mem_copy((void *)(u64)KH_TRAMP_ADDR, kh_tramp_start, kh_tramp_size);

    put_str("jumping to protected mode...\n");
    BS->Stall(300000);

    /* ---- 6. 退出启动服务，跳内核 ----
     * 修复 U1/U2：
     *   U2 原来每轮开头都写 map_size = sizeof(map_buf)，把上一轮
     *      GetMemoryMap 因 EFI_BUFFER_TOO_SMALL 回填的"真实所需大小"覆盖掉，
     *      所以重试永远用同一个偏小的缓冲，必然继续 BUFFER_TOO_SMALL —— 重试形同虚设。
     *      现在第一轮用整个缓冲区，之后的轮次沿用回填值（不超缓冲区上限）。
     *   U1 原来循环跑完不管成没成功都无条件跳内核。若 ExitBootServices 一直失败，
     *      固件仍持有定时器/中断，跳过去就是随机三连崩。
     *      现在失败就打印原因并停住，不再无脑跳。 */
    efi_status es = (efi_status)~0ull;   /* 非 EFI_SUCCESS 的哨兵值 */
    for (unsigned int attempt = 0; attempt < 4; attempt++) {
        if (attempt == 0) {
            map_size = sizeof(map_buf);
        } else if (map_size > sizeof(map_buf)) {
            map_size = sizeof(map_buf);   /* 回填值比缓冲还大，只能按缓冲上限再来 */
        }
        es = BS->GetMemoryMap(&map_size, map_buf, &map_key, &desc_size, &desc_ver);
        if (es != EFI_SUCCESS) {
            BS->Stall(10000);             /* 让固件先把该收的收了 */
            continue;
        }
        es = BS->ExitBootServices(image_handle, map_key);
        if (es == EFI_SUCCESS) break;
        /* 失败通常还是因为内存图变了：下一轮重新取图（map_size 保留回填值）。 */
    }

    if (es != EFI_SUCCESS) {
        put_str("ExitBootServices failed, staying in firmware (no jump)\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    void (*tramp)(u32) = (void (*)(u32))(u64)KH_TRAMP_ADDR;
    tramp(KH_KERNEL_ADDR);
    for (;;) { __asm__ volatile ("hlt"); }
    return 0;
}
