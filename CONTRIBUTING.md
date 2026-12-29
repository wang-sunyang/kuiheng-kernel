# 参与夔衡 Kuiheng

夔衡是 nightglean 出品的内核项目，从第一行汇编开始写起。本文件是入口索引，**不重复定义规则**：规则以被引用的文件为准。

## 一、规则在哪

| 你要做的事 | 看这份 |
|---|---|
| 判断一次改动算什么级别、要过哪些门 | [`docs/engineering/change-policy.md`](docs/engineering/change-policy.md) |
| 判断什么才能戴 Build 号 | [`BUILD_POLICY.md`](BUILD_POLICY.md) |
| 改代码前确认模块边界 | [`docs/architecture-boundaries.md`](docs/architecture-boundaries.md) |
| 写验收与测试 | [`docs/testing-strategy.md`](docs/testing-strategy.md) |
| 发 Build | [`docs/release-checklist.md`](docs/release-checklist.md) |
| 写重大决策记录 | [`docs/adr/_template.md`](docs/adr/_template.md) |
| 登记技术债 | [`docs/tech-debt.md`](docs/tech-debt.md) |
| 评审代码 | [`docs/code-review-prompt.md`](docs/code-review-prompt.md) |
| 确认现在处在哪个架构阶段、别越阶提方案 | [`docs/ARCHITECTURE-STAGES.md`](docs/ARCHITECTURE-STAGES.md) |
| 用 AI / 自动化助手写代码（含你本人是助手） | [`AGENTS.md`](AGENTS.md)（硬约束，非建议） |
| 确认作者身份怎么署、历史写法怎么归并 | [`AUTHORS.md`](AUTHORS.md) / [`.mailmap`](.mailmap) |

## 二、命名层（不得混用）

三层名字的唯一事实源是 `src/version.h`：

| 层 | 名字 | 出现位置 |
|---|---|---|
| 厂牌 Vendor | `nightglean` / 长夜拾星 | org、banner 的 `presents` 行、内核署名 |
| 产品 Product | `夔衡` / `Kuiheng` | 内核名、repo 名、`uname -s` |
| 署名 Signature | `a nightglean kernel · 长夜拾星` | banner 致谢行 |

厂牌名不得出现在产品层：`uname -s` 输出 `kuiheng`，repo 名为产品名加 `-kernel`，banner 产品行只出现产品名。

## 三、本地环境

```bash
# Ubuntu / Debian
sudo apt-get install nasm qemu-system-x86 build-essential

make                # 默认 all
make run            # QEMU 启动，串口直出
make BANNER=release # 发布版 banner
make run-release
make clean
```

可重现构建使用 `debian:12` 固定工具链（gcc 12.2.0 / GNU ld 2.40），见 `tools/ci/repro_debian12.sh`。

## 四、提交前自检

```bash
./tools/ci/check-build-contract.sh --no-build
make
python3 tools/verify/boot_verify.py
```

触及 `uefi/**` 时补 `python3 tools/verify/uefi_verify.py` 与 `python3 tools/verify/efi_verify.py`；触及键盘或控制台时补 `python3 tools/verify/kb_test.py`。

## 五、提交与 PR

- 提交信息用 `<类型>(<范围>): <说明>`，类型取 `feat` / `fix` / `docs` / `build` / `refactor` / `chore`。
- PR 必须按 `.github/pull_request_template.md` 填写，写明改动分级；G2 绑定 Build 号，G3 附 ADR。
- 未跑的门禁要写「未运行 + 原因」，不得留空，也不得写成通过。
- **署名**：唯一权威身份为 `Wang Sunyang <223229607+wang-sunyang@users.noreply.github.com>`（见 [`AUTHORS.md`](AUTHORS.md)，
  历史写法由 [`.mailmap`](.mailmap) 归并）。不得使用 `nightglean`、任何模型名或 agent 工具名作为 git 作者/提交者，
  不得添加 `Co-authored-by` / `Signed-off-by` / `Generated-by` / `Written-by` / `Assisted-by` 一类 trailer。
  使用 AI 助手辅助实现是允许的，但如实写在「门禁执行」小节，不构成署名。
- 不得为了让改动通过而修改门禁脚本、放宽断言、跳过失败用例，或使用 `--no-verify`。

