; ============================================================================
; GravNet OS - Kernel Entry & Low-Level BIOS/Hardware Routines (kentry.asm)
; Author: Kian Kieth M. Lataza (Kernel & Bootloader)
; Architecture: 16-bit x86 Real Mode (8086), SMALL Memory Model, C Calling Conv
;
; Responsibilities:
;   - Entry point (_start_kernel) that initializes DS/ES/SS to DGROUP and calls kernel_main()
;   - Screen clearing and cursor positioning via BIOS INT 10h
;   - CMOS Real-Time Clock (RTC) time/date queries via BIOS INT 1Ah
;   - BIOS system tick counter query via INT 1Ah AH=00h
;   - Warm reboot and safe CPU halt routines
; ============================================================================

.8086
.MODEL SMALL, C

.DATA
; Shared RTC / BIOS clock variables read by time_mgt.c
PUBLIC rtc_bcd_hr
PUBLIC rtc_bcd_min
PUBLIC rtc_bcd_sec
PUBLIC rtc_valid

PUBLIC rtc_bcd_cen
PUBLIC rtc_bcd_yr
PUBLIC rtc_bcd_mon
PUBLIC rtc_bcd_day
PUBLIC rtc_date_valid

PUBLIC bios_ticks_hi
PUBLIC bios_ticks_lo

rtc_bcd_hr      DB 0
rtc_bcd_min     DB 0
rtc_bcd_sec     DB 0
rtc_valid       DB 0

rtc_bcd_cen     DB 0
rtc_bcd_yr      DB 0
rtc_bcd_mon     DB 0
rtc_bcd_day     DB 0
rtc_date_valid  DB 0

bios_ticks_hi   DW 0
bios_ticks_lo   DW 0

.STACK 2048

.CODE
EXTERN kernel_main:PROC

PUBLIC _start_kernel
PUBLIC bios_clear_screen
PUBLIC bios_get_rtc_time
PUBLIC bios_get_rtc_date
PUBLIC bios_get_ticks
PUBLIC bios_reboot
PUBLIC bios_halt

; ----------------------------------------------------------------------------
; _start_kernel: Entry point jumped to by boot.asm after MZ relocation
; ----------------------------------------------------------------------------
_start_kernel PROC
    ; Point DS, ES, and SS to DGROUP (required by Small memory model)
    mov ax, @data
    mov bx, ss
    sub bx, ax                  ; Paragraph offset of STACK from DGROUP
    mov cl, 4
    shl bx, cl                  ; Convert paragraph delta to byte offset
    add bx, sp                  ; Stack top offset relative to DGROUP

    cli
    mov ss, ax
    mov sp, bx
    mov ds, ax
    mov es, ax
    sti

    ; Ensure forward string operations for all C and ASM code
    cld

    ; Jump into the C kernel
    call kernel_main

kernel_halt_loop:
    cli
    hlt
    jmp kernel_halt_loop
_start_kernel ENDP

; ----------------------------------------------------------------------------
; bios_clear_screen: Clears 80x25 text screen (bright white on black),
;                    sets underline cursor, and resets cursor to (0, 0)
; ----------------------------------------------------------------------------
bios_clear_screen PROC
    push ax
    push bx
    push cx
    push dx

    ; Scroll entire screen up (AL=00h clears window) with attribute 0Fh (bright white on black)
    mov ax, 0600h
    mov bh, 0Fh
    xor cx, cx                  ; Top-left row=0, col=0
    mov dx, 184Fh               ; Bottom-right row=24 (18h), col=79 (4Fh)
    int 10h

    ; Set crisp underline hardware cursor (scanlines 13..14 in 8x16 VGA text mode)
    mov ah, 01h
    mov cx, 0D0Eh
    int 10h

    ; Move hardware cursor to row=0, col=0 on video page 0
    mov ah, 02h
    xor bh, bh
    xor dx, dx
    int 10h

    pop dx
    pop cx
    pop bx
    pop ax
    ret
bios_clear_screen ENDP

; ----------------------------------------------------------------------------
; bios_get_rtc_time: Reads CMOS RTC time using BIOS INT 1Ah, AH=02h
;   Outputs (BCD): CH=hours, CL=minutes, DH=seconds; CF=0 if clock running
; ----------------------------------------------------------------------------
bios_get_rtc_time PROC
    push ax
    push cx
    push dx

    clc
    mov ah, 02h
    int 1Ah
    jc rtc_time_err

    mov rtc_bcd_hr, ch
    mov rtc_bcd_min, cl
    mov rtc_bcd_sec, dh
    mov rtc_valid, 1
    jmp rtc_time_done

rtc_time_err:
    mov rtc_valid, 0

rtc_time_done:
    pop dx
    pop cx
    pop ax
    ret
bios_get_rtc_time ENDP

; ----------------------------------------------------------------------------
; bios_get_rtc_date: Reads CMOS RTC date using BIOS INT 1Ah, AH=04h
;   Outputs (BCD): CH=century, CL=year, DH=month, DL=day; CF=0 if valid
; ----------------------------------------------------------------------------
bios_get_rtc_date PROC
    push ax
    push cx
    push dx

    clc
    mov ah, 04h
    int 1Ah
    jc rtc_date_err

    mov rtc_bcd_cen, ch
    mov rtc_bcd_yr, cl
    mov rtc_bcd_mon, dh
    mov rtc_bcd_day, dl
    mov rtc_date_valid, 1
    jmp rtc_date_done

rtc_date_err:
    mov rtc_date_valid, 0

rtc_date_done:
    pop dx
    pop cx
    pop ax
    ret
bios_get_rtc_date ENDP

; ----------------------------------------------------------------------------
; bios_get_ticks: Reads 32-bit BIOS timer tick count since midnight (~18.2 Hz)
;   INT 1Ah, AH=00h -> CX:DX = tick count
; ----------------------------------------------------------------------------
bios_get_ticks PROC
    push ax
    push cx
    push dx

    xor ah, ah
    int 1Ah
    mov bios_ticks_hi, cx
    mov bios_ticks_lo, dx

    pop dx
    pop cx
    pop ax
    ret
bios_get_ticks ENDP

; ----------------------------------------------------------------------------
; bios_reboot: Performs a warm BIOS reboot via far jump to FFFF:0000h
; ----------------------------------------------------------------------------
bios_reboot PROC
    cli
    mov ax, 0040h
    mov es, ax
    mov word ptr es:[0072h], 1234h  ; Warm boot flag in BIOS Data Area
    db 0EAh                         ; Far JMP FFFF:0000h (CPU reset vector)
    dw 0000h
    dw 0FFFFh
bios_reboot ENDP

; ----------------------------------------------------------------------------
; bios_halt: Disables interrupts and halts the processor
; ----------------------------------------------------------------------------
bios_halt PROC
    cli
halt_spin:
    hlt
    jmp halt_spin
bios_halt ENDP

END _start_kernel
