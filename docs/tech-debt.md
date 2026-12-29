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

### TD-10 gfxfont / txtfont 生成物仍无一致性校验

- 现状：`src/gfxfont.c`、`src/gfxfont.h` 的生成链 `tools/gfxfont/01_rasterize.py`（ImageMagick `convert` + Noto Sans CJK SC）→ `glyphs.json` → `02_emit_c.py`，中间物 `glyphs.json` 未入库，无法重生成；`src/txtfont_glyphs.h` 在仓库内没有生成入口。TD-6 关闭时这两项只能跳过。
- 影响：这两个文件仍可被手工编辑后提交而绕过评审，是 TD-6 原始风险中尚未收敛的部分。
- 收敛条件：把 `glyphs.json` 入库或改为构建期生成，并把 `txtfont_glyphs.h` 的生成入口补进 `tools/`，随后纳入 `scripts/check-generated.sh` 的校验范围；收敛前该脚本会持续打印 SKIP 行。

### TD-11 变更门禁不覆盖 push 事件（与 jvct 策略不同，保留为有意差异）

- 现状（2026-12-24 复核）：`.github/workflows/change-policy.yml` 只有 `pull_request` 与 `workflow_dispatch` 两个触发，没有 `push`；`jvct-new-campus-visualization` 的同名门禁额外在 `push: branches: [main]` 上运行。
- 为什么先不补：`scripts/check-changeset.sh` 判断 G1/G2 改动依赖 `PR_BODY`（Build 号或 `no-build: <理由>`）。push 事件没有 PR 描述，脚本落到 `HEAD~1` 区间后读到的是空 `PR_BODY`，凡触及代码路径的合并提交都会被判成「既无 Build 号也无 no-build 理由」，让 master 常态红叉；而 required check 只在 PR 上生效，这个红叉不增加任何阻断力，只污染提交状态。
- 两条可选收敛路径：① 保持现状，把 PR 门禁作为唯一阻断点，本条目改为口径说明后关闭；② 若确实要在 push 上跑，须在同一 PR 内把 workflow 的 `PR_BODY` 改为 `${{ github.event.pull_request.body || github.event.head_commit.message }}`，并确认合并提交标题满足脚本正则后再启用。
- 收敛条件：维护者选择 ① 或 ② 并在此记录结论。

### TD-12 本地工作区状态未纳入只读审计（需维护者本机确认）

- 现状：2026-12-24 的审计基于 codeload 快照（只含 tracked 文件、无 `.git`）与 GitHub REST API，审计环境无 `git` 命令行，因此 `git stash list`、未跟踪文件、本地未推送提交三项都无法取证。
- 影响：若维护者本机存在未推送提交或 stash，远端「已全部推送」的结论就不成立。
- 执行方法（维护者本机、仓库根目录逐条执行）：`git status --porcelain --untracked-files=all`、`git stash list`、`git log --branches --not --remotes --oneline`、`git ls-files --others --exclude-standard`；预期四条全部无输出，若输出则逐条决定推送、丢弃或转 issue。
- 收敛条件：维护者执行上述命令并把输出（或「全部为空」）记入本条目后关闭。

### TD-13 分支保护明细读取依赖 Administration 权限（需维护者凭据）

- 现状：匿名读 `GET /repos/wang-sunyang/kuiheng-kernel/branches/master/protection` 返回 401，只能读到 `GET /branches/master` 的 `protected=true`；无凭据条件下无法复核 `contexts` 明细。
- 口径沿用：本条不改写 TD-5 的实测记录（2026-12-24 以具备 `Administration` 读权限的凭据实测 `contexts=["change policy gate"]`、`strict=true`、`enforce_admins=false`、`rulesets` 为空）。
- 执行方法：由具备该权限的凭据发起一次只读请求，把 `required_status_checks.contexts`、`enforce_admins`、`required_approving_review_count`、`restrictions`、`allow_force_pushes`、`allow_deletions` 抄录回 TD-5；凭据不得写入仓库文件、日志或对话。
- 收敛条件：维护者在保护设置未变更的前提下完成一次带权限复核并回写 TD-5。

### TD-18 并发退出未覆盖

