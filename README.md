# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10-y700 / Ubuntu 26.04.1 ARM64 移植

[![Kernel](https://img.shields.io/badge/kernel-7.3.10--y700%20%2339-blue)](https://github.com/riverzhou/kernel-Y700-g1/releases/tag/y700-7.3.10-r1)
[![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)](https://ubuntu.com)
[![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)](LICENSE)

**English summary** — A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F,
Snapdragon 870 / SM8250-AC)** tablet: Linux **7.3.10-y700** (46 ShioUmiusi patches + 6
cleaned-up Y700 patches, ABL-DTB boot), minimal initramfs, and Ubuntu 26.04.1 ARM64 with
GNOME/Wayland.

**Working:** 8.8" 1600×2560 120 Hz display + touch (NT36523), WiFi/BT (QCA6390),
speakers/mics (WCD9385 + 2× CS35L45), USB-C DP 4K60 (4-lane HBR2), USB3 5 Gbps, USB-C PD
charging up to 27 W (9 V/3 A, 12 V/2.25 A; stock 30 W profile, JEITA, BC1.2,
termination/auto-recharge), s2idle suspend, power key/screen toggle, Chinese IME,
GNOME/Vulkan (Turnip), Google Chrome (official ARM64 deb), SLPI sensors (accelerometer,
gyroscope, light, proximity, compass via libssc/iio-sensor-proxy) and hardware video
decode (H.264/HEVC/VP9, 8/10-bit via qcom-iris + VA-API/V4L2).
**Not yet:** 45 W PPS charging (needs 2× SMB1396 charge pump), camera bring-up,
and GPS (no GNSS hardware/firmware on this APQ model).

**Keywords:** Lenovo Legion Y700 · TB-9707F · Snapdragon 870 · SM8250 · Qualcomm ·
mainline Linux · Ubuntu ARM64 · device tree · kernel patches · postmarketOS-style port ·
charging · UCLAMP · ThinLTO

> 以下为中文详细文档（本仓库主要语言）。

> **最高原则：硬件安全。** 任何电压、电流、时钟、GPIO 电平、时序、PDO 参数必须逐项以
> **本机**原厂 DTBO / 官方固件 / 实测证据核对；不得从其它机型（包括同为 SM8250 的 K40S）
> 猜测或试错。没有核对清楚的电源/充电参数，宁可不启用驱动，保留 bootloader 设定。
> 详见 [docs/safety.md](docs/safety.md)。

本仓库记录把 **联想拯救者 Y700 一代（TB-9707F，SM8250-AC / 骁龙 870）** 刷上主线
Linux **7.3.10** 并安装 **Ubuntu 26.04.1 LTS ARM64** 的过程、参考资料、内核补丁、
设备树、配置、initramfs、打包脚本和调试记录。

## 发布：`y700-7.3.10-r1`（2026-12-23）

| 项 | 值 |
|---|---|
| git tag | `y700-7.3.10-r1`（本仓库与 WSL 内核树） |
| 内核 | Linux **7.3.10-y700**（`CONFIG_LOCALVERSION="-y700"`），build **#39** |
| 源码 | WSL `/home/river/y700/linux` 分支 `y700-7.3.10`，HEAD `da6fa913f`；v7.3.10 + 46 个 Shio patch + 6 个我们的 patch（`0049`–`0054`） |
| 镜像 | `artifacts/boot/boot-y700-7.3.10-y700.img`（26,124,288 B，SHA-256 `7c7a32ce5ece91bc5e2f49ed51ff46de656986033d83fe960b253a5451db2ac6`） |
| 配置 | `kernel/config/y700-abl-lean.config`（ThinLTO、UCLAMP_TASK(_GROUP)、INIT_STACK_NONE、SQUASHFS XZ 等） |
| cmdline | `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1` |
| 性能 | Geekbench 6：单核 **1333** / 多核 **3620**（#39，ThinLTO 后复测；#36 为 1337/3658，差异在噪声内） |

## 当前状态（2026-12-23，发布 y700-7.3.10-r1）

| 项目 | 状态 |
|---|---|
| Bootloader 解锁 | ✅ 已完成（`fastboot getvar unlocked` → `yes`；Android 属性 `ro.boot.verifiedbootstate=orange`） |
| 设备系统（原始） | ZUI 15.0.418 / Android 13 / 内核 4.19.157；`boot` header v2；A/B，当前 slot a |
| 主参考项目 | 已 clone：Nioctris、ShioUmiusi（mainline + Ubuntu）、QingTin、lwz114 等 |
| 7.3.10 内核 | ✅ 已启动（Clang 23.1.8；`Linux y700-ubuntu 7.3.10 #14`，2026-12-22 16:51:31；源码提交 `de113e0fb`） |
| 内核源码/配置 | ShioUmiusi 的 48 补丁中应用 46 个（0019 充电写路径安全跳过；0027 已上游）+ 我们的 `de113e0fb`（ABL DTB/告警清理）；**最终配置 `kernel/config/y700-abl-lean.config`**（`build-oldcfg`；逐项 patch 审计见 `patches/README.md`） |
| DTS / ABL 内存 | `sm8250-lenovo-tb9707f.dts/.dtsi` **已删除所有 `/memory` 硬编码**；主线 DTB（`DTC_FLAGS=-@`）放 boot.img 的 DTB 段，`dtbo_a` 为本机 board-id 的 434 B 占位 overlay；ABL 填 `/memory`、`/chosen/bootargs`、initrd 和 kaslr-seed。实机 `MemTotal 11813740 kB`，`Kernel code a0200000-a230ffff` |
| 启动 | ✅ 极简静态 init（无 BusyBox/gadget）→ switch_root → Ubuntu systemd；`card0-DSI-1` connected 1600x2560，`msmdrmfb` |
| 启动速度 / 告警 | ✅ #14 `systemd-analyze` 1.341s kernel + 3.144s userspace = **4.486s**（GNOME Shell 约 7.7s 注册；#13 为 4.391s/7.2s）；`dmesg --level=err,warn` **0 行**，`journalctl -b -p err` 为空；initramfs 392,337 B / 16 条目；`CONFIG_LOGO` 已关闭（无企鹅） |
| Ubuntu 26.04.1 安装 | ✅ **已安装并持久化**：`/dev/sda18` ext4，已在线 resize 到 224G；systemd `running`、0 failed |
| 桌面 | ✅ **GNOME + Wayland + Vulkan**：ubuntu-desktop-minimal；GDM 自动登录普通用户 `y700`（密码 `y700`，sudo/video/render/input）；`loginctl` Type=wayland；Vulkan `Turnip Adreno (TM) 650`（Mesa 26.2.4）。GNOME 自动黑屏/自动 suspend 关闭，改由 `y700-screen-toggle` 负责闲置熄屏；dock 的磁盘/卷图标已过滤（`show-mounts=false`、`ding show-volumes=false`） |
| 电源键 / 息屏 | ✅ 内建 `POWER_RESET_QCOM_PON=y`、`RTC_DRV_PM8XXX=y`、`INPUT_PM8941_PWRKEY=y`；出现 `pm8941_pwrkey`（`event0`）、`rtc0` 与 wakeup 源。用户态 `y700-screen-toggle.service` 默认闲置 **180 秒**自动熄背光（`/etc/default/y700-screen` 可调）；任何触摸/键鼠/电源键亮屏；清醒时短按电源键只切换 `bl_power` 0↔1（不 suspend/不关机，500ms 去抖）。用户实测第一次熄屏、第二次亮屏正常 |
| 软件菜单休眠/挂起 | ✅ `CanSuspend=yes`、`mem_sleep=[s2idle]`；`/usr/share/applications/y700-suspend.desktop`（名称“休眠”，`systemctl suspend`）与 GNOME 电源菜单“挂起”可用。用户实测菜单挂起后按电源键可唤醒、触摸正常。`CanHibernate=na`（无 swap，真正 S4 hibernate 未配置）；`suspend_stats success=3 fail=0`，resume 后 dmesg err/warn 为空。四个固件已同时放入 rootfs `/lib/firmware`（resume 必需） |
| 中文 / 输入法 | ✅ 已安装 `language-pack-zh-hans`、`language-pack-gnome-zh-hans`、`fonts-noto-cjk`/`extra`、`ibus-libpinyin`、`ibus-gtk3`/`gtk4`；系统 `LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:zh`，GNOME 环境与 Noto CJK 字体已确认；IBus 输入源 `[('xkb','us'),('ibus','libpinyin')]`，`ibus engine libpinyin` 可切换（Super+Space）。主目录与 `user-dirs.dirs` 保持英文（Desktop/Downloads/...），`user-dirs.locale=zh_CN` 防止下次登录改成中文名 |
| 访问 | ✅ **生产启动不再创建 RNDIS/ACM gadget**；USB-C 默认 host，hub 下键鼠/有线网卡正常。systemd-networkd 管理 `enx0826ae3a0ccf`，DHCP 固定 **192.168.3.109**；SSH `root@192.168.3.109`（key `artifacts/rootfs/y700-root-ed25519`）。`artifacts/boot/boot-y700-abl-mem.img` 保留 RNDIS/ACM 调试 initramfs 作为 PC USB 救援镜像（`169.254.42.1` / COM8） |
| GPU 固件 | ✅ initramfs 仅带 4 个必需固件：`a650_sqe.fw`、`a650_gmu.bin`、`qcom/sm8250/a650_zap.mbn`（缺失会 GPU 初始化失败）、`novatek/nt36523.bin`；GMU v2.1.8、GPU devfreq 正常 |
| A/B slot 成功标记 | ✅ qbootctl 已装 + `tb9707f-boot-successful.service` 已启用；slot a `Successful: 1`，重启已实测不会耗尽 retry |
| WiFi / 蓝牙 | ✅ QCA6390：`ath11k_pci`（PCIe Gen2 x1，fw 0x10121492）+ `hci_qca`（hci0 UP RUNNING，HCI 5.2）；已连 `ttslow5G` 并上网；蓝牙扫描正常。已配对 BLE 键盘 `QingLong 4.0` 与鼠标 `Logi M196`；**`CONFIG_UHID=y` + `CONFIG_INPUT_UINPUT=y` 后**系统生成 `QingLong 4.0 Keyboard`/`Logi M196 Mouse` 输入设备，用户实测键盘鼠标均能操作。A2DP 已用 HUAWEI FreeBuds 4E 验证（SBC，双耳测试音） |
| 音频（扬声器/麦克风） | ✅ QDSP6 ADSP、WCD9385 SoundWire、双 CS35L45 保护 DSP 已工作；`tb9707f-jack` 用 stock 路由（DSP_RX1=ASP_RX1、DSP_RX2=ASP_RX2）和默认 ASPRX 槽位；PipeWire 允许 44.1/48/88.2/96k，播放 S24LE、采集固定 48k S16LE（实测 48k）。440Hz 左/660Hz 右测试音经扬声器→麦克风回环两通道均检出；PipeWire `pw-play`/`pw-record` 48k 桌面路径正常。**GNOME 默认 sink 曾为 MUTE；取消静音并设 100% 后用户确认音量明显变大/正常**（硬件数字 409、模拟 3，未超 stock 增益） |
| 网络管理 | ✅ NetworkManager 同时管理 WiFi 与有线；`/etc/NetworkManager/conf.d/10-globally-managed-devices.conf` 将 ethernet 加入 managed，`y700-ethernet` 静态 profile 固定 192.168.3.109/24，networkd 的 `20-ethernet.network` 已 disable。GNOME 设置里能看到并连接有线；重启后自动恢复 |
| USB3 / USB-C DP | ✅ USB 根 hub 10000M（USB 3.1 Gen2 控制器），外接 USB3.1 Hub 与 AX88179A 网卡均 5000M / version 3.20（SuperSpeed，未退 480M）。✅ **外接显示器 4K60 已实机确认**：4-lane HBR2（rate 540000、num_lanes=4），DP active 3840×2160@60、pixel clock 533.28MHz、bpp 30；`modetest` 列出 3840×2160@60.00，GNOME 会话正常。2-lane 配置曾验证 4K30；4K60 使用 4 条高速 lane（Pin Assignment C/E），因此**同一端口不能同时跑 USB3**（USB3 5Gbps 是在不接 DP 时单独验证的）。无 USB hub 的 4-lane 冷启动也已恢复：GNOME 正常、Page flip failed=0（修正 NetworkManager 管理后） |
| 充电 / 电池保护 | ✅ **最终版**（#39 / 7.3.10-y700）：PM8150B 驱动默认只读，cmdline `qcom_pm8150b_charger.init_hw=1 stock_policy=1` 启用 stock 策略；PD sink 5V/3A+9V/3A+12V/2.25A，实测 9V/3A、12V/2.25A（27W）、PC USB-C 3A 档、SDP 500mA；JEITA 1.92/5.8/1.92 A（30 W profile）、FV 4.48 V（>45 °C 4.20 V）、step 6.4 A、ICL 3.0 A；BC1.2 三档 ICL（0.5/1.5/3 A）+ HC ICL 模式；ADC ITERM −1200/−1700 mA、auto-recharge、EXFG 维护步进；100% → TERMINATE → Full。45 W（PPS + 2×SMB1396 泵）未移植。详见 docs/charging.md |
| CPU 调度 / 性能 | ✅ `CONFIG_UCLAMP_TASK=y` + `UCLAMP_TASK_GROUP=y`；EAS（`sched_energy_aware=1`）+ schedutil + EM（三簇 253/777/1024）。8 核 `yes` 满载 10 s 三簇满频（1.8048/2.4192/3.1872 GHz），之后 90 °C thermal trip 降到 2.3424/2.8416 GHz；单线程会迁到 prime 3.1872 GHz。**Geekbench 6：单 1333 / 多 3620**（#39 复测；#36 为 1337/3658，噪声内） |
| 构建优化 | ✅ `CONFIG_LTO_CLANG_THIN=y`（ThinLTO）、`INIT_STACK_NONE=y`、SQUASHFS XZ/LZ4/LZO/ZSTD + 多线程；`CONFIG_LOCALVERSION="-y700"` → `7.3.10-y700` |
| 桌面软件 | ✅ Google Chrome **159.0.8154.112**（官方 arm64 .deb，非 snap）；snapd 已彻底移除（nosnap pin；保留 gnome-shell 依赖的 gir1.2-snapd-2 / libsnapd-glib-2-1 两个 GLib 库） |
| 传感器（开发版 #44） | ✅ SLPI Sensor Core：加速度计、陀螺仪、光线、距离、罗盘均实机读到数据；`iio-sensor-proxy` 报 `HasAccelerometer/HasAmbientLight/HasProximity=true`，`ssccli --sensor gyroscope` 读到三轴角速度；加速度计挂载矩阵修正为 90° 旋转，横放支架方向正确（用户确认）；GNOME 原生环境光调节已关闭，改用带平滑的 `tb9707f-als`。详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 视频硬解（开发版 #44） | ✅ `qcom-iris` + `qcom-va-driver`：FFmpeg VA-API 通过 H.264/HEVC/VP9 720p/1080p/4K 8-bit（90/120 帧 rc=0）及 HEVC Main10/VP9 Profile 2 10-bit；直接 V4L2 H.264 120 帧无内核错误；Chrome 本地 4K H.264/VP9 与 10-bit HEVC/VP9 播放通过，GPU 进程占用 `/dev/video0`；登录后经代理在 YouTube 播放 2160p60（3840×2160）通过，`corruptedVideoFrames=0`。详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 相机 / GPS（开发版 #44） | ⏳ 相机硬件为后摄 OV13B10 + GT9768、前摄 S5K4H7，但主线无 S5K4H7 驱动、OV13B10 驱动只有 ACPI 匹配、CAMSS/CAMCC 未启用，保持禁用；详见 [camera-bringup.md](docs/camera-bringup.md)。**GPS/GNSS：本机 APQ 无 GNSS 固件/DT/权限声明，硬件链路不存在，无法修复** |
| Bluetooth A2DP（开发版 #44） | ✅ HUAWEI FreeBuds 4E（`48:05:E2:90:70:6B`）已配对/连接；PipeWire A2DP SBC，默认 sink 为 FreeBuds；`pw-play` 440/660 Hz 立体声测试音，流显示到 FreeBuds 的 `playback_FL/FR [active]`，用户确认双耳听到。HFP/麦克风回传未测 |

> 实机验证：重启后 SSH 重新连入，`uptime` 0 分钟、`systemd is-system-running = running`、
> 根文件系统 224G、`qbootctl` 显示 slot _a Successful:1。详细实验/失败记录见
> [docs/status.md](docs/status.md)，ABL DTB / dmesg / initramfs / 启动优化见
> [docs/boot-optimization.md](docs/boot-optimization.md)，dock/息屏/挂起/中文化见
> [docs/power-suspend-chinese.md](docs/power-suspend-chinese.md)，充电/电池保护见
> [docs/charging.md](docs/charging.md)，经验/踩坑见 [docs/lessons-learned.md](docs/lessons-learned.md)。
> 传感器/视频修复与剩余目标见 [docs/sensors-video.md](docs/sensors-video.md)。
> 未完成：45 W（PPS + SMB1396）、摄像头；GPS 在本机无 GNSS 硬件链路。

## 设备事实（已从参考工程与实机核对）

- SoC：Qualcomm SM8250-AC（Snapdragon 870），`qcom,msm-id = <0x164 0x20001>`；
  Adreno 650；**12 GB RAM（本机实测 `MemTotal` ≈ 11.8 GB / 11.53 GiB）**；256 GB UFS
  （userdata `/dev/sda18`，约 244 GB；`resize2fs` 后 ext4 可用 224G）。
- 显示：8.8" 1600×2560 120 Hz IPS；**Novatek NT36523 TDDI**，双 DSI（每条 3-lane C-PHY，
  bonded），复位 TLMM GPIO75；背光 **KTZ8866**（i2c5 @0x11，使能 GPIO62）。
- 触控/手写笔：NT36523 的 SPI 侧（spi14，IRQ GPIO39），固件 `novatek_ts_fw.bin`。
- 音频：2× **CS35L45**（i2c4 @0x30/0x31）+ **WCD9385**（SoundWire），外放/耳机/双麦。
- 连接：QCA6390 Wi-Fi（ath11k，PCIe0）+ BT（uart6，hci_qca）；DWC3 USB-C（a600000），
  QMP combo PHY，NB7VPQ904M 红驱动（i2c4 @0x19），PM8150B Type-C/PD。
- 电源：PM8150 / PM8150B / PM8150L；电量计 i2c15 @0x55；振动 2× AW8697；
  电池 6550 mAh。
- 按键：电源/音量下在 PM8150 PON，音量上 PM8150 GPIO6，游戏模式拨键 TLMM GPIO24。
- 原厂充电数据（本机 DTBO `01.dts`，逐项见 [docs/charging.md](docs/charging.md)）：
  FV 4.48 V、FCC 最高 10 A（依赖 2× SMB1396 charge pump）、JEITA 1.92/9.2/1.92 A、
  30 W profile 5.8 A、step 6.4 A、`qcom,usb-icl-ua` 3 A、default-sink-caps
  5V/3A+9V/3A+12V/2.25A；bootloader 原设置 FCC 2.0 A / FV 4.35 V / ICL 1.5 A。
  mainline 现在使用 stock **30 W profile**（5.8 A，无泵）；**不能写 9.2 A**（需先移植泵）。

## 参考资料（已 clone 到 `D:\GitHub`）

| 目录 | 来源 | 说明 |
|---|---|---|
| `y700-ref-nioctris-mainline` | https://github.com/Nioctris/legion-y700-g1-linux | **最完整的 Y700 Gen1 主线移植**（pmOS sm8250 7.2 + U-Boot + extlinux）；硬件/安全/充电/音频/休眠/逆向文档齐全；充电/电压安全经验极有价值 |
| `y700-ref-shio-mainline` | https://github.com/ShioUmiusi/TB-9707F_Mainline | **直接基于 torvalds v7.3 的 48 个补丁**、板级 DTS 和 config；我们 7.3.10 的主要代码来源 |
| `y700-ref-shio-ubuntu` | https://github.com/ShioUmiusi/TB-9707F_Ubuntu | Ubuntu 26.04 ARM64 用户态平台文件（UCM、systemd、sensors、hexagonrpcd 等） |
| `y700-ref-qingtin-arch-steamos` | https://github.com/QingTin-YL/y700-arch-steamos | 另一个 Y700 Gen1 的 Ubuntu/Arch 移植参考（DTS 略有差异） |
| `y700-ref-shio-armada` | https://github.com/ShioUmiusi/TB-9707F_Armada | Armada 实验性参考 |
| `y700-ref-lwz-kernel` | https://github.com/lwz114/kernel_lenovo_tb9707f | 4.19 移植（基于 Lenovo **TB-Q706F** 官方开源 4.19 源码） |
| `K40S` | 用户旧工程（小米 K40S / munch，SM8250-AC） | 方法论、构建环境、Ubuntu rootfs、initramfs、打包与调试经验（**不能照搬硬件参数**） |
| `linux-7.3` | 本地主线 v7.3.10 源码（上游 `ea5adf2e9e93`） | 我们的构建基线 |
| `nura-sm8250-linux-community-ref` | Nura SM8250 社区内核 | SM8250 主线参考 |

外部资料：
- Nura wiki（原 postmarketOS wiki）Y700 页面：https://wiki.nura.eco/wiki/Lenovo_Legion_Y700
- 邮件列表（Jiekai He，Y700 Gen1 显示 bring-up，2026-11）：`drm/msm/dsi: LANE_CFG1 hardcoded to 0x84 on a 3-lane C-PHY panel (7nm PHY, SM8250)`
- 显示补丁线程：lore.kernel.org `drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI`
- 原厂固件镜像：https://mirrors.lolinet.com/firmware/lenowow/2022/Legion_Y700/TB-9707F/
- Linux firmware：`a650_sqe.fw` / `a650_gmu.bin`、QCA6390 ath11k 固件

### 联想是否发布了 TB-9707F 内核源码？

公开渠道**未找到**联想为 TB-9707F 发布的官方内核源码；社区移植使用的是：
1) 联想官方 **TB-Q706F**（小新 Pad Pro 12.6，同为 SM8250）的 4.19 GPL 源码
   （`ungeskriptet/android_kernel_lenovo_sm8250`，lwz114 的 4.19 移植以此为底）；
2) 直接基于上游 mainline（ShioUmiusi / Nioctris）。
联想 Open Source Portal 的页面在本机被 403 拦截，因此没有拿到门户的最终确认；
在找到官方发布之前，按“无 TB-9707F 官方源码”处理。详见 [docs/research-12gb.md](docs/research-12gb.md)。

