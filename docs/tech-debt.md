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

### TD-5 PR 上的 required check 只覆盖 change policy gate

- 现状（2026-12-24 实测）：以具备 `Administration` 读权限的凭据读 `GET /repos/wang-sunyang/kuiheng-kernel/branches/master/protection` 返回 200，得到 `required_status_checks.strict=true`、`contexts=["change policy gate"]`（`checks` 中 `app_id=15368`，即 GitHub Actions）、`enforce_admins=false`、`required_approving_review_count=0`、`restrictions=null`、`allow_force_pushes=false`、`allow_deletions=false`；`GET /rulesets` 返回空数组，没有额外规则集。
- 口径修正：2026-12-23 条目写「`change policy gate`、`kuiheng-build013-uefi`、`kuiheng-build013-legacy-replay` 三个检查均已在 master 上 active」，那是 workflow 的运行状态，不等于 required check 清单。实测 required check 只有 `change policy gate` 一项，另两个构建 workflow 不是 required。
- 影响：构建类两个 workflow 失败不会阻断合并；`enforce_admins=false` 使管理员可绕过保护直推。真正阻断合并的只有治理脚本这一层。
- 收敛条件：由维护者决定是否把两个构建 workflow 设为 required、是否开启 `enforce_admins`；变更须在仓库设置页执行，并在此记录变更前后的 `contexts` 清单。本条目不由文档 PR 自行改动保护设置。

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

- 环境与执行路径（2026-12-24 复核）：补拍所需条件与当前阻塞——
  1. 宿主机需 `qemu-system-x86_64` 与 OVMF/edk2 固件（如 `/usr/share/OVMF/OVMF_CODE.fd`）。Build 013、016 走 UEFI/GOP 路径，Build 022 需在 guest shell 输入 `iso` 后截取输出画面。
  2. 截图按现有命名存入 `docs/build-0NN-screenshot.png`。
  3. `README.md` 目录说明里「013、016、022 无图」的表述须改为有图，并与本节收敛条件、`BUILD_LOG.md` 对应 Build 块的说法同步。
  4. 当前维护者所用云端沙箱不具备该条件：无 `qemu-system-x86_64`、`qemu-img`、OVMF 固件、`docker`、`podman`，`uid=1000` 非 root，`/usr` 不可写且 `sudo` 不可用，无法安装或在容器内取得 KVM。因此本项只能在具备虚拟化能力的宿主机由维护者执行，仓库侧不伪造截图。

### TD-10 gfxfont / txtfont 生成物仍无一致性校验

- 现状：`src/gfxfont.c`、`src/gfxfont.h` 的生成链 `tools/gfxfont/01_rasterize.py`（ImageMagick `convert` + Noto Sans CJK SC）→ `glyphs.json` → `02_emit_c.py`，中间物 `glyphs.json` 未入库，无法重生成；`src/txtfont_glyphs.h` 在仓库内没有生成入口。TD-6 关闭时这两项只能跳过。
- 影响：这两个文件仍可被手工编辑后提交而绕过评审，是 TD-6 原始风险中尚未收敛的部分。
- 收敛条件：把 `glyphs.json` 入库或改为构建期生成，并把 `txtfont_glyphs.h` 的生成入口补进 `tools/`，随后纳入 `scripts/check-generated.sh` 的校验范围；收敛前该脚本会持续打印 SKIP 行。

## 已关闭

### TD-6 生成头文件缺少一致性校验（已关闭 2026-12-24）

- 结论：新增 `scripts/check-generated.sh`，在 `change policy gate` 中以 `CHECK_GENERATED_STRICT=1` 重新生成 `src/fbcon_glyphs.h` 并与已提交文件逐字节比对；不一致、生成器两次输出不同、缺少 Pillow 或 DejaVu Sans Mono 一律 FAIL，CI 阻断合并。
- 证据：本地以严格模式对 master 快照实跑，输出 `OK   src/fbcon_glyphs.h 与脚本重生成结果一致（13778 字节）`；篡改任一字节后打印 `FAIL ... 与脚本重生成结果不一致（可能被手工编辑过）` 并以非零退出。
- 覆盖范围：`src/fbcon_glyphs.h` 完整校验，含「生成器自身确定性」两次比对。
- 残留：`src/gfxfont.c`、`src/gfxfont.h`、`src/txtfont_glyphs.h` 当前无法重生成，脚本按策略跳过，改由 TD-10 单独跟踪。

