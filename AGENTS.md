---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: ba89e2f233ef3708dee31ea6faa51e09_3e65e5e2002611f292fc5254008d8a86
    ReservedCode1: WLRkS5/Igl4d+Qm2WyzXSk2lfiYL5DRPzKytLIvCR+I9g3H3sY7gV7RWGYb7i2udmLWiKdw87OA8bV4bFeuabuz8tVSPsHJYA/AHuUHObMQBefupQMJw8Le+U9smoSnVqlx9XWq+pWkfsyTBah5dR34t5Ssq+Q6AewXUxvTj2bA7bSzPv/AJxS0ci84=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: ba89e2f233ef3708dee31ea6faa51e09_3e65e5e2002611f292fc5254008d8a86
    ReservedCode2: WLRkS5/Igl4d+Qm2WyzXSk2lfiYL5DRPzKytLIvCR+I9g3H3sY7gV7RWGYb7i2udmLWiKdw87OA8bV4bFeuabuz8tVSPsHJYA/AHuUHObMQBefupQMJw8Le+U9smoSnVqlx9XWq+pWkfsyTBah5dR34t5Ssq+Q6AewXUxvTj2bA7bSzPv/AJxS0ci84=
---

# AGENTS.md — 智能体与自动化助手行为契约

本文件面向 **任何在本仓库内工作的自动化助手**（Claude Code / Codex / Cursor / Trae / Copilot / 自建 agent），
也面向第一次接手本仓库的人类贡献者。它的作用只有一个：**在你写第一行代码之前，把最容易走错的方向先堵住。**

本文件**不重复定义规则**。规则本身以被引用的文件为准；本文件只做三件事：
索引事实源、列出不可违反的硬约束、记录历史上真实踩过的坑。

> 与逐文件规则冲突时：以被引用文件为准，本文件视为索引错误，请提 PR 修正本文件。

---

## 一、三十秒读懂这个仓库

| 问题 | 答案 |
|---|---|
| 这是什么 | 从第一行汇编写起的 x86 内核，**不是** Linux 发行版、**不是** microkernel、**不是** WebView 套壳 |
| 现状进度 | 最新公开 Build 为 **Build 022**（地址空间隔离切片，ADR-0003） |
| 验证在哪跑 | QEMU（含 OVMF 双路径）；**真机从未验证**（TD-1） |
| 你就是决策者吗 | **不是。** 你是实现者与提案者；架构级决策须由维护者拍板并落成 ADR |
| 唯一事实源 | 命名与版本 `src/version.h`；Build 契约 `BUILD_LOG.md`；技术债 `docs/tech-debt.md` |

**先读这三份再动手**：`docs/engineering/change-policy.md`（改动分级）、`BUILD_POLICY.md`（Build 号）、
`docs/ARCHITECTURE-STAGES.md`（当前处在哪个架构阶段、该阶段边界在哪）。

---

## 二、不可违反的硬约束

违反任意一条，本次改动应被关闭重做，而不是修修补补。

### 2.1 署名

- 唯一权威身份：**`Wang Sunyang <223229607+wang-sunyang@users.noreply.github.com>`**
  详见 [`AUTHORS.md`](AUTHORS.md)，历史身份归并由 [`.mailmap`](.mailmap) 完成。
- **禁止**把 `nightglean`、`长夜拾星`、`Lin Yuan`、`OpenSwipe Contributors`、任何模型名、任何 agent
  工具名（Claude / Codex / Copilot / Trae / Cursor / GPT / Gemini …）写进 git `author` 或 `committer`。
- **禁止**在提交信息或 PR 描述里添加 `Co-authored-by:` / `Signed-off-by:` / `Generated-by:` /
  `Reviewed-by:` / `Written-by:` / `Assisted-by:` 一类署名字段。
- 如实说明工具用法是允许的，但那是**过程记录**，不是**署名**：写在 PR 的「门禁执行」小节即可，
  不要伪装成 git 作者身份。
- `nightglean` 只能作为**厂牌**出现（banner 的 `presents` 行、org 名、`a nightglean kernel`），
  不得作为产品名或提交身份。

### 2.2 门禁

- **不得为了让检查通过而修改门禁**。动 `scripts/**` 或 `.github/workflows/**` 属于 G0 独立 PR，
  不得与被检查的改动混在同一个 PR 里。
