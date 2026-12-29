# ADR-0004：进程主动退出与资源回收（阶段 A 生命周期闭环）

- 状态：提议（待维护者定稿）
- 日期：2026-12-29
- 关联 Build / PR：Build 023 / 分支 `feat/process-lifecycle-closure`
- 关联决策：ADR-0003（地址空间隔离最小可验证切片）、Build 014 契约「不包含」声明
- 决策者：维护者

## 一、背景

`BUILD_LOG.md` 中 Build 014 的「不包含」写了一行：

> 用户态主动退出/回收（无 SYS_EXIT 生命周期）。

这是当时为控制自愈主题范围所做的主动留白，不是遗漏。Build 022 又把「每个进程有独立页表」从代码断言变成了运行时证据（`iso` 探针 + `selftest` 第 8 项，共 8 项检查）。

现在的状态是：系统能创建进程、隔离地址空间、崩溃后自愈重生，但**进程无法正常结束**。让进程消失的唯一途径是崩溃，回收路径与异常路径完全耦合。

### 1.1 事实源核对：草稿与代码的三处不符

本 ADR 的初版草稿基于文字描述写成，定稿前逐条回查事实源，发现三处与代码不一致，此处显式修正，避免把错误假设写进决策。

| 草稿表述 | 事实源核对结果 | 依据 |
| --- | --- | --- |
| 「新增 `SYS_EXIT`，不占用已发布编号」 | **错误**。编号 `2` 早已占用并在头文件中声明 | `src/syscall.h:20`：`#define SYS_EXIT 2  /* EBX = exit code - do not return */` |
| 「关联 `docs/tech-debt.md` TD-1」 | **错误**。TD-1 是「真实硬件验证未完成」，与本决策无关 | `docs/tech-debt.md:7` |
| 「进程无法让进程正常结束」 | 表述需精确：**有编号、有声明、无实现**。`SYS_EXIT` 的 ABI 面存在，生命周期不存在 | `src/syscall.c` 的 `case SYS_EXIT`（不可达，见 1.4） |
| 「`src/syscall.c:826` 附近 `case SYS_EXIT` 只是空壳 `return 0`」 | **方向对、落点错**。该分支**根本不可达**：`syscall_stub` 在调 `syscall_dispatch` 之前就把 `SYS_EXIT` 截走了。真正的改点在汇编 `.do_exit` | `src/syscall_asm.asm`：`cmp esi, 2 / je .do_exit` |

`SYS_EXIT` 的 `case` 分支在当前代码里长这样：

```c
case SYS_EXIT:
    /* The assembly stub handles the actual ring3->ring0 return.
     * We simply mark the current task as finished here. */
    return 0;
```

注释声称「mark the current task as finished」，但**没有任何状态被标记**——没有置 `alive=0`、没有登记 `exited`、没有触发回收。头文件承诺「do not return」，实现却正常返回。

更准确的说法是：这段代码**从来不会被执行**。`syscall_stub` 在分发前就把它拦掉了，详见 1.4 的 D1。所以「标记没做」不是遗漏，而是「压根没走到」。

### 1.2 崩溃路径的回收是「为重生服务的重置」，不是「回收」

`src/process.c` 的 `process_kill_current()` 释放私有页后立刻挂上重生：

```c
if (me->private_phys) {
    pmm_free_page((void *)(unsigned long)me->private_phys);
    me->private_phys = 0;
}
respawn_pending = dead;          /* 延迟重生，别在自家栈上 reset */
```

到了下一次 `process_timer_tick()`，`process_reset()` 会再把该槽位的私有页与
`heap_pages[]` 一起交还 PMM，然后重新建帧、推回 `ALIVE`。所以**PMM 层面并不泄漏**——
但这套动作的语义是「清零后复活」，不是「结束并让出槽位」。由此产生三个真实缺口：

- 没有任何**稳定终态**能表达「这个槽位空出来了」：`alive` 只有 0/1，0 只存在一个 tick 的窗口内；
- 内核栈槽位没有「空闲」这一说，`saved_esp` 恒被重建；
- 让进程消失的唯一途径是崩溃，而崩溃必然重生——**系统无法让一个进程真正结束**。