- 现状（2026-12-29，随 ADR-0004 登记）：`SYS_EXIT` 的生命周期只在「单核、无抢占」语义下成立——两次退出不可能同时发生，「退出中」的互斥仅由调度顺序保证，没有锁，也没有显式状态机互斥。ADR-0004 的 `EXITED` 中间态本身依赖一个前提：在 `space_destroy()` 于下一调度 tick 执行之前，该进程不会被再次调度。该前提靠约定维持，代码中没有任何断言。
- 影响：一旦引入抢占、多核或中断内重入，`space_destroy()` 可能与仍在使用该地址空间的路径并发，ADR-0004 第 2.1 节钉死的释放顺序（私有页 → 页表页 → 内核栈槽标 `reusable` → 清残留指针）不再安全，可能出现「释放页表后仍被访问」或「栈槽被复用后仍被 last-CR3 引用」。现有 `selftest` 第 9 项只覆盖单进程串行退出，无法暴露该场景。
- 收敛条件：引入抢占或多核之前，必须先补并发退出的互斥设计（锁、或声明回收路径不可重入并在入口加断言），并在 `selftest` 中增补「退出期间抢占」类用例；若长期不引入抢占，则明确声明该约束成立条件并写入 `docs/ARCHITECTURE.md`。

### TD-19 退出码已声明但无消费者

- 现状（2026-12-29，随 ADR-0004 登记）：`src/syscall.h:20` 声明 `SYS_EXIT` 的参数为 `EBX = exit code`，但当前内核没有 `wait` 类系统调用，也没有父子进程概念，退出码在进程控制块被回收时一并消失，没有任何读取者；`stats` 只统计 `exited=` / `reclaimed=` 计数，不记录最近一次退出码。
- 影响：外部无法据此判断进程为何结束，退出码目前只是 ABI 占位。Build 023 的验收因此不包含「退出码正确传递」一项，只能验证状态迁移与资源回收；若后续把不同语义（如 0 = 正常、非 0 = 异常）分配给新命令，缺少可校验的落点。
- 收敛条件：实现父子进程关系与 `wait` 类系统调用，让退出码有真实消费者并在 `selftest` 中断言；或在 `BUILD_LOG.md` 对应 Build 的「不包含」中明确声明退出码长期仅作占位。

## 已关闭

### TD-6 生成头文件缺少一致性校验（已关闭 2026-12-24）

- 结论：新增 `scripts/check-generated.sh`，在 `change policy gate` 中以 `CHECK_GENERATED_STRICT=1` 重新生成 `src/fbcon_glyphs.h` 并与已提交文件逐字节比对；不一致、生成器两次输出不同、缺少 Pillow 或 DejaVu Sans Mono 一律 FAIL，CI 阻断合并。
- 证据：本地以严格模式对 master 快照实跑，输出 `OK   src/fbcon_glyphs.h 与脚本重生成结果一致（13778 字节）`；篡改任一字节后打印 `FAIL ... 与脚本重生成结果不一致（可能被手工编辑过）` 并以非零退出。
- 覆盖范围：`src/fbcon_glyphs.h` 完整校验，含「生成器自身确定性」两次比对。
- 残留：`src/gfxfont.c`、`src/gfxfont.h`、`src/txtfont_glyphs.h` 当前无法重生成，脚本按策略跳过，改由 TD-10 单独跟踪。

### TD-14 `scripts/check-changeset.sh` 仓库内权限为 100644（已关闭 2026-12-24）

- 结论：权限位改为 `100755`，与同目录 `api-diff.sh`、`check-generated.sh`、`pr-size-check.sh` 一致；文件内容未改动一字节。
- 证据：`git ls-tree HEAD scripts/` 回读该文件 mode 为 `100755`；改动前直接执行报 Permission denied，改动后 `./scripts/check-changeset.sh` 越过权限检查、直接进入改动集计算并打印「未找到 git，无法计算改动集」，说明执行位已生效。
- 影响面：仅影响本地直接执行脚本的场景；CI 以 `bash scripts/check-changeset.sh` 调用，行为不变。

### TD-15 README/CHANGELOG 把 Build 契约起点写成 014（已关闭 2026-12-24）

- 结论：`BUILD_LOG.md` 里存在完整的 `#### Build 013 — 双路径引导与系统调用安全` 契约块，主题/验收/已知限制三行齐全，因此契约起点是 013 而非 014。`README.md`（4 处）、`README.zh-CN.md`（3 处）、`CHANGELOG.md`（1 处）同步改为 013；`CHANGELOG.md` 保留原叙述并加「原文误记为 014，2026-12-24 校正」注记，不删除历史记录。
- 证据：`grep -n "^#### Build" BUILD_LOG.md` 最末一条为 `#### Build 013`，其下 `- **主题**`、`- **验收**`、`- **已知限制**` 三行完整。

