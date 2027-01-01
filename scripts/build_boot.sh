#!/usr/bin/env bash
# Build the Y700 ABL-DTB lean boot image inside WSL.
#
# Required environment/paths:
#   Y700_ROOT   local build workspace (default $HOME/y700)
#   KERNEL_DIR  Linux tree (default $Y700_ROOT/linux)
#   BUILD_DIR   O= build dir (default $KERNEL_DIR/build-r15)
#   FW_DIR      directory with the four firmware blobs (default $Y700_ROOT/initramfs-fw)
#   STOCK_BOOT  stock v2 boot skeleton (default /mnt/d/GitHub/Y700/downloads/ota361/extracted/boot.img)
#   OUT_DIR     output directory (default $Y700_ROOT)
#   BOOT_RELEASE release suffix used for output file names (default r15.8)
#   REPO        this repository as seen from WSL (default /mnt/d/GitHub/Y700)
set -euo pipefail

Y700_ROOT=${Y700_ROOT:-$HOME/y700}
KERNEL_DIR=${KERNEL_DIR:-$Y700_ROOT/linux}
BUILD_DIR=${BUILD_DIR:-$KERNEL_DIR/build-r15}
FW_DIR=${FW_DIR:-$Y700_ROOT/initramfs-fw}
STOCK_BOOT=${STOCK_BOOT:-/mnt/d/GitHub/Y700/downloads/ota361/extracted/boot.img}
OUT_DIR=${OUT_DIR:-$Y700_ROOT}
BOOT_RELEASE=${BOOT_RELEASE:-r15.8}
REPO=${REPO:-/mnt/d/GitHub/Y700}
export PATH=/usr/lib/llvm-23/bin:/usr/bin:/bin:/usr/sbin:/sbin
Y700_CMDLINE_EXTRA=${Y700_CMDLINE_EXTRA:-"qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1 pcie_port_pm=force fw_devlink.sync_state=timeout"}
export Y700_CMDLINE_EXTRA
# Keep the kernel at -O2 (CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE) and enable the
# ARMv8.2 features common to both the Cortex-A77 and Cortex-A55 clusters.
Y700_KCFLAGS=${Y700_KCFLAGS:-"-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics"}

mkdir -p "$OUT_DIR" "$BUILD_DIR"
cp "$REPO/kernel/config/y700-r15.config" "$BUILD_DIR/.config"
make -C "$KERNEL_DIR" ARCH=arm64 LLVM=1 O="$BUILD_DIR" olddefconfig
make -C "$KERNEL_DIR" ARCH=arm64 LLVM=1 O="$BUILD_DIR" DTC_FLAGS=-@ \
    -j"$(nproc)" qcom/sm8250-lenovo-tb9707f.dtb
make -C "$KERNEL_DIR" ARCH=arm64 LLVM=1 O="$BUILD_DIR" \
    KCFLAGS="$Y700_KCFLAGS" LOCALVERSION= \
    -j"$(nproc)" Image

DTB="$BUILD_DIR/arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.dtb"
IMAGE="$BUILD_DIR/arch/arm64/boot/Image"
python3 "$REPO/scripts/wrap_image.py" "$IMAGE" "$OUT_DIR/Image-7.3.11-r15.wrapped"
mv "$OUT_DIR/Image-7.3.11-r15.wrapped" "$OUT_DIR/Image-7.3.11-${BOOT_RELEASE}.wrapped"
gzip -9 -n -c "$OUT_DIR/Image-7.3.11-${BOOT_RELEASE}.wrapped" > "$OUT_DIR/Image-7.3.11-${BOOT_RELEASE}.gz"
python3 "$REPO/scripts/build_initramfs.py" --fw-dir "$FW_DIR" \
    --out "$OUT_DIR/y700-initramfs-next.cpio.gz"
python3 "$REPO/scripts/pack_boot.py" "$STOCK_BOOT" \
    "$OUT_DIR/Image-7.3.11-${BOOT_RELEASE}.gz" "$OUT_DIR/y700-initramfs-next.cpio.gz" \
    "$DTB" "$OUT_DIR/boot-y700-7.3.11-${BOOT_RELEASE}.img"
sha256sum "$OUT_DIR/boot-y700-7.3.11-${BOOT_RELEASE}.img" \
    "$OUT_DIR/Image-7.3.11-${BOOT_RELEASE}.gz" "$OUT_DIR/y700-initramfs-next.cpio.gz" "$DTB"
