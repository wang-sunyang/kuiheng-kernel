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

*Build 021 running in QEMU — a millisecond `sleep` syscall (PIT ch2 busy-wait) plus the `selftest` health check; a stale CI assertion was corrected to reflect crash self-healing.*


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
- [x] Integrated self-test — `selftest` checks 7 subsystems with no lasting side effects
- [x] Millisecond sleep — `SYS_SLEEP` / `sleep <ms>` via PIT ch2 busy-wait
- [x] Programmable banner — release boot screen drawn in VGA mode 13h from glyph records
- [x] Text-mode CJK fallback — 夔衡 16×16 double-cell glyphs burned into the VGA font
- [x] UEFI boot — PE32+ EFI application `BOOTX64.EFI` with GOP framebuffer output, runs on UEFI-only firmware without CSM (Build 13)


## Build Status

### Build 13 (current) — UEFI boot + BIOS boot

| Check | Result |
|-------|--------|
| EFI application | `build-uefi/BOOTX64.EFI` 36,904 B — PE32+, Machine `0x8664`, Subsystem 10 (EFI Application), non-empty `.reloc` |
| EFI static check | `tools/verify/efi_verify.py` all PASS, including "embedded `kernel.bin` is byte-identical to this build's output" |
| `kernel.bin` | dev 28,746 B · release 32,842 B (~4 KB more than the BIOS-only build, from the UEFI path) |
| `kernel.img` | dev 66,048 B · release 66,048 B (1 boot + 128 kernel sectors) |
| Boot paths | BIOS/MBR (VGA text mode) and UEFI/GOP (linear framebuffer), both landing in the same `_kernel_entry` with `esp = 0x90000` |
| CI | workflow `kuiheng-build013-uefi` — QEMU runs both paths, UEFI goes through OVMF (firmware without CSM), asserted on serial log and screendump |
| Real hardware | **still untested** — see [`docs/REAL-HARDWARE-VERIFICATION.md`](docs/REAL-HARDWARE-VERIFICATION.md) |

How it works, how to build it, and the limits (x86_64 firmware only, unsigned, framebuffer must be
below 4 GiB, 128 E820 entries max): [`docs/UEFI-BOOT.md`](docs/UEFI-BOOT.md).

### Build 13 (base checks)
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
  PASS/FAIL criteria: [`docs/REAL-HARDWARE-VERIFICATION.md`](docs/REAL-HARDWARE-VERIFICATION.md).
- **CI write-back stays off** (`ALLOW_WRITEBACK`), so a green run never overwrites the verified chain.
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

### Boot-banner acceptance

| Build | presents beat | Expected serial timing |
|-------|---------------|------------------------|
| `make` (dev) | no `presents` line | single dev line, no pause |
| `make BANNER=release` | yes | `presents` → product line ≈ 350 ms |
| `make BANNER=release FAST_BOOT=1` | yes | `presents` → product line < 5 ms |

Verify with timestamps:
`stdbuf -oL qemu-system-x86_64 ... -serial stdio | while read l; do echo "$(date +%s%3N) $l"; done`

## Architecture

