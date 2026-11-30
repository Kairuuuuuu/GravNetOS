/* ============================================================================
 * GravNet OS - Bare-Minimum Kernel & System Prompt (kernel.c)
 * Author: Kian Kieth M. Lataza (Kernel & Bootloader)
 *
 * Connects all four GravNet OS subsystems:
 *   - Kernel & Time   (Kian Kieth M. Lataza): Boot, prompt, RTC time/date, utilities
 *   - I/O Management  (Kyle B. Sungahid):     Custom INT 09h keyboard ISR & console I/O
 *   - Memory Mgt      (Denzel Henri M. Tinga): First-Fit dynamic partitioning (static pool)
 *   - File Management (Ythan Joshua A. Costelo): RAM virtual disk directory entries
 * ============================================================================ */

#include "kernel.h"
#include "time_mgt.h"
#include "io_kbd.h"
#include "mem_mgt.h"
#include "file_mgt.h"

/* Virtual disk directory array defined in file_mgt.c (used for 'ls'/'dir') */
extern struct FileEntry dir[MAX_FILES];

/* Low-level BIOS control routines defined in kentry.asm */
extern void bios_clear_screen(void);
extern void bios_reboot(void);
extern void bios_halt(void);

/* ---------------- Bare-Metal String & Parsing Utilities ---------------- */