- **不得**使用 `--no-verify`、不得注释失败用例、不得放宽断言、不得把「未运行」写成「通过」。
- 同一检查因环境问题重跑超过两次仍失败，**停下来**在 PR 里写明原因，不要继续试。

### 2.3 证据

- **不得伪造任何证据**：截图、构建产物大小、`selftest` 输出、真机记录、性能数字。
- 环境不具备时（如无 QEMU/OVMF、无真机），如实写明「未执行 + 原因 + 需要什么条件才能执行」，
  并把可执行路径登记进 `docs/tech-debt.md`。
- 报告与 PR 里的每个数字都必须能追到一次真实运行或一个真实文件。

### 2.4 分支与历史

- `master` 受保护：一切改动走 PR，禁止直接 push。
- **禁止 force push**、禁止改写已公开历史、禁止在 `master` 上重写提交。
- 不得擅自扩大范围：一个 PR 一件事；顺手重构请在 PR 描述里单列并说明为何不能拆。

### 2.5 提交内容

- 不提交 `BUILD/` 构建产物、不提交凭据/私钥/内网地址/个人可定位信息。
- 不手工修改生成头文件（`src/fbcon_glyphs.h`、`src/gfxfont.c`、`src/txtfont_glyphs.h`）；
  改生成脚本后重新生成（TD-10 尚未加一致性校验，手改会被漏检）。

---

## 三、开工前的必读顺序

| 你要做的事 | 先看这一份 |
|---|---|
| 判断这次改动算几级、要过哪些门 | [`docs/engineering/change-policy.md`](docs/engineering/change-policy.md) |
| 判断能不能戴 Build 号 | [`BUILD_POLICY.md`](BUILD_POLICY.md) |
| 确认当前处在哪个架构阶段、别越阶 | [`docs/ARCHITECTURE-STAGES.md`](docs/ARCHITECTURE-STAGES.md) |
| 确认模块边界（内核态 / 用户态能不能碰） | [`docs/architecture-boundaries.md`](docs/architecture-boundaries.md) |
| 写 Build 契约块（主题 / 验收 / 已知限制） | [`BUILD_LOG.md`](BUILD_LOG.md) |
| 写重大决策记录 | [`docs/adr/_template.md`](docs/adr/_template.md) |
| 登记已知缺陷与未验证项 | [`docs/tech-debt.md`](docs/tech-debt.md) |
| 署名与身份 | [`AUTHORS.md`](AUTHORS.md) |
| 我要评审别人（或自己）的代码 | [`docs/code-review-prompt.md`](docs/code-review-prompt.md) |

---

## 四、改动分级与门禁（速查，不重定义）

分级定义、白名单、例外路径以 [`docs/engineering/change-policy.md`](docs/engineering/change-policy.md) 第三节为准。

| 级别 | 典型改动 | 硬性要求 |
|---|---|---|
| G0 | 纯治理：`docs/`、`.github/`、`scripts/`、`README*.md`、`CONTRIBUTING.md`、`BUILD_LOG.md`、`BUILD_POLICY.md`、`LICENSE` | 可不戴 Build 号，PR 写 `no-build: <理由>` |
| G1 | 不触 ABI、不改链接布局的实现内改动 | 需 Build 号或 `no-build:`，契约块必须同 PR 落地 |
| G2 | 触及 `src/**`、`uefi/**`、`tools/**` 的功能改动 | 需 Build 号 + 契约块；PR 绑定 Build 号 |
| G3 | 触及 `src/syscall.h`、`src/linker.ld`、`uefi/link.ld`、`src/bootinfo.h`、`Makefile` | 需 Build 号 + 契约块 + **ADR** |

自动门禁只有一个 required check：**`change policy gate`**（`.github/workflows/change-policy.yml`）。

```bash
# 本地复现（不是可选项）
PR_BODY="$(gh pr view --json body -q .body)" bash scripts/check-changeset.sh origin/master HEAD
bash scripts/api-diff.sh origin/master HEAD
bash scripts/pr-size-check.sh origin/master HEAD
```

---

## 五、Build 号与契约块

