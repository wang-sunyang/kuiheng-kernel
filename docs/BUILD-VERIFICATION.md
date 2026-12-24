# Build Verification — 产物体积、CI 证据与引导页时序

> 本文件内容从 [README.md](../README.md) 的 `## Build Status` 与 `### Boot-banner acceptance` 两节原样迁出，
> 逐字未删；只调整了标题层级、补充了迁出说明与两套数字的差异来源，便于手机端与单页阅读。
> Build 契约的唯一机读事实源是 [BUILD_LOG.md](../BUILD_LOG.md)；Build 总表仍在 [README.md](../README.md)。
> 回到：[README.md](../README.md)

---

## Build Status

### Build 013 — UEFI boot + BIOS boot（最近一次完整双路径启动验证 / last full dual-path verification）

> 本节记录的是 **Build 013** 在两条引导路径上的验证：EFI 应用 + BIOS/MBR 与 UEFI/GOP。
> 这里的产物数字取自含 UEFI 构建的当前树（1 boot + 128 kernel sectors）。
> Build 013–022 的验收记录按政策存放在 [BUILD_LOG.md](../BUILD_LOG.md)，本节不重复。

| Check | Result |
|-------|--------|
| EFI application | `build-uefi/BOOTX64.EFI` 36,904 B — PE32+, Machine `0x8664`, Subsystem 10 (EFI Application), non-empty `.reloc` |
| EFI static check | `tools/verify/efi_verify.py` all PASS, including "embedded `kernel.bin` is byte-identical to this build's output" |
| `kernel.bin` | dev 28,746 B · release 32,842 B (~4 KB more than the BIOS-only build, from the UEFI path) |
| `kernel.img` | dev 66,048 B · release 66,048 B (1 boot + 128 kernel sectors) |
| Boot paths | BIOS/MBR (VGA text mode) and UEFI/GOP (linear framebuffer), both landing in the same `_kernel_entry` with `esp = 0x90000` |
| CI | workflow `kuiheng-build013-uefi` — QEMU runs both paths, UEFI goes through OVMF (firmware without CSM), asserted on serial log and screendump |
| Real hardware | **still untested** — see [`docs/REAL-HARDWARE-VERIFICATION.md`](REAL-HARDWARE-VERIFICATION.md) |

How it works, how to build it, and the limits (x86_64 firmware only, unsigned, framebuffer must be
below 4 GiB, 128 E820 entries max): [`docs/UEFI-BOOT.md`](UEFI-BOOT.md).

### Build 013 (base checks)

> 本节是 **Build 013 base checks**：从 Build 012 基线回放补丁 `0001–0012` 后再构建的树，
> 因此产物体积与扇区数比上一节小（1 boot + 57 kernel sectors，不是 128）。
> 两节是**同一个 Build 的两套不同源码树 / 扫描范围**，`kernel.bin`、`kernel.img` 数字并列不矛盾；
> 上一节是含 UEFI 产物的当前树，本节是补丁回放基线树。
Build 013 is verified on GitHub Actions end to end, not just locally.

| Check | Result |
|-------|--------|
| CI | `ubuntu-24.04`, workflow `kuiheng-build013` — 14/14 steps green |
| Patch replay | 0001–0012 applied from the Build 012 baseline, 12/12 |
| Tree | final patch commit tree `9873268…` — byte-identical to the pre-rewrite value |
| `kernel.bin` | dev 24,650 B · release 28,746 B |
| `kernel.img` | dev 29,696 B · release 29,696 B (1 boot + 57 kernel sectors) |
| Boot | QEMU 22.8.2 — dev 15 passed / 0 failed · release 20 passed / 0 failed |
| Keymap | 104 / 104 scancodes exact |
| Reproducibility | `debian:12` container (gcc 12.2.0, GNU ld 2.40) — two consecutive builds byte-identical, and all four sha256 match the local Debian 12 baseline |

Known limits:
- **Hardware boot is still untested** — the BIOS path is a plain 16-bit real-mode boot sector
  (`src/boot.asm`: `org 0x7C00`) and needs CSM / Legacy Boot; the UEFI path is a PE32+ application
  under `uefi/` drawing to the GOP framebuffer, so UEFI-only firmware can boot it directly, but it
  has **only been verified on OVMF**, never on real hardware. Neither path is signed, so Secure Boot
  rejects both. Keyboard debounce and GPU timing are likewise uncovered by QEMU. Procedure and
  PASS/FAIL criteria: [`docs/REAL-HARDWARE-VERIFICATION.md`](REAL-HARDWARE-VERIFICATION.md).
- **CI write-back stays off** (`ALLOW_WRITEBACK`), so a green run never overwrites the verified chain.

---

### Boot-banner acceptance

| Build | presents beat | Expected serial timing |
|-------|---------------|------------------------|
| `make` (dev) | no `presents` line | single dev line, no pause |
| `make BANNER=release` | yes | `presents` → product line ≈ 350 ms |
| `make BANNER=release FAST_BOOT=1` | yes | `presents` → product line < 5 ms |

Verify with timestamps:
`stdbuf -oL qemu-system-x86_64 ... -serial stdio | while read l; do echo "$(date +%s%3N) $l"; done`