> 更正（实施期核对）：本节初稿写过「单次崩溃泄漏 2 个页表页」。该结论**不成立**——
> `pd[1024]` / `pt[1024]` 是 `spaces[]` 的内嵌静态数组（落在内核 `.bss`），不是 PMM
> 分配的页，不存在「没 free 所以泄漏」。详见 1.4 的 D2。真正缺的是终态与语义，
> 不是物理页回收。

### 1.3 为什么这次必须写 ADR

| G3 关注项 | 本改动是否触及 |
| --- | --- |
| `int 0x80` ABI 编号与参数 | 否。`SYS_EXIT=2` 已在表内，不新增条目、不改编号序列 |
| `int 0x80` 返回码约定 | **是**。`SYS_EXIT` 从「空壳返回 0」变成「不返回」，首次真正执行头文件声明的语义 |
| 内存布局（`0x10000` / `0x90000` / `0xB0000` / 恒等映射） | 否 |
| 引导协议（`src/bootinfo.h`、`_kernel_entry` 约定、双路径汇合） | 否 |
| 镜像规格（66048 B / 128 扇区 / `kernel.bin` ≤ 65536 B） | 否。**本决策不新增源文件**，不改 `Makefile` |
| 构建工具链 | 否 |
| 增加/移除引导路径 | 否 |

结论：实质分级为 **G2**（新增 `exit` 命令、`stats` 新计数、`selftest` 第 9 项、`iso` 的 `destroyed` 分支，均属可观察行为变化），但因为它首次确定一条 ABI 返回约定的语义，并引入新的栈槽生命周期，**主动按 G3 体例出本 ADR**。

同时明确一个实现约束：`space_destroy()` **并入 `src/process.c`**，不新建源文件。理由有二——一是它只操作 `spaces[]` 内部状态，与 `process.c` 同一职责；二是新建 `.c` 必须改 `Makefile`，会被 `scripts/check-changeset.sh` 的 `G3_PATHS` 机械命中，把一个语义决策伪造成构建变更。

> **决策确认**：维护者已于 2026-12-29 确认采纳该实现约束（不新增源文件）。若日后改为独立文件，本节结论作废，须按 G3 完整流程重写并补镜像段边界实测。

### 1.4 实施期二次核对：六处偏差与三处决议

ADR 定稿入库（PR #33）后，实施前按 A.4 逐文件回读源码，又发现六处与本文件表述不符。
维护者于 2026-12-29 就三项待决问题给出决议，本节把偏差与决议一并固定，后续按此实施。

| 编号 | 本文件原表述 | 实施期核对结果 |
| --- | --- | --- |
| **D1**（重大） | 「`src/syscall.c` 的 `case SYS_EXIT` 只是空壳」 | `syscall_stub` 在 `call syscall_dispatch` 之前就 `cmp esi, 2 / je .do_exit` 截走了 `SYS_EXIT`，该 `case` **永不可达**。`.do_exit` 执行 `mov esp, 0x90000 / jmp kernel_resume_after_user`，走的是 Build 009 的单进程残留路径（`next_process` 依次 launch），**不认识 `spaces[]`**，既无状态标记、无回收、也无退出码。铁证：`cmd_stats` 的 `EXIT` 审计槽恒为 0（计数在 `syscall_dispatch()` 内自增，而它从不进来）。**真正的改点是汇编 `.do_exit` + C 侧 `process_exit_current()`，不是补那个 case。** |
| **D2** | 「释放页表页自身」「该进程的页目录页与页表页未释放」 | `struct process_space` 的 `pd[1024]` / `pt[1024]` 带 `__attribute__((aligned(4096)))`，是 `spaces[MAX_PROCESSES]` 的**内嵌静态数组**，落在内核 `.bss`，不由 PMM 分配。需要交还 PMM 的只有 `private_phys` 与 `heap_pages[USER_HEAP_MAX_PAGES]`。回收顺序改为：**私有页 → 堆页 → 清 pd/pt 内容 → 清 `saved_esp` → 标 `PS_EMPTY`**。`pmm_free_page()` 只对前两项调用。 |
| **D3** | 「`selftest` 第 9 项自包含：spawn → exit → 回收 → 比对 PMM 空闲页净变化 0」 | `MAX_PROCESSES = 2`，启动即两槽常驻（proc1 shell + proc2 后台），**不存在第 3 个空槽**，无法「临时占一个槽再退出」。第 9 项改为断言**任何状态下都成立的不变量**（见 2.3）。真退出路径由 `tools/verify/boot_verify.py` 发命令驱动验收。 |
| **D4** | 「`stats` 增 `exited=` / `reclaimed=` / `stack_slots_free=`」 | `cmd_stats()` 打印的是 `syscall_counts[SYSCALL_AUDIT_SLOTS]`（Build 015 syscall 审计表），进程计数混进去语义会串，且 `EXIT` 槽已被 D1 永久钉死为 0。改放 `ps` 末尾汇总行（见 Q2）。 |
| **D5** | 「`iso <已退出 PID>`」「`ps` 显示 `EXITED`」 | `cmd_iso(void)` 零参数，需新增参数解析与非法参数分支；`cmd_ps` 原本只有 `R` / `D` 二态，需扩为 `R` / `X` / `-` 三态才能看见 `PS_EXITED` 与 `PS_EMPTY`。 |
| **D6** | 「不新增 `tools/verify/**` 脚本」 | 属实，但原计划要给 `boot_verify.py` 加 `--command/--expect-output` 并**改 `verify.yml` 调用**——那会触发 `Workflows: Read and write` 权限。实测 `tools/verify/hmp.py` 已具备 `sendkey()` / `type()` / `text()` / `wait_for()` / `shot()`（真 PS/2 键盘事件 + VGA 文本回读），只改 `boot_verify.py`（在 `tools/**`）即可驱动命令与断言，**不动 workflow**。 |

维护者决议（2026-12-29）：

| 决议 | 问题 | 结论 |
| --- | --- | --- |
| **Q1** | 是否加一条用户可见命令让 proc2 主动退出，以便验证「退出 → 回收」 | **加**。新增 `exitbg`（无参数，作用于 proc2），走 `process_terminate()` 而非 `SYS_EXIT`——`exitbg` 由 shell（proc1）执行，退的是别人，所以回收可以**当场**完成，正好演示 `reclaimed=1` 与 `iso 2 → space: destroyed`。 |
| **Q2** | 三项进程计数放哪（`stats` 已被 syscall 审计占用） | **放 `ps` 末尾汇总行**，格式 `lifecycle: exited=N reclaimed=N stk_free=N/2`。 |
| **Q3** | 本文档 D1/D2 表述修正随 Build 023 同 PR，还是单独文档 PR | **同 PR**。理由是错的是已入库决策文档的事实描述，分开推会留下一份「已接受但写着错事实」的文档。状态仍保持「提议（待维护者定稿）」，不由本 PR 自行升格。 |

## 二、决策

为已声明的 `SYS_EXIT` 补上生命周期：进程主动请求结束 → 状态标为 `EXITED` → 延迟到下一调度 tick 由内核回收全部资源 → 内核栈槽标记可复用。**不在 syscall 返回路径上立即回收。**

### 2.1 决策要点

1. **复用编号 2，不新增 syscall**。`SYS_EXIT` 的编号与 `EBX = exit code` 参数面保持不变；改动只发生在实现层。头文件注释「do not return」自此成为被实现的约定。
2. **新增 `PS_EXITED` / `PS_EMPTY` 状态，`alive` 降级为派生值**。`alive` 被 Build 014 的重生逻辑与 `iso` / `ps` 探针引用，直接改写语义会牵连 014。做法是新增 `enum proc_state`（`PS_EMPTY` / `PS_ALIVE` / `PS_EXITED`）作为**唯一真源**，`struct process_space` 里删掉 `alive` 字段，内部一律走 `ps_alive()`；`struct proc_info.alive` 保留为 `state == PS_ALIVE` 的只读派生值，于是 014 的判断与 selftest 第 6 项都不改一行。
3. **回收延迟到安全栈上执行**。`process_exit_current()` 只做「置 `PS_EXITED` + 记退出码 + `exited+1` + 挂 `reclaim_pending` + 选下一个 `PS_ALIVE` 返回其 `saved_esp`」，与 014 崩溃路径的帧形状处理保持一致；真正的 `space_destroy()` 在两个安全入口执行：`process_timer_tick()`（此时已在下一个进程的栈上）与 `kernel_resume_after_user()`（此时已在 0x90000 干净栈上）。
4. **抽出 `space_release_pages()` + `space_destroy()`，固定释放顺序**：**私有页 → 堆页 → 清 pd/pt 内容 → 清 `saved_esp` → 标 `PS_EMPTY`**（D2 更正）。`pd[]` / `pt[]` 是内嵌数组、不是 PMM 页，所以「释放」在这里是「写 0 清内容」而不是 `pmm_free_page()`；`pmm_free_page()` 只作用于 `private_phys` 与 `heap_pages[]`。顺序仍有约束：先解除 PT 里的悬挂映射再 free 物理页，避免留下指向已释放页的 PTE。
5. **与 Build 014 共用回收函数，但状态转移分开**。崩溃入口仍走 `respawn_pending`（重生），退出入口**不安排重生**。两条入口不合并，只共享 `space_destroy()`。
6. **`PS_EMPTY` 不等于立即可任意复用**。回收后 `saved_esp` 已清 0，任何调度路径都不会再选中它（`ps_alive()` 为假）。本 Build 采取保守策略：只标记 `PS_EMPTY` 并计入 `stk_free`，**实际复用仅发生在 `process_reset()` 这一条路径上**（即首个空闲槽被新进程初始化取用），不做动态回收复用。

