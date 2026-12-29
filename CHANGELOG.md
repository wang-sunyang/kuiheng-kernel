# 更新日志 / Changelog

[中文](#中文) | [English](#english)

---

## 版本口径（重要）

本文件记录的是**治理与交付里程碑**，不是内核功能版本。三者互相独立：

| 名称 | 事实源 | 含义 |
| --- | --- | --- |
| `KH_VERSION` | `src/version.h` | 内核功能版本，当前 `0.1.0` |
| `Build NNN` | `BUILD_LOG.md` | 可重现构建序号，逐次递增，绑定一份契约块 |
| 本文件版本 | `CHANGELOG.md` | 工程治理体系与交付纪律的里程碑 |

因此 `1.0.0` 表示**工程治理体系首次成型并冻结**（变更分级、门禁、许可证、归档、契约留痕全部落地并可执行），**不表示内核功能达到 1.0 稳定性**。内核仍处于阶段 A 之前的地基状态：只有单地址空间的 ring3 + 双进程演示，没有 VFS、没有驱动模型、没有真实硬件发布。

历史 Build 的完整技术细节以 `BUILD_LOG.md` 的契约块为准；逐 Build 的一句话归并见下文「Build 归并表」。
`README.md` / `README.zh-CN.md` 的构建记录表只保留**最近 10 个 Build**（滚动窗口），
更早的记录以本文件的归并表为唯一去处。本文件不重复承载三字段契约。

---

## 中文

### [未发布]

暂无。

### [1.0.0] - 2026-12-23

工程治理基线。这一版几乎没有新增内核功能（唯一一个 `Build` 仍停在 021），
内容全部是「让后续每一次改动都可判级、可校验、可回滚」的基础设施。

#### 新增

- **变更分级与门禁体系**：`docs/engineering/change-policy.md` 作为规则唯一事实源，
  G0/G1/G2/G3 四级判定，判不准按 G3 停下确认；优先级为
  「安全与合规 > `BUILD_POLICY.md` > `change-policy.md` > 各文档与 PR 模板 > 口头说明」。
- **门禁脚本**：`scripts/check-changeset.sh`（路径分级 + Build 号/Build 契约交叉校验）、
  `scripts/api-diff.sh`（`int 0x80` ABI 变化检测）、`scripts/pr-size-check.sh`（软阈值提示）、
  `tools/ci/check-build-contract.sh`（Build 契约块格式硬校验）。
- **CI 工作流**：`change-policy` 对任何 base 分支的 PR 做静态门禁；
  `kuiheng-build013-uefi` 在 ubuntu runner 上装 `nasm`/`gcc-12`/`qemu`/`ovmf` 跑 BIOS 与 UEFI 双路径引导验收。
- **治理文档与模板**：`CONTRIBUTING.md`、`GOVERNANCE.md`、`docs/architecture-boundaries.md`、
  `docs/testing-strategy.md`、`docs/release-checklist.md`、`docs/tech-debt.md`、
  `docs/engineering/` 下的需求卡、ADR、复盘、可观测性模板。
- **ADR 机制**：`docs/adr/_template.md` 落地，ADR-0001（许可证）、ADR-0002（SPDX 头）已接受。
- **Build 契约独立事实源**：`BUILD_LOG.md`。契约块格式为四级标题
  `#### Build NNN` + `- **主题**` / `- **验收**` / `- **已知限制**`（可选 `- **不包含**`），
  由 `tools/ci/check-build-contract.sh` 机读校验。
- **分支归档纪律**：`docs/engineering/branch-archive.md` 登记每次合并后删除的源分支，
  删除前先打 `archive/<分支名>` 轻量 tag 固化 head SHA。

#### 变更

- 许可证定为 **MIT**（ADR-0001）：根 `LICENSE` 落地，README 双语许可证章节同步，
  `LICENSE` 纳入 `GOV_PREFIXES` 治理路径分类。此前仓库无许可证文件。
- 源文件统一 **SPDX 许可证头**（ADR-0002）：`src/`、`uefi/`、`tools/`、`scripts/`
  与 3 个 workflow 共 55 个文件覆盖；生成文件采用「生成器模板 + 生成结果」双写。
- Build 契约事实源从 `README.md` 迁至 `BUILD_LOG.md`（Build 013 起；原文误记为 014，2026-12-24 按 `BUILD_LOG.md` 实际含 `#### Build 013` 契约块校正），
  `README.md` 只保留 Build 总表与指向链接，`README.zh-CN.md` 同步。
- **构建记录滚动窗口**：`README.md` / `README.zh-CN.md` 的 Build 表改为只保留最近 10 个 Build，
  原先持续增长的 001–012 行移入本文件「Build 归并表」；两份 README 均写明旋转规则与历史去处，
  README 不再随 Build 数量线性膨胀。

#### 修复

- 清理全部已合并残留分支：远端仅保留 `master`，11 条 `archive/*` tag 固化被删分支 head。
- 修正历史遗留的过期 CI 断言（Build 021 一并处理）。

#### 移除

- 移除 README 内重复维护的契约块（改为 `BUILD_LOG.md` 单一事实源），避免两处漂移。

### Build 归并表（001–024）

| Build | 日期 | 里程碑 |
| --- | --- | --- |
| 001 | 2026-12-09 | 引导扇区打印宣言 |
| 002 | 2026-12-09 | 32 位保护模式 + C 内核入口（`CR0.PE=1`） |
| 003 | 2026-12-09 | E820 探测 + 4KB 分页（`CR0.PG=1`） |
| 004 | 2026-12-09 | PMM 位图分配器 + 内核堆 |
| 005 | 2026-12-10 | 抢占式轮转调度（PIT 驱动，3 任务） |
| 006 | 2026-12-10 | NGFS 文件系统（64KB 内存盘，完整 CRUD） |
| 007 | 2026-12-10 | Ring 3 用户态 + `int 0x80` 系统调用 |
| 008 | 2026-12-12 | 进程隔离：U/S 分页 + 系统调用参数校验 |
| 009 | 2026-12-12 | 多进程：独立 CR3，同虚拟地址 → 不同数据 |
| 010 | 2026-12-12 | 抢占式进程调度：PIT 抢占 ring3，CR3 轮转 |
| 011 | 2026-12-13 | 交互式 shell：键盘 IRQ1、`SYS_GETC/PUTC/EXEC` |
| 012 | 2026-12-13 | 文件 I/O：`SYS_LS/CAT/WRITE` |
| 013 | 2026-12-15 | 系统调用安全加固、PS/2 键位、UEFI 引导（PE32+ + GOP） |
| 014 | 2026-12-15 | 进程自动重生（延迟安全重生 + `rs=` 计数） |
| 015 | 2026-12-15 | 可观测性：`ps`、`uptime`、逐调用审计计数 |
| 016 | 2026-12-16 | 引导页节奏（发布版 350ms 呼吸延时，`FAST_BOOT` 跳过） |
| 017 | 2026-12-16 | 进程间通信：单槽内核邮箱 + `SYS_SEND/RECV` + `say` |
| 018 | 2026-12-17 | 用户态堆：`SYS_BRK` 按需映射 + `mem` 查看器 |
| 019 | 2026-12-17 | 共享内存：单一物理页映射到所有进程的 `0xB0000` |
| 020 | 2026-12-17 | 集成自检：`selftest` 覆盖 PMM/堆/NGFS/IPC/brk/SHM/调度 |
| 021 | 2026-12-18 | 毫秒休眠 `SYS_SLEEP`（1–5000ms），审计槽 16→32 |
| 022 | 2026-12-23 | 地址空间隔离可验证切片——`iso` 打印两进程 CR3/PDE0 页表/私有页物理页并做可复原跨空间写，`selftest` 增至 8 项；ADR-0003 说明 Makefile 机械命中 G3、实质 G2 |
| 023 | 2026-12-29 | 进程生命周期闭环——显式 `PS_EMPTY`/`PS_ALIVE`/`PS_EXITED` 取代布尔 `alive`；`exitbg` 终止并回收；`ps` 三态与 `lifecycle` 汇总；`selftest` 9 项（ADR-0004） |
| 024 | 2026-12-29 | 进程槽位复用——`process_spawn()` + `spawnbg` 将 `PS_EMPTY` 槽重建为 `PS_ALIVE`，闭合完整生命周期；`PROC LIFECYCLE` 不变量推广为 `reclaimed == empty + spawned` |

### [Unreleased]

#### 新增

- Build 022 — 地址空间隔离可验证切片：新增 `iso` 命令与 `src/isolation.c/.h`，逐项核对两个进程的
  CR3、PDE0 页表、私有页物理页，并以共享页 `0xB0000` 同物理页作对照；`selftest` 从 7 项增至 8 项。
  纯只读探针，不改变 `int 0x80` ABI、镜像与内存布局、引导协议或工具链版本（证据链见 ADR-0003）。

### 已知限制（截至 1.0.0）

- 单地址空间演示形态：两个进程共用同一套内核映射，PDE0 表各自独立但**未做**地址空间隔离的完整验证（阶段 A1 处理中）。
- 无 VFS、无设备驱动模型、无 `mmap`/`fork`/`execve`。
- 无真实硬件发布；`docs/REAL-HARDWARE-VERIFICATION.md` 中真实硬件验证仅阻断发布、不阻断 PR。
- 对外口径冻结：在独立地址空间、IPC、崩溃重启三项验证完成前，**不称「微内核」、不称「隔离」**。

---

## English

### [Unreleased]

#### Added

- Build 022 — verifiable address-space isolation slice: new `iso` command plus `src/isolation.c/.h`
  checking both processes' CR3, PDE0 tables and private-page physical frames, with the shared
  `0xB0000` frame as a control; `selftest` grows from 7 to 8 checks. Read-only probe — no change to
  the `int 0x80` ABI, image or memory layout, boot protocol or toolchain (evidence in ADR-0003).

### [1.0.0] - 2026-12-23

Engineering-governance baseline. Almost no new kernel features (the latest `Build` is still 021);
this version is entirely the infrastructure that makes every future change classifiable,
checkable and revertible.

#### Added

- **Change classification & gates**: `docs/engineering/change-policy.md` is the single source of
  truth for G0/G1/G2/G3, with "when unsure, treat as G3 and stop" as the default.
- **Gate scripts**: `scripts/check-changeset.sh` (path classification + Build number/contract
  cross-check), `scripts/api-diff.sh` (`int 0x80` ABI diff), `scripts/pr-size-check.sh` (soft
  threshold hint), `tools/ci/check-build-contract.sh` (hard format check of contract blocks).
- **CI workflows**: `change-policy` runs static gates for PRs against any base branch;
  `kuiheng-build013-uefi` installs `nasm`/`gcc-12`/`qemu`/`ovmf` on an ubuntu runner and verifies
  both the BIOS and UEFI boot paths.
- **Governance docs & templates**: `CONTRIBUTING.md`, `GOVERNANCE.md`,
  `docs/architecture-boundaries.md`, `docs/testing-strategy.md`, `docs/release-checklist.md`,
  `docs/tech-debt.md`, plus requirement/ADR/postmortem/observability templates.
- **ADR process**: `docs/adr/_template.md`; ADR-0001 (license) and ADR-0002 (SPDX headers) accepted.
- **Standalone Build contract source**: `BUILD_LOG.md` with `#### Build NNN` +
  `- **主题**` / `- **验收**` / `- **已知限制**` (optional `- **不包含**`), machine-checked in CI.
- **Branch archival discipline**: `docs/engineering/branch-archive.md` records every source branch
  deleted after merge; a lightweight `archive/<branch>` tag pins the head SHA before deletion.

#### Changed

- License set to **MIT** (ADR-0001): root `LICENSE`, bilingual README license sections, and
  `LICENSE` classified as a governance path in `GOV_PREFIXES`.
- **SPDX headers** on all sources (ADR-0002): 55 files across `src/`, `uefi/`, `tools/`, `scripts/`
  and 3 workflows; generated files use "generator template + generated result" dual write.
- Build contract source moved from `README.md` to `BUILD_LOG.md` (since Build 013; this line said 014
  until 2026-12-24, when `BUILD_LOG.md` was found to already carry a complete `#### Build 013` contract block); the READMEs keep
  only the Build table and a link.
- **Rolling window for the Build table**: the Build tables in `README.md` / `README.zh-CN.md` keep only
  the latest 10 Builds; the ever-growing rows 001–012 moved into the roll-up table in this file. Both
  READMEs state the rotation rule and where history lives, so the README no longer grows linearly with
  the Build count.

#### Fixed

- Removed all merged leftover branches: only `master` remains, with 11 `archive/*` tags preserving
  the deleted heads.
- Corrected a stale CI assertion (folded into Build 021).

#### Removed

- Duplicate contract blocks inside `README.md` (single source is now `BUILD_LOG.md`).

### Build roll-up (001–024)

| Build | Date | Milestone |
| --- | --- | --- |
| 001 | 2026-12-09 | Boot sector prints the manifesto |
| 002 | 2026-12-09 | 32-bit protected mode + C kernel entry (`CR0.PE=1`) |
| 003 | 2026-12-09 | E820 detection + 4KB paging (`CR0.PG=1`) |
| 004 | 2026-12-09 | PMM bitmap allocator + kernel heap |
| 005 | 2026-12-10 | Preemptive round-robin scheduler (PIT-driven, 3 tasks) |
| 006 | 2026-12-10 | NGFS filesystem (64KB RAM disk, full CRUD) |
| 007 | 2026-12-10 | Ring 3 user mode + `int 0x80` syscalls |
| 008 | 2026-12-12 | Process isolation: U/S paging + syscall argument validation |
| 009 | 2026-12-12 | Multi-process: independent CR3, same vaddr → different data |
| 010 | 2026-12-12 | Preemptive process scheduling: PIT preempts ring3, CR3 round-robin |
| 011 | 2026-12-13 | Interactive shell: keyboard IRQ1, `SYS_GETC/PUTC/EXEC` |
| 012 | 2026-12-13 | File I/O: `SYS_LS/CAT/WRITE` |
| 013 | 2026-12-15 | Syscall hardening, PS/2 set-1 keymap, UEFI boot (PE32+ + GOP) |
| 014 | 2026-12-15 | Process auto-respawn (deferred safe respawn, `rs=` counter) |
| 015 | 2026-12-15 | Observability: `ps`, `uptime`, per-syscall audit counters |
| 016 | 2026-12-16 | Boot banner cadence (release-only 350 ms breath, `FAST_BOOT` skip) |
| 017 | 2026-12-16 | IPC: single-slot kernel mailbox, `SYS_SEND/RECV`, `say` |
| 018 | 2026-12-17 | User heap: `SYS_BRK` demand-mapped pages, `mem` inspector |
| 019 | 2026-12-17 | Shared memory: one physical page at `0xB0000` in every process |
| 020 | 2026-12-17 | Integrated `selftest`: PMM/heap/NGFS/IPC/brk/SHM/scheduler |
| 021 | 2026-12-18 | Millisecond sleep `SYS_SLEEP` (1–5000 ms), audit slots 16→32 |
| 022 | 2026-12-23 | Address-space isolation slice — `iso` walks both CR3s / PDE0 tables / private vs. shared frames with a restored cross-space write; `selftest` 8 checks; ADR-0003 records the mechanical `Makefile` G3 hit as substantive G2 |
| 023 | 2026-12-29 | Process lifecycle closure — explicit `PS_EMPTY`/`PS_ALIVE`/`PS_EXITED` replaces `alive`; `exitbg` terminates and reclaims; `ps` three states + `lifecycle` summary; `selftest` 9 checks (ADR-0004) |
| 024 | 2026-12-29 | Process slot reuse — `process_spawn()` + `spawnbg` rebuild a `PS_EMPTY` slot into `PS_ALIVE`; `PROC LIFECYCLE` invariant generalized to `reclaimed == empty + spawned` |

### Known limitations (as of 1.0.0)

- Demo-grade address spaces: two processes share the same kernel mapping; PDE0 tables are separate
  but full isolation verification has not landed yet (in progress as phase A1).
- No VFS, no driver model, no `mmap`/`fork`/`execve`.
- No real-hardware release; real-hardware verification blocks releases only, not PRs.
- Public wording is frozen: no "microkernel", no "isolation" claims until independent address
  spaces, IPC and crash-restart are all verified.
