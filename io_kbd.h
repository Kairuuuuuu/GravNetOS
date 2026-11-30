#ifndef IO_KBD_H
#define IO_KBD_H

#define KBD_BUF_SIZE 64

void kbd_init(void);
int kbd_has_key(void);
char kbd_getchar(void);
void kbd_readline(char *buf, int max_len);

void kbd_putc(char c);
void kbd_puts(char *str);

/* Called from io_kbd_asm.asm inside the INT 09h ISR */
void kbd_handle_scancode(void);

#endif