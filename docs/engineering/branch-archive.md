# 分支归档记录

> 依据 [BUILD_POLICY.md](../../BUILD_POLICY.md) 与 [change-policy.md](change-policy.md)：
> 已合并或已废弃的功能分支不长期留在远端，但删除前必须先固化可追溯锚点。
> 本文件是这些锚点的登记处——**先打归档 tag、再删分支**，任何删除都不得早于本表落地。

## 一、锚点规则

| 项 | 约定 |
| --- | --- |
| tag 命名 | `archive/<分支名>`，分支名中的 `/` 替换为 `-` |
| tag 类型 | 轻量 tag（lightweight），直接指向删除前的分支 head commit |
| 保留期 | 不主动删除；如需清理须另起 ADR 说明理由 |
| 内容留档 | 分支独有文件与内容差异记录在本表「与 master 的差异」列，正文不再复制 |

删除分支不会删除已合并的 commit，也不影响 tag；tag 本身是唯一能保证该 head 不被 GC 回收的手段，
因此**打 tag 是删分支的前置条件**，顺序不可颠倒。

## 二、已归档分支（2026-12-24）

> 本批为远端复查后修复遗留问题的三条源分支：PR #17（AIGC 水印与 Build 契约、归档口径回写）、
> PR #18（`tools/gfxfont` 生成器写死的头文件输出路径）、PR #19（截图覆盖范围与 TD-9）。
> 取证口径同第三节：对每条分支取完整 tree，与 `master` 逐 blob SHA 比对
> 「仅分支存在 / 同路径内容不同 / 仅 mode 不同」三类。

| 分支 | head commit | 归档 tag | 对应 PR | 与 master 的差异 | 处置 |
| --- | --- | --- | --- | --- | --- |
| `docs/aigc-and-contract-drift` | `ec8b39b73bbbf4dcc055247b6a0a4d0613c248f7` | `archive/docs-aigc-and-contract-drift` | #17（已合并） | 独有文件 0（120 个 blob）；3 个文件与 master 不同，全部是本批后续两个 PR 的单向前进（`README.md`、`docs/tech-debt.md` 由 #19 更新，`tools/gfxfont/02_emit_c.py` 由 #18 更新），分支侧无 master 未覆盖的内容 | 已删除（tag 固化） |
| `fix/gfxfont-emit-path` | `6a6f5fd902ce2a67d8c33a96bac6c1b1011c98f2` | `archive/fix-gfxfont-emit-path` | #18（已合并） | 独有文件 0；`README.md`、`docs/tech-debt.md` 与 master 的差异来自 #19，脚本本身及其余 118 个 blob 与 master 完全一致 | 已删除（tag 固化） |
| `docs/screenshot-coverage-and-td9` | `928baad8957e52194a1e00e900a3a9e499089640` | `archive/docs-screenshot-coverage-and-td9` | #19（已合并） | 独有文件 0；仅 `tools/gfxfont/02_emit_c.py` 与 master 不同（差异来自 #18），本分支改动的 `README.md` 与 `docs/tech-debt.md` 已逐 blob 进入 master | 已删除（tag 固化） |

