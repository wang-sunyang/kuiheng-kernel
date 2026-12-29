# 夔衡 Kuiheng 设计愿景

nightglean 出品 · *a nightglean kernel · 长夜拾星*

> 2026，重新定义操作系统。

## 我们重新定义了什么？

本节的现有内容是**依据仓库内已发生的事实整理的当前口径**，不是愿景许诺。产品定位的最终表述由维护者决定；
如需改写，走 G0 文档 PR 并说明依据。

**已经做到的（有 QEMU 环境下的实测证据）：**

1. **每一步都能跑，且每一步都可验证。** 从引导扇区打印一行字，到 ring 3 用户态、IPC、共享内存，
   22 个 Build 全部有可执行的验收记录（见 [`BUILD_LOG.md`](../BUILD_LOG.md)），没有"先设计后实现"的悬空架构。
2. **边界先于功能。** 先立 U/S 分页与系统调用入参校验，再谈多进程与抢占；先有崩溃隔离与自愈，再扩 IPC 与共享内存。
3. **文档与代码同源。** 命名以 `src/version.h` 为唯一真源，Build 契约只在 `BUILD_LOG.md`，
   改动分级以 `docs/engineering/change-policy.md` 为准，机器可校验的部分交给门禁而不是靠人记。

**刻意没做的（以及为什么）：**

- **不宣称 microkernel。** 公共措辞规则明确冻结该提法。当前是单体式内核 + 用户态边界，不是微内核。
- **不在 QEMU 之外宣称可启动。** 真机验证至今未执行（TD-1），任何"能启动"的结论都带 QEMU 限定。
- **不追求功能广度。** 没有块设备、网络、图形栈；NGFS 是 RAM disk，掉电即失。

**方向（是方向，不是排期）：**

- 先补齐"能上真机"这一阶段（签名、真机验证、可复现构建），见
  [`docs/ARCHITECTURE-STAGES.md`](ARCHITECTURE-STAGES.md) 的 S12。
- 架构上保持简洁，不重复历史包袱。
- **x86 是当前唯一实现平台。** RISC-V / ARM 只是方向表述，仓库内**没有任何实现、阶段计划或 ADR**，
  不得被理解为已规划或进行中的工作。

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
- [x] Build 022：地址空间隔离切片（`iso` 打印两进程 CR3 / PDE0 表 / 私有页物理帧 + 可复原跨空间写，`selftest` 扩到 8 项，不改 ABI 与内存布局，ADR-0003）——**注意：这是切片验证，不是完整隔离模型**
- [x] Build 023：进程生命周期闭环（显式 `PS_EMPTY`/`PS_ALIVE`/`PS_EXITED`、`exitbg`、`ps` 三态与 `lifecycle` 汇总，`selftest` 9 项，ADR-0004）
- [x] Build 024：进程槽位复用（`process_spawn()` + `spawnbg` 重建 `PS_EMPTY` 槽，闭合 `PS_ALIVE → PS_EXITED → PS_EMPTY → PS_ALIVE`）

## 命名分层

| 层 | 名称 | 用在哪 |
|----|------|--------|
| 厂牌 | nightglean / 长夜拾星 | GitHub org、`presents` 行、内核署名 |
| 产品 | 夔衡 / Kuiheng | 内核名、repo 名、`uname -s` |
| 内核署名 | a nightglean kernel · 长夜拾星 | 引导页署名行 |

三层各司其职，不合并、不互相替代。源码里的唯一真源是
[`src/version.h`](../src/version.h)。

## 路线读哪份

本文件的里程碑是**已经发生的事**；架构阶段划分、阶段出口判据、下一步该做什么、哪些能力明确不做，
见 [`docs/ARCHITECTURE-STAGES.md`](ARCHITECTURE-STAGES.md)。已知缺陷与未验证项见
[`docs/tech-debt.md`](tech-debt.md)。
