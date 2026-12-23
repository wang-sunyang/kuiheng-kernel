# ADR-0002：源文件统一 SPDX 许可证头

- 状态：已接受
- 日期：2026-12-23
- 关联 PR：`chore/spdx-headers`
- 关联决策：ADR-0001（采用 MIT 许可证）

## 一、背景

ADR-0001 已将仓库许可证定为 MIT，根目录 `LICENSE` 落地，README 双语许可证章节同步。但 `src/`、`uefi/`、`tools/`、`scripts/` 下的源文件本身不含任何许可证标识。

由此产生两个具体问题：

1. 单个源文件被复制、粘贴或嵌入其它项目时，脱离仓库上下文后无法判断其许可状态，默认落入「保留所有权利」，与 MIT 授予的许可范围矛盾。
2. 机器可读性缺失。`licensee`、`REUSE`、SCANCODE 等工具只能依赖 `LICENSE` 文件推断全仓许可，无法逐文件核验，也无法区分未来的例外文件。

《探讨报告》方法论中「先决策再承诺、ADR 留痕、每源文件 SPDX」三项要求，前两项已由 ADR-0001 完成，本 ADR 落地第三项。

## 二、决策

为仓库内全部带注释语法的源文件，在文件首部插入单行 SPDX 标识：

| 文件类型 | 插入形式 | 位置 |
| --- | --- | --- |
| `.c` `.h` `.ld` | `/* SPDX-License-Identifier: MIT */` | 文件第 1 行 |
| `.asm` | `; SPDX-License-Identifier: MIT` | 文件第 1 行 |
| `.sh` `.py` | `# SPDX-License-Identifier: MIT` | 有 shebang 时插在其后一行，否则第 1 行 |
| `Makefile` | `# SPDX-License-Identifier: MIT` | 文件第 1 行 |
| `.yml`（workflow） | `# SPDX-License-Identifier: MIT` | 文件第 1 行 |

不插入 SPDX 头：`docs/**`、`README*.md`、`BUILD_LOG.md` 等纯文档（许可证由根 `LICENSE` 与 README 章节承担），以及二进制与图片资源。

### 2.1 生成文件的处理

以下 4 个文件由脚本生成，手改会在重跑生成器后丢失，因此采取「生成器模板 + 生成结果」双写：

| 生成文件 | 生成器 | 生成器是否在仓库内 |
| --- | --- | --- |
| `src/fbcon_glyphs.h` | `tools/fbgen/gen_fbcon_glyphs.py`（输出到 stdout） | 是，已同步 |
| `src/gfxfont.c` | `tools/gfxfont/02_emit_c.py` | 是，已同步 |
| `src/gfxfont.h` | `tools/gfxfont/02_emit_c.py` | 是，已同步 |
| `src/txtfont_glyphs.h` | `/tmp/g12/gen_txtfont.py` | **否**，生成器未入库 |

前三者在生成器的输出列表头部增加一行 SPDX 输出语句，保证重跑后标识仍在。第四个的生成器不在仓库内，本轮只能直接改生成结果，重跑会丢失——此为已知限制，见第五节。

### 2.2 命中的门禁路径与 ADR 依据

本次改动触及 `scripts/check-changeset.sh` 中 `G3_PATHS` 的全部 5 个路径：

`src/syscall.h`、`src/linker.ld`、`uefi/link.ld`、`src/bootinfo.h`、`Makefile`。

`G3_PATHS` 是路径前缀式机械匹配，只要改动落在这些文件上就要求 ADR，不区分改动性质。本次改动在每个文件仅新增 1 行注释，未触及任何声明、编号、段布局、链接脚本语句或编译参数。为满足门禁并留下判断依据，特出本 ADR，并主张本次改动实质为 **G1**（触及 `src/` `uefi/` `Makefile` 但不改变对外可观察行为）。

改动同时落在 `scripts/**` 与 `.github/workflows/**`（属 G0 治理路径）。按「所有改动须独立 PR」的精神，通常应分级拆开；但 SPDX 覆盖若分批落地会长期停在部分文件有标识、部分没有的不一致中间态，且每批都要重复一遍全量核验。因此本 ADR 选择原子落地，代价是本 PR 跨 G0/G1/G3 三级，由评审者逐行确认「全部为注释新增、零删除」。

## 三、备选方案

| 方案 | 未采纳原因 |
| --- | --- |
| 只在根 `LICENSE` 声明许可 | 文件脱离仓库后许可状态不明；机器不可逐文件核验 |
| 只覆盖 `src/` 内核主体 | `uefi/` 与 `tools/` 同为原创代码，遗漏会留下同样的判断歧义 |
| 采用完整 REUSE 规范（`.reuse/dep5` + 每文件头 + LICENSES/ 目录） | REUSE 额外要求文件头含 `SPDX-FileCopyrightText` 且许可全文放 `LICENSES/`，与现有根 `LICENSE` 布局冲突。当前价值不足以抵消改造成本，可后续再迁 |
| 在每文件写完整版权行 | 版权行集中在 `LICENSE` 与 ADR-0001 单一事实源更易维护；文件头只放标识符避免多处版权年份漂移 |

## 四、影响

- 构建产物：预期无变化。C 预处理器与编译器丢弃注释；nasm 丢弃 `;` 注释；链接脚本忽略 `/* */`；Shell 与 Python 的 `#` 行在 shebang 之后为普通注释。
- ABI / 内存布局 / 镜像规格 / 引导协议：无变化，不涉及任何声明或常量。
- 工具链版本：无变化。
- 仓库体积：55 个文件各新增 1 行，约 +2 KB。

## 五、验证与回滚

### 已执行

- 55 个待改文件逐一做 unified diff 比对：全部为新增行，**删除行 0**。
- `python3 -m py_compile`：6 个 `.py` 全部通过。
- `bash -n`：5 个 `.sh` 全部通过。
- 生成器模板改动后走 `python3 -m py_compile` 语法校验。
- 门禁脚本影响面核对：`scripts/api-diff.sh` 仅解析 `#define SYS_<NAME> <number>` 行并过滤注释，SPDX 头不会影响其结论；`scripts/pr-size-check.sh` 始终 `exit 0`，不会阻断。

### 未执行（需维护者本地补验）

沙箱环境仅具备 `gcc`、`ld`、`make`、`clang`，**缺 `nasm` 与 `qemu-system-i386`**，无法完成 G1 要求的「boot 到 banner 且 smoke 通过」。因此本 ADR 明确记录：

- 可重现构建 `tools/ci/repro_debian12.sh`
- QEMU boot 验收 `tools/verify/boot_verify.py`

两项均未在本轮执行，需维护者在具备完整工具链的环境补跑后再合并。

### 回滚

改动可逐行回滚：删除每个文件首部的 SPDX 注释行，并回退两个生成器模板中的 SPDX 输出语句即可完全还原，不涉及数据迁移，无状态残留。

## 六、已知限制

1. `src/txtfont_glyphs.h` 的生成器 `/tmp/g12/gen_txtfont.py` 不在仓库内，后续重跑该脚本会覆盖掉 SPDX 头。建议后续把该生成器收入 `tools/txtfont/` 并同步模板。
2. 本 ADR 未覆盖 `docs/**` 与 Markdown 文档，若将来要求文档也带 SPDX，需另行决策。
3. 未做 `SPDX-FileCopyrightText`，版权归属仍以 `LICENSE` 与 ADR-0001 为唯一事实源。
