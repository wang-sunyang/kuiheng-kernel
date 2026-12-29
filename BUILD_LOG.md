# 夔衡 Kuiheng — Build 记录（机读契约区）

> 本文件是 **Build 契约的唯一机读事实源**。规则定义见 [BUILD_POLICY.md](BUILD_POLICY.md)，
> 人类可读的 Build 总表见 [README.md](README.md) 的 Build Log 表。

## 一、本文件的角色

- `scripts/check-changeset.sh` 的 `CONTRACT_FILE` 指向本文件：PR 声明 `Build NNN` 时，必须在本文件找到对应的 `#### Build NNN` 块，且块内三行齐全。
- `tools/ci/check-build-contract.sh` 扫描本文件，检查每个 `#### Build NNN` 块是否含 `**主题**` / `**验收**` / `**已知限制**` 三行。
- README 只保留 Build 总表（编号 / 日期 / 一句话摘要）与指向本文件的链接，不再重复存放契约块，避免两份日志各自漂移。

## 二、块格式（硬要求）

```text
#### Build NNN — <中英文主题>
- **主题**：一句话说清这个 Build 闭合了什么。
- **验收**：可直接复制运行的命令 + 预期结果。
- **已知限制**：未测 / 不支持 / 有意不做的事。
- **不包含**：（可选）显式划走下一步主题，防止大改夹带。
```

标题必须是四级标题 `#### Build ` + **三位数字**，分支与主分支一致；三行缺任意一行即视为契约残缺，门禁阻断。

## 三、Build 契约块

#### Build 024 — 进程槽位复用闭环 / Process slot reuse
- **主题**：补上 Build 023 留下的「`PS_EMPTY` 槽无创建入口、缺真跑复用证据」——新增 `process_spawn()` 与 `spawnbg` 命令，把 `exitbg` 回收的槽真正重建地址空间/私有页/堆页/内核栈/初始 ring3 帧并恢复调度，闭合 `PS_ALIVE → PS_EXITED → PS_EMPTY → PS_ALIVE` 全环。不新增 `SYS_*` 编号、不改 linker 段布局或 ABI。
- **验收**：`make` → `exitbg` 见 `stk_free=1/2` → `spawnbg` 见 `proc2 -> PS_ALIVE (space rebuilt)`、`stk_free=0/2` → `ps` 两进程均 `R`、`sw` 与 `bg_counter` 从零重新增长 → `selftest` 输出 `9 passed, 0 failed`；`boot_verify.py --expect dev` 29/29、`--expect release` 34/34；两次独立构建 sha256 一致。
- **已知限制**：单核无并发退出（TD-18）、退出码仍无消费者（TD-19）、仅复用固定 `MAX_PROCESSES=2` 槽位；复用后 `lifecycle` 的 `reclaimed` 为累计值，`stk_free` 归零不表示未发生过回收。真机未验证（TD-1）；未签名（TD-2）；帧缓冲 4 GiB 以下与 E820 128 条硬约束（TD-3）。
- **不包含**：`fork`/`exec`、扩大 `MAX_PROCESSES`、进程树与父子关系（需 ADR 决策）。

#### Build 023 — 进程生命周期闭环 / Process lifecycle closure
- **主题**：为已声明的 `SYS_EXIT`（编号 2，`EBX = exit code`）补上真正的生命周期——`PS_ALIVE → PS_EXITED → PS_EMPTY → 槽位可复用`。改点在汇编 `.do_exit`（`SYS_EXIT` 从不进 `syscall_dispatch`，故 `case SYS_EXIT` 是不可达死代码，此处仅补注释）与新增的 `process_exit_current()` / `process_terminate()` / `process_reclaim_pending()`；`space_destroy()` 固定顺序为「私有页 → 堆页 → 清 pd/pt 内容 → 清 `saved_esp` → 标 `PS_EMPTY`」。`alive` 字段删除，改由 `enum proc_state` 单一真源派生。shell 新增 `exitbg`（proc2 主动退出并当场回收），`ps` 扩为 `R`/`X`/`-` 三态并加 `XC` 退出码列与末尾 `lifecycle` 汇总行，`iso` 支持可选 PID 并对已回收槽位输出 `space: destroyed`，`selftest` 增第 9 项 `PROC LIFECYCLE`。ADR：`docs/adr/0004-process-exit-and-reclaim.md`（同 PR 修正 D1/D2 等六处表述偏差，状态仍为「提议（待维护者定稿）」）。不新增源文件、不改 `Makefile`、不改 `verify.yml`。
- **验收**：`make STRICT=1` 通过（0 warning）→ `selftest` 输出 `9 passed, 0 failed`（第 9 项 `PROC LIFECYCLE`）→ `ps` 可见两进程 `R` 与末尾 `lifecycle: exited=0 reclaimed=0 stk_free=0/2` → `exitbg` 输出 `proc2 -> PS_EXITED, space reclaimed` 且汇总行变 `reclaimed=1 stk_free=1/2` → `ps` 中 proc2 显示 `-` → `iso 2` 输出 `state=EMPTY` 与 `space: destroyed`，且 shell 继续响应。构建期：`kernel.bin` 49319 B（≤ 65536）、`kuiheng.img` 66048 B、两次独立构建 sha256 一致；段边界 `_kernel_end=0x4e000`（较 master +0x2000，仍低于 `PROC_PRIVATE_VADDR=0x60000`）。运行期验收由 `tools/verify/boot_verify.py` 驱动（真 PS/2 键盘 + VGA 回读），BIOS/UEFI 双路径由 CI `verify.yml` 覆盖。
- **已知限制**：`MAX_PROCESSES=2` 启动即满槽，`exitbg` 腾出的 `PS_EMPTY` 槽没有创建入口去消费，「回收 → 复用」的完整闭环只由第 9 项结构不变量与 `stk_free` 计数间接佐证，缺真跑复用的证据；回收延迟到 timer tick / `kernel_resume_after_user()` 执行，`PS_EXITED → PS_EMPTY` 之间有一个 tick 的窗口；`process_terminate()` 无进程间权限模型（当前只被内部 `exitbg` 使用）；栈槽复用前不清零旧内容；`exited` 把崩溃也计入（崩溃是退出的一种），因此跑过 `killbg` 后 `exited` 会比 `reclaimed` 多 1。
- **不包含**：`wait` / 退出码的消费者与进程树、扩大 `MAX_PROCESSES` 或新增进程创建入口、进程间信号与权限、`fork`/`exec` 语义、动态槽位回收复用、真实硬件验证。