| `docs/branch-archive-2026-12-24` | `9374a9900be7574cc449deb12733a6bd8244e84b` | `archive/docs-branch-archive-2026-12-24` | #20（已合并，squash `493751e`） | 独有文件 0；改动为第二节三条登记行与第七节补录记录，已全部进入 master | 已删除（tag 固化） |
| `docs/archive-ledger-row-backfill` | `dfcf7691e0941a7bb3a0e6d83de02bb8ee2785ae` | `archive/docs-archive-ledger-row-backfill` | #21（已合并） | 只补本表缺失的 #20 行与本行，并把总数声明改为二十一条 | 已删除（tag 固化） |
| `docs/tech-debt-protection-and-td9-guide` | 由 `archive/docs-tech-debt-protection-and-td9-guide` 固化 | `archive/docs-tech-debt-protection-and-td9-guide` | #22（已合并） | 回写 TD-5 保护明细实测值、给 TD-9 补环境与执行路径，并补登 #21 行、总数改为二十二条 | 已删除（tag 固化） |
| `ci/td-6-generated-artifacts-consistency` | 由 `archive/ci-td-6-generated-artifacts-consistency` 固化 | `archive/ci-td-6-generated-artifacts-consistency` | #23（本行所在 PR） | 新增 `scripts/check-generated.sh` 并在 `change policy gate` 中严格模式校验 `src/fbcon_glyphs.h`；TD-6 移入已关闭区、新增 TD-10 跟踪 gfxfont/txtfont 残留，并当场登记本行、总数改为二十三条 | 合并后立即打 tag 并删除 |
| `fix/audit-followup-2026-12-24` | `a71da004236f60e02115291f08d94f1240c792ac` | `archive/fix-audit-followup-2026-12-24` | #24（已合并，squash `c8004fa2`） | 独有文件 0（121 个 blob 与 master 全路径覆盖）；内容差异 0；mode 差异 0——tag 指向与 master `c8004fa2` 完全一致。改动为 `scripts/check-changeset.sh` 权限 100644→100755 与 9 处文档口径（契约起点 013、区间 008–022、TD-11~TD-17） | 已删除（tag 固化） |
| `docs/archive-ledger-batch4` | 由 `archive/docs-archive-ledger-batch4` 固化 | `archive/docs-archive-ledger-batch4` | #25（本行所在 PR） | 补登 #24 行与本行，第二节与第六节总数改为二十五条 | 合并后立即打 tag 并删除 |
| `chore/governance-g0-whitelist-sync` | `c0acc76b440132182f2a3bf899150f585eba50e1` | `archive/chore-governance-g0-whitelist-sync` | #26（已合并） | 独有文件 0；改动为 `docs/engineering/change-policy.md` 的 G0 清单与 `scripts/check-changeset.sh` 的 `GOV_PREFIXES` 对齐，并新增「三之一」节说明两份副本必须同 PR 同改；脚本改为 `bash -n` 语法校验通过 | 已删除（tag 固化） |
| `docs/governance-agents-authors-stages` | `28cff0a88573871d8a6e767c6bbbc32f26862aa5` | `archive/docs-governance-agents-authors-stages` | #27（已合并） | 独有文件 0；新增 `AGENTS.md`、`AUTHORS.md`、`.mailmap`、`docs/ARCHITECTURE-STAGES.md` 四个文件，`docs/VISION.md` 清除「待填充」占位并补 Build 022、收窄 RISC-V/ARM 口径，`README.md`／`README.zh-CN.md` 首屏标明最新 Build 与截图缺失原因、`CONTRIBUTING.md` 补索引与署名条款 | 已删除（tag 固化） |
| `docs/archive-ledger-batch5` | 由 `archive/docs-archive-ledger-batch5` 固化 | `archive/docs-archive-ledger-batch5` | #28（本行所在 PR） | 补登 #26、#27 行与本行，第二节与第六节总数改为二十八条 | 合并后立即打 tag 并删除 |

本批结论：三条分支均**没有 master 未覆盖的独有内容**；三个 `archive/*` 轻量 tag 均已回读确认指向删除前
branch head commit，三条分支删除后 `GET /git/ref/heads/<branch>` 均返回 404，远端分支只剩 `master`。

本节由 PR #20 带入 master。按第八节第 5 条约定，PR #20 自身的源分支在合并后立即打
`archive/docs-branch-archive-2026-12-24` tag 并删除，其 head 由该 tag 固化，不再单开补录 PR。
PR #20 当时只在正文里以文字说明自指处置、未落成表格行，导致行数比 tag 数少一，已由 PR #21 补登（见第七节）。
本批次（含 PR #21、#22、#23 自指行）收尾后 `archive/*` 总数为二十三条。
本批次（含 PR #24、#25 自指行）收尾后 `archive/*` 总数为二十五条。
本批次（含 PR #26、#27、#28 自指行）收尾后 `archive/*` 总数为二十八条。

## 三、已归档分支（2026-12-23）

> 本批为 SPDX 头治理收尾后剩余的 4 条已合并残留分支。取证口径：对每条分支取完整 tree，
> 与 `master` 逐 blob SHA 比对「仅分支存在 / 同路径内容不同 / 仅 mode 不同」三类；
> 再取该分支对应 PR 的 squash 提交 tree，核对分支侧改动文件是否被完整采纳。

