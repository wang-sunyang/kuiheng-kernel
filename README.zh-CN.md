# kuiheng-kernel

> **2026 — redefining the OS.**

**nightglean** 出品 **夔衡 Kuiheng** —— *a nightglean kernel · 长夜拾星*

🌐 **语言**: [English](README.md) | **简体中文**

从一个汇编字符开始构建的新一代操作系统内核。

## 命名

三层，绝不混用。源码里集中在 [`src/version.h`](src/version.h)，是唯一真源。

| 层 | 名称 | 用在哪 |
|----|------|--------|
| 厂牌 | `nightglean` / 长夜拾星 | GitHub org、`presents` 行、内核署名 |
| 产品 | `夔衡` / `Kuiheng` | 内核名、repo 名、`uname -s` |
| 内核署名 | `a nightglean kernel · 长夜拾星` | 引导页署名行 |

```console
$ uname -s
kuiheng
```

厂牌名不会作为产品名出现 —— 不在 `uname` 里，不在 repo 名里，也不在引导页的产品行上。

[![Build 021](docs/build-021-screenshot.png)](docs/build-021-screenshot.png)

*Build 021 在 QEMU 中运行——毫秒级 `sleep` 系统调用（PIT ch2 忙等）+ `selftest` 健康检查；顺带修正了过时的 CI 断言文案以反映崩溃自愈。*

### 仓库名与 sysname

`uname -s` 打印产品层短名，仓库名是这个短名加一个产物后缀。

| 表面 | 取值 | 来源 |
|------|------|------|
| `uname -s` | `kuiheng` | `KH_SYSNAME` |
| 仓库名 | `kuiheng-kernel` | `kuiheng` + `-kernel` |

两者不会漂移：`kuiheng-kernel` 去掉 `-kernel` 后缀，正好就是 `uname -s` 的输出。厂牌名不出现在
任何一个表面上——没有 `nightglean` 这个 sysname，`nightglean-kernel` 是已退役的旧仓库名，只作为
占位保留并指向这里。

## 当前状态

- [x] 引导扇区——上电打印宣言
- [x] 保护模式切换（GDT、A20、CR0.PE）
- [x] 32 位 C 内核主体——直接写 VGA 显存
- [x] 物理内存探测（BIOS E820）
- [x] 4KB 分页——identity mapping 128MB，CR3 + CR0.PG 已启用
- [x] 物理页帧管理器（PMM）——位图分配器，分配/释放
- [x] 内核堆——`kmalloc`/`kfree`，first-fit + 块合并
- [x] 抢占式调度器——IDT + PIC + PIT @ 100Hz，轮转上下文切换
- [x] NGFS 文件系统——64KB RAM disk，超级块 + inode + 位图，完整 CRUD
- [x] Ring 3 用户态 + `int 0x80` 系统调用（GDT 用户段、TSS、系统调用门）
- [x] 进程隔离——U/S 分页（内核页仅 supervisor 可访问）+ 系统调用参数校验
- [x] 多进程——独立 CR3 页目录，相同虚拟地址映射到不同物理数据
- [x] 抢占式进程调度——PIT 定时器抢占 ring3，保存/恢复 CR3 + 寄存器帧，轮转调度
- [x] 交互式 shell——PS/2 键盘（IRQ1）、ring3 行编辑、help/echo/ver/whoami 命令
- [x] 文件 I/O 系统调用——shell 的 ls/cat/write 操作真实 NGFS 文件
- [x] 用户程序崩溃隔离——ring3 进程故障被回收，内核继续运行
- [x] 进程自动重生——被杀的用户进程被安全重置并重新调度（自愈）
- [x] 可观测性——`ps` 进程表、`uptime` 运行时长、`stats` 系统调用审计计数
- [x] 引导页节奏——发布版 `presents` 后 350ms 呼吸停顿，`FAST_BOOT` 可跳过
- [x] 进程间通信——单槽 IPC 邮箱、`SYS_SEND`/`SYS_RECV`、`say` 命令
- [x] 用户态堆——`SYS_BRK` 按需映射物理页、ring3 bump allocator、`mem` 观察器
- [x] 共享内存——同一物理页映射到所有进程的 0xB0000、零拷贝 IPC
- [x] 集成自检——`selftest` 逐一验证 7 个子系统、无副作用
- [x] 毫秒休眠——`SYS_SLEEP` / `sleep <ms>`（PIT ch2 忙等）
- [x] 可编程引导页——release 启动页在 VGA mode 13h 下按字形记录绘制
- [x] 文本模式中文兜底——夔衡 16×16 双格字形烧进 VGA 字库
- [x] UEFI 引导——PE32+ EFI 应用 `BOOTX64.EFI` + GOP 帧缓冲输出，纯 UEFI 固件不需要 CSM（Build 13）

