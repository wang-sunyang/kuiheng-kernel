#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# 夔衡 Kuiheng — 变更策略门禁（阶段 2）
#
# 依据：docs/engineering/change-policy.md 第三节「门禁清单」与第一节「改动分级」。
# 本脚本只做判定与提示，不修改任何文件；CI 与本地使用同一套逻辑。
#
# 用法：
#   scripts/check-changeset.sh [base-ref] [head-ref]
#   缺省 base-ref = origin/master，head-ref = HEAD
#
# 退出码：0 通过 / 1 阻断 / 2 环境不满足（无法比较 base）

set -uo pipefail

BASE_REF="${1:-origin/master}"
HEAD_REF="${2:-HEAD}"

GOV_PREFIXES=("docs/" ".github/" "scripts/" "BUILD_POLICY.md" "BUILD_LOG.md" "README.md" "README.zh-CN.md" "CONTRIBUTING.md" "GOVERNANCE.md" "AGENTS.md" "AUTHORS.md" ".mailmap" "LICENSE")
G3_PATHS=("src/syscall.h" "src/linker.ld" "uefi/link.ld" "src/bootinfo.h" "Makefile")
CODE_PREFIXES=("src/" "uefi/" "tools/")
CONTRACT_FILE="BUILD_LOG.md"

say()  { printf '%s\n' "$*"; }
head1() { printf '\n== %s ==\n' "$*"; }

if ! command -v git >/dev/null 2>&1; then
  say "错误：未找到 git，无法计算改动集。"
  exit 2
fi

if ! git rev-parse --git-dir >/dev/null 2>&1; then
  say "错误：当前目录不是 git 仓库。"
  exit 2
fi

if ! git rev-parse --verify --quiet "${BASE_REF}" >/dev/null; then
  say "错误：无法解析 base-ref '${BASE_REF}'。请先 fetch（例如 git fetch origin master）。"
  exit 2
fi

CHANGED="$(git diff --name-only "${BASE_REF}"..."${HEAD_REF}" || true)"
if [ -z "${CHANGED}" ]; then
  say "无改动：${BASE_REF}...${HEAD_REF} 为空，视为通过。"
  exit 0
fi

TOTAL=0
CODE_HIT=0
G3_HIT=0
BODY_GOV_ONLY=1
CONTRACT_CHANGED=0

while IFS= read -r f; do
  [ -z "$f" ] && continue
  TOTAL=$((TOTAL + 1))
  [ "$f" = "${CONTRACT_FILE}" ] && CONTRACT_CHANGED=1
  is_gov=0
  for p in "${GOV_PREFIXES[@]}"; do
    case "$f" in "$p"*) is_gov=1 ;; esac
  done
  if [ "$is_gov" -eq 0 ]; then
    for p in "${CODE_PREFIXES[@]}"; do
      case "$f" in "$p"*) CODE_HIT=$((CODE_HIT + 1)); BODY_GOV_ONLY=0 ;; esac
    done
  else
    for p in "${CODE_PREFIXES[@]}"; do
      case "$f" in "$p"*) BODY_GOV_ONLY=0 ;; esac
    done
  fi
  for p in "${G3_PATHS[@]}"; do
    if [ "$f" = "$p" ]; then G3_HIT=$((G3_HIT + 1)); fi
  done
done <<< "${CHANGED}"

head1 "改动集"
say "文件数：${TOTAL}"
say "代码文件数（src/ uefi/ tools/）：${CODE_HIT}"
say "G3 关键路径命中：${G3_HIT}"

head1 "改动分级初判"
if [ "${BODY_GOV_ONLY}" -eq 1 ]; then
  say "G0 治理类：仅触及治理路径，无需 Build 号。"
else
  say "G1 及以上：触及代码或构建路径，需要分级声明（见下）。"
fi

FAIL=0

