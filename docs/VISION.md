# 夔衡 Kuiheng 设计愿景

nightglean 出品 · *a nightglean kernel · 长夜拾星*

> 2026，重新定义操作系统。

## 我们重新定义了什么？

**待填充。** 这是需要随着项目推进不断回答的问题。

目前的方向：
- 从最小可运行内核开始，每一步都真实可验证
- 架构上保持简洁，不重复历史包袱
- 先支持 x86，逐步扩展到 RISC-V、ARM

## 设计原则

1. **每一行代码都能跑** —— 不做空中楼阁式设计
2. **从实模式到保护模式，循序渐进** —— 打牢底层基础
3. **文档与代码同步** —— 把思考过程沉淀下来

## 里程碑路线

- [x] Build 001：引导扇区打印宣言
- [x] Build 002：切换到 32 位保护模式 + C 内核主体（CR0 PE=1 已验证）
- [x] Build 003：E820 物理内存探测 + 4KB 分页（CR0 PG=1，127MB RAM 已识别）
- [x] Build 004：物理页帧分配器（位图）+ 内核堆 kmalloc/kfree（first-fit + 块合并）
- [x] Build 005：抢占式轮转调度（IDT + PIC + PIT 100Hz + 上下文切换，3 任务并发）
- [x] Build 006：NGFS 文件系统（64KB RAM disk，超级块 + inode + 位图，完整 CRUD）
- [x] Build 007：Ring 3 用户态 + int 0x80 系统调用（GDT 用户段 + TSS + 系统调用门）
- [x] Build 008：进程隔离（U/S 分页：内核页 supervisor-only + 系统调用参数校验）
- [x] Build 009：多进程 + 独立页目录（每进程独立 CR3 地址空间，同虚拟地址不同数据）
- [x] Build 010：抢占式进程调度（PIT 抢占 ring3，保存/恢复 ESP + CR3，round-robin）
- [x] Build 011：交互式 shell（PS/2 键盘 IRQ1 + ring3 行编辑 + help/echo/ver/whoami）
- [x] Build 012：文件 I/O 系统调用（SYS_LS/CAT/WRITE + shell 的 ls/cat/write 操作 NGFS）
- [x] Build 013：系统调用参数安全 + 用户程序崩溃隔离（非法 syscall 不拖垮内核）
- [x] Build 014：进程自愈重生（可重入 process_reset + 延迟安全重生 + rs= 计数）
- [x] Build 015：系统可观测性（ps 进程表 + uptime + syscall 审计统计）
- [x] Build 016：引导页节奏（发布版 presents 后 350ms 呼吸，FAST_BOOT 跳过）
- [x] Build 017：进程间通信（单槽 IPC 邮箱 + SYS_SEND/SYS_RECV + say 命令）
- [x] Build 018：用户态堆（SYS_BRK 按需映射物理页 + ring3 bump allocator + mem 观察器）
- [x] Build 019：共享内存（同一物理页映射到所有进程 0xB0000 + 零拷贝双写 + shm 观察器）
- [x] Build 020：集成自检（selftest 逐一验证 7 个子系统、无副作用）
- [x] Build 021：毫秒休眠（SYS_SLEEP / PIT ch2 忙等 + 审计表扩容 + CI 文案诚实性修正）

## 命名分层

| 层 | 名称 | 用在哪 |
|----|------|--------|
| 厂牌 | nightglean / 长夜拾星 | GitHub org、`presents` 行、内核署名 |
| 产品 | 夔衡 / Kuiheng | 内核名、repo 名、`uname -s` |
| 内核署名 | a nightglean kernel · 长夜拾星 | 引导页署名行 |

三层各司其职，不合并、不互相替代。源码里的唯一真源是
[`src/version.h`](../src/version.h)。
