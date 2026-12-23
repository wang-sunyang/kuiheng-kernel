#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""夔衡 Kuiheng — QEMU/HMP 最小驱动（仅验证用，不参与内核构建）

  * cmd()     HMP 命令，读到 "(qemu) " 为止
  * sendkey() 真·PS/2 键盘事件（不是 keyboard_inject）
  * rows()    读 VGA 文本显存 0xb8000（25x80）
  * shot()    screendump -> PPM

QEMU 用 -display none + -monitor unix:...，不需要 X/SDL。
"""
import os
import re
import socket
import time

ANSI = re.compile(r'\x1b\[[0-9;]*[A-Za-z]')
ADDR = re.compile(r'^([0-9a-f]{8,16}):\s*(.*)$')
BYTE = re.compile(r'^0x([0-9a-f]{2})$')

_KEYS = {
    '1': ('1', False), '2': ('2', False), '3': ('3', False), '4': ('4', False),
    '5': ('5', False), '6': ('6', False), '7': ('7', False), '8': ('8', False),
    '9': ('9', False), '0': ('0', False),
    '!': ('1', True), '@': ('2', True), '#': ('3', True), '$': ('4', True),
    '%': ('5', True), '^': ('6', True), '&': ('7', True), '*': ('8', True),
    '(': ('9', True), ')': ('0', True),
    '-': ('minus', False), '_': ('minus', True),
    '=': ('equal', False), '+': ('equal', True),
    '[': ('bracket_left', False), ']': ('bracket_right', False),
    '{': ('bracket_left', True), '}': ('bracket_right', True),
    ';': ('semicolon', False), ':': ('semicolon', True),
    "'": ('apostrophe', False), '"': ('apostrophe', True),
    ',': ('comma', False), '<': ('comma', True),
    '.': ('dot', False), '>': ('dot', True),
    '/': ('slash', False), '?': ('slash', True),
    '\\': ('backslash', False), '|': ('backslash', True),
    '`': ('grave_accent', False), '~': ('grave_accent', True),
    ' ': ('spc', False), '\n': ('ret', False), '\t': ('tab', False),
    '\b': ('backspace', False),
}
for _c in 'abcdefghijklmnopqrstuvwxyz':
    _KEYS[_c] = (_c, False)
    _KEYS[_c.upper()] = (_c, True)


class HMP:
    def __init__(self, path, timeout=20.0):
        deadline = time.time() + timeout
        self.s = None
        while time.time() < deadline:
            if os.path.exists(path):
                try:
                    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    s.settimeout(10.0)
                    s.connect(path)
                    self.s = s
                    break
                except OSError:
                    pass
            time.sleep(0.05)
        if self.s is None:
            raise RuntimeError('no monitor socket: %s' % path)
        self._read_until_prompt()

    def _read_until_prompt(self):
        buf = b''
        while not buf.endswith(b'(qemu) '):
            try:
                chunk = self.s.recv(65536)
            except socket.timeout:
                break
            if not chunk:
                break
            buf += chunk
        return ANSI.sub('', buf.decode('utf-8', 'replace')).replace('\r', '')

    def cmd(self, line):
        self.s.sendall((line + '\n').encode())
        return self._read_until_prompt()

    def sendkey(self, key, hold_ms=20, settle_ms=6):
        self.cmd('sendkey %s %d' % (key, hold_ms))
        if settle_ms:
            time.sleep(settle_ms / 1000.0)

    def type(self, text, per_key_ms=12):
        for ch in text:
            k = _KEYS.get(ch)
            if k is None:
                raise KeyError('no key mapping for %r' % ch)
            name, shift = k
            self.sendkey(('shift-' + name) if shift else name, settle_ms=per_key_ms)

    def _dump(self, nbytes):
        raw = self.cmd('xp /%dxb 0xb8000' % nbytes)
        vals = []
        for line in raw.splitlines():
            m = ADDR.match(line.strip())
            if not m:
                continue
            for tok in m.group(2).split():
                b = BYTE.match(tok)
                if b:
                    vals.append(int(b.group(1), 16))
        return vals

    def cells(self, nrows=25):
        vals = self._dump(nrows * 160)
        return [vals[i:i + 160] for i in range(0, len(vals) - 159, 160)]

    def rows(self, nrows=25):
        out = []
        for c in self.cells(nrows):
            out.append(''.join(chr(x) if 32 <= x < 127 else '.' for x in c[0::2]))
        return out

    def row(self, r):
        rs = self.rows(25)
        return rs[r] if r < len(rs) else ''

    def text(self, nrows=25):
        return '\n'.join(s.rstrip() for s in self.rows(nrows))

    def wait_for(self, needle, timeout=8.0, nrows=25):
        deadline = time.time() + timeout
        last = ''
        while time.time() < deadline:
            last = self.text(nrows)
            if needle in last:
                return True, last
            time.sleep(0.05)
        return False, last

    def dump_fb(self, path, addr, size):
        """pmemsave 取一段物理内存（VGA 显存 0xA0000 64000 B）"""
        try:
            os.remove(path)
        except OSError:
            pass
        self.cmd('pmemsave 0x%x %d "%s"' % (addr, size, path))
        for _ in range(40):
            if os.path.exists(path) and os.path.getsize(path) == size:
                return open(path, 'rb').read()
            time.sleep(0.05)
        return b''

    def shot(self, path):
        if os.path.exists(path):
            os.unlink(path)
        self.cmd('screendump %s' % path)
        for _ in range(100):
            if os.path.exists(path) and os.path.getsize(path) > 0:
                return path
            time.sleep(0.02)
        raise RuntimeError('screendump failed: %s' % path)

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass
