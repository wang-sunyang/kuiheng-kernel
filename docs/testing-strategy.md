# 测试策略

本文件说明夔衡 kuiheng-kernel 现有的验证层级与不适用项。**门禁的阻断效力以 `docs/engineering/change-policy.md` 第三节为准**，本文件只描述怎么测、测到什么程度，不重复定义门禁。

## 一、为什么没有常规单元测试

夔衡是 freestanding 内核：不使用标准库、不能链接 host 运行时、代码在 ring 0 与 ring 3 之间切换，绝大多数模块无法在 host 上实例化。因此本仓库的验证走「**静态契约 → 可重现构建 → QEMU 上机 → 真机人工**」四层，而不是 xUnit/pytest 风格的单测。

当前**不使用**host 侧单元测试框架，也**没有**覆盖率统计；这是有意识的取舍，不是遗漏（见 `docs/tech-debt.md` TD-4）。

## 二、四层验证

| 层级 | 工具 | 覆盖对象 | 何时必跑 |
|---|---|---|---|
| L1 静态契约 | `tools/ci/check-build-contract.sh --no-build` | Build 三行契约、命名层一致性、smoke 入口存在性 | 每次 PR |
| L2 可重现构建 | `tools/ci/repro_debian12.sh` | 同一环境两次构建 sha256 一致；`debian:12` 固定 gcc 12.2.0 / GNU ld 2.40 | 每次 PR 及以上 |
| L3 QEMU 上机 | `tools/verify/boot_verify.py`、`tools/verify/uefi_verify.py`、`tools/verify/efi_verify.py`、`tools/verify/kb_test.py`、`tools/verify/hmp.py` | BIOS 与 UEFI 双路径启动、串口断言、画面采样、104 个 scancode 对照、PE32+ 结构 | 每次 PR 及以上 |
| L4 真机 | `docs/REAL-HARDWARE-VERIFICATION.md` 的人工程序 | OVMF 覆盖不到的部分：真固件、真实键盘时序、GPU 时序、Secure Boot 拒绝行为 | 公开 Build |

## 三、L3 的判定方式

验证脚本以「串口日志断言 + 画面采样」为主，不比对整屏像素：

- `boot_verify.py`：启动 QEMU，读取串口输出并断言关键行；本地与 GitHub Actions 使用同一套脚本。
- `uefi_verify.py`：经 OVMF（无 CSM 固件）启动，采样前 400k 像素判断分辨率、颜色集合与非黑像素数。
- `efi_verify.py`：静态校验 `BOOTX64.EFI` 的 PE32+ 结构、Subsystem 是否为 10、`.reloc` 是否非空，并比对内嵌 `kernel.bin` 与本次构建产物是否逐字节一致。
- `kb_test.py`：`kb_last_ascii` / `kb_last_scancode` 的地址随 `.bss` 变化，脚本每次用 `nm` 现查，不写死地址。
- `hmp.py`：QEMU HMP 最小驱动，用 `pmemsave` 取 VGA 显存（`0xA0000`，64000 B）做画面判读。

脚本依赖的地址必须现查，不得硬编码；新增断言优先走串口文本，避免画面像素抖动导致的假失败。

## 四、不适用项与原因

| 层级 | 状态 | 原因 |
|---|---|---|
| host 单元测试 | 不适用 | freestanding，无 host 运行时；模块依赖 ring 0 权限与硬件状态 |
| 覆盖率统计 | 不适用 | 无插桩运行时；QEMU 侧采样成本高，暂不引入 |
| 集成/E2E | 不适用 | 无网络、无外部服务，端到端即「能 boot 并跑通 shell 命令」，已由 L3 覆盖 |
| 性能基准 | 部分覆盖 | 仅有 `docs/build-016-timing.txt` 这类单点计时，无回归阈值 |
| 数据迁移测试 | 不适用 | NGFS 为内存盘，无持久化迁移 |

## 五、测试数据的约束

- 不引入二进制测试夹具；测试用镜像由 `make` 现场构建。
- `.kuiheng-ci/chunk-*` 是归档的补丁重放载荷（xz + base64 分片），由 `kuiheng-build013-legacy-replay` 工作流在手动触发时重组校验，不是测试数据目录，也不参与常规 CI。
- 画面截图（`docs/build-*-screenshot.png`）是记录，不是断言依据。