### 2.2 状态与回收时序

```text
                     exitbg / process_terminate        （目标不是自己）
  PS_ALIVE ────────────────────────────────────────────► PS_EMPTY   ← 当场回收
      │                                                      ▲
      │  SYS_EXIT(2) -> 汇编 .do_exit                        │
      │      -> process_exit_current()                       │
      ▼                                                      │
  PS_EXITED ── reclaim_pending ──► timer tick / k_resume ────┘
      │
      │  #PF / #GP -> process_kill_current()
      │      -> respawn_pending -> process_reset()
      ▼
  PS_ALIVE（rs+1，不回收）
```

关键区别：崩溃会重生，退出不会。主动退出走 `reclaim_pending` 到 `PS_EMPTY`；
崩溃同一位置置 `PS_EXITED`，但挂的是 `respawn_pending`，下一 tick 直接 `process_reset()`
回到 `PS_ALIVE`，并让 `respawns++`。两个 pending 变量互斥，不会同时生效。

注意 `exitbg` 走的 `process_terminate()` **当场回收**：它由 shell（proc1）执行，目标是 proc2，
我们并不站在 proc2 的栈上，所以不必等 tick。这正是它能立刻给出 `reclaimed=1` 的原因。

### 2.3 可观测口径

| 观测点 | 输出 | 说明 |
| --- | --- | --- |
| `ps` 末尾汇总行 | `lifecycle: exited=N reclaimed=N stk_free=N/2` | 三项计数（**Q2 决议：放这里，不放 `stats`**）。`exited` 是进入 `PS_EXITED` 的次数（含崩溃），`reclaimed` 是完成回收的次数，`stk_free` 是当前 `PS_EMPTY` 槽数 |
| `ps` 状态列 | `R` / `X` / `-` | `R` = 可调度，`X` = 已退出待回收，`-` = 槽位空闲（D5 更正，原为 `R` / `D` 二态）；另增 `XC` 列显示退出码，崩溃显示 `--` |
| `iso <已退出 PID>` | `space: destroyed` | 与「PID 不存在」分支区分，否则 022 的证据链退化（D5 更正：`cmd_iso` 已支持可选 PID 参数） |
| `exitbg` | `proc2 -> PS_EXITED, space reclaimed` + 三项计数 | **Q1 决议新增命令**。走 `process_terminate()`，目标是别的进程，回收当场完成 |
| `selftest` | 第 9 项 `PROC LIFECYCLE` | 受 D3 约束**不做**「spawn → exit → 回收 → PMM 净变化 0」，改为断言结构性不变量：① `alive == (state == PS_ALIVE)` 且两个只读视图（`process_info` / `process_lifecycle_info`）不分叉；② 任一 `PS_EMPTY` 槽的 `private_phys` / `heap_pages_used` / `saved_esp` 全为 0；③ 任一 `PS_ALIVE` 槽 `saved_esp` 非 0；④ `reclaimed == PS_EMPTY 槽数` 且 `exited >= reclaimed`；⑤ 探针前后 `pmm_free_pages()` 不变。真退出路径由 `tools/verify/boot_verify.py` 用 `exitbg` / `iso 2` 驱动验收。 |

