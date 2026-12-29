; SPDX-License-Identifier: MIT
; ============================================================
;  夔衡 Kuiheng - System call assembly layer
;  Build 007: Ring 3 user mode
; ============================================================

bits 32
section .text

extern syscall_dispatch
extern process_exit_current     ; C: Build 023 进程退出（返回下一个进程的 ESP）
extern kernel_resume_after_user ; C: dispatch next process / start multitasking
global switch_to_user
global syscall_stub
global user_program

; ------------------------------------------------------------
;  void switch_to_user(unsigned int user_eip, unsigned int user_esp,
;                      unsigned int user_eflags);
;  Uses IRET to drop from ring 0 into ring 3 by crafting a stack frame.
;  args: [ebp+8]=user_eip, [ebp+12]=user_esp, [ebp+16]=user_eflags
;
;  安全修复 Y3：EFLAGS 不再写死 0x002（IF=0）。IF 的取值由 C 侧决定：
;  调用方只有在 PIC 重映射完成、process_mode 已启用（定时器能正确落到
;  irq0_stub）时才传 IF=1，否则仍传 IF=0。这样 ring3 的抢占语义与
;  process.c build_initial_frame() 建的第一帧（EFLAGS=0x202）保持一致，
;  而不是两条路径各说一套。
; ------------------------------------------------------------
switch_to_user:
    push ebp
    mov ebp, esp
    mov eax, [ebp + 8]              ; user_eip
    mov ecx, [ebp + 12]             ; user_esp
    mov edx, [ebp + 16]             ; user_eflags

    sub esp, 20                     ; build IRET frame (5 dwords)
    mov [esp + 0],  eax             ; EIP    = user entry
    mov dword [esp + 4],  0x1B      ; CS     = user code (RPL 3)
    mov [esp + 8],  edx             ; EFLAGS = 调用方给定（IF 由它负责）
    mov [esp + 12], ecx             ; ESP    = user stack
    mov dword [esp + 16], 0x23      ; SS     = user data (RPL 3)
    iret                            ; -> ring 3 (never returns here normally)

; ------------------------------------------------------------
;  int 0x80 syscall handler (entered from ring 3).
;  CPU already switched to kernel stack via TSS.esp0 and pushed:
;    [esp+0] user EIP, [esp+4] user CS, [esp+8] EFLAGS,
;    [esp+12] user ESP, [esp+16] user SS
; ------------------------------------------------------------
syscall_stub:
    pushad
    mov ebp, esp                    ; ebp -> pushad frame (points at EDI!)
    ; pushad pushes in order EAX,ECX,EDX,EBX,ESP,EBP,ESI,EDI,
    ; so after pushad the stack (low->high) is:
    ;   [ebp+0]=EDI [ebp+4]=ESI [ebp+8]=EBP [ebp+12]=ESP(dummy)
    ;   [ebp+16]=EBX [ebp+20]=EDX [ebp+24]=ECX [ebp+28]=EAX
    ;   [ebp+32]=user EIP [ebp+36]=user CS [ebp+40]=EFLAGS ...
    mov esi, [ebp + 28]             ; esi = syscall number = EAX

    cmp esi, 2                      ; SYS_EXIT ?
    je .do_exit

    ; cdecl: dispatch(num, a, b, c) — push right to left
    push dword [ebp + 20]           ; c = EDX
    push dword [ebp + 24]           ; b = ECX
    push dword [ebp + 16]           ; a = EBX
    push dword [ebp + 28]           ; num = EAX
    call syscall_dispatch
    add esp, 16
    mov [ebp + 28], eax             ; return value -> user EAX after popad

    ; --- normal return to ring 3 ---
    popad
    iret                            ; back to ring 3

