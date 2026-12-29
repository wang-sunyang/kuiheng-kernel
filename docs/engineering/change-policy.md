# 变更策略（Change Policy）

本文件是夔衡 kuiheng-kernel 的**变更分级与门禁事实源**。规则冲突时按下列优先级取用：

```text
安全与合规 > 上位治理契约（维护者另行持有，不入库）
           > BUILD_POLICY.md > 本文件 > 各文档与 PR 模板 > 口头说明
```

`BUILD_POLICY.md` 定义「什么才能戴 Build 号」，本文件定义「什么样的改动需要走哪条门」。两者不重复表述：Build 契约细则以 `BUILD_POLICY.md` 为准。

「上位治理契约」由维护者另行持有，不进本仓库。仓库内读者只需知道它存在且优先级高于项目级文件；其具体条款不作为本仓库的判断依据，涉及时由维护者裁定。

两份文件按管辖对象分工，不构成同题双源：

| 文件 | 管辖 | 性质 |
|---|---|---|
| `BUILD_LOG.md` | 每个 Build 的主题 / 验收 / 已知限制 / 不包含 | 事实，唯一机读源 |
| `BUILD_POLICY.md` | 什么才能戴 Build 号、契约怎么写、评审要求 | 规则 |

同一问题在两处表述不同时：事实以 `BUILD_LOG.md` 为准，规则以 `BUILD_POLICY.md` 为准，并在同一 PR 内修正另一处。只改一侧视为未完成。

## 一、改动分级

| 级别 | 判定 | 必须做的事 |
|---|---|---|
| G0 治理类 | 只动 `docs/**`、`.github/**`、`scripts/**`、`README.md`、`README.zh-CN.md`、`CONTRIBUTING.md`、`BUILD_POLICY.md`、`BUILD_LOG.md`、`AGENTS.md`、`AUTHORS.md`、`.mailmap`、`LICENSE` | 不需 Build 号；需通过文档门禁（见第三节） |
| G1 内部改动 | 动 `src/**`、`uefi/**`、`Makefile`，但不改变对外可观察行为 | 需能 boot 到 banner 且 smoke 通过；在 PR 描述写清「为什么不是行为变更」；若用 `no-build: <理由>` 免 Build 号，须由维护者在 PR 正文写入 `no-build-approved-by: <姓名/评论链接>` 确认行，缺失即阻断 |
| G2 Build 改动 | 引入新的可演示能力或改变既有行为 | 必须绑定 Build 号，并按 `BUILD_POLICY.md` 写三行契约（主题 / 验收 / 已知限制），README 双语同步 |
| G3 破坏性改动 | 改变 `int 0x80` ABI、镜像布局、内存布局、引导协议或构建工具链版本 | 必须先写 ADR，附迁移说明与回滚方式；默认拆成独立 PR；不得与 G2 混提 |

`LICENSE` 本体（许可证类型、全文、版权行）的变更按 G0 分类，但**必须先有 ADR**：记录选型理由、备选方案与不可逆性评估，再改文件。只改 `LICENSE` 不留 ADR 视为流程缺失。

判不准是否属于 G3 时，按 G3 处理并停下来请求维护者确认，不得自行降级。

### 一之一、Build 号与变更分级的关系

Build 号是 kuiheng 的项目级编号，与语义化版本不是同一套体系，二者不做数值映射。判断「要不要 Build 号」只看分级：

| 级别 | 需要 Build 号 | 需要变更单 | 需要 ADR |
|---|---|---|---|
| G0 治理类 | 否 | 按维护者裁量，可在 PR 描述声明豁免 | 仅 `LICENSE` 本体 |
| G1 内部改动 | 否 | 是 | 否 |
| G2 Build 改动 | 是（递增，接上一 Build） | 是 | 否 |
| G3 破坏性改动 | 是（若同时改变对外行为） | 是 | 是，且独立 PR |

