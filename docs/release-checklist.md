# 发布清单（Build 发布）

发布时间点是「戴 Build 号并公开」。发布是**一次性的、需要人工签字的动作**，不因 CI 变绿而自动发生。

## 一、发布前必查

| # | 项 | 判据 | 阻断 |
|---|---|---|---|
| 1 | Build 号与主题 | 一个明确主题，符合 `BUILD_POLICY.md` 第三节准入条件 | 是 |
| 2 | 三行契约 | `README.md` 的 Build Contracts 段有 主题 / 验收 / 已知限制 三行；`tools/ci/check-build-contract.sh --no-build` 退出码 0 | 是 |
| 3 | 双语同步 | `README.md` 与 `README.zh-CN.md` 的 Build Log、Status 同步更新 | 是 |
| 4 | 命名层一致 | `uname -s` = `kuiheng`；repo 名 = 产品名 + `-kernel`；banner 的 presents / product / signature 三层不混用；厂牌 `nightglean` 不出现在产品行 | 是 |
| 5 | 可重现构建 | `repro_debian12.sh` 两遍构建，四个 sha256（dev/release 的 kernel、img）与基线一致 | 是 |
| 6 | 双路径启动 | BIOS/MBR 与 UEFI/GOP 均在 QEMU 通过；触及 UEFI 时须过 OVMF（无 CSM） | 是 |
| 7 | 镜像规格 | `kernel.img` = `66048` B；`kernel.bin` ≤ `65536` B | 是 |
| 8 | 键盘对照 | 触及键盘/控制台时 `kb_test.py` 104/104 通过 | 条件阻断 |
| 9 | 真机验证 | 按 `docs/REAL-HARDWARE-VERIFICATION.md` 执行并记录结论 | 是（未测则必须在已知限制中显式声明并标注「未验证」） |
| 10 | 已知限制 | 至少覆盖：仅 x86_64 固件、未签名（Secure Boot 拒绝）、帧缓冲须 4 GiB 以下、E820 ≤ 128 条、真机状态 | 是 |
| 11 | 敏感信息 | 源码、文档、提交信息中无凭据、无绝对路径、无个人可定位信息 | 是 |

## 二、发布动作

```bash
make BANNER=release
make run-release          # 目视确认 presents 后的 350ms 呼吸与产品行
sha256sum build/kernel.bin build/kuiheng.img
```

1. 记录 dev / release 各自的 `kernel.bin`、`kernel.img` 大小与 sha256。
2. 截图归档到 `docs/build-0NN-screenshot.png`，更新 `README.md` 与 `README.zh-CN.md`。
3. Build 号推进一格，Build Log 表与 Build Contracts 段同时更新。
4. 打 tag 并在 release notes 中给出：主题、验收命令、已知限制、不包含项。

## 三、回滚

夔衡无服务端、无灰度通道，回滚等价于**撤回 Build 号**：

1. 若 Build 已公开且发现阻断级缺陷，将该 Build 标记为 withdrawn，不改写历史 tag。
2. 用新 Build 号修复并重新走完整清单；不在旧 Build 上累积补丁。
3. 已知限制若被证伪（例如真机验证失败），必须在新的 Build 记录中说明前一条结论为何不成立。

## 四、本项目裁剪

- 无灰度比例、无流量切分、无 SLO：引导产物不具备渐进发布能力，发布按「dev → release banner 双通道 + QEMU 双路径 + 真机人工」替代。
- 无数据迁移检查：NGFS 为 64KB 内存盘，无持久化格式，见 `docs/engineering/change-policy.md`。
