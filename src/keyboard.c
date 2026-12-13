/* ============================================================
 *  nightglean kernel - PS/2 keyboard driver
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

/* Scancode set 1 -> lowercase ASCII (unshifted). */
static char scancode_to_ascii(unsigned char sc)
{
    if (sc >= 0x02 && sc <= 0x0A) return '1' + (sc - 0x02); /* 0x02='1'..0x0A='9' */
    if (sc == 0x0B) return '0';                              /* 0x0B='0' */
    if (sc >= 0x1E && sc <= 0x2C) {
        static const char letters[] = "abcdefghijklmnopqrstuvwxyz";
        return letters[sc - 0x1E];
    }
    if (sc == 0x39) return ' ';      /* space */
    if (sc == 0x1C) return '\n';     /* enter */
    if (sc == 0x0E) return '\b';     /* backspace */
    if (sc == 0x2D) return '-';
    if (sc == 0x27) return ';';
    if (sc == 0x35) return '/';
    return 0;                        /* unsupported key */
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
