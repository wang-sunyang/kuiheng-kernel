# ADR-0004：进程主动退出与资源回收（阶段 A 生命周期闭环）

- 状态：提议（待维护者定稿）
- 日期：2026-12-29
- 关联 Build / PR：Build 023 / 待建分支 `feat/process-lifecycle-closure`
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
| 「进程无法让进程正常结束」 | 表述需精确：**有编号、有声明、无实现**。`SYS_EXIT` 的 ABI 面存在，生命周期不存在 | `src/syscall.c:826` |

`SYS_EXIT` 的当前实现是一段空壳：

```c
case SYS_EXIT:
    /* The assembly stub handles the actual ring3->ring0 return.
     * We simply mark the current task as finished here. */
    return 0;
```

注释声称「mark the current task as finished」，但**没有任何状态被标记**——没有置 `alive=0`、没有登记 `exited`、没有触发回收。头文件承诺「do not return」，实现却正常返回。

### 1.2 崩溃路径的回收是不完整的

`src/process.c` 的 `process_kill_current()` 只做了一件事：

```c
if (me->private_phys) {
    pmm_free_page((void *)(unsigned long)me->private_phys);
    me->private_phys = 0;
}
```

私有物理页交还了 PMM，但：

- 该进程的页目录页与 PDE0 指向的页表页**未释放**；
- 内核栈槽位**未释放、未标记可复用**；
- `respawn_pending` 立即安排重生，所以泄漏被掩盖成「常驻占用」。

单次崩溃泄漏 2 个页表页。Build 014 的验收只看 `rs=1` 与计数恢复，不看页数，因此这个问题在 014–022 期间一直不可见。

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

## 二、决策

为已声明的 `SYS_EXIT` 补上生命周期：进程主动请求结束 → 状态标为 `EXITED` → 延迟到下一调度 tick 由内核回收全部资源 → 内核栈槽标记可复用。**不在 syscall 返回路径上立即回收。**

### 2.1 决策要点

1. **复用编号 2，不新增 syscall**。`SYS_EXIT` 的编号与 `EBX = exit code` 参数面保持不变；改动只发生在实现层。头文件注释「do not return」自此成为被实现的约定。
2. **新增 `EXITED` 状态，保留 `alive` 兼容性**。`alive` 字段被 Build 014 的重生逻辑与 `iso`/`ps` 探针大量引用，直接改写语义会牵连 014。做法是新增 `state`（`ALIVE` / `EXITED` / `EMPTY`）并令 `alive = (state == ALIVE)` 保持只读等价，014 的判断不变。
3. **回收延迟到下一调度 tick**。`SYS_EXIT` 只做「置 `EXITED` + 选下一个可运行进程 + 返回其帧」，与 014 崩溃路径的帧形状处理保持一致；真正的 `space_destroy()` 在下一次 `process_schedule()` 入口执行，此时已不在该进程的栈上。
4. **抽出 `space_destroy()`，固定释放顺序**：遍历该 CR3 下所有 PDE/PTE → 释放私有物理页 → 释放页表页自身 → 内核栈槽标 `reusable` → 清 TSS / last-CR3 残留指针。顺序不可颠倒：先释放页表再访问会踩空，先清 CR3 再释放会让页表页失去可达路径。
5. **与 Build 014 共用回收函数，但状态转移分开**。崩溃入口仍走 `respawn_pending`（重生），退出入口**不安排重生**。两条入口不合并，只共享 `space_destroy()`。
6. **栈槽 `reusable` 不等于立即可任意复用**。复用前必须确认该槽位不再是 `RESET` 路径的 last-CR3 引用，否则下一次中断会取到旧栈帧。本 Build 采取保守策略：标记 `reusable` 并计入 `stack_slots_free`，复用仅发生在「新进程初始化」这一条路径上。

### 2.2 状态与回收时序

```text
                     SYS_EXIT(2)                      下一调度 tick
  ALIVE  ───────────────────────────►  EXITED  ──────────────────────►  EMPTY
    ▲                                     │                              │
    │                                     │ 不重生                        │ 栈槽 reusable
    │                                     ▼                              ▼
    │                              仍占槽位但不调度                可被新进程初始化取用
    │
    └──────────── 崩溃（014）：ALIVE ──► EMPTY ──►respawn_pending──► ALIVE（rs+1）
```

关键区别：崩溃会重生，退出不会。两者都会在 `EMPTY` 之前经过 `space_destroy()`。

### 2.3 可观测口径

| 观测点 | 输出 | 说明 |
| --- | --- | --- |
| `stats` | `exited=` / `reclaimed=` / `stack_slots_free=` | 三个新计数，随回收推进递增 |
| `iso <已退出 PID>` | `space: destroyed` | 必须与「PID 不存在」分支区分，否则 022 的证据链退化 |
| `selftest` | 第 9 项 `PROCESS EXIT/RECLAIM` | 自包含：spawn → exit → 回收 → 比对 PMM 空闲页净变化 |
| `ps` | `EXITED` 状态可见 | 便于人工观察中间态 |

`selftest` 第 9 项必须自包含、不与第 8 项共享副作用——这是 Build 020 定下的「无副作用」原则，不能为省事复用 022 探针留下的状态。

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
- **可观察行为**：`help` / `ver` 文案更新；新增 `exit` 命令；`stats` 增三项计数；`iso` 增 `destroyed` 分支；`selftest` 从 8 项变 9 项。属 G2，需 Build 号与 `BUILD_LOG.md` 契约块。
- **验证**：不新增 `tools/verify/**` 脚本。双路径引导沿用 `tools/verify/boot_verify.py` 与既有 CI；PMM 净变化为 0 属机器可判定指标，但当前依赖人工读取 `stats`，是否脚本化留给后续。

## 五、迁移与回滚

- **迁移步骤**：无。纯增量——旧命令、旧 ABI、旧镜像布局保持可用；未调用 `SYS_EXIT` 的路径行为完全不变。
- **回滚方式**：revert 该 PR 的 squash 提交。回滚后 `SYS_EXIT` 恢复为空壳，`EXITED` 状态与 `stack_slots_free` 计数消失，`selftest` 回到 8 项，`iso` 的 `destroyed` 分支消失，`BUILD_LOG.md` 的 Build 023 契约块一并回退。
- **回滚后需重新验证**：BIOS/UEFI 双路径引导、`selftest` 全 8 项、`iso` 8 项证据、`ver` 文案、崩溃重生 `rs=` 计数仍正常递增（确认 014 未受影响）。

## 六、验证记录

本 ADR 是决策文件，写定时**尚无代码改动**，因此本节不预填任何通过结论。

| 命令 / 观测 | 预期结果 | 状态 |
| --- | --- | --- |
| `make STRICT=1` | 通过，无警告（`-Wall -Wextra -Werror`） | 待实施后填写 |
| 两次独立构建 `kernel.bin` sha256 | 一致（沿用 Build 016 口径） | 待实施后填写 |
| `stat build/kuiheng.img` | 66048 B | 待实施后填写 |
| `stat build/kernel.bin` | ≤ 65536 B | 待实施后填写 |
| `nm -n build/kernel.elf` 段边界 | 与 master 基线比对，记录是否漂移 | 待实施后填写 |
| `spawn` → 退出 → 状态行 | 出现 `exited=1 reclaimed=1` | 待实施后填写 |
| `stats` | 新增三项计数，数值符合预期 | 待实施后填写 |
| `iso <已退出PID>` | `space: destroyed`，shell 存活 | 待实施后填写 |
| 起停 20 次后 PMM 空闲页 | **净变化 = 0**（本 Build 唯一硬指标） | 待实施后填写 |
| `selftest` | 9/9 通过 | 待实施后填写 |
| QEMU BIOS/MBR + UEFI/GOP 双路径 | 均启动通过 | 待实施后填写 |

## 七、遗留

- **并发退出未覆盖**：单核、无抢占，两次退出不可能同时发生，「退出中」的互斥只靠调度语义保证。已登记为 `docs/tech-debt.md` 的 TD-18。
- **退出码已声明但无消费者**：`SYS_EXIT` 的参数 `EBX = exit code` 会随进程消失，没有 `wait` 就没有读取者。已登记为 `docs/tech-debt.md` 的 TD-19。
- **栈槽复用不清零**：复用前不清零旧内核栈内容，拓扑上不可达，但未加防护。
- **真机验证**：继承 TD-1，本 Build 不改变该状态。
- **截图**：若 TD-9 的自动截图未先落地，本 Build 仍由维护者手拍；缺图需在 README 与 TD-9 同步登记。
- **本决策的关联声明**：初版草稿曾误引 TD-1（「真实硬件验证未完成」，与本决策无关），已改为关联 Build 014 / 022 与 ADR-0003；草稿中「新增 `SYS_EXIT`，取下一个未占用编号」的表述亦已按 `src/syscall.h:20` 的实际声明修正为「复用编号 2」。

## 八、需同步的文档清单

| 文件 | 需做的改动 | 依据 |
| --- | --- | --- |
| `BUILD_LOG.md` | 新增 `#### Build 023 — 进程生命周期闭环` 契约块（主题/验收/已知限制/不包含） | 唯一机读事实源，Build 013 起每 Build 必含三行 |
| `src/syscall.h` | `SYS_EXIT` 注释补全「本 Build 起真正不返回，参数为退出码，无消费者」 | 与实现对齐 |
| `docs/tech-debt.md` | 新增 TD-18（并发退出未覆盖）、TD-19（退出码无消费者）；本 ADR 同一 PR 已登记 | 现有最大 TD-17 |
| `README.md` | Build 滚动窗口推进到 022/023；架构阶段区间同步 | 曾出现 TD-15/TD-16 同类过期 |
| `docs/adr/` 索引文件 | **无需改动**——已核实该目录只有 `0001`、`0002`、`0003` 与 `_template.md`，不存在 README 类索引 | `docs/adr/` 目录清单 |

> 说明：本文档写入 `docs/adr/0004-process-exit-and-reclaim.md`，编号递增不复用，命名遵循 `docs/adr/_template.md` 的短横线小写规则。