# Y700 TB-9707F 从 0 到完整系统构建操作手册

> 目标：从干净主机重建 **Y700 r15** 的可启动 Linux 7.3.11-y700-r15 + Ubuntu 26.04.1 ARM64 系统。
>
> **2027-01-01 r15.8 维护更新**：当前正式 boot 为
> `artifacts/boot/boot-y700-7.3.11-r15.8.img`（SHA256
> `0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`），内核 uname
> `7.3.11-y700-r15 #3`，源码 branch/tag `y700-7.3.11-r15.8`（commit
> `d651c8c3eb59`），有效补丁 121 个（新增 0134）。r15.8 仍使用唯一配置
> `kernel/config/y700-r15.config`，下文 r15 的配置/固件/构建流程继续适用；下文出现的
> r15 镜像、SHA 和 uname `#1` 为 r15 基线历史值。r15.8 的 initramfs 还支持
> `androidboot.mode=charger` 文本充电模式。
> 适用硬件：Lenovo Legion Y700 Gen1（TB-9707F，SM8250-AC，12GB RAM，256GB UFS，已解锁 bootloader）。
> 安全红线、分区边界和硬件参数规则见 [safety.md](safety.md)；时间线与失败记录见 [status.md](status.md)。

## 0. 最终交付物与版本

| 项目 | 当前正式值 |
|---|---|
| 正式名称 | **Y700 r15** |
| 正式版本 tag | `y700-7.3.11-r15` |
| 收尾 tag | 无；r15 为当前正式版 |
| 内核源码基线 / commit | `y700-7.3.11-r15` / `dccc9f0bb5a8d74fba6846bc4c3d00bc370b02b0`（父 `442109fafbd0` = r14 内核基线） |
| 内核 uname | `7.3.11-y700-r15 #1` |
| 唯一正式配置 | `kernel/config/y700-r15.config` |
| 正式补丁 | 120 个有效补丁：0001–0048 基础 46、0049–0094 项目 35、0095–0119 吸收 25、0120–0130 Shio 深审吸收 11、0131–0133 r15 dmesg 修复 3；9 个历史归档在 `patches/historical/`；详见 [patches/README.md](../patches/README.md) |
| Boot 镜像 | `artifacts/boot/boot-y700-7.3.11-r15.img`，31,510,528 B，SHA256 `1474445a8d8ab5e6d5a99f4657a60aaad9b6897ee35e26cf77af4e056b62c9f4` |
| Image gz SHA256 | `ce6baa80a96de26192893a8938fa1300182d989e488a6427a420f77c00d17dcc` |
| 上一正式版（保留回退） | r14 `y700-7.3.11-r14`，uname `7.3.11-y700-r14 #1`，boot SHA256 `62b1c877819c707f4fcf5d01b729450f7e2cd28519abb55cd07f70bfff711ab4` |
| 安全回退基线 | `y700-7.3.10-s2idle-baseline`，kernel #164，`artifacts/boot/boot-y700-7.3.10-s2idleb1.img` |

r15 在 r14 基础上完成 dmesg/journal 彻底审计与启动优化：修复 DSI/FastRPC/rx_macro
三类告警，`NR_CPUS=8`、关闭 `KALLSYMS_ALL`、启用 `LANDLOCK`，清理 FUSE/sysctl/cron/
SCSI/蓝牙目录 journal 告警，并关闭 CS35L45 启动 DSP 预加载（首次播放再加载）。测试镜像最好启动
4.471 s（正式首次 6.409 s，受 GDM greeter/NetworkManager 并行波动影响；
`graphical.target` 2.79–3.46 s userspace），Slab 减少约 37 MB。

r14 历史：在 r13 基础上完成 ShioUmiusi/TB-9707F_Mainline 全部 70 个补丁的源码级深审，
新增 11 个维护补丁（0120–0130）：GPU BCM 的 OPP/interconnect DTS 前提、camcc
runtime PM、Iris Gen1 编码器 profile/level 越界/时间戳/crop/QP 修复、CS35L45
preload clear、SoundWire IRQ trigger/hclk 检查、q6core 假 ready、q6afe vote handle、
q6asm prepare 回滚、q6afe-dai shutdown 顺序、双 CS35L45 codec 配置、FastRPC
buffer/device 生命周期和 qcom_pas_stop 失败保护。r13 的 25 个社区/上游补丁、r12
的 FUSE 内建/PipeWire/QQM 规则继续保留。构建保持 O2 + ThinLTO，并启用
`-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics`（不使用会回退的
`-mtune=cortex-a77`）。详细测试见 [shio-review-2027-01-01.md](shio-review-2027-01-01.md)
与 [community-2027-01-01.md](community-2027-01-01.md)。

