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
KERNEL_ELF := $(BUILD)/kernel.elf
KERNEL_BIN := $(BUILD)/kernel.bin
IMG        := $(BUILD)/kuiheng.img

# --- 引导页开关（默认开发版） ---
BANNER       ?= dev
STRICT_ASCII ?= 0

ifeq ($(BANNER),release)
BANNER_DEF := -DKH_BANNER_RELEASE=1
else
BANNER_DEF := -DKH_BANNER_RELEASE=0
endif

ifeq ($(STRICT_ASCII),1)
ASCII_DEF := -DKH_STRICT_ASCII=1
else
ASCII_DEF := -DKH_STRICT_ASCII=0
endif

CFLAGS := -m32 -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic \
          -Wall -Wextra -O2 -I src $(BANNER_DEF) $(ASCII_DEF)
LDFLAGS := -m elf_i386 -T src/linker.ld --nostdlib -no-pie
# 注意：gfx*.o 追加在最后，绝不插到中间——.text 里 ring3 用户代码的
# 地址（0x10300）与用户字符串页依赖已有 OBJS 顺序，插队会再次把它挤出
# 用户可执行页。0007 只加这两个只读对象。
OBJS   := $(ENTRY_O) $(INTR_O) $(SYSCALL_O) $(KERNEL_O) $(PMM_O) $(HEAP_O) $(SCHED_O) $(FS_O) $(GDT_O) $(PROCESS_O) $(KBD_O) $(SYSCALL_C_O) \
          $(GFX_O) $(GFXFONT_O) $(TXTFONT_O)

.PHONY: all run clean release run-release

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

$(KERNEL_ELF): $(OBJS) src/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(KERNEL_BIN): $(KERNEL_ELF)
	objcopy -O binary $< $@
	@echo "内核二进制: $$(stat -c%s $@) 字节"

$(IMG): $(BOOT_BIN) $(KERNEL_BIN)
	cat $(BOOT_BIN) $(KERNEL_BIN) > $@
	truncate -s 29696 $@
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
