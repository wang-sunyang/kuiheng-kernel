> 本文件内容从 [README.zh-CN.md](../README.zh-CN.md) 的 `## 架构` 一节原样迁出（含完整 ASCII 引导图与逐 Build 备注），
> 正文逐字未删，只调整了标题层级并补充本说明。
> 相关：[docs/BUILD-VERIFICATION.zh-CN.md](BUILD-VERIFICATION.zh-CN.md)（产物体积与验收证据）、[docs/UEFI-BOOT.md](UEFI-BOOT.md)（UEFI 路径细节）、
> [docs/architecture-boundaries.md](architecture-boundaries.md)（内核/用户态边界）、[BUILD_LOG.md](../BUILD_LOG.md)（Build 契约）。
> 回到：[README.zh-CN.md](../README.zh-CN.md)

---

# 架构 — 引导链、内核启动顺序与 Build 008–021 演进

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
