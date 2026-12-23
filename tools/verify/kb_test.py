#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""夔衡 Kuiheng — 真键盘（PS/2 scancode）全量对照测试

sendkey 产生真实键盘事件（走 PS/2 控制器，不是 keyboard_inject），
每次按键做三件事：
  1. 读内核 keyboard.c 的 kb_last_scancode / kb_last_ascii（0x41001/0x41000）
  2. 读 VGA 回显（提示符后面的字符单元）
  3. 用 'a' 作哨兵前缀，保证空格这类不可见字符也能判定
输出：键 -> scancode -> 内核 ASCII -> 屏上回显 三方对照，逐条 OK/MISMATCH。

  python3 tools/verify/kb_test.py --img build/kuiheng.img --work /tmp/kb
"""
import argparse
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hmp import HMP, _KEYS

QEMU = os.environ.get('QEMU', 'qemu-system-i386')
PROMPT = 'kuiheng> '


def resolve_sc_addr(elf='build/kernel.elf'):
    """kb_last_ascii / kb_last_scancode 的链接地址随 .bss 变化，每次用 nm 现查。"""
    out = subprocess.run(['nm', elf], capture_output=True, text=True).stdout
    addr = {}
    for line in out.splitlines():
        f = line.split()
        if len(f) == 3 and f[2] in ('kb_last_ascii', 'kb_last_scancode'):
            addr[f[2]] = int(f[0], 16)
    if 'kb_last_ascii' not in addr:
        return 0x41000
    return addr['kb_last_ascii']


SC_ADDR = resolve_sc_addr()
LOWER = 'abcdefghijklmnopqrstuvwxyz'
DIGITS = '0123456789'
SYM_PLAIN = "-=[];',./\\`"
SYM_SHIFT = '!@#$%^&*()_+{}:"<>?~'


def read_bytes(h, addr, n=2):
    raw = h.cmd('xp /%dxb 0x%x' % (n, addr))
    vals = []
    for line in raw.splitlines():
        line = line.strip()
        if ':' in line:
            for tok in line.split(':', 1)[1].split():
                if tok.startswith('0x'):
                    vals.append(int(tok, 16))
    return vals


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--img', default='build/kuiheng.img')
    ap.add_argument('--work', default='/tmp/kb')
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    for f in ('mon.sock', 'serial.log'):
        try:
            os.unlink(os.path.join(work, f))
        except FileNotFoundError:
            pass
    subprocess.run(['pkill', '-f', '^' + QEMU + ' '], check=False)
    p = subprocess.Popen([QEMU, '-m', '128M', '-drive', 'format=raw,file=' + os.path.abspath(a.img),
                          '-display', 'none',
                          '-serial', 'file:' + os.path.join(work, 'serial.log'),
                          '-monitor', 'unix:' + os.path.join(work, 'mon.sock') + ',server,nowait',
                          '-no-reboot'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         start_new_session=True)
    out = []
    rc = 1
    h = None
    try:
        h = HMP(os.path.join(work, 'mon.sock'), timeout=30)
        ok, _ = h.wait_for(PROMPT, timeout=30)
        if not ok:
            print('boot failed')
            return 1

        def echo_cells(n=3):
            rows = h.rows()
            idx = [i for i, r in enumerate(rows) if PROMPT in r]
            if not idx:
                return None, ''
            r = idx[-1]
            col = rows[r].index(PROMPT) + len(PROMPT)
            return r, ''.join(rows[r][col:col + n])

        def probe(ch):
            want = 'a' + ch
            h.type('a')
            h.type(ch)
            got = ''
            for _ in range(20):
                time.sleep(0.05)
                _, got = echo_cells(len(want))
                if got == want:
                    break
            vals = read_bytes(h, SC_ADDR, 2)
            asc, sc = (vals[0], vals[1]) if len(vals) >= 2 else (None, None)
            h.type('\b\b')
            time.sleep(0.06)
            return (sc & 0x7F) if sc is not None else None, asc, got

        groups = [('lower', LOWER), ('upper(shift)', LOWER.upper()), ('digits', DIGITS),
                  ('symbols', SYM_PLAIN), ('shifted-symbols', SYM_SHIFT), ('space', ' ')]
        for gname, chars in groups:
            for ch in chars:
                sc, asc, got = probe(ch)
                want = 'a' + ch
                out.append({'group': gname, 'key': ch, 'sendkey': ('shift-' + _KEYS[ch][0]) if _KEYS[ch][1] else _KEYS[ch][0],
                            'scancode': '0x%02X' % sc if sc is not None else None,
                            'kernel_ascii': chr(asc) if asc else '',
                            'screen_echo': got[1:] if got.startswith('a') else got,
                            'ok': got == want})
                print('%-16s %-4r key=%-14s sc=%-6s kascii=%-4r echo=%-4r %s' % (
                    gname, ch, out[-1]['sendkey'], out[-1]['scancode'], out[-1]['kernel_ascii'],
                    out[-1]['screen_echo'], 'OK' if out[-1]['ok'] else 'MISMATCH'))
        # --- R5: caps lock 层（单独一段，不打扰上面的 sentinel 逻辑） ---
        def cells1():
            rows = h.rows()
            idx = [i for i, r in enumerate(rows) if PROMPT in r]
            if not idx:
                return ''
            r = idx[-1]
            col = rows[r].index(PROMPT) + len(PROMPT)
            return rows[r][col:col + 1]

        def probe1(keyname, expect, tag):
            h.sendkey(keyname, settle_ms=40)
            got = ''
            for _ in range(20):
                time.sleep(0.05)
                got = cells1()
                if got == expect:
                    break
            out.append({'group': tag, 'key': keyname, 'sendkey': keyname,
                        'scancode': None, 'kernel_ascii': got, 'screen_echo': got,
                        'ok': got == expect})
            print('%-16s %-14s echo=%-4r want=%-4r %s' % (tag, keyname, got, expect,
                                                          'OK' if got == expect else 'MISMATCH'))
            h.type('\b')          # 清掉刚打的一个字符
            time.sleep(0.06)

        h.sendkey('caps_lock', settle_ms=60)
        for c in ('a', 'b', 'x', 'z', 'm', 'q'):
            probe1(c, c.upper(), 'caps-on(letter)')
        probe1('shift-a', 'a', 'caps-on+shift')
        probe1('shift-1', '!', 'caps-on+shift-digit')
        h.sendkey('caps_lock', settle_ms=60)
        for c in ('a', 'z'):
            probe1(c, c, 'caps-off(letter)')

        open(os.path.join(work, 'kb_table.json'), 'w').write(json.dumps(out, indent=1, ensure_ascii=False))
        good = sum(1 for r in out if r['ok'])
        print('\n%d/%d keys echoed exactly' % (good, len(out)))
        rc = 0
    finally:
        try:
            if h:
                open(os.path.join(work, 'kb_screen_end.txt'), 'w').write(h.text() + '\n')
        except Exception:
            pass
        if p.poll() is None:
            p.terminate()
    return rc


if __name__ == '__main__':
    sys.exit(main())
