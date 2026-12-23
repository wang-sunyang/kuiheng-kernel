#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# 夔衡 Kuiheng — 系统调用 ABI 差异检查
#
# 范围（刻意收窄）：只比对 src/syscall.h 中 #define SYS_<NAME> <number> 的
#   1) 新增 / 删除的调用名
#   2) 既有调用名对应编号是否改变
#   3) 是否复用了已被删除的编号（同一编号换了名字）
#
# 不比对：kernel.elf / kernel.bin 的导出符号（随编译器与优化级别抖动，误报率高），
#         函数原型参数个数（由 src/syscall.c 的分发表人工评审覆盖）。
#
# 依据：docs/engineering/change-policy.md 第一节 G3 行；docs/architecture-boundaries.md 第二节。
#
# 退出码：0 无破坏性变化（或有 ADR 声明）/ 1 存在未声明的破坏性变化 / 2 环境不满足

set -uo pipefail

BASE_REF="${1:-origin/master}"
HEAD_REF="${2:-HEAD}"
FILE="src/syscall.h"

if ! git rev-parse --verify --quiet "${BASE_REF}" >/dev/null; then
  printf '提示：无法解析 base-ref %s，跳过 ABI 差异检查。\n' "${BASE_REF}"
  exit 2
fi

extract() {
  # 输出 "NAME<TAB>NUMBER" 并排序，忽略注释行
  git show "$1:${FILE}" 2>/dev/null \
    | grep -E '^[[:space:]]*#[[:space:]]*define[[:space:]]+SYS_[A-Z0-9_]+[[:space:]]+[0-9]+' \
    | sed -E 's/^[[:space:]]*#[[:space:]]*define[[:space:]]+SYS_([A-Z0-9_]+)[[:space:]]+([0-9]+).*/\1\t\2/' \
    | sort -k1,1
}

BASE_MAP="$(extract "${BASE_REF}")"
HEAD_MAP="$(extract "${HEAD_REF}")"

if [ -z "${BASE_MAP}" ] && [ -z "${HEAD_MAP}" ]; then
  printf '基线无 %s，且当前也无，视为不适用，通过。\n' "${FILE}"
  exit 0
fi

if [ -z "${BASE_MAP}" ]; then
  printf '基线无 %s（首次引入 ABI），当前 %s 项。\n' "${FILE}" "$(printf '%s\n' "${HEAD_MAP}" | grep -c . )"
  printf '首次引入不判破坏性；请在 PR 中说明 ABI 初始约定。\n'
  exit 0
fi

printf '\n== 系统调用 ABI 差异（%s）==\n' "${FILE}"
printf '基线（%s）：%s 项 / 当前（%s）：%s 项\n' "${BASE_REF}" "$(printf '%s\n' "${BASE_MAP}" | grep -c .)" "${HEAD_REF}" "$(printf '%s\n' "${HEAD_MAP}" | grep -c .)"

ADDED="$(comm -13 <(cut -f1 <<< "${BASE_MAP}") <(cut -f1 <<< "${HEAD_MAP}") || true)"
REMOVED="$(comm -23 <(cut -f1 <<< "${BASE_MAP}") <(cut -f1 <<< "${HEAD_MAP}") || true)"

BREAKING=0

if [ -n "${ADDED}" ]; then
  printf '\n新增调用：\n'
  printf '%s\n' "${ADDED}" | sed 's/^/  + SYS_/'
fi

if [ -n "${REMOVED}" ]; then
  printf '\n删除调用（破坏性）：\n'
  printf '%s\n' "${REMOVED}" | sed 's/^/  - SYS_/'
  BREAKING=1
fi

# 编号改变 / 编号复用
RENUMBERED=""
while IFS=$'\t' read -r name num; do
  [ -z "${name}" ] && continue
  old="$(printf '%s\n' "${BASE_MAP}" | awk -F'\t' -v n="${name}" '$1 == n { print $2 }')"
  if [ -n "${old}" ] && [ "${old}" != "${num}" ]; then
    RENUMBERED="${RENUMBERED}  SYS_${name}: ${old} -> ${num}\n"
    BREAKING=1
  fi
done <<< "${HEAD_MAP}"

if [ -n "${RENUMBERED}" ]; then
  printf '\n编号改变（破坏性，ABI 不兼容）：\n'
  printf '%b' "${RENUMBERED}"
fi

REUSED=""
while IFS=$'\t' read -r oldname oldnum; do
  [ -z "${oldname}" ] && continue
  case "$(printf '%s\n' "${REMOVED}" | grep -Fx "${oldname}" || true)" in
    "") : ;;
    *)
      newname="$(printf '%s\n' "${ADDED}" | while IFS= read -r a; do
          [ -z "${a}" ] && continue
          num="$(printf '%s\n' "${HEAD_MAP}" | awk -F'\t' -v x="${a}" '$1 == x { print $2 }')"
          [ "${num}" = "${oldnum}" ] && printf '%s' "${a}"
        done)"
      if [ -n "${newname}" ]; then
        REUSED="${REUSED}  编号 ${oldnum}: SYS_${oldname} -> SYS_${newname}（编号被复用，旧调用语义已变）\n"
        BREAKING=1
      fi
      ;;
  esac
done <<< "${BASE_MAP}"

if [ -n "${REUSED}" ]; then
  printf '\n编号复用（破坏性）：\n'
  printf '%b' "${REUSED}"
fi

if [ "${BREAKING}" -eq 0 ]; then
  printf '\n结论：未发现破坏性 ABI 变化（仅新增或不变）。\n'
  exit 0
fi

# 破坏性变化必须有 ADR 声明
CHANGED="$(git diff --name-only "${BASE_REF}"..."${HEAD_REF}" 2>/dev/null || true)"
ADR_NEW="$(printf '%s\n' "${CHANGED}" | grep -E '^docs/adr/[0-9]{4}-.*\.md$' || true)"
if [ -n "${ADR_NEW}" ]; then
  printf '\n本次新增 ADR：\n'
  printf '%s\n' "${ADR_NEW}" | sed 's/^/  - /'
  printf '\n结论：存在破坏性变化，已附 ADR，需维护者确认后方可合并。\n'
  exit 0
fi

if printf '%s' "${PR_BODY:-}" | grep -Eqi 'ADR:[[:space:]]*docs/adr/[0-9]{4}'; then
  printf '\n结论：存在破坏性变化，PR 描述已引用 ADR，需维护者确认。\n'
  exit 0
fi

printf '\n结论：存在破坏性 ABI 变化但未附 ADR。\n'
printf '规则：docs/engineering/change-policy.md 第一节 G3；模板：docs/adr/_template.md。\n'
exit 1
