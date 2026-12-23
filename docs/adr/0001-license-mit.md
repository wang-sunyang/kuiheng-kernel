# ADR-0001：采用 MIT 许可证

- 状态：已接受
- 日期：2026-12-23
- 关联 Build / PR：非 Build（G0 治理类）；`chore/license-mit` 分支
- 决策者：Wang Sunyang

## 一、背景

本仓库在此决策前根目录没有任何 `LICENSE` 文件，GitHub 元数据 `license` 字段为 `None`，
法律默认状态是「保留所有权利」（All Rights Reserved）：他人可以查看与 fork，但不能使用、
修改、分发或商用。`README.md` 与 `README.zh-CN.md` 的许可证章节均标注「尚未确定」，
并把它列为 Build 阶段的阻塞项。

触发这次决策的约束有三条：

1. 接受第一个外部 PR 之前必须确定许可证，否则贡献权属会变得难以追溯；
2. 夔衡是自研混合宏内核，明确**不**以 Linux 内核态 ABI 兼容或发行版打包为目标，
   因此不适用 Linux 内核式的 GPL-2.0-only + syscall-note 组合；
3. 当前阶段没有商业化路径、没有闭源固件边界，也没有需要在法律上强制下游开源的需求。

## 二、决策

采用 **MIT** 许可证，版权行为 `Copyright (c) 2026 Wang Sunyang`，全文入库为根目录 `LICENSE`；
`README.md` / `README.zh-CN.md` 的许可证章节同步改为指向 `LICENSE` 并给出摘要；
`LICENSE` 纳入 `scripts/check-changeset.sh` 的 `GOV_PREFIXES` 与
`docs/engineering/change-policy.md` 的 G0 分级表，作为治理路径显式登记。

## 三、备选方案

| 方案 | 优点 | 代价 | 未采用原因 |
|---|---|---|---|
| MIT | 最短、最通用；商用与闭源集成无障碍；只需保留版权与许可声明 | 无专利授权条款；下游闭源分叉无法约束 | 采纳 |
| Apache-2.0 | 含明示专利授权与 NOTICE 机制，对大型企业更友好 | 文件更长；需维护 NOTICE；与 GPL-2.0 单向兼容问题更复杂 | 当前无专利组合需要主张，复杂度收益不成立 |
| GPL-2.0-only | 强制衍生作品开源，与 Linux 生态心智一致 | 商业公司抗拒；闭源驱动/固件接入被阻断；不可回退到宽松许可 | 本内核不做 Linux 兼容与发行版打包，GPL 组合拳的前提不成立 |
| 维持 All Rights Reserved | 零决策成本 | 他人无法合法使用、修改、分发；无法接受外部贡献 | 与开源仓库定位直接冲突 |

关键的不可逆性判断：**MIT → GPL 是单向可行的**（宽松许可的代码可以被纳入 copyleft 项目），
**GPL → MIT 基本不可行**（已按 GPL 分发的版本无法收回授权）。因此在证据不足的早期阶段，
先选可逆方向（宽松）比先选强约束（copyleft）风险更低。

## 四、影响

- 架构边界：无变化，不涉及 `docs/architecture-boundaries.md` 的依赖方向或布局表
- ABI：无变化，不涉及 `int 0x80` 的 `SYS_*` 编号、参数或返回约定
- 构建链：无变化，不涉及工具链版本、镜像大小、扇区数
- 验证：无变化，纯治理类 G0，不需要构建或 QEMU 启动验证

## 五、迁移与回滚

- 迁移步骤：
  1. 根目录新增 `LICENSE`（MIT 全文 + 版权行）；
  2. `README.md` / `README.zh-CN.md` 许可证章节由「尚未确定」改为 MIT 摘要与链接；
  3. `scripts/check-changeset.sh` 的 `GOV_PREFIXES` 追加 `LICENSE`；
  4. `docs/engineering/change-policy.md` 的 G0 分级表追加 `LICENSE`，并注明许可证本体变更须先有 ADR；
  5. 追加 `SPDX-License-Identifier: MIT` 文件头这一项**不在本 ADR 范围**，另开 G1 改动处理
     （会给 `src/**`、`uefi/**` 引入改动，需要独立评审与 Build 号声明）。
- 回滚方式：撤销上述四个文件的改动即可；若已对外发布过 MIT 版本，则只能向前换许可证，
  无法收回已授予的权利 —— 这正是本 ADR 要求「先评估再落文件」的原因。
- 回滚后需要重新验证的项：`change policy gate` 通过状态、README 双语许可证章节一致性。

## 六、验证记录

| 命令 | 结果 |
|---|---|
| `bash scripts/check-changeset.sh`（本地骨架仓库，LICENSE + README + 脚本 + 策略文档改动集） | 预期判为 G0 治理类，`CODE_HIT=0` |
| GitHub Actions `change policy gate`（本 PR） | 见 PR 检查结果 |
