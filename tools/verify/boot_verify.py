#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""夔衡 Kuiheng — 上机自动验收（本地与 GitHub Actions 同一套脚本）

    python3 tools/verify/boot_verify.py --img build/kuiheng.img --work /tmp/vd --expect dev

断言（每条都是真实 QEMU 启动后的实测，不是"编译通过"）：
  1. ring3 shell 提示符出现
  2. 引导页：串口 UTF-8 原文 + VGA 文本行（dev / release 两版）
  3. selftest 9/9 全通过（Build 023 起含 PROC LIFECYCLE 一项）
  4. 真键盘敲 uname / uname -s -> kuiheng
  5. log int 只开一小窗：killbg 后 #PF(v=0e) 恰好 1 次、#GP(v=0d) 0 次、
     无 triple fault / CPU reset、qemu 进程存活
  6. #PF 之后 shell 仍接受命令
  7. Build 023 生命周期闭环：exitbg 后 reclaimed=1、stk_free=1/2，
     ps 中 proc2 为 PS_EMPTY（`-`），iso 2 -> space: destroyed，shell 仍存活
失败非 0 退出。
"""
import argparse
import hashlib
import json
import os
import re
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hmp import HMP

QEMU = os.environ.get('QEMU', 'qemu-system-i386')
results = []


def check(name, ok, detail=''):
    results.append({'check': name, 'ok': bool(ok), 'detail': detail})
    print(('PASS  ' if ok else 'FAIL  ') + name + (('  | ' + detail) if detail else ''))
    return ok


def next_line_after(text, needle):
    """返回含 needle 的行之后的第一条非空行（去掉首尾空白）。"""
    lines = [l.strip() for l in text.splitlines()]
    for i, l in enumerate(lines):
        if needle in l:
            for j in range(i + 1, len(lines)):
                if lines[j]:
                    return lines[j]
    return None


def kill_stale():
    subprocess.run(['pkill', '-f', '^' + QEMU + ' '], check=False)


def start(img, work, extra=()):
    os.makedirs(work, exist_ok=True)
    for f in ('mon.sock', 'serial.log', 'qemu-int.log', 'final.ppm'):
        try:
            os.unlink(os.path.join(work, f))
        except FileNotFoundError:
            pass
    cmd = [QEMU, '-m', '128M', '-drive', 'format=raw,file=' + img,
           '-display', 'none',
           '-serial', 'file:' + os.path.join(work, 'serial.log'),
           '-monitor', 'unix:' + os.path.join(work, 'mon.sock') + ',server,nowait',
           '-D', os.path.join(work, 'qemu-int.log'),
           '-no-reboot'] + list(extra)
    return subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                            start_new_session=True)


def readlog(path):
    try:
        return open(path, 'r', errors='replace').read()
    except FileNotFoundError:
        return ''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--img', default='build/kuiheng.img')
    ap.add_argument('--work', default='/tmp/kuiheng-verify')
    ap.add_argument('--expect', choices=['dev', 'release', 'any'], default='any')
    ap.add_argument('--timeout', type=float, default=30.0)
    ap.add_argument('--keep', action='store_true')
    a = ap.parse_args()

    img = os.path.abspath(a.img)
    work = os.path.abspath(a.work)
    if not os.path.exists(img):
        sys.exit('image not found: %s' % img)

    kill_stale()
    p = start(img, work)
    rc = 1
    try:
        h = HMP(os.path.join(work, 'mon.sock'), timeout=a.timeout)

        # 0007：发布版引导页在 kh_gfx_banner() 的 3s 停留窗口内是 VGA 13h，
        # shell 提示符要等它结束才出现，所以必须在 wait_for 之前采样。
        gfx = {}
        if a.expect == 'release':
            for _ in range(150):
                time.sleep(0.1)
                try:
                    sp = h.shot(os.path.join(work, 'gfx_shot.ppm'))
                except RuntimeError:
                    continue
                hdr = open(sp, 'rb').read(32).split()
                if (int(hdr[1]), int(hdr[2])) == (640, 400):   # 13h 320x200 -> screendump 640x400
                    gfx['shot'] = (int(hdr[1]), int(hdr[2]))
                    gfx['fb'] = h.dump_fb(os.path.join(work, 'gfx_fb.bin'), 0xA0000, 64000)
                    break

        ok, text = h.wait_for('kuiheng>', timeout=a.timeout)
        check('boot: ring3 shell 提示符出现', ok)
        if not ok:
            print(text)
            raise SystemExit(1)

        serial = open(os.path.join(work, 'serial.log'), 'rb').read().decode('utf-8', 'replace')
        # build-013：引导路径会在 banner 之前先打一行 "BOOT: ..."（BIOS/VGA 或 UEFI/GOP）。
        # banner 判据只针对 banner 本身，先把这行前缀剔除，避免把引导路径误判成 banner 多行。
        banner = '\n'.join(l for l in serial.splitlines() if not l.startswith('BOOT: ')).strip()
        rows = h.rows()
        if a.expect in ('dev', 'release'):
            check('banner: 串口先声明引导路径（BOOT: ...）',
                  any(l.startswith('BOOT: ') for l in serial.splitlines()),
                  repr(serial[:40]))
            check('banner: 串口带 UTF-8「夔衡 Kuiheng 0.1.0」', '夔衡 Kuiheng 0.1.0' in serial,
                  repr(serial.splitlines()[0]) if serial else 'serial empty')
            check('banner: 串口带内核署名 a nightglean kernel', 'a nightglean kernel' in serial)
            if a.expect == 'dev':
                check('banner(dev): 单行 + em dash', '— a nightglean kernel' in banner
                      and len(banner.splitlines()) == 1, repr(banner))
                check('banner(dev): VGA row0 是产品行', 'Kuiheng 0.1.0' in rows[0], rows[0].rstrip())
            else:
                check('banner(release): 首行是厂牌 nightglean presents',
                      banner.startswith('nightglean presents'), repr(banner[:40]))
                # Build 016: "nightglean presents" 与产品行之间原本是空行，
                # 现改为 KH_BANNER_DELAY_MS(350ms) 的时间留白 —— 空行删除，
                # 串口从 6 行变 5 行。这里断言 5 行 + 两行紧邻（中间无空行），
                # 证明是节奏延时而非空间留白。延时时长本身由带时间戳的串口
                # 采样验证（docs/build-016-timing.txt）。
                blines = banner.splitlines()
                check('banner(release): 五行(presents紧邻产品行) + slogan + tagline',
                      '夔鼓一响，雷霆有律。' in banner and 'redefining the OS.' in banner
                      and len(blines) == 5
                      and blines[0] == 'nightglean presents'
                      and blines[1] == '夔衡 Kuiheng 0.1.0',
                      'lines=%d first2=%r' % (len(blines), blines[:2]))
                # 0007：发布版引导页改走 VGA 13h 图形模式自绘，文本行断言
                # 已不再适用，改为对真实显存（0xA0000, 64000 B）的断言：
                #   1) 停留窗口内确实是 13h（screendump 出 320x200）
                #   2) 显存里只有 3 个调色板索引（0 背景 / 1 强调 / 2 正文）
                #   3) 着色像素数与像素包围盒符合六行版式
                #   4) 整块显存 sha256 锁定，改字模或版式会被立刻发现
                fb = gfx.get('fb') or b''
                check('banner(release): 停留窗口内处于 VGA 13h（320x200）',
                      gfx.get('shot') == (640, 400), 'screendump=%r' % (gfx.get('shot'),))
                idx = set(fb[i] for i in range(len(fb)))
                check('banner(release): 显存只有 3 个调色板索引',
                      idx == {0, 1, 2}, 'idx=%s' % sorted(idx))
                px = [i for i in range(len(fb)) if fb[i]]
                ys = [i // 320 for i in px]
                xs = [i % 320 for i in px]
                check('banner(release): 着色像素数 = 5335', len(px) == 5335, 'ink=%d' % len(px))
                box = (min(ys), max(ys), min(xs), max(xs)) if px else (0, 0, 0, 0)
                check('banner(release): 六行像素包围盒 y=19..192 x=12..305',
                      box == (19, 192, 12, 305),
                      'box=(%d,%d,%d,%d)' % box)
                check('banner(release): 显存 sha256 锁定',
                      hashlib.sha256(fb).hexdigest() ==
                      '734ff258de5a10d48d27de13a33ee7ab4760d2a42f1c362b4bfcafa1aa302ff8',
                      hashlib.sha256(fb).hexdigest()[:16])

        # --- Build 023: 集成自检 9 项全通过 ---
        # 必须放在最前面：selftest 第 6/7 项要求两个进程都在跑，
        # 而下面的 killbg 会让 proc2 崩溃（虽然会重生，但截面上就变了）。
        h.type('selftest\n')
        ok, txt = h.wait_for('9 passed, 0 failed', timeout=25)
        check('selftest: 9 passed, 0 failed（Build 023 起含第 9 项）', ok)
        if ok:
            check('selftest: 无任何 FAIL 行', 'FAIL' not in txt,
                  'FAIL 行数=%d' % txt.count('FAIL'))

        h.type('uname\n')
        time.sleep(0.5)
        lines = [l.strip() for l in h.text().splitlines()]
        check('uname: 输出 kuiheng（产品名，不是 nightglean）', 'kuiheng' in lines,
              'kuiheng 独占行=%d' % lines.count('kuiheng'))
        # 严格判据：'uname -s' 回显行的下一条非空行必须正好是 'kuiheng'。
        # （早前版本用的是 lines.count('kuiheng')>=2，会被前面命令的输出误判为 PASS。）
        # 判据：敲 uname -s 之后必须多出一行 kuiheng，且不得出现 Unknown command。
        t0 = h.text()
        c0 = [l.strip() for l in t0.splitlines()].count('kuiheng')
        u0 = t0.count('Unknown command')
        h.type('uname -s\n')
        time.sleep(0.9)
        t1 = h.text()
        c1 = [l.strip() for l in t1.splitlines()].count('kuiheng')
        u1 = t1.count('Unknown command')
        check('uname -s: 多出一行 kuiheng 且无 Unknown command（严格）',
              c1 > c0 and u1 == u0, 'kuiheng %d->%d, unknown %d->%d' % (c0, c1, u0, u1))

        # --- killbg: 只开一小窗 int 日志 ---
        h.cmd('log int')
        h.type('killbg\n')
        ok, _ = h.wait_for('killbg:', timeout=8)
        check('killbg: shell 报告进程将在下一次切片崩溃', ok)
        time.sleep(2.0)
        h.cmd('log none')
        log = readlog(os.path.join(work, 'qemu-int.log'))
        n_pf = len(re.findall(r'v=0e ', log))
        n_gp = len(re.findall(r'v=0d ', log))
        # 注意：QEMU -d int 每次中断都会打 "check_exception old: 0xffffffff new 0xe"
        # （0xe 就是正常的 #PF），不能拿它判 triple fault。
        n_df = len(re.findall(r'Triple fault|CPU Reset', log))
        n_dfvec = len(re.findall(r'v=08 ', log))
        # Build 014 起死进程会被延迟安全重生：只 fault 一次（重生后跑正常
        # 代码，不再 #PF）。旧文案"死进程不复生"已过时，这里如实反映自愈。
        check('isolation: 用户态 #PF 恰好 1 次（崩溃进程自愈后无二次 fault）', n_pf == 1, 'v=0e=%d' % n_pf)
        check('isolation: 无 #GP（iret 帧没错位）', n_gp == 0, 'v=0d=%d' % n_gp)
        check('isolation: 无 triple fault / CPU reset', n_df == 0, 'hits=%d' % n_df)
        check('isolation: 无 #DF（vector 8）', n_dfvec == 0, 'v=08=%d' % n_dfvec)
        check('isolation: qemu 进程存活（-no-reboot 下 #DF 会退出）', p.poll() is None,
              'exit=%r' % (p.poll(),))

        h.type('uname\n')
        time.sleep(0.8)
        nxt = next_line_after(h.text(), 'kuiheng> uname')
        check('isolation: #PF 之后 shell 继续接受命令（严格）', nxt == 'kuiheng',
              'next=%r' % (nxt,))
        check('isolation: 无 KERNEL PANIC', 'KERNEL PANIC' not in h.text())

        # ============================================================
        #  Build 023: 进程生命周期闭环（退出 -> 回收 -> 槽位复用）
        #
        #  为什么 exitbg 排在 killbg 后面：
        #    killbg 需要 proc2 还活着才能注入 fault，而 exitbg 会把它杀掉；
        #    并且 killbg 的崩溃本身已计入一次 exited（崩溃也是退出），
        #    所以这里断言的是恒定值 reclaimed=1 / stk_free=1/2，
        #    exited 只要求 >= 1（干净启动态下是 1，跑过 killbg 后是 2）。
        # ============================================================
        h.type('exitbg\n')
        ok, txt = h.wait_for('exitbg: proc2', timeout=8)
        check('build023: exitbg 报告 proc2 -> PS_EXITED 并回收', ok)

        # 注意：exitbg 自己也打印 lifecycle 汇总行，所以不能直接 wait_for('lifecycle:')
        # ——那会在 ps 还没执行时就命中上一屏的 exitbg 输出。改为以 ps 独有的表头
        # （"PID  ST  SWITCH..."）为锚点，再取锚点之后的屏幕文本做断言，
        # 保证 exited/reclaimed/stk_free 与 proc2 行都出自 ps 自己的输出。
        h.type('ps\n')
        ok_tbl, _ = h.wait_for('PID  ST  SWITCH', timeout=8)
        check('build023: ps 打印进程表（表头含 ST / XC 列）', ok_tbl)
        time.sleep(0.4)
        txt = h.text()
        lines = txt.splitlines()
        anchor = next((i for i, l in enumerate(lines) if 'PID  ST  SWITCH' in l), -1)
        ps_tail = '\n'.join(lines[anchor:]) if anchor >= 0 else ''
        m = re.search(r'exited=(\d+) reclaimed=(\d+) stk_free=(\d+)/(\d+)', ps_tail)
        check('build023: ps 表头之后出现 lifecycle 汇总行', m is not None,
              'match=%r' % (m.group(0) if m else None,))
        if m:
            check('build023: reclaimed=1（槽位完成回收 1 次）',
                  int(m.group(2)) == 1, m.group(0))
            check('build023: stk_free=1/2（一个内核栈槽回到可复用）',
                  int(m.group(3)) == 1 and int(m.group(4)) == 2, m.group(0))
            check('build023: exited>=1（崩溃与主动退出都计入退出）',
                  int(m.group(1)) >= 1, m.group(0))
        # ps 里 proc2 必须是空闲态 `-`（PS_EMPTY），不再是 R/D 二态之一。
        # 只认 ps 自己那一段文本，避免把上一屏的历史行算进来。
        ps_rows = [l for l in ps_tail.splitlines() if re.match(r'^\s*2(\s|$)', l)]
        proc2_idle = any(' - ' in r for r in ps_rows)
        check('build023: ps 中 proc2 显示 `-`（PS_EMPTY，资源已交还）',
              proc2_idle, 'rows=%r' % ps_rows)
        if not proc2_idle:
            print('\n--- ps screen dump (diagnostic) ---')
            for i, line in enumerate(lines):
                print('%2d|%s' % (i, line))
            print('--- end ps screen dump ---\n')

        h.type('iso 2\n')
        ok, txt = h.wait_for('space: destroyed', timeout=8)
        check('build023: iso 2 -> space: destroyed', ok)
        check('build023: iso 2 报告 state=EMPTY', 'state=EMPTY' in txt)

        # exitbg 杀掉的是 proc2，shell（proc1）必须完全不受影响
        h.type('uname\n')
        time.sleep(0.8)
        nxt = next_line_after(h.text(), 'kuiheng> uname')
        check('build023: exitbg 之后 shell 仍存活并响应命令', nxt == 'kuiheng',
              'next=%r' % (nxt,))
        check('build023: 无 KERNEL PANIC', 'KERNEL PANIC' not in h.text())

        h.shot(os.path.join(work, 'final.ppm'))
        open(os.path.join(work, 'final_screen.txt'), 'w').write(h.text() + '\n')
        open(os.path.join(work, 'banner_serial.txt'), 'w', encoding='utf-8').write(serial)
        rc = 0
    finally:
        if p.poll() is None and not a.keep:
            p.send_signal(signal.SIGTERM)
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()
        bad = [r for r in results if not r['ok']]
        open(os.path.join(work, 'report.json'), 'w').write(
            json.dumps({'pass': len(results) - len(bad), 'fail': len(bad),
                        'checks': results}, indent=2, ensure_ascii=False))
        print('\n%d passed, %d failed' % (len(results) - len(bad), len(bad)))
    # build-013：失败必须反映到退出码，否则 CI 打印 FAIL 却仍判绿（漏报）。
    sys.exit(1 if bad else rc)


if __name__ == '__main__':
    main()
