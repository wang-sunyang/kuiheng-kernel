# UEFI 引导（Build 13）

夔衡 Kuiheng 同一份 `kernel.bin` 现在有两条引导路径：

| 路径 | 入口 | 输出 | 固件 |
|------|------|------|------|
| BIOS/MBR | `src/boot.asm`，512 B 引导扇区 → 16 位实模式 → 保护模式 | VGA 文本模式 / VGA 13h | 传统 BIOS，或开了 CSM 的 UEFI |
| UEFI/GOP | `uefi/` 下的 PE32+ 应用 `BOOTX64.EFI` | GOP 线性帧缓冲 | 纯 UEFI 固件（不需要 CSM） |

两条路径进入的是**同一个** `_kernel_entry`，栈都是 `0x90000`。

## 为什么不用 EDK2

`GNU ld` 自带 `i386pep` 目标，能直接产出 PE32+，因此不需要 EDK2 / MSVC / mingw：

```
ld -m i386pep -T uefi/link.ld --subsystem 10 --image-base 0x10000000 \
   --section-alignment 0x1000 --file-alignment 0x200 --enable-reloc-section
```

- `--subsystem 10` 就是 `EFI_APPLICATION`
- `--image-base 0x10000000` 与 `uefi/link.ld` 里的 `. = 0x10000000` 必须一致，否则 PE 段
  会落在 image base 以下，固件加载时按 RVA 重定位就会错位
- `--enable-reloc-section` 保证 `.reloc` 非空：固件不保证把镜像加载到 0x10000000

## 引导流程

`uefi/entry.asm`（`_start`，win64 汇编）只是转接：

```
rcx = ImageHandle, rdx = SystemTable  →  call efi_main  →  ret
```

`uefi/main.c` 的 `efi_main()` 依次做：

1. `serial_init()`：COM1，115200 8N1，作为 `ConOut` 为空时的兜底通道。正常路径下
   `put_str()` 只写 `ConOut`：OVMF 的 TerminalDxe 已经把 ConsoleOut 镜像到串口，再直写
   COM1 会让同一行在 `-serial` 日志里出现两份并逐字符交错（`1280x800 @ 32bpp` 被拼成
   `12801280xx800800 @  @ 3232bpp`），CI 的正则全部失配。无头环境（CI / `-display none`）
   靠固件这份串口镜像就能断言 UEFI 路径真的跑到了。
2. `LocateProtocol(EFI_GRAPHICS_OUTPUT_PROTOCOL)`，读 `Mode->Info` 拿分辨率、像素格式、
   `PixelsPerScanLine`；拒绝 `PixelFormatBltOnly`（那是纯 blit，没有可写的线性帧缓冲），
   拒绝帧缓冲基址 ≥ 4 GiB（32 位内核的页表映射不到）。
3. `GetMemoryMap()`，把 UEFI 描述符翻译成 E820 项写到 `0x8000`（上限 128 条，计数值在 `0x8F00`）。
4. 检查目标区间：`kernel.bin` 要落到 `0x10000`，先确认这段低内存没被
   `RuntimeServicesCode/Data`、`Unusable`、`ACPI Reclaim/NVS`、`MMIO` 占用，也没压到 loader 自身。
5. 填 `struct kh_bootinfo` 到 `0x9000`：magic `KHBI`（`0x4B484249`）、version 1、
   flags `KH_BOOTINFO_FLAG_FB | KH_BOOTINFO_FLAG_UEFI`、帧缓冲地址/行长/宽高/色深/格式、
   RGB 位偏移、`mem_upper_kb`。
6. 把内嵌的 `kernel.bin` 拷到 `0x10000`。
7. `ExitBootServices(MapKey)`；若返回 `EFI_INVALID_PARAMETER`（期间有内存分配），重新取 map 再试。
8. 把 `kh_tramp_start..kh_tramp_end` 这段垫片拷到 `0x7000`，远跳过去：
   清 `CR0.PG` 退出分页、清 `EFER.LME` / `CR4.PAE` 退出长模式、装本垫片自带的扁平 GDT、
   `esp = 0x90000`、`jmp` 内核入口。

内核侧不需要为新路径改协议：`src/kernel.c` 发现 `KHBI` 魔数且带 `FLAG_FB` 就走
`kh_fbcon_active()` 分支，`print_at()` 直接往 GOP 帧缓冲画字，串口打
`BOOT: UEFI/GOP framebuffer`；否则退回原来的 VGA 文本模式（`BOOT: BIOS/VGA text mode`）。

## 构建与运行

```bash
# 依赖：nasm、gcc、binutils(objcopy/ld)、mtools、OVMF、qemu-system-x86
sudo apt-get install nasm gcc binutils mtools ovmf qemu-system-x86

make          # 先出 BIOS 版镜像（UEFI 应用内嵌的是这份 kernel.bin）
make uefi     # 出 build-uefi/BOOTX64.EFI，并跑 tools/verify/efi_verify.py 静态校验
make esp      # 把 EFI 应用放进 FAT 镜像的 \EFI\BOOT\BOOTX64.EFI
make run-uefi # QEMU + OVMF 启动（q35，无 CSM）
```

`make uefi` 里的校验脚本 `tools/verify/efi_verify.py` 会检查：MZ/PE 签名、
`Machine = 0x8664`、`Subsystem = 10`、`EXECUTABLE_IMAGE`、入口落在 `.text` 内、
`.reloc` 非空，以及 **内嵌的 `kernel.bin` 与独立构建产物逐字节一致**——防止 EFI 应用
带的是上一次构建的旧内核。

`make run-uefi` 默认用 `/usr/share/OVMF/OVMF_CODE.fd`，可用 `OVMF=` 覆盖。OVMF 不带 CSM，
能起来就说明走的确实是 UEFI 路径。

## CI 验收

`kuiheng-build013-uefi` workflow 在 `ubuntu-24.04` 上跑两件事：

- `make` / `make BANNER=release` → 大小与结构、QEMU（BIOS）启动验收
- `make uefi` / `make esp` → `efi_verify.py` 静态校验 + `tools/verify/uefi_verify.py`
  在 OVMF 上真启动，串口断言 loader 跑起来、拿到 GOP、E820 翻译成功、跳转发生、
  内核认到 `BOOT: UEFI/GOP framebuffer`、引导页文案出现，并 screendump 确认帧缓冲
  真的画出了东西（不是黑屏）

## 明确的限制

- **只在 OVMF（q35）上验证过，真机仍未验证**。真机流程与 PASS/FAIL 判据见
  [`REAL-HARDWARE-VERIFICATION.md`](REAL-HARDWARE-VERIFICATION.md)。
- **只有 x86_64 固件**（`BOOTX64.EFI`）；32 位 UEFI（IA32）固件没有入口。
- **没有签名**，Secure Boot 开启时会被拒绝，需关闭 Secure Boot 或自行签名。
- **帧缓冲必须在 4 GiB 以下**且线性可写；`BltOnly` 或高地址帧缓冲会打印原因后拒绝启动
  （32 位内核映射不到）。
- **E820 上限 128 条**，超出会被截断（UEFI 内存描述符在虚拟化环境下可能很多）。
- 退出 boot services 后不再调用任何固件服务（不用 Runtime Services）。
- 引导页仍绘制在 GOP 帧缓冲上，观感与 VGA 版一致；`docs/build-0xx-screenshot.png`
  那批截图是 BIOS 路径拍的。
