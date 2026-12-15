# 真机验证清单（Build 13）

> 状态：**未执行**。本文档是可执行的真机验证方案与记录表，不是验证结果。
> 现有全部验证结论（补丁重放、大小/结构/启动/键位、UEFI 静态校验与 OVMF 引导）
> 均来自 QEMU + OVMF（TCG 软件模拟），物理机零覆盖。

## 1. 为什么需要真机验证

QEMU 只覆盖了「按 spec 应该怎样」，物理机才能覆盖「固件和硬件实际怎样」：

| 未覆盖项 | QEMU/OVMF 无法暴露的原因 |
| --- | --- |
| 真实固件行为 | OVMF 只是 UEFI 的一种实现；各厂商固件的内存映射、Boot Manager 策略、Secure Boot 策略都不同 |
| 显卡输出路径 | QEMU 的 GOP 是软件模拟；真机 GOP 可能用 `BltOnly`、帧缓冲高于 4 GiB，或只在特定模式给出线性缓冲 |
| PS/2 键盘去抖与扫描码时序 | QEMU 注入按键无电气抖动、无 USB Legacy 转换 |
| 磁盘 CHS/LBA 读取时序 | QEMU 对 INT 13h 读取不校验真实盘时序与超时 |
| 冷启动 / 复位行为 | QEMU 复位是软件重放 |

## 2. 引导路径现状（Build 13）

镜像与 EFI 应用是**两条独立路径**，同一份 `kernel.bin`：

| 路径 | 产物 | 结构 | 适用固件 |
| --- | --- | --- | --- |
| BIOS/MBR | `build/kuiheng.img` | 1 个引导扇区（512 B）+ 128 个内核扇区，共 66048 B | 传统 BIOS，或开了 CSM 的主板 |
| UEFI/GOP | `build-uefi/BOOTX64.EFI` + `build-uefi/esp.img` | PE32+ EFI 应用，内嵌 `kernel.bin` | 纯 UEFI（无需 CSM） |

要点：

- `src/boot.asm` 仍是纯 16 位实模式引导扇区，只在 Legacy/CSM 下可用；
- `uefi/` 下是 PE32+ 应用，用 GOP 线性帧缓冲输出，经 64→32 位垫片进同一个
  `_kernel_entry`。原理与限制见 [`UEFI-BOOT.md`](UEFI-BOOT.md)；
- **UEFI 路径目前只在 OVMF 上验证过**，真机仍待验证；
- 两条路径都**没有签名**，Secure Boot 开启时会被拒绝。

## 3. 介质制作

产物取 CI artifact `kuiheng-build013-uefi-artifacts` 或本机构建。

### 3.1 BIOS/MBR 路径

先校验大小与哈希：

```
stat -c%s kuiheng.img                        # 期望 66048
sha256sum kuiheng.img
```

写入 U 盘（Linux，**确认 `/dev/sdX` 是 U 盘，写错会毁数据**）：

```
lsblk                                        # 先认盘符
sudo dd if=kuiheng.img of=/dev/sdX bs=512 conv=fsync status=progress
sudo sync
```

Windows 用 Rufus，模式必须选 **DD 镜像模式**，不要用 ISO 模式（ISO 模式会改引导结构）。

### 3.2 UEFI 路径

U 盘用 FAT32（或直接整盘刷 `esp.img`，那是 1.44 MB FAT12 软盘镜像，只适合虚拟机）。
手工做法：

```
sudo mkfs.vfat -F32 /dev/sdX1
sudo mount /dev/sdX1 /mnt
sudo mkdir -p /mnt/EFI/BOOT
sudo cp build-uefi/BOOTX64.EFI /mnt/EFI/BOOT/
sudo umount /mnt
```

固件只认 `\EFI\BOOT\BOOTX64.EFI` 这个固定路径，目录名大小写不敏感但位置不能变。

## 4. 测试机要求

- x86_64 主板；要测 BIOS 路径需能开 CSM / Legacy Boot，要测 UEFI 路径需能关 CSM；
- 关闭 Secure Boot（两条路径都无签名）；
- PS/2 或 USB 键盘一只；
- 可选：COM1 串口或 USB-TTL 线（引导页 UTF-8 原文本与 loader 日志都会输出到 COM1，
  串口参数 115200 8N1，与 `tools/verify/*.py` 一致）。

## 5. 执行步骤

### 5.1 BIOS/MBR 路径

1. 断电插入 U 盘，进 BIOS：Boot Mode 设 `Legacy/CSM`，Secure Boot `Disabled`，
   启动顺序把 U 盘置首。
