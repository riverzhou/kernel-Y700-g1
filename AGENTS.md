# Y700 (TB-9707F) 工程协作指南 — 给后续 agent

本文件是 `D:\GitHub\Y700` 的操作入口。**先读 README.md、docs/safety.md、docs/status.md。**
时间基准：2026-12-22（Asia/Shanghai）。

## 0. 最高原则（用户明确要求，优先于一切进度）

> **绝对不能把硬件搞坏。** 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数
> 必须逐项与**本机**原厂 DTBO / 官方固件 / 实测证据核对后才能写入；不能从 K40S 或
> 其它 SM8250 机型猜参数；不确定就保持原厂状态或不启用驱动。

具体红线见 `docs/safety.md`。违反红线的“快一点出结果”一律不做。

## 1. 当前状态（2026-12-22 13:33；每次行动前以 docs/status.md 为准）

- 设备：Lenovo Legion Y700 Gen1，**TB-9707F**，SM8250-AC（Snapdragon 870），**12GB RAM**，
  256 GB UFS。本机 `MemTotal` ≈ 11.8 GB（11.53 GiB）。
- Bootloader 已解锁：`fastboot getvar unlocked → yes`；**不要再上锁**。
- **Ubuntu 26.04.1 ARM64 已安装并持久运行**：`/dev/sda18` ext4 rw（初始 4G，已
  `resize2fs` 到 224G）；systemd `running`，0 failed；`/etc/os-release` = 26.04.1 LTS；
  重启后 SSH 重新连入已验证（`uptime -p` 0 minutes）。
- **当前 boot_a = `artifacts/boot/boot-y700-7.3.10-usbnet-gpufw-ttyfix.img`**（30,941,184 B）：
  mainline 7.3.10（Clang 23.1.8，`#6`，13:51:27）+ Shio 48 补丁中的 46 个 + 12GB DTS
  （simplefb disabled、`&mdss_dp` disabled）+ 旧 config + 显示/触摸/typec/USB 网卡/VBUS =y
  + 新 a650 GPU 固件 + ttyGS0 后台修复。
  - 工作构建目录是 **`/home/river/y700/linux/build-oldcfg`**（不要误用 `build/`，那是会 hang 的新 config）。
  - 上一版 `boot-y700-7.3.10-displaycfg4.img` 可回退；旧 config 备份
    `/home/river/y700/build-oldcfg.config.saved`。
- 显示：DRM 成功，`card0-DSI-1 connected 1600x2560`，`msmdrmfb`。
- **GNOME + Wayland + Vulkan 已工作**：`ubuntu-desktop-minimal` + `mesa-vulkan-drivers`
  + `vulkan-tools`；GDM 50.3，普通用户 **y700**（密码 y700；sudo/video/render/input/audio）
  GDM autologin；`loginctl` Type=wayland Active=yes；`gnome-shell --mode=ubuntu` 在跑；
  Vulkan = `Turnip Adreno (TM) 650`（Mesa 26.2.4，API 1.3.354）。root 不能 GDM autologin。
- 访问：
  - PC 直连 USB（RNDIS-first）→ `169.254.42.1`，COM8 ACM；SSH `root@169.254.42.1`，
    key `artifacts/rootfs/y700-root-ed25519`（密码 y700）；`work/ssh_cmd.py "<cmd>"`。
  - **USB 有线网卡（cdc_ncm，enx0826ae3a0ccf，MAC 08:26:ae:3a:0c:cf）**：DHCP=yes；
    用户 DHCP server 固定 **192.168.3.109**，网关 192.168.3.253，DNS 202.96.209.5；
    apt 代理 `http://192.168.3.251:8888`。可 SSH root@192.168.3.109；有外网。
    需 USB hub（带键盘/网卡）；PC 线/以太网卡二选一（USB 角色切换）。
  - 用户提供 USB hub + 键鼠；host 模式与 xhci 已工作。
- qbootctl + `tb9707f-boot-successful.service` 已装且 enabled，slot a Successful:1，
  **重启不会再消耗 retry**（`qbootctl` 查看）。
- **ttyGS0 阻塞修复**：initramfs 在无 USB host 时前台写/打开 /dev/ttyGS0 会阻塞主 init
  （K40S 同坑）。已把 wait/echo/shell 全放后台子 shell；裸启动尚未专门验证。
- 尚未完成：音频/视频/WiFi/BT/传感器/USB-C DP（当前 config 里多为 =m 未加载）；
  新 config 的 16 个早期 initcall 中导致 hang 的选项未定位；IDA MCP 反编尚未做。
  ABL 填 memory 方案（Nioctris：主线 DTB + 自定义 dtbo_a + 去掉内嵌 DTB swap）未实施。
