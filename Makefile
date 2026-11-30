# ============================================================================
# GravNet OS - Makefile (Open Watcom C/C++ v2 + Python + QEMU)
# ============================================================================

ASM     = wasm
CC      = wcc
LD      = wlink
PYTHON  = python3
QEMU    = qemu-system-i386

ASMFLAGS = -0 -zq
CFLAGS   = -0 -ms -ecc -s -zl -os -zq

OBJS = kentry.obj kernel.obj time_mgt.obj io_kbd.obj io_kbd_asm.obj mem_mgt.obj mem_mgt_asm.obj file_mgt.obj

.PHONY: all run clean

all: gravnet.img

boot.obj: boot.asm
	$(ASM) $(ASMFLAGS) boot.asm -fo=boot.obj

boot.bin: boot.obj
	$(LD) FORMAT RAW BIN OPTION QUIET FILE boot.obj NAME boot.bin

%.obj: %.asm
	$(ASM) $(ASMFLAGS) $< -fo=$@

%.obj: %.c
	$(CC) $(CFLAGS) $< -fo=$@

kernel.exe: $(OBJS)
	$(LD) FORMAT DOS OPTION DOSSEG, NODEFAULTLIBS, QUIET, MAP=kernel.map NAME kernel.exe FILE kentry.obj, kernel.obj, time_mgt.obj, io_kbd.obj, io_kbd_asm.obj, mem_mgt.obj, mem_mgt_asm.obj, file_mgt.obj

gravnet.img: boot.bin kernel.exe build_image.py
	$(PYTHON) build_image.py boot.bin kernel.exe gravnet.img

run: gravnet.img
	$(QEMU) -fda gravnet.img -boot a -rtc base=localtime

clean:
	rm -f *.obj *.bin *.exe *.map *.img
