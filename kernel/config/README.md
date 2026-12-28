# Kernel config

Only **`y700-rb2.config`** is the official configuration for the current
**Y700 Recovery Baseline 2 (YRB2) / r8** release. It is the exact
`olddefconfig`-resolved configuration used to build r8, including
`CONFIG_LOCALVERSION="-y700-rb2"`.

The old `y700-abl-lean.config`, `y700-display.config`,
`y700-old-display-prev.config`, and `y700-old-26patch.config` files are
historical and were removed. They can be recovered from git history, but
must not be used to build the current kernel: `olddefconfig` changes LTO,
DVB/media tuner, SQUASHFS, and several other options relative to the old
lean config (see `docs/patch-config-audit.md`).

Build with `scripts/build_boot.sh` or copy this file to `.config` and run
`make ARCH=arm64 LLVM=1 O=<build-dir> olddefconfig` followed by the DTB and
Image targets. Always pass `LOCALVERSION=` to `make`; otherwise uname may
append `+`.