### TD-16 文档把架构演进区间写成 008–021（已关闭 2026-12-24）

- 结论：三处「008–021」同步改为「008–022」——`README.md`（架构段落）、`README.zh-CN.md`（同一段落的中文版，审计漏项，本轮补改）、`docs/ARCHITECTURE.md` 与 `docs/ARCHITECTURE.zh-CN.md` 的一级标题。另把 `docs/BUILD-VERIFICATION.md` 的「Build 014–021 的验收记录…」改为「Build 013–022」，与 `BUILD_LOG.md` 声明的契约块覆盖范围一致。
- 证据：`README.md` 的 Build 总表里 Latest public Build 已是 `022`，其摘要即 `address-space isolation slice: iso shows both CR3s, the PDE0 tables and the private vs. shared frames`；`BUILD_LOG.md` 的补录说明写明「契约块覆盖范围自此为 Build 013–022」。
- 说明：`docs/ARCHITECTURE.md`、`docs/VISION.md` 中「Build 014 自愈重生」「Build 014：进程自愈重生」是事实描述（014 的主题即自愈重生），不在本次修正范围内。

### TD-17 截图目录覆盖声明与目录实际内容不符（已关闭 2026-12-24）

- 结论：`BUILD_LOG.md` 的 Build 013 契约块写「截图目录仅覆盖 001–012、014–021」，暗示 016 有截图；实际 `docs/` 下只有 001–012、014、015、017–021 共 19 张 `build-NNN-screenshot.png`，016 仅有 `docs/build-016-timing.txt`（时序原始记录），013 与 022 无图。已改为「001–012、014、015、017–021（013、016、022 无图；016 仅有 `docs/build-016-timing.txt` 时序记录）」。
- 证据：`ls docs/*.png` 的编号集合为 001–012、014、015、017–021；`ls docs/ | grep build-` 多出的唯一非图片文件是 `build-016-timing.txt`。
- 交叉验证：`README.md` 的目录树注释本来就写「001–012、014、015、017–021 的 QEMU 截图（013、016、022 无图）」，与目录实际一致，故以 README 口径为准、修 BUILD_LOG。

### TD-9 Build 013 / 016 / 022 缺构建截图（已关闭 2026-12-29）

- 结论：三张截图已按各自历史 commit 的真实构建产物补拍，截图目录现覆盖 Build 001–022 全部编号。
- 证据（全部为真实 QEMU 运行 + HMP `screendump`，无合成/复用）：
  - `docs/build-013-screenshot.png`：由 tag `build-013`（`a228917`）构建，`make uefi && make esp` + OVMF `OVMF_CODE_4M.fd` 启动，1280×800；画面含 `夔衡 Kuiheng 0.1.0 — a nightglean kernel`、NGFS 自检、`CR0 ... UEFI/GOP`。8 秒与 16 秒两次抓屏字节一致，画面稳定。
  - `docs/build-016-screenshot.png`：由 `7ddaf6c` 以 `make BANNER=release uefi && make esp` 构建 + OVMF 启动，1280×800；串口六行发布版文案完整（presents 后无空行，350ms 时序由 `docs/build-016-timing.txt` 独立记录）。
  - `docs/build-022-screenshot.png`：由 `ca25231` 的 BIOS 镜像启动，经 PS/2 键盘真实输入 `iso` 后抓屏，720×400；含 `=== ADDRESS SPACE ISOLATION (Build 022) ===` 两进程 CR3/PDE0/私有页与共享页 `0xB0000` 对照、`RESULT: 8 passed, 0 failed`。
- 口径同步：`README.md` 目录树注释、`BUILD_LOG.md` Build 013 已知限制、`docs/ARCHITECTURE-STAGES.md` S11 遗留项均已更新为「有图」。013/016 为 UEFI/GOP 1280×800，与 BIOS 路径 720×400 尺寸不同，属真实 GOP 分辨率差异，未做缩放。
- 环境说明：2026-12-24 复核时云端沙箱无 QEMU/OVMF 的判断对当时环境成立；2026-12-29 该沙箱已具备 `qemu-system-x86_64` 8.2.2、`/usr/share/OVMF/OVMF_CODE_4M.fd` 与 `mtools`，故本项得以收敛。