| 分支 | head commit | 归档 tag | 对应 PR | 与 master 的差异 | 处置 |
| --- | --- | --- | --- | --- | --- |
| `docs/readme-split-bilingual` | `9195da50607144f734223ed65d283d9d19297272` | `archive/docs-readme-split-bilingual` | #8（已合并） | 独有文件 0；6 个改动文件全部被 squash 提交 `86940d6` 采纳，其中 `README.md` / `README.zh-CN.md` 在 master 上已被后续版本取代 | 删除 |
| `chore/license-mit` | `8a936899dbcc30a6be88b43267698f2356efb0f0` | `archive/chore-license-mit` | #9（已合并） | 独有文件 0；`LICENSE`、`docs/adr/0001-license-mit.md` 与 master blob 完全一致，其余差异为加 SPDX 头之前的旧版内容 | 删除 |
| `chore/spdx-headers` | `3145da176e033f4ceec8833f43283f195e16783f` | `archive/chore-spdx-headers` | #10（已合并） | 独有文件 0；与 master 逐 blob 完全一致（内容差异 0、mode 差异 0、ahead 的 3 个提交已被 squash 收敛） | 删除 |
| `docs/branch-archive-batch2` | `28c127b4276f89d86e101ed95f6c2b54510efb11` | `archive/docs-branch-archive-batch2` | #11（已合并） | 独有文件 0；本表 2026-12-23 批次正文即由该分支带入 master，删除后无内容丢失 | 删除 |
| `docs/branch-archive-batch` | `941d99123fe2ac1c3b09d0c0bb8030b475991ed6` | `archive/docs-branch-archive-batch` | #7（已合并） | 独有文件 0；本表 2026-12-22 批次正文即由该分支带入 master。**该条为事后补录**，详见第七节 | 已删除（锚点为补打） |
| `docs/branch-archive-batch3` | `09f848e1603c828583bd1e9563be4d36acaf389a` | `archive/docs-branch-archive-batch3` | #12（已合并） | 独有文件 0（116 个 blob）；11 个文件与 master 不同，均为其后 #13–#19 的单向前进所致（`BUILD_LOG.md`、`Makefile`、`README.md`、`README.zh-CN.md`、`docs/architecture-boundaries.md`、`docs/engineering/branch-archive.md` 等），分支侧无 master 未覆盖的内容 | 已删除（tag 固化，登记为本节补录） |

本批结论：五条分支均**没有 master 未覆盖的独有内容**，因此不存在需要搬运到主分支的文件；
按「先打归档 tag 固化 head、再把本表合入 master、最后删除分支」的顺序处置，
head 的可达性由 `archive/*` 轻量 tag 保证。

## 四、已归档分支（2026-12-23 第三批）

> 本批为 PR A（`CHANGELOG v1.0.0` + README 构建记录滚动窗口）、PR B（Build 022 地址空间隔离切片）
> 以及 PR #7 归档锚点补救合并后剩余的 3 条源分支。取证口径同第三节：对每条分支取完整 tree，
> 与 `master` 逐 blob SHA 比对「仅分支存在 / 同路径内容不同 / 仅 mode 不同」三类。

