# 技术债台账

登记标准：只要一条债会影响「能否验证」「能否复现」「能否安全发布」中的任一项，就必须登记。修掉后移到已关闭区并注明结论，不删除记录。

## 未关闭

### TD-1 真实硬件验证未完成

- 现状：BIOS/MBR 与 UEFI/GOP 两条路径均只在 QEMU（含 OVMF）上验证过，真机从未验证。
- 影响：公开 Build 的核心结论（能启动）缺少真机证据；键盘 debounce、GPU 时序在 QEMU 下不可观测。
- 现有程序：`docs/REAL-HARDWARE-VERIFICATION.md` 已定义步骤与 PASS/FAIL 判据，但无执行记录。
- 收敛条件：至少一台支持 Legacy Boot 与一台 UEFI-only 机器的完整记录。

### TD-2 两条引导路径均未签名

- 现状：镜像未做任何签名，Secure Boot 会拒绝。
- 影响：新机器默认配置下无法启动；发布说明必须显式披露。
- 收敛条件：明确签名方案（自签 + 文档化密钥管理）或明确长期不做并写入已知限制。

### TD-3 帧缓冲与内存表硬约束

- 现状：帧缓冲必须位于 4 GiB 以下；E820 最多 128 条。
- 影响：超出约束的机器无法启动，且当前是「静默不满足」，没有降级路径。
- 收敛条件：启动时检测并给出可读错误，或实现高位帧缓冲映射。

### TD-4 无 host 侧单元测试与覆盖率

- 现状：freestanding 内核，无 host 运行时；验证依赖 QEMU 上机脚本。
- 影响：纯算法模块（位图分配、inode 解析、环形缓冲）无法快速回归，只能整体启动验证。
- 收敛条件：把可纯化的模块抽成可 host 编译的子集并接入测试，或在 `docs/testing-strategy.md` 中固化「不引入」的结论。

### TD-5 PR 上没有 required check

- 现状（2026-12-23 复核）：`master` 已启用分支保护（`GET /branches/master` 返回 `protected: true`，要求经 PR 与 strict 状态检查）；`change policy gate`、`kuiheng-build013-uefi`、`kuiheng-build013-legacy-replay` 三个检查均已在 master 上 active。但 required check 明细未能复核——当前凭据读取 protection 详情返回 403 `Resource not accessible by personal access token`，需 Administration 读权限方可确认。
- 影响：分支保护与状态检查已生效，PR 阶段不再完全依赖本地手动跑脚本；剩余风险是「required check 清单是否覆盖全部三项」缺少可复核证据。
- 收敛条件：以具备 Administration 读权限的凭据读取 `GET /branches/master/protection`，确认 `required_status_checks.contexts` 覆盖全部门禁，并在本节记录上下文清单。

### TD-6 生成头文件缺少一致性校验

- 现状：`src/fbcon_glyphs.h`、`src/gfxfont.c`、`src/txtfont_glyphs.h` 由 `tools/fbgen`、`tools/gfxfont` 生成，但构建与 CI 不校验「已提交的生成物是否等于脚本重新生成的结果」。
- 影响：手工编辑生成物可以绕过评审直接进仓库。
- 收敛条件：CI 中重新生成并比对，或不提交生成物改为构建期生成。

### TD-7 补丁重放载荷不可再生

- 现状：`.kuiheng-ci/chunk-*` 是 xz + base64 分片的归档载荷，只能解开校验，无法从当前仓库重新生成。
- 影响：该工作流验证的是历史链路，与新改动无因果关系。
- 收敛条件：归档载荷附生成脚本，或明确标注为「仅归档」。

### TD-8 性能无回归阈值

- 现状：仅有 `docs/build-016-timing.txt` 这类单点计时，没有基线也没有阈值。
- 影响：引导节奏、调度开销发生退化时不会被告警。
- 收敛条件：确定 2–3 个可稳定测量的指标并设阈值。

### TD-9 Build 013 / 016 / 022 缺构建截图

- 现状：`docs/build-0NN-screenshot.png` 实际只覆盖 Build 001–012、014、015、017–021；Build 013、016、022 没有截图。此前只有 Build 013 在 README 目录说明里被标注「无图」，Build 016 与 Build 022 的缺失未在任何文档登记。
- 影响：这三个 Build 的视觉证据链缺失，回看时只能依赖文字验收与 CI 日志；UEFI 路径与 BIOS 路径的观感差异也没有可比对的图。
- 收敛条件：补拍 Build 013、016、022 的 QEMU 截图（Build 022 需含 `iso` 命令输出画面），或由维护者明确声明这三个 Build 不要求截图，并在 `README.md` 与本节同步说明。

## 已关闭

（暂无）
