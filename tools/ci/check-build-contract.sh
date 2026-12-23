#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# ============================================================
#  夔衡 Kuiheng — Build 准入契约校验
#
#  检查四件事（见 BUILD_POLICY.md）：
#    1) 公开 Build 的 changelog 是否带「主题/验收/已知限制」三行
#    2) 命名层一致：banner 产品行 / uname -s / repo 名 / version.h 不打架
#    3) 可重现构建：同环境两遍构建 sha256 一致
#    4) smoke 验收入口存在（boot_verify.py 等）
#
#  用法：
#    ./tools/ci/check-build-contract.sh              # 全查（含两遍构建）
#    ./tools/ci/check-build-contract.sh --no-build   # 只查文档/命名/smoke，不构建
#
#  退出码：0 全过；非 0 有 FAIL。CI 与本地同行为。
# ============================================================
set -uo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
cd "$ROOT"

NO_BUILD=0
[ "${1:-}" = "--no-build" ] && NO_BUILD=1

FAILED=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; FAILED=1; }

# ── 1. Build 契约三行 ────────────────────────────────────────
# 契约块唯一事实源：BUILD_LOG.md（可用 BUILD_LOG_FILE 覆盖，便于本地调试）。
# 每个 "#### Build NNN" 块必须含
# - **主题** / - **验收** / - **已知限制** 三行。
LOG_FILE="${BUILD_LOG_FILE:-BUILD_LOG.md}"
echo "== Build 契约三行（${LOG_FILE}） =="
[ -f "${LOG_FILE}" ] || fail "${LOG_FILE} 不存在（Build 契约事实源缺失）"
contract_issues=$(awk '
  /^#### Build [0-9]/ {
    if (num != "") check();
    num=$3; theme=0; ver=0; lim=0; next
  }
  /\*\*主题\*\*：/ { theme=1 }
  /\*\*验收\*\*：/ { ver=1 }
  /\*\*已知限制\*\*：/ { lim=1 }
  END { if (num != "") check() }
  function check() {
    if (!theme) print "主题 " num;
    if (!ver)   print "验收 " num;
    if (!lim)   print "已知限制 " num;
  }
' "${LOG_FILE}")
if [ -n "$contract_issues" ]; then
  while read -r kind n; do fail "Build $n 缺 '$kind' 行"; done <<< "$contract_issues"
else
  pass "${LOG_FILE} Build 契约块三行齐全"
fi

# ── 2. 命名层一致 ────────────────────────────────────────────
echo
echo "== 命名层一致 =="
vh=src/version.h
[ -f "$vh" ] || fail "$vh 不存在"
SYSNAME=$(grep -E '^#define KH_SYSNAME' "$vh" | sed -E 's/.*"([^"]+)".*/\1/')
[ "$SYSNAME" = "kuiheng" ] && pass "uname -s 名 = $SYSNAME（产品层）" \
  || fail "KH_SYSNAME 应为 kuiheng，实为 '$SYSNAME'"

# repo 名 = sysname + -kernel
REPO=$(basename "$ROOT")
[ "$REPO" = "${SYSNAME}-kernel" ] && pass "repo 名 = $REPO = sysname + -kernel" \
  || fail "repo 名 '$REPO' 与 sysname '$SYSNAME' 不一致"

# README 标题必须是产品名，不能是厂牌
head1=$(head -1 README.md)
echo "$head1" | grep -q '^# kuiheng-kernel' && pass "README 标题 = 产品名" \
  || fail "README 标题不是 '# kuiheng-kernel'"

# 厂牌不得作为 uname 的输出值 / 产品名定义。
# 注意：README 里 "there is no nightglean sysname" 是正面陈述，不能误判；
# 只查 version.h 的定义行 + `uname -s` 代码块里紧跟的输出行。
vend_bad=$(grep -nE 'KH_SYSNAME[^/]*nightglean|KH_PRODUCT_ASCII[^/]*nightglean|KH_PRODUCT_CJK[^/]*nightglean' "$vh" || true)
# 提取 ```console 块中 uname -s 后的第一行输出
uname_out=$(awk '/^\$ uname -s/{getline; print}' README.md | head -1)
[ "$uname_out" = "kuiheng" ] || [ -z "$uname_out" ] || vend_bad="$vend_bad uname输出=$uname_out"
[ -z "$vend_bad" ] && pass "厂牌未混入 uname/产品名定义（uname 输出=$uname_out）" \
  || { echo "$vend_bad"; fail "厂牌混入产品层"; }

# ── 3. 可重现构建 ────────────────────────────────────────────
echo
echo "== 可重现构建 =="
if [ "$NO_BUILD" = "1" ]; then
  echo "SKIP  --no-build：跳过两遍构建校验"
elif ! command -v make >/dev/null || ! command -v nasm >/dev/null; then
  fail "缺少 make/nasm，无法做可重现校验"
else
  make clean >/dev/null 2>&1
  if ! make -j1 >/tmp/kh-contract-b1.log 2>&1; then
    tail -20 /tmp/kh-contract-b1.log; fail "第 1 遍构建失败"
  else
    sha1=$(sha256sum build/kernel.bin | awk '{print $1}')
    make clean >/dev/null 2>&1
    if ! make -j1 >/tmp/kh-contract-b2.log 2>&1; then
      tail -20 /tmp/kh-contract-b2.log; fail "第 2 遍构建失败"
    else
      sha2=$(sha256sum build/kernel.bin | awk '{print $1}')
      [ "$sha1" = "$sha2" ] && pass "kernel.bin 两遍 sha256 一致 ($sha1)" \
        || fail "kernel.bin 两遍构建不同 ($sha1 vs $sha2)"
    fi
  fi
fi

# ── 4. smoke 验收入口 ────────────────────────────────────────
echo
echo "== smoke 验收入口 =="
for f in tools/verify/boot_verify.py tools/verify/kb_test.py; do
  [ -f "$f" ] && pass "$f 存在" || fail "$f 缺失"
done

echo
if [ "$FAILED" = "0" ]; then
  echo "✅ BUILD CONTRACT PASS"
else
  echo "❌ BUILD CONTRACT FAIL"
fi
exit "$FAILED"
