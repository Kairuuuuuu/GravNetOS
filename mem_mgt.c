#include "mem_mgt.h"
#include "io_kbd.h"

/* Shared globals between C and MASM (mem_mgt_asm.asm) */
unsigned char *mem_asm_dst = 0;
unsigned char *mem_asm_src = 0;
unsigned char mem_asm_val = 0;
unsigned int mem_asm_len = 0;
unsigned int mem_asm_kb = 0;

/* Assembly routines from mem_mgt_asm.asm */
extern void mem_asm_fill(void);
extern void mem_asm_copy(void);
extern void mem_asm_get_kb(void);

/* Static memory array and dynamic partition table */
static unsigned char mem_pool[MEM_POOL_SIZE];
static struct MemBlock mem_table[MEM_MAX_BLOCKS];
static int mem_block_count = 0;

/* Converts a non-negative integer to ASCII string */
static void int_to_str(int val, char *buf) {
    char tmp[12];
    int i = 0;
    int j = 0;

    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }

    if (val < 0) {
        buf[j++] = '-';
        val = -val;
    }

    while (val > 0) {
        tmp[i++] = (char)('0' + (val % 10));
        val = val / 10;
    }

    while (i > 0) {
        buf[j++] = tmp[--i];
    }
    buf[j] = '\0';
}

/* Finds partition table index for a block starting at pool index */
static int find_block_by_start(int index) {
    int i;
    for (i = 0; i < mem_block_count; i++) {
        if (mem_table[i].start == index) {
            return i;
        }
    }
    return -1;
}

/* Zeroes a slice inside mem_pool using the MASM fill helper */
static void zero_pool_slice(int start, int size) {
    mem_asm_dst = &mem_pool[start];
    mem_asm_val = 0;
    mem_asm_len = (unsigned int)size;
    mem_asm_fill();
}

void mem_init(void) {
    mem_block_count = 1;
    mem_table[0].start = 0;
    mem_table[0].size = MEM_POOL_SIZE;
    mem_table[0].used = 0;

    zero_pool_slice(0, MEM_POOL_SIZE);
    mem_asm_get_kb();
}

/*
 * First-Fit Dynamic Partitioning:
 * Scans mem_table from index 0 and allocates the first free block
 * whose size >= requested size, splitting any leftover space.
 * Returns the starting index in mem_pool, or -1 on failure.
 */
int mem_alloc(int size) {
    int i;
    int j;
    int rem;

    if (size <= 0 || size > MEM_POOL_SIZE) {
        return -1;
    }

    for (i = 0; i < mem_block_count; i++) {
        if (mem_table[i].used == 0 && mem_table[i].size >= size) {
            rem = mem_table[i].size - size;

            if (rem > 0 && mem_block_count < MEM_MAX_BLOCKS) {
                /* Shift trailing partitions right to insert remainder free block */
                for (j = mem_block_count; j > i + 1; j--) {
                    mem_table[j] = mem_table[j - 1];
                }
                mem_table[i + 1].start = mem_table[i].start + size;
                mem_table[i + 1].size = rem;
                mem_table[i + 1].used = 0;

                mem_table[i].size = size;
                mem_block_count++;
            }

            mem_table[i].used = 1;
            zero_pool_slice(mem_table[i].start, mem_table[i].size);
            return mem_table[i].start;
        }
    }

    return -1;
}

/*
 * Frees the allocated partition starting at `index` in mem_pool
 * and coalesces adjacent free partitions.
 * Returns 1 on success, 0 if invalid or not allocated.
 */
int mem_free(int index) {
    int i;
    int j;

    i = find_block_by_start(index);
    if (i < 0 || mem_table[i].used == 0) {
        return 0;
    }

    mem_table[i].used = 0;
    zero_pool_slice(mem_table[i].start, mem_table[i].size);

    /* Coalesce with next partition if free */
    if (i + 1 < mem_block_count && mem_table[i + 1].used == 0) {
        mem_table[i].size += mem_table[i + 1].size;
        for (j = i + 1; j < mem_block_count - 1; j++) {
            mem_table[j] = mem_table[j + 1];
        }
        mem_block_count--;
    }

    /* Coalesce with previous partition if free */
    if (i > 0 && mem_table[i - 1].used == 0) {
        mem_table[i - 1].size += mem_table[i].size;
        for (j = i; j < mem_block_count - 1; j++) {
            mem_table[j] = mem_table[j + 1];
        }
        mem_block_count--;
    }

    return 1;
}

int mem_write_block(int index, char *data, int len) {
    int i;
    int copy_len;

    if (data == 0 || len < 0) {
        return 0;
    }

    i = find_block_by_start(index);
    if (i < 0 || mem_table[i].used == 0) {
        return 0;
    }

    copy_len = len;
    if (copy_len > mem_table[i].size) {
        copy_len = mem_table[i].size;
    }

    zero_pool_slice(mem_table[i].start, mem_table[i].size);
    mem_asm_dst = &mem_pool[mem_table[i].start];
    mem_asm_src = (unsigned char *)data;
    mem_asm_len = (unsigned int)copy_len;
    mem_asm_copy();

    return copy_len;
}

int mem_read_block(int index, char *out_buf, int max_len) {
    int i;
    int copy_len;

    if (out_buf == 0 || max_len <= 0) {
        return 0;
    }

    i = find_block_by_start(index);
    if (i < 0 || mem_table[i].used == 0) {
        return 0;
    }

    copy_len = mem_table[i].size;
    if (copy_len > max_len - 1) {
        copy_len = max_len - 1;
    }

    mem_asm_dst = (unsigned char *)out_buf;
    mem_asm_src = &mem_pool[mem_table[i].start];
    mem_asm_len = (unsigned int)copy_len;
    mem_asm_copy();
    out_buf[copy_len] = '\0';

    return copy_len;
}

int mem_get_free(void) {
    int i;
    int total = 0;
    for (i = 0; i < mem_block_count; i++) {
        if (mem_table[i].used == 0) {
            total += mem_table[i].size;
        }
    }
    return total;
}

int mem_get_used(void) {
    return MEM_POOL_SIZE - mem_get_free();
}

int mem_get_block_count(void) {
    return mem_block_count;
}

unsigned int mem_get_bios_kb(void) {
    return mem_asm_kb;
}

void mem_print_map(void) {
    int i;
    char num_buf[12];

    kbd_puts("Memory Map (Pool Size: ");
    int_to_str(MEM_POOL_SIZE, num_buf);
    kbd_puts(num_buf);
    kbd_puts(" bytes, Used: ");
    int_to_str(mem_get_used(), num_buf);
    kbd_puts(num_buf);
    kbd_puts(", Free: ");
    int_to_str(mem_get_free(), num_buf);
    kbd_puts(num_buf);
    kbd_puts(")\n");

    for (i = 0; i < mem_block_count; i++) {
        kbd_puts("  [");
        int_to_str(i, num_buf);
        kbd_puts(num_buf);
        kbd_puts("] Index: ");
        int_to_str(mem_table[i].start, num_buf);
        kbd_puts(num_buf);
        kbd_puts(" | Size: ");
        int_to_str(mem_table[i].size, num_buf);
        kbd_puts(num_buf);
        kbd_puts(" | ");
        if (mem_table[i].used) {
            kbd_puts("USED\n");
        } else {
            kbd_puts("FREE\n");
        }
    }
}
