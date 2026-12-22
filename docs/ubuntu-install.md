# Ubuntu 26.04.1 ARM64 安装记录（Y700 Gen1 / TB-9707F）

完成时间：2026-12-22 13:20–13:33（Asia/Shanghai）。已实机持久安装，重启后 SSH 重新连入验证。

## 最终状态

- 设备：Lenovo Legion Y700 Gen1，TB-9707F，SM8250-AC，**12GB RAM**，256GB UFS。
- 活动槽：**slot a**。`boot_a` = 自定义主线 7.3.10 boot（`boot-y700-7.3.10-displaycfg4.img`）。
  slot b 原厂 boot 等未动（但 userdata 已被 Linux ext4 覆盖，Android 不再可直接启动）。
- **`/dev/sda18`（userdata，约 244GB）是 Ubuntu 26.04.1 ARM64 ext4 根，挂载 `/` rw**。
  初始写入 4GiB ext4，首次启动后 `resize2fs -p /dev/sda18` 扩到整块：
  `The filesystem on /dev/sda18 is now 59618515 (4k) blocks long`，`df -h /` = 224G。
- `/etc/os-release`：`PRETTY_NAME="Ubuntu 26.04.1 LTS"` / `VERSION="26.04.1 LTS (Resolute Raccoon)"`。
- 内核：`Linux y700-ubuntu 7.3.10 #5 SMP PREEMPT Tue Dec 22 13:07:13 CST 2026 aarch64 GNU/Linux`。
- `systemctl is-system-running = running`，`systemctl --failed` 无输出（0 个）。
- `/proc/1/comm = systemd`；`findmnt /` = `/dev/sda18 ext4 rw,noatime,errors=remount-ro`。
- 显示：`/sys/class/drm` 有 `card0`, `card0-DSI-1`, `card0-Writeback-1`, `renderD128`；
  `card0-DSI-1/status=connected`，dmesg `msmdrmfb`；控制台登录界面在面板上可见。
- 访问：Windows RNDIS 网卡（169.254.207.191/16）→ 设备 `usb0` 有 `169.254.42.1/16` 与
  `172.16.42.1/24`；**SSH root@169.254.42.1:22 可用**，另有 ACM COM8（内核 console）。
- SSH root 登录：key `artifacts/rootfs/y700-root-ed25519`（对应 pub 已写入 rootfs
  `/root/.ssh/authorized_keys`）；或密码 `y700`（仅可信 USB 直连调试；不可暴露到不可信网络）。
- A/B 成功标记：已装 qbootctl + `tb9707f-boot-successful.service`（enabled）；
  重启后 `qbootctl` 显示 `SLOT _a: Active 1, Successful 1, Bootable 1`。
- **重启持久化已实测**：`systemctl reboot` → 约 20–30s 后 SSH 重新连入，`uptime -p` = 0 minutes，
  根文件系统仍 224G，slot a Successful:1。

## Rootfs 来源

- 官方完整 Ubuntu 26.04.1 ARM64 cloud rootfs（来自 K40S 工程已下载并校验）：
  `D:\GitHub\K40S\artifacts\rootfs\full-26.04.1\ubuntu-26.04-server-cloudimg-arm64-root.tar.xz`
  （252,029,536 B；SHA-256 `722bea491c5dfe058fb29a44a5d28380648e68ad0359a030c7af89961e41298b`，
  已与 K40S 记录核对一致）。
- WSL 解压到 `/home/river/y700/rootfs`（约 1.2GB，完整 cloud 镜像，systemd/openssh/cloud-init 等都在）。

## 对 rootfs 做的本地配置

1. hostname `y700-ubuntu`，`/etc/hosts` 加 `127.0.1.1 y700-ubuntu`。
2. `/etc/fstab`：`LABEL=y700-ubuntu / ext4 defaults,noatime,errors=remount-ro 0 1`；
   ext4 卷标 `y700-ubuntu`（`mkfs.ext4 -L y700-ubuntu`）。
3. `/etc/systemd/network/10-usb0.network`：match `usb0`，静态 `172.16.42.1/24` +
   `169.254.42.1/16`，`ConfigureWithoutCarrier=yes`，`IPv6AcceptRA=no`，`DHCP=no`。
