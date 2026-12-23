/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - PS/2 keyboard interface
 *  Build 011: Interactive user-mode shell
 * ============================================================ */
#ifndef NG_KEYBOARD_H
#define NG_KEYBOARD_H

#define KB_BUFFER_SIZE 64

/* Diagnostics: last raw scancode and translated char. */
extern volatile unsigned char kb_last_scancode;
extern volatile char kb_last_ascii;

/* Install the keyboard driver (called after PIC remap). */
void keyboard_init(void);

/* IRQ1 handler: read scancode from port 0x60, translate, enqueue. */
void keyboard_isr(void);

/* Non-blocking read: returns next ASCII char, or 0 if buffer empty. */
char keyboard_getc(void);

/* Inject a string into the keyboard buffer (boot-time script / test). */
void keyboard_inject(const char *s);

#endif
