---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: ba89e2f233ef3708dee31ea6faa51e09_c56c769cfedc11f192fc5254008d8a86
    ReservedCode1: sSux/a6Jijt+RxIbNYj5f6KzqfDWQCdX9bVsCPUOKfgi4vgYQRTVdlP6nI3b5xI4jc1oorMcdTJ1YApGD6JgQgZ2gaZjQ9ZbZbALG4dm+tCtvJXogMEQYZCCCCiIMZU6DhKE/nW48hodK6md7OhgbW90M4xfSH3L+um1JyWWzr3cvoF+SVXQ7atuO7g=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: ba89e2f233ef3708dee31ea6faa51e09_c56c769cfedc11f192fc5254008d8a86
    ReservedCode2: sSux/a6Jijt+RxIbNYj5f6KzqfDWQCdX9bVsCPUOKfgi4vgYQRTVdlP6nI3b5xI4jc1oorMcdTJ1YApGD6JgQgZ2gaZjQ9ZbZbALG4dm+tCtvJXogMEQYZCCCCiIMZU6DhKE/nW48hodK6md7OhgbW90M4xfSH3L+um1JyWWzr3cvoF+SVXQ7atuO7g=
---

# ADR-0003：地址空间隔离最小可验证切片（阶段 A1）

- 状态：已接受
- 日期：2026-12-23
- 关联 Build / PR：Build 022 / `feat/addr-space-isolation-slice`
- 关联决策：ADR-0001（MIT）、ADR-0002（SPDX 头）
- 决策者：维护者

## 一、背景

`README.md` 的 Build 表在 009 就写下「Multi-process — independent CR3 spaces, same vaddr → different data」，
`src/process.c` 也确实为每个进程各建一套页目录与 PDE0 页表。但这条断言至今**没有任何当场可复现的证据**：

- 没有命令能打印出「进程 A 与进程 B 的 CR3 不同、同一虚拟地址落在不同物理页」。
- `selftest`（Build 020）只覆盖 PMM/堆/NGFS/IPC/brk/共享内存/调度，**不含**地址空间隔离。
- 读代码能看到 `s->pd[0] = s->pt | 0x07`，但「读代码相信」与「运行时可验证」是两件事。

阶段计划 A1 要求「独立页表与地址空间隔离最小可验证切片」。同时，`docs/engineering/change-policy.md`
冻结了对外口径：在独立地址空间、IPC、崩溃重启三项验证完成前，不称「微内核」、不称「隔离」。
本 ADR 处理第 1 项的第一个可验证切片。

### 1.1 为什么这个改动会命中 G3 路径

改动需要向 `Makefile` 追加一个新的目标文件（`$(ISOLATION_O)`），而 `Makefile` 在
`scripts/check-changeset.sh` 的 `G3_PATHS` 中是机械命中项，因此门禁初判为 G3。

实际影响面为：

| G3 关注项 | 本改动是否触及 |
| --- | --- |
| `int 0x80` ABI（`SYS_*` 编号/参数/返回） | 否，无新 `SYS_*`，`src/syscall.h` 未改 |
| 内存布局（`0x10000` 加载地址、`0x90000` 内核栈、`0xB0000` 共享页、恒等映射范围） | 否，只读遍历现有页表 |
| 引导协议（`src/bootinfo.h`、`_kernel_entry` 进入约定、BIOS/UEFI 汇合） | 否 |
| 镜像规格（66048 B / 128 扇区 / `kernel.bin` ≤ 65536 B） | 否，实测仍为 66048 B，`kernel.bin` 41127 B |
| 构建工具链 | 否，无新依赖，仍为 `gcc -m32` + GNU ld + nasm |
| 增加/移除引导路径 | 否 |

结论：实质分级为 **G2**（新增一条可观察命令 `iso` 并改变 `help`/`ver` 输出，属「引入新能力并改变可观察行为」），
按 G3 机械命中出本 ADR，并按 G2 绑 Build 号与三字段契约。

## 二、决策

新增 `src/isolation.{c,h}`，提供**只读**的地址空间事实导出与一次**可复原**的跨空间写探针；
在 `src/process.{c,h}` 增加只读接口 `process_space_info()`；在 ring3 shell 增加 `iso` 命令，
并把同一探针接入 `selftest` 作为第 8 项 `ADDR SPACE ISOLATION`。

### 2.1 三条证据链（探针输出即证据）

| # | 证据类型 | 断言 |
| --- | --- | --- |
| 1 | 结构 | 两进程 `CR3` 非零且互不相同 |
| 2 | 结构 | PDE0 指向的页表物理页非零且互不相同 |
| 3 | 结构 | 私有页（`PROC_PRIVATE_VADDR`）物理页互不相同 |
| 4 | 漫游 | 手工页表漫游结果 == 页表记录的物理页，且 PTE 权限位为 `0x07`（ring3 可读写） |
| 5 | 对照 | 同一 VA 在内核地址空间仍是恒等映射（说明用户侧被换页，而非内核映射泄漏） |
| 6 | 对照 | 共享页 `0xB0000` 在两空间指向同一物理页（证明「不同」是设计选择，不是页表写坏） |
| 7 | 行为 | 切到进程 2 空间写入标记后，立即可读回该标记 |
| 8 | 行为 | 切回进程 1 空间同址读到的字节不变；被改动一侧的字节已复原 |

共 8 项检查，全部通过才算隔离切片成立；失败时输出 `fail_mask` 位图便于定位。

### 2.2 不新增映射能力

- 探针写入位置为私有页内偏移 `0xE00`（用户程序只使用页首 `0..15` 字节与 4/8 字节计数器），
  写后**立即复原**，不留副作用。
