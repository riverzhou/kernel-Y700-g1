#!/usr/bin/env python3
"""Pack a bootable v2 boot.img for the Lenovo Legion Y700 Gen1 (TB-9707F).

The stock Android boot.img is used as the skeleton: ABL validates its
boot header (load addresses, page size, cmdline) and needs the vendor DTBs
which follow the ramdisk.  We replace only the kernel and initramfs, keep
the vendor DTB blob, and append "console=ttyGS0" so the mainline kernel's
USB gadget serial console gets the boot log.

Layout of the stock boot.img (header_version 2):
  [page 0] header
  [kernel pages][ramdisk pages][second pages][recovery_dtbo pages]
  [dtb pages (dtb_size from the header)][AVB vbmeta][zero padding][AVB footer]

We drop the AVB vbmeta/footer/padding: the bootloader is unlocked and the
AVB footer only describes the original, now replaced, kernel.  Keeping
header+kernel+ramdisk+DTBs is enough for ABL and stays well inside the
96 MiB boot partition.

Usage:
  pack_boot.py <stock_boot.img> <Image.gz> <initramfs.cpio.gz> <out.img>
"""
import os
import struct
import sys

PAGE_DEFAULT = 4096
DTB_SIZE_OFF = 1648  # boot_img_hdr_v2: header_size @1644, dtb_size @1648, dtb_addr @1652


def pages(n, page):
    return (n + page - 1) // page * page


def main():
    if len(sys.argv) != 5:
        print(__doc__)
        return 2
    skeleton, image, initrd, out = sys.argv[1:5]
    sk = open(skeleton, "rb").read()
    if sk[:8] != b"ANDROID!":
        raise SystemExit("skeleton is not an Android boot image")
    page = struct.unpack_from("<I", sk, 36)[0]
    hv = struct.unpack_from("<I", sk, 40)[0]
    if hv != 2:
        raise SystemExit(f"expected boot header v2, got {hv}")
    ks, rs, ss = (struct.unpack_from("<I", sk, o)[0] for o in (8, 16, 24))
    dtb_size = struct.unpack_from("<I", sk, DTB_SIZE_OFF)[0]
    if dtb_size == 0:
        raise SystemExit("skeleton has no dtb_size (not a v2 boot image?)")
    dtb_addr = struct.unpack_from("<Q", sk, DTB_SIZE_OFF + 4)[0]
    rd_size = struct.unpack_from("<I", sk, 1632)[0]  # recovery_dtbo_size
    tail_off = page + pages(ks, page) + pages(rs, page) + pages(ss, page) + pages(rd_size, page)
    tail_len = pages(dtb_size, page)
    tail = sk[tail_off:tail_off + tail_len]
    if tail[:4] != b"\xd0\x0d\xfe\xed":
        raise SystemExit("DTB magic not found at the computed tail offset")
    if len(tail) != tail_len:
        raise SystemExit("skeleton truncated before the vendor DTB")

    kernel = open(image, "rb").read()
    ramdisk = open(initrd, "rb").read()
    if kernel[:4] == b"\x1f\x8b\x08" or kernel[:4] == b"\x28\xb5\x2f\xfd":
        pass  # Image.gz is what ABL expects on this board
    head = bytearray(sk[:page])
    struct.pack_into("<I", head, 8, len(kernel))
    struct.pack_into("<I", head, 16, len(ramdisk))

    cmdline = bytes(head[64:576]).split(b"\0")[0]
    if b"console=ttyGS0" not in cmdline:
        cmdline += b" console=ttyGS0"
    if len(cmdline) >= 512:
        raise SystemExit("cmdline does not fit in 512 bytes")
    head[64:576] = cmdline.ljust(512, b"\0")

    buf = bytearray(head)
    buf += kernel + b"\0" * (pages(len(kernel), page) - len(kernel))
    buf += ramdisk + b"\0" * (pages(len(ramdisk), page) - len(ramdisk))
    buf += tail
    if len(buf) % page:
        buf += b"\0" * (page - len(buf) % page)
    with open(out, "wb") as f:
        f.write(buf)
    print(f"{out}: kernel {len(kernel)} ramdisk {len(ramdisk)} page {page} "
          f"dtb {dtb_size} (padded {tail_len}) dtb_addr {dtb_addr:#x} total {len(buf)}")
    print(f"  cmdline ({len(cmdline)} bytes): {cmdline.decode('ascii', 'replace')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
