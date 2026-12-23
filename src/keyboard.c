/* SPDX-License-Identifier: MIT */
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

/* --- R5: shift / caps lock 层 ----------------------------------
 * 上面那张 set1_map 只有"未按 shift"的一层，而 0x2A（左 Shift）、
 * 0x36（右 Shift）、0x3A（CapsLock）在表里都是 0 —— 于是按住 shift
 * 打出来的还是小写，大写和 !@#$ 这些符号一个都打不出来。
 * 这里补三件事：shift 按下/抬起的跟踪、caps lock 的翻转、以及第二层
 * 映射表。字母按 (shift XOR caps) 取大小写，其余键只看 shift。
 * 不碰扫描码与 ASCII 的其余对应关系，也不动 IRQ/缓冲区逻辑。 */
static const char set1_shift[128] = {
    /* 0x00 */ 0, 0x1B, '!', '@', '#', '$', '%', '^',
    /* 0x08 */ '&', '*', '(', ')', '_', '+', '\b', '\t',
    /* 0x10 */ 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I',
    /* 0x18 */ 'O', 'P', '{', '}', '\n', 0, 'A', 'S',
    /* 0x20 */ 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':',
    /* 0x28 */ '"', '~', 0, '|', 'Z', 'X', 'C', 'V',
    /* 0x30 */ 'B', 'N', 'M', '<', '>', '?', 0, '*',
    /* 0x38 */ 0, ' '
};

/* bit0 = 左 Shift 按住, bit1 = 右 Shift 按住, bit2 = CapsLock 开着 */
static volatile unsigned char kb_mods = 0;

static char scancode_to_ascii(unsigned char sc)
{
    if (sc >= 128) return 0;

    int shifted = (kb_mods & 0x03) != 0;
    int caps    = (kb_mods & 0x04) != 0;

    char base = set1_map[sc];
    if (base >= 'a' && base <= 'z') {
        /* 字母：shift 与 caps 都翻转大小写，两个一起按 = 小写 */
        return (shifted ^ caps) ? (char)(base - 32) : base;
    }
    return shifted ? set1_shift[sc] : base;
}

void keyboard_isr(void)
{
    unsigned char sc = inb(0x60);
    kb_last_scancode = sc;

    /* R5: 抬键要先更新修饰键状态再退出 —— 原来 break code 一律 return，
     * 于是 shift 永远"按住"，第二个键就错。 */
    if (sc & 0x80) {
        unsigned char mk = sc & 0x7F;
        if (mk == 0x2A)      kb_mods &= (unsigned char)~0x01;
        else if (mk == 0x36) kb_mods &= (unsigned char)~0x02;
        return;
    }

    /* R5: 修饰键本身不产生字符 */
    if (sc == 0x2A) { kb_mods |= 0x01; return; }   /* 左 Shift */
    if (sc == 0x36) { kb_mods |= 0x02; return; }   /* 右 Shift */
    if (sc == 0x3A) { kb_mods ^= 0x04; return; }   /* CapsLock 按下翻转 */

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