- 「变更单」的具体字段与豁免条件由上位治理契约定义，不在本仓库重复表述；本表只固定「哪一级必须提交」。
- G0 的豁免只能由维护者确认，提交者不得自行声明跳过。
- Build 号只增不减、不复用；某 Build 回滚后该号作废，不得再次指派给其他主题。

## 二、软阈值（提醒，不硬阻断）

有效变更统计排除以下路径后计算：

```text
.kuiheng-ci/**            # 归档的补丁重放载荷
docs/build-*-screenshot.png
docs/build-*-timing.txt
BUILD/**                  # 本地构建产物，不入库
```

| 项 | 软阈值 |
|---|---|
| 有效变更行数 | 400 |
| 有效变更文件数 | 10 |
| 跨模块数 | 2 |

超阈值不阻断，由评审者判断是否要求拆 PR。G3 改动不适用软阈值，一律独立 PR。

## 三、门禁清单

| 门禁 | 实现 | 阻断 | 适用 |
|---|---|---|---|
| Build 契约与命名层一致性 | `tools/ci/check-build-contract.sh --no-build` | 是 | 全部 |
| 可重现构建 | `tools/ci/repro_debian12.sh`（debian:12，两次构建比对 sha256） | 是 | 全部 G1 及以上 |
| QEMU boot 验收 | `tools/verify/boot_verify.py` | 是 | 全部 G1 及以上 |
| UEFI 引导验收 | `tools/verify/uefi_verify.py`、`tools/verify/efi_verify.py` | 是 | 触及 `uefi/**`、引导路径、`linker.ld` |
| 键盘对照 | `tools/verify/kb_test.py` | 是 | 触及 `keyboard.c`、scancode 映射 |
| 变更策略门禁 | `.github/workflows/change-policy.yml`（`scripts/check-changeset.sh`、`scripts/api-diff.sh`、`scripts/pr-size-check.sh`） | 是 | 全部 PR |
| 真实硬件验证 | `docs/REAL-HARDWARE-VERIFICATION.md` 的人工程序 | 发布阻断，PR 非阻断 | 公开 Build |

CI 是门禁的**实现**，不是规则来源；门禁内容以本表与 `BUILD_POLICY.md` 为准。CI 变绿不等于门禁生效，required check 与分支保护由维护者在仓库设置中确认。

## 三之一、G0 清单与脚本白名单必须一致

第一节的 G0 清单与 `scripts/check-changeset.sh` 里的 `GOV_PREFIXES` 是**同一份白名单的两个副本**，必须同时修改。
历史上出现过脚本已收录 `BUILD_LOG.md`、`GOVERNANCE.md` 而本文档未列的情况，读文档的人因此以为改契约文件需要 Build 号。

- 新增根目录治理文件（`AGENTS.md`、`AUTHORS.md`、`.mailmap` 等）时，**必须**在同一 PR 内同时更新本文档第一节与脚本的 `GOV_PREFIXES`。
- 只加文件不改白名单，会让该文件既不算治理路径也不算代码路径，门禁按「非治理」处理，改动级别判定失真。

## 四、禁止项

- 修改或删除既有门禁脚本以让改动通过；修改 `.github/workflows/**` 的检查逻辑而不走 G0 独立 PR。
- `git commit --no-verify`、跳过失败用例、注释掉断言、放宽 sha256 比对。
- 为了让可重现构建通过而固定「只在本机成立」的工具链，或跳过两次构建比对。
- 把未完成的实验混进公开 Build（见 `BUILD_POLICY.md` 第三节第 7 条）。
- 在源码、文档、提交信息中写入凭据、内网地址、个人可定位信息。

## 五、失败处理

门禁失败先修，不得绕过。判为环境抖动（QEMU 启动超时、runner 资源不足）时可重跑，但同一 PR 重跑同一门禁超过两次仍未通过，必须停下来定位原因并在 PR 中说明，不得继续重跑掩盖。
