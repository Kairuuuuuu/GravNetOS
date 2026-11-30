.8086
.MODEL SMALL, C

.DATA
EXTERN mem_asm_dst:WORD
EXTERN mem_asm_src:WORD
EXTERN mem_asm_val:BYTE
EXTERN mem_asm_len:WORD
EXTERN mem_asm_kb:WORD

.CODE
PUBLIC mem_asm_fill
PUBLIC mem_asm_copy
PUBLIC mem_asm_get_kb

; Fills mem_asm_len bytes at mem_asm_dst with mem_asm_val
mem_asm_fill PROC
    push ax
    push cx
    push di
    push es

    mov cx, mem_asm_len
    test cx, cx
    jz fill_done

    mov ax, ds
    mov es, ax
    mov di, mem_asm_dst
    mov al, mem_asm_val
    cld
    rep stosb

fill_done:
    pop es
    pop di
    pop cx
    pop ax
    ret
mem_asm_fill ENDP

; Copies mem_asm_len bytes from mem_asm_src to mem_asm_dst
mem_asm_copy PROC
    push ax
    push cx
    push si
    push di
    push es

    mov cx, mem_asm_len
    test cx, cx
    jz copy_done

    mov ax, ds
    mov es, ax
    mov di, mem_asm_dst
    mov si, mem_asm_src
    cld
    rep movsb

copy_done:
    pop es
    pop di
    pop si
    pop cx
    pop ax
    ret
mem_asm_copy ENDP

; Queries conventional base memory size in KB via BIOS INT 12h
mem_asm_get_kb PROC
    push ax
    int 12h
    mov mem_asm_kb, ax
    pop ax
    ret
mem_asm_get_kb ENDP

END