static int str_len(char *s) {
    int n = 0;
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

static int str_eq(char *a, char *b) {
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return (a[i] == '\0' && b[i] == '\0');
}

static void print_int(int val) {
    char buf[12];
    int i = 0;

    if (val == 0) {
        kbd_putc('0');
        return;
    }
    if (val < 0) {
        kbd_putc('-');
        val = -val;
    }
    while (val > 0) {
        buf[i++] = (char)('0' + (val % 10));
        val = val / 10;
    }
    while (i > 0) {
        kbd_putc(buf[--i]);
    }
}

static void print_uint(unsigned int val) {
    char buf[12];
    int i = 0;

    if (val == 0) {
        kbd_putc('0');
        return;
    }
    while (val > 0) {
        buf[i++] = (char)('0' + (val % 10));
        val = val / 10;
    }
    while (i > 0) {
        kbd_putc(buf[--i]);
    }
}

/* Skips leading spaces/tabs and returns pointer to first non-space character */
static char *skip_ws(char *p) {
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

/*
 * Extracts the next whitespace-delimited token into `out` (up to max_len - 1),
 * returning a pointer to the remaining string after the token.
 */
static char *next_token(char *p, char *out, int max_len) {
    int i = 0;
    p = skip_ws(p);
    while (*p != '\0' && *p != ' ' && *p != '\t') {
        if (i < max_len - 1) {
            out[i++] = *p;
        }
        p++;
    }
    out[i] = '\0';
    return p;
}

/* Parses a non-negative integer; returns 1 on success, 0 if invalid */
static int parse_nonneg_int(char *s, int *out_val) {
    int i = 0;
    int val = 0;

    if (s[0] == '\0') {
        return 0;
    }
    while (s[i] != '\0') {
        if (s[i] < '0' || s[i] > '9') {
            return 0;
        }
        val = (val * 10) + (s[i] - '0');
        i++;
    }
    *out_val = val;
    return 1;
}

/* ---------------- Built-in Kernel Command Handlers ---------------- */

static void cmd_help(void) {
    kbd_puts("GravNet OS Commands:\n");
    kbd_puts("  [Kernel & Time]\n");
    kbd_puts("    help                   - Show this command list\n");
    kbd_puts("    time                   - Display CMOS RTC system time\n");
    kbd_puts("    date                   - Display CMOS RTC system date\n");
    kbd_puts("    uptime                 - Display elapsed time since boot\n");
    kbd_puts("    info                   - Show kernel, BIOS RAM, and module stats\n");
    kbd_puts("    echo <text>            - Print text to console\n");
    kbd_puts("    clear | cls            - Clear the screen\n");
    kbd_puts("    reboot | halt          - Reboot or halt the machine\n");
    kbd_puts("  [Memory Management - First-Fit]\n");
    kbd_puts("    alloc <size>           - Allocate <size> bytes via First-Fit\n");
    kbd_puts("    free <index>           - Free block at pool <index>\n");
    kbd_puts("    mem                    - Print static memory pool partition map\n");
    kbd_puts("    memwrite <idx> <text>  - Write string into allocated block\n");
    kbd_puts("    memread <idx>          - Read string from allocated block\n");
    kbd_puts("  [File Management - RAM Virtual Disk]\n");
    kbd_puts("    ls | dir               - List virtual disk directory entries\n");
    kbd_puts("    write <file> <text>    - Write text to a RAM directory entry\n");
    kbd_puts("    read <file>            - Read text from a RAM directory entry\n");
}

static void cmd_info(void) {
    kbd_puts("GravNet OS v");
    kbd_puts(GRAVNET_VERSION);
    kbd_puts(" (16-bit Real Mode, C + x86 Assembly)\n");
    kbd_puts("  BIOS Base Memory : ");
    print_uint(mem_get_bios_kb());
    kbd_puts(" KB\n");
    kbd_puts("  Memory Pool      : ");
    print_int(MEM_POOL_SIZE);
    kbd_puts(" bytes (Used: ");
    print_int(mem_get_used());
    kbd_puts(", Free: ");
    print_int(mem_get_free());
    kbd_puts(", Blocks: ");
    print_int(mem_get_block_count());
    kbd_puts(")\n");
    kbd_puts("  Virtual Disk     : ");
    print_int(MAX_FILES);
    kbd_puts(" directory entries (");
    print_int(MAX_DATA);
    kbd_puts(" bytes max/file)\n");
    kbd_puts("  Keyboard Driver  : Custom INT 09h ISR (port 60h)\n");
}

static void cmd_alloc(char *rest) {
    char arg[24];
    int size = 0;
    int idx;

    next_token(rest, arg, sizeof(arg));
    if (!parse_nonneg_int(arg, &size) || size <= 0) {
        kbd_puts("Usage: alloc <size> (positive integer)\n");
        return;
    }

    idx = mem_alloc(size);
    if (idx >= 0) {
        kbd_puts("Allocated block at index ");
        print_int(idx);
        kbd_puts(" (First-Fit).\n");
    } else {
        kbd_puts("Error: Allocation failed (not enough contiguous memory).\n");
    }
}

static void cmd_free(char *rest) {
    char arg[24];
    int idx = 0;

    next_token(rest, arg, sizeof(arg));
    if (!parse_nonneg_int(arg, &idx)) {
        kbd_puts("Usage: free <index>\n");
        return;
    }

    if (mem_free(idx)) {
        kbd_puts("Freed block at index ");
        print_int(idx);
        kbd_puts(".\n");
    } else {
        kbd_puts("Error: Invalid or unallocated block index.\n");
    }
}

static void cmd_memwrite(char *rest) {
    char arg[24];
    int idx = 0;
    char *text;
    int written;

    text = next_token(rest, arg, sizeof(arg));
    text = skip_ws(text);
    if (!parse_nonneg_int(arg, &idx) || *text == '\0') {
        kbd_puts("Usage: memwrite <index> <text>\n");
        return;
    }

    written = mem_write_block(idx, text, str_len(text));
    if (written > 0) {
        kbd_puts("Wrote ");
        print_int(written);
        kbd_puts(" bytes to block index ");
        print_int(idx);
        kbd_puts(".\n");
    } else {
        kbd_puts("Error: Invalid or unallocated block index.\n");
    }
}

static void cmd_memread(char *rest) {
    char arg[24];
    char buf[128];
    int idx = 0;
    int read_len;

    next_token(rest, arg, sizeof(arg));
    if (!parse_nonneg_int(arg, &idx)) {
        kbd_puts("Usage: memread <index>\n");
        return;
    }

    read_len = mem_read_block(idx, buf, sizeof(buf));
    if (read_len > 0) {
        kbd_puts("Block [");
        print_int(idx);
        kbd_puts("] Contents: ");
        kbd_puts(buf);
        kbd_putc('\n');
    } else {
        kbd_puts("Error: Invalid or unallocated block index.\n");
    }
}

static void cmd_ls(void) {
    int i;
    kbd_puts("RAM Virtual Disk Directory (");
    print_int(MAX_FILES);
    kbd_puts(" entries):\n");
    for (i = 0; i < MAX_FILES; i++) {
        kbd_puts("  ");
        kbd_puts(dir[i].name);
        kbd_puts("  (");
        print_int(dir[i].size);
        kbd_puts(" bytes)\n");
    }
}

static void cmd_write(char *rest) {
    char filename[MAX_NAME];
    char *text;

    text = next_token(rest, filename, MAX_NAME);
    text = skip_ws(text);

    if (filename[0] == '\0' || *text == '\0') {
        kbd_puts("Usage: write <filename> <text>\n");
        return;
    }

    if (file_write(filename, text)) {
        kbd_puts("Data written to RAM directory entry.\n");
    } else {
        kbd_puts("Error: File not found in RAM directory. Use 'ls' to view files.\n");
    }
}

static void cmd_read(char *rest) {
    char filename[MAX_NAME];
    char *data;

    next_token(rest, filename, MAX_NAME);
    if (filename[0] == '\0') {
        kbd_puts("Usage: read <filename>\n");
        return;
    }

    data = file_read(filename);
    if (data != 0) {
        kbd_puts("Contents: ");
        if (data[0] == '\0') {
            kbd_puts("(empty)");
        } else {
            kbd_puts(data);
        }
        kbd_putc('\n');
    } else {
        kbd_puts("Error: File not found in RAM directory.\n");
    }
}

/* Parses and executes one command line entered at the GravNet> prompt */
static void dispatch_command(char *line) {
    char cmd[24];
    char *rest;

    rest = next_token(line, cmd, sizeof(cmd));
    if (cmd[0] == '\0') {
        return;
    }

    if (str_eq(cmd, "help")) {
        cmd_help();
    } else if (str_eq(cmd, "time")) {
        time_print();
    } else if (str_eq(cmd, "date")) {
        date_print();
    } else if (str_eq(cmd, "uptime")) {
        uptime_print();
    } else if (str_eq(cmd, "info")) {
        cmd_info();
    } else if (str_eq(cmd, "echo")) {
        rest = skip_ws(rest);
        kbd_puts(rest);
        kbd_putc('\n');
    } else if (str_eq(cmd, "clear") || str_eq(cmd, "cls")) {
        bios_clear_screen();
    } else if (str_eq(cmd, "alloc")) {
        cmd_alloc(rest);
    } else if (str_eq(cmd, "free")) {
        cmd_free(rest);
    } else if (str_eq(cmd, "mem")) {
        mem_print_map();
    } else if (str_eq(cmd, "memwrite")) {
        cmd_memwrite(rest);
    } else if (str_eq(cmd, "memread")) {
        cmd_memread(rest);
    } else if (str_eq(cmd, "ls") || str_eq(cmd, "dir")) {
        cmd_ls();
    } else if (str_eq(cmd, "write")) {
        cmd_write(rest);
    } else if (str_eq(cmd, "read")) {
        cmd_read(rest);
    } else if (str_eq(cmd, "reboot")) {
        kbd_puts("Rebooting GravNet OS...\n");
        bios_reboot();
    } else if (str_eq(cmd, "halt")) {
        kbd_puts("System halted.\n");
        bios_halt();
    } else {
        kbd_puts("Error: Unknown command '");
        kbd_puts(cmd);
        kbd_puts("'. Type 'help' for commands.\n");
    }
}

/* ---------------- Kernel Initialization & Prompt Loop ---------------- */

void kernel_main(void) {
    char cmd_buf[CMD_BUF_SIZE];

    /* 1. Prepare display and initialize core OS subsystems */
    bios_clear_screen();
    mem_init();
    file_init();
    time_init();

    kbd_puts("[BOOT] Kernel loaded. Static memory & RAM file arrays ready.\n");

    /* 2. Replace BIOS INT 09h keyboard handler with custom ISR */
    kbd_init();
    kbd_puts("[I/O] Custom INT 09H keyboard ISR installed.\n\n");

    kbd_puts("GravNet OS v");
    kbd_puts(GRAVNET_VERSION);
    kbd_puts(" - Type 'help' for available commands.\n\n");

    /* 3. Interactive command prompt loop */
    while (1) {
        kbd_puts("GravNet> ");
        kbd_readline(cmd_buf, CMD_BUF_SIZE);
        dispatch_command(cmd_buf);
    }
}
