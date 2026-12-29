# kuiheng-kernel

> **2026 — redefining the OS.**

**nightglean** presents **夔衡 Kuiheng** — *a nightglean kernel · 长夜拾星*

🌐 **Language**: **English** | [简体中文](README.zh-CN.md)

A next-generation OS kernel, built from the very first line of assembly.

## Naming

Three layers, never mixed. In source they live in
[`src/version.h`](src/version.h) as the single source of truth.

| Layer | 层 | Name | Used for |
|-------|----|------|----------|
| Vendor | 厂牌 | `nightglean` / 长夜拾星 | GitHub org, `presents` line, kernel signature |
| Product | 产品 | `夔衡` / `Kuiheng` | kernel name, repo name, `uname -s` |
| Signature | 内核署名 | `a nightglean kernel · 长夜拾星` | banner credit line |

```console
$ uname -s
kuiheng
```

The vendor name never appears as the product name — not in `uname`, not in the
repo name, and not on the product line of the boot banner.

[![Build 021](docs/build-021-screenshot.png)](docs/build-021-screenshot.png)

*Screenshot above is Build 021 in QEMU — a millisecond `sleep` syscall (PIT ch2 busy-wait) plus the `selftest`
health check; a stale CI assertion was corrected to reflect crash self-healing.*

**Latest Build is 023** — process lifecycle closure: `exitbg` terminates the background process and releases its
private pages and heap while the shell keeps running, `ps` gains `X`/`-` states plus an `exited` / `reclaimed` /
`stk_free` summary line, `iso <pid>` inspects a single slot including one that has been destroyed, and `selftest`
grows to 9 checks (ADR-0004). The Build 022 and 023 screenshots are still missing (see `docs/tech-debt.md` TD-9),
which is why the image above has not been swapped — the caption states the truth rather than implying a newer
capture exists.


### Repo name and sysname
`uname -s` prints the product-layer short name; the repo name is that name plus an artifact suffix.

| Surface | Value | Source |
|---------|-------|--------|
| `uname -s` | `kuiheng` | `KH_SYSNAME` |
| repo name | `kuiheng-kernel` | `kuiheng` + `-kernel` |

The two can never drift apart: `kuiheng-kernel` minus the `-kernel` suffix is exactly the string
`uname -s` prints. The vendor name appears in neither — there is no `nightglean` sysname, and
`nightglean-kernel` is a retired repo name kept only as a placeholder that points here.
## Status

- [x] Boot sector — prints the manifesto on power-on
- [x] Protected mode switch (GDT, A20, CR0.PE)
- [x] 32-bit C kernel core — direct VGA text buffer output
- [x] Physical memory detection (BIOS E820)
- [x] 4KB paging — identity mapping 128MB, CR3 + CR0.PG enabled
- [x] Physical Page Manager (PMM) — bitmap allocator, alloc/free
- [x] Kernel heap — `kmalloc`/`kfree`, first-fit with block coalescing
- [x] Preemptive scheduler — IDT + PIC + PIT @ 100Hz, round-robin context switch
- [x] NGFS filesystem — 64KB RAM disk, superblock + inodes + bitmap, full CRUD
- [x] Ring 3 user mode + `int 0x80` system calls (GDT user segments, TSS, syscall gate)
- [x] Process isolation — U/S paging (kernel pages supervisor-only) + syscall argument validation
- [x] Multi-process — independent CR3 page directories, same virtual address → different physical data
- [x] Preemptive process scheduling — PIT timer preempts ring 3, saves/restores CR3 + register frames, round-robin
- [x] Interactive shell — PS/2 keyboard (IRQ1), ring3 line editor, `help`/`echo`/`ver`/`whoami` commands
- [x] File I/O syscalls — shell `ls`/`cat`/`write` operate on real NGFS files
- [x] User-fault isolation — a faulting ring3 process is reaped, the kernel keeps running
- [x] Process auto-respawn — a killed user process is safely reset and rescheduled (self-healing)
- [x] Observability — `ps` process table, `uptime`, and per-syscall audit counters (`stats`)
- [x] Boot banner cadence — release-only 350 ms pause after `presents`, `FAST_BOOT` skips it
- [x] Inter-process communication — single-slot IPC mailbox, `SYS_SEND`/`SYS_RECV`, `say` command
- [x] User heap — `SYS_BRK` demand-maps physical pages, ring3 bump allocator, `mem` inspector
- [x] Shared memory — one physical page mapped into every process at 0xB0000, zero-copy IPC
- [x] Integrated self-test — `selftest` checks 8 subsystems (incl. address-space isolation) with no lasting side effects
- [x] Millisecond sleep — `SYS_SLEEP` / `sleep <ms>` via PIT ch2 busy-wait
- [x] Programmable banner — release boot screen drawn in VGA mode 13h from glyph records
- [x] Text-mode CJK fallback — 夔衡 16×16 double-cell glyphs burned into the VGA font
- [x] UEFI boot — PE32+ EFI application `BOOTX64.EFI` with GOP framebuffer output, runs on UEFI-only firmware without CSM (Build 13)