| 分支 | head commit | 归档 tag | 对应 PR | 与 master 的差异 | 处置 |
| --- | --- | --- | --- | --- | --- |
| `docs/archive-anchor-backfill` | `31ad5a0b9d9b5e06180ac0cacfba14dee0ecf269` | `archive/docs-archive-anchor-backfill` | #13（已合并） | 独有文件 0；本表自身改动已由 PR #13 squash 采纳并与 master 逐 blob 一致；其余差异为分叉点旧版（PR #14 前的双语 README、Build 021、001–012 旧表行），属 master 有意替换的历史形态，分支侧无 master 未覆盖的新内容 | 已删除（tag 固化） |
| `docs/changelog-v1-0-0` | `952e3944074a5b4af4fa6de13a2c7e85008fe636` | `archive/docs-changelog-v1-0-0` | #14（已合并） | 独有文件 0；`CHANGELOG.md` 与双语 README 的 PR #14 版已 squash 进 master，master 其后追加 Build 022 内容；分支侧保留 PR #15 之前的旧版，无新内容 | 已删除（tag 固化） |
| `feat/build-022-address-space-isolation` | `ec1fc8b8652dcf4f4cbfbd0d1119c523fb65cd4f` | `archive/feat-build-022-address-space-isolation` | #15（已合并） | 独有文件 0；与 master 逐 blob **完全一致**（120 个 blob，内容差异 0、mode 差异 0），`100755` 四个脚本可执行位一致，squash 后完全收敛 | 已删除（tag 固化） |
| `docs/archive-registry-2026-12-23` | `9c28fcedea93bb681907ee87c39c43fde8376301` | `archive/docs-archive-registry-2026-12-23` | #16（已合并） | 独有文件 0（120 个 blob）；7 个文件与 master 不同（`BUILD_LOG.md`、`CHANGELOG.md`、`README.md`、`docs/adr/0003-address-space-isolation-slice.md`、`docs/engineering/branch-archive.md`、`docs/tech-debt.md` 等），均为 #17–#19 前进所致；该 PR 为本表建立了 `archive-anchor` 回填机制 | 已删除（tag 固化，登记为本节补录） |

本批另补登 PR #16 源分支 `docs/archive-registry-2026-12-23`（见第七节 2026-12-24 补录）。

本批结论：三条分支均**没有 master 未覆盖的独有内容**（其中 Build 022 分支与 master 完全一致），
三个 `archive/*` 轻量 tag 均已回读确认指向删除前 branch head commit，删除分支不产生内容损失。

## 五、已归档分支（2026-12-22）

> 汇总原则：同一批次内**所有**待删分支（含刚合并的 PR 源分支）都先取证、再打 tag、登记入表，最后统一删除。

| 分支 | head commit | 归档 tag | 对应 PR | 与 master 的差异 | 处置 |
| --- | --- | --- | --- | --- | --- |
| `docs/governance-stage1` | `7207df6dd865c680838c26616736bd4f384e514a` | `archive/docs-governance-stage1` | #2（已合并） | 独有文件 0；`CONTRIBUTING.md` 为旧版，master 已是更新版本 | 删除 |
| `chore/governance-stage2` | `2d1b7e8362ebbf1b28454ce47754af2b0b106ec8` | `archive/chore-governance-stage2` | #3（已合并） | 独有文件 0；与 master 内容一致 | 删除 |
| `docs/governance-stage3` | `cd9e1953f6b636d9ee7fcac0dc5f60d6db400561` | `archive/docs-governance-stage3` | #4（已合并） | 独有文件 0；与 master 内容一致 | 删除 |
| `build013-0001-0012` | `393dc732ada8fc82bb87e42b1ed7e8c37bf1a09a` | `archive/build013-0001-0012` | #1（已合并） | 独有文件 1：`.github/workflows/kuiheng-build013.yml`（已被 `kuiheng-build013-uefi.yml` 取代）；另有 18 个文件为旧版（`.gitignore`、`Makefile`、`src/boot.asm` 等） | 删除 |
| `chore/build-contract-source` | `72451d5305bd6c8adc88609f81e88053bfb9d399` | `archive/chore-build-contract-source` | #5（已合并） | 独有文件 0；Build 契约源迁移内容已全部进入 master | 删除 |
| `docs/branch-archive` | `8f0d8db402f09f3da007a26f9eacaf9f4c21795c` | `archive/docs-branch-archive` | #6（已合并） | 独有文件 0；本归档文档正文已进入 master | 删除 |

比对方法：对每个分支逐文件取 blob SHA，与 `master` 同路径 blob SHA 比较，「独有」= 仅分支存在，「不同」= 同路径但内容不同。
四个分支的独有内容均无 master 未覆盖的部分：三个治理分支的产物已在 PR #2/#3/#4 squash 合并进 master；
`build013-0001-0012` 的历史补丁由 `kuiheng-build013-legacy-replay.yml`（只挂 `workflow_dispatch`）负责重放验证，
其 legacy workflow 不再参与主线构建。

