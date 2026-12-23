#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""夔衡 Kuiheng — UEFI 引导验收（Build 13）

和 boot_verify.py 的分工：
  boot_verify.py 验 BIOS/MBR 那条路（读 0xB8000 文本显存）
  uefi_verify.py 验 UEFI/GOP 这条新路，判据只能从两个地方来：
      串口 —— loader 与内核早期的 COM1 镜像输出
      截屏 —— GOP 帧缓冲真的被画出来了（0xB8000 在 UEFI 下是废的）

用法:
  python3 tools/verify/uefi_verify.py --esp build-uefi/esp.img \
      --ovmf /usr/share/OVMF/OVMF_CODE.fd --work /tmp/uefi --expect any

断言（全部来自真实 OVMF 启动，不是"编译通过"）：
  1. loader 跑起来：串口出现 "Kuiheng / UEFI loader"
  2. 拿到 GOP：串口出现 "GOP      : WxH @ 32bpp" 且分辨率非零
  3. 内存映射翻译成功：串口 "E820     : N entries"，N >= 3
  4. 内嵌内核大小在 128 扇区预算内：串口 "kernel   : N bytes"，0 < N <= 65536
  5. 真的跳了：串口出现 "jumping to protected mode"
  6. 内核认出了 GOP 路径：串口 "BOOT: UEFI/GOP framebuffer"
  7. 引导页文案出现在串口（产品名 / 署名 / 版本）
  8. 截屏不是黑屏：颜色数 >= 4，且存在大量非背景像素（说明 fbcon 在画字）
  9. 无 KERNEL PANIC、无 "No GOP"、无 "refusing"、QEMU 进程存活
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hmp import HMP

QEMU = os.environ.get('QEMU', 'qemu-system-x86_64')
results = []


def check(name, ok, detail=''):
    results.append({'check': name, 'ok': bool(ok), 'detail': detail})
    print(('PASS  ' if ok else 'FAIL  ') + name + (('  | ' + detail) if detail else ''))
    return ok


def read_serial(path):
    try:
        return open(path, 'rb').read().decode('utf-8', 'replace')
    except FileNotFoundError:
        return ''


def wait_serial(path, needle, timeout):
    deadline = time.time() + timeout
    text = ''
    while time.time() < deadline:
        text = read_serial(path)
        if needle in text:
            return True, text
        time.sleep(0.1)
    return False, text


def ppm_stats(path):
    """返回 (宽, 高, 颜色集合, 非黑像素数)。只采样前 400k 像素，够用且快。"""
    data = open(path, 'rb').read()
    if not data.startswith(b'P6'):
        return 0, 0, set(), 0
    fields, ptr = [], 2
    while len(fields) < 3:
        while ptr < len(data) and data[ptr:ptr + 1].isspace():
            ptr += 1
        if data[ptr:ptr + 1] == b'#':
            while ptr < len(data) and data[ptr] != 0x0A:
                ptr += 1
            continue
        start = ptr
        while ptr < len(data) and not data[ptr:ptr + 1].isspace():
            ptr += 1
        fields.append(int(data[start:ptr]))
    ptr += 1
    w, h, _maxv = fields
    pix = data[ptr:]
    colors = set()
    non_black = 0
    limit = min(len(pix) - 2, 400000 * 3)
    for i in range(0, limit, 3):
        px = pix[i:i + 3]
        colors.add(px)
        if px != b'\x00\x00\x00':
            non_black += 1
    return w, h, colors, non_black