## 六、不要提交

- `BUILD/` 构建产物。
- 凭据、私钥、内网地址、个人可定位信息。
- 生成头文件的手工修改（`src/fbcon_glyphs.h`、`src/gfxfont.c`、`src/txtfont_glyphs.h` 应改生成脚本后重新生成）。
- 未闭合主题的实验性大改（放分支或 `BUILD_POLICY.md` 允许的 hotfix 路径之外一律不发）。

## 七、门禁执行细节（Gate enforcement）

本节说明门禁**怎么执行**、失败意味着什么。规则的阻断效力以 [`docs/engineering/change-policy.md`](docs/engineering/change-policy.md) 第三节为准，本节不新增规则。

### 7.1 自动门禁（CI）

`.github/workflows/change-policy.yml` 在每次 `pull_request`（任意 base 分支，含 stacked PR 与 release 分支）上运行，job 名为 `change policy gate`。脚本按 `github.base_ref` 动态取基线，不硬编码 `master`：

| 检查 | 脚本 | 阻断 | 失败含义 |
|---|---|---|---|
| 分级 / Build 号 / ADR / Build 契约 | `scripts/check-changeset.sh` | 是 | 触及 `src/**`、`uefi/**`、`tools/**` 但 PR 未给出 Build 号或 `no-build: <理由>`；触及 G3 路径但未附 ADR；或 PR 声明的 `Build NNN` 在 `BUILD_LOG.md` 中没有对应 `#### Build NNN` 契约块，或该块缺少 `主题` / `验收` / `已知限制` 任一行 |
| 系统调用 ABI 差异 | `scripts/api-diff.sh` | 是 | `src/syscall.h` 的 `SYS_*` 被删除、改号或编号复用，且未附 ADR |
| PR 体积软阈值 | `scripts/pr-size-check.sh` | 否（永不阻断） | 仅提示超出 400 行 / 10 文件 / 2 模块 |

本地复现：

```bash
git fetch origin master
PR_BODY="$(gh pr view --json body -q .body)" bash scripts/check-changeset.sh origin/master HEAD
bash scripts/api-diff.sh origin/master HEAD
bash scripts/pr-size-check.sh origin/master HEAD
```

### 7.2 Build 契约交叉校验

PR 描述里的 `Build NNN` 只是声明，单凭文本不构成契约。`scripts/check-changeset.sh` 会把它与 `BUILD_LOG.md` 的 Build 契约块交叉校验：

- `BUILD_LOG.md` 必须存在 `#### Build NNN — <主题>` 标题，且该块内含 `- **主题**：`、`- **验收**：`、`- **已知限制**：` 三行；
- 缺块或缺行即阻断，提示依据 `BUILD_POLICY.md` 第六节「Build 记录模板」；
- 因此改描述改不掉判定结果：想让门禁变绿，只能把契约块补进同一个 PR，不能在描述里改口径绕过；
- `no-build: <理由>` 分支不做交叉校验，但必须在 PR 正文追加维护者确认行 `no-build-approved-by: <姓名/评论链接>`；该行缺失即阻断，提交者自声明不构成批准。

### 7.3 不在 CI 里的门禁

构建、可重现、QEMU 启动、键盘对照、真机验证**不在**本工作流内执行，它们由 `tools/ci/repro_debian12.sh`、`tools/verify/*.py` 与 `docs/REAL-HARDWARE-VERIFICATION.md` 承担，需在 PR 的门禁表中如实填写结果。本工作流全绿**不等于**代码可发布。

### 7.4 失败怎么办

- 门禁因本次改动变红：修改动，不改门禁。修改 `scripts/**` 或 `.github/workflows/**` 以让检查通过，属于 `change-policy.md` 的 G0 独立 PR，不得混在被检查的改动里。
- 门禁因环境问题变红（网络、runner）：可重跑；同一检查重跑超过两次仍未通过，必须停下来在 PR 中写明原因。
- 不得使用 `--no-verify`、不得注释失败用例、不得放宽断言、不得把「未运行」写成「通过」。

### 7.5 分支保护

`master` 是否把 `change policy gate` 设为 required check 由维护者在仓库设置中确认。workflow 文件存在不等于门禁生效；分支保护未配置时，本工作流的结果仅作提示，不构成合并阻断。
