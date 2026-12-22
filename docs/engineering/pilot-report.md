# 试点报告：变更策略门禁在真实 PR 上的落地验证

> 依据《项目工程治理手册与执行任务书（合并版 v3.1）》阶段 3：用真实 PR 与真实门禁验证闭环，不得以离线模拟代替线上结果。本报告只写可复核的事实；未验证项单列第 8 节，不作"已完成"表述。

## 1. 范围与结论

| 项目 | 内容 |
|---|---|
| 试点仓库 | `wang-sunyang/kuiheng-kernel`（C 内核，自定义 Makefile + Python 验收，默认分支 `master`）<br>`wang-sunyang/jvct-new-campus-visualization`（TypeScript/Node 静态站，npm 构建，默认分支 `main`） |
| 阶段 1 | kuiheng PR #2，12 份治理文档，`+647`，squash 合并 `55820d136f` |
| 阶段 2 | kuiheng PR #3，5 个门禁文件，`+543`，squash 合并 `c910cdb2f0` |
| 阶段 3 | 本文件，PR #4 |
| 门禁 job | `change policy gate`（`.github/workflows/change-policy.yml`） |
| 分支保护 | `master` 已配置 required check，`strict: true`，contexts `["change policy gate"]`，`enforce_admins: false`，`required_approving_review_count: 0`，禁用 force push 与分支删除 |

结论：门禁在真实 PR 上**跑得起来、拦得住、且描述改动无法单独绕过**。但"真实代码 PR 被红灯拦下"的线上样本尚未发生（见第 8 节），判定逻辑的证据来自离线场景矩阵。

## 2. 门禁真实执行记录

全部为 GitHub Actions 实际运行，均可在仓库 Actions 页复核。

