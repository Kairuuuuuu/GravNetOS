#ifndef MEM_MGT_H
#define MEM_MGT_H

#define MEM_POOL_SIZE  1024
#define MEM_MAX_BLOCKS 32

/* Partition descriptor for dynamic partitioning over the static memory array */
struct MemBlock {
    int start;  /* Starting index in mem_pool */
    int size;   /* Partition size in bytes */
    int used;   /* 1 = allocated, 0 = free */
};

/* Core Memory Management API */
void mem_init(void);
int mem_alloc(int size);
int mem_free(int index);

/* Data access & inspection helpers */
int mem_write_block(int index, char *data, int len);
int mem_read_block(int index, char *out_buf, int max_len);
int mem_get_free(void);
int mem_get_used(void);
int mem_get_block_count(void);
unsigned int mem_get_bios_kb(void);
void mem_print_map(void);

#endif