`selftest` 第 9 项必须无副作用、不与第 8 项共享状态——这是 Build 020 定下的原则。第 9 项只读
`spaces[]` 与 PMM 计数，不改任何映射、不调度、不分配。

## 三、备选方案

| 方案 | 优点 | 代价 | 未采用原因 |
| --- | --- | --- | --- |
| A. 在 `SYS_EXIT` 内立即回收 | 实现最短，无中间态 | 回收时正站在该进程内核栈上，释放自己的栈等于当场踩空；且页表页释放后 CR3 仍指向它 | 结构性不可行 |
| B. 延迟到下一 tick 回收（**采纳**） | 与单核不可抢占语义一致；回收发生在安全栈上；实现面最小 | 引入 `EXITED` 中间态，所有「存在即可调度」的假设需复查 | 采纳 |
| C. 只做 `kill`，不做 `exit` | 不需要进程主动配合 | 仍需同一套回收逻辑，却缺少「主动结束」语义，把基座留给别人；且 `kill` 需要进程间权限模型 | 等于把问题推给后续 Build |
| D. `exit` 同时提供退出码给父进程 | 语义完整，贴近用户直觉 | 需要进程树与父子关系，当前无父进程概念可挂 | 本 Build 范围外，已在「不包含」声明 |
| E. 新占用一个编号（如 `SYS_TERMINATE 16`），保留 `SYS_EXIT 2` 空壳 | 不动既有声明 | 浪费编号、与头文件既有注释冲突、留下两个语义重叠的入口 | 违反「编号递增不复用」与最小改动原则 |

## 四、影响

- **架构边界**：不改变 `docs/architecture-boundaries.md` 的依赖方向。`space_destroy()` 属内核核心层内部函数，只依赖 `pmm.h`，不新增跨层依赖。
- **ABI**：`SYS_*` 编号序列、参数个数与含义均不变。变更点是 `SYS_EXIT` 的返回行为由「返回 0」变为「不返回」，这本身就是头文件早已声明的约定。`src/syscall.h` 仅注释补全，不新增宏。
- **构建链**：不新增目标文件、不改 `Makefile`、不引入依赖。镜像应保持 66048 B、`kernel.bin` ≤ 65536 B；段边界是否漂移需在实施后实测并回填第六节。
- **可观察行为**：`help` / `ver` 文案更新；新增 `exitbg` 命令（Q1 决议，原稿写的 `exit` 是「退自己」，与验收需求不符）；`ps` 增 `R`/`X`/`-` 三态、`XC` 退出码列与末尾 `lifecycle` 汇总行（Q2 决议，原稿写的「`stats` 增三项」被 D4 否决）；`iso` 增可选 PID 参数与 `destroyed` 分支；`selftest` 从 8 项变 9 项。属 G2，需 Build 号与 `BUILD_LOG.md` 契约块。
- **验证**：不新增 `tools/verify/**` 脚本文件，但**修改** `tools/verify/boot_verify.py`（D6）：用已有 `hmp.type()` / `wait_for()` 发 `selftest` / `exitbg` / `ps` / `iso 2` 并断言，**不动 `verify.yml`**，因此不需要 `Workflows: Read and write` 权限。双路径引导沿用既有 CI。

## 五、迁移与回滚

- **迁移步骤**：无。纯增量——旧命令、旧 ABI、旧镜像布局保持可用；未调用 `SYS_EXIT` 的路径行为完全不变。
- **回滚方式**：revert 该 PR 的 squash 提交。回滚后 `SYS_EXIT` 恢复为空壳，`EXITED` 状态与 `stk_free` 计数消失，`selftest` 回到 8 项，`iso` 的 `destroyed` 分支消失，`BUILD_LOG.md` 的 Build 023 契约块一并回退。
- **回滚后需重新验证**：BIOS/UEFI 双路径引导、`selftest` 全 8 项、`iso` 8 项证据、`ver` 文案、崩溃重生 `rs=` 计数仍正常递增（确认 014 未受影响）。

## 六、验证记录

分两段：**构建期指标**在本地沙箱实测（gcc 14.2.0 + nasm 2.16.03，**不等同 CI 的 gcc-12**，
故 sha 不作跨环境判据）；**运行期指标**需 QEMU，本地沙箱无 QEMU，由
`tools/verify/boot_verify.py` 的运行期结论全部来自 CI 实跑（见 6.2），不预填未跑过的项。

