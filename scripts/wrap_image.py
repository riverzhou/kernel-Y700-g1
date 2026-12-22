#!/usr/bin/env python3
"""Place the Y700 arm64 Image at a 2 MiB-aligned physical address.

ABL loads the blob in the boot image's kernel section at 0xa0080000, which is
0x80000 past a 2 MiB boundary.  arm64 therefore reports
"Kernel image misaligned at boot".  Prepend 0x180000 bytes with an AArch64
branch at the load address; the real Image then starts at 0xa0200000.

The wrapper carries a valid arm64 Image header so ABL still recognizes it.
"""
import struct
import sys
from pathlib import Path

LOAD_OFFSET = 0x80000
PREFIX = 0x200000 - LOAD_OFFSET  # 0x180000


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: wrap_image.py <Image> <wrapped-Image>")
    src, dst = map(Path, sys.argv[1:3])
    real = src.read_bytes()
    if real[0x38:0x3C] != b"ARMd":
        raise SystemExit("not an arm64 Image")
    orig_size = struct.unpack_from("<Q", real, 0x10)[0]
    if orig_size < len(real):
        raise SystemExit("Image header image_size smaller than file")
    out = bytearray(PREFIX) + real
    out[0:64] = real[0:64]
    struct.pack_into("<I", out, 0, 0x14000000 | (PREFIX >> 2))
    struct.pack_into("<I", out, 4, 0xD503201F)  # NOP
    struct.pack_into("<Q", out, 0x10, PREFIX + orig_size)
    dst.write_bytes(out)
    print(f"{dst}: prefix=0x{PREFIX:x} real=0x{len(real):x} "
          f"wrapped=0x{len(out):x} image_size=0x{PREFIX + orig_size:x} "
          f"branch=0x{0x14000000 | (PREFIX >> 2):08x}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