## 构建状态

| 项目 | 现状 |
|------|------|
| 最新公开 Build | **021**（2026-12-18）— 毫秒级 `sleep`（`SYS_SLEEP`，PIT ch2 忙等，1..5000 ms）+ `selftest`，审计槽 16→32 |
| Build 契约事实源 | [BUILD_LOG.md](BUILD_LOG.md) — 自 Build 014 起，每个公开 Build 必须含「主题 / 验收 / 已知限制」三行 |
| 最近一次完整双路径启动验证 | **Build 013** — BIOS/MBR（VGA 文本）与 UEFI/GOP（线性帧缓冲）两条路径均在 QEMU 下通过 |
| 真机 | **仍未验证** — BIOS 路径是 `org 0x7C00` 的 16 位实模式引导扇区，需要 CSM/Legacy Boot；UEFI 路径是 `uefi/` 下的 PE32+，只在 OVMF 上验证过 |
| CI | ubuntu-24.04；可复现性用 debian:12（gcc 12.2.0, GNU ld 2.40） |
| 已知限制 | 真机启动未测；CI write-back 保持关闭 |

产物体积（`BOOTX64.EFI` 36,904 B、`kernel.bin` / `kernel.img` 两套数字）、CI 步骤数（14/14）、补丁回放（12/12）、
QEMU 22.8.2 下的通过数（dev 15 passed / release 20 passed）、键位覆盖（104/104 scancode）与引导页时序表，
逐项证据见 **[docs/BUILD-VERIFICATION.zh-CN.md](docs/BUILD-VERIFICATION.zh-CN.md)**（从本 README 原样迁出，未删内容）。

## 快速开始

```bash
# 安装依赖（Ubuntu/Debian）
sudo apt-get install nasm qemu-system-x86 build-essential

# 编译并运行（开发版引导页，一行）
make
make run

# 发布版引导页（六行：presents / 产品 / 署名 / slogan / tagline）
make run-release
#   或：make BANNER=release && make run
```

UEFI 路径（纯 UEFI 固件，不需要 CSM）：

```bash
sudo apt-get install ovmf mtools      # 额外依赖
make uefi                              # 出 build-uefi/BOOTX64.EFI，并跑静态校验
make esp                               # 打包成含 \EFI\BOOT\BOOTX64.EFI 的 FAT 镜像
make run-uefi                          # QEMU + OVMF 启动（q35，固件不带 CSM）
```

预期输出：

开发版引导页（默认，一行）：

```
夔衡 Kuiheng 0.1.0 — a nightglean kernel
================================================================================
NGFS (Kuiheng File System) 128 blk x 512B, free = 126 blocks
  create inode 0/1  write 41/59B  readback MATCH  rm=1 free=125
CR0 = 0x80000011  (PG=1, PE=1) | NGFS + PMM + Heap OK
USER SHELL (ring3, preemptive with bg process) - type help

SHELL=proc0  BG=proc1  bg_counter=836  sw=144/144

kuiheng> write HELLO.TXT ngfs file i/o rocks
Wrote 19 bytes to HELLO.TXT
kuiheng> cat HELLO.TXT
ngfs file i/o rocks
kuiheng> uname
kuiheng
kuiheng>
```

发布版引导页（`make BANNER=release`），六行，UTF-8 原文同时送到 COM1 串口。
**`presents` 与产品行之间是 350ms 的停顿——不是空行，是呼吸。** 空行给眼睛，
延时给时间：它让"长夜拾星"真的有了夜的长度，让夔鼓响之前先落一拍安静。