.do_exit:
    ; Build 023: 退出不再丢掉上下文跳回内核，而是走进程生命周期闭环。
    ; 这里仍站在「退出者自己的内核栈」上，所以 C 侧只做三件事：
    ; 置 PS_EXITED、记退出码、把回收挂到 reclaim_pending；然后挑下一个
    ; PS_ALIVE 进程，把它的 saved_esp 交回来。
    ;
    ; 为什么必须在汇编里拦：SYS_EXIT 的语义是「不返回」，而 syscall_stub
    ; 的通用收尾是 popad + iret 回到原进程 —— 那就成了「退出了还在跑」。
    ; 这也是 syscall.c 里 case SYS_EXIT 永远不可达的原因（D1）。
    ;
    ; 传入退出码：pushad 之后 [ebp+16] 就是 EBX，即 SYS_EXIT 的 code。
    push dword [ebp + 16]           ; code = EBX
    call process_exit_current
    add esp, 4
    test eax, eax
    jz .exit_no_successor

    ; EAX = 下一个进程的 saved_esp。帧形状与 irq0_stub 保存的完全一致
    ; （[pushad 32B][EIP][CS][EFLAGS][userESP][userSS]），所以直接
    ; popad + iret 就能接管它 —— 绝不能走 exc_common 的 add esp,8 那套。
    mov esp, eax
    popad
    iret

.exit_no_successor:
    ; 没有任何可跑的进程：回落到内核（与 Build 009 起的旧行为一致）。
    ; 此时 CR3 可能仍是退出者的 PD，C 侧 process_reclaim_pending() 会
    ; 因为 reclaim_pending == current_proc 而跳过回收，不会自拆地板。
    mov esp, 0x90000                          ; clean kernel stack top
    jmp kernel_resume_after_user

; ------------------------------------------------------------
;  user_program - the actual ring 3 demo, written in assembly.
;  It only asks the kernel for services via int 0x80.
; ------------------------------------------------------------
; ------------------------------------------------------------
;  shell_program - interactive ring-3 shell (Build 011, process 0).
;  Reads keys via SYS_GETC, echoes via SYS_PUTC, buffers a line,
;  and calls SYS_EXEC on Enter.  Never exits; timer preempts it.
; ------------------------------------------------------------
; ------------------------------------------------------------
;  安全修复 S1：以下两段代码是 ring3 实际执行的用户代码，单独放进
;  .usertext 段（linker.ld 用 kh_user_text_start/kh_user_text_end 界定，
;  页表授予 U/S=1 且只读）。切换段之后，此文件里后续的 syscall_stub /
;  switch_to_user 等内核路径仍留在 .text（上面 section .text）。
; ------------------------------------------------------------
section .usertext

global shell_program
shell_program:
    ; --- Build 019: claim the shared page as the shell's slot ---
    ; Every process maps PHYSICALLY THE SAME page at virtual 0xB0000.
    mov byte [0xB0000], 'S'         ; shell marker -> shared page byte 0

    ; --- Build 018: user-space bump allocator demo ---
    ; SYS_BRK(0) queries the current program break (= heap base).
    mov eax, 14                     ; SYS_BRK
    xor ebx, ebx                    ; 0 => query
    int 0x80
    mov esi, eax                    ; esi = heap base (old brk)

    ; Grow the heap by 16 bytes: SYS_BRK(old+16).
    add eax, 16
    mov ebx, eax
    mov eax, 14
    int 0x80
    test eax, eax
    jz .malloc_fail                 ; brk failed -> skip demo

    ; malloc returned memory at [esi]. Write "HELLO\0" into the heap.
    mov byte [esi + 0], 'H'
    mov byte [esi + 1], 'E'
    mov byte [esi + 2], 'L'
    mov byte [esi + 3], 'L'
    mov byte [esi + 4], 'O'
    mov byte [esi + 5], 0
    ; Read back byte 0 and verify (proves heap is genuinely RW for ring3).
    cmp byte [esi], 'H'
    jne .malloc_fail

    ; Print "malloc test: " + the 5 bytes read from the heap.
    mov eax, 0
    mov ebx, malloc_msg
    mov ecx, malloc_msg_len
    int 0x80
    mov eax, 0
    mov ebx, esi
    mov ecx, 5
    int 0x80
    ; newline so the shell prompt starts on its own line
    mov eax, 4                      ; SYS_PUTC '\n'
    mov ebx, 10
    int 0x80
    jmp .malloc_done

.malloc_fail:
    mov eax, 0
    mov ebx, malloc_fail_msg
    mov ecx, malloc_fail_len
    int 0x80
    mov eax, 4                      ; SYS_PUTC '\n'
    mov ebx, 10
    int 0x80

.malloc_done:
    ; Print initial prompt "kuiheng> "
    mov eax, 0                      ; SYS_PRINT
    mov ebx, prompt
    mov ecx, prompt_len
    int 0x80
    xor edx, edx                    ; edx = line length

