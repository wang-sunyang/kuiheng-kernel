#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# 夔衡 Kuiheng — PR 体积软阈值检查
#
# 依据：docs/engineering/change-policy.md 第二节「软阈值」。
# 本脚本**永不阻断**（始终 exit 0），只输出是否超出阈值，供评审者判断是否要求拆 PR。
#
# 用法：scripts/pr-size-check.sh [base-ref] [head-ref]
#
# 实现注意：排除规则一律使用 bash 内置 case 匹配，不使用 awk -v 正则，
# 避免 mawk 将 '\.' 视为未知转义后退化为通配点号的同类问题。

set -uo pipefail

BASE_REF="${1:-origin/master}"
HEAD_REF="${2:-HEAD}"

LIMIT_LINES=400
LIMIT_FILES=10
LIMIT_MODULES=2

if ! git rev-parse --verify --quiet "${BASE_REF}" >/dev/null; then
  printf '提示：无法解析 base-ref %s，跳过体积检查。\n' "${BASE_REF}"
  exit 0
fi

LINES=0
FILES=0
BURNED_LINES=0
BURNED_FILES=0
MODULES=""

while IFS=$'\t' read -r add del path; do
  [ -z "${path:-}" ] && continue

  case "${path}" in
    .kuiheng-ci/*)                  BURNED_FILES=$((BURNED_FILES + 1)); continue ;;
    docs/build-*-screenshot.png)    BURNED_FILES=$((BURNED_FILES + 1)); continue ;;
    docs/build-*-timing.txt)        BURNED_FILES=$((BURNED_FILES + 1)); continue ;;
    BUILD/*)                        BURNED_FILES=$((BURNED_FILES + 1)); continue ;;
    *.img)                          BURNED_FILES=$((BURNED_FILES + 1)); continue ;;
  esac

  FILES=$((FILES + 1))
  case "${add}" in
    -) add=0 ;;
  esac
  case "${del}" in
    -) del=0 ;;
  esac
  LINES=$((LINES + add + del))

  mod="${path%%/*}"
  case "${path}" in
    */*) : ;;
    *)   mod="(root)" ;;
  esac
  case " ${MODULES} " in
    *" ${mod} "*) : ;;
    *) MODULES="${MODULES} ${mod}" ;;
  esac
done <<< "$(git diff --numstat "${BASE_REF}"..."${HEAD_REF}" 2>/dev/null || true)"

MODULE_COUNT=0
for m in ${MODULES}; do MODULE_COUNT=$((MODULE_COUNT + 1)); done

printf '\n== PR 体积（软阈值，不阻断）==\n'
printf 'effective changed lines : %s (limit %s)\n' "${LINES}" "${LIMIT_LINES}"
printf 'effective changed files : %s (limit %s)\n' "${FILES}" "${LIMIT_FILES}"
printf 'modules spanned         : %s (limit %s)\n' "${MODULE_COUNT}" "${LIMIT_MODULES}"
if [ "${MODULE_COUNT}" -gt 0 ]; then
  printf 'modules                 : %s\n' "$(printf '%s' "${MODULES}" | sed 's/^ *//')"
fi
if [ "${BURNED_FILES}" -gt 0 ]; then
  printf 'excluded paths          : %s 个文件（.kuiheng-ci/ 构建产物 截图 计时文件）\n' "${BURNED_FILES}"
fi

OVER=0
[ "${LINES}" -gt "${LIMIT_LINES}" ] && OVER=1
[ "${FILES}" -gt "${LIMIT_FILES}" ] && OVER=1
[ "${MODULE_COUNT}" -gt "${LIMIT_MODULES}" ] && OVER=1

printf '\n'
if [ "${OVER}" -eq 1 ]; then
  printf 'OVER soft thresholds：建议拆分 PR，或由评审者判断是否接受。\n'
  printf '依据：docs/engineering/change-policy.md 第二节。\n'
else
  printf 'within soft thresholds。\n'
fi
exit 0
