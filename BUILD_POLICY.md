# 夔衡 Kuiheng — Build 准入契约

> Build 不是「我又 build 了一次」，是「夔鼓又响了一声，而且这一声有律」。
> 没有主题、验收、限制，就只是 snapshot，不是 Build。

这份文档定义什么才能戴上 Build 号。它管的是**发布纪律**，不是编码风格。

## 一、三层流程

```text
commit     → 原子改动，随便多，不承诺任何东西
snapshot   → 内部开发快照，不公开、不编号、不承诺
Build      → 公开里程碑，必须主题闭合
```

Build 号只记录**闭合的主题**，不记录开发节奏。小改被攒住，大改被拆开。

## 二、什么是一个 Build

一个 Build = **一句主题 + 一组验收命令 + 一段已知限制**。

```text
Build 016 — 主题：引导页节奏（发布版 presents 后 350ms 呼吸）
验收：make BANNER=release；串口 presents→产品行 ≈350ms；FAST_BOOT=1 时 <5ms；两遍构建 sha256 一致
已知限制：截图无法体现延时；真机未测
不包含：调度器重构（留后续主题）
```

说不清「这个 Build 干了什么、怎么验证、还差什么」，就还是 snapshot。

## 三、准入条件（缺一不发）

### 内部 Build — 四条

1. **一个明确主题**：如「中断重构」「用户态隔离」「调度器公平性」。不是「杂项修复」。
2. **能 boot 且核心路径不回归**：至少到 banner，跑过 smoke test。
3. **可重现构建**：同一环境两次构建 sha256 一致；不一致说明还没收干净。
4. **README / 状态清单更新**：做了什么、没做什么、已知限制写清楚。

### 公开 Build — 再加三条

5. **至少一个可演示能力**：能跑调度、能自愈、能 audit、能跑 NGFS——总得有一个「看得见」的。
6. **命名层一致**：`uname -s`、repo 名、引导页、版本头文件不打架；厂牌（nightglean / 长夜拾星）和产品（夔衡 / Kuiheng）不混层。
7. **不夹带半成品大改**：diff 可审计；未完成实验放分支或 feature flag，不塞进公开 Build。

### 免 Build 号的情形（`no-build:`）

治理类改动，或不改变对外可观察行为的内部改动，可以不戴 Build 号，但必须在 PR 正文显式声明两行：

```text
no-build: <理由>
no-build-approved-by: <维护者姓名或评论链接>
```

四条硬性约束：

1. **两行缺一不可**。只写 `no-build:` 而无 `no-build-approved-by:`，门禁直接阻断——理由写得再充分也不放行。
2. **确认行必须由维护者本人在 PR 正文写入**，且值非空；提交者不得代填他人姓名。
3. **注释里的示例不生效**。判定实现是 `scripts/check-changeset.sh` 的「no-build 维护者确认检查」，脚本先剔除 HTML 注释再匹配，因此藏在注释里的写法不会被当作声明。
4. **只豁免 Build 号，不豁免其他条件**。三行契约、README 双语同步、可重现构建、双路径验收照旧适用。

哪一级改动可以不戴 Build 号、哪一级必须提交变更单，见 `docs/engineering/change-policy.md` 第一节与「一之一」；本文件不重复表述那份矩阵，只固定声明怎么写。

## 四、两个极端的处理

| 极端 | 规则 |
|------|------|
| 小改就发 Build | **禁止**。小改默认攒进下一个主题 Build。只有 hotfix（启动回归、安全、数据损坏）允许单独发，且必须带回归测试 + 一句 hotfix 主题。 |
| 大改才发 Build | **禁止**。大改先拆成「可验证子主题」，每个子主题一个 Build；拆不动说明还没设计清楚，继续留 snapshot。 |

**hotfix 例外**：必须是启动回归 / 安全问题 / 数据损坏三选一，且 commit message 标 `hotfix:`，附回归测试。否则一律攒着。

## 五、Build 与 Release 分开

- **Build**：连续编号，内部 / 公开里程碑快照，**允许已知限制**。
- **Release**：语义版本（如 `0.1.0`），只在对外承诺稳定接口或发布叙事时打 tag。

编号是叙事节奏，版本是承诺边界。两者不互相替代。

## 六、Build 记录模板

契约块写进 **`BUILD_LOG.md`**（Build 契约的唯一机读事实源），块格式必须如下：

````text
#### Build NNN — <中英文主题>
- **主题**：<一句话说清这个 Build 闭合了什么>
- **验收**：<可直接复制运行的命令 + 预期结果>
- **已知限制**：<未测/不支持/有意不做的事>
````

可选第四行 `- **不包含**：`，用于显式划走下一步主题，防止大改夹带。

三条硬性约束：

1. 标题必须是四级标题 `#### Build ` + 三位数字，与 PR 里声明的 Build 号完全一致；
2. 三行缺任意一行即视为契约残缺，`tools/ci/check-build-contract.sh` 与 `scripts/check-changeset.sh` 都会阻断；
3. `README.md` 只保留 Build 总表（编号 / 日期 / 一句话摘要）与指向 `BUILD_LOG.md` 的链接，不作为契约事实源——避免两份日志各自漂移。

## 七、自动化兜底

本地验收脚本：[`tools/ci/check-build-contract.sh`](tools/ci/check-build-contract.sh)

它检查四件事：

1. Build Log 里每个 Build 是否有「主题 / 验收 / 限制」三行；
2. 命名一致性：banner 产品行、`uname -s`、repo 名、`version.h` 不打架；
3. 两次构建的 sha256 是否一致（可重现性，同环境）；
4. smoke test 相关文件是否存在（boot 验收入口）。

CI 侧（`.github/workflows/kuiheng-build013-uefi.yml`）在每次 push master 时调用此脚本，
用 `--no-build` 模式只查文档 / 命名 / smoke（可重现性由 workflow 已有的"构建 dev
第 1/2 遍"两步负责，避免重复构建、不干扰后续 UEFI 路径）。
第三方 action 仍钉 40 位 SHA，权限仍 `contents: read`，并发仍按 workflow+ref 分组——
本契约不改动这些安全设置。

## 八、一句话政策

> **Build 不是「我又 build 了一次」，是「夔鼓又响了一声，而且这一声有律」。**
> 主题闭合才发号；否则只是 snapshot。
