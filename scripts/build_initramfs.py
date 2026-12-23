#!/usr/bin/env python3
"""Build the minimal Y700 initramfs.

Contents are intentionally tiny: a static init compiled from
kernel/initramfs/init.c and only the firmware blobs requested by built-in
drivers before the root filesystem is available.

Usage:
  python3 scripts/build_initramfs.py --fw-dir /path/to/firmware \\
      [--cc aarch64-linux-gnu-gcc] --out work/y700-initramfs-min.cpio.gz
"""
import argparse
import gzip
import hashlib
import os
import pathlib
import struct
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
INIT_C = ROOT / "kernel" / "initramfs" / "init.c"
FIRMWARE = [
    ("novatek/nt36523.bin", 0o644),
    ("qcom/a650_gmu.bin", 0o644),
    ("qcom/a650_sqe.fw", 0o644),
    ("qcom/sm8250/a650_zap.mbn", 0o644),
    # Built-in remoteproc loads ADSP before the rootfs is mounted (audio).
    ("qcom/sm8250/adsp.mbn", 0o644),
    # SLPI hosts the sensor core; CDSP is used by camera/compute. Both are
    # brought up before switch_root, so their firmware must live here.
    ("qcom/sm8250/slpi.mbn", 0o644),
    ("qcom/sm8250/cdsp.mbn", 0o644),
    # IRIS requests the Venus firmware on first open; keep it here as well so
    # the decoder also works before (or without) the rootfs copy.
    ("qcom/sm8250/venus.mbn", 0o644),
    # Built-in hci_qca needs the Bluetooth firmware early.
    ("qca/htbtfw20.tlv", 0o644),
    ("qca/htnv20.bin", 0o644),
    # Built-in ath11k_pci loads these during PCIe probe.
    ("ath11k/QCA6390/hw2.0/amss.bin", 0o644),
    ("ath11k/QCA6390/hw2.0/m3.bin", 0o644),
    ("ath11k/QCA6390/hw2.0/board-2.bin", 0o644),
    # Regulatory database is requested during early boot, before switch_root.
    ("regulatory.db", 0o644),
    ("regulatory.db.p7s", 0o644),
]