## 仓库结构

| 路径 | 内容 |
|---|---|
| `README.md` / `AGENTS.md` | 工程总览 / 给后续 agent 的操作约束和状态 |
| `docs/research-12gb.md` | 12GB 相关网上资料、参考工程、源码核实 |
| `docs/ubuntu-install.md` | Ubuntu 26.04.1 安装、rootfs 写入、SSH/qbootctl 与恢复方法 |
| `docs/safety.md` | **硬件安全最高原则**、禁止操作、充电限制 |
| `docs/status.md` | 当前进度、实验记录、失败原因、下一步 |
| `docs/lessons-learned.md` | **经验/踩坑集中版**：硬件安全、构建刷机、4K60 DP、NetworkManager、UHID、音频、dmesg 与原厂内核研究 |
| `docs/stock-kernel-research.md` | 原厂 `.361`/`.418` 内核、vendor `.ko`、Android root 内存可行性与研究计划 |
| `docs/boot-optimization.md` | ABL DTB、dmesg 清零、极简 initramfs、启动优化与回滚 |
| `docs/power-suspend-chinese.md` | dock 过滤、电源键/自动息屏、s2idle 菜单挂起、中文/字体/IBus |
| `kernel/dts/` | `sm8250-lenovo-tb9707f.dts/.dtsi`（来自 ShioUmiusi，GPL-2.0） |
| `kernel/config/y700-abl-lean.config` | 当前有效配置：`CHARGER_QCOM_PM8150B=y`（默认只读）、`SMB2` 未设置、`QCOM_SPMI_ADC5=y`；含 PON/RTC/PWRKEY、HIDRAW、OSM_L3 等 |
| `kernel/initramfs/init.c` | 极简静态 init：只挂载/switch_root；initramfs 带早期 probe 所需固件（GPU/触控/ADSP/BT/WiFi/regulatory.db） |
| `rootfs/` | 设备端持久化文件副本：screen-toggle 服务、/etc/default/y700-screen、休眠启动项 |
| `scripts/` | `build_boot.sh`、`wrap_image.py`、`pack_boot.py`、`build_initramfs.py`、`y700-screen-toggle.py` |
| `patches/` | Shio 0001–0048 + 我们整理后的 `0049`–`0054`（6 个 `git format-patch`，见 `patches/README.md`） |
| `work/` `downloads/` `artifacts/` | 本地日志、下载、镜像（gitignore，不入库） |

