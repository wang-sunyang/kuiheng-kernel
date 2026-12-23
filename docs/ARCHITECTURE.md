> 本文件内容从 [README.md](../README.md) 的 `## Architecture` 一节原样迁出（含完整 ASCII 引导图与逐 Build 备注），
> 正文逐字未删，只调整了标题层级与补充本说明。
> 相关：[docs/UEFI-BOOT.md](UEFI-BOOT.md)（UEFI 路径细节）、[docs/architecture-boundaries.md](architecture-boundaries.md)（内核/用户态边界）、
> [BUILD_LOG.md](../BUILD_LOG.md)（Build 契约）。
> 回到：[README.md](../README.md)

---

# Architecture — 引导链、内核启动顺序与 Build 008–021 演进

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