## Build Status

| 项目 | 现状 |
|------|------|
| Latest public Build | **022** (2026-12-23) — address-space isolation slice: `iso` shows both CR3s, the PDE0 tables and the private vs. shared frames, plus a restored cross-space write; `selftest` now 8 checks |
| Build 契约事实源 | [BUILD_LOG.md](BUILD_LOG.md) — 自 Build 013 起，每个公开 Build 必须含「主题 / 验收 / 已知限制」三行 |
| 最近一次完整双路径启动验证 | **Build 013** — BIOS/MBR（VGA 文本）与 UEFI/GOP（线性帧缓冲）两条路径均在 QEMU 下通过 |
| 真机 | **仍未测试** — BIOS 路径是 `org 0x7C00` 的 16 位实模式引导扇区，需要 CSM/Legacy Boot；UEFI 路径是 `uefi/` 下的 PE32+，只在 OVMF 上验证过 |
| CI | ubuntu-24.04；可复现性用 debian:12（gcc 12.2.0, GNU ld 2.40） |
| 已知限制 | 真机启动未测；CI write-back 保持关闭 |

产物体积（`BOOTX64.EFI` 36,904 B、`kernel.bin` / `kernel.img` 两套数字）、CI 步骤数（14/14）、补丁回放（12/12）、
QEMU 22.8.2 下的通过数（dev 15 passed / release 20 passed）、键位覆盖（104/104 scancode）与引导页时序表，
逐项证据见 **[docs/BUILD-VERIFICATION.md](docs/BUILD-VERIFICATION.md)**（从本 README 原样迁出，未删内容）。


## Quick Start

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install nasm qemu-system-x86 build-essential

# Build and run (dev banner, one line)
make
make run

# Release banner (six lines: presents / product / signature / slogan / tagline)
make run-release
#   or: make BANNER=release && make run
```

UEFI path (UEFI-only firmware, no CSM needed):

```bash
sudo apt-get install ovmf mtools      # extra dependencies
make uefi                              # builds build-uefi/BOOTX64.EFI and runs the static check
make esp                               # packs it into a FAT image at \EFI\BOOT\BOOTX64.EFI
make run-uefi                          # QEMU + OVMF (q35, firmware without CSM)
```

Expected output:

Dev banner (default, one line):

```
夔衡 Kuiheng 0.1.0 — a nightglean kernel
================================================================================
NGFS (Kuiheng File System) 128 blk x 512B, free = 126 blocks
  create inode 0/1  write 41/59B  readback MATCH  rm=1 free=125
CR0 = 0x80000011  (PG=1, PE=1) | NGFS + PMM + Heap OK
USER SHELL (ring3, preemptive with bg process) - type help

SHELL=proc0  BG=proc1  bg_counter=836  sw=144/144