- slot b 的原厂 boot 等仍未动，但 userdata 已被 Linux ext4 覆盖，Android 不再可直接启动。
- 原厂 .361 OTA / .586 QPST firehose loader 已有；.418 QPST 下载可用；历史失败镜像都在
  `artifacts/boot/`，只用于对照。

## 2. 环境与路径

- Windows 工作区：`D:\GitHub\Y700`（本仓库）。Git：`origin` 指向内网 gitlab，`github`
  指向 `https://github.com/riverzhou/kernel-Y700-g1.git`（空仓库，可能稍后推送）。
- WSL1：`wsl.exe -d Ubuntu-26.04 -u root -- bash ...`；内核源码在
  `/home/river/y700/linux`（v7.3.10，分支 `y700-7.3.10`，46 commits），构建在
  `O=build`（Clang）与 `O=build-gcc`（GCC 13）。
- WSL 构建必须用 ext4 路径（/home/river/...），不要用 /mnt/d（NTFS 大小写冲突）。
- WSL 里 git 访问 /mnt/d 的仓库需 `git config --global --add safe.directory '*'`
  （已设）。
- 常用工具：`/c/Users/River/AppData/Local/Android/Sdk/platform-tools/{adb,fastboot}.exe`；
  WSL clang 23 在 `/usr/lib/llvm-23/bin`；aarch64-linux-gnu-gcc 13.3；
  WSL Python3；Windows Python 3.14；7-Zip 在 `C:\Program Files\7-Zip`。
- 外网慢时可用代理 `http://192.168.3.251:8888`（curl `-x`）。lolinet 镜像直连有时快
  有时慢；GitHub release 下载需要代理时再加。
- 关键本地资料：
  - `downloads/ota361/extracted/boot.img` — ZUI 15.0.361 OTA 的 stock boot（v2，4 DTB）
  - `downloads/ota361/extracted/{dtbo,vbmeta,vbmeta_system,modem,bluetooth,dsp,vendor,odm,recovery}.img`
  - `downloads/ota361/fw-mbn/{adsp,cdsp,slpi,venus}.mbn` — pil_squash 拼接好的固件
  - `downloads/ota361/vendor_firmware/firmware/` — 触控/CS35L45/GPU 固件
  - `downloads/firehose/prog_firehose_ddr.elf`（sha1 `09363db802d1f236ce198843cb927ca8ef77dfb9`）
  - `downloads/TB-9707F_ZUI15.0.418_QPST.7z`（下载中，/ .parts 目录）
  - `work/` — 日志、watcher 输出（gitignore）
  - `artifacts/boot/boot-y700-debug.img`（gzip Image 版）与 `boot-y700-debug-raw.img`（raw Image 版）

## 3. 设备访问（关键操作经验）

- **ADB** 在 Android 启动时可用（解锁后曾需要用户重新打开 USB 调试）。序列号 `HA1KDQE6`。
- **fastboot**：`fastboot devices` 应显示 `HA1KDQE6 fastboot`。
  - 进入：先长按电源键约 15 秒强制关机；同时按住「电源键 + 音量加」；振动后松开电源键、
    音量加继续按；出现 FASTBOOT MODE。
  - **橙色警告屏**（“The boot loader is unlocked… PRESS POWER KEY TO CONTINUE”）不是
    fastboot，也不会自动走；必须**短按电源键**继续。用户曾多次把它误认为 fastboot。
  - **超时陷阱**：MSYS `timeout 20 fastboot ...` 经常不会杀掉 Windows 的 fastboot.exe，
    留下 `fastboot.exe getvar current-slot` 僵尸进程占住 USB，后续 `fastboot devices`
    都看不到设备。**用 Python `subprocess.run(..., timeout=...)`（会 kill）**，不要用
    bash 的 timeout 包 fastboot。出问题先 `Get-CimInstance Win32_Process | ? Name -match
    'fastboot'` 清理。
  - `fastboot getvar all` 输出很长，可能超时；逐项 `getvar current-slot` /
    `slot-retry-count:a` / `slot-successful:a` / `slot-unbootable:a` / `unlocked` 更快。
  - `fastboot flash boot_a <img>` 会把 `slot-successful:a` 变成 no；`fastboot set_active a`
    会把 retry 重置为 7（安全，由 ABL 执行）。**不要**用 Linux 的 `qbootctl -s`
    （0.2.2 不会换 GPT type GUID，会搞坏 A/B，需要 EDL 修复）。
  - 当前 `boot_a` 只有 96 MiB（0x6000000）；userdata 0x38DB4D3000。