#### Build 022 — 地址空间隔离可验证切片 / Address-space isolation slice
- **主题**：把「每个进程有独立页表」从代码断言变成运行时证据——新增只读 `process_space_info()` 与 `src/isolation.{c,h}`，shell 增加 `iso` 命令逐项打印两进程 CR3 / PDE0 页表 / 私有页物理页，并做一次可复原的跨空间写；`selftest` 第 8 项接入同一探针。不新增映射能力、不改 `int 0x80` ABI、不改内存布局。ADR：`docs/adr/0003-address-space-isolation-slice.md`。
- **验收**：`make` → `iso` → 两进程 `cr3`/`pt`/私有页物理页互不相同，`va=0x60000` 在两空间落到不同物理页、在内核空间为恒等映射，共享页 `0xB0000` 两空间指向同一物理页，跨空间写后另一侧字节不变且已复原，`RESULT: 8 passed, 0 failed`；`selftest` 8 项全 `[PASS]`；段边界不变（`kh_user_text_start=0x19000`、`kh_user_text_end=0x1915c`、`kh_user_data_start=0x1a000`、`kh_user_data_end=0x1a0a7`、`_kernel_end=0x4c000`），`kernel.bin` 41127 B、`kuiheng.img` 66048 B；BIOS/UEFI 双路径引导验收由 CI `kuiheng-build013-uefi` 覆盖。
- **已知限制**：只覆盖「私有页不同 + 共享页相同 + 跨空间写不串」，未做越权访问内核页的 fault 验证（阶段 A2）；探针依赖固定页内偏移 `0xE00` 与用户程序现有布局，用户段扩张后需同步调整；跨空间区间 `cli` 期间调度冻结。
- **不包含**：KPTI 类内核/用户地址空间分离、`fork`/`mmap`、页表项权限降级策略、真实硬件验证。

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

> 说明：Build 001–013 的契约块在 BUILD_LOG 建立时未回填，本块于 2026-12-24 依 README Build 表与 `.github/workflows/kuiheng-build013-*.yml` 补录；契约块覆盖范围自此为 Build 013–022，与 README 滚动窗口一致。

#### Build 013 — 双路径引导与系统调用安全 / Dual-path boot and syscall safety
- **主题**：系统调用参数安全加固、PS/2 set-1 键位修正、`uname -s` 索引修复、VGA 模式 13h 横幅、`GETPID`、shift/caps 层、64 位后台计数器、16×16 CJK 兜底；并落地 UEFI 引导路径（PE32+ EFI 应用 + GOP 帧缓冲，UEFI 内存图折算 E820），同一 `kernel.bin` 同时服务 BIOS 与 UEFI。
- **验收**：`make` 通过；QEMU 下 BIOS/MBR（VGA 文本）与 UEFI/GOP（线性帧缓冲）两条路径均在无 CSM 的 UEFI-only 固件下启动成功；CI `.github/workflows/kuiheng-build013-uefi.yml`（构建 + OVMF 启动验证）与 `kuiheng-build013-legacy-replay.yml`（补丁回放 + 可复现性）覆盖。
- **已知限制**：`docs/build-013-screenshot.png` 缺失——截图目录仅覆盖 001–012、014、015、017–021（013、016、022 无图；016 仅有 `docs/build-016-timing.txt` 时序记录）。
- **不包含**：真实硬件验证。
