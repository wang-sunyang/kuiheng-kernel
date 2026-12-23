> 本文件内容从 [README.zh-CN.md](../README.zh-CN.md) 的 `## 构建状态` 与 `### 引导页验收标准` 两节原样迁出，
> 正文逐字未删，只调整了标题层级并补充本说明。
> 相关：[docs/ARCHITECTURE.zh-CN.md](ARCHITECTURE.zh-CN.md)（引导链与逐 Build 演进）、[BUILD_LOG.md](../BUILD_LOG.md)（Build 契约）、
> [docs/REAL-HARDWARE-VERIFICATION.md](REAL-HARDWARE-VERIFICATION.md)（真机验证判据）。
> 回到：[README.zh-CN.md](../README.zh-CN.md)

---

# 构建验证 — 产物体积、CI 证据与引导页时序

## 构建状态

### Build 013 — UEFI 引导 + BIOS 引导（最近一次完整双路径启动验证）

| 判据 | 结果 |
|------|------|
| UEFI 应用 | `build-uefi/BOOTX64.EFI` 36,904 B——PE32+、Machine `0x8664`、Subsystem 10（EFI Application）、`.reloc` 非空 |
| EFI 静态校验 | `tools/verify/efi_verify.py` 全项 PASS，含「内嵌 `kernel.bin` 与本次构建产物逐字节一致」 |
| `kernel.bin` | dev 28,746 B · release 32,842 B（比仅 BIOS 构建增大 4 KB 左右） |
| `kernel.img` | dev 66,048 B · release 66,048 B（1 boot + 128 kernel 扇区） |
| 引导路径 | BIOS/MBR（VGA 文本模式）与 UEFI/GOP（线性帧缓冲）两条，进入同一个 `_kernel_entry`，栈同为 `0x90000` |
| CI | workflow `kuiheng-build013-uefi`——两条路径各跑一次 QEMU，UEFI 用 OVMF（固件无 CSM），串口 + screendump 双判据 |
| 真机 | **仍未验证**——见 [`docs/REAL-HARDWARE-VERIFICATION.md`](REAL-HARDWARE-VERIFICATION.md) |

原理、构建方式与限制（只有 x86_64 固件、无签名、帧缓冲必须低于 4 GiB、E820 上限 128 条）
见 [`docs/UEFI-BOOT.md`](UEFI-BOOT.md)。

### Build 013（基础判据）

Build 013 是在 GitHub Actions 上端到端验过的，不只是本地跑通。

| 判据 | 结果 |
|------|------|
| CI | `ubuntu-24.04`，workflow `kuiheng-build013`——14/14 步全绿 |
| 补丁重放 | 从 Build 012 基线依次应用 0001–0012，12/12 |
| tree | 最后一个补丁提交的 tree `9873268…`——与重写前逐字符相同 |
| `kernel.bin` | dev 24,650 B · release 28,746 B |
| `kernel.img` | dev 29,696 B · release 29,696 B（1 boot + 57 kernel 扇区） |
| 启动 | QEMU 22.8.2——dev 15 passed / 0 failed · release 20 passed / 0 failed |
| 键位 | 104 / 104 精确匹配 |
| 逐字节可复现 | `debian:12` 容器（gcc 12.2.0、GNU ld 2.40）——连跑两遍逐字节一致，且四个产物 sha256 与本地 Debian 12 基线完全相同 |

已知限制：
- **真机引导仍未验证**——BIOS 路径是纯 16 位实模式引导扇区（`src/boot.asm`：`org 0x7C00`），
  需要 CSM / Legacy Boot 才能起；UEFI 路径是 `uefi/` 下的 PE32+ 应用，走 GOP 帧缓冲，
  纯 UEFI 固件可直接启动，但**目前只在 OVMF 上验证过**，还没上过真机。两条路径都没有签名，
  Secure Boot 开启时会被固件拒绝。键盘去抖与显卡时序同样未被 QEMU 覆盖。
  验证步骤与 PASS/FAIL 判据见 [`docs/REAL-HARDWARE-VERIFICATION.md`](REAL-HARDWARE-VERIFICATION.md)。
- **CI 回写默认关闭**（`ALLOW_WRITEBACK`），绿灯不会覆盖已验收的链。

### 引导页验收标准

| 构建 | presents 拍 | 串口预期时序 |
|------|------------|-------------|
| `make`（开发版）| 无 `presents` 行 | 单行开发文案，无停顿 |
| `make BANNER=release` | 有 | `presents` → 产品行 ≈ 350ms |
| `make BANNER=release FAST_BOOT=1` | 有 | `presents` → 产品行 < 5ms |

带时间戳验证：
`stdbuf -oL qemu-system-x86_64 ... -serial stdio | while read l; do echo "$(date +%s%3N) $l"; done`
