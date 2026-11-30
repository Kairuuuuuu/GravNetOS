#!/usr/bin/env python3
"""
GravNet OS - Bootable 1.44MB Floppy Image Builder (build_image.py)
Combines the 512-byte boot sector (boot.bin) and MZ kernel (kernel.exe)
into a standard 1,474,560-byte bootable floppy disk image (gravnet.img).
"""

import sys
import os

FLOPPY_SIZE = 1474560  # 80 cylinders * 2 heads * 18 sectors * 512 bytes
MAX_KERNEL_BYTES = 64 * 512  # Must match KERNEL_SECTORS in boot.asm (32 KB)


def main() -> int:
    boot_path = sys.argv[1] if len(sys.argv) > 1 else "boot.bin"
    kernel_path = sys.argv[2] if len(sys.argv) > 2 else "kernel.exe"
    out_path = sys.argv[3] if len(sys.argv) > 3 else "gravnet.img"

    if not os.path.isfile(boot_path):
        print(f"Error: Missing bootloader binary: {boot_path}")
        return 1
    if not os.path.isfile(kernel_path):
        print(f"Error: Missing kernel executable: {kernel_path}")
        return 1

    with open(boot_path, "rb") as f:
        boot_data = f.read()
    with open(kernel_path, "rb") as f:
        kernel_data = f.read()

    if len(boot_data) != 512:
        print(f"Error: {boot_path} must be exactly 512 bytes (got {len(boot_data)}).")
        return 1
    if boot_data[510:512] != b"\x55\xaa":
        print(f"Error: {boot_path} is missing 0xAA55 boot signature.")
        return 1
    if kernel_data[:2] != b"MZ":
        print(f"Error: {kernel_path} does not have a valid MZ header.")
        return 1
    if len(kernel_data) > MAX_KERNEL_BYTES:
        print(
            f"Error: {kernel_path} is {len(kernel_data)} bytes, exceeding "
            f"KERNEL_SECTORS limit ({MAX_KERNEL_BYTES} bytes)."
        )
        return 1

    image = bytearray(FLOPPY_SIZE)
    image[0:512] = boot_data
    image[512 : 512 + len(kernel_data)] = kernel_data

    with open(out_path, "wb") as f:
        f.write(image)

    sectors_used = (len(kernel_data) + 511) // 512
    print(
        f"Built {out_path} ({FLOPPY_SIZE} bytes): "
        f"boot=512B (LBA 0), kernel={len(kernel_data)}B ({sectors_used} sectors, LBA 1..{sectors_used})."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
