#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# ============================================================
#  夔衡 Kuiheng — 逐字节可复现构建校验（Debian 12 固定工具链）
#
#  在 debian:12 容器内执行，连跑两遍 dev/release 构建：
#    1) 两遍 sha256 必须一致            → 构建确定性
#    2) 与本机基准 sha256 必须一致       → 跨机器可复现性
#  任一条不满足即非零退出。
#
#  基准环境：Debian 12 / gcc 12.2.0 / binutils 2.40 / nasm 2.16.01
#  宿主 runner 是 ubuntu-24.04（gcc-12 实为 12.3.0），与本机不同源，
#  所以不能用宿主工具链做判据。
# ============================================================
set -euo pipefail

: "${BASE_DEV_KERNEL:?}"
: "${BASE_DEV_IMG:?}"
: "${BASE_REL_KERNEL:?}"
: "${BASE_REL_IMG:?}"

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
  nasm gcc-12 gcc-12-multilib binutils make xz-utils ca-certificates

echo "── 固定工具链版本 ──"
nasm -v
gcc-12 --version | head -1
ld --version | head -1

cd /w

run_once() {
  local tag=$1
  rm -rf build
  make -j1 CC=gcc-12 >/tmp/b-dev.log 2>&1
  cp build/kernel.bin "/tmp/$tag-dev-kernel.bin"
  cp build/kuiheng.img "/tmp/$tag-dev-kuiheng.img"
  rm -rf build
  make release -j1 CC=gcc-12 >/tmp/b-rel.log 2>&1
  cp build/kernel.bin "/tmp/$tag-rel-kernel.bin"
  cp build/kuiheng.img "/tmp/$tag-rel-kuiheng.img"
  rm -rf build
}

echo "── 第一遍 ──"
run_once p1
echo "── 第二遍 ──"
run_once p2

echo "── 两遍 sha256 ──"
sha256sum /tmp/p1-*.bin /tmp/p1-*.img /tmp/p2-*.bin /tmp/p2-*.img

fail=0
for f in dev-kernel.bin dev-kuiheng.img rel-kernel.bin rel-kuiheng.img; do
  a=$(sha256sum "/tmp/p1-$f" | cut -d' ' -f1)
  b=$(sha256sum "/tmp/p2-$f" | cut -d' ' -f1)
  if [ "$a" = "$b" ]; then
    echo "DETERMINISTIC    $f  ${a:0:12}…"
  else
    echo "NONDETERMINISTIC $f  p1=${a:0:12}… p2=${b:0:12}…"
    fail=1
  fi
done

echo "── 与本机基线对照（Debian 12 / gcc 12.2.0）──"
cmp_base() {
  local f=$1 want=$2 got
  got=$(sha256sum "/tmp/p1-$f" | cut -d' ' -f1)
  if [ "$got" = "$want" ]; then
    echo "REPRODUCIBLE     $f  ${got:0:12}…"
  else
    echo "DIFF             $f  ci=${got:0:12}… base=${want:0:12}…"
    fail=1
  fi
}
cmp_base dev-kernel.bin  "$BASE_DEV_KERNEL"
cmp_base dev-kuiheng.img "$BASE_DEV_IMG"
cmp_base rel-kernel.bin  "$BASE_REL_KERNEL"
cmp_base rel-kuiheng.img "$BASE_REL_IMG"

mkdir -p /w/out-repro
cp /tmp/p1-dev-kernel.bin /tmp/p1-dev-kuiheng.img \
   /tmp/p1-rel-kernel.bin /tmp/p1-rel-kuiheng.img \
   /tmp/b-dev.log /tmp/b-rel.log /w/out-repro/ 2>/dev/null || true
chmod -R a+rw /w/out-repro 2>/dev/null || true

if [ "$fail" -ne 0 ]; then
  echo "::error::逐字节可复现校验未通过（见上）"
fi
exit "$fail"