```
BIOS
  │ loads boot.bin to 0x7C00
  ▼
boot.asm (16-bit real mode)
  │ 1. load kernel via CHS disk read to 0x10000
  │ 2. detect memory via INT 15h/E820 -> buffer at 0x8000
  │ 3. lgdt -> A20 -> CR0.PE=1 -> far jump 0x08:0x10000
  ▼
kernel_entry.asm (32-bit) -> kernel.c
  │ 1. setup_paging(): 32 page tables, identity-map 128MB, CR3 + CR0.PG
  │ 2. pmm_init(): bitmap allocator over E820 RAM regions
  │ 3. heap_init(): first-fit kernel heap on top of PMM pages
  │ 4. fs_init(): allocate 16 PMM pages as RAM disk, format NGFS
  │ 5. self-test: create/write/read/ls/delete files, verify data
  │ 6. gdt_install(): kernel+user segments (DPL3) + TSS
  │ 7. syscall_init(): int 0x80 DPL3 gate, then lidt
  │ 8. switch_to_user(): iret into ring 3 user program
  │    -> user calls SYS_PRINT (int 0x80) -> kernel writes to VGA
  │    -> user calls SYS_EXIT -> kernel resumes in ring 0
  │ 9. kernel_boot_tasks(): sched_init() (IDT+PIC+PIT), create 3 tasks,
  │    sched_start(): iret into task 0; timer IRQ drives round-robin
  │
  │  On each timer tick: irq0_stub saves full register frame,
  │  timer_isr() picks next task, swap ESP, popad + iret resumes it.
  │
  │  NOTE: PDE and PTE both need U/S bit set for ring-3 memory access;
  │  user mode runs with IF=0 until the PIC is remapped in sched_init().
  │
  │  Build 008 ISOLATION:
  │  - Kernel pages (code/data/VGA/kernel-stack/page-tables): U/S=0
  │    => any ring-3 access raises #PF (hardware-enforced boundary).
  │  - Only user code/string/stack pages are U/S=1.
  │  - SYS_PRINT validates EBX buffer is inside a user page; passing
  │    0xB8000 (VGA) returns -EFAULT (0xFFFFFFF2) without dereferencing it.
  │
  │  内存隔离加固（本补丁）：
  │  - 用户代码独立成段：.usertext（shell_program / user_program），
  │    .data 之后 4KB 对齐，链接器符号 kh_user_text_start/end 界定。
  │    原来用户汇编混在 .text 里，而 .text 首页就是 0x10000，页表只能
  │    整页授予 U/S=1 —— 内核代码页等于对 ring3 可写。
  │  - 用户数据 .userdata 之后同样 ALIGN(4096) 才放 .bss，
  │    否则 .userdata 那页的邻居就是页表/位图，整页授权会一起暴露。
  │  - 页权限统一由 user_page_pte_flags() 给出（0x05 用户只读 / 0x07 用户读写），
  │    setup_paging() 与 process.c 不再各自维护一套硬编码地址表。
  │  - 系统调用参数校验改为「段级」：缓冲区必须完整落在
  │    .usertext / .userdata / 用户栈 / 私有页的字节区间内，
  │    不再按「段首所在页」放行整页。
  │
  │  Build 009 MULTI-PROCESS:
  │  - process_init() builds 2 page directories, each with its own PDE[0]
  │    page table; other PDEs copied from kernel (identity kernel map).
  │  - Each process's private data page (virtual 0x40000) maps to a
  │    DIFFERENT physical page ('A' / 'B').
  │  - Same user program + same virtual address, different CR3 => different
  │    data read.
  │
  │  Build 010 PREEMPTIVE PROCESS SCHEDULING:
  │  - Each process has its OWN kernel stack + saved interrupt frame;
  │    initial frame sets EFLAGS.IF=1 so the PIT can preempt ring 3.
  │  - On each timer tick while in ring3: save current ESP, round-robin
  │    to next process, switch CR3 + TSS.esp0, return next saved ESP;
  │    irq0_stub's `popad + iret` transparently resumes that process.
  │  - CRITICAL: irq0_stub must NOT reload DS/ES (IRET can't restore them).
  │  - sched_init() (PIC/PIT) runs BEFORE launching user processes.
  │  - Each process loops forever incrementing its own private counter;
  │    both counters grow with balanced switch counts => real preemption.
  │
  │  Build 011 INTERACTIVE SHELL:
  │  - keyboard_init(): IRQ1 gate (vector 33); ISR reads port 0x60 scancode,
  │    translates set-1 make-codes to ASCII, pushes into a 64-byte ring buffer.
  │  - irq1_stub enqueues the key and iret-returms WITHOUT rescheduling.
  │  - New syscalls: SYS_GETC (non-blocking read), SYS_PUTC (terminal-aware
  │    char echo), SYS_EXEC (kernel-side command interpreter).
  │  - Process 0 = shell_program: prompt -> read char -> echo -> line buffer
  │    -> on Enter call SYS_EXEC; supports help/ver/whoami/echo <text>.
  │  - Process 1 stays as a background counter -> shell coexists with
  │    preemptive multitasking. Terminal output uses a cursor with \n/\b.
  │
  │  Build 012 FILE I/O:
  │  - New syscalls SYS_LS / SYS_CAT / SYS_WRITE wrap the NGFS fs_* API;
  │    user buffers are validated with syscall_valid_user_range().
  │  - Shell commands: ls (list dir), cat <file> (read), write <file> <text>
  │    (create/overwrite).  write+cat round-trips real data through NGFS.
  │  - CRITICAL: the private data page vaddr must sit ABOVE kernel .bss
  │    and never overlap kernel stacks/user stack, or the per-process PT
  │    remap aliases kernel globals (kputc/kprint) -> syscalls silently fail.
  │
  │  Build 013 NAMING + FAULT ISOLATION:
  │  - Naming ladder lives in src/version.h (KH_VERSION / KH_SYSNAME /
  │    KH_PRODUCT_* / KH_VENDOR_* / KH_SIGNATURE_*); uname -s == "kuiheng".
  │  - Boot banner has two builds: dev (1 line) and release (6 lines).
  │  - syscall_valid_user_range(): hard 4KB cap, no wrap, no cross-page
  │    span; errors are -errno (SYS_EINVAL / SYS_EFAULT / SYS_ENOSYS).
  │  - FD and enum indexes are range-checked at the syscall layer before
  │    they reach fs_*.
  │  - Vectors 0..31 get real stubs; exception_isr() checks CPL:
  │      CPL 3 -> kill the process, free its private page, resume the next
  │                live one (kernel keeps running);
  │      CPL 0 -> unchanged panic path (no silent recovery on kernel bugs).
  │  - `killbg` shell command faults process 1 on its next slice to demo it.
  │
  │  Build 014 SELF-HEALING RESPAWN:
  │  - process_reset(slot) is the single reentrant primitive that rebuilds a
  │    process's PD/PT, private page, kernel stack and initial ring3 frame;
  │    process_init() just calls it once per slot.
  │  - On a ring3 fault we CANNOT reset the dead slot immediately: exception
  │    return still runs on that slot's kernel stack.  Mark respawn_pending
  │    instead, and perform the reset on the next timer tick when we are on
  │    another process's stack.  Then the revived slot is schedulable again.
  │  - Status line shows `rs=` (respawn count); `killbg` now demonstrates
  │    fault -> isolate -> auto-respawn -> resume, not permanent death.
  │
  │  Build 015 OBSERVABILITY:
  │  - syscall_dispatch() bumps a per-syscall counter on EVERY call
  │    (including unknown numbers) -> `stats` prints the audit table.
  │  - `process_info(idx, out)` exposes a read-only snapshot (alive,
  │    is_current, switches, respawns, last fault vec/eip) -> `ps` table.
  │  - `uptime` = timer_ticks / 100 (PIT runs at 100Hz).
  │  - All new syscalls are kernel read-only; no user buffer is dereferenced.
  │
  │  Build 017 IPC:
  │  - One kernel-owned single-slot mailbox (64 bytes). SYS_SEND validates the
  │    user pointer, copies in, sets valid. SYS_RECV copies out to a validated
  │    user buffer and clears valid (consume-once).
  │  - `say <text>` (command interpreter) posts to the slot; the background
  │    process polls SYS_RECV each slice and SYS_PRINTs any message — the two
  │    ring3 processes now cooperate through the kernel.
  │  - Deliberately minimal: no queue, no blocking, no sync, lost on reboot.
  │
  │  Build 018 USER HEAP:
  │  - Heap window [0xA0000, +64KB) is unmapped in each process PT at reset.
  │    SYS_BRK(n) allocates PMM pages, installs them as user RW PTEs and
  │    reloads CR3 to flush TLB; brk(0) queries, brk below base rejects.
  │  - syscall_valid_user_range() accepts the heap window (unmapped pages
  │    #PF for kernel too, so no privilege leak).
  │  - ring3 shell demo: brk(0) -> brk(+16) -> write "HELLO" -> read back
  │    -> SYS_PRINT.  `mem` shows per-process brk / mapped pages / used bytes.
  │
  │  Build 019 SHARED MEMORY:
  │  - ONE physical page is allocated once in process_init() and mapped at
  │    0xB0000 (U/S=1 RW) in EVERY process PT.  Two ring3 processes write
  │    different bytes / a shared counter with plain memory ops — zero
  │    syscalls, zero copies (contrast the Build 017 kernel-copied mailbox).
  │  - `shm` reads the kernel identity view of that same page and prints
  │    both writers' markers + the counter as proof of true sharing.
  │
  │  Build 020 SELFTEST:
  │  - `selftest` runs 7 subsystem checks in-kernel: PMM free pages, heap
  │    alloc/write/read/free, NGFS temp-file CRUD, IPC send/recv round-trip,
  │    brk grow-by-one-page then shrink, shared page + 2 live procs, and
  │    round-robin scheduling counters.  All side effects are undone.
  │  - Prints a per-check [PASS]/[FAIL] table + total; this build's own
  │    selftest caught an over-strict page-count assertion during dev.
  │
  │  Build 021 MILLISECOND SLEEP:
  │  - SYS_SLEEP(ms) busy-waits PIT ch2 (1..5000ms cap).  Private PIT-ch2
  │    helper in syscall.c — deliberately NOT reusing kernel.c's banner
  │    delay, whose framebuffer sha256 is CI-locked.
  │  - int 0x80 gates clear IF, so no IRQ0 fires mid-syscall: timer_ticks
  │    freezes and the scheduler is suspended for the pause (busy-wait cost).
  │  - Audit slots grew 16 -> 32 (SYS_SLEEP=15 filled the old table).
  │  - Corrected stale CI text "dead process never respawns" -> self-healing.
```