def newc_entry(name: str, mode: int, data: bytes, ino: int, nlink: int) -> bytes:
    name_b = name.encode() + b"\0"
    hdr = (
        b"070701"
        + f"{ino:08x}".encode()
        + f"{mode:08x}".encode()
        + b"00000000"  # uid
        + b"00000000"  # gid
        + f"{nlink:08x}".encode()
        + b"00000000"  # mtime
        + f"{len(data):08x}".encode()
        + b"00000000"  # devmajor
        + b"00000000"  # devminor
        + b"00000000"  # rdevmajor
        + b"00000000"  # rdevminor
        + f"{len(name_b):08x}".encode()
        + b"00000000"  # check
    )
    assert len(hdr) == 110
    out = hdr + name_b
    out += b"\0" * ((-len(out)) % 4)
    out += data
    out += b"\0" * ((-len(out)) % 4)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fw-dir", required=True, type=pathlib.Path,
                    help="directory containing qcom/ and novatek/ firmware")
    ap.add_argument("--cc", default=os.environ.get("CC", "aarch64-linux-gnu-gcc"))
    ap.add_argument("--out", required=True, type=pathlib.Path)
    args = ap.parse_args()

    for rel, _ in FIRMWARE:
        p = args.fw_dir / rel
        if not p.is_file():
            raise SystemExit(f"missing firmware: {p}")

    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="y700-init-") as td:
        init_bin = pathlib.Path(td) / "init"
        cmd = [
            args.cc, "-static", "-Os", "-s",
            "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
            "-Wall", "-Wextra", "-Werror", "-o", str(init_bin), str(INIT_C),
        ]
        subprocess.run(cmd, check=True)
        init_data = init_bin.read_bytes()

    entries = [
        (".", 0o040755, b"", 2),
        ("dev", 0o040755, b"", 2),
        ("init", 0o100755, init_data, 1),
        ("lib", 0o040755, b"", 2),
        ("lib/firmware", 0o040755, b"", 2),
        ("lib/firmware/novatek", 0o040755, b"", 2),
        ("lib/firmware/novatek/nt36523.bin", 0o100644,
         (args.fw_dir / "novatek/nt36523.bin").read_bytes(), 1),
        ("lib/firmware/qcom", 0o040755, b"", 2),
        ("lib/firmware/qcom/a650_gmu.bin", 0o100644,
         (args.fw_dir / "qcom/a650_gmu.bin").read_bytes(), 1),
        ("lib/firmware/qcom/a650_sqe.fw", 0o100644,
         (args.fw_dir / "qcom/a650_sqe.fw").read_bytes(), 1),
        ("lib/firmware/qcom/sm8250", 0o040755, b"", 2),
        ("lib/firmware/qcom/sm8250/a650_zap.mbn", 0o100644,
         (args.fw_dir / "qcom/sm8250/a650_zap.mbn").read_bytes(), 1),
        ("lib/firmware/qcom/sm8250/adsp.mbn", 0o100644,
         (args.fw_dir / "qcom/sm8250/adsp.mbn").read_bytes(), 1),
        ("lib/firmware/qcom/sm8250/slpi.mbn", 0o100644,
         (args.fw_dir / "qcom/sm8250/slpi.mbn").read_bytes(), 1),
        ("lib/firmware/qcom/sm8250/cdsp.mbn", 0o100644,
         (args.fw_dir / "qcom/sm8250/cdsp.mbn").read_bytes(), 1),
        ("lib/firmware/qcom/sm8250/venus.mbn", 0o100644,
         (args.fw_dir / "qcom/sm8250/venus.mbn").read_bytes(), 1),
        ("lib/firmware/qca", 0o040755, b"", 2),
        ("lib/firmware/qca/htbtfw20.tlv", 0o100644,
         (args.fw_dir / "qca/htbtfw20.tlv").read_bytes(), 1),
        ("lib/firmware/qca/htnv20.bin", 0o100644,
         (args.fw_dir / "qca/htnv20.bin").read_bytes(), 1),
        ("lib/firmware/ath11k", 0o040755, b"", 2),
        ("lib/firmware/ath11k/QCA6390", 0o040755, b"", 2),
        ("lib/firmware/ath11k/QCA6390/hw2.0", 0o040755, b"", 2),
        ("lib/firmware/ath11k/QCA6390/hw2.0/amss.bin", 0o100644,
         (args.fw_dir / "ath11k/QCA6390/hw2.0/amss.bin").read_bytes(), 1),
        ("lib/firmware/ath11k/QCA6390/hw2.0/m3.bin", 0o100644,
         (args.fw_dir / "ath11k/QCA6390/hw2.0/m3.bin").read_bytes(), 1),
        ("lib/firmware/ath11k/QCA6390/hw2.0/board-2.bin", 0o100644,
         (args.fw_dir / "ath11k/QCA6390/hw2.0/board-2.bin").read_bytes(), 1),
        ("lib/firmware/regulatory.db", 0o100644,
         (args.fw_dir / "regulatory.db").read_bytes(), 1),
        ("lib/firmware/regulatory.db.p7s", 0o100644,
         (args.fw_dir / "regulatory.db.p7s").read_bytes(), 1),
        ("proc", 0o040755, b"", 2),
        ("run", 0o040755, b"", 2),
        ("sys", 0o040755, b"", 2),
        ("sysroot", 0o040755, b"", 2),
    ]
    archive = bytearray()
    for ino, (name, mode, data, nlink) in enumerate(entries, 1):
        archive += newc_entry(name, mode, data, ino, nlink)
    archive += newc_entry("TRAILER!!!", 0, b"", 0, 1)
    gz = gzip.compress(bytes(archive), compresslevel=9, mtime=0)
    args.out.write_bytes(gz)
    print(f"{args.out}: {len(gz)} bytes, {len(archive)} uncompressed, "
          f"{len(entries)} entries, sha256={hashlib.sha256(gz).hexdigest()}")
    for name, mode, data, _ in entries:
        print(f"  {mode:06o} {len(data):8d} {name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
