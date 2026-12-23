# SPDX-License-Identifier: MIT
# ============================================================
#  夔衡 Kuiheng - 构建脚本
#  Build 013: 命名分层 (nightglean / 夔衡 Kuiheng) + 用户态崩溃隔离
#
#  引导页两版可切换：
#    make            -> 开发版（一行：夔衡 Kuiheng 0.1.0 — a nightglean kernel）
#    make BANNER=release -> 发布版（六行：nightglean presents / 夔衡 Kuiheng 0.1.0 / ...）
#
#  VGA 文本模式没有「夔」字形，产品行默认 ASCII 兜底 "Kuiheng (夔衡) 0.1.0"；
#  想要纯 ASCII 用 STRICT_ASCII=1 -> "Kuiheng 0.1.0"。
#  发布版在 "nightglean presents" 后有 KH_BANNER_DELAY_MS (350ms) 的呼吸留白；
#  开发版强制跳过，也可 make BANNER=release FAST_BOOT=1 手动跳过。
#  完整 UTF-8 引导页同时输出到 COM1，`make run` 里就能看到。
# ============================================================

NASM  := nasm
CC    := gcc
LD    := ld
QEMU  := qemu-system-x86_64
BUILD := build

BOOT_BIN   := $(BUILD)/boot.bin
ENTRY_O    := $(BUILD)/kernel_entry.o
INTR_O     := $(BUILD)/interrupt.o
SYSCALL_O  := $(BUILD)/syscall_asm.o
KERNEL_O   := $(BUILD)/kernel.o
PMM_O      := $(BUILD)/pmm.o
HEAP_O     := $(BUILD)/heap.o
SCHED_O    := $(BUILD)/sched.o
FS_O       := $(BUILD)/fs.o
GDT_O      := $(BUILD)/gdt.o
PROCESS_O  := $(BUILD)/process.o
KBD_O      := $(BUILD)/keyboard.o
SYSCALL_C_O:= $(BUILD)/syscall.o
GFX_O      := $(BUILD)/gfx.o
GFXFONT_O  := $(BUILD)/gfxfont.o
TXTFONT_O  := $(BUILD)/txtfont.o
FBCON_O    := $(BUILD)/fbcon.o
ISOLATION_O:= $(BUILD)/isolation.o
KERNEL_ELF := $(BUILD)/kernel.elf
KERNEL_BIN := $(BUILD)/kernel.bin
IMG        := $(BUILD)/kuiheng.img

# --- 引导页开关（默认开发版） ---
BANNER       ?= dev
STRICT_ASCII ?= 0
# 片头呼吸延时：只在发布版生效；开发版强制 FAST_BOOT=1（调试不等半秒）
FAST_BOOT    ?= 0

ifeq ($(BANNER),release)
BANNER_DEF := -DKH_BANNER_RELEASE=1
# 发布版：FAST_BOOT=0 时保留 presents 后的那一拍静默
ifeq ($(FAST_BOOT),1)
FASTBOOT_DEF := -DKH_FAST_BOOT=1
else
FASTBOOT_DEF := -DKH_FAST_BOOT=0
endif
else
BANNER_DEF := -DKH_BANNER_RELEASE=0
# 开发版永远跳过延时
FASTBOOT_DEF := -DKH_FAST_BOOT=1
endif

ifeq ($(STRICT_ASCII),1)
ASCII_DEF := -DKH_STRICT_ASCII=1
else
ASCII_DEF := -DKH_STRICT_ASCII=0
endif

CFLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic \
          -Wall -Wextra -O2 -I src $(BANNER_DEF) $(ASCII_DEF) $(FASTBOOT_DEF)

# 修复 E4：-Wall -Wextra 已在上一行常开；-Werror 单独做开关而不是直接钉死：
# 内核代码目前对「新警告」尚未完全免疫，不同 gcc 小版本的 -Wextra 警告集合会漂，
# 直接 -Werror 会让一次工具链小升级把构建打断。需要严卡时用 `make STRICT=1`。
# （本轮已把 src 下所有 unused-function 警告清掉，STRICT=1 现在是干净通过的。）
ifeq ($(STRICT),1)
CFLAGS += -Werror
endif
LDFLAGS := -m elf_i386 -T src/linker.ld --nostdlib -no-pie
# 注意：gfx*.o 追加在最后，绝不插到中间——.text 里 ring3 用户代码的
# 地址（0x10300）与用户字符串页依赖已有 OBJS 顺序，插队会再次把它挤出
# 用户可执行页。0007 只加这两个只读对象。
# Build 022：isolation.o 追加在 gfx* 之后（纯函数 + 页表只读漫游，无
# 新增 .usertext/.userdata 内容），不改变 ring3 代码地址。
OBJS   := $(ENTRY_O) $(INTR_O) $(SYSCALL_O) $(KERNEL_O) $(PMM_O) $(HEAP_O) $(SCHED_O) $(FS_O) $(GDT_O) $(PROCESS_O) $(KBD_O) $(SYSCALL_C_O) \
          $(GFX_O) $(GFXFONT_O) $(TXTFONT_O) $(FBCON_O) $(ISOLATION_O)