- **EDL / 9008**：曾观察到 `USB\VID_05C6&PID_9008`（`QUSB_BULK_CID:0412_SN:...`），
  此时 Windows PnP 状态是 Error、没有 COM 口（没有 QDLoader 9008 驱动）。可用 Nioctris
  `y700-ref-nioctris-mainline/tools/edl/{sahara_up.py,firehose.py}` + 上面的 firehose
  loader（需要先让 9008 有 COM 口，装 Qualcomm QDLoader 驱动或走 libusb/WinUSB）。
  EDL 命令会写 flash，**只在目标分区/字节范围核对后使用**。
- 串口/网络调试（计划中）：我们的 initramfs 建 `rndis.usb0` + `acm.usb0` gadget（idVendor
  0x1d6b, idProduct 0x0106, serial `y700-7310-net-first`，MS OS descriptors）。成功时
  Windows 会出现 RNDIS 网卡 + `ttyGS0` 的 COM 口；设备侧 IP 172.16.42.1/24 与
  169.254.42.1/16，telnetd 23，无密码 root shell（仅可信直连 USB）。
- 若刷坏 boot：slot b（原厂 Android）仍在；重试耗尽 ABL 会自动切 b，或 fastboot
  `set_active b`。我们从未写 slot b、vbmeta、dtbo、xbl/abl/tz 等。
- 注意：fastboot 的 `secure boot - yes` 是 SoC 的签名保险丝/引导链 secure boot，
  解锁后仍会显示；unlocked=yes 允许刷自定义 boot（已经刷过多次），不是 hang 原因。

## 4. 内核构建要点

```bash
# WSL1
export PATH=/usr/lib/llvm-23/bin:$PATH
cd /home/river/y700/linux   # branch y700-7.3.10 (v7.3.10 + 46 patches + our DTS)
# 当前可用构建：build-oldcfg/.config（旧 config + 显示/触摸/typec 相关 =y）。
# 备份：/home/river/y700/build-oldcfg.config.saved；新 config 的 build/ 会 hang，勿误用。
make ARCH=arm64 LLVM=1 O=build-oldcfg -j16 qcom/sm8250-lenovo-tb9707f.dtb
cp build-oldcfg/arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.dtb build-oldcfg/arch/arm64/kernel/y700-dtb.dtb
rm -f build-oldcfg/arch/arm64/kernel/y700_dtb.o   # .incbin 无依赖，必须删
make ARCH=arm64 LLVM=1 O=build-oldcfg LOCALVERSION= -j16 Image
# 目前 Image 46409736 B，gzip 后打包为 boot-y700-7.3.10-displaycfg4.img
```

- `arch/arm64/kernel/y700_dtb.S` 的 `.incbin "y700-dtb.dtb"` 是相对 `$O` 目录的；
  改 DTB 后必须复制到 `$O/arch/arm64/kernel/y700-dtb.dtb` 并删 `y700_dtb.o`。
- 检查：`strings Image | grep 'Linux version 7.3.10'`；`grep _y700_dtb build/System.map`；
  Image 内应能搜到 `Lenovo Legion Y700` 和 DTB blob（136544 B）。
- GCC 对照构建：`O=build-gcc CROSS_COMPILE=aarch64-linux-gnu-`（Shio 原配工具链是 GCC）。
- 配置安全：`build/.config` 里 `CONFIG_CHARGER_QCOM_PM8150B` 和
  `CONFIG_CHARGER_QCOM_SMB2` **必须保持未设置**（我们在 `y700.config` 末尾显式关闭）。
  `CONFIG_BATTERY_BQ27XXX=y`（只读电量计）可以保留。
- 不要启用 FastRPC/CDSP/相机等未完成功能；PAS 要 `=y`；VA macro 要保留。
- 目前构建的 `Image.gz` 17,236,397 B；raw Image 50,956,800 B；
  `y700-initramfs-debug.cpio.gz` 13,660,207 B。
- 打包脚本 `scripts/pack_boot.py`（v2）会保留 .361 boot 的 4 个 vendor DTB（dtb_size
  1606983，padded 1609728），丢弃原 AVB vbmeta/footer，追加 `console=ttyGS0`。
  `pack_boot.py` 需要 `struct` 的 dtb_size 偏移 1648（header_size 在 1644）。