def start(esp, ovmf, work, extra):
    os.makedirs(work, exist_ok=True)
    serial = os.path.join(work, 'serial.log')
    sock = os.path.join(work, 'mon.sock')
    for f in (serial, sock, os.path.join(work, 'final.ppm')):
        try:
            os.unlink(f)
        except FileNotFoundError:
            pass

    # OVMF 通常成对提供 CODE / VARS；有 VARS 就拷一份可写副本给 q35 的第二块 pflash，
    # 没有就只挂 CODE（固件用内置默认变量存储）。
    drive = ['-drive', 'if=pflash,format=raw,readonly=on,file=' + ovmf]
    if ovmf.endswith('OVMF_CODE.fd'):
        vars_src = ovmf[:-len('OVMF_CODE.fd')] + 'OVMF_VARS.fd'
        if os.path.exists(vars_src):
            vars_dst = os.path.join(work, 'OVMF_VARS.fd')
            shutil.copyfile(vars_src, vars_dst)
            drive += ['-drive', 'if=pflash,format=raw,file=' + vars_dst]

    cmd = [QEMU, '-m', '256M', '-machine', 'q35'] + drive + [
           '-drive', 'format=raw,file=' + esp,
           '-serial', 'file:' + serial,
           '-monitor', 'unix:' + sock + ',server,nowait',
           '-display', 'none', '-no-reboot']
    cmd += list(extra)
    print('$ ' + ' '.join(cmd))
    log = open(os.path.join(work, 'qemu-int.log'), 'wb')
    return subprocess.Popen(cmd, stdout=log, stderr=log), serial, sock, work


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--esp', required=True, help='FAT 软盘镜像（含 EFI/BOOT/BOOTX64.EFI）')
    ap.add_argument('--ovmf', default='/usr/share/OVMF/OVMF_CODE.fd')
    ap.add_argument('--work', default='/tmp/uefi-verify')
    ap.add_argument('--expect', choices=['dev', 'release', 'any'], default='any')
    ap.add_argument('--boot-timeout', type=float, default=60.0)
    ap.add_argument('--settle', type=float, default=4.0, help='跳内核后等多久再截屏')
    ap.add_argument('--qemu-arg', action='append', default=[])
    args = ap.parse_args()

    if not os.path.exists(args.ovmf):
        print(f'FAIL  找不到 UEFI 固件: {args.ovmf}')
        return 1
    if not os.path.exists(args.esp):
        print(f'FAIL  找不到 ESP 镜像: {args.esp}')
        return 1

    p, serial_path, sock, work = start(args.esp, args.ovmf, args.work, args.qemu_arg)

    ok_jump, serial = wait_serial(serial_path, 'jumping to protected mode', args.boot_timeout)
    time.sleep(args.settle)
    serial = read_serial(serial_path)

    print('\n--- 串口 ---')
    for line in serial.splitlines():
        print('  ' + line)
    print('------------\n')

    check('loader: 串口出现 "Kuiheng / UEFI loader"', 'Kuiheng / UEFI loader' in serial)

    m = re.search(r'GOP\s*:\s*(\d+)x(\d+)\s*@\s*(\d+)bpp', serial)
    check('GOP: 拿到线性帧缓冲且分辨率非零',
          bool(m) and int(m.group(1)) > 0 and int(m.group(2)) > 0,
          m.group(0) if m else 'serial 里没有 GOP 行')

    m = re.search(r'E820\s*:\s*(\d+)\s+entries', serial)
    check('E820: 内存映射翻译成 E820（>= 3 条）',
          bool(m) and int(m.group(1)) >= 3, m.group(0) if m else 'serial 里没有 E820 行')

    m = re.search(r'kernel\s*:\s*(\d+)\s+bytes', serial)
    ksize = int(m.group(1)) if m else 0
    check('kernel: 内嵌内核大小在 128 扇区预算内（0 < N <= 65536）',
          bool(m) and 0 < ksize <= 65536, f'{ksize} bytes')

    check('jump: 出现 "jumping to protected mode"', ok_jump)

    check('kernel: 内核识别到 UEFI/GOP 路径（串口 "BOOT: UEFI/GOP framebuffer"）',
          'BOOT: UEFI/GOP framebuffer' in serial,
          '' if 'BOOT: UEFI/GOP framebuffer' in serial else '内核没跑到 GOP 分支')

    if args.expect in ('dev', 'release', 'any'):
        check('banner: 串口带产品名「夔衡 Kuiheng 0.1.0」', '夔衡 Kuiheng 0.1.0' in serial)
        check('banner: 串口带内核署名 a nightglean kernel', 'a nightglean kernel' in serial)
        if args.expect == 'release':
            check('banner(release): 串口带 slogan', '夔鼓一响，雷霆有律。' in serial)

    check('no-panic: 无 KERNEL PANIC', 'KERNEL PANIC' not in serial)
    check('no-block: 无 "No GOP" / "refusing"（不是被拒绝退出）',
          'No GOP found' not in serial and 'refusing' not in serial)

    # ---- 截屏：GOP 帧缓冲真的画了东西 ----
    try:
        h = HMP(sock)
    except Exception as e:                                   # noqa: BLE001
        check('screendump: 能连上 HMP monitor', False, str(e))
        h = None

    if h:
        shot = os.path.join(work, 'final.ppm')
        try:
            h.shot(shot)
            w, hgt, colors, non_black = ppm_stats(shot)
            print(f'  截屏 {w}x{hgt}  颜色 {len(colors)} 种  非黑像素 {non_black}')
            check('screen: 截屏分辨率非零', w > 0 and hgt > 0, f'{w}x{hgt}')
            check('screen: 颜色数 >= 4（GOP 帧缓冲在渲染，不是黑屏）',
                  len(colors) >= 4, f'{len(colors)} 种')
            check('screen: 存在大量非背景像素（文字画出来了）',
                  non_black > 2000, f'{non_black} 像素')
        except Exception as e:                                # noqa: BLE001
            check('screen: screendump 成功', False, str(e))
        h.close()

    alive = p.poll() is None
    check('alive: QEMU 进程存活（无 triple fault / 复位）', alive,
          '' if alive else f'exit={p.returncode}')

    p.terminate()
    try:
        p.wait(timeout=10)
    except subprocess.TimeoutExpired:
        p.kill()

    bad = [r for r in results if not r['ok']]
    print()
    print(f'{len(results) - len(bad)}/{len(results)} 通过')
    print('PASS: UEFI 引导可用' if not bad else f'FAIL: {len(bad)} 项未通过')
    return 0 if not bad else 1


if __name__ == '__main__':
    sys.exit(main())