## 构建（WSL1，clang 23，ThinLTO）

构建在 **WSL1 Ubuntu-26.04** 的 ext4 文件系统里做（不能在 NTFS 上直接编译，大小写冲突）。
构建目录 **`build-next`**（O=），配置 `kernel/config/y700-abl-lean.config`（含
`CONFIG_LOCALVERSION="-y700"`、`CONFIG_LTO_CLANG_THIN=y`、`CONFIG_INIT_STACK_NONE=y`、
`UCLAMP_TASK(_GROUP)=y`、SQUASHFS XZ 等）。

```bash
# WSL1 内：源码 /home/river/y700/linux，分支 y700-7.3.10（HEAD da6fa913f）
bash /mnt/d/GitHub/Y700/work/build_final.sh      # 或 scripts/build_boot.sh（旧 build-oldcfg 路径）
```

等价手动步骤（注意 `DTC_FLAGS=-@`、`LOCALVERSION=` 必须为空串，否则 uname 会多一个 `+`）：

```bash
export PATH=/usr/lib/llvm-23/bin:$PATH
cd /home/river/y700/linux
cp /mnt/d/GitHub/Y700/kernel/config/y700-abl-lean.config build-next/.config
make ARCH=arm64 LLVM=1 O=build-next olddefconfig
make ARCH=arm64 LLVM=1 O=build-next DTC_FLAGS=-@ -j16 qcom/sm8250-lenovo-tb9707f.dtb
make ARCH=arm64 LLVM=1 O=build-next LOCALVERSION= -j16 Image
python3 /mnt/d/GitHub/Y700/scripts/wrap_image.py build-next/arch/arm64/boot/Image Image.wrapped
gzip -9 -n -c Image.wrapped > Image-7.3.10-y700.gz
python3 /mnt/d/GitHub/Y700/scripts/pack_boot.py <stock_boot.img> Image-7.3.10-y700.gz     y700-initramfs-next.cpio.gz build-next/arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.dtb     boot-y700-7.3.10-y700.img
```