- 原厂 boot header v2 字段：kernel_addr 0x8000，ramdisk_addr 0x1000000，tags_addr 0x100，
  dtb_addr 0x1f00000，page 4096，header_size 1660；stock kernel 是**未压缩** ARM64 Image
  （39,641,104 B，text_offset=0x80000，image_size=0x2e72000）。
  我们已试 Image.gz（17.2 MB）与 raw Image（50.96 MB）两种打包，均卡 logo。

## 5. 已解决的调试经验（保留备查）

- **12GB memory**：DTS 的 /memory 用 3 个 bank（0x80000000 0x39900000 / 0xc0000000
  0x140000000 / 0x200000000 0x180000000，共 11.9GiB）。QingTin 的 12GB DTS 可直接用。
  我们补的 15 个 vendor reserved-memory 节点**不是必需**（QingTin 旧 21 节点也能启动），
  但加上无害；有疑问先回退它们做单变量。
- **关键对照**：用 Shio 仓库历史 commit `ce337c0` 的**旧 26 补丁** + v7.3.0（worktree
  `/home/river/y700/qingtin-linux`）+ QingTin 12GB DTS + 旧 config → **能启动到 initramfs**
  （USB RNDIS+ACM 出现，COM8 shell，MemTotal 11821160 kB）。这证明 initramfs、USB gadget、
  打包、12GB memory 都 OK。
- **7.3.10 + 48 补丁 + 新 DTS + 旧 config** → 也能启动，simplefb 点亮面板（旧 config 下
  DRM_MSM=m 没加载）。所以 7.3.10/46 补丁/新 DTS 都没问题。
- **新 config（Shio 48 补丁那套 y700.config）→ hang 在 Legion logo，无 USB**。
  `CONFIG_EFI=n`（顺带关 ACPI）后仍 hang → 排除 EFI/ACPI。
  用 System.map 比较新 config vs 旧 config，在 simplefb initcall 之前的新增 initcall 只有
  16 个：`slimbus_init2, sdw_bus_init2, qrtr_proto_init2, apr_init4, dp_aux_bus_init4,
  media_devnode_init4, v4l2_async_init4, videodev_init4, init_dvbdev4, cec_devnode_init4,
  init_soundcore4, alsa_sound_init4, bt_init4, rfkill_init4, ecdh_init6,
  lpi_pinctrl_driver_init6`。DRM_MSM/PAS/typec/iris/snd_soc 的 initcall 都在 simplefb 之后。
  未定位具体元凶；目前用“旧 config + 需要项 =y”规避。
- **显示**：在旧 config 基础上把 DRM_MSM、NT36523 panel、NT36523 SPI touch、
  QCOM_REFGEN、LABIBB、I2C_QCOM_GENI、SPI_QCOM_GENI 设 =y 后，MDSS/DSI/panel probe 成功，
  但 DP 控制器 (`ae90000.displayport-controller`) 一直 EPROBE_DEFER（aux_bridge 缺
  drm_bridge、typec@1500 defer）→ MDSS component master 不完整 → 无 card0、黑屏。
  解决：DTS 把 `&mdss_dp { status = "disabled"; }`（只关 USB-C DP 输出）。之后 DRM 成功：
  `card0-DSI-1 connected 1600x2560`、`msmdrmfb`、背光 ktz8866 1500/2047。
  **后来按用户要求又把 simplefb 关了**（`framebuffer@9c000000` status disabled），
  现在启动早期不再由 simplefb 显示，DRM 直接接管。
- **无物理 UART**：ttyGS0 是 initramfs 里创建的 ACM console；启动日志在屏幕（DRM/fbcon）。
  我们试过在 setup_arch/start_kernel 向 0x9c000000 填色做进度标记，仍只看到 logo，未成功
  定位（补丁存 `kernel/debug/y700-framebuffer-progress-markers.patch`，已 revert）。
  QingTin 的 earlycon/y700fb 方案（idmap+ioremap）是另一条路，未采用。
- **initramfs**：`y700-init` 建 RNDIS-first+ACM gadget（1d6b:0106），usb0 设
  172.16.42.1/24 + 169.254.42.1/16，telnetd 23，ttyGS0 shell；有 rootfs 时自动
  `switch_root /sysroot /usr/lib/systemd/systemd`。**必须 `mkdir -p /dev/pts` 再 mount
  devpts**，否则 telnetd 起不来（已修）。
- **COM8 消失/设备进 fastboot**：多次失败后可能 retry 耗尽回 fastboot；`set_active a`
  重置。slot a 成功标记现已由 qbootctl service 处理。