### 6.1 构建期（本地已实测）

| 命令 / 观测 | 预期结果 | 实测结果 | 状态 |
| --- | --- | --- | --- |
| `make STRICT=1` | 通过，无警告（`-Wall -Wextra -Werror`） | 通过，0 warning | ✅ |
| 两次独立构建 `kernel.bin` sha256 | 一致 | `9fa6e0d0f9909c176bcf98cac1494186599dc571783d204a87cca37bb2a5c75e`（两遍一致） | ✅ |
| 两次独立构建 `kuiheng.img` sha256 | 一致 | `6fa1f4d69bc24060c4da43810cd5cf9276b956e7ca0676342bbd7a1d4f5b7f76`（两遍一致） | ✅ |
| `stat build/kuiheng.img` | 66048 B | 66048 B | ✅ |
| `stat build/kernel.bin` | ≤ 65536 B | 49319 B（余量 16217 B） | ✅ |
| 引导扇区容量 | `KERNEL_SECTORS = 128` 扇区够装 | 49319 B = 97 扇区 < 128 | ✅ |
| `nm -n build/kernel.elf` 段边界 | 与 master 基线比对，记录漂移 | 见下 | ✅ |

段边界（master `77c2f99b` → 本 PR）：

| 符号 | master 基线 | 本 PR | 漂移 |
| --- | --- | --- | --- |
| `kh_user_text_start` | 0x19000 | 0x1b000 | +0x2000 |
| `kh_user_text_end` | 0x1915c | 0x1b15c | +0x2000 |
| `kh_user_data_start` | 0x1a000 | 0x1c000 | +0x2000 |
| `kh_user_data_end` | 0x1a0a7 | 0x1c0a7 | +0x2000 |
| `_kernel_end` | 0x4c000 | 0x4e000 | +0x2000 |

漂移原因是 `ver` 文案加长（`+ lifecycle`）与生命周期实现代码。`_kernel_end = 0x4e000`
仍远低于 `PROC_PRIVATE_VADDR = 0x60000`（余量 0x12000 = 72 KB），私有页**不会**落到内核
`.bss` 上；`0x80000` / `0x81000` 内核栈与 `0x94000` 用户栈均未被侵占。段边界数值仅作记录，
`verify.yml` **未**硬编码这些符号，不构成 CI 判据。

### 6.2 运行期（CI 首跑实测）

口径：GitHub Actions `verify.yml`（commit `6ffb2fb`，run 52530078361）与 `change-policy.yml`（run 52530078363），
四个 check 全部 success；BIOS 与 UEFI 两条引导路径均跑过 `tools/verify/boot_verify.py`。
下方「实测结果」一列抄自 job 日志与整屏 dump，不是设计意图。

| 命令 / 观测 | 预期结果 | 实测结果 | 状态 |
| --- | --- | --- | --- |
| `selftest` | 9/9 通过（第 9 项 `PROC LIFECYCLE`） | `RESULT: 9 passed, 0 failed`，`FAIL` 行 0 条 | ✅ |
| `exitbg` → `ps` 汇总行 | `reclaimed=1`、`stk_free=1/2`、`exited>=1` | `exited=2 reclaimed=1 stk_free=1/2`（`exited=2` 含 `killbg` 那次崩溃） | ✅ |
| `ps` 中 proc2 状态列 | `-`（`PS_EMPTY`） | 状态列 `-`，`XC` 列保留退出码 | ✅ |
| `iso 2` | `state=EMPTY` + `space: destroyed` | 两行均出现，且 shell 继续响应 | ✅ |
| `exitbg` 之后 shell 存活 | `uname` 仍回 `kuiheng`，无 `KERNEL PANIC` | `uname` → `kuiheng`，无 panic | ✅ |
| `killbg` 回归 | `#PF(v=0e)` 恰好 1 次、`#GP` 0 次、`rs=` 正常递增 | `v=0e=1`、`v=0d=0`、`#DF` 0 次、无 triple fault | ✅ |
| 起停 20 次后 PMM 空闲页 | 净变化 = 0 | **未实测**。D3 更正后该场景不在 selftest 内，改由第 9 项⑤「探针前后 `pmm_free_pages()` 不变」覆盖单次回收；20 次起停仍需手动复跑 | ⚠️ 未覆盖 |
| QEMU BIOS/MBR + UEFI/GOP 双路径 | 均启动通过 | `boot bios dev and release`、`boot uefi dev` 两个 job 均 success | ✅ |

