; SPDX-License-Identifier: MIT
; ============================================================
;  夔衡 Kuiheng - Stage 1 Bootloader
;  Build 002: Real Mode -> 32-bit Protected Mode
;
;  BIOS loads this 512-byte sector to 0x7C00 and jumps here.
;  Our job:
;    1. Load the 32-bit kernel from disk into memory
;    2. Set up the GDT (Global Descriptor Table)
;    3. Enable the A20 address line
;    4. Set CR0.PE to enter Protected Mode
;    5. Far-jump into 32-bit kernel code
; ============================================================

org 0x7C00
bits 16

KERNEL_SECTOR   equ 2           ; kernel starts at disk sector 2 (CHS)
KERNEL_LOAD_SEG equ 0x1000      ; load to 0x1000:0000 = physical 0x10000
KERNEL_SECTORS  equ 128        ; 64 KB 上限（GOP 控制台占空间）
                            ; 0007: 引导页字模使内核从 20554 B 增至 24650 B，-> 49 扇区。
                            ; 0011: 64 位 bounce 计数器让 .text 越过 0x16000，
                            ;       .userdata 的 ALIGN(4096) 因此整体后移一页，
                            ;       kernel.bin 24650 -> 28746 B（其中约 4 KB 是
                            ;       页对齐填充），49 扇区装不下 -> 57 扇区。
                            ; 新增 GOP 帧缓冲控制台（fbcon.c + 自带
                            ;      8x16 点阵），release 内核 32842 B，
                            ;      57 扇区已装不下 -> 一次给到 128 扇区
                            ;      （64 KB）。镜像 66048 B = 1 扇区引导 +
                            ;      128 扇区内核。加载到 0x10000..0x1FFFF，
                            ;      远离 VGA 0xB8000 与内核栈 0x90000。
                            ;      读取改走 int 13h AH=42h (LBA)，老 BIOS
                            ;      回退到按磁道分段的 CHS 读。

start:
    ; --- 初始化段寄存器和栈 ---
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    ; --- 保存 BIOS 传入的启动设备号 ---
    ; BIOS 跳转到这里时，DL 里是真实的启动磁盘号
    ; 不能硬编码 0x80，因为可能是软盘 (0x00) 或其他设备
    mov [boot_drive], dl

    ; --- 清屏 ---
    mov ah, 0x06
    mov al, 0x00
    mov bh, 0x07
    mov cx, 0x0000
    mov dx, 0x184F
    int 0x10

    ; --- 打印加载提示 ---
    mov si, msg_loading
    call print_string

    ; --- 把内核读到 0x10000 ---
    ; 128 扇区 = 64 KB 已经跨磁道，单次 CHS 读不保证成功，所以：
    ;   1) 先探测 BIOS 扩展磁盘读（AH=41h，BX=0x55AA）
    ;   2) 支持则用 AH=42h + DAP 一次读 64 KB（LBA 1 起）
    ;   3) 否则回退：按 63 扇区/磁道分三段 CHS 读
    mov ax, KERNEL_LOAD_SEG
    mov es, ax
    xor bx, bx                      ; ES:BX = 0x1000:0000

    mov ah, 0x41                    ; 扩展读探测
    mov bx, 0x55AA
    mov dl, [boot_drive]
    int 0x13
    jc .chs_read
    cmp bx, 0xAA55                  ; 返回签名不符即视为不支持
    jne .chs_read

    mov si, dap                     ; DS:SI -> 磁盘地址包
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jnc .read_ok

.chs_read:
    ; 段 1：柱面 0 / 磁头 0 / 扇区 2..63 （62 扇区）-> 0x1000:0000
    mov ax, KERNEL_LOAD_SEG
    mov es, ax
    xor bx, bx
    mov ah, 0x02
    mov al, 62
    mov ch, 0x00
    mov cl, KERNEL_SECTOR
    mov dh, 0x00
    mov dl, [boot_drive]
    int 0x13
    jc .disk_error

    ; 段 2：柱面 0 / 磁头 1 / 扇区 1..63 （63 扇区）-> 0x17C0:0000
    mov ax, KERNEL_LOAD_SEG + 0x7C0
    mov es, ax
    xor bx, bx
    mov ah, 0x02
    mov al, 63
    mov ch, 0x00
    mov cl, 0x01
    mov dh, 0x01
    mov dl, [boot_drive]
    int 0x13
    jc .disk_error

    ; 段 3：柱面 0 / 磁头 2 / 扇区 1..3 （3 扇区）-> 0x1FA0:0000
    mov ax, KERNEL_LOAD_SEG + 0xFA0
    mov es, ax
    xor bx, bx
    mov ah, 0x02
    mov al, 3
    mov ch, 0x00
    mov cl, 0x01
    mov dh, 0x02
    mov dl, [boot_drive]
    int 0x13
    jc .disk_error