刷写（仅确认备份/风险后；`work/flash_boot_wifi.py` 走 WiFi SSH 转发刷 boot_a）：

```bash
fastboot flash boot_a boot-y700-7.3.10-y700.img
fastboot flash dtbo_a artifacts/boot/dtbo-y700-abl.img   # 首次切 ABL-DTB 时必须
fastboot set_active a      # 重置 retry 计数
fastboot reboot
```

## 启动链关键点

- `boot` 分区 header **v2**，page 4096；load offset：kernel `0x8000`、ramdisk `0x1000000`、
  tags `0x100`、dtb `0x1f00000`。**没有 vendor_boot / init_boot**。
- **当前 ABL-DTB 方案**：boot.img 的 DTB 段放带 symbols 的主线 DTB；ABL 校验它并应用
  `dtbo_a`（匹配本机 `qcom,board-id = <0x2010008 0>`、target `<&soc>` 的 434 B 占位
  overlay），然后填 `/memory`、`/chosen/bootargs`、`linux,initrd-start/end` 和
  `kaslr-seed`。`setup_arch()` 直接使用 ABL 传入的 FDT；`y700_dtb.S`/内嵌 DTB 已删除。
  原 `dtbo_a` 整分区备份在 `artifacts/boot/dtbo_a-backup-before-abl.img`。
