/* ============================================================================
 * GravNet OS - System Time & Date Module (time_mgt.c)
 * Author: Kian Kieth M. Lataza (Kernel & Time Functions)
 *
 * Reads the hardware CMOS Real-Time Clock (RTC) via BIOS INT 1Ah (AH=02h/04h)
 * implemented in kentry.asm, converts BCD values to decimal ASCII, and falls
 * back to BIOS timer ticks (INT 1Ah AH=00h, ~18.2 Hz) if RTC is unavailable.
 * ============================================================================ */

#include "time_mgt.h"
#include "io_kbd.h"

/* Shared BIOS/RTC variables defined in kentry.asm */
extern unsigned char rtc_bcd_hr;
extern unsigned char rtc_bcd_min;
extern unsigned char rtc_bcd_sec;
extern unsigned char rtc_valid;

extern unsigned char rtc_bcd_cen;
extern unsigned char rtc_bcd_yr;
extern unsigned char rtc_bcd_mon;
extern unsigned char rtc_bcd_day;
extern unsigned char rtc_date_valid;

extern unsigned int bios_ticks_hi;
extern unsigned int bios_ticks_lo;

/* Assembly BIOS wrapper routines in kentry.asm */
extern void bios_get_rtc_time(void);
extern void bios_get_rtc_date(void);
extern void bios_get_ticks(void);

/* Boot-time BIOS tick snapshot for uptime tracking */
static unsigned long boot_ticks = 0UL;

/* Converts a 2-digit BCD byte (e.g. 0x25) to binary integer (25) */
static unsigned int bcd_to_bin(unsigned char bcd) {
    return (unsigned int)(((bcd >> 4) & 0x0F) * 10 + (bcd & 0x0F));
}

/* Prints a 2-digit zero-padded integer (00..99) */
static void print_2d(unsigned int val) {
    kbd_putc((char)('0' + ((val / 10) % 10)));
    kbd_putc((char)('0' + (val % 10)));
}

/* Prints an unsigned 16-bit integer in base 10 */
static void print_u16(unsigned int val) {
    char buf[8];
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

/*
 * Software 32-bit by 16-bit unsigned integer division with optional remainder.
 * Avoids compiler runtime helper calls (__U4D) in freestanding 16-bit mode.
 */
static unsigned int divmod_u32_u16(unsigned long num, unsigned int den, unsigned int *rem_out) {
    unsigned long q = 0UL;
    unsigned long r = 0UL;
    int i;

    if (den == 0) {
        if (rem_out != 0) {
            *rem_out = 0;
        }
        return 0;
    }
    for (i = 0; i < 32; i++) {
        r <<= 1;
        if (num & 0x80000000UL) {
            r |= 1UL;
        }
        num <<= 1;
        q <<= 1;
        if (r >= (unsigned long)den) {
            r -= (unsigned long)den;
            q |= 1UL;
        }
    }
    if (rem_out != 0) {
        *rem_out = (unsigned int)r;
    }
    return (unsigned int)q;
}

static unsigned long read_ticks_u32(void) {
    bios_get_ticks();
    return (((unsigned long)bios_ticks_hi) << 16) | (unsigned long)bios_ticks_lo;
}

void time_init(void) {
    boot_ticks = read_ticks_u32();
}

/* Displays system time in "System Time: HH:MM:SS" format */
void time_print(void) {
    unsigned int hr;
    unsigned int min;
    unsigned int sec;
    unsigned long ticks;
    unsigned int rem_ticks;
    unsigned int rem_sec;

    bios_get_rtc_time();

    if (rtc_valid) {
        hr  = bcd_to_bin(rtc_bcd_hr);
        min = bcd_to_bin(rtc_bcd_min);
        sec = bcd_to_bin(rtc_bcd_sec);
    } else {
        /* Fallback: convert BIOS timer ticks since midnight (~18 ticks/sec) */
        ticks = read_ticks_u32();
        /* 18 ticks/sec * 3600 sec/hr = 64800 ticks/hr (fits in 16-bit uint) */
        hr = divmod_u32_u16(ticks, 64800U, &rem_ticks) % 24U;
        rem_sec = rem_ticks / 18U;
        min = (rem_sec / 60U) % 60U;
        sec = rem_sec % 60U;
    }

    kbd_puts("System Time: ");
    print_2d(hr);
    kbd_putc(':');
    print_2d(min);
    kbd_putc(':');
    print_2d(sec);
    kbd_putc('\n');
}

/* Displays system date in "System Date: YYYY-MM-DD" format */
void date_print(void) {
    unsigned int cen;
    unsigned int yr;
    unsigned int mon;
    unsigned int day;

    bios_get_rtc_date();

    if (!rtc_date_valid) {
        kbd_puts("System Date: Unavailable (CMOS RTC not responding)\n");
        return;
    }

    cen = bcd_to_bin(rtc_bcd_cen);
    yr  = bcd_to_bin(rtc_bcd_yr);
    mon = bcd_to_bin(rtc_bcd_mon);
    day = bcd_to_bin(rtc_bcd_day);

    kbd_puts("System Date: ");
    print_2d(cen);
    print_2d(yr);
    kbd_putc('-');
    print_2d(mon);
    kbd_putc('-');
    print_2d(day);
    kbd_putc('\n');
}

/* Displays elapsed seconds and timer ticks since GravNet OS booted */
void uptime_print(void) {
    unsigned long now = read_ticks_u32();
    unsigned long elapsed;
    unsigned int seconds;

    if (now >= boot_ticks) {
        elapsed = now - boot_ticks;
    } else {
        /* Midnight rollover (~1,573,040 ticks per 24h) */
        elapsed = (1573040UL - boot_ticks) + now;
    }

    /* 18.2 ticks/sec -> multiply by 5 via shift+add, then divide by 91 */
    seconds = divmod_u32_u16((elapsed << 2) + elapsed, 91U, 0);

    kbd_puts("System Uptime: ");
    print_u16(seconds);
    kbd_puts(" sec (");
    print_u16((unsigned int)elapsed);
    kbd_puts(" BIOS ticks)\n");
}