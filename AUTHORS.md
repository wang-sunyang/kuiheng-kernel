---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: ba89e2f233ef3708dee31ea6faa51e09_3ee6eb60002611f292fc5254008d8a86
    ReservedCode1: fJPpKBN3Op/IcgqsimBbGGmXZdRYAK9w3I8ICIbPgydPqUkiDo+aiRbJ5zop2SLdsPuoQ6mEZw5dy5xGuBmTY9T6b1cHq+w2Xa9PQfRF40zGNlvhMvmh9Aux8am1bLiXIhGFLuReELayRabF2B63sNOSGGodhri7d0EmlYm73a66EW7p9eQI533P2EQ=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: ba89e2f233ef3708dee31ea6faa51e09_3ee6eb60002611f292fc5254008d8a86
    ReservedCode2: fJPpKBN3Op/IcgqsimBbGGmXZdRYAK9w3I8ICIbPgydPqUkiDo+aiRbJ5zop2SLdsPuoQ6mEZw5dy5xGuBmTY9T6b1cHq+w2Xa9PQfRF40zGNlvhMvmh9Aux8am1bLiXIhGFLuReELayRabF2B63sNOSGGodhri7d0EmlYm73a66EW7p9eQI533P2EQ=
---

# AUTHORS — 作者与身份归属

本文件是**署名的事实源**。任何工具、README、LICENSE、发布说明需要写作者身份时，以本文件为准。

## 一、权威身份

| 项 | 值 |
|---|---|
| 作者 | **Wang Sunyang**（王孙阳） |
| 邮箱 | **223229607+wang-sunyang@users.noreply.github.com** |
| GitHub | [@wang-sunyang](https://github.com/wang-sunyang) |
| 组织 | [nightglean](https://github.com/nightglean)（长夜拾星） |
| 版权 | 个人版权，`Wang Sunyang`；不采用集体版权名 |

新增提交必须使用上表身份。历史提交中出现的其它写法**不改写历史**，由 [`.mailmap`](.mailmap) 在展示层归并。

## 二、为什么需要 `.mailmap`

本项目在 20 个仓库、575 条提交里出现过 **9 种本人身份写法**，成因是同一个人在不同客户端、不同时期
配置不一致，**不是他人冒用**。为了让 `git log` / `git shortlog` / 贡献者统计不再把人拆成九个人，
仓库根目录提供 `.mailmap`，把全部历史写法归并到权威身份。

```bash
git log --use-mailmap --format='%an <%ae>' | sort | uniq -c   # 归并后应只剩 1 种
git shortlog -sn --use-mailmap                                 # 贡献者名单应只剩 1 人
```

`.mailmap` 只影响**显示**，不改写任何历史提交的作者字段，也不影响已有 SHA。

### 归并映射

| 历史写法 | 条数 | 性质 |
|---|---:|---|
| `王孙阳 <223229607+yangyang2857-rgb@users.noreply.github.com>` | 255 | 本人 · 旧账号名 |
| `王孙阳 <223229607+wang-sunyang@users.noreply.github.com>` | 192 | 本人 · 已等同权威值 |
| `wang-sunyang <223229607+wang-sunyang@users.noreply.github.com>` | 33 | 本人 · 显示名不同 |
| `wang-sunyang <wang-sunyang@users.noreply.github.com>` | 26 | 本人 · noreply 无 ID |
| `王孙阳 <dev@nightglean.dev>` | 24 | 本人 · 早期 org 邮箱 |
| `Wang Sunyang <yangyang2857@gmail.com>` | 18 | 本人 · 早期 Gmail |
| `王孙阳 <wang-sunyang@users.noreply.github.com>` | 3 | 本人 · noreply 无 ID |
| `yangyang2857-rgb <yangyang2857@gmail.com>` | 2 | 本人 · 旧账号名 |
| `yangyang2857-rgb <yangyang2857-rgb@users.noreply.github.com>` | 1 | 本人 · 旧账号名 |
| `nightglean <dev@nightglean.dev>` | 15 | 本人 · 厂牌身份误用（本仓 Build 001–012） |
| `Lin Yuan <captain@firefly.deep>` | 4 | 本人 · 化名身份（`deep-space-echoes`） |
| `OpenSwipe Contributors <openswipe@users.noreply.github.com>` | 2 | 本人 · 集体身份（`OpenSwipe`，committer 为自动化工具） |

**以上 12 类全部归属同一人。** `nightglean`、`Lin Yuan`、`OpenSwipe Contributors` 三种仅作为历史事实记录，
今后**不得再用于新的提交**，也不得作为产品名或版权载体。

## 三、贡献者

本仓库全部提交与 PR 由 Wang Sunyang 完成。未接受过第三方代码贡献。

若将来接受外部贡献，规则见 [`CONTRIBUTING.md`](CONTRIBUTING.md)：贡献者按个人身份署名，
**不采用**集体署名或公司署名，也不引入 `Co-authored-by` 之外的任何署名字段（且该字段默认不使用）。

## 四、自动化工具与 AI 助手

本项目使用自动化工具与 AI 助手辅助实现，**这属于工具使用，不构成作者身份**：

- 任何模型名、产品名、agent 工具名（Claude / Codex / Copilot / Trae / Cursor / GPT / Gemini …）
  **不得**出现在 git `author` / `committer`，**不得**作为 `Co-authored-by` / `Generated-by` /
  `Written-by` / `Reviewed-by` / `Assisted-by` / `Signed-off-by` 字段出现。
- 工具的实际使用情况在 PR 的「门禁执行」或提交说明正文中**如实陈述**即可，无需也不得以署名形式表达。
- 由此产生的代码责任归属与手写代码一致：**由维护者承担**，因此不得用「这是 AI 写的」作为降低验证标准的理由。

行为约束详见 [`AGENTS.md`](AGENTS.md)。

## 五、维护

本文件与 `.mailmap` 属 G0 治理路径，修改不需要 Build 号。新增或修正身份时必须同时更新本文件与 `.mailmap`，
并在 PR 中说明取证方式（例如 `git log --format='%an <%ae>' | sort -u`）。
*（内容由AI生成，仅供参考）*