.read_ok:
    mov si, msg_ok
    call print_string

    ; --- E820 物理内存探测 ---
    ; INT 15h, EAX=E820：查询系统的物理内存布局
    ; 返回每条 20 字节的 address range descriptor，存到 0x8000 起
    ; EBX = continuation value（0 表示第一次 / 结束）
    ; 条目数量存到 0x8F00（word），供 C 内核读取
    mov ax, 0x0000
    mov es, ax                      ; ES = 0，ES:DI 指向 buffer
    mov di, 0x8000                  ; buffer 物理地址 0x8000
    xor ebx, ebx                    ; EBX = 0，第一次调用
    xor bp, bp                      ; BP = 条目计数

.e820_loop:
    mov eax, 0x0000E820             ; E820 调用号
    mov edx, 0x534D4150             ; 'SMAP' 签名
    mov ecx, 20                     ; buffer 大小 = 20 字节
    int 0x15
    jc .e820_done                   ; CF=1：出错或不支持
    cmp eax, 0x534D4150             ; 确认返回签名
    jne .e820_done
    test ecx, ecx                   ; 返回 0 字节则结束
    jz .e820_done

    inc bp                          ; 条目数 +1
    add di, 20                      ; 下一个条目位置

    test ebx, ebx                   ; EBX=0 表示最后一条
    jnz .e820_loop

.e820_done:
    mov [0x8F00], bp                ; 保存条目数到 0x8F00

    ; --- 进入保护模式前的准备 ---
    cli                             ; 关中断（IDT 还没设置）

    lgdt [gdt_descriptor]           ; 加载 GDT

    ; --- 打开 A20 地址线 ---
    ; 不打开的话，超过 1MB 的内存会回绕到 0
    in al, 0x92
    or al, 0x02
    out 0x92, al

    ; --- 设置 CR0 的 PE（Protection Enable）位 ---
    mov eax, cr0
    or eax, 0x01
    mov cr0, eax

    ; --- 远跳转到 32 位代码段 ---
    ; GDT 代码段选择子 = 0x08，目标偏移 = 0x10000（内核加载地址）
    jmp dword 0x08:0x10000

.disk_error:
    mov si, msg_disk_error
    call print_string
    hlt
    jmp .disk_error

; ------------------------------------------------------------
;  打印以 0 结尾的字符串 (BIOS int 10h, AH=0x0E)
; ------------------------------------------------------------
print_string:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp print_string
.done:
    ret

; ------------------------------------------------------------
;  GDT (Global Descriptor Table)
;  3 个描述符 (each 8 bytes):
;    0x00 - null descriptor
;    0x08 - code  (executable, readable, ring0, 32-bit)
;    0x10 - data  (writable, ring0, 32-bit)
;  base=0, limit=4GB (0xFFFFF with 4K granularity)
; ------------------------------------------------------------
gdt_start:
    dq 0x0000000000000000           ; null descriptor

    ; code descriptor
    dw 0xFFFF               ; limit low 16 bits
    dw 0x0000               ; base low 16 bits
    db 0x00                 ; base middle 8 bits
    db 0x9A                 ; access: P=1 DPL=00 S=1 type=1010 (code, readable)
    db 0xCF                 ; flags: GR=1(4K) SZ=1(32bit) limit high=0xF
    db 0x00                 ; base high 8 bits

    ; data descriptor
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 0x92                 ; access: P=1 DPL=00 S=1 type=0010 (data, writable)
    db 0xCF
    db 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1      ; GDT size - 1
    dd gdt_start                    ; GDT linear address

; --- 数据区 ---
boot_drive     db 0x00             ; BIOS 传入的启动驱动号

; 磁盘地址包（Disk Address Packet），AH=42h 用
align 4
dap:
    db 0x10, 0x00                  ; 包长 16 字节 / 保留
    dw KERNEL_SECTORS              ; 传输扇区数
    dw 0x0000                      ; 目标偏移
    dw KERNEL_LOAD_SEG             ; 目标段
    dq 1                           ; 起始 LBA（引导扇区是 LBA 0）

msg_loading    db "Loading Kuiheng kernel...", 0
msg_ok         db " OK", 13, 10, 0
msg_disk_error db "DISK READ FAILED!", 0

; --- 填充引导签名 ---
times 510-($-$$) db 0
dw 0xAA55
