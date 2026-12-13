/* ============================================================
 *  夔衡 Kuiheng - PS/2 keyboard driver
 *  Build 011: Interactive user-mode shell
 *
 *  IRQ1 fires on each key event.  We read the raw scancode from
 *  port 0x60, translate make-codes to ASCII using scancode set 1,
 *  and push them into a ring buffer consumed by the shell via
 *  the SYS_GETC system call.
 * ============================================================ */
#include "keyboard.h"
#include "sched.h"          /* idt_set_gate */

static inline unsigned char inb(unsigned short port)
{
    unsigned char r;
    __asm__ volatile ("inb %1, %0" : "=a"(r) : "d"(port));
    return r;
}

extern void irq1_stub(void);

/* Diagnostics */
volatile unsigned char kb_last_scancode = 0;
volatile char kb_last_ascii = 0;

/* --- ring buffer --- */
static char kb_buffer[KB_BUFFER_SIZE];
static unsigned int kb_head = 0;
static unsigned int kb_tail = 0;

/* VERIFY-ONLY (not part of the boot-crash fix): 原来的映射是
 * "linear a..z over 0x1E..0x2C"，跟 PS/2 scancode set 1 完全不符 ——
 * 真实 set 1 的字母分成三段（q..p = 0x10..0x19, a..l = 0x1E..0x26,
 * z..m = 0x2C..0x32）。结果：按 s 得到 'b'、按 z 得到 'o'，
 * 而 q w e r t y u i o p / n m 等键直接返回 0 被丢掉 ——
 * 真机上除了 a s d f g h j k l 之外几乎打不出字。 */
static const char set1_map[128] = {
    /* 0x00 */ 0, 0x1B, '1', '2', '3', '4', '5', '6',
    /* 0x08 */ '7', '8', '9', '0', '-', '=', '\b', '\t',
    /* 0x10 */ 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i',
    /* 0x18 */ 'o', 'p', '[', ']', '\n', 0, 'a', 's',
    /* 0x20 */ 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';',
    /* 0x28 */ '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
    /* 0x30 */ 'b', 'n', 'm', ',', '.', '/', 0, '*',
    /* 0x38 */ 0, ' '
};

static char scancode_to_ascii(unsigned char sc)
{
    if (sc >= 128) return 0;
    return set1_map[sc];
}

void keyboard_isr(void)
{
    unsigned char sc = inb(0x60);
    kb_last_scancode = sc;

    /* bit 7 set => break code (key release); ignore. */
    if (sc & 0x80) return;

    char c = scancode_to_ascii(sc);
    kb_last_ascii = c;
    if (!c) return;

    unsigned int next = (kb_head + 1) % KB_BUFFER_SIZE;
    if (next == kb_tail) return;     /* buffer full, drop */
    kb_buffer[kb_head] = c;
    kb_head = next;
}

char keyboard_getc(void)
{
    if (kb_head == kb_tail) return 0;
    char c = kb_buffer[kb_tail];
    kb_tail = (kb_tail + 1) % KB_BUFFER_SIZE;
    return c;
}

void keyboard_inject(const char *s)
{
    while (*s) {
        unsigned int next = (kb_head + 1) % KB_BUFFER_SIZE;
        if (next == kb_tail) break;
        kb_buffer[kb_head] = *s++;
        kb_head = next;
    }
}

void keyboard_init(void)
{
    /* IRQ1 -> vector 33 (PIC base 32 + 1). */
    idt_set_gate(33, (unsigned int)(unsigned long)irq1_stub, 0x08, 0x8E);

    /* Drain any stale data in the controller. */
    while (inb(0x64) & 0x01) (void)inb(0x60);
}
