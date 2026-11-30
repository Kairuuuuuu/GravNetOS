.8086
.MODEL SMALL, C

.DATA
EXTERN kbd_last_scancode:BYTE
EXTERN kbd_out_char:BYTE

.CODE
EXTERN kbd_handle_scancode:PROC

PUBLIC kbd_install_isr
PUBLIC kbd_bios_putc

; Stores kernel DS in the code segment so the ISR can restore it
kbd_kernel_ds DW 0

; Replaces the default BIOS INT 09h vector (IVT offset 09h * 4 = 0024h)
kbd_install_isr PROC
    cli
    push ax
    push es

    mov ax, ds
    mov cs:kbd_kernel_ds, ax

    xor ax, ax
    mov es, ax
    mov WORD PTR es:[0024h], OFFSET kbd_isr_stub
    mov WORD PTR es:[0026h], cs

    pop es
    pop ax
    sti
    ret
kbd_install_isr ENDP

; Custom Hardware Interrupt Service Routine for IRQ1 (INT 09h)
kbd_isr_stub:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    push ds
    push es

    mov ax, cs:kbd_kernel_ds
    mov ds, ax
    mov es, ax
    cld

    ; Read hardware scancode from keyboard data port 60h
    in al, 60h
    mov kbd_last_scancode, al

    ; Process scancode in C
    call kbd_handle_scancode

    ; Send End-of-Interrupt (EOI) to Master 8259 PIC (port 20h)
    mov al, 20h
    out 20h, al

    pop es
    pop ds
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    iret

; Prints a single character using BIOS teletype (INT 10h, AH=0Eh)
kbd_bios_putc PROC
    push ax
    push bx
    push bp

    mov al, kbd_out_char
    mov ah, 0Eh
    mov bx, 000Fh
    int 10h

    pop bp
    pop bx
    pop ax
    ret
kbd_bios_putc ENDP

END