kuiheng> write HELLO.TXT ngfs file i/o rocks
Wrote 19 bytes to HELLO.TXT
kuiheng> cat HELLO.TXT
ngfs file i/o rocks
kuiheng> uname
kuiheng
kuiheng>
```

Release banner (`make BANNER=release`), six lines, with the UTF-8 copy also sent
to COM1. **Between `presents` and the product line there is a 350 ms pause —
not a blank line, a breath.** A blank line is space; the delay is time. It gives
长夜拾星 the length of a night, and lets one beat of silence fall before 夔鼓:

```
nightglean presents
        ← 350 ms of silence here (KH_BANNER_DELAY_MS), not a blank line
夔衡 Kuiheng 0.1.0
a nightglean kernel · 长夜拾星
夔鼓一响，雷霆有律。
2026 — redefining the OS.
```

> **Timing note (Build 016).** The pause is `KH_BANNER_DELAY_MS = 350` in
> [`src/version.h`](src/version.h) — the single auditable source, same as the
> version number. Release-only: the dev banner has no `presents` beat, and
> `make BANNER=release FAST_BOOT=1` skips the pause for CI/debugging. A 200–500 ms
> pause reads as ceremony; beyond 1 s it reads as a hang. The delay uses PIT
> channel 2 one-shot busy-wait — no scheduler, no timer IRQ, no keyboard — so it
> works before interrupts are up. A screenshot cannot capture a pause, but every
> person booting the machine can feel it.

> **Font note.** VGA text mode (80×25 / CP437) has no glyph for `夔`, so the
> product line falls back to `Kuiheng (夔衡) 0.1.0` — ASCII first, readable even
> when the CJK glyphs are missing. Build with `STRICT_ASCII=1` for plain
> `Kuiheng 0.1.0`, or read the serial console (`-serial stdio`, the default in
> `make run`) for the exact UTF-8 bytes.

> 引导页 banner 的逐项时序验收（每个字段的行数、稳定性 3/3、22.8.2 下的通过数）见 [docs/BUILD-VERIFICATION.md](docs/BUILD-VERIFICATION.md#boot-banner-acceptance)。

## Architecture

两段式引导：BIOS/MBR 把引导扇区载到 `0x7C00`，切保护模式后跳进 `kernel_entry.asm`；
UEFI 路径由 `uefi/` 的 PE32+ 应用建好 GOP 帧缓冲与内存图、`ExitBootServices` 后交棒给同一个 `_kernel_entry`。
内核启动顺序为 分页 → PMM → 内核堆 → NGFS → 自检 → GDT/TSS → `int 0x80` 门 → ring3 → 调度器；
Build 008–022 的地址空间隔离、多进程、抢占调度、文件 I/O、自愈重生、可观测性、IPC、用户堆、共享内存、
自检、毫秒休眠逐一记录在 **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)**（含完整 ASCII 引导图与逐 Build 备注，
正文与原 README 逐字一致）。

## Repository Layout

（下面第一段是原样保留的历史树形说明；第二段补上它没列到、但仓库里确实存在的目录与文件。）

```
kuiheng-kernel/
├── src/
│   ├── boot.asm           # Stage-1 bootloader
│   ├── kernel_entry.asm   # 32-bit kernel entry
│   ├── kernel.c / .h      # Kernel core + paging setup
│   ├── pmm.c / pmm.h      # Physical page-frame manager (bitmap)
│   ├── heap.c / heap.h    # Kernel heap (kmalloc/kfree)
│   ├── interrupt.asm      # IDT flush, IRQ0 stub, task switch primitives
│   ├── sched.c / sched.h  # IDT/PIC/PIT + round-robin scheduler
│   ├── fs.c / fs.h        # NGFS filesystem on RAM disk
│   ├── gdt.c / gdt.h      # GDT with user segments + TSS
│   ├── syscall.c / .h     # int 0x80 dispatcher + ring3 launcher
│   ├── syscall_asm.asm    # Syscall stub + ring3 user program
│   ├── process.c / .h     # Per-process page directories (CR3 address spaces)
│   ├── keyboard.c / .h    # PS/2 keyboard driver (IRQ1, scancode -> ASCII)
│   ├── version.h          # Naming ladder + version (single source of truth)
│   └── linker.ld          # Linker script (kernel at 0x10000, exports _kernel_end)
├── uefi/                  # UEFI boot path (Build 13)
│   ├── efi.h              # EFI tables + GOP / memory-map subset, hand-written, no EDK2
│   ├── main.c             # GOP framebuffer, UEFI memory map -> E820, bootinfo, ExitBootServices
│   ├── entry.asm          # PE32+ entry _start + 64->32-bit long-mode teardown shim
│   └── link.ld            # -m i386pep PE32+ linker script (image base 0x10000000)
├── docs/                  # VISION + build screenshots
├── Makefile
├── README.md              # English (default)
└── README.zh-CN.md        # 简体中文
```

原树未列出、但仓库中实际存在的部分（2026-12-22 对照 `master` 核对）：

```text
kuiheng-kernel/
├── src/                  # 旧树未列出的源文件
│   ├── bootinfo.h        # 引导信息结构（BIOS 与 UEFI 交接）
│   ├── fbcon.c / .h      # 线性帧缓冲控制台（UEFI GOP）
│   ├── fbcon_glyphs.h    # fbcon 字形位图（生成）
│   ├── txtfont.c / .h    # VGA 文本模式字体 + CJK 双单元格回退
│   ├── txtfont_glyphs.h  # 16×16 CJK 字形数据（生成）
│   ├── gfx.c / .h        # VGA mode 13h 横幅渲染
│   └── gfxfont.c / .h    # 横幅字体数据（生成）
├── scripts/
│   ├── check-changeset.sh    # Build 号 / no-build 声明 / 契约交叉校验
│   ├── pr-size-check.sh      # PR 体积分级
│   └── api-diff.sh           # 对外接口差异导出
├── tools/
│   ├── ci/check-build-contract.sh    # BUILD_LOG.md 契约块三行校验
│   ├── ci/repro_debian12.sh          # debian:12 可复现构建
│   ├── verify/                       # boot_verify.py / uefi_verify.py / efi_verify.py / kb_test.py / hmp.py
│   ├── fbgen/gen_fbcon_glyphs.py
│   └── gfxfont/01_rasterize.py, 02_emit_c.py
├── docs/                 # 旧树只写了 "VISION + build screenshots"，实际还有：
│   ├── ARCHITECTURE.md / BUILD-VERIFICATION.md     # 本次从 README 迁出
│   ├── UEFI-BOOT.md / architecture-boundaries.md
│   ├── REAL-HARDWARE-VERIFICATION.md               # 真机验证清单（尚未执行）
│   ├── testing-strategy.md / tech-debt.md / release-checklist.md / code-review-prompt.md
│   ├── engineering/      # branch-archive / change-policy / pilot-report
│   ├── requirements/ adr/ observability/ postmortem/    # 模板与专项
│   ├── build-0NN-screenshot.png     # 001–022 的 QEMU 截图（013/016 为 UEFI/GOP 1280×800，022 含 iso 输出）
│   └── build-016-timing.txt         # 016 的时序原始记录
├── .github/
│   ├── workflows/change-policy.yml                  # PR 门禁 change policy gate
│   ├── workflows/kuiheng-build013-uefi.yml          # 构建 + OVMF 启动验证
│   ├── workflows/kuiheng-build013-legacy-replay.yml # 补丁回放 + 可复现性
│   └── pull_request_template.md
├── .kuiheng-ci/          # CI 分块脚本 chunk-00 … chunk-11
├── .gitignore
├── BUILD_LOG.md          # Build 契约唯一机读事实源（013 起）
├── BUILD_POLICY.md       # Build 准入规则
└── CONTRIBUTING.md       # 贡献流程
```


## Tech Stack

| Layer | Choice |
|-------|--------|
| Boot stage | Assembly (NASM, 16-bit real mode) |
| Kernel core | C (freestanding, no stdlib) |
| Memory detection | BIOS E820 (INT 15h) |
| Paging | 4KB pages, identity mapping 128MB |
| Physical memory | Bitmap page-frame allocator |
| Kernel heap | First-fit + block coalescing |
| Interrupts | IDT + 8259A PIC (remapped) |
| Timer | 8253/8254 PIT @ 100Hz |
| Scheduler | Preemptive round-robin, software context switch |
| Filesystem | NGFS — RAM disk, superblock + inodes + bitmap |
| Privileges | Ring 0 kernel + ring 3 user (GDT DPL3 segments) |
| System calls | `int 0x80` gate → dispatch (SYS_PRINT … SYS_WRITE), `-errno` returns |
| Isolation | U/S paging (kernel supervisor-only) + syscall arg validation + #PF/#GP process kill; `iso` walks both page tables and asserts separate CR3 / PDE0 table / private frame, with a shared frame as control |
| Multi-process | Independent CR3 page directories per process |
| Preemption | PIT timer preempts ring3, save/restore ESP + CR3, round-robin |
| Keyboard | PS/2 driver, IRQ1, scancode set 1 → ASCII ring buffer |
| Shell | Interactive ring3 line editor + kernel command interpreter |
| File I/O syscalls | SYS_LS / SYS_CAT / SYS_WRITE over NGFS |
| Test environment | QEMU |
| Initial architecture | x86 only（i386 内核 + PE32+ UEFI 应用）；RISC-V / ARM 不在当前阶段计划内（见 docs/VISION.md） |

## Build Log

> **Rolling window.** This table keeps only the **latest 10 Builds** (currently 014–023).
> Milestones for 001–012, plus a one-line roll-up of every Build, live in the
> [CHANGELOG.md](CHANGELOG.md) Build roll-up table; the per-Build technical narrative stays in
> [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). When the next Build lands, the oldest row here
> rotates out into that roll-up table — **this table must never grow past 10 rows**.

| Build | Date | Milestone |
|-------|------|-----------|
| 014 | 2026-12-15 | Process auto-respawn — reentrant `process_reset`, deferred safe respawn on the next timer tick, `rs=` counter; `killbg` demo now faults → isolates → revives → reschedules |
| 015 | 2026-12-15 | Observability — `ps` process table, `uptime` (PIT ticks), `SYS_PS/SYS_UPTIME/SYS_STATS`, per-syscall audit counters |
| 016 | 2026-12-16 | Boot banner cadence — release-only 350 ms breath after `presents` (PIT ch2 busy-wait, single-source `KH_BANNER_DELAY_MS`, `FAST_BOOT` skip) |
| 017 | 2026-12-16 | Inter-process communication — single-slot kernel IPC mailbox, `SYS_SEND`/`SYS_RECV`, `say` command, background process receives and prints |
| 018 | 2026-12-17 | User heap — `SYS_BRK` demand-maps physical pages into per-process PT, ring3 bump allocator, `mem` inspector |
| 019 | 2026-12-17 | Shared memory — one physical page mapped at 0xB0000 in every process PT, two writers + shared counter, `shm` inspector |
| 020 | 2026-12-17 | Integrated self-test — `selftest` checks PMM/heap/NGFS/IPC/brk/SHM/SCHED, no lasting side effects |
| 021 | 2026-12-18 | Millisecond sleep — `SYS_SLEEP` (PIT ch2 busy-wait, 1..5000ms), audit slots 16→32, corrected stale CI assertion |
| 022 | 2026-12-23 | Address-space isolation slice — `iso` prints both processes' CR3 / PDE0 table / private-page physical frames and does a restored cross-space write; `selftest` grows to 8 checks; read-only probe, no ABI or memory-layout change (ADR-0003) |
| 023 | 2026-12-29 | Process lifecycle closure — explicit `PS_EMPTY` / `PS_ALIVE` / `PS_EXITED` replaces the boolean `alive`; `exitbg` terminates and reclaims the background process's pages on the spot; `ps` gains `X`/`-` states and a `lifecycle: exited= reclaimed= stk_free=` summary; `selftest` grows to 9 checks; the unreachable `SYS_EXIT` C branch is documented and the assembly `.do_exit` path becomes the real exit path (ADR-0004) |

### Build Contracts

Per [BUILD_POLICY.md](BUILD_POLICY.md), every public Build carries a three-line
contract: **theme / verification / known limits**. Builds before 013 predate
this policy and are recorded in the table above only.

从 Build 013 起，契约块统一存放在 **[BUILD_LOG.md](BUILD_LOG.md)**（唯一机读事实源），
本 README 只保留上面的 Build 总表，不重复存放契约块：
`tools/ci/check-build-contract.sh` 与 `scripts/check-changeset.sh` 均以 `BUILD_LOG.md` 为准。

分支保护：`master` 要求一切改动走 PR，且必须通过状态检查 **`change policy gate`**
（[`.github/workflows/change-policy.yml`](.github/workflows/change-policy.yml)）。

三个 CI workflow：

| Workflow | 作用 |
|----------|------|
| `.github/workflows/change-policy.yml` | 治理门禁：改动分级、Build 号 / `no-build:` 声明、契约交叉校验、PR 体积 |
| `.github/workflows/kuiheng-build013-uefi.yml` | 构建 + QEMU/OVMF 双路径启动验证 |
| `.github/workflows/kuiheng-build013-legacy-replay.yml` | 补丁回放与可复现性（debian:12） |

纯文档改动可在 PR 描述里声明 `no-build: <理由>` 免发 Build 号；触及代码路径则必须发号并在 `BUILD_LOG.md` 补契约块。

## Documentation map

| 我想知道 | 去哪里 |
|----------|--------|
| 内核怎么起来的、每个 Build 改了什么 | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| 产物多大、CI 怎么验的、引导页时序 | [docs/BUILD-VERIFICATION.md](docs/BUILD-VERIFICATION.md) |
| 什么才算一个 Build、怎么发号 | [BUILD_POLICY.md](BUILD_POLICY.md) / [BUILD_LOG.md](BUILD_LOG.md) |
| 改动分级与 PR 门禁 | [docs/engineering/change-policy.md](docs/engineering/change-policy.md) |
| 已归档分支与 tag | [docs/engineering/branch-archive.md](docs/engineering/branch-archive.md) |
| UEFI 路径怎么跑 | [docs/UEFI-BOOT.md](docs/UEFI-BOOT.md) |
| 内核与用户态边界 | [docs/architecture-boundaries.md](docs/architecture-boundaries.md) |
| 真机验证查到哪一步 | [docs/REAL-HARDWARE-VERIFICATION.md](docs/REAL-HARDWARE-VERIFICATION.md) |
| 产品定位与路线 | [docs/VISION.md](docs/VISION.md) |
| 现在做到哪个架构阶段、下一步该做什么 | [docs/ARCHITECTURE-STAGES.md](docs/ARCHITECTURE-STAGES.md) |
| 智能体 / 自动化助手的行为约束 | [AGENTS.md](AGENTS.md) |
| 作者身份与署名口径 | [AUTHORS.md](AUTHORS.md) |
| 怎么参与 | [CONTRIBUTING.md](CONTRIBUTING.md) |

## License

**MIT** © 2026 Wang Sunyang. The full text is in [`LICENSE`](LICENSE).

This repository is released under the MIT License: commercial use, modification,
redistribution and closed-source integration are permitted, provided the copyright
notice and this permission notice are retained in all copies or substantial portions
of the Software.

Why MIT rather than a copyleft license, and why the change is reversible in only one
direction, are recorded in [ADR-0001](docs/adr/0001-license-mit.md).

## Contributing

- 贡献流程与 PR 模板：[CONTRIBUTING.md](CONTRIBUTING.md) / [.github/pull_request_template.md](.github/pull_request_template.md)
- 什么才算一个 Build：[BUILD_POLICY.md](BUILD_POLICY.md)
- 改动分级与门禁清单：[docs/engineering/change-policy.md](docs/engineering/change-policy.md)
- 已归档分支与对应 tag：[docs/engineering/branch-archive.md](docs/engineering/branch-archive.md)

`master` 受分支保护，不接受直接推送。

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