4. **预生成 SSH host keys**：`/etc/ssh/ssh_host_{ed25519,ecdsa,rsa}_key(.pub)`。
   第一次启动时 cloud image 没 host key，`ssh.socket` 被首次连接触发后 sshd 启动失败，
   之后 22 端口 refused；补上 host keys 并重写 rootfs 后 SSH 正常（本次问题已复现/修复）。
5. SSH：`/etc/ssh/sshd_config.d/10-y700-debug.conf` 与 `60-cloudimg-settings.conf` 写
   `PermitRootLogin yes` / `PasswordAuthentication yes`。
6. root 密码 `y700`（openssl passwd -6 写入 `/etc/shadow`），root SSH key
   `y700-root-ed25519.pub` 写入 `/root/.ssh/authorized_keys`（0700/0600）。
7. `touch /etc/cloud/cloud-init.disabled` 禁用 cloud-init（无云 metadata）。
8. mask 掉不需要/易失败的 snapd、lxd-installer、open-vm-tools、ModemManager、apport、
   e2scrub_reap、secureboot-db、multipathd、systemd-binfmt 等单元。

## 镜像制作与写入

1. WSL 生成 4GiB ext4 镜像：
   `truncate -s 4G y700-ubuntu.img; mkfs.ext4 -F -L y700-ubuntu -m1 -d rootfs y700-ubuntu.img;
   e2fsck -fn ...`（clean）；`gzip -1` 后约 427MB。
2. 启动到 initramfs（COM8 / RNDIS），设备上：
   `nc -l -p 4444 > /tmp/rootfs.img.gz &`；
   Windows Python TCP 连 `169.254.42.1:4444` 发送 427MB，18.8s 完成（约 22MiB/s）。
3. 设备上：`gzip -dc /tmp/rootfs.img.gz | dd of=/dev/sda18 bs=1M`，`DD_RC=0`、`SYNC_DONE`；
   随后 `mount -t ext4 -o ro /dev/sda18 /mnt` 验证有 Ubuntu 文件、hostname=y700-ubuntu。
   写入前确认 `/sys/class/block/sda18/size` = 476948120 sectors（约 244GB userdata）。
4. 正常 boot 镜像（displaycfg4）的 initramfs 会自动挂 `/dev/sda18` 并
   `switch_root /sysroot /usr/lib/systemd/systemd`；启动后即 Ubuntu。
5. **恢复/重写 rootfs 的方法**：用 no-switch debug initramfs（`boot-y700-noswitch.img`，
   仅把 init 中 `try_root_and_switch` 注释掉）刷 boot_a 后，COM8 下可
   `mount /dev/sda18 /sysroot` 手动修改；再 `nc` 收镜像 `dd`。本次重写 host keys 时用过。
   - 在 initramfs 里也直接识别过 boot_a：`/sys/class/block/sde11/uevent` 的
     `PARTNAME=boot_a`（boot_b=sde34，均 96MiB）；直接 `dd if=... of=/dev/sde11` 写回
     displaycfg4 镜像后 `reboot -f` 即恢复 Ubuntu 启动（与 fastboot flash 等效）。
6. 首次 SSH 成功：`paramiko` 用 `y700-root-ed25519` 登录 root@169.254.42.1，
   确认 `/proc/1/comm=systemd`、os-release=26.04.1、`/dev/sda18 ext4 rw`。
7. 在线扩展：`resize2fs -p /dev/sda18` → `59618515 (4k) blocks`；`df -h /` = 224G。

## qbootctl（A/B slot successful）

- ShioUmiusi 的 `scripts/build-qbootctl.sh` 在 WSL 里构建成功（需 meson/ninja +
  `libc6-dev-arm64-cross`；脚本 CRLF 需转 LF；qbootctl ref `39a6e6da...`）。
  产物 `artifacts/rootfs/qbootctl/qbootctl`（aarch64 ELF，106616 B）。
- 通过 SSH SFTP 安装到 Ubuntu：`/usr/bin/qbootctl`、
  `/usr/libexec/tb9707f/tb9707f-boot-successful`、
  `/etc/systemd/system/tb9707f-boot-successful.service`；`systemctl enable`。
