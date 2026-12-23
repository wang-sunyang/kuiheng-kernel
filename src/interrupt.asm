; SPDX-License-Identifier: MIT
; ============================================================
;  夔衡 Kuiheng - Interrupt & Task Switch routines
;  Build 005: Preemptive Multitasking
;
;  Design: the timer IRQ saves a full register frame on the
;  CURRENT task's kernel stack.  The C scheduler returns the
;  NEXT task's saved ESP.  Switching is then just `mov esp, eax`
;  followed by `popad` + `iret`, which resumes the new task
;  exactly where it was interrupted.
; ============================================================

bits 32
section .text

; ------------------------------------------------------------
;  void idt_flush(struct idt_ptr *p);
; ------------------------------------------------------------
global idt_flush
idt_flush:
    mov eax, [esp + 4]
    lidt [eax]
    ret

; ------------------------------------------------------------
;  void gdt_flush(struct gdtr *p);
; ------------------------------------------------------------
global gdt_flush
gdt_flush:
    mov eax, [esp + 4]
    lgdt [eax]
    ret

; ------------------------------------------------------------
;  IRQ0 (PIT timer) handler.
;
;  Stack layout on entry (CPU pushed EIP/CS/EFLAGS, then we pushad):
;    [esp+0 .. esp+28]  pushad frame: EDI ESI EBP ESP EBX EDX ECX EAX
;    [esp+32]           EIP   (cpu)
;    [esp+36]           CS
;    [esp+40]           EFLAGS
;
;  We pass the current ESP (pointing at the pushad frame) to the C
;  scheduler.  It returns the ESP of the next task to run (or 0 to
;  keep the current one).  Switching ESP + popad + iret resumes the
;  chosen task transparently.
; ------------------------------------------------------------
extern timer_isr

global irq0_stub
irq0_stub:
    pushad                          ; save EAX ECX EDX EBX ESP EBP ESI EDI

    ; NOTE: do NOT reload DS/ES here.  When preempting ring 3, IRET restores
    ; CS/SS but NOT DS/ES, so clobbering them to 0x10 would corrupt the user
    ; process's data segments on return.  Flat model means the incoming DS/ES
    ; are fine for the kernel C code too.

    ; Send EOI to master PIC BEFORE the call.  Doing it after would
    ; clobber AL (and thus EAX) which carries timer_isr's return value!
    mov al, 0x20
    out 0x20, al

    push esp                        ; arg: pointer to this task's register frame
    call timer_isr                  ; eax = next task's ESP (0 = no switch)
    add esp, 4                      ; drop argument

    test eax, eax
    jz .no_switch
    mov esp, eax                    ; switch to next task's stack
.no_switch:
    popad                           ; restore EDI..EAX (in pop order)
    iret                            ; restore EIP/CS/EFLAGS -> resume task

; ------------------------------------------------------------
;  void start_first_task(unsigned int task_esp);
;  Bootstrap the very first task: load its prepared stack frame
;  and `popad`+`iret` into its entry point.
; ------------------------------------------------------------
global start_first_task
start_first_task:
    mov eax, [esp + 4]              ; task_esp
    mov esp, eax
    popad
    iret

; ------------------------------------------------------------
;  IRQ1 (PS/2 keyboard) handler.
;  Unlike IRQ0 this does NOT reschedule: it only enqueues the key
;  and returns to whatever process was interrupted.
;  DO NOT reload DS/ES (IRET won't restore them for ring3).
; ------------------------------------------------------------
extern keyboard_isr

global irq1_stub
irq1_stub:
    pushad
    push eax                        ; keep 16-byte-ish alignment
    call keyboard_isr
    pop eax
    ; EOI to master PIC
    mov al, 0x20
    out 0x20, al
    popad
    iret

; ------------------------------------------------------------
;  Generic exception stub (halts) for unused IDT entries
; ------------------------------------------------------------
global exception_stub
exception_stub:
    hlt
    iret

; ============================================================
;  Build 013: CPU exception stubs (#DE #DB #BP #OF #BR #UD #NM
;  #DF #TS #NP #SS #GP #PF #MF #AC #CP).
;
;  Ring 3 faults must NOT kill the kernel: exc_common hands the
;  full frame to exception_isr() (C, in process.c), which kills
;  the offending process and resumes the next live one.
;  Ring 0 faults keep the original panic path (exception_isr
;  halts after printing), so genuine kernel bugs stay visible.
; ============================================================
extern exception_isr

%macro EXC_NOERR 1
global exc_stub_%1
exc_stub_%1:
    push dword 0                    ; fake error code
    push dword %1                   ; vector
    jmp exc_common
%endmacro

%macro EXC_ERR 1
global exc_stub_%1
exc_stub_%1:
    push dword %1                   ; vector (CPU already pushed err)
    jmp exc_common
%endmacro

; --- vectors 0..31 (error-code-pushing ones flagged) ---
EXC_NOERR 0                         ; #DE
EXC_NOERR 1                         ; #DB
EXC_NOERR 2                         ; NMI
EXC_NOERR 3                         ; #BP
EXC_NOERR 4                         ; #OF
EXC_NOERR 5                         ; #BR
EXC_NOERR 6                         ; #UD
EXC_NOERR 7                         ; #NM
EXC_ERR   8                         ; #DF
EXC_NOERR 9                         ; coprocessor
EXC_ERR   10                        ; #TS
EXC_ERR   11                        ; #NP
EXC_ERR   12                        ; #SS
EXC_ERR   13                        ; #GP
EXC_ERR   14                        ; #PF
EXC_NOERR 15
EXC_ERR   16                        ; #MF
EXC_ERR   17                        ; #AC
EXC_NOERR 18
EXC_NOERR 19
EXC_NOERR 20
EXC_ERR   21                        ; #CP
EXC_NOERR 22
EXC_NOERR 23
EXC_NOERR 24
EXC_NOERR 25
EXC_NOERR 26
EXC_NOERR 27
EXC_NOERR 28
EXC_NOERR 29
EXC_NOERR 30
EXC_NOERR 31

; Stack on entry to exc_common (low -> high):
;   [esp+ 0] vector
;   [esp+ 4] error code
;   [esp+ 8] EIP
;   [esp+12] CS
;   [esp+16] EFLAGS
;   [esp+20] user ESP   (only when the fault came from ring 3)
;   [esp+24] user SS    (only when the fault came from ring 3)
exc_common:
    pushad
    ; after pushad, the frame above sits at esp+32
    push esp                        ; arg: pointer to the pushad frame
    call exception_isr
    add esp, 4                      ; drop argument
    ; exception_isr never returns 0: it either resumes another
    ; process (its saved ESP) or halts the machine.
    mov esp, eax
    popad
    add esp, 8                      ; drop vector + error code
    iret

section .data
global exc_stub_table
exc_stub_table:
%assign v 0
%rep 32
    dd exc_stub_ %+ v
%assign v v+1
%endrep
section .text
