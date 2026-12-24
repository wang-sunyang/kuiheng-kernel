#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# 生成物一致性校验（技术债 TD-6）
#
#   docs/tech-debt.md TD-6（2026-12-24 已关闭；gfxfont/txtfont 残留见 TD-10）：src/ 下的生成物可以直接被手工编辑并绕过评审进仓库。
#   本脚本用仓库自带的生成脚本重新生成到临时目录，与已提交文件逐字节比对。
#
# 覆盖范围与残留：
#   1. src/fbcon_glyphs.h
#      生成器 tools/fbgen/gen_fbcon_glyphs.py，依赖 Pillow 与 DejaVu Sans Mono，
#      可离线复现，本脚本完整校验（含「生成器自身确定性」两次比对）。
#   2. src/gfxfont.c / src/gfxfont.h
#      生成链 tools/gfxfont/01_rasterize.py（ImageMagick convert + Noto Sans CJK SC）
#      -> glyphs.json -> tools/gfxfont/02_emit_c.py。中间物 glyphs.json 未入库，
#      缺少时无法重生成，本脚本跳过并在 TD-6 中登记为残留。
#   3. src/txtfont_glyphs.h
#      仓库内没有对应生成入口，跳过并在 TD-6 中登记为残留。
#
# 用法：
#   bash scripts/check-generated.sh                # 依赖缺失 -> SKIP，不阻断
#   CHECK_GENERATED_STRICT=1 bash scripts/check-generated.sh   # CI：依赖缺失 -> 失败
#
# 退出码：
#   0  全部校验通过，或按策略跳过
#   1  存在不一致、生成器不确定、生成失败，或严格模式下缺少校验依赖
set -euo pipefail

STRICT="${CHECK_GENERATED_STRICT:-0}"
PY="${PYTHON:-python3}"

REPO_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${REPO_ROOT}"

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "${TMP_DIR}"' EXIT

status=0

# ---------- 1. src/fbcon_glyphs.h ----------
fbcon_missing=""
if ! "${PY}" -c 'import PIL' >/dev/null 2>&1; then
        fbcon_missing="缺少 Python 包 Pillow"
elif ! "${PY}" - >/dev/null 2>&1 <<'PY'
import os, sys
cands = [
    "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
]
sys.exit(0 if any(os.path.exists(p) for p in cands) else 1)
PY
then
        fbcon_missing="缺少 DejaVuSansMono.ttf"
fi

if [ -n "${fbcon_missing}" ]; then
        if [ "${STRICT}" = "1" ]; then
                echo "FAIL src/fbcon_glyphs.h 无法校验：${fbcon_missing}（严格模式不允许静默跳过）"
                status=1
        else
                echo "SKIP src/fbcon_glyphs.h：${fbcon_missing}"
        fi
else
        if ! "${PY}" tools/fbgen/gen_fbcon_glyphs.py >"${TMP_DIR}/fbcon-1.h" 2>"${TMP_DIR}/fbcon-err.txt"; then
                echo "FAIL src/fbcon_glyphs.h 生成失败："
                sed -n '1,20p' "${TMP_DIR}/fbcon-err.txt"
                status=1
        elif ! "${PY}" tools/fbgen/gen_fbcon_glyphs.py >"${TMP_DIR}/fbcon-2.h" 2>/dev/null; then
                echo "FAIL src/fbcon_glyphs.h 第二次生成失败（生成器不稳定）"
                status=1
        elif ! cmp -s "${TMP_DIR}/fbcon-1.h" "${TMP_DIR}/fbcon-2.h"; then
                echo "FAIL src/fbcon_glyphs.h 两次生成结果不同，生成器不确定（字体或 Pillow 版本漂移）"
                status=1
        elif ! cmp -s src/fbcon_glyphs.h "${TMP_DIR}/fbcon-1.h"; then
                echo "FAIL src/fbcon_glyphs.h 与脚本重生成结果不一致（可能被手工编辑过）"
                echo "     修复方式：python3 tools/fbgen/gen_fbcon_glyphs.py > src/fbcon_glyphs.h 后重新提交"
                diff -u src/fbcon_glyphs.h "${TMP_DIR}/fbcon-1.h" | sed -n '1,40p' || true
                status=1
        else
                echo "OK   src/fbcon_glyphs.h 与脚本重生成结果一致（$(wc -c <src/fbcon_glyphs.h | tr -d ' ') 字节）"
        fi
fi

# ---------- 2. src/gfxfont.c / src/gfxfont.h ----------
if [ -f tools/gfxfont/glyphs.json ]; then
        if ! "${PY}" tools/gfxfont/02_emit_c.py tools/gfxfont/glyphs.json \
                "${TMP_DIR}/gfxfont.c" "${TMP_DIR}/gfxfont.h" >/dev/null 2>"${TMP_DIR}/gfxfont-err.txt"; then
                echo "FAIL src/gfxfont.c 生成失败："
                sed -n '1,20p' "${TMP_DIR}/gfxfont-err.txt"
                status=1
        else
                for pair in "gfxfont.c:${TMP_DIR}/gfxfont.c" "gfxfont.h:${TMP_DIR}/gfxfont.h"; do
                        committed="src/${pair%%:*}"
                        regenerated="${pair#*:}"
                        if ! cmp -s "${committed}" "${regenerated}"; then
                                echo "FAIL ${committed} 与脚本重生成结果不一致（可能被手工编辑过）"
                                diff -u "${committed}" "${regenerated}" | sed -n '1,40p' || true
                                status=1
                        else
                                echo "OK   ${committed} 与脚本重生成结果一致"
                        fi
                done
        fi
else
        echo "SKIP src/gfxfont.c、src/gfxfont.h：缺少 tools/gfxfont/glyphs.json"
        echo "     生成链需 ImageMagick convert 与 Noto Sans CJK SC，中间物未入库；残留记于 docs/tech-debt.md TD-10"
fi

# ---------- 3. src/txtfont_glyphs.h ----------
echo "SKIP src/txtfont_glyphs.h：仓库内无对应生成脚本；残留记于 docs/tech-debt.md TD-10"

if [ "${status}" -ne 0 ]; then
        echo ""
        echo "生成物一致性校验未通过。生成物只能由生成脚本产出，不得手工编辑。"
fi

exit "${status}"