## 1. 主机准备

- Windows 工作区：`D:\GitHub\Y700`。
- WSL1（Ubuntu 26.04）：`wsl.exe -d Ubuntu-26.04 -u root -- bash ...`。
- 内核源码必须放在 **ext4 路径**（例如 `/home/<user>/y700/linux`），不要放 `/mnt/d` 的 NTFS。
- 工具：`clang-23` / `lld`（`/usr/lib/llvm-23/bin`）、`make`、`bc`、`bison`、`flex`、
  `libssl-dev`、`libelf-dev`、`aarch64-linux-gnu-gcc`、Python3、`gzip`、`xz`、`7z`、
  `adb`/`fastboot`（仅必要时）、`paramiko`（SSH 辅助）、`qbootctl`（设备端）。
- 外部输入（不提交仓库）：
  - 原厂 OTA 的 `boot.img`（pack 骨架）及 vendor 固件；
  - 四个/多个 initramfs 固件文件（见 §5）；
  - Ubuntu 26.04.1 ARM64 cloud rootfs（校验 SHA256）；
  - 设备 root SSH key（只保存在本机/密码管理器，不写文档）；
  - 真实设备连接信息（IP/用户名/密码不写文档，使用 `<IP>` 占位符）。
- 设备必须保持 bootloader 解锁；**不要重新上锁**。

## 2. 源码、分支与补丁

> **8 KiB 截断事故警告**：不要用 Windows 管道/命令替换/`subprocess` 捕获
> `git format-patch` 的大输出。r9 刷新时 5 个 patch 在 8192 字节处被截断。
> 必须在 WSL 内直接重定向到文件，并逐个 `wc -c`、`cmp`、`git apply --check` 校验。
> 详见 [status.md](status.md) 的“r9 patch 导出截断修复”和 [AGENTS.md](../AGENTS.md) 顶部红线。

上游基线是 Linux **v7.3.11**（`ea5adf2e9e93`）。当前 `patches/` 已重整为 **106 个有效
补丁 + 9 个历史归档**；`patches/historical/` 中的失败实验/已撤回方案不参与当前构建。
**以最终分支/标签为唯一权威**：

```bash
# WSL 内核树
cd /home/<user>/y700/linux
git fetch --all --tags
git checkout y700-7.3.11-r15               # r15 正式内核源码
git log --oneline -3
# 应看到 442109fafbd0 remoteproc: qcom_q6v5_pas: keep mappings on shutdown failure
#          8b14ce0f5340 misc: fastrpc: keep DMA handle and device reference across teardown
#          8211ba0e13c9 ASoC: qcom: sm8250: configure all codec DAIs and clean up jack
```

- 上游 ShioUmiusi 编号 patch：`0001–0048`，46 个有效；**0019、0027 已归档**（0019 为
  qcom_smbx SMB5 写路径，硬件安全上跳过；0027 已被 v7.3.11 上游等价修复）。
- 我方 Y700 编号 patch：`0049–0094`，35 个有效（`0070–0075`、`0091` 已归档；
  `0089a`/`0089b` 分别对应固件重载与 0xFE 复位）。`0092` 的重复 `set_drvdata` 与
  源文件 mode 清理仍在正式树中，因此保留；`0091` 的 DRM display-only recovery 已
  被 0093 双 DSI 命令广播取代并移除。
- 本轮吸收：`0095–0119`，25 个上游/社区补丁，详见 [patches/README.md](../patches/README.md)。
- r14 历史吸收：`0120–0130`，11 个 Shio 补丁/子集，详见
  [shio-review-2027-01-01.md](shio-review-2027-01-01.md)。
- **0028 必须是干净 v4**：commit `809f5847d`（不是带 T5 诊断的 `25b6e178b`，也不是
  早期 v1 `4e895c4f6`）；当前 `patches/0028-...patch` 已更新为该 v4 内容。上游没有
  查到 v5；若未来上游发布新版，先审计再更新。