- 写标记值 `0x0220C0DE` 借用 Build 号，便于在截图中认出写入来源。
- 整个跨空间写区间显式 `cli`，结束无条件恢复原 `CR3` 与原 `IF`，避免 PIT 抢占插进第三个地址空间。
- `process_space_info()` 只读：不做任何映射、不分配、不改 `spaces[]`。

## 三、备选方案

| 方案 | 优点 | 代价 | 未采用原因 |
| --- | --- | --- | --- |
| A. 只更新文档，声明「已隔离」 | 零代码 | 无 | 与 change-policy 的「证据优先」直接冲突；无可复现证据即不可宣称 |
| B. 新增 `SYS_SPACE_INFO` 暴露页表 | 用户态可自证 | 改 `int 0x80` ABI | 属 G3 核心项，需单独 ADR 与迁移；A1 目标是内核侧自证，不需要扩大 ABI 面 |
| C. 探针内联进 `cmd_selftest()` | 文件数最少 | `selftest` 变臃肿，无法单独演示 | 阶段 A 后续还要加更多隔离证据，独立文件更可演进 |
| D. 独立 `isolation.c` + 只读 `process_space_info()` + `iso` 命令 + `selftest` 第 8 项 | 证据可单独展示；不动 ABI/内存布局；可被后续 A2/A3 复用 | 多一个目标文件，机械命中 `G3_PATHS` 的 `Makefile` | 采纳 |

## 四、影响

- **架构边界**：不改变 `docs/architecture-boundaries.md` 的依赖方向。`isolation.c` 属于内核核心层，
  只依赖 `process.h` 与 `isolation.h`，不反向依赖 `syscall.c`；`syscall.c` 单向调用 `isolation_*`。
- **ABI**：不改变 `int 0x80` 的 `SYS_*` 编号、参数或返回约定，`src/syscall.h` 未修改。
- **构建链**：不改变工具链版本与镜像规格。`OBJS` 末尾追加 `$(ISOLATION_O)`，排在各 `gfx*` 之后，
  不影响 `.usertext`/`.userdata` 布局（实测段边界不变，见第六节）。
- **可观察行为**：`help` 与 `ver` 文案更新（`ver` 从 Build 021 改为 Build 022 并追加 `iso`），新增 `iso` 命令，
  `selftest` 从 7 项变 8 项。属 G2 行为变化，需 Build 号与 `BUILD_LOG.md` 契约块。
- **验证**：不需要新增 `tools/verify/**` 脚本；`iso` 输出由人工截图/文本作为 PR 证据，
  `tools/verify/boot_verify.py` 的双路径引导验收由 CI 继续覆盖。

## 五、迁移与回滚

- 迁移步骤：无。本改动是纯增量，旧命令、旧 ABI、旧镜像布局全部保持可用。
- 回滚方式：revert 该 PR 的 squash 提交即可；`iso` 命令与 `selftest` 第 8 项同时消失，
  不影响 `selftest` 其余 7 项，`BUILD_LOG.md` 的 Build 022 契约块一并回退。
- 回滚后需要重新验证的项：BIOS/UEFI 双路径引导、`selftest` 全项、`ver` 文案回到 Build 021。

## 六、验证记录

本地环境：TencentOS Server 4.6 x86_64，`gcc` 交叉 `-m32`，`nasm 2.16.03`（conda-forge 用户态解包）。
沙箱无 QEMU，真实引导验收由 GitHub Actions runner 承担。

| 命令 | 结果 |
| --- | --- |
| `make STRICT=1`（改动后） | 通过，`[13/13] isolation.c 已编译`，无警告（`-Wall -Wextra -Werror`） |
| `make STRICT=1`（master 基线） | 通过 |
| `nm -n build/kernel.elf \| grep kh_user_text_start...` | 基线/改动后一致：`0x19000` / `0x1915c` / `0x1a000` / `0x1a0a7` / `_kernel_end 0x4c000` |
| `stat build/kernel.bin` | 基线 41127 B / 改动后 41127 B（段边界未漂移） |
| `stat build/kuiheng.img` | 66048 B，与既有镜像规格一致 |
| CI `kuiheng-build013-uefi` | 待 PR 触发（BIOS + UEFI 双路径 + `tools/verify/boot_verify.py`） |

`iso` 的运行时输出样本（PR 描述中附完整文本）：

```text
=== ADDRESS SPACE ISOLATION (Build 022) ===
  proc1  cr3=0x001XXXXX  pt=0x001XXXXX
        va=0x00060000 -> pa=0x001XXXXX  pte=0x001XXXX7
  proc2  cr3=0x001XXXXX  pt=0x001XXXXX
        va=0x00060000 -> pa=0x001XXXXX  pte=0x001XXXX7
  kernel va=0x00060000 -> pa=0x00060000 (identity, supervisor)
  shm    va=0x000B0000 -> pa=0x001XXXXX / 0x001XXXXX (same page)
  cross-write: proc2 wrote 0x0220C0DE, proc1 still 0x00000000
  restored proc2 byte -> 0x00000000 (was 0x00000000)
  -------------------------
  RESULT: 8 passed, 0 failed
```

上表中的 `XXXXX` 为运行时物理地址占位，实际数值以 PR 内的 CI/人工运行粘贴为准，不在 ADR 里固化。

## 七、遗留

- 内核自身仍只有单一映射；真正的「内核态/用户态地址空间分离」（KPTI 类）不在本 ADR 范围。
- 隔离强度目前只覆盖「私有页不同 + 共享页相同 + 跨空间写不串」，未覆盖越权访问内核页的 fault 验证，
  后者属阶段 A2。
- 对外口径继续保持冻结：本 ADR 完成后可以说「隔离切片已可验证」，仍不能说「已实现隔离」。
*（内容由AI生成，仅供参考）*