- 触及代码路径就必须在 PR 描述里写 `Build NNN`，或写 `no-build: <理由>`（后者仍需维护者确认）。
- 契约块**只存在于** [`BUILD_LOG.md`](BUILD_LOG.md)，标题格式 `#### Build NNN — <主题>`，
  块内必须含 `- **主题**：`、`- **验收**：`、`- **已知限制**：` 三行。
- 门禁把 PR 描述的 `Build NNN` 与 `BUILD_LOG.md` 交叉校验：**描述里改口径没用**，
  想让门禁变绿只能把契约块补进同一个 PR。
- 「已知限制」不是装饰栏：真机未验证（TD-1）、未签名（TD-2）、帧缓冲 4 GiB 以下与 E820 128 条硬约束（TD-3）
  属于当前所有 Build 的公共已知限制，涉及就写。

---

## 六、历史上真实踩过的坑（负面清单）

这些不是假想，是本仓库文档里已经发生过的不一致，写在这里防止再犯：

1. **把契约块写进 README**。契约块已统一迁到 `BUILD_LOG.md`，README 只保留 Build 总表。
   门禁读的是 `BUILD_LOG.md`，写进 README 等于没写。
2. **以为 CI 全绿就能发布**。构建、可重现、QEMU 启动、键盘对照、真机验证**都不在** `change-policy.yml` 里。
   workflow 全绿 ≠ 可发布。
3. **以为 required check 有很多个**。实际只有 `change policy gate` 一个；
   `kuiheng-build013-*` 两个 workflow 失败**不阻断**合并（TD-5 已登记该缺口）。
4. **把 `docs/VISION.md` 的「待填充」当成待办自己去填**。产品定位属于维护者决策，
   你要做的是**提议**（PR 或 issue），不是替维护者定义产品。
5. **把 `nightglean` 当产品名**。`uname -s` 输出 `kuiheng`，repo 名为产品名加 `-kernel`。
6. **宣称 microkernel / 已实现隔离**。公共措辞规则明确：无 `microkernel` 提法；
   `isolation` 只在地址空间真正独立后（Build 022 / ADR-0003 切片）才可作为**切片**描述，不得外推为完整隔离。
7. **只有 QEMU 证据就写「已在真机验证」**。真机验证至今为 0（TD-1）。
8. **自己编一个 Build 号**。Build 号必须递增且与 `CHANGELOG.md` / `BUILD_LOG.md` / README 总表三处一致。

---

## 七、命名分层（不得混用）

唯一事实源 `src/version.h`。

| 层 | 名字 | 出现位置 |
|---|---|---|
| 厂牌 Vendor | `nightglean` / 长夜拾星 | org、banner `presents` 行、内核署名 |
| 产品 Product | `夔衡` / `Kuiheng` | 内核名、repo 名、`uname -s` |
| 署名 Signature | `a nightglean kernel · 长夜拾星` | banner 致谢行 |

---

## 八、交付前自检

```bash
make                                              # 必须能编
python3 tools/verify/boot_verify.py               # 必须能启动验证
./tools/ci/check-build-contract.sh --no-build     # 契约门禁
```

- 提交信息格式：`<类型>(<范围>): <说明>`，类型取 `feat` / `fix` / `docs` / `build` / `refactor` / `chore`。
- PR 必须按 `.github/pull_request_template.md` 填写，写明改动分级与门禁执行结果。
- 未跑的项写「未运行 + 原因」，不留空、不写成通过。

---

## 九、必须停下来的情况

遇到下列任意情形，**停止实现**，在 PR/issue 里写清取舍与影响，等维护者确认：

- 需要新 ADR 才能定的架构决策（分级边界、地址空间模型、ABI 演进方向）。
- 要改 `src/syscall.h` 的 `SYS_*` 编号、删除或复用已有编号。
- 要改 `src/linker.ld` / `uefi/link.ld` 的段布局。
- 需要凭据、令牌、私钥，或需要在你无法访问的环境（真机、签名服务器）执行。
- 门禁因本次改动反复变红且你已尝试两种以上修法。

---

## 十、这份契约自身怎么改

本文件属于 G0 治理路径，改它不需要 Build 号，但需要说明**是哪次实际事故或哪个真实缺口**促成这次修改。
不要为了「更规范」而扩写它——写得越长，被读的概率越低。
*（内容由AI生成，仅供参考）*