## Repository Layout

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
| Isolation | U/S paging (kernel supervisor-only) + syscall arg validation + #PF/#GP process kill |
| Multi-process | Independent CR3 page directories per process |
| Preemption | PIT timer preempts ring3, save/restore ESP + CR3, round-robin |
| Keyboard | PS/2 driver, IRQ1, scancode set 1 → ASCII ring buffer |
| Shell | Interactive ring3 line editor + kernel command interpreter |
| File I/O syscalls | SYS_LS / SYS_CAT / SYS_WRITE over NGFS |
| Test environment | QEMU |
| Initial architecture | x86 (RISC-V / ARM planned) |

## Build Log

| Build | Date | Milestone |
|-------|------|-----------|
| 001 | 2026-12-09 | Boot sector — prints the manifesto |
| 002 | 2026-12-09 | 32-bit Protected Mode + C kernel — `CR0 PE=1` |
| 003 | 2026-12-09 | E820 detection + 4KB paging — `CR0 PG=1` |
| 004 | 2026-12-09 | PMM bitmap allocator + kernel heap — alloc/free tests pass |
| 005 | 2026-12-10 | Preemptive round-robin scheduler — 3 tasks, PIT-driven context switch |
| 006 | 2026-12-10 | NGFS filesystem — 64KB RAM disk, full create/write/read/delete CRUD |
| 007 | 2026-12-10 | Ring 3 user mode + `int 0x80` syscalls — user/kernel privilege separation |
| 008 | 2026-12-12 | Process isolation — U/S paging + syscall argument validation |
| 009 | 2026-12-12 | Multi-process — independent CR3 spaces, same vaddr → different data |
| 010 | 2026-12-12 | Preemptive process scheduling — PIT preempts ring3, CR3 round-robin |
| 011 | 2026-12-13 | Interactive shell — keyboard IRQ1, SYS_GETC/PUTC/EXEC, ring3 line editor |
| 012 | 2026-12-13 | File I/O — SYS_LS/CAT/WRITE, shell `ls`/`cat`/`write` on real NGFS |
| 013 | 2026-12-15 | Syscall argument safety, boot crash fix, PS/2 set-1 keymap, `uname -s` index fix, VGA mode 13h banner, GETPID, shift/caps layers, 64-bit background counter, 16×16 CJK fallback — merged into `master` via PR #1; then UEFI boot — PE32+ EFI application with GOP framebuffer output, UEFI memory map translated to E820, 64->32-bit shim, UEFI-only firmware boots without CSM, same `kernel.bin` serves both paths |
| 014 | 2026-12-15 | Process auto-respawn — reentrant `process_reset`, deferred safe respawn on the next timer tick, `rs=` counter; `killbg` demo now faults → isolates → revives → reschedules |
| 015 | 2026-12-15 | Observability — `ps` process table, `uptime` (PIT ticks), `SYS_PS/SYS_UPTIME/SYS_STATS`, per-syscall audit counters |
| 016 | 2026-12-16 | Boot banner cadence — release-only 350 ms breath after `presents` (PIT ch2 busy-wait, single-source `KH_BANNER_DELAY_MS`, `FAST_BOOT` skip) |
| 017 | 2026-12-16 | Inter-process communication — single-slot kernel IPC mailbox, `SYS_SEND`/`SYS_RECV`, `say` command, background process receives and prints |
| 018 | 2026-12-17 | User heap — `SYS_BRK` demand-maps physical pages into per-process PT, ring3 bump allocator, `mem` inspector |
| 019 | 2026-12-17 | Shared memory — one physical page mapped at 0xB0000 in every process PT, two writers + shared counter, `shm` inspector |
| 020 | 2026-12-17 | Integrated self-test — `selftest` checks PMM/heap/NGFS/IPC/brk/SHM/SCHED, no lasting side effects |
| 021 | 2026-12-18 | Millisecond sleep — `SYS_SLEEP` (PIT ch2 busy-wait, 1..5000ms), audit slots 16→32, corrected stale CI assertion |