2. 冷启动，记录是否出现引导页。
3. dev 版：应为一行 `夔衡 Kuiheng 0.1.0 — a nightglean kernel`；
   release 版：应为六行（`nightglean presents` / 产品行 / …）。
   VGA 无「夔」字形时按设计回退 ASCII `Kuiheng (夔衡) 0.1.0`；
   `STRICT_ASCII=1` 构建则全 ASCII。
4. 依次敲 `a` `b` `c` 等普通键、方向键、`Enter`，观察回显是否丢键/重复。
5. 快速连击同一键 20 次，检查是否有丢键或双触发（去抖）。
6. 若接了串口，同步抓 COM1 输出，与画面逐行比对。
7. 复位（Ctrl+Alt+Del 与机箱复位键）各一次，确认可重复引导。

### 5.2 UEFI 路径

1. BIOS 设 `UEFI`（关闭 CSM），Secure Boot `Disabled`，U 盘置首；
   或在固件的 Boot Manager / 一次性启动菜单里直接选 `UEFI: <U盘型号>`。
2. 冷启动。loader 会在屏幕上打印：loader 版本、GOP 分辨率与像素格式、
   E820 条目数、内嵌内核大小、内存映射地址，然后 `jumping to protected mode`。
3. 接着应看到与 dev/release 一致的引导页（此时画在 GOP 帧缓冲上，字体与布局
   应与 VGA 版一致）。
4. 敲键盘、连击、复位，同 5.1 的第 4–7 步。
5. 屏幕左下角的引导信息行应显示 `UEFI/GOP`（BIOS 路径显示 `BIOS/VGA`）——
   这是区分两条路径最快的现场判据。

## 6. 判据

全部为「通过/不通过」，不做定性描述。

| # | 项 | 判据 |
| --- | --- | --- |
| 1 | 固件识别 | BIOS 启动菜单可见该 U 盘为 Legacy 设备（BIOS 路径）或 `UEFI: <U盘>`（UEFI 路径） |
| 2 | 引导进入 | 冷启动 5 s 内出现引导页，无 `Boot failure` / 黑屏卡死 |
| 3 | UEFI 路径确认 | loader 打印出 `GOP: <W>x<H>`，且引导信息行显示 `UEFI/GOP` |
| 4 | 引导页内容 | 与 `BANNER` 版本预期的行数和文案一致 |
| 5 | 字模渲染 | 产品行字符无乱码、无缺字、无错位 |
| 6 | 键盘基本输入 | 单键回显 100% 正确 |
| 7 | 键盘去抖 | 20 次连击无丢键、无双触发 |
| 8 | 复位稳定性 | 两次复位后表现一致 |
| 9 | 串口一致性（可选） | COM1 文本与画面逐行一致 |

## 7. 记录表

| 字段 | 填写 |
| --- | --- |
| 日期 / 测试人 | |
| 主板型号 / BIOS 版本 | |
| CPU | |
| 引导模式 | Legacy/CSM 或 UEFI（关闭 CSM） |
| 显卡 | 独显 / 核显，VGA 或 GOP；UEFI 路径下 GOP 分辨率 |
| 镜像版本 | `kuiheng.img` sha256 / `BOOTX64.EFI` sha256 |
| 判据 1–9 结果 | 逐项 PASS/FAIL |
| 异常现象 | 截图或串口日志 |
| 结论 | 通过 / 需修复 |

## 8. 出现 FAIL 时的定位入口

- 无引导页（BIOS 路径）：查 BIOS 是否真的跑了 Legacy 路径；换一台确认 U 盘可用。
- 无引导页（UEFI 路径）：确认文件在 `\EFI\BOOT\BOOTX64.EFI`、Secure Boot 已关；
  接串口看 loader 是否打印了拒绝原因（`No GOP found` / `PixelFormatBltOnly` /
  framebuffer 超 4 GiB / 低内存被固件占用）。
- 有引导页但字符乱：字模/`gfxfont` 分支问题，与硬件无关，回到代码。
- 键盘丢键：先排除 USB Legacy 转换（换 PS/2 键盘复测），再查 `src/keyboard.c` 扫描码表。
- 复位后挂死：查 `pmm.c` / `sched.c` 的初始化是否依赖前次运行残留。

## 9. 与 CI 的边界

GitHub 托管 runner 是虚拟机 + QEMU TCG，**结构上无法做物理机验证**。
本节清单只能由持有 x86_64 硬件的人手动执行，结果回填到本文件第 7 节，
或作为 `docs/` 下独立记录提交。
