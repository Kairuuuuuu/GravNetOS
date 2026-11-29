#include "io_kbd.h"

/* Shared variables between C and MASM */
unsigned char kbd_last_scancode = 0;
unsigned char kbd_out_char = 0;

/* Assembly routines from io_kbd_asm.asm */
extern void kbd_install_isr(void);
extern void kbd_bios_putc(void);

/* Circular buffer for keystrokes captured by the ISR */
static volatile char kbd_buf[KBD_BUF_SIZE];
static volatile int buf_head = 0;
static volatile int buf_tail = 0;

static int shift_held = 0;
static int caps_lock = 0;

/* Scan Code Set 1 lookup tables (0x00 to 0x39) */
static char keymap_lower[58] = {
    0,   0,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0,  'a',  's',
    'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0,  '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '/',  0,  '*',  0,  ' '
};

static char keymap_upper[58] = {
    0,   0,  '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b', '\t',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n', 0,  'A',  'S',
    'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',  0,  '|', 'Z', 'X', 'C', 'V',
    'B', 'N', 'M', '<', '>', '?',  0,  '*',  0,  ' '
};

void kbd_init(void) {
    buf_head = 0;
    buf_tail = 0;
    shift_held = 0;
    caps_lock = 0;
    kbd_install_isr();
}

void kbd_handle_scancode(void) {
    unsigned char sc = kbd_last_scancode;
    char c = 0;
    int next;

    /* Track Left/Right Shift press and release */
    if (sc == 0x2A || sc == 0x36) {
        shift_held = 1;
        return;
    }
    if (sc == 0xAA || sc == 0xB6) {
        shift_held = 0;
        return;
    }

    /* Ignore other key releases (bit 7 set) */
    if (sc & 0x80) {
        return;
    }

    /* Toggle Caps Lock */
    if (sc == 0x3A) {
        caps_lock = !caps_lock;
        return;
    }

    /* Convert scancode to ASCII */
    if (sc < 58) {
        if (shift_held) {
            c = keymap_upper[sc];
        } else {
            c = keymap_lower[sc];
        }

        if (caps_lock) {
            if (c >= 'a' && c <= 'z') {
                c = c - 32;
            } else if (c >= 'A' && c <= 'Z') {
                c = c + 32;
            }
        }
    }

    /* Store key in circular buffer */
    if (c != 0) {
        next = (buf_head + 1) % KBD_BUF_SIZE;
        if (next != buf_tail) {
            kbd_buf[buf_head] = c;
            buf_head = next;
        }
    }
}

int kbd_has_key(void) {
    return (buf_head != buf_tail);
}

char kbd_getchar(void) {
    char c;
    while (buf_head == buf_tail) {
        /* Wait until the INT 09h ISR puts a key in the buffer */
    }
    c = kbd_buf[buf_tail];
    buf_tail = (buf_tail + 1) % KBD_BUF_SIZE;
    return c;
}

void kbd_putc(char c) {
    kbd_out_char = (unsigned char)c;
    kbd_bios_putc();
}

void kbd_puts(char *str) {
    int i = 0;
    while (str[i] != '\0') {
        if (str[i] == '\n') {
            kbd_putc('\r');
        }
        kbd_putc(str[i]);
        i++;
    }
}

void kbd_readline(char *buf, int max_len) {
    int i = 0;
    char c;

    while (1) {
        c = kbd_getchar();

        if (c == '\n') {
            kbd_putc('\r');
            kbd_putc('\n');
            buf[i] = '\0';
            return;
        } else if (c == '\b') {
            if (i > 0) {
                i--;
                kbd_putc('\b');
                kbd_putc(' ');
                kbd_putc('\b');
            }
        } else if (i < max_len - 1) {
            buf[i] = c;
            i++;
            kbd_putc(c);
        }
    }
}