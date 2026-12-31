# Kernel config

Only **`y700-r15.config`** is the official configuration for the current
**Y700 r15** release. It is the exact
`olddefconfig`-resolved configuration used to build r15, including
`CONFIG_LOCALVERSION="-y700-r15"`, `CONFIG_FUSE_FS=y` (FUSE built in),
`CONFIG_DEBUG_INFO_NONE=y`,
`# CONFIG_DEBUG_INFO is not set`, and `# CONFIG_DEBUG_FS is not set`.
The build retains `CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y` and ThinLTO;
it is not an O3/PGO/BOLT build.

The r15 build additionally uses the CPU ISA flags from
`scripts/build_boot.sh` (`Y700_KCFLAGS`):
`-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics`.
Both the Cortex-A77 and Cortex-A55 clusters report these features;
the Cortex-A77-specific `-mtune=cortex-a77` experiment was rejected
after it regressed CPU7 syscall paths.

The r15 config also reduces `CONFIG_NR_CPUS` from 512 to 8 (the board has
8 CPUs), disables `CONFIG_KALLSYMS_ALL` while keeping `CONFIG_KALLSYMS` for
stack traces, and enables `CONFIG_SECURITY_LANDLOCK=y` (with its
`CONFIG_SECURITY_NETWORK`/`CONFIG_SECURITY_PATH` dependencies) so userspace
file-indexing sandboxes can use Landlock.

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
