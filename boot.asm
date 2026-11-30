; ============================================================================
; GravNet OS - Stage 1 Bootloader (boot.asm)
; Author: Kian Kieth M. Lataza (Kernel & Bootloader)
; Architecture: 16-bit x86 Real Mode (8086)
; Assembler: MASM / Open Watcom WASM (.MODEL TINY -> 512-byte raw boot sector)
;
; Boot Flow:
;   1. BIOS loads this 512-byte sector from LBA 0 to 0000:7C00h (DL = drive).
;   2. Far jump normalizes CS:IP to 07C0h:offset so ORG 0000h labels match.
;   3. Queries drive geometry (INT 13h, AH=08h) with 1.44MB floppy fallback.
;   4. Clears 64 KB at 1000h:0000h so kernel BSS and stack start zeroed.
;   5. Reads KERNEL_SECTORS from LBA 1..N into 1000h:0000h using INT 13h AH=02h.
;   6. Validates MZ header ('MZ'), applies segment relocations in-place,
;      sets SS:SP, and far-returns into _start_kernel.
; ============================================================================

.8086
.MODEL TINY

KERNEL_LOAD_SEG EQU 1000h       ; Load kernel MZ image at 1000h:0000h (64 KB mark)
KERNEL_SECTORS  EQU 64          ; Read 64 sectors (32 KB) starting at LBA 1

.CODE
ORG 0000h

boot_entry:
    ; Normalize CS to 07C0h so all offsets match ORG 0000h
    db 0EAh                     ; Far JMP opcode
    dw OFFSET boot_start
    dw 07C0h

boot_start:
    cli
    mov ax, 07C0h
    mov ds, ax
    mov es, ax
    xor ax, ax
    mov ss, ax
    mov sp, 7C00h               ; Stack grows downward below boot sector
    sti

    mov [boot_drive], dl        ; Save BIOS boot drive number

    mov si, OFFSET msg_loading
    call print_str

    ; Query BIOS drive geometry (INT 13h, AH=08h)
    ; Set ES:DI = 0000:0000 to guard against known BIOS bugs on floppies
    xor ax, ax
    mov es, ax
    xor di, di
    mov ah, 08h
    mov dl, [boot_drive]
    int 13h
    jc use_default_geom

    mov al, cl
    and al, 3Fh                 ; Bits 0..5 = sectors per track
    jz use_default_geom
    xor ah, ah
    mov [geom_spt], ax

    mov al, dh
    xor ah, ah
    inc ax                      ; DH is max head index (0-based)
    mov [geom_heads], ax

use_default_geom:
    ; Zero out 64 KB at KERNEL_LOAD_SEG (1000h:0000h) so BSS starts clean
    mov ax, KERNEL_LOAD_SEG
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, 8000h               ; 32768 words = 65536 bytes
    cld
    rep stosw

    ; Load kernel.exe starting at LBA 1 into 1000h:0000h, one sector at a time.
    ; Reading 1 sector per call at ES:0000 prevents 64 KB DMA and track crossings.
    mov ax, KERNEL_LOAD_SEG
    mov [cur_seg], ax
    mov word ptr [cur_lba], 1
    mov word ptr [sec_rem], KERNEL_SECTORS

read_next_sector:
    cmp word ptr [sec_rem], 0
    je load_done

    ; Convert cur_lba -> CHS:
    ;   temp = LBA / SPT, sector = (LBA % SPT) + 1
    ;   cyl  = temp / HEADS, head = temp % HEADS
    mov ax, [cur_lba]
    xor dx, dx
    div word ptr [geom_spt]     ; AX = track, DX = sector_0based
    inc dx
    mov cl, dl
    and cl, 3Fh                 ; CL[5:0] = 1-based sector

    xor dx, dx
    div word ptr [geom_heads]   ; AX = cylinder, DX = head
    mov ch, al                  ; CH = cylinder low 8 bits
    and ah, 03h                 ; Cylinder bits 9..8
    ror ah, 1
    ror ah, 1                   ; Move cylinder bits 9..8 into bits 7..6
    or cl, ah

    mov dh, dl                  ; DH = head
    mov dl, [boot_drive]        ; DL = drive

    mov word ptr [retries], 3