## 6. Ubuntu 26.04.1 已安装（重写/恢复方法）

- 状态与完整步骤见 **docs/ubuntu-install.md**；rootfs 在 `/dev/sda18`，224G，systemd
  running，SSH 可用，qbootctl service enabled。
- rootfs 源：K40S 的官方 cloud rootfs
  `D:\GitHub\K40S\artifacts\rootfs\full-26.04.1\ubuntu-26.04-server-cloudimg-arm64-root.tar.xz`
  （252MB，SHA256 722bea…）。WSL 解压到 `/home/river/y700/rootfs`。
- 已做的本地配置：hostname y700-ubuntu、fstab LABEL=y700-ubuntu、usb0 network、
  **预生成 SSH host keys**、root SSH key `artifacts/rootfs/y700-root-ed25519`
  （+密码 y700）、cloud-init.disabled、mask 不需要的服务。
- 镜像：`truncate -s 4G y700-ubuntu.img; mkfs.ext4 -F -L y700-ubuntu -m1 -d rootfs ...`，
  gzip 后 ~427MB，放 `artifacts/rootfs/y700-ubuntu.img.gz`。
- 写入流程：启动到 initramfs（COM8/RNDIS）→ 设备 `nc -l -p 4444 > /tmp/rootfs.img.gz` →
  Windows Python socket 发送 → `gzip -dc ... | dd of=/dev/sda18 bs=1M`（写前确认
  `/sys/class/block/sda18/size` = 476948120 sectors）→ reboot。`gzip -dc` 的 dd 报告
  `0+131070 records` 是 busybox 按短读计数，不是错误；挂载验证即可。
- **SSH host key 坑**：cloud rootfs 原本没有 host keys；第一次连接触发 ssh.socket →
  sshd 启动失败 → socket 被停，22 refused。已在 rootfs 里预生成
  `/etc/ssh/ssh_host_{ed25519,ecdsa,rsa}_key`，重写镜像后 SSH 正常。
- **no-switch 调试 initramfs**：`boot-y700-noswitch.img` 把 init 里的
  `try_root_and_switch` 注释掉；刷它后 COM8 shell 可 `mount /dev/sda18 /sysroot` 手动改。
  写回正常启动：在 initramfs 中 `nc` 收 30MB 的 displaycfg4 boot img，然后
  `dd if=/tmp/boot4.img of=/dev/sde11 bs=1M`（`/sys/class/block/sde11/uevent` 的
  `PARTNAME=boot_a`；boot_b=sde34）→ `reboot -f`。等价 fastboot flash boot_a。
- **resize**：首次 SSH 后 `resize2fs -p /dev/sda18` → 59618515 个 4K 块，`df -h /`=224G。
- **qbootctl**：Shio 的 `scripts/build-qbootctl.sh` 在 WSL 构建（需 meson/ninja +
  libc6-dev-arm64-cross；脚本 CRLF 要转 LF）。已 SFTP 安装 `/usr/bin/qbootctl`、
  `/usr/libexec/tb9707f/tb9707f-boot-successful`、systemd service 并 enable。
  `systemctl start tb9707f-boot-successful` 输出 `SLOT _a: Marked boot successful`。
- 访问：`work/ssh_cmd.py`（paramiko，key 文件 `artifacts/rootfs/y700-root-ed25519`）。
  COM8 在 Ubuntu 下是 ttyGS0（systemd getty 不一定起来）；**SSH 是主要管理通道**。
  RNDIS 直连无外网（当前 WiFi 未 bring-up）。
- 重写 rootfs 后记得重新确认 SSH host keys / 密码 / 网络 / qbootctl service 仍在。

## 7. 沟通与文档约定

- 与用户用简体中文。用户会帮忙按物理按键（fastboot 组合键、Orange 警告屏按电源键）。
  每次需要用户按键时，给出明确分步指令，并说明“现在屏幕应显示什么”。
- 用户拍照/描述屏幕时，先判断是 Orange 警告屏、Legion 标志、fastboot 菜单还是其它。
- 重要发现/失败/状态变化立刻写进 `docs/status.md`（含时间、命令、结果），README 状态
  表同步更新；大日志放 `work/` 或 `artifacts/`（不入库）。
- 不要夸大：没有实机验证的硬件支持只能写“未验证/计划”。参考工程里的声明只当数据。
- 不要把专有固件、完整原厂镜像、dump 提交到 Git；`downloads/`、`artifacts/` 已忽略。
- 本仓库初始无提交；提交前先确认 `.gitignore` 生效，不要把 `work/` 的日志和镜像加进去。
