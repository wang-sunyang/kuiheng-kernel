# 真机验证清单（Build 013 遗留项）

> 状态：**未执行**。本文档是可执行的真机验证方案与记录表，不是验证结果。
> 现有全部验证结论（14/14 步、12/12 补丁重放、大小/结构/启动/键位）均来自
> QEMU（TCG 软件模拟），物理机零覆盖。

## 1. 为什么需要真机验证

QEMU 只覆盖了「按 spec 应该怎样」，物理机才能覆盖「固件和硬件实际怎样」：

| 未覆盖项 | QEMU 无法暴露的原因 |
| --- | --- |
| 固件引导路径 | QEMU 直接加载 MBR，不经过真实 UEFI/CSM 固件与 Secure Boot 策略 |
| VGA 文本模式输出 | QEMU 提供标准 VGA；现代主板/独显常见无 VGA 直通、只走 GOP |
| PS/2 键盘去抖与扫描码时序 | QEMU 注入按键无电气抖动、无 USB Legacy 转换 |
| 磁盘 CHS/LBA 读取时序 | QEMU 对 INT 13h 读取不校验真实盘时序与超时 |
| 复位/冷启动行为 | QEMU 复位是软件重放 |

## 2. 前置结论：UEFI 不能直启当前镜像

当前引导链是**纯 BIOS/MBR 16 位实模式**：

- `src/boot.asm`：`org 0x7C00` / `bits 16`，由 BIOS 载入 512 字节引导扇区；
- 镜像 `kuiheng.img` = 1 个引导扇区（512 B）+ 57 个内核扇区（512 × 57），
  共 29696 B；
- 仓库内无 EFI 分区、无 `BOOTX64.EFI`、无 `bits 64` 入口。

因此：

- **主板仅 UEFI（关闭 CSM）→ 无法引导**，这不是 bug，是引导方案未覆盖 UEFI；
- 真机验证必须在**开启 CSM / Legacy Boot**的主板上进行；
- 若要在纯 UEFI 机器上引导，需新增 UEFI 引导方案（EFI 应用 + GOP 输出），
  属于**新功能开发**，不在本次收口范围。

## 3. 介质制作

产物取 CI artifact `kuiheng-build013-artifacts` 或本机构建 `build/kuiheng.img`。

先校验大小与哈希（dev 版）：

```
stat -c%s kuiheng.img                        # 期望 29696
sha256sum kuiheng.img
# dev     : b8b199dfed5ac39c52420e618b7e2df33cecb8a79e94363356618a9ea22b7255
# release : 96255bae2e583364e72ff3126fd04dcf614b7133e81fa1dd89bc19cbddd9ecd8
```

写入 U 盘（Linux，**确认 `/dev/sdX` 是 U 盘，写错会毁数据**）：

```
lsblk                                        # 先认盘符
sudo dd if=kuiheng.img of=/dev/sdX bs=512 conv=fsync status=progress
sudo sync
```

Windows 用 Rufus，模式必须选 **DD 镜像模式**，不要用 ISO 模式（ISO 模式会改引导结构）。

## 4. 测试机要求

- x86 / x86_64 主板，BIOS 可开 **CSM / Legacy Boot**；
- 关闭 Secure Boot（当前无签名）；
- 板载或独立 PS/2 / USB 键盘一只；
- 可选：COM1 串口或 USB-TTL 线（引导页 UTF-8 原文本会同时输出到 COM1，
  串口参数与 `tools/verify/boot_verify.py` 中使用的一致）。

## 5. 执行步骤

1. 断电插入 U 盘，进 BIOS：Boot Mode 设 `Legacy/CSM`，Secure Boot `Disabled`，
   启动顺序把 U 盘置首。
2. 冷启动，记录是否出现引导页。
3. dev 版：应为一行 `夔衡 Kuiheng 0.1.0 — a nightglean kernel`；
   release 版：应为六行（`nightglean presents` / 产品行 / …）。
   VGA 无「夔」字形时按设计回退 ASCII `Kuiheng (夔衡) 0.1.0`；
   `STRICT_ASCII=1` 构建则全 ASCII。
4. 依次敲 `a` `b` `c` 等普通键、方向键、`Enter`，观察回显是否丢键/重复。
5. 快速连击同一键 20 次，检查是否有丢键或双触发（去抖）。
6. 若接了串口，同步抓 COM1 输出，与 VGA 画面逐行比对。
7. 复位（Ctrl+Alt+Del 与机箱复位键）各一次，确认可重复引导。

## 6. 判据

全部为「通过/不通过」，不做定性描述：

| # | 项 | 判据 |
| --- | --- | --- |
| 1 | 固件识别 | BIOS 启动菜单可见该 U 盘为 Legacy 设备 |
| 2 | 引导进入 | 冷启动 5 s 内出现引导页，无 `Boot failure` / 黑屏卡死 |
| 3 | 引导页内容 | 与 `BANNER` 版本预期的行数和文案一致 |
| 4 | 字模渲染 | 产品行字符无乱码、无缺字、无错位 |
| 5 | 键盘基本输入 | 单键回显 100% 正确 |
| 6 | 键盘去抖 | 20 次连击无丢键、无双触发 |
| 7 | 复位稳定性 | 两次复位后表现一致 |
| 8 | 串口一致性（可选） | COM1 文本与 VGA 画面逐行一致 |

## 7. 记录表

| 字段 | 填写 |
| --- | --- |
| 日期 / 测试人 | |
| 主板型号 / BIOS 版本 | |
| CPU | |
| 引导模式 | Legacy/CSM 或 UEFI |
| 显卡 | 独显 / 核显，VGA 或 GOP |
| 镜像版本 | dev `b8b199df…` / release `96255bae…` |
| 判据 1–8 结果 | 逐项 PASS/FAIL |
| 异常现象 | 截图或串口日志 |
| 结论 | 通过 / 需修复 |

## 8. 出现 FAIL 时的定位入口

- 无引导页：查 BIOS 是否真的跑了 Legacy 路径；换一台确认 U 盘可用。
- 有引导页但字符乱：VGA 字模/`gfxfont` 分支问题，与硬件无关，回到代码。
- 键盘丢键：先排除 USB Legacy 转换（换 PS/2 键盘复测），再查 `src/keyboard.c` 扫描码表。
- 复位后挂死：查 `pmm.c` / `sched.c` 的初始化是否依赖前次运行残留。

## 9. 与 CI 的边界

GitHub 托管 runner 是虚拟机 + QEMU TCG，**结构上无法做物理机验证**。
本节清单只能由持有 x86 硬件的人手动执行，结果回填到本文件第 7 节，
或作为 `docs/` 下独立记录提交。