```
nightglean presents
        ← 这里停 350ms（KH_BANNER_DELAY_MS），不是空行
夔衡 Kuiheng 0.1.0
a nightglean kernel · 长夜拾星
夔鼓一响，雷霆有律。
2026 — redefining the OS.
```

> **节奏说明（Build 016）**：这段呼吸是 [`src/version.h`](src/version.h) 里的
> `KH_BANNER_DELAY_MS = 350` —— 和版本号同级的唯一可审计配置。**只在发布版**：
> 开发版没有 `presents` 这一拍，`make BANNER=release FAST_BOOT=1` 可手动跳过
> 供 CI/调试。200–500ms 是仪式，超过 1s 就成卡顿。延时用 PIT channel 2
> 单次模式忙等——不依赖调度器、定时器中断或键盘，中断就绪前就能工作。
> 截图截不出延时，但每个开机的人都能感觉到。

> **字体说明**：VGA 文本模式（80×25 / CP437）没有「夔」的字形，所以产品行
> 默认走 ASCII 兜底 `Kuiheng (夔衡) 0.1.0` —— ASCII 在前，字形缺失时依然读得通。
> 需要纯 ASCII 就用 `STRICT_ASCII=1` 编译，得到 `Kuiheng 0.1.0`；
> 或者直接看串口（`make run` 默认 `-serial stdio`），那里是逐字正确的 UTF-8。

## 架构

两段式引导：BIOS/MBR 把引导扇区载到 `0x7C00`，切保护模式后跳进 `kernel_entry.asm`；
UEFI 路径由 `uefi/` 的 PE32+ 应用建好 GOP 帧缓冲与内存图、`ExitBootServices` 后交棒给同一个 `_kernel_entry`。
内核启动顺序为 分页 → PMM → 内核堆 → NGFS → 自检 → GDT/TSS → `int 0x80` 门 → ring3 → 调度器；
Build 008–021 的地址空间隔离、多进程、抢占调度、文件 I/O、自愈重生、可观测性、IPC、用户堆、共享内存、
自检、毫秒休眠逐一记录在 **[docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md)**（含完整 ASCII 引导图与逐 Build 备注，
正文与原 README 逐字一致）。

## 仓库结构

```
kuiheng-kernel/
├── src/
│   ├── boot.asm           # 第一阶段引导程序
│   ├── kernel_entry.asm   # 32 位内核入口
│   ├── kernel.c / .h      # 内核主体 + 分页设置
│   ├── pmm.c / pmm.h      # 物理页帧管理器（位图）
│   ├── heap.c / heap.h    # 内核堆（kmalloc/kfree）
│   ├── interrupt.asm      # IDT 加载、IRQ0 桩、任务切换原语
│   ├── sched.c / sched.h  # IDT/PIC/PIT + 轮转调度器
│   ├── fs.c / fs.h        # RAM disk 上的 NGFS 文件系统
│   ├── gdt.c / gdt.h      # 含用户段 + TSS 的 GDT
│   ├── syscall.c / .h     # int 0x80 分发器 + ring3 启动器
│   ├── syscall_asm.asm    # 系统调用桩 + ring3 用户程序
│   ├── process.c / .h     # 每进程页目录（CR3 地址空间）
│   ├── keyboard.c / .h    # PS/2 键盘驱动（IRQ1，scancode → ASCII）
│   ├── version.h          # 命名分层 + 版本号（唯一真源）
│   └── linker.ld          # 链接脚本（内核位于 0x10000，导出 _kernel_end）
├── uefi/                  # UEFI 引导路径（Build 13）
│   ├── efi.h              # EFI 表结构 + GOP / memory map 定义（子集，手写，不依赖 EDK2）
│   ├── main.c             # GOP 取帧缓冲、UEFI 内存表翻 E820、写 bootinfo、ExitBootServices
│   ├── entry.asm          # PE32+ 入口 _start + 64→32 位长模式回退垫片
│   └── link.ld            # -m i386pep 的 PE32+ 链接脚本（image base 0x10000000）
├── docs/                  # VISION + 各构建截图
├── Makefile
├── README.md              # 英文（默认）
└── README.zh-CN.md        # 简体中文
```