.shell_loop:
    mov eax, 3                      ; SYS_GETC
    int 0x80
    test al, al
    jz .shell_loop                  ; no key -> keep polling

    cmp al, 0x0A                    ; Enter?
    je .execute

    cmp al, 0x08                    ; Backspace?
    je .backspace

    ; Normal printable char: append to buffer + echo
    cmp edx, 63
    jae .shell_loop                 ; buffer full
    mov bl, al                      ; SAVE char before clobbering EAX
    mov [cmdline + edx], al
    inc edx
    mov eax, 4                      ; SYS_PUTC
    ; ebx low byte already holds the char (high bytes: set to 0)
    and ebx, 0xFF
    int 0x80
    jmp .shell_loop

.backspace:
    test edx, edx
    jz .shell_loop
    dec edx
    mov eax, 4                      ; SYS_PUTC '\b'
    mov ebx, 8
    int 0x80
    jmp .shell_loop

.execute:
    ; Echo newline first
    mov eax, 4
    mov ebx, 10
    int 0x80
    ; SYS_EXEC(cmdline, edx)
    mov eax, 5
    mov ebx, cmdline
    mov ecx, edx
    int 0x80
    ; Reset line + print prompt
    xor edx, edx
    mov eax, 0                      ; SYS_PRINT
    mov ebx, prompt
    mov ecx, prompt_len
    int 0x80
    jmp .shell_loop

; ------------------------------------------------------------
;  user_program - ring-3 background task (Build 010, process 1).
;  Increments its private-page counter forever; proves preemption.
; ------------------------------------------------------------
user_program:
.loop:
    ; --- Build 019: write MY marker + bump the SHARED counter ---
    ; 0xB0000 maps to the SAME physical page the shell writes 'S' into.
    mov byte [0xB0001], 'B'         ; background marker -> shared byte 1
    add dword [0xB0004], 1          ; shared counter -> shared bytes 4..7

    ; 64 位私有计数器：低 32 位 0x60004，高 32 位 0x60008。
    ; 原来是 inc byte [0x60001]，256 次自增就回绕，屏上会跳回 0；
    ; 32 位也不够（实测约 42 秒一圈），所以按 64 位累加。
    add dword [0x60004], 1
    adc dword [0x60008], 0

    ; Build 017: poll the IPC mailbox.  SYS_RECV(buf, max) -> EAX = byte count.
    ; On a message, SYS_PRINT it (the shell sees the background process talk).
    mov eax, 13                     ; SYS_RECV
    mov ebx, ipc_buf                ; user buffer (.userdata, U/S=1 RW)
    mov ecx, 64                     ; maxlen
    int 0x80
    test eax, eax
    jz .loop                        ; no message -> keep counting

    mov ecx, eax                    ; ECX = received length
    ; Prefix a newline so the background process's reply occupies its own
    ; line instead of trailing the shell's prompt.
    push ecx
    mov eax, 4                      ; SYS_PUTC '\n'
    mov ebx, 10
    int 0x80
    pop ecx
    mov eax, 0                      ; SYS_PRINT
    mov ebx, ipc_buf
    int 0x80
    jmp .loop

; --- Build 013 boot fix: 单独 .userdata 段 ---
; 这一段的页由 process.c / syscall.c 按链接器符号 kh_user_data_start/end
; 标记为 U/S=1 RW，所以位置随内核增长而漂移也不会失效。
; 不能放 .bss（内核 .bss 是 supervisor-only）也不能放 .rodata（不是页对齐，
; 会不会被算进用户页全靠运气 —— 本次上机就是栽在这上面）。
section .userdata
align 16
prompt:      db "kuiheng> ", 0          ; 产品名（不是厂牌）
prompt_len:  equ 9                      ; sizeof("kuiheng> ")-1
cmdline:     times 64 db 0
; Build 017: IPC receive buffer — must be in .userdata (U/S=1 RW), not .bss.
ipc_buf:     times 65 db 0
; Build 018: malloc demo strings.
malloc_msg:      db "malloc test: ", 0
malloc_msg_len:  equ 13
malloc_fail_msg: db "malloc FAILED", 0
malloc_fail_len: equ 13
