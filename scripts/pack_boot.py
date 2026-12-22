#!/usr/bin/env python3
"""Pack a v2 boot.img with the mainline Y700 DTB in the DTB section.

ABL validates the DTB, applies our tiny custom dtbo_a and fills /memory,
/chosen/bootargs, linux,initrd-start/end and kaslr-seed.  The kernel no
longer swaps to an embedded DTB, so the boot image must carry our mainline
DTB (built with -@) directly.

Usage:
  pack_boot.py <stock_boot.img> <Image.gz> <initramfs.cpio.gz> <mainline.dtb> <out.img>
"""
import os
import struct
import sys

PAGE_DEFAULT = 4096
DTB_SIZE_OFF = 1648
CMDLINE = (b"console=tty0 loglevel=4 panic=-1 "
           b"irqchip.gicv3_nolpi=1")
# Optional extra kernel parameters (e.g. built-in module params for the
# charging policy).  Kept out of the default so earlier images are unchanged.
_extra = os.environ.get("Y700_CMDLINE_EXTRA", "").strip()
if _extra:
    CMDLINE += b" " + _extra.encode()


def pages(n, page):
    return (n + page - 1) // page * page


def main():
    if len(sys.argv) != 6:
        print(__doc__)
        return 2
    sk_path, image, initrd, dtb_path, out = sys.argv[1:6]
    sk = open(sk_path, "rb").read()
    if sk[:8] != b"ANDROID!":
        raise SystemExit("skeleton is not an Android boot image")
    page = struct.unpack_from("<I", sk, 36)[0]
    hv = struct.unpack_from("<I", sk, 40)[0]
    if hv != 2:
        raise SystemExit(f"expected boot header v2, got {hv}")
    dtb = open(dtb_path, "rb").read()
    if dtb[:4] != b"\xd0\x0d\xfe\xed":
        raise SystemExit("mainline DTB magic missing")
    kernel = open(image, "rb").read()
    ramdisk = open(initrd, "rb").read()
    head = bytearray(sk[:page])
    struct.pack_into("<I", head, 8, len(kernel))
    struct.pack_into("<I", head, 16, len(ramdisk))
    struct.pack_into("<I", head, DTB_SIZE_OFF, len(dtb))
    if len(CMDLINE) >= 512:
        raise SystemExit("cmdline too long")
    head[64:576] = CMDLINE.ljust(512, b"\0")
    buf = bytearray(head)
    buf += kernel + b"\0" * (pages(len(kernel), page) - len(kernel))
    buf += ramdisk + b"\0" * (pages(len(ramdisk), page) - len(ramdisk))
    buf += dtb + b"\0" * (pages(len(dtb), page) - len(dtb))
    with open(out, "wb") as f:
        f.write(buf)
    print(f"{out}: kernel {len(kernel)} ramdisk {len(ramdisk)} dtb {len(dtb)} "
          f"page {page} total {len(buf)} cmdline={CMDLINE.decode()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