## 技术栈

| 层次 | 选型 |
|------|------|
| 引导阶段 | 汇编（NASM，16 位实模式） |
| 内核主体 | C（freestanding，无标准库） |
| 内存探测 | BIOS E820（INT 15h） |
| 分页 | 4KB 页，identity mapping 128MB |
| 物理内存 | 位图页帧分配器 |
| 内核堆 | First-fit + 块合并 |
| 中断 | IDT + 8259A PIC（已重映射） |
| 定时器 | 8253/8254 PIT @ 100Hz |
| 调度器 | 抢占式轮转，软件上下文切换 |
| 文件系统 | NGFS——RAM disk，超级块 + inode + 位图 |
| 特权级 | Ring 0 内核 + Ring 3 用户（GDT DPL3 段） |
| 系统调用 | `int 0x80` 门 → 分发（SYS_PRINT … SYS_WRITE），返回 -errno |
| 隔离 | U/S 分页（内核页仅 supervisor）+ 系统调用参数校验 + #PF/#GP 杀进程 |
| 多进程 | 每进程独立 CR3 页目录 |
| 抢占 | PIT 定时器抢占 ring3，保存/恢复 ESP + CR3，轮转调度 |
| 键盘 | PS/2 驱动，IRQ1，scancode set 1 → ASCII 环形缓冲 |
| Shell | 交互式 ring3 行编辑 + 内核命令解释器 |
| 文件 I/O 系统调用 | SYS_LS / SYS_CAT / SYS_WRITE 基于 NGFS |
| 测试环境 | QEMU |
| 初始架构 | 仅 x86（i386 内核 + PE32+ UEFI 应用）；RISC-V / ARM 不在当前阶段计划内 |

## 构建记录

| 构建 | 日期 | 里程碑 |
|------|------|--------|
| 001 | 2026-12-09 | 引导扇区——屏幕打印宣言 |
| 002 | 2026-12-09 | 32 位保护模式 + C 内核——`CR0 PE=1` |
| 003 | 2026-12-09 | E820 探测 + 4KB 分页——`CR0 PG=1` |
| 004 | 2026-12-09 | PMM 位图分配器 + 内核堆——分配/释放测试通过 |
| 005 | 2026-12-10 | 抢占式轮转调度器——3 任务，PIT 驱动上下文切换 |
| 006 | 2026-12-10 | NGFS 文件系统——64KB RAM disk，完整创建/写入/读取/删除 |
| 007 | 2026-12-10 | Ring 3 用户态 + `int 0x80` 系统调用——用户/内核特权隔离 |
| 008 | 2026-12-12 | 进程隔离——U/S 分页 + 系统调用参数校验 |
| 009 | 2026-12-12 | 多进程——独立 CR3 空间，相同虚拟地址读到不同数据 |
| 010 | 2026-12-12 | 抢占式进程调度——PIT 抢占 ring3，CR3 轮转 |
| 011 | 2026-12-13 | 交互式 shell——键盘 IRQ1、SYS_GETC/PUTC/EXEC、ring3 行编辑 |
| 012 | 2026-12-13 | 文件 I/O——SYS_LS/CAT/WRITE，shell 的 ls/cat/write 操作真实 NGFS |
| 013 | 2026-12-15 | 系统调用参数安全、启动崩溃修复、PS/2 set-1 键位表纠正、`uname -s` 下标修复、VGA mode 13h 引导页、GETPID、shift/caps 层、64 位后台计数、16×16 中文兜底——经 PR #1 合入 `master`；随后补 UEFI 引导——PE32+ EFI 应用 + GOP 帧缓冲输出 + UEFI 内存表翻 E820 + 64→32 位垫片，纯 UEFI 固件无需 CSM，同一份 `kernel.bin` 两条引导路径并存 |
| 014 | 2026-12-15 | 进程自愈重生——可重入的 `process_reset`、在下一 tick 安全延迟重生、`rs=` 计数；`killbg` 演示从"永久死亡"变为"故障→隔离→重生→恢复调度" |
| 015 | 2026-12-15 | 可观测性——`ps` 进程表、`uptime`（PIT tick）、`SYS_PS/UPTIME/STATS`、每系统调用审计计数 |
| 016 | 2026-12-16 | 引导页节奏——发布版 `presents` 后 350ms 呼吸（PIT ch2 忙等、单一真源 `KH_BANNER_DELAY_MS`、`FAST_BOOT` 跳过）|
| 017 | 2026-12-16 | 进程间通信——内核单槽 IPC 邮箱、`SYS_SEND`/`SYS_RECV`、`say` 命令，后台进程接收并打印 |
| 018 | 2026-12-17 | 用户态堆——`SYS_BRK` 按需映射物理页到每进程页表、ring3 bump allocator、`mem` 观察器 |
| 019 | 2026-12-17 | 共享内存——同一物理页映射到所有进程 0xB0000、双写共享计数、`shm` 观察器 |
| 020 | 2026-12-17 | 集成自检——`selftest` 验证 PMM/堆/NGFS/IPC/brk/SHM/调度 7 项、无副作用 |
| 021 | 2026-12-18 | 毫秒休眠——`SYS_SLEEP`（PIT ch2 忙等，1..5000ms）、审计表 16→32、修正过时 CI 文案 |