# ---- 1. G1 及以上必须声明 Build 号或 no-build 理由 ----
if [ "${CODE_HIT}" -gt 0 ]; then
  head1 "Build 号 / no-build 声明"
  DESC=""
  if [ -n "${PR_BODY:-}" ]; then
    DESC="${PR_BODY}"
  elif command -v gh >/dev/null 2>&1; then
    DESC="$(gh pr view --json body -q .body 2>/dev/null || true)"
  fi
  if [ -z "${DESC}" ]; then
    say "提示：无法读取 PR 描述（未设置 PR_BODY 且 gh 不可用），跳过声明检查。"
    say "      本地运行时请设置 PR_BODY，或手动确认已在 PR 中写明 Build 号。"
  else
    BUILD_NO="$(printf '%s' "${DESC}" \
      | grep -Eo 'Build[[:space:]]*(0[0-9]{2}|[0-9]{3})' \
      | head -n 1 \
      | grep -Eo '[0-9]{2,3}$' || true)"
    if [ -n "${BUILD_NO}" ]; then
      say "通过：PR 描述含 Build 号 Build ${BUILD_NO}。"

      # ---- 1b. 与 BUILD_LOG.md Build 契约块交叉校验（不靠描述文本单独成立）----
      head1 "Build 契约交叉校验（${CONTRACT_FILE}）"
      if [ ! -f "${CONTRACT_FILE}" ]; then
        say "阻断：缺少 ${CONTRACT_FILE}，无法核对 Build 契约块。"
        say "      依据：BUILD_POLICY.md 第六节「Build 记录模板」。"
        FAIL=1
      elif ! grep -Eq "^#### Build ${BUILD_NO}([^0-9]|\$)" "${CONTRACT_FILE}"; then
        say "阻断：PR 声明了 Build ${BUILD_NO}，但 ${CONTRACT_FILE} 中没有对应的 '#### Build ${BUILD_NO}' 契约块。"
        if [ "${CONTRACT_CHANGED}" -eq 1 ]; then
          say "      本次已改动 ${CONTRACT_FILE}，但未写入该 Build 的契约块。"
        else
          say "      本次也未改动 ${CONTRACT_FILE}：Build 记录必须与代码同 PR 落地。"
        fi
        say "      依据：BUILD_POLICY.md 第六节「Build 记录模板」，BUILD_LOG.md 需写明做了什么、没做什么、已知限制。"
        FAIL=1
      else
        CONTRACT_LINES="$(awk -v n="${BUILD_NO}" '
          $0 ~ ("^#### Build " n "([^0-9]|$)") { inb = 1; next }
          inb && /^#### / { inb = 0 }
          inb && /\*\*主题\*\*/     { t = 1 }
          inb && /\*\*验收\*\*/     { v = 1 }
          inb && /\*\*已知限制\*\*/ { l = 1 }
          END { printf "%d %d %d\n", t + 0, v + 0, l + 0 }
        ' "${CONTRACT_FILE}")"
        set -- ${CONTRACT_LINES}
        HAS_T="${1:-0}"; HAS_V="${2:-0}"; HAS_L="${3:-0}"
        MISSING=""
        [ "${HAS_T}" -eq 1 ] || MISSING="${MISSING} 主题"
        [ "${HAS_V}" -eq 1 ] || MISSING="${MISSING} 验收"
        [ "${HAS_L}" -eq 1 ] || MISSING="${MISSING} 已知限制"
        if [ -n "${MISSING}" ]; then
          say "阻断：${CONTRACT_FILE} 中 Build ${BUILD_NO} 的契约块缺少字段：${MISSING}"
          say "      三行齐全才算契约：主题（一句话）、验收（可复制命令 + 预期结果）、已知限制。"
          say "      依据：BUILD_POLICY.md 第 3 行「没有主题、验收、限制，就只是 snapshot，不是 Build」。"
          FAIL=1
        else
          say "通过：${CONTRACT_FILE} 中 Build ${BUILD_NO} 契约块三行齐全（主题 / 验收 / 已知限制）。"
        fi
      fi
    elif printf '%s' "${DESC}" | grep -Eqi 'no-build:[[:space:]]*[^[:space:]]'; then
      # ---- 1c. no-build 必须附维护者确认行（change-policy 第一节 G1 行）----
      head1 "no-build 维护者确认检查"
      DESC_CLEAN="$(printf '%s\n' "${DESC}" | sed '/<!--/,/-->/d')"
      if printf '%s\n' "${DESC_CLEAN}" | grep -Eqi '^[[:space:]>*-]*no-build-approved-by:[[:space:]]*[^[:space:]]'; then
        say "通过：no-build 已附维护者确认行（no-build-approved-by）。"
        say "提示：no-build 不做 Build 契约交叉校验；若实际包含用户可见变化，应按 BUILD_POLICY.md 发号并补契约块。"
      else
        say "阻断：PR 声明了 no-build，但正文缺少维护者确认行。"
        say "      请在 PR 正文追加一行：no-build-approved-by: <维护者姓名或评论链接>"
        say "      提交者自声明不构成批准；HTML 注释内的示例不计入校验。"
        say "      依据：docs/engineering/change-policy.md 第一节 G1 行；CONTRIBUTING.md 7.2。"
        FAIL=1
      fi
    else
      say "阻断：触及代码路径，但 PR 描述既未给出 Build 号，也未给出 'no-build: <理由>'。"
      say "      规则见 docs/engineering/change-policy.md 第一节 G1/G2 行。"
      FAIL=1
    fi
  fi
fi

# ---- 2. G3 必须附 ADR ----
if [ "${G3_HIT}" -gt 0 ]; then
  head1 "G3 破坏性改动：ADR 检查"
  G3_LIST="$(while IFS= read -r f; do
      for p in "${G3_PATHS[@]}"; do [ "$f" = "$p" ] && printf '  - %s\n' "$f"; done
    done <<< "${CHANGED}")"
  printf '%s\n' "${G3_LIST}"
  ADR_NEW="$(while IFS= read -r f; do
      case "$f" in docs/adr/[0-9][0-9][0-9][0-9]-*.md) printf '%s\n' "$f" ;; esac
    done <<< "${CHANGED}")"
  if [ -n "${ADR_NEW}" ]; then
    say "通过：本次新增 ADR（不含模板）。"
    printf '%s\n' "${ADR_NEW}" | sed 's/^/  - /'
  elif printf '%s' "${PR_BODY:-}" | grep -Eqi 'ADR:[[:space:]]*docs/adr/[0-9]{4}'; then
    say "通过：PR 描述引用了 ADR。"
  else
    say "阻断：触及 ABI / 内存布局 / 镜像规格 / 引导协议 / 构建工具链，必须附 ADR。"
    say "      模板：docs/adr/_template.md；规则：change-policy.md 第一节 G3 行。"
    FAIL=1
  fi
fi

# ---- 3. Build 契约兜底 ----
head1 "Build 契约（兜底）"
if [ -x tools/ci/check-build-contract.sh ]; then
  if bash tools/ci/check-build-contract.sh --no-build; then
    say "通过：tools/ci/check-build-contract.sh --no-build"
  else
    say "阻断：tools/ci/check-build-contract.sh --no-build 未通过。"
    FAIL=1
  fi
else
  say "提示：未找到 tools/ci/check-build-contract.sh，跳过。"
fi

head1 "结论"
if [ "${FAIL}" -ne 0 ]; then
  say "FAILED：存在未满足的策略要求，见上文阻断项。"
  exit 1
fi
say "PASSED：策略检查全部满足。"
say "注意：本门禁不替代构建、启动与真机验证，见 docs/engineering/change-policy.md 第三节。"
exit 0