.PHONY: all run clean release run-release uefi esp run-uefi

# uefi 目标曾排在 all 前面，若不钉死默认目标，裸 `make` 会变成
# 「只出 EFI 应用」，既不产 kuiheng.img 也不跑引导页。显式钉回 all。
.DEFAULT_GOAL := all

# ============================================================
#  UEFI 引导
#
#  同一份 kernel.bin 两种引导方式：
#    - BIOS/MBR  : boot.bin 读 128 扇区到 0x10000（原有路径，不变）
#    - UEFI/GOP  : uefi/main.c 这个 PE32+ 应用先把 kernel.bin 拷到 0x10000，
#                  再用 uefi/entry.asm 的垫片退回 32 位保护模式跳进去
#
#  GNU ld 的 i386pep 目标直接产出 PE32+，不需要 edk2 / MSVC / mingw。
# ============================================================
UEFI_BUILD  := build-uefi
EFI_APP     := $(UEFI_BUILD)/BOOTX64.EFI
ESP_IMG     := $(UEFI_BUILD)/esp.img

EFI_CFLAGS  := -m64 -ffreestanding -fno-stack-protector -fno-pic -mno-red-zone \
               -fno-asynchronous-unwind-tables -fshort-wchar -fno-builtin -Wall -Wextra
EFI_LDFLAGS := -m i386pep -T uefi/link.ld --subsystem 10 --image-base 0x10000000 \
               --section-alignment 0x1000 --file-alignment 0x200 --enable-reloc-section

uefi: $(EFI_APP)
	@echo "✅ UEFI 引导程序: $(EFI_APP) ($$(stat -c%s $(EFI_APP)) 字节)"

$(UEFI_BUILD):
	mkdir -p $@

$(UEFI_BUILD)/entry.obj: uefi/entry.asm uefi/efi.h | $(UEFI_BUILD)
	$(NASM) -f win64 $< -o $@

$(UEFI_BUILD)/main.obj: uefi/main.c uefi/efi.h src/bootinfo.h | $(UEFI_BUILD)
	$(CC) $(EFI_CFLAGS) -c $< -o $@

# objcopy -I binary 的符号名由「输入路径」决定，所以先 cd 进去用纯文件名，
# 这样 C 侧的 _binary_kernel_bin_start / _end 才和它一致。
$(UEFI_BUILD)/kernel_bin.obj: $(KERNEL_BIN) | $(UEFI_BUILD)
	cp $(KERNEL_BIN) $(UEFI_BUILD)/kernel.bin
	cd $(UEFI_BUILD) && objcopy -I binary -O elf64-x86-64 -B i386:x86-64 kernel.bin kernel_bin.obj

$(EFI_APP): $(UEFI_BUILD)/entry.obj $(UEFI_BUILD)/main.obj $(UEFI_BUILD)/kernel_bin.obj uefi/link.ld
	$(LD) $(EFI_LDFLAGS) -o $@ $(UEFI_BUILD)/entry.obj $(UEFI_BUILD)/main.obj $(UEFI_BUILD)/kernel_bin.obj
	python3 tools/verify/efi_verify.py $@ $(UEFI_BUILD)/kernel.bin
	@echo "✅ UEFI 应用: $@ ($$(stat -c%s $@) 字节)"

# ESP：UEFI 固件只认 FAT 分区上的 \EFI\BOOT\BOOTX64.EFI
esp: $(EFI_APP)
	@test -f $(ESP_IMG) || mformat -i $(ESP_IMG) -C -f 1440 ::
	@mmd -i $(ESP_IMG) ::EFI 2>/dev/null || true
	@mmd -i $(ESP_IMG) ::EFI/BOOT 2>/dev/null || true
	mcopy -o -i $(ESP_IMG) $(EFI_APP) ::EFI/BOOT/BOOTX64.EFI
	@echo "✅ ESP 镜像: $(ESP_IMG) ($$(stat -c%s $(ESP_IMG)) 字节)"

# OVMF 是 UEFI 固件，不带 CSM；能起来就说明真的是 UEFI 引导
OVMF ?= /usr/share/OVMF/OVMF_CODE.fd

run-uefi: esp
	$(QEMU) -m 256M -machine q35 \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
		-drive format=raw,file=$(ESP_IMG) \
		-serial stdio

all: $(IMG)

$(BUILD):
	mkdir -p $(BUILD)

$(BOOT_BIN): src/boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@
	@echo "[1/10] 引导扇区: $$(stat -c%s $@) 字节"

$(ENTRY_O): src/kernel_entry.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[2/10] 内核入口已编译"

$(INTR_O): src/interrupt.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[3/10] 中断例程已编译"

$(SYSCALL_O): src/syscall_asm.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@
	@echo "[4/10] 系统调用汇编已编译"

$(KERNEL_O): src/kernel.c src/version.h src/gfx.h src/txtfont.h src/pmm.h src/heap.h src/sched.h src/fs.h src/gdt.h src/syscall.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[5/10] kernel.c 已编译"

$(PMM_O): src/pmm.c src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[6/10] pmm.c 已编译"

$(HEAP_O): src/heap.c src/heap.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[7/10] heap.c 已编译"

$(SCHED_O): src/sched.c src/sched.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[8/10] sched.c 已编译"

$(FS_O): src/fs.c src/fs.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[9/10] fs.c 已编译"

$(GDT_O): src/gdt.c src/gdt.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[10/11] gdt.c 已编译"

$(PROCESS_O): src/process.c src/process.h src/pmm.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[11/12] process.c 已编译"

$(KBD_O): src/keyboard.c src/keyboard.h src/sched.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[12/12] keyboard.c 已编译"

$(SYSCALL_C_O): src/syscall.c src/version.h src/syscall.h src/gdt.h src/sched.h src/process.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[12/12] syscall.c 已编译"

$(GFX_O): src/gfx.c src/gfx.h src/gfxfont.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[12/12] gfx.c 已编译"

$(GFXFONT_O): src/gfxfont.c src/gfxfont.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[12/12] gfxfont.c 已编译"

$(TXTFONT_O): src/txtfont.c src/txtfont.h src/txtfont_glyphs.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[12/12] txtfont.c 已编译"

# GOP 帧缓冲文本控制台。排在所有对象之后链接 ——
# 它的 .text 增长不会挪动前面对象的地址（ring3 用户代码定址 0x10300）。
$(FBCON_O): src/fbcon.c src/fbcon.h src/fbcon_glyphs.h src/bootinfo.h src/txtfont_glyphs.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[13/13] fbcon.c 已编译"

# Build 022：地址空间隔离验证。同样排在最后，只读页表、不新增用户段内容。
$(ISOLATION_O): src/isolation.c src/isolation.h src/process.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "[13/13] isolation.c 已编译"

$(KERNEL_ELF): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(KERNEL_BIN): $(KERNEL_ELF)
	objcopy -O binary $< $@
	@echo "内核二进制: $$(stat -c%s $@) 字节"

# 内核上限 128 扇区 = 64 KB（boot.asm KERNEL_SECTORS）。
# 这里显式卡一道，避免 kernel.bin 超限时被 truncate 静默截断 ——
# 那会得到一个"构建成功但引导必崩"的镜像。
KERNEL_MAX_BYTES := 65536
IMG_BYTES        := 66048

$(IMG): $(BOOT_BIN) $(KERNEL_BIN)
	@test $$(stat -c%s $(KERNEL_BIN)) -le $(KERNEL_MAX_BYTES) || \
		{ echo "❌ kernel.bin 超过 64KB（128 扇区）上限，需抬高 boot.asm 的 KERNEL_SECTORS"; exit 1; }
	cat $(BOOT_BIN) $(KERNEL_BIN) > $@
	truncate -s $(IMG_BYTES) $@
	@echo "✅ 镜像生成: $@ ($$(stat -c%s $@) 字节)"

# 串口单独走 stdio，引导页 UTF-8 原文直接打终端（不依赖 VGA 字体）
run: $(IMG)
	$(QEMU) -m 128M -drive format=raw,file=$(IMG) -serial stdio

# 发布版引导页
release:
	$(MAKE) BANNER=release

run-release:
	$(MAKE) BANNER=release run

clean:
	rm -rf $(BUILD)