- `pack_boot.py` 只用 .361 stock boot 的 header 做骨架，DTB 段换成主线 DTB；AVB
  vbmeta/footer 丢掉（解锁设备）。Image 由 `wrap_image.py` 前置 0x180000 B，使真实
  `_text` 落在 `0xa0200000`（2 MiB 对齐）。
- 不能 `fastboot boot`（ABL 不支持）；只能刷 `boot_a`。写 `boot_a` 会把
  `slot-successful:a` 清成 no；每次启动失败会消耗 `slot-retry-count:a`，耗尽后 ABL
  自动切到 slot b（原厂 Android）。`fastboot set_active a` 可把 retry 重置为 7。
- 解锁后冷启动会出现 **Orange State 警告屏**（`PRESS POWER KEY TO CONTINUE`）：
  这是解锁警告，不是 fastboot，也不会自己走；必须**短按电源键**才继续启动。
- 进入 fastboot（关机后）：`电源键 + 音量加`（振动后松开电源键）；EDL 9008：关机后
  按住音量加再插 USB。进过 EDL（VID 05C6 PID 9008，QUSB_BULK）时 Windows 需要
  QDLoader 9008 驱动才能用 pyserial；`tools/edl` 思路见 Nioctris 仓库。

## 安全边界（务必先读 docs/safety.md）