- r11 已移除 `include/linux/soc/qcom/msm_kms_recovery.h`、`msm_kms_recover_display()`
  及 touch recovery 调用；不要重新加入正式镜像。
- 如果要从零重放：用 `git am` 按最终分支的提交顺序应用有效 patch；不要应用
  `patches/historical/` 中的失败/撤回项，不要用旧的 0076/0077/0085 方案。完成后用
  `git diff y700-7.3.11-r15` 校验树（应为空）。120 个有效补丁的 patch-id 均已核对
  与最终树中的提交匹配。
- 补丁作者规则见 [AGENTS.md](../AGENTS.md)：新增/修改 patch 的作者/SoB 必须 River Zhou；
  上游原样 patch 保留原作者。

## 3. 唯一正式配置

- **只使用** `kernel/config/y700-r15.config`；旧 `y700-r14.config`、`y700-r13.config`、`y700-r12.config`、`y700-abl-lean.config`、
  `y700-display.config`、`y700-old-display-prev.config`、`y700-old-26patch.config`
  已从仓库删除（git 历史可查）。不要再创建并行“官方配置”。
- 关键项：`CONFIG_LOCALVERSION="-y700-r15"`、`CONFIG_FUSE_FS=y`、`CONFIG_NR_CPUS=8`、`# CONFIG_KALLSYMS_ALL is not set`、`CONFIG_SECURITY_LANDLOCK=y`、`CONFIG_LOCALVERSION_AUTO` 未设、
  `CONFIG_MODULES=y`、`CONFIG_DRM_MSM_KMS=y`、`CONFIG_TOUCHSCREEN_NT36523_SPI=y`、
  `CONFIG_QCOM_FASTRPC=y`、`CONFIG_VIDEO_QCOM_IRIS=y`、`# CONFIG_VIDEO_QCOM_VENUS is not set`、
  `CONFIG_CHARGER_QCOM_PM8150B=y`、`CONFIG_VIDEO_Y700_CAMERA=y`、
  `CONFIG_VIDEO_QCOM_CAMSS=y`、`CONFIG_SM_CAMCC_8250=y`、`CONFIG_I2C_QCOM_CCI=y`。
- 最终配置是 r15 实际 `olddefconfig` 后的 `.config`（在 r14 配置基础上调整 NR_CPUS/KALLSYMS_ALL/LANDLOCK）；不要仅把旧 lean 配置改
  `LOCALVERSION` 后直接构建，因为 `olddefconfig` 会改变 LTO、DVB/media tuner、
  SQUASHFS 等 35 项（详见 [patch-config-audit.md](patch-config-audit.md)）。
- 不要打开 `CONFIG_CHARGER_QCOM_PM8150B` 的写参数之外的未知选项；默认只读，只有
  boot cmdline 的 `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`
  才启用 stock 写路径。正式 r15 还带 `pcie_port_pm=force fw_devlink.sync_state=timeout`
  用于 PCIe D3cold/sync_state。

## 4. 内核构建

在 WSL 中，推荐使用 tracked 脚本：

```bash
export Y700_ROOT=/home/<user>/y700
export KERNEL_DIR=$Y700_ROOT/linux
export BUILD_DIR=$KERNEL_DIR/build-r15
export FW_DIR=$Y700_ROOT/initramfs-fw
export OUT_DIR=$Y700_ROOT
export REPO=/mnt/d/GitHub/Y700
bash "$REPO/scripts/build_boot.sh"
```

脚本会：复制唯一正式配置 → `olddefconfig` → 构建
`qcom/sm8250-lenovo-tb9707f.dtb`（`DTC_FLAGS=-@`）→ `Image`（`LOCALVERSION=`）→
wrap/gzip → `build_initramfs.py` → `pack_boot.py`。脚本已内置：

```bash
Y700_CMDLINE_EXTRA="qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1 pcie_port_pm=force fw_devlink.sync_state=timeout"
Y700_KCFLAGS="-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics"
```

手工等价命令：