read_retry:
    mov ax, [cur_seg]
    mov es, ax
    xor bx, bx                  ; Read into ES:0000h
    mov ax, 0201h               ; AH=02h (Read Sectors), AL=01h (1 sector)
    int 13h
    jnc sector_ok

    ; Reset disk controller on failure and retry
    dec word ptr [retries]
    jz disk_error
    xor ax, ax
    mov dl, [boot_drive]
    int 13h
    jmp read_retry

sector_ok:
    add word ptr [cur_seg], 20h ; Advance ES by 512 bytes (32 paragraphs)
    inc word ptr [cur_lba]
    dec word ptr [sec_rem]
    jmp read_next_sector

load_done:
    ; Parse MZ .EXE header at KERNEL_LOAD_SEG:0000h
    mov ax, KERNEL_LOAD_SEG
    mov es, ax
    cmp word ptr es:[0000h], 5A4Dh  ; Check 'MZ' signature
    jne mz_error

    ; Compute base load segment after MZ header: base_seg = 1000h + e_cparhdr
    mov ax, KERNEL_LOAD_SEG
    add ax, word ptr es:[0008h]
    mov dx, ax                  ; DX = base_seg

    ; Apply MZ segment relocations
    mov cx, word ptr es:[0006h] ; CX = e_crlc (relocation entry count)
    jcxz reloc_done
    mov si, word ptr es:[0018h] ; SI = e_lfarlc (relocation table offset)

reloc_loop:
    mov bx, word ptr es:[si]    ; Target offset
    mov ax, word ptr es:[si+2]  ; Target relative segment
    add ax, dx                  ; Target absolute segment
    push es
    mov es, ax
    add word ptr es:[bx], dx    ; Patch segment value with base_seg
    pop es
    add si, 4
    loop reloc_loop

reloc_done:
    ; Read initial SS:SP and CS:IP from MZ header
    mov ax, word ptr es:[000Eh] ; e_ss
    add ax, dx
    mov bx, word ptr es:[0010h] ; e_sp
    mov di, word ptr es:[0014h] ; e_ip
    mov si, word ptr es:[0016h] ; e_cs
    add si, dx

    cli
    mov ss, ax
    mov sp, bx
    sti

    ; Transfer execution to kernel entry point via RETF
    push si
    push di
    retf

disk_error:
    mov si, OFFSET msg_disk_err
    call print_str
    jmp boot_halt

mz_error:
    mov si, OFFSET msg_mz_err
    call print_str

boot_halt:
    cli
    hlt
    jmp boot_halt

; Prints null-terminated string pointed to by DS:SI via BIOS INT 10h AH=0Eh
print_str PROC
    push ax
    push bx
ps_loop:
    lodsb
    test al, al
    jz ps_done
    mov ah, 0Eh
    xor bh, bh
    int 10h
    jmp ps_loop
ps_done:
    pop bx
    pop ax
    ret
print_str ENDP

; Bootloader variables and messages
boot_drive   db 0
geom_spt     dw 18              ; Default 1.44MB floppy: 18 sectors/track
geom_heads   dw 2               ; Default 1.44MB floppy: 2 heads
cur_seg      dw 0
cur_lba      dw 1
sec_rem      dw 0
retries      dw 0

msg_loading  db '[BOOT] Reading GravNet OS kernel...', 0Dh, 0Ah, 0
msg_disk_err db '[BOOT] Disk read error!', 0Dh, 0Ah, 0
msg_mz_err   db '[BOOT] Invalid kernel image!', 0Dh, 0Ah, 0

; Pad boot sector to 510 bytes and append 0AA55h MBR boot signature
pad_bytes    db (510 - ($ - boot_entry)) dup (0)
boot_sig     dw 0AA55h

END boot_entry