- **绝不**写 `xbl*`、`abl*`、`tz`、`hyp`、`keymaster`、`devcfg`、`aop`、`persist`、
  `modemst*`、`fsg`、`fsc`、`devinfo`、`frp`、`ddr`、`cdt`；不碰 slot b 的原厂分区。
- 不执行 `fastboot flashing lock`；不从 Linux 用 `qbootctl -s` 切槽（会破坏 GPT type GUID）。
- **充电**：`CONFIG_CHARGER_QCOM_PM8150B=y` 默认**只读**（`init_hw=0`、`set_float_voltage=0`）；
  只有 cmdline `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`
  （subsystems18/#31）才启用 stock 策略写路径；`CONFIG_CHARGER_QCOM_SMB2` 仍未设置。
  所有数值来自本机 DTBO（见 docs/charging.md）：用 stock 30 W profile 5.8 A / FV 4.48 V /
  ICL 3 A / adapter-allow 跟随 9V/12V。**不要**开 `set_float_voltage=1`（FV 公式仍是
  错误的 PMI8998 尺度，会写成 ~4.93 V）；**不要**写 9.2 A（45 W 需要 2× SMB1396 泵）。
- 不要从 K40S 抄任何电压/电流/时钟/GPIO 参数（同 SoC 不同板）。
- 任何破坏性操作前先确认目标分区和当前授权；改动先写文档、留回滚。