### Build 契约

按 [BUILD_POLICY.md](BUILD_POLICY.md)，每个公开 Build 带三行契约：**主题 / 验收 / 已知限制**。
014 之前的 Build 早于该政策，只在上表简记。从 014 起完整契约如下；
`tools/ci/check-build-contract.sh` 会校验这三行。

#### Build 021 — 毫秒休眠

- **主题**：`SYS_SLEEP` 提供毫秒级休眠（PIT ch2 忙等），shell 用 `sleep <ms>` 演示；审计表扩容；修正过时 CI 文案。
- **验收**：`make` → `sleep 300` 显示 `sleep 300ms ... done`；固定 2.5 秒抓屏对比 `sleep 300`（sw≈105）vs `sleep 3000`（sw≈1），证明时长与参数成正比；两遍 sha256 一致。
- **已知限制**：忙等占 CPU 且 int 0x80 清 IF 使调度冻结、无唤醒中断、精度受 PIT 分辨率(~1ms)限制。
- **不包含**：非阻塞定时器、定时器链表、睡眠队列（需可唤醒中断）。

#### Build 020 — 集成自检

- **主题**：`selftest` 逐一验证 7 个已交付子系统——PMM / 堆 / NGFS / IPC / brk / SHM / 调度，无副作用。
- **验收**：`make` → `selftest` → 7 项全 `[PASS]`、`RESULT: 7 passed, 0 failed`；自检后 shell 与调度继续正常。
- **已知限制**：只测已实现子系统、无压力/并发测试、单跑一次无历史记录。
- **不包含**：性能基准、真机硬件检测、原子自旋锁（单核抢占下会死锁，未实现）。

#### Build 019 — 共享内存

- **主题**：两个 ring3 进程把同一物理页映射到各自的 0xB0000，零拷贝交换数据——与消息槽形成 IPC 两件套。
- **验收**：`make` → `shm` → `shell[S]=S  bg[B]=B  shared_counter=<n>`，计数持续增长；两遍构建 sha256 一致。
- **已知限制**：单页 4KB、无硬件同步原语、共享页跨 respawn 保留、掉电丢失。
- **不包含**：消息队列、信号量、共享页权限控制。

#### Build 018 — 用户态堆

- **主题**：ring3 进程拥有按需增长的用户堆——`SYS_BRK` 真正映射物理页，用户态 bump allocator 申请内存写入读回。
- **验收**：`make` → 开机见 `malloc test: HELLO`；`mem` → proc1 `brk=0xA0010 pages=1/16 used=16B`、proc2 堆独立为 0；两遍构建 sha256 一致。
- **已知限制**：单段堆、bump 无 free 碎片整理、上限 64KB、掉电丢失。
- **不包含**：slab/伙伴分配器、多线程堆、共享内存。

#### Build 017 — 进程间通信

- **主题**：两个 ring3 进程通过内核单消息槽交换文本——shell 用 `say` 发，后台进程收并打印。
- **验收**：`make` → shell 输入 `say hello from shell via IPC` → 见 `[IPC] posted:` 回显、后台进程打印同一消息；`sw=` 均衡、`rs=` 稳定。
- **已知限制**：单消息槽、无队列、无阻塞/同步、掉电丢失；消息上限 64 字节。
- **不包含**：共享内存 IPC、信号量、跨进程同步原语。