```bash
cd "$KERNEL_DIR"
cp "$REPO/kernel/config/y700-r15.config" "$BUILD_DIR/.config"
make ARCH=arm64 LLVM=1 O="$BUILD_DIR" olddefconfig
make ARCH=arm64 LLVM=1 O="$BUILD_DIR" DTC_FLAGS=-@ -j"$(nproc)" \
     qcom/sm8250-lenovo-tb9707f.dtb
make ARCH=arm64 LLVM=1 O="$BUILD_DIR" KCFLAGS="$Y700_KCFLAGS" LOCALVERSION= -j"$(nproc)" Image
```

构建后检查：

```bash
grep '^CONFIG_LOCALVERSION' "$BUILD_DIR/.config"       # -y700-r15
grep -E '^CONFIG_DRM_MSM_KMS|^CONFIG_TOUCHSCREEN_NT36523_SPI' "$BUILD_DIR/.config"
sha256sum "$BUILD_DIR/arch/arm64/boot/Image"
```

r15 参考 Image gz SHA256：`ce6baa80a96de26192893a8938fa1300182d989e488a6427a420f77c00d17dcc`。
构建时间和路径会改变 Image 的绝对 hash；以 boot 镜像的 SHA 作为发布校验。若需要与
r15 字节完全一致，使用同一个编译器/配置/源码和同一 pack 流程，并核对 `uname -a` 的
`7.3.11-y700-r15 #1` 与构建时间。

## 5. Initramfs 与固件

`scripts/build_initramfs.py` 从 `FW_DIR` 打包以下文件（全部是原厂固件，不提交 Git）：

```
novatek/nt36523.bin
qcom/a650_gmu.bin
qcom/a650_sqe.fw
qcom/sm8250/a650_zap.mbn
qcom/sm8250/adsp.mbn
qcom/sm8250/slpi.mbn
qcom/sm8250/cdsp.mbn
qcom/sm8250/venus.mbn
qca/htbtfw20.tlv
qca/htnv20.bin
ath11k/QCA6390/hw2.0/amss.bin
ath11k/QCA6390/hw2.0/m3.bin
ath11k/QCA6390/hw2.0/board-2.bin
regulatory.db
regulatory.db.p7s
```

- 固件来源：原厂 OTA 的 `vendor.img`/`vendor_boot.img`/`modem.img` 等（按
  [status.md](status.md) 的提取记录；不要把真实路径/设备序列号写入文档）。
- 缺任何一个都会在 `build_initramfs.py` 阶段报 `missing firmware`，必须补齐后再 pack。
- 生成文件名为 `y700-initramfs-next.cpio.gz`（与 r15 打包一致）；不要使用旧
  `y700-initramfs-min.cpio.gz`（旧版只有 392KB，不含完整固件）。
- 最终 pack 需要 stock `boot.img` 骨架；`pack_boot.py` 会把 kernel、initramfs、DTB、
  cmdline 合成 boot image。没有 `Y700_CMDLINE_EXTRA` 时充电驱动保持只读，且与正式
  r15 的 cmdline 不一致。

## 6. 根文件系统（Ubuntu 26.04.1 ARM64）

详细历史步骤见 [ubuntu-install.md](ubuntu-install.md)，关键点：

1. 取得官方 Ubuntu 26.04.1 ARM64 cloud rootfs，先校验 SHA256；解压到 ext4 工作目录
   （不要放 NTFS）。
2. 配置 hostname、`/etc/fstab`（ext4 label）、`/etc/systemd/network`（USB/局域网）、
   预生成 SSH host keys、root authorized key、禁用 cloud-init、按需 mask 无用服务。
   **真实用户名/密码/IP/MAC/密钥不写入仓库**。
3. 生成 ext4 根镜像（或按设备现有 `/dev/sda18` 分区处理）：
   - 目标 userdata 分区是 `/dev/sda18`（约 244GB）；写入前确认分区大小和 label；
   - `mkfs.ext4 -L y700-tablet` / `e2fsck -fn`；
   - 用 initramfs 救援模式或 `dd` 写入，之后 `resize2fs` 扩到全分区。
4. 首次启动：initramfs 挂 `/dev/sda18` → `switch_root` 到 Ubuntu systemd；登录后
   安装/配置 GNOME、音频、传感器、相机、qbootctl 等（见 §8）。
5. 若 SSH 失败，先查 host keys 和 `sshd` 服务；不要用真实凭据做仓库示例。

## 7. 刷机、启动与回滚

- **只写 `boot_a`**。禁止写 `boot_b`、`dtbo`、`vbmeta`、`xbl/abl/tz`、`modem` 等。
- 方式 A（设备可 SSH）：把 `boot-y700-7.3.11-r15.img` 上传到设备临时目录，核对 SHA，
  `dd` 到 boot_a 分区，回读 SHA，重启。
- 方式 B（fastboot）：`fastboot flash boot_a boot-y700-7.3.11-r15.img`（仅 boot_a；
  使用 Python subprocess 超时，避免僵尸 fastboot）。
- 刷完等待 **30–35 秒**，核对：

```bash
uname -a
# Linux y700-tablet 7.3.11-y700-r15 #1 ... aarch64 GNU/Linux
uptime
cat /sys/class/drm/card0-DSI-1/dpms     # On
cat /sys/class/backlight/ktz8866-backlight/brightness
ls /sys/kernel/debug/nvt_adbg_dump      # 必须 No such file
systemctl list-units --type=service --state=active 'y700-a-*' --no-legend
```

- 回退：只刷 `artifacts/boot/boot-y700-7.3.10-s2idleb1.img`（#164 安全基线）或 r7；
  不要写 boot_b。若 boot 卡住、SSH/COM 无响应，让用户长按电源约 10–15 秒强制重启，
  再确认 uname；不要把等待 SSH 误判为硬件损坏。

## 8. 用户态系统配置

按需参考：
- [ubuntu-install.md](ubuntu-install.md)：rootfs、SSH、GDM、首次启动；
- [audio-design-goals.md](audio-design-goals.md)：PipeWire/CS35L45/WCD9385；
- [sensors-video.md](sensors-video.md)：SLPI、iio-sensor-proxy、IRIS/VA-API；
- [camera-bringup.md](camera-bringup.md)、`rootfs/camera/README.md`：相机驱动/应用；
- [charging.md](charging.md)：PM8150B stock policy 与安全边界；
- `rootfs/sensors/README.md`、`rootfs/gdm/monitors.xml`：传感器服务与原生旋转；
- [power-suspend-chinese.md](power-suspend-chinese.md)：桌面/中文环境（仅 §1–6 当前，
  休眠历史以本手册与 porting-lessons 为准）。

中文字体与输入法使用发行版默认配置：`zh_CN.UTF-8`，安装
`language-pack-zh-hans`、`language-pack-gnome-zh-hans`、`fonts-noto-cjk`/
`fonts-noto-cjk-extra`；可选 `fonts-wqy-microhei`/`fonts-wqy-zenhei`/
`fonts-arphic-ukai`/`fonts-arphic-uming`。不添加自定义 fontconfig 99 规则；
GNOME 输入源为 `xkb us` + `ibus libpinyin`。TMOG 使用原版 AppImage，
`settings.json` 仅设 `applicationLanguage=en`，不要修改 AppImage 或字体。

不要恢复已删除的 autorotate helper、Phosh、旧 vendor 写充电参数或未经核对的电压/电流。

## 9. 首次启动验收清单

- [ ] `uname -a` 为 `7.3.11-y700-r15 #1`（不是旧 #164/r7）。
- [ ] `CONFIG_FUSE_FS=y`，`/dev/fuse` 存在且不依赖 `fuse.ko`；AppImage 直接运行验证通过。
- [ ] PipeWire `clock.min-quantum=2048`；QQM 缓冲规则已安装；44.1/48 kHz 各 60 秒播放 ERR=0。
- [ ] `dpms=On`、亮度可调（r15 生产状态 brightness 1234）、触摸输入设备存在。
- [ ] `/sys/kernel/debug/nvt_adbg_dump` 不存在、无 `nvt_adbg_per_retry`。
- [ ] `dmesg | grep -cE 'WARNING:|Call trace|BUG:|DRM_ERROR|PLL'` = 0（常规启动；
      已知 11 条既有 err/warn 不等于完全无错，见 lessons-learned）。
- [ ] `systemctl --failed` 无系统级失败；无 active `y700-a-*` 测试 unit。
- [ ] `cat /sys/power/mem_sleep` 为 `[s2idle]`；短休眠 sanity：无 `NORMAL_RUN` timeout/WDT，
      无 `A-type display recovery start`（r10 起已移除 recovery），无 DRM error。