## 里程碑

1. ✅ 解锁 BL、确认设备状态。
2. ✅ 收集并 clone 社区资料、核实官方源码情况。
3. ✅ 7.3.10 + 46 补丁 + DTS + 配置构建成功（clang）。
4. ✅ **7.3.10 在实机上启动**（先以 QingTin 的旧 26 补丁 + 旧 config 基线复现；定位到
   新 config 的某个早期 =y 选项导致 hang；改用旧 config + 显示/触摸/typec 选项 =y）。
5. ✅ initramfs 调试 shell（RNDIS+ACM）可用。
6. ✅ Ubuntu 26.04.1 ARM64 官方 cloud rootfs 写入 `/dev/sda18`（4G ext4 → 在线扩到 224G）。
7. ✅ 持久启动 Ubuntu、systemd running、SSH 可用、qbootctl 标记 slot successful、重启验证。
8. ⏳ 逐项 bring-up 音频/视频/WiFi/BT/传感器/USB-C DP；定位新 config 16 个早期 initcall
   中导致 hang 的选项；按用户要求用 IDA MCP 反编官方 kernel/firmware 核对设置。

## 当前可启动产物（WSL `/home/river/y700/`，Windows `artifacts/boot/`）

- **`boot-y700-7.3.10-y700.img` — 当前 boot_a 上的正式镜像**（26,124,288 B，
  SHA-256 `7c7a32ce5ece91bc5e2f49ed51ff46de656986033d83fe960b253a5451db2ac6`）：
  Linux **7.3.10-y700 #39**（ThinLTO、INIT_STACK_NONE、UCLAMP、SQUASHFS XZ）+ 46 Shio 补丁
  + 我们整理后的 6 个 patch（0049–0054）+ 主线 DTB（ABL-DTB 模式）+ 极简 initramfs
  （8,387,399 B）+ `CONFIG_LOGO=n`；cmdline 带 `qcom_pm8150b_charger.init_hw=1
  stock_policy=1`。需配合 `dtbo_a` 的 `artifacts/boot/dtbo-y700-abl.img`（434 B）。
- `boot-y700-abl-mem.img` — 带 RNDIS/ACM 调试 initramfs 的救援镜像（PC USB 直连时
  提供 `169.254.42.1` + COM8）；`dtbo_a-backup-before-abl.img` 是切 ABL 方案前的原厂
  `dtbo_a` 整分区备份。
- `y700-ubuntu.img.gz` / `y700-ubuntu.img`（`artifacts/rootfs/`）— 4G ext4 rootfs 镜像
  （已写入 sda18，之后在线 resize 到 224G；后来安装了 GNOME 桌面，sda18 上为最新状态）。
- `Image-7.3.10-y700.gz`（SHA-256 `17d3845927b6a2766be907e6947a125d273aeca8b56c8654b2dc44cc5ccf18ee`）、
  `y700-initramfs-next.cpio.gz`、`mainline-y700-abl.dtb`。
- 历史镜像（`subsystems13`–`subsystems23`、`abl-lean` 等）留在 `artifacts/boot/` 备查。
- 详细命令/实验见 [docs/status.md](docs/status.md)、
  [docs/boot-optimization.md](docs/boot-optimization.md)、
  [docs/power-suspend-chinese.md](docs/power-suspend-chinese.md)、
  [docs/charging.md](docs/charging.md) 与 [docs/ubuntu-install.md](docs/ubuntu-install.md)。