- 手动 `systemctl start tb9707f-boot-successful.service` 成功：`SLOT _a: Marked boot successful`。
  `qbootctl` 显示 `_a Active 1 / Successful 1 / Bootable 1`。
- 该服务在每次启动 multi-user.target 后运行 `qbootctl -m`，避免 ABL retry 计数耗尽回退 fastboot。

## 当前访问方式

```powershell
# 前提：设备 USB 直连 PC，Windows 看到 RNDIS (169.254.207.191/16) 和 COM8
ssh -i D:\GitHub\Y700\artifacts\rootfs\y700-root-ed25519 root@169.254.42.1
# 或 Python: work/ssh_cmd.py "<command>"（paramiko）
# 串口 COM8 115200：initramfs 阶段/调试用（systemd 起来后是 ttyGS0，也可能有 console）
```

- 直连 USB RNDIS 是无默认路由的本地链路，目前无外网（WiFi/BT 还没 bring-up）；apt 需后续
  通过 WiFi 或主机 NAT/共享网络。
- 弱密码 `y700` 仅直连 USB 调试用，后续应改密码/只用 SSH key。

## 尚未完成 / 后续

- 音频（CS35L45/WCD9385/QDSP6）、视频（iris）、WiFi（QCA6390/ath11k）、BT、传感器、
  USB-C DP 输出等尚未在当前最小 config 下工作。
- 新 config 的 hang 元凶未定位（已知在 16 个早期 initcall 中）；当前用旧 config 规避。
- 触摸/GPU 仅看到驱动 probe 和 input event 设备，完整交互未逐项验证。
- IDA Pro MCP 反编官方 kernel/firmware 的设置核对（用户建议）尚未做。

## 后续：GNOME + Wayland + Vulkan、USB 有线网卡

- 有线网卡：USB 网卡驱动全部 =y 内建 + `CONFIG_REGULATOR_QCOM_USB_VBUS=y` 修好 typec 后，
  用户插 USB hub（带键鼠）和 USB 有线网卡；枚举 `cdc_ncm ... enx0826ae3a0ccf`
  （MAC 08:26:ae:3a:0c:cf）。`/etc/systemd/network/20-ethernet.network` = DHCP=yes；
  用户 DHCP server 固定 **192.168.3.109**，网关 192.168.3.253，DNS 202.96.209.5；
  apt 代理 `http://192.168.3.251:8888`。RNDIS 与有线网卡二选一（USB 角色切换）。
- GPU 固件：原厂 stock 的 a650_sqe.fw v93 太旧（`a6xx_ucode_check_version` 要求 >= 0x95，
  否则 -EPERM）；从 kernel.org linux-firmware 取新版 `qcom/a650_sqe.fw`、`a650_gmu.bin`，
  放 initramfs 和 rootfs `/lib/firmware/qcom/`。重启后 `Loaded GMU firmware v2.1.8`。
  Vulkan：`Turnip Adreno (TM) 650`，apiVersion 1.3.354，Mesa 26.2.4。
- 桌面安装：`apt-get -y install ubuntu-desktop-minimal mesa-vulkan-drivers vulkan-tools
  mesa-utils`（880 包、612MB 下载、2.1GB 安装；gdm3 50.3、gnome-shell 50.1）。
  - root 的 GDM autologin 被 PAM 拒绝（gdm-autologin 要求 user != root）。
  - 创建普通用户 **y700**（密码 y700；组 sudo/video/render/input/audio/plugdev）；
    `/etc/gdm3/custom.conf`: WaylandEnable=true、AutomaticLoginEnable=true、
    AutomaticLogin=y700；`systemctl set-default graphical.target`。
  - 实机：`loginctl show-session 1` Type=wayland Active=yes；`gnome-shell --mode=ubuntu`
    在 tty2 运行；屏幕显示 GNOME 桌面/初始设置界面。
- initramfs ttyGS0 阻塞修复（K40S 同坑）：无 USB host 时前台写/打开 `/dev/ttyGS0` 会阻塞，
  到不了 switch_root；已把 wait/echo/shell 全部放到后台子 shell。当前 boot_a =
  `boot-y700-7.3.10-usbnet-gpufw-ttyfix.img`。
