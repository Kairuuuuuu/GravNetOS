#ifndef KERNEL_H
#define KERNEL_H

/* ============================================================================
 * GravNet OS - Bare-Minimum Kernel Header (kernel.h)
 * Author: Kian Kieth M. Lataza (Kernel & Bootloader)
 * ============================================================================ */

#define GRAVNET_VERSION "1.0"
#define CMD_BUF_SIZE    128

/* Kernel entry point called from kentry.asm */
void kernel_main(void);

#endif