| run | head | 触发 | 结论 | job 耗时 | annotation |
|---|---|---|---|---|---|
| [50953717399](https://github.com/wang-sunyang/kuiheng-kernel/actions/runs/50953717399) | `843639b25e` | pull_request | success | 6s | **1 条 warning**：Node.js 20 deprecated，`actions/checkout@v4` 被强制跑在 Node 24 |
| [50967631441](https://github.com/wang-sunyang/kuiheng-kernel/actions/runs/50967631441) | `2d09862fbd` | pull_request | success | 10s | 0 |
| [50968804909](https://github.com/wang-sunyang/kuiheng-kernel/actions/runs/50968804909) | `2d1b7e8362` | pull_request | success | 9s | 0 |

三次运行的 job 步骤一致且全部 success：`Checkout` → `Fetch base ref` → `Change policy (分级 / Build 号 / ADR / Build 契约)` → `System call ABI diff` → `PR size (soft thresholds, never blocks)` → `Summary`。括号里那句 `never blocks` 只是步骤名，不代表它失败，实际 `pr-size-check.sh` 恒返回 0。

## 3. 门禁到底拦住了什么

### 3.1 判定逻辑（离线场景矩阵，stub git 注入 diff）

| 场景 | 期望 | 实测 |
|---|---|---|
| 声明 `Build 022`，README 无 `#### Build 022` 块（本次改了 README） | 阻断 | 阻断，exit 1 |
| 声明 `Build 022`，README 无该块（未改 README） | 阻断并提示"必须与代码同 PR 落地" | 阻断，exit 1 |
| 声明 `Build 021`，README 块三行齐全 | 通过 | 通过，exit 0 |
| `Build 020` 块删掉 `已知限制` 行 | 阻断并指出缺哪行 | 阻断：缺 已知限制，exit 1 |
| `Build 022` 块只有主题行，紧接一个完整块 | 阻断（不得跨块借行） | 阻断：缺 验收/已知限制，exit 1 |
| `no-build: <理由>` | 通过 + 提示需维护者确认 | 通过，exit 0 |
| G0 纯文档改动 | 不进声明检查 | 通过，exit 0 |
| 代码改动但读不到 PR 描述 | 提示后跳过 | 通过并提示，exit 0 |

### 3.2 关键改造：Build 号不再靠描述文本单独成立

改造前 `check-changeset.sh` 只 grep PR 描述里的 `Build NNN`，改描述就能让判定漂移。改造后：

1. 从描述中提取 `Build NNN`；
2. 在 `README.md` 中查找 `#### Build NNN` 契约块；
3. 块内必须同时存在 `- **主题**：`、`- **验收**：`、`- **已知限制**：`；
4. 缺块或缺行即阻断，提示依据 `BUILD_POLICY.md` 第六节「Build 记录模板」。

绕过成本从"改一句描述"变成"改仓库文件"，而改文件必然留在 diff 里。

### 3.3 required check 的真实效力

配置前：`GET /branches/master/protection` → **404 Branch not protected**，`GET /rulesets` → `[]`。此时 workflow 存在但结果只是提示。

配置后实测返回 `required_status_checks`：`strict: true, contexts: ["change policy gate"]`。此后 `master` 上的 PR 必须该 context 为 success 才能合并，且分支需与 `master` 保持同步（strict）。

**实测到的状态迁移**（本 PR）：

| 时刻 | PR #4 `mergeable_state` | 说明 |
|---|---|---|
| 创建后、check 未完成 | `blocked` | 配置 protection 之前，PR #2 / #3 的 check 结果只是提示，不会让 PR 进入 blocked |
| `change policy gate` success 后 | `clean` | run [50969843276](https://github.com/wang-sunyang/kuiheng-kernel/actions/runs/50969843276)，0 annotation |

`blocked → clean` 这一跳就是"门禁真的生效了"的直接证据：不是 workflow 存在，而是 PR 被它挡住了。

## 4. 踩坑与修正

| # | 现象 | 根因 | 处理 |
|---|---|---|---|
| 1 | 阶段 2 PR 页面上完全没有 check | workflow 首版写了 `branches: [master]`，而该 PR 的 base 是 `docs/governance-stage1`（stacked），根本不触发 | 去掉 base 过滤，任意 `pull_request` 都跑；脚本按 `github.base_ref` 动态取基线 |
| 2 | 首次绿灯带 1 条 warning annotation | `ubuntu-24.04` 上 `actions/checkout@v4` 仍指向 Node 20，被强制跑在 Node 24 | 升 `@v5`；annotation 归零 |
| 3 | `@v5` 是浮动 tag，与既有 workflow 惯例不一致 | 既有 `kuiheng-build013-uefi.yml` 用 40 位 SHA 钉版本 | 钉 `fbc6f3992d24b796d5a048ff273f7fcc4a7b6c09`（v5.1.0），行尾注释版本号，升级须人工改 SHA |
| 4 | Build 号判定可被描述改写绕过 | 只读 PR 描述文本 | 与 README 契约块交叉校验（第 3.2 节） |
| 5 | 底部分支 squash 合并后，上层 PR 变 `dirty`、显示 16 个文件全 added | stacked 分支历史与 squash 后的 `master` 无共同祖先，同一路径两边都"新增"→ add/add 冲突 | 阶段 2 分支按 `master` 重建，只保留一次提交，恢复 5 文件 / `clean` |
| 6 | 门禁"存在"但未生效 | 分支保护未配置，required check 为空 | 显式配置，并在 `CONTRIBUTING.md` 7.5 写明"workflow 文件存在不等于门禁生效" |
| 7 | 另一个试点仓库 jvct 上 `pr-size-check.sh` 把形似锁文件的路径误排除 | 排除正则用 `awk -v` 传 `\.`，`mawk` 退化为通配点 | 改用字符类 `[.]`；说明"CI 与本地同一套逻辑"必须验证 GNU awk / mawk 差异 |

第 7 条是本次最值得推广的一条经验：脚本类门禁的可靠性问题往往先于规则问题暴露。

## 5. 手册条款可执行性评估

| 条款 | 落地情况 | 评估 |
|---|---|---|
| change-policy 第三节「门禁清单」 | 三个脚本 + 一个 workflow 全部落地 | **可直接执行**；但"门禁生效"依赖仓库设置，脚本无法自证，需配套第 4 节第 6 条 |
| 第一节 G3 判定（`int 0x80` ABI / 镜像与内存布局 / 引导协议 / 构建工具链版本） | 只有 ABI 子集被机器判定（`src/syscall.h` 的 `SYS_*`）；布局与工具链版本靠 PR 描述 + 评审 | **需补充**：条款是语义定义，没给可机器判定的路径清单，每个仓库得自己翻译成条件；`linker.ld` / 工具链版本当前无自动检查 |
| `api-diff.sh` 只比 `SYS_*` | 已实现（新增 / 删除 / 改号 / 编号复用） | **部分可执行**：不覆盖参数个数与符号导出，记入技术债 |
| Build 记录模板（主题 / 验收 / 已知限制） | 从"人工检查"升级为"机器校验" | **可直接执行**，本仓库全量 Build 记录通过校验 |
| `migration-check.sh` | 未创建 | **本项目不适用**：NGFS 为 64KB 内存盘，无持久化数据与迁移路径；不建空壳脚本 |
| 单仓库如何设 required approvals | 手册未提，实操必须设 `0` | **需补充**：单人仓库设 `≥1` 会导致维护者无法批准自己的 PR |
| 真机验证 | 未执行 | `BUILD_POLICY.md` 与 README 均写明真实硬件 `still untested`，本阶段不作阻断 |

## 6. 推广顺序建议

按"脚本可直接复用程度"排序，而不是按仓库数量平均铺开。

| 波次 | 对象 | 为什么这个顺序 | 需要的定制 |
|---|---|---|---|
| 波 1（已闭环） | `jvct-new-campus-visualization`（TS/Node）、`kuiheng-kernel`（C/内核） | 覆盖两种极端：npm 构建型与自定义 Makefile 型 | 已各自完成：G3 路径清单、Build 契约位置、api-diff 是否存在公开 ABI |
| 波 2 | 有 npm/pnpm 构建与 E2E 的项目 | 脚本与 workflow 可直接复制，只改 G3 路径 | 基本无 |
| 波 3 | 纯文档 / 静态站仓库 | 需要裁剪版：跳过可观测性、灰度、迁移、api-diff | 裁剪清单 + 在文档中写明裁剪原因 |
| 波 4 | 私人仓库 | 放最后，避免个人项目节奏被治理流程打断 | 同上，且闸门可先只上 `change policy gate` |

每波进入前先回答一个问题：**这个仓库的"Build 契约"能不能被机器校验**。能，则 `check-changeset.sh` 直接复用；不能（无版本号、无验收命令、无已知限制的写法），先补契约格式再上门禁，否则门禁只会变成噪音。

## 7. 技术债

| 债 | 影响 | 下一步 |
|---|---|---|
| `api-diff.sh` 不覆盖参数个数与符号导出 | 改函数签名不会触发 ADR 要求 | 明确"参数变化属 G2 还是 G3"，再决定是否扩展解析 |
| `check-changeset.sh` 取第一个 `Build NNN` 匹配 | 一个 PR 写多个 Build 号时行为未定义 | 明确"一个 PR 一个 Build 号"，必要时改为阻断 |
| 本机无 `git`，本地只能 stub 验证 | 无法在提交前跑真实 diff | 由真实 CI 补齐；本地验证用 `PR_BODY` + 注入 diff 覆盖判定分支 |
| 脚本未纳入 shellcheck 门禁 | 类似 jvct 的转义类缺陷无法自动暴露 | 后续在 G0 PR 中加 shellcheck，不阻断只提示 |
| `kuiheng-build013-uefi` 只挂 `push` 与 `workflow_dispatch` | PR 阶段看不到构建结果，门禁只管策略不管能否构建 | 评估是否加 `pull_request` 触发（会显著增加 CI 时长） |

## 8. 未验证事项

以下均**未验证**，不得表述为完成：

- 真实硬件启动：README 与 `BUILD_POLICY.md` 仍标注 `still untested`。
- 线上"代码 PR 被门禁红灯拦下并修复"的完整样本：目前线上 3 次运行均 success，判定逻辑的正确性来自第 3.1 节的离线场景矩阵，不是线上红灯。
- 手册适用范围中的其余仓库：仅 2 个完成闭环，其余未执行。
- 构建 / QEMU / 真机验收：不在 `change-policy.yml` 内，属于 `tools/verify/*` 与 `docs/REAL-HARDWARE-VERIFICATION.md` 的职责，本阶段未运行。

## 9. 复现方式

```bash
# 分支保护现状（token 走环境变量，勿写进命令历史）
curl -s -H "Authorization: Bearer $GH_TOKEN" \
  https://api.github.com/repos/wang-sunyang/kuiheng-kernel/branches/master/protection

# 门禁在本地复现（需 git 环境；三个脚本签名统一为 [base-ref] [head-ref]，
# 缺省 origin/master 与 HEAD，退出码 0 通过 / 1 阻断 / 2 环境不满足）
git fetch origin master
PR_BODY="Build 021 参数修正" bash scripts/check-changeset.sh
bash scripts/api-diff.sh
bash scripts/pr-size-check.sh
```

规则事实源：`docs/engineering/change-policy.md` 第三节。本报告不新增规则。