- [ ] 音频、WiFi/BT、传感器、相机、视频硬解、充电按各自文档复验。
- [ ] 只写 boot_a；记录最终 Image/boot SHA256 与 tag。

### YRB3/r9 实机验证摘要

- r9 已构建并刷机；用户手工登录后完成 80 轮、6s 间隔、手工电源键唤醒的回归。
  cycle75 一次 A 型 timeout → recovery done；但条纹没有自动恢复，用户第二次唤醒
  （cycle76）才恢复；cycle76–80 正常，WDT0、无 WARNING/DRM_ERROR。
  r9 的正式配置已关闭 `DEBUG_INFO`/`DEBUG_FS`，vmlinux 68M（无 debug sections）。
- r8（7.3.10）此前 20 轮 alarm+5s/sleep3：20 轮完成，1 次 A 型 timeout → 1 次
  `A-type display recovery start/done`，DPMS On，`suspend_stats success=20 fail=0`，
  无 WARNING/Call trace/BUG/DRM_ERROR/PLL；日志 `work/a-type-hw-r8-sanity/`。
- r7/r8 同 recovery 语义两轮 75 轮 stress 共 150 轮、20 次恢复（含 4 次 WDT）全部成功，
  长休眠 3 轮 sanity 通过；r9 只把补丁重放到 7.3.11，未改变恢复语义。
- 当前设备 r9：80 轮回归完成；1 次 A 型 timeout（recovery 后条纹需第二次唤醒才清）；
  亮度 1234，GDM 手工登录。

## 10. 故障排查速查

| 现象 | 处理 |
|---|---|
| 刷机后 SSH 暂不可达 | 等 ≥30–35s；若仍无响应，长按电源 10–15s 强制重启；确认 uname 为新版本 |
| 短休眠后黑屏/WDT | r10 起已移除 YRB3 recovery；确认内核为 r15 且 dmesg 无 `NORMAL_RUN` timeout/WDT；若复现请保留日志并回报 |
| B 型条纹 | 确认 0090/h2 在树（`drm_atomic_helper_resume` reset 在 modeset 锁内）；不要退回旧 panel reinit work |
| 充电协商但不充 | 查 gauge/PM8150B ICL/AICL 状态；重启重新初始化；不要绕过安全参数 |
| 相机偏色/对焦错 | 确认前 GRBG/后 BGGR、AF 路径和 libcamera 参数；不要启用未匹配 vendor CCM |
| 启动卡住 | 只回退 boot_a 到 #164/r7；不要写其它分区；必要时长按电源 |
| 无法复现构建 | 检查唯一配置 `y700-r15.config`、`LOCALVERSION=`、固件清单、WSL ext4 路径、stock boot 骨架 |

## 11. 发布、tag 与双远端

```bash
# 文档仓库
git status
git add ...
git commit -m "release r15: fix dmesg warnings, tune config and speed up boot"
git tag -a y700-7.3.11-r15 -m "Y700 r15: dmesg fixes, config tuning, Landlock and boot optimization"
git push origin master
git push origin refs/tags/y700-7.3.11-r15
git push github master
git push github refs/tags/y700-7.3.11-r15
```

- 内核源码分支/tag：`y700-7.3.11-r15`（`dccc9f0bb5a8d74fba6846bc4c3d00bc370b02b0`）。
- 发布前检查作者、敏感信息、patch 结构、config 只有一份、README/AGENTS 无旧 r7/r6
  当前声明、所有验证日志与 hash 一致。详见 [patch-config-audit.md](patch-config-audit.md)。

## 12. 已知限制

- A 型由 0055 双 DSI 命令广播修复；r9+0055 manual80 80 轮 0 次 timeout/WDT/recovery；
  r10 起已移除 YRB3 recovery。
- 45W PPS 未移植（需 2× SMB1396）；GPS/GNSS 本机无硬件链路。
- GNOME Shell 仍 EGL/GL；GTK4 应用才使用 `GSK_RENDERER=vulkan`。
- 相机 ISP 是用户态/自研软件 ISP；Spectra IPE/BPS/DSP 未接入主线。
- 自动亮度服务当前 disabled；需用户同意才启用。
- 旧配置、旧内部版本号（r7=#71）和失败实验只作历史；不要作为当前构建依据。
