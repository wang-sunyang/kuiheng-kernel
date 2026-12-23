#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""校验 UEFI 引导程序的 PE32+ 结构（Build 13）

纯静态检查：不依赖固件、不依赖 QEMU，纯解析 PE 头。
CI 里作为硬判据，防止「能链接但固件不认」的镜像混过去。

检查项：
  1. Machine == 0x8664           (x86-64)
  2. Subsystem == 10             (EFI Application)
  3. Characteristics 含 EXECUTABLE_IMAGE
  4. AddressOfEntryPoint 落在 .text 段内
  5. BaseRelocation 目录非空      (固件重定位需要)
  6. 内嵌的 kernel.bin 与独立构建的 kernel.bin 逐字节一致
"""

import struct
import sys
from pathlib import Path


def parse_pe(data: bytes) -> dict:
    if data[:2] != b"MZ":
        raise SystemExit("不是 PE 文件：缺少 MZ 头")
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    if data[e_lfanew:e_lfanew + 4] != b"PE\0\0":
        raise SystemExit("不是 PE 文件：缺少 PE 签名")

    coff = e_lfanew + 4
    machine, nsec, _ts, _symptr, _nsym, opt_size, chars = struct.unpack_from(
        "<HHIIIHH", data, coff)
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic != 0x20B:
        raise SystemExit(f"不是 PE32+：OptionalHeader magic = 0x{magic:X}")

    entry = struct.unpack_from("<I", data, opt + 16)[0]
    image_base = struct.unpack_from("<Q", data, opt + 24)[0]
    subsystem = struct.unpack_from("<H", data, opt + 68)[0]

    # DataDirectory[5] = BaseRelocation
    ndir_off = opt + 108
    n_dirs = struct.unpack_from("<I", data, ndir_off)[0]
    reloc_rva = reloc_size = 0
    if n_dirs > 5:
        reloc_rva, reloc_size = struct.unpack_from("<II", data, ndir_off + 4 + 5 * 8)

    sections = []
    sec_off = opt + opt_size
    for i in range(nsec):
        base = sec_off + i * 40
        name = data[base:base + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, base + 8)
        sections.append({
            "name": name, "vsize": vsize, "vaddr": vaddr,
            "rawsize": rawsize, "rawptr": rawptr,
        })

    return {
        "machine": machine, "subsystem": subsystem, "chars": chars,
        "entry": entry, "image_base": image_base, "sections": sections,
        "reloc_rva": reloc_rva, "reloc_size": reloc_size,
    }


def main() -> int:
    if len(sys.argv) < 2:
        print("用法: efi_verify.py <BOOTX64.EFI> [预期内嵌的 kernel.bin]")
        return 2

    efi_path = Path(sys.argv[1])
    kernel_path = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    data = efi_path.read_bytes()
    pe = parse_pe(data)

    fails = []

    def check(ok, msg):
        print(("  ✅ " if ok else "  ❌ ") + msg)
        if not ok:
            fails.append(msg)

    print(f"镜像: {efi_path}  ({len(data)} 字节)")
    print(f"ImageBase: 0x{pe['image_base']:X}  EntryPoint: 0x{pe['entry']:X}")

    check(pe["machine"] == 0x8664, f"Machine = 0x{pe['machine']:X}（需 0x8664）")
    check(pe["subsystem"] == 10, f"Subsystem = {pe['subsystem']}（需 10 = EFI Application）")
    check(bool(pe["chars"] & 0x0002), "Characteristics 含 EXECUTABLE_IMAGE")

    text = next((s for s in pe["sections"] if s["name"] == ".text"), None)
    if text:
        in_text = text["vaddr"] <= pe["entry"] < text["vaddr"] + max(text["vsize"], text["rawsize"])
        check(in_text, f"EntryPoint 落在 .text 内（.text RVA 0x{text['vaddr']:X}）")
    else:
        check(False, "存在 .text 段")

    check(pe["reloc_size"] > 0,
          f"BaseRelocation 目录非空（RVA 0x{pe['reloc_rva']:X}, {pe['reloc_size']} 字节）")

    for s in pe["sections"]:
        print(f"  段 {s['name']:<8} RVA 0x{s['vaddr']:08X} 文件 0x{s['rawptr']:06X} "
              f"{s['rawsize']} 字节")

    if kernel_path and kernel_path.exists():
        kb = kernel_path.read_bytes()
        found = data.find(kb)
        check(found >= 0, f"内嵌 kernel.bin 与 {kernel_path.name} 逐字节一致（偏移 0x{found:X}）"
              if found >= 0 else "内嵌 kernel.bin 与独立构建产物一致")

    print()
    if fails:
        print(f"FAIL: {len(fails)} 项未通过")
        return 1
    print("PASS: PE32+ EFI 应用结构合法")
    return 0


if __name__ == "__main__":
    sys.exit(main())
