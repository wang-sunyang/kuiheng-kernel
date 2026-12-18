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

### Build 13（当前）——UEFI 引导 + BIOS 引导

| 判据 | 结果 |
|------|------|
| UEFI 应用 | `build-uefi/BOOTX64.EFI` 36,904 B——PE32+、Machine `0x8664`、Subsystem 10（EFI Application）、`.reloc` 非空 |
| EFI 静态校验 | `tools/verify/efi_verify.py` 全项 PASS，含「内嵌 `kernel.bin` 与本次构建产物逐字节一致」 |
| `kernel.bin` | dev 28,746 B · release 32,842 B（比仅 BIOS 构建增大 4 KB 左右） |
| `kernel.img` | dev 66,048 B · release 66,048 B（1 boot + 128 kernel 扇区） |
| 引导路径 | BIOS/MBR（VGA 文本模式）与 UEFI/GOP（线性帧缓冲）两条，进入同一个 `_kernel_entry`，栈同为 `0x90000` |
| CI | workflow `kuiheng-build013-uefi`——两条路径各跑一次 QEMU，UEFI 用 OVMF（固件无 CSM），串口 + screendump 双判据 |
| 真机 | **仍未验证**——见 [`docs/REAL-HARDWARE-VERIFICATION.md`](docs/REAL-HARDWARE-VERIFICATION.md) |

原理、构建方式与限制（只有 x86_64 固件、无签名、帧缓冲必须低于 4 GiB、E820 上限 128 条）
见 [`docs/UEFI-BOOT.md`](docs/UEFI-BOOT.md)。

### Build 13（基础判据）
Build 013 是在 GitHub Actions 上端到端验过的，不只是本地跑通。

| 判据 | 结果 |
|------|------|
| CI | `ubuntu-24.04`，workflow `kuiheng-build013`——14/14 步全绿 |
| 补丁重放 | 从 Build 012 基线依次应用 0001–0012，12/12 |
| tree | 最后一个补丁提交的 tree `9873268…`——与重写前逐字符相同 |
| `kernel.bin` | dev 24,650 B · release 28,746 B |
| `kernel.img` | dev 29,696 B · release 29,696 B（1 boot + 57 kernel 扇区） |
| 启动 | QEMU 22.8.2——dev 15 passed / 0 failed · release 20 passed / 0 failed |
| 键位 | 104 / 104 精确匹配 |
| 逐字节可复现 | `debian:12` 容器（gcc 12.2.0、GNU ld 2.40）——连跑两遍逐字节一致，且四个产物 sha256 与本地 Debian 12 基线完全相同 |

已知限制：
- **真机引导仍未验证**——BIOS 路径是纯 16 位实模式引导扇区（`src/boot.asm`：`org 0x7C00`），
  需要 CSM / Legacy Boot 才能起；UEFI 路径是 `uefi/` 下的 PE32+ 应用，走 GOP 帧缓冲，
  纯 UEFI 固件可直接启动，但**目前只在 OVMF 上验证过**，还没上过真机。两条路径都没有签名，
  Secure Boot 开启时会被固件拒绝。键盘去抖与显卡时序同样未被 QEMU 覆盖。
  验证步骤与 PASS/FAIL 判据见 [`docs/REAL-HARDWARE-VERIFICATION.md`](docs/REAL-HARDWARE-VERIFICATION.md)。
- **CI 回写默认关闭**（`ALLOW_WRITEBACK`），绿灯不会覆盖已验收的链。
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

### 引导页验收标准

| 构建 | presents 拍 | 串口预期时序 |
|------|------------|-------------|
| `make`（开发版）| 无 `presents` 行 | 单行开发文案，无停顿 |
| `make BANNER=release` | 有 | `presents` → 产品行 ≈ 350ms |
| `make BANNER=release FAST_BOOT=1` | 有 | `presents` → 产品行 < 5ms |

带时间戳验证：
`stdbuf -oL qemu-system-x86_64 ... -serial stdio | while read l; do echo "$(date +%s%3N) $l"; done`

## 架构