#### Build 016 — 引导页节奏

- **主题**：发布版在 `nightglean presents` 后停一拍（350ms）再出产品名——时间留白，不是空行。
- **验收**：`make BANNER=release` → 串口 presents→产品行 ≈350ms；`make BANNER=release FAST_BOOT=1` → <5ms；两遍构建 sha256 一致。
- **已知限制**：截图无法体现延时；真机未测。
- **不包含**：调度器重构（留后续主题）。

#### Build 015 — 系统可观测性

- **主题**：内核暴露内部状态——进程表、运行时长、syscall 审计计数。
- **验收**：`make` → shell 输入 `ps` / `uptime` / `stats`，见进程表、秒数、PRINT/GETC/PUTC/EXEC 计数。
- **已知限制**：计数仅自开机累计，掉电清零；无历史趋势。
- **不包含**：进程级 CPU 时间统计。

#### Build 014 — 进程自愈重生

- **主题**：ring3 进程崩溃后被隔离、延迟安全重生、恢复调度——系统自愈。
- **验收**：`make` → shell 输入 `killbg` → 状态行 `rs=1`，后台计数从零重新增长，shell 存活。
- **已知限制**：重生复用同一内核栈槽位；多进程同时崩溃未覆盖。
- **不包含**：用户态主动退出/回收（无 SYS_EXIT 生命周期）。

## 文档导航

| 想知道什么 | 去哪看 |
|------------|--------|
| 内核怎么起来的、每个 Build 改了什么 | [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md) · [English](docs/ARCHITECTURE.md) |
| 产物多大、CI 怎么验的、引导页时序 | [docs/BUILD-VERIFICATION.zh-CN.md](docs/BUILD-VERIFICATION.zh-CN.md) · [English](docs/BUILD-VERIFICATION.md) |
| 什么才算一个 Build、怎么发号 | [BUILD_POLICY.md](BUILD_POLICY.md) · [BUILD_LOG.md](BUILD_LOG.md) |
| 改动分级与 PR 门禁 | [docs/engineering/change-policy.md](docs/engineering/change-policy.md) |
| 已归档分支与 tag | [docs/engineering/branch-archive.md](docs/engineering/branch-archive.md) |
| UEFI 路径怎么跑 | [docs/UEFI-BOOT.md](docs/UEFI-BOOT.md) |
| 内核与用户态边界 | [docs/architecture-boundaries.md](docs/architecture-boundaries.md) |
| 真机验证查到哪一步 | [docs/REAL-HARDWARE-VERIFICATION.md](docs/REAL-HARDWARE-VERIFICATION.md) |
| 产品定位与路线 | [docs/VISION.md](docs/VISION.md) |
| 怎么参与 | [CONTRIBUTING.md](CONTRIBUTING.md) |

## 许可证

**MIT** © 2026 Wang Sunyang，全文见 [`LICENSE`](LICENSE)。

本仓库以 MIT 许可证发布：允许商用、修改、分发与闭源集成，只需在所有副本或实质性部分中
保留版权声明与本许可声明。

选 MIT 而不选 copyleft 的理由，以及「只能单向演进」的不可逆性评估，记录在
[ADR-0001](docs/adr/0001-license-mit.md)。

## 贡献

- 贡献流程与 PR 模板：[CONTRIBUTING.md](CONTRIBUTING.md) · [.github/pull_request_template.md](.github/pull_request_template.md)
- 什么才算一个 Build：[BUILD_POLICY.md](BUILD_POLICY.md)
- 改动分级与门禁清单：[docs/engineering/change-policy.md](docs/engineering/change-policy.md)
- 已归档分支与对应 tag：[docs/engineering/branch-archive.md](docs/engineering/branch-archive.md)
- `master` 受分支保护，不接受直接推送。

## 愿景

设计哲学与路线图见 [docs/VISION.md](docs/VISION.md)。

---

*nightglean——于暗处耕耘，拾取新知。*