## 六、归档后的预期状态

- 远端仅保留 `master` 一条长期分支，外加 PR 期间的临时分支。
- 归档 tag 可在任意时刻取回完整历史：
  `git fetch --tags && git switch --detach archive/docs-governance-stage1`。
- 复核入口：`GET /repos/wang-sunyang/kuiheng-kernel/branches` 应只剩 `master`；
  `GET /repos/wang-sunyang/kuiheng-kernel/tags` 应含全部二十八条 `archive/*`：
  `archive/docs-governance-stage1`、`archive/chore-governance-stage2`、`archive/docs-governance-stage3`、
  `archive/build013-0001-0012`、`archive/chore-build-contract-source`、`archive/docs-branch-archive`、
  `archive/docs-branch-archive-batch`、`archive/docs-readme-split-bilingual`、`archive/chore-license-mit`、
  `archive/chore-spdx-headers`、`archive/docs-branch-archive-batch2`、`archive/docs-branch-archive-batch3`、
  `archive/docs-archive-anchor-backfill`、`archive/docs-changelog-v1-0-0`、`archive/feat-build-022-address-space-isolation`、
  `archive/docs-archive-registry-2026-12-23`、`archive/docs-aigc-and-contract-drift`、
  `archive/fix-gfxfont-emit-path`、`archive/docs-screenshot-coverage-and-td9`、
  `archive/docs-branch-archive-2026-12-24`、`archive/docs-archive-ledger-row-backfill`、`archive/docs-tech-debt-protection-and-td9-guide`、
  `archive/ci-td-6-generated-artifacts-consistency`、`archive/fix-audit-followup-2026-12-24`、
  `archive/docs-archive-ledger-batch4`、`archive/chore-governance-g0-whitelist-sync`、
  `archive/docs-governance-agents-authors-stages`、`archive/docs-archive-ledger-batch5`。

## 七、补录记录

### 2026-12-24 审计整改批次：PR #24 与本次自指行当场登记

| 项 | 内容 |
| --- | --- |
| 触发原因 | 2026-12-24 只读审计结论「需处理后推送」的整改（L-1 脚本权限、L-2 契约起点、L-3 区间口径）以 PR #24 落地，会新增一条源分支；只登记 PR 行而不登记收尾 PR 自身，三个数字会再次错位 |
| 取证 | `archive/fix-audit-followup-2026-12-24` 与 master `c8004fa2` 逐 blob 比对：121 个 blob 全覆盖，仅分支存在 0、仅 master 存在 0、内容差异 0、mode 差异 0 |
| 处理方式 | 第二节当场写出 #24 行（head 已由 tag 固化，可写全 SHA）与本 PR（#25）自指行；第二节、第六节总数与 tag 清单同步改到二十五条 |
| 数字口径 | 收尾后应为 已合并 PR 25 = `archive/*` tag 25 = 本表数据行 25 |

### 2026-12-24 TD-6 校验片：PR #23 自指行当场登记

| 项 | 内容 |
| --- | --- |
| 触发原因 | 本 PR 同时关闭 TD-6 与新增 TD-10，会再产生一条源分支 `ci/td-6-generated-artifacts-consistency`；若不登记，收尾三个数字会再次错位（PR 23 = tag 22 = 行 22） |
| 处理方式 | 按第八节第 5 条约定，在本 PR 内直接写出自指行，head 列写「由 `archive/ci-td-6-generated-artifacts-consistency` 固化」，合并后立即打 tag 并删除源分支 |
| 数字口径 | 第二节与第六节总数由「二十二条」改为「二十三条」；第六节 tag 清单同步追加该 tag |
| 教训 | 自指行只有「写在产生它的那个 PR 里」才能一次到位；事后补录必然要再走一个 PR 并重演一次自指问题 |

### 2026-12-24 二次核对：PR #20 自指行补登