首跑暴露的一个验收脚本缺陷（已在本 PR 修掉，记录备查）：`ps` 的断言原先用 `wait_for('lifecycle:')` 作锚点，
而 `exitbg` 自身也会打印同一格式的汇总行，于是等待在 `ps` 执行前就被上一屏命中，取到的文本里没有进程表，
导致「proc2 显示 `-`」误判失败。改为以 ps 独有的表头 `PID  ST  SWITCH` 为锚点，并从锚点行切出 ps 段文本再断言。
这不是内核行为问题——同一屏的 `state=EMPTY` / `space: destroyed` 当时已经 PASS。


## 七、遗留

- **并发退出未覆盖**：单核、无抢占，两次退出不可能同时发生，「退出中」的互斥只靠调度语义保证。已登记为 `docs/tech-debt.md` 的 TD-18。
- **退出码已声明但无消费者**：`SYS_EXIT` 的参数 `EBX = exit code` 会随进程消失，没有 `wait` 就没有读取者。已登记为 `docs/tech-debt.md` 的 TD-19。
- **槽位复用路径本 Build 未实跑**（D3 引出）：`MAX_PROCESSES = 2`，启动后两槽全占，`process_terminate()` 腾出的 `PS_EMPTY` 槽没有任何「再创建进程」的入口去消费它。因此「回收 → 复用」的完整闭环在本 Build 只由 `selftest` 第 9 项的结构不变量与 `stk_free` 计数间接佐证，**缺少真跑一次复用的证据**。扩大 `MAX_PROCESSES` 或加进程创建入口属独立主题，未纳入本 Build。
- **栈槽复用不清零**：复用前不清零旧内核栈内容，拓扑上不可达，但未加防护。
- **`process_terminate()` 的权限模型缺失**：任何进程都能终止任何别的进程（当前只有 `exitbg` 一条内部命令会用它）。真正的进程间权限属「不包含」范围。
- **真机验证**：继承 TD-1，本 Build 不改变该状态。
- **截图**：若 TD-9 的自动截图未先落地，本 Build 仍由维护者手拍；缺图需在 README 与 TD-9 同步登记。
- **本决策的关联声明**：初版草稿曾误引 TD-1（「真实硬件验证未完成」，与本决策无关），已改为关联 Build 014 / 022 与 ADR-0003；草稿中「新增 `SYS_EXIT`，取下一个未占用编号」的表述亦已按 `src/syscall.h:20` 的实际声明修正为「复用编号 2」。实施期又按 1.4 的 D1–D6 二次更正，其中 D2 推翻了初稿「页表页泄漏 2 页」的结论。

## 八、需同步的文档清单

| 文件 | 需做的改动 | 依据 |
| --- | --- | --- |
| `BUILD_LOG.md` | 新增 `#### Build 023 — 进程生命周期闭环` 契约块（主题/验收/已知限制/不包含） | 唯一机读事实源，Build 013 起每 Build 必含三行 |
| `src/syscall.h` | **本次不动**。只补注释也会命中 `scripts/check-changeset.sh` 的 `G3_PATHS`，把 PR 推成 G3；G3 要求独立 PR、不得与 G2 混提。`SYS_EXIT` 不返回的实际说明写在 `src/syscall.c` 的 `case SYS_EXIT` 处 | change-policy 第一节 G3 行 |
| `docs/tech-debt.md` | 新增 TD-18（并发退出未覆盖）、TD-19（退出码无消费者）；本 ADR 同一 PR 已登记 | 现有最大 TD-17 |
| `README.md` + `README.zh-CN.md` | 已推进到 014–023（013 行轮出至 CHANGELOG 归并表），「最新 Build」说明段改为 023，双语同 PR 同步 | G2 要求 README 双语同步；曾出现 TD-15/TD-16 同类过期 |
| `docs/adr/` 索引文件 | **无需改动**——已核实该目录只有 `0001`、`0002`、`0003`、本文档 `0004` 与 `_template.md`，不存在 README 类索引 | `docs/adr/` 目录清单 |

> 说明：本文档写入 `docs/adr/0004-process-exit-and-reclaim.md`，编号递增不复用，命名遵循 `docs/adr/_template.md` 的短横线小写规则。