# 架构边界

本文件描述模块职责与依赖方向，供评审判断改动是否越界。依据：`src/`、`uefi/` 目录结构与 `README.md` 的 Repository Layout。

## 一、引导层（两条路径，一个内核）

| 路径 | 入口 | 职责 | 终点 |
|---|---|---|---|
| BIOS/MBR | `src/boot.asm`（`org 0x7C00`，16 位实模式） | 打印宣言、读取内核扇区、切保护模式（GDT + A20 + CR0.PE） | `_kernel_entry` |
| UEFI | `uefi/entry.asm` + `uefi/main.c`（PE32+，`BOOTX64.EFI`） | GOP 取帧缓冲、UEFI 内存表转 E820、填 bootinfo、`ExitBootServices`、64→32 位 shim | 同一 `_kernel_entry`，`esp = 0x90000` |

约束：

- 两条引导路径必须汇入同一个 `_kernel_entry`，且共用同一份 `kernel.bin`；任一路径单独改都必须同时验证另一条。
- 引导层不得依赖内核任何符号；`bootinfo` 是唯一数据契约（`src/bootinfo.h`）。
- UEFI 层不得引入 EDK2 或任何外部库，`uefi/efi.h` 为手写声明。

## 二、内核模块与依赖方向

| 模块 | 文件 | 职责 | 允许依赖 |
|---|---|---|---|
| 入口 | `kernel_entry.asm`、`kernel.c` | 栈设置、页表建立（128MB 恒等映射）、初始化序列 | 全部内核模块 |
| 物理内存 | `pmm.c/.h` | 位图页框分配/释放 | 无 |
| 内核堆 | `heap.c/.h` | `kmalloc`/`kfree`，首次适配 + 块合并 | pmm |
| 描述符 | `gdt.c/.h` | GDT（含 ring3 段 + TSS） | 无 |
| 中断与调度 | `interrupt.asm`、`sched.c/.h` | IDT、8259A PIC 重映射、PIT 100Hz、轮转切换 | gdt、process |
| 进程 | `process.c/.h` | 独立 CR3 页目录、进程表、自愈重生 | pmm、fs |
| 系统调用 | `syscall.c/.h`、`syscall_asm.asm` | `int 0x80` 分发、参数校验、ring3 启动 | 全部内核模块 |
| 文件系统 | `fs.c/.h` | NGFS：64KB 内存盘、超级块 + inode + 位图 | heap |
| 隔离验证 | `isolation.c/.h` | 只读漫游两套页表、跨空间写探针（写后复原）、`iso` 与 `selftest` 的证据来源；不分配、不建映射 | process、pmm（只读） |
| 键盘 | `keyboard.c/.h` | IRQ1、scancode set 1 → ASCII 环形缓冲 | sched |
| 文本输出 | `fbcon.c/.h`、`txtfont.c/.h`、`gfx.c`、`gfxfont.c` | GOP 帧缓冲文本、VGA mode 13h 引导页、16×16 CJK 回退 | 无 |
| 契约 | `version.h`、`linker.ld`、`bootinfo.h` | 命名层与版本、链接布局（内核 0x10000）、引导数据契约 | 无 |

依赖方向约束：

1. **禁止反向依赖**：底层（pmm / heap / gdt / fs）不得包含任何上层头文件。
2. **中断上下文约束**：中断处理路径（`interrupt.asm`、`sched.c` 的 tick 处理）不得调用可睡眠或依赖堆分配失败的代码；时钟路径只允许操作已预分配的静态结构。
3. **用户态指针**：任何从 ring3 传入的指针必须在 `syscall.c` 中先做范围与可写性校验，再转成内核可访问地址。
4. **工具链闭环**：`tools/fbgen/**`、`tools/gfxfont/**` 生成的 `src/fbcon_glyphs.h`、`src/gfxfont.c`、`src/txtfont_glyphs.h` 属生成物，禁止手工编辑；改动须改生成脚本后重新生成。
5. **`tools/` 不进镜像**：`tools/ci/**`、`tools/verify/**` 只用于构建与验证，不得被 `Makefile` 链接进 `kernel.bin`。

## 三、镜像与内存布局（跨模块契约）

| 项 | 值 | 事实源 |
|---|---|---|
| 内核加载地址 | `0x10000` | `src/linker.ld` |
| 引导扇区 + 内核扇区 | 128 扇区，镜像固定 `66048` B | `Makefile` |
| `kernel.bin` 上限 | `65536` B（超限构建失败） | `Makefile` |
| 内核栈 | `esp = 0x90000` | `kernel_entry.asm` |
| 共享内存页 | 每个进程页表映射在 `0xB0000` | `process.c`、`syscall.c` |
| 恒等映射范围 | 128MB | `kernel.c` |
| EFI 镜像基址 | `0x10000000` | `uefi/link.ld` |

任何一项改动都属于 `change-policy.md` 的 G3，必须先出 ADR。