### Build Contracts

Per [BUILD_POLICY.md](BUILD_POLICY.md), every public Build carries a three-line
contract: **theme / verification / known limits**. Builds before 014 predate
this policy and are recorded in the table above only. From 014 on, the full
contract is below; `tools/ci/check-build-contract.sh` verifies the three lines.

#### Build 021 — 毫秒休眠 / Millisecond sleep
- **主题**：`SYS_SLEEP` 提供毫秒级休眠（PIT ch2 忙等），shell 用 `sleep <ms>` 演示；审计表扩容；修正过时的 CI 文案。
- **验收**：`make` → `sleep 300` 显示 `sleep 300ms ... done`；固定 2.5 秒抓屏对比 `sleep 300`（sw≈105）vs `sleep 3000`（sw≈1），证明时长与参数成正比；两遍 sha256 一致。
- **已知限制**：忙等占 CPU 且 int 0x80 清 IF 使调度冻结、无唤醒中断、精度受 PIT 分辨率(~1ms)限制。
- **不包含**：非阻塞定时器、定时器链表、睡眠队列（需可唤醒中断）。

#### Build 020 — 集成自检 / Integrated self-test
- **主题**：`selftest` 逐一验证 7 个已交付子系统——PMM / heap / NGFS / IPC / brk / SHM / 调度，无副作用。
- **验收**：`make` → `selftest` → 7 项全 `[PASS]`、`RESULT: 7 passed, 0 failed`；自检后 shell 与调度继续正常。
- **已知限制**：只测已实现子系统、无压力/并发测试、单跑一次无历史记录。
- **不包含**：性能基准、真机硬件检测、原子自旋锁（单核抢占下会死锁，未实现）。