| 项 | 内容 |
| --- | --- |
| 触发原因 | 收尾自检核对三个数字时发现不等：已合并 PR 20 个、`archive/*` tag 20 条、本表表格只有 19 行 |
| 根因 | PR #20 的自指处置只写成了「正文文字说明 + 已打 tag」，没有落成第二节的表格行；「写了说明」被当成了「已登记」 |
| 内容损失评估 | **无损失**。PR #20 源分支 head `9374a990` 由 `archive/docs-branch-archive-2026-12-24` 固化，其余改动均已 squash 进 master |
| 补做动作 | 第二节补登 PR #20 一行与本 PR（#21）自指行；第二节与第六节的总数声明由「二十条」改为「二十一条」 |
| 教训 | 自指分支的处置说明必须同时落成表格行，否则三个数字必然错位；「文字里写了」不能替代「表里有一行」 |

### 2026-12-24 回溯核对：PR #12 / PR #16 源分支补登记

| 项 | 内容 |
| --- | --- |
| 触发原因 | 对 19 个已合并 PR 的 `head.sha` 与 `archive/*` tag 逐一比对：tag 侧 19/19 命中、无孤儿 tag；但本表表格实际只有 17 行，缺 PR #12（`docs/branch-archive-batch3`）与 PR #16（`docs/archive-registry-2026-12-23`）两行 |
| 根因 | 两条分支的 tag 与删除都已执行，漏的是「登记入表」这一步：合并完成后直接进入下一项，未回填表格 |
| 内容损失评估 | **无损失**。两条分支独有文件均为 0（116 / 120 个 blob 与 master 同路径全覆盖），head 由 `archive/docs-branch-archive-batch3`、`archive/docs-archive-registry-2026-12-23` 固化 |
| 补做动作 | 本节补登记两行：PR #12 归入第三节（2026-12-23 第二批）表格，PR #16 归入第四节（2026-12-23 第三批）表格 |
| 教训 | 「tag 已打、分支已删」不等于「台账已完整」。收尾自检除 SHA 比对外，还要核对三个数字相等：已合并 PR 数 = `archive/*` tag 数 = 本表表格行数 |

### 2026-12-23 回溯核对：PR #7 源分支补打锚点

| 项 | 内容 |
| --- | --- |
| 触发原因 | 对全部 12 个已合并 PR 的源分支与 `archive/*` tag 逐条比对 SHA，发现 PR #7 源分支 `docs/branch-archive-batch`（head `941d991`）未打 tag、未入表 |
| 根因 | PR #7 即「归档表补录 PR #5/#6 源分支」本身，其源分支在「先合并登记 PR、再打 tag 删除」的约定下被删除，但后续未执行打 tag 与登记，属流程漏项 |
| 内容损失评估 | **无损失**。PR #7 为纯文档改动，正文已由 squash 合入 master 的本文件（2026-12-22 批次即其产出）；head commit 在补充时点仍可通过 `refs/pull/7/head` 取回 |
| 补做动作 | 建轻量 tag `archive/docs-branch-archive-batch` 指向 `941d991`，`GET /git/ref/tags/...` 回读确认；本表补录该行 |
| 教训 | 「先合并登记 PR、再打 tag 删除」中的后半步与 PR 合并之间没有强制检查点，容易在合并后中断。后续批次执行时，删分支前须先跑一次「PR 源分支 ↔ tag SHA 全量比对」作为收尾自检 |

## 八、新增归档时的写法

1. 记录分支名、head commit（40 位全 SHA）、tag 名、对应 PR 号、与 master 的差异结论、处置动作；
2. 先建 tag，`GET /git/ref/tags/<tag>` 回读确认指向正确 commit；
3. 再删分支，删后回读 `GET /git/ref/heads/<branch>` 应返回 404，且 tag 仍在；
4. 本表按日期倒序追加，不覆盖历史条目；
5. 批次 PR 自身的源分支同样要归档，但它无法在自己的提交里写出自己的 head SHA（自指），
   约定：先合并登记 PR，再立刻给该源分支打 `archive/<分支名>` tag 并删除，其 head 由 tag 固化，
   本表不再为其单开补录 PR；如需追溯，取 `GET /git/ref/tags/archive/<分支名>` 即可。
6. 每批次收尾时执行一次核对：`GET /pulls?state=all` 取全部已合并 PR 的 `head.sha`，与
   `GET /tags` 中 `archive/*` 的指向逐一比对，任一命中缺失即视为本批次未完成，不得宣布收尾。
