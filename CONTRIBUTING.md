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
- 不得为了让改动通过而修改门禁脚本、放宽断言、跳过失败用例，或使用 `--no-verify`。

## 六、不要提交

- `BUILD/` 构建产物。
- 凭据、私钥、内网地址、个人可定位信息。
- 生成头文件的手工修改（`src/fbcon_glyphs.h`、`src/gfxfont.c`、`src/txtfont_glyphs.h` 应改生成脚本后重新生成）。
- 未闭合主题的实验性大改（放分支或 `BUILD_POLICY.md` 允许的 hotfix 路径之外一律不发）。