```
BIOS
  │ 把 boot.bin 加载到 0x7C00
  ▼
boot.asm (16 位实模式)
  │ 1. 通过 CHS 读盘把内核加载到 0x10000
  │ 2. 通过 INT 15h/E820 探测内存 -> 缓冲区 0x8000
  │ 3. lgdt -> A20 -> CR0.PE=1 -> 远跳转到 0x08:0x10000
  ▼
kernel_entry.asm (32 位) -> kernel.c
  │ 1. setup_paging(): 32 个页表，identity-map 128MB，CR3 + CR0.PG
  │ 2. pmm_init(): 基于 E820 RAM 区域的位图分配器
  │ 3. heap_init(): 建立在 PMM 页之上的 first-fit 内核堆
  │ 4. fs_init(): 从 PMM 分配 16 页作 RAM disk，格式化 NGFS
  │ 5. 自检：创建/写入/读取/列目录/删除文件，校验数据
  │ 6. gdt_install(): 内核+用户段(DPL3) + TSS
  │ 7. syscall_init(): int 0x80 DPL3 门，然后 lidt
  │ 8. switch_to_user(): iret 进入 ring 3 用户程序
  │    → 用户调用 SYS_PRINT (int 0x80) → 内核写 VGA
  │    → 用户调用 SYS_EXIT → 内核在 ring 0 恢复
  │ 9. kernel_boot_tasks(): sched_init()(IDT+PIC+PIT)，创建3任务，
  │    sched_start(): iret 进入任务0；定时器 IRQ 驱动轮转
  │
  │  每次定时器 tick：irq0_stub 保存完整寄存器帧，
  │  timer_isr() 选择下一任务，交换 ESP，popad + iret 恢复执行。
  │
  │  注意：PDE 和 PTE 都必须设 U/S 位，用户态内存访问才合法；
  │  用户态在 PIC 重映射前以 IF=0 运行。
  │
  │  Build 008 隔离：
  │  - 内核页（代码/数据/VGA/内核栈/页表）：U/S=0
  │    → 用户态任何访问触发 #PF（硬件强制边界）。
  │  - 仅用户代码/字符串/栈页为 U/S=1。
  │  - SYS_PRINT 校验 EBX 缓冲区必须在用户页内；传入 0xB8000
  │    （VGA）返回 -EFAULT (0xFFFFFFF2)，不解引用非法指针。
  │
  │  Build 009 多进程：
  │  - process_init() 建立 2 个页目录，各有自己的 PDE[0] 页表；
  │    其他 PDE 从内核复制（identity 内核映射）。
  │  - 每个进程的私有数据页（虚拟 0x40000）映射到不同物理页（'A'/'B'）。
  │  - 同一用户程序 + 同一虚拟地址，不同 CR3 → 读到不同数据。
  │
  │  Build 010 抢占式进程调度：
  │  - 每个进程有独立内核栈 + 保存的中断帧；初始帧设 EFLAGS.IF=1，
  │    让 PIT 能抢占 ring3。
  │  - 每次定时器 tick 且处于 ring3：保存当前 ESP，轮转下一进程，
  │    切换 CR3 + TSS.esp0，返回下一进程的保存帧；irq0_stub 的
  │    popad + iret 透明恢复该进程。
  │  - 关键：irq0_stub 不能重载 DS/ES（IRET 不恢复它们）。
  │  - sched_init()（PIC/PIT）必须在启动用户进程前完成。
  │  - 每个进程永久循环递增自己的私有计数器；两个计数都增长、
  │    调度次数均衡 → 真实抢占。
  │
  │  Build 011 交互式 shell：
  │  - keyboard_init()：IRQ1 门（向量33）；ISR 读 0x60 端口 scancode，
  │    把 set-1 make code 转成 ASCII，压入 64 字节环形缓冲。
  │  - irq1_stub 存键后 iret 返回，不触发重调度。
  │  - 新系统调用：SYS_GETC（非阻塞读键）、SYS_PUTC（终端感知回显）、
  │    SYS_EXEC（内核侧命令解释器）。
  │  - 进程0 = shell_program：提示符 → 读字符 → 回显 → 行缓冲 →
  │    回车调 SYS_EXEC；支持 help/ver/whoami/echo <text>。
  │  - 进程1 保持后台计数器 → shell 与抢占式多任务共存。
  │    终端输出用光标处理 \n 和 \b。
  │
  │  Build 012 文件 I/O：
  │  - 新系统调用 SYS_LS / SYS_CAT / SYS_WRITE 封装 NGFS 的 fs_* API；
  │    用户缓冲区用 syscall_valid_user_range() 校验。
  │  - shell 命令：ls（列目录）、cat <file>（读）、write <file> <text>
  │    （创建/覆盖）；write + cat 让真实数据穿过 NGFS 往返。
  │  - 关键：私有数据页虚拟地址必须在内核 .bss 之上，且不能与内核栈/
  │    用户栈重叠，否则每进程页表的重映射会别名到内核全局（kputc/kprint）
  │    → 系统调用静默失败。
  │
  │  Build 013 命名分层 + 崩溃隔离：
  │  - 命名三层集中在 src/version.h（KH_VERSION / KH_SYSNAME /
  │    KH_PRODUCT_* / KH_VENDOR_* / KH_SIGNATURE_*）；uname -s == "kuiheng"。
  │  - 引导页两版：开发版 1 行，发布版 6 行（make BANNER=release）。
  │  - syscall_valid_user_range()：4KB 硬上限、防回绕、禁止跨页；
  │    错误统一 -errno（SYS_EINVAL / SYS_EFAULT / SYS_ENOSYS）。
  │  - fd 与枚举索引在系统调用层先做范围校验，再进 fs_*。
  │  - 向量 0..31 全部接上 stub；exception_isr() 判断 CPL：
  │      CPL 3 → 杀掉进程、回收私有页、恢复下一个存活进程（内核继续跑）；
  │      CPL 0 → 保持原 panic 路径（内核 bug 不允许静默恢复）。
  │  - shell 命令 killbg 让进程1 在下一个时间片空指针崩溃，用于演示隔离。
  │
  │  Build 014 自愈重生：
  │  - process_reset(slot) 是唯一的可重入原语，重建进程的页目录/页表、
  │    私有页、内核栈和初始 ring3 帧；process_init() 只是每槽调用一次。
  │  - ring3 故障时不能立刻重置死槽位：异常返回仍站在它的内核栈上。
  │    改为标记 respawn_pending，等下一次 tick 已切到别的进程栈时再安全
  │    重置，随后该槽位重新可调度。
  │  - 状态行显示 rs=（重生次数）；killbg 现在演示"故障→隔离→重生→
  │    恢复调度"，而非永久死亡。
  │
  │  Build 015 可观测性：
  │  - syscall_dispatch() 对每次调用（含未知号）累加计数 → stats 打印审计表。
  │  - process_info(idx, out) 暴露只读快照（alive、is_current、switches、
  │    respawns、最近故障 vec/eip）→ ps 进程表。
  │  - uptime = timer_ticks / 100（PIT 100Hz）。
  │  - 新 syscall 全是内核只读，不解引用任何用户缓冲区。
  │
  │  Build 017 IPC：
  │  - 内核持有单槽邮箱（64 字节）。SYS_SEND 校验用户指针、拷入、置 valid；
  │    SYS_RECV 拷出到校验过的用户缓冲、清 valid（读一次即消费）。
  │  - `say <text>`（命令解释器）投递到槽；后台进程每个时间片轮询 SYS_RECV，
  │    收到就 SYS_PRINT —— 两个 ring3 进程通过内核协作。
  │  - 有意保持最小：无队列、无阻塞、无同步、掉电即失。
  │
  │  Build 018 用户态堆：
  │  - 堆窗口 [0xA0000, +64KB) 在每个进程页表里初始不映射；SYS_BRK(n)
  │    分配 PMM 物理页、装成 user RW PTE、reload CR3 刷 TLB；brk(0) 查询、
  │    低于堆基址拒绝。
  │  - syscall_valid_user_range() 接受堆窗口（未映射页内核访问同样 #PF，
  │    不构成越权）。
  │  - ring3 shell 演示：brk(0) → brk(+16) → 写 "HELLO" → 读回 →
  │    SYS_PRINT；mem 显示每进程 brk / 已映射页 / 已用字节。
  │
  │  Build 019 共享内存：
  │  - process_init() 只分配一个物理页，映射到每个进程页表的 0xB0000
  │    （user RW）。两个 ring3 进程用普通内存指令写不同字节 / 共享计数
  │    ——零系统调用、零拷贝（对比 Build 017 的内核拷贝邮箱）。
  │  - shm 读取该页的内核 identity 视图，打印双方标记 + 计数作为共享铁证。
  │
  │  Build 020 集成自检：
  │  - selftest 在内核里跑 7 项检查：PMM 空闲页、堆分配/写读/释放、
  │    NGFS 临时文件 CRUD、IPC 往返、brk 增长一页再缩回、共享页+2 存活进程、
  │    轮转调度计数。所有副作用都撤销。
  │  - 打印每项 [PASS]/[FAIL] + 总计；本 build 的自检在开发时就抓出过
  │    一个过严的页数断言。
  │
  │  Build 021 毫秒休眠：
  │  - SYS_SLEEP(ms) 用 PIT ch2 忙等（1..5000ms 上限）。syscall.c 里自带
  │    一份私有 PIT-ch2 助手——刻意不复用 kernel.c 的引导页延时，那段
  │    的显存 sha256 被 CI 锁定，改动会引发回归。
  │  - int 0x80 中断门清 IF，syscall 期间 IRQ0 不触发：timer_ticks 冻结、
  │    调度在休眠期间挂起（忙等的代价）。
  │  - 审计表 16→32（SYS_SLEEP=15 填满了旧表）。
  │  - 修正过时的 CI 文案"死进程不复生"→自愈。
```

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
| 初始架构 | x86（规划支持 RISC-V / ARM） |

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

## 愿景

设计哲学与路线图见 [docs/VISION.md](docs/VISION.md)。

---

*nightglean——于暗处耕耘，拾取新知。*