#### Build 019 — 共享内存 / Shared memory
- **主题**：两个 ring3 进程把 SAME 物理页映射到各自的 0xB0000，零拷贝交换数据——与消息槽形成 IPC 两件套。
- **验收**：`make` → `shm` → `shell[S]=S  bg[B]=B  shared_counter=<n>`，计数持续增长；两遍构建 sha256 一致。
- **已知限制**：单页 4KB、无硬件同步原语、共享页跨 respawn 保留、掉电丢失。
- **不包含**：消息队列、信号量、共享页权限控制。

#### Build 018 — 用户态堆 / User heap
- **主题**：ring3 进程拥有按需增长的用户堆——`SYS_BRK` 真正映射物理页，用户态 bump allocator 申请内存写入读回。
- **验收**：`make` → 开机见 `malloc test: HELLO`；`mem` → proc1 `brk=0xA0010 pages=1/16 used=16B`、proc2 堆独立为 0；两遍构建 sha256 一致。
- **已知限制**：单段堆、bump 无 free 碎片整理、上限 64KB、掉电丢失。
- **不包含**：slab/伙伴分配器、多线程堆、共享内存。

#### Build 017 — 进程间通信 / Inter-process communication
- **主题**：两个 ring3 进程通过内核单消息槽交换文本——shell 用 `say` 发，后台进程收并打印。
- **验收**：`make` → shell 输入 `say hello from shell via IPC` → 见 `[IPC] posted:` 回显、后台进程打印同一消息；`sw=` 均衡、`rs=` 稳定。
- **已知限制**：单消息槽、无队列、无阻塞/同步、掉电丢失；消息上限 64 字节。
- **不包含**：共享内存 IPC、信号量、跨进程同步原语。

#### Build 016 — 引导页节奏 / Boot banner cadence
- **主题**：发布版在 `nightglean presents` 后停一拍（350ms）再出产品名——时间留白，不是空行。
- **验收**：`make BANNER=release` → 串口 presents→产品行 ≈350ms；`make BANNER=release FAST_BOOT=1` → <5ms；两遍构建 sha256 一致。
- **已知限制**：截图无法体现延时；真机未测。
- **不包含**：调度器重构（留后续主题）。

#### Build 015 — 系统可观测性 / Observability
- **主题**：内核暴露内部状态——进程表、运行时长、syscall 审计计数。
- **验收**：`make` → shell 输入 `ps` / `uptime` / `stats`，见进程表、秒数、PRINT/GETC/PUTC/EXEC 计数。
- **已知限制**：计数仅自开机累计，掉电清零；无历史趋势。
- **不包含**：进程级 CPU 时间统计。

#### Build 014 — 进程自愈重生 / Process auto-respawn
- **主题**：ring3 进程崩溃后被隔离、延迟安全重生、恢复调度——系统自愈。
- **验收**：`make` → shell 输入 `killbg` → 状态行 `rs=1`，后台计数从零重新增长，shell 存活。
- **已知限制**：重生_RESET 复用同一内核栈槽位；多进程同时崩溃未覆盖。
- **不包含**：用户态主动退出/回收（无 SYS_EXIT 生命周期）。

## Vision

See [docs/VISION.md](docs/VISION.md) for the design philosophy and roadmap.

---

*nightglean — building in the dark, gleaning something new.*
