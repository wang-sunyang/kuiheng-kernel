; SPDX-License-Identifier: MIT
; ============================================================
;  夔衡 Kuiheng - UEFI 入口与长模式回退垫片（Build 13）
;
;  1) _start : PE32+ 入口，EFI ABI (rcx=image handle, rdx=system table)
;             直接调 efi_main，返回值原样交回固件。
;
;  2) kh_tramp_start .. kh_tramp_end : 一段自包含的「64 位长模式 ->
;     32 位保护模式」切换代码。C 侧在 ExitBootServices 之后把它整块
;     memcpy 到物理 0x7000 再 call —— 原因：
;       - far jump 的立即数必须是绝对地址，代码放在哪，编译期就要知道；
;       - 清掉 CR0.PG 后 CPU 用线性地址取指，代码必须位于 4GB 以下
;         且执行地址等于物理地址，固定 0x7000 最省心。
;     整块内部只用 RIP 相对寻址（lea），复制后相对偏移不变，仍然正确。
;
;  GDT / 数据都塞在这块里，因此拷贝长度 = kh_tramp_end - kh_tramp_start。
; ============================================================

bits 64
default rel

TRAMPOLINE_BASE equ 0x7000      ; 与 uefi/main.c 里的 KH_TRAMP_ADDR 一致

section .text

global _start
extern efi_main

_start:
    push rbp
    mov  rbp, rsp
    sub  rsp, 32                ; 影子空间 + 16 字节对齐
    ; rcx = ImageHandle, rdx = SystemTable
    call efi_main
    ; rax = EFI_STATUS，固件会在 ReturnStatus 里读它
    mov  rsp, rbp
    pop  rbp
    ret

; ------------------------------------------------------------
;  垫片本体：入口约定 rdi = 内核 32 位入口地址
; ------------------------------------------------------------
global kh_tramp_start
global kh_tramp_end
global kh_tramp_size

align 16
kh_tramp_start:
    cli
    mov  ebx, edi                   ; 内核入口暂存 ebx（32 位模式下仍有效）

    lea  rax, [rel tramp_gdt_desc]  ; 先把 GDT 装好（此时分页还在，需 1:1 映射）
    lgdt [rax]

    ; 关掉 CR0.PG，退出分页
    mov  rax, cr0
    and  eax, 0x7FFFFFFF
    mov  cr0, rax

    ; 立刻 far jump 到 32 位代码段 —— 这条之后 CS 缓存变成 32 位描述符
    db 0xEA                          ; jmp ptr16:32
    dd tramp_pm32 - kh_tramp_start + TRAMPOLINE_BASE
    dw 0x08

bits 32
tramp_pm32:
    ; 彻底退出 IA-32e：清 EFER.LME 与 CR4.PAE
    mov  ecx, 0xC0000080
    rdmsr
    and  eax, 0xFFFFFEFF             ; LME = 0
    wrmsr

    mov  eax, cr4
    and  eax, 0xFFFFFFDF             ; PAE = 0
    mov  cr4, eax

    ; 32 位保护模式：PE=1 从未清过，直接设扁平段
    mov  ax, 0x10
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax
    mov  esp, 0x90000                ; 与 BIOS 引导路径一致的内核栈

    mov  eax, ebx
    jmp  eax                         ; 进内核 _kernel_entry

; --- 32 位扁平 GDT（只在本垫片内使用，内核会自己重装）---
align 8
tramp_gdt:
    dq 0x0000000000000000
    dw 0xFFFF, 0x0000                ; code: limit 4GB, base 0
    db 0x00, 0x9A, 0xCF, 0x00
    dw 0xFFFF, 0x0000                ; data
    db 0x00, 0x92, 0xCF, 0x00
tramp_gdt_end:

tramp_gdt_desc:
    dw tramp_gdt_end - tramp_gdt - 1
    dd TRAMPOLINE_BASE + (tramp_gdt - kh_tramp_start)

kh_tramp_end:

kh_tramp_size:
    dd kh_tramp_end - kh_tramp_start
