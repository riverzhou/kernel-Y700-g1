# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10-y700 / Ubuntu 26.04.1 ARM64 移植

> **2026-12-24 最终状态：r5 / kernel #61（标准 GDM/GNOME）** — 休眠黑屏已修：
> patch 0064 在面板首次初始化成功后保留 vddio/vdd/lab/ibb 电源轨，不再在 unprepare
> 中关闭、resume 中重新 enable（不改任何电压/电流设定值）；patch 0063 防止
> suspend 时 charger policy work 的 I2C 警告。实测 GDM logind suspend + RTC 唤醒
> `success=1 fail=0`、taint=0、无 IBB/NVT 错误、GDM/gnome-shell 存活。r4（#59）禁
> LAB/IBB 导致花屏已撤回并删除 tag（坏镜像在 artifacts/boot/withdrawn/）。
> **Vulkan 边界**：标准 GNOME Shell/Mutter 50.1 没有 Vulkan 合成器；此前照 OnePlus9R
> 试过的 Phosh/Phoc Vulkan 已按用户要求全部卸载并恢复 GDM，不保留。仅 GTK4 应用的
> `GSK_RENDERER=vulkan` 环境保留（GNOME Shell 本身仍 EGL/OpenGL）。
> 详见 docs/status.md 末尾与 docs/lessons-learned.md §19–20。

![Kernel](https://img.shields.io/badge/kernel-7.3.10--y700%20final-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

**English summary** — A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F,
Snapdragon 870 / SM8250-AC)** tablet: Linux **7.3.10-y700** (46 ShioUmiusi patches +
16 Y700 patches, ABL-DTB boot), minimal initramfs, and Ubuntu 26.04.1 ARM64 with
**standard GDM / GNOME 50.1 Wayland**. **Final official release: `y700-7.3.10-r5`**,
kernel **#61**, boot image `artifacts/boot/boot-y700-7.3.10-r5.img`, WSL source HEAD
`a9c46c568`; rollback images (r3/camera14 #58, camera13, `va6`) are retained.
GTK4 applications use the GSK Vulkan renderer via Turnip; GNOME Shell itself remains
on EGL/OpenGL because Mutter 50.1 has no Vulkan compositor (a Phosh/Phoc trial was
reverted and purged per user requirement to use standard GNOME).

**Working:** display + touch (NT36523), WiFi/BT (QCA6390), speakers/mics (WCD9385 +
2× CS35L45), USB-C DP 4K60, USB3, USB-C PD charging up to 27 W, s2idle suspend,
power key/screen toggle, Chinese IME, GNOME 50.1/Wayland (Turnip EGL; GTK4 GSK Vulkan env), Google Chrome (official
ARM64 deb), SLPI sensors (accelerometer, gyroscope, light, proximity, compass),
Bluetooth A2DP, and hardware video decode (H.264/HEVC/VP9, 8/10-bit via qcom-iris +
VA-API/V4L2); Chrome YouTube 2160p60 through the user-specified proxy is verified.

**Camera (final):** front S5K4H7 and rear OV13B10 capture RAW10 through mainline
CAMSS/CAMCC/CCI and are usable through the “Y700 相机” GTK4 app: 4×4-binned preview
(816×612 front / 1052×780 rear; Xvfb measured 30.0/29.8 fps), native full-resolution
still (3264×2448 / 4208×3120, rear autofocus), GPU EGL/GLES full-still demosaic with
CPU fallback, and hardware H.264 + AAC video recording. Front Bayer order is GRBG,
rear is BGGR; rear autofocus shows a cached-focus first frame immediately and then
refines on the same stream. Still-photo capture takes about 2.6 s on the rear camera including AF/AE (GPU path); recording
uses the IRIS encoder `/dev/video15` with 128-wide/16-high alignment padding.
Limits: the ISP is our userspace/C helper (no Spectra IPE/BPS/DSP driver in
mainline); libcamera 0.7 simple pipeline is experimental; 45 W PPS is not ported.
Details: [docs/camera-bringup.md](docs/camera-bringup.md) and
[docs/camera-isp-dsp-research.md](docs/camera-isp-dsp-research.md).

**Not yet:** 45 W PPS charging (needs 2× SMB1396 charge pump). GPS/GNSS is absent
on this APQ configuration (no modem/GNSS firmware, DT nodes or permission
declarations), so it cannot be fixed by a driver.

> **硬件安全最高原则：** 任何电压、电流、时钟、GPIO 电平、时序、PDO 参数必须逐项以
> **本机**原厂 DTBO / 官方固件 / 实测证据核对；不得从其它机型（包括同为 SM8250 的
> 设备）猜测或试错。没有核对清楚的电源/充电参数，宁可不启用驱动。详见
> [docs/safety.md](docs/safety.md)。

> **文档隐私约定：** 本仓库的文档不记录用户名、密码、登录凭据、IP 地址、MAC 地址、
> 序列号或邮件地址。访问方式与凭据只保存在本机/密码管理器，不提交到仓库；后续更新
> 文档时也不得加入这些信息。本文中的 `<user>`、`<IP>` 等均为占位符。

## 当前状态（2026-12-24，最终正式版 r5 / kernel #61）

| 项目 | 状态 |
|---|---|
| 内核 / 启动 | ✅ Linux **7.3.10-y700 #61**；当前 boot_a 为 **最终 r5** `artifacts/boot/boot-y700-7.3.10-r5.img`（32,800,768 B，SHA-256 `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`）；WSL HEAD `a9c46c568`，46 个 Shio patch + 16 个 Y700 patch（`0049`–`0064`）。回退镜像 r3/camera14 #58、camera13、`va6` 保留 |
| 显示 / 触控 | ✅ 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；外接 DP 4K60（4-lane HBR2）已实机确认 |
| 音频 | ✅ QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | ✅ QCA6390 WiFi + BT；已配对蓝牙键盘和蓝牙鼠标；A2DP 用蓝牙耳机验证（SBC，双耳测试音） |
| 电源 / 充电 | ✅ PM8150B stock 30 W 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A 已验证（12V/2.25A 已广告）；45W PPS 未移植。最终回归时遇到 AICL 卡在 500mA：重启重新初始化恢复，电量 28→40% 且持续上升，非硬件损坏；详见 [docs/charging.md](docs/charging.md) §11 |
| 桌面 | ✅ Ubuntu 26.04.1 + **标准 GDM / GNOME 50.1 Wayland**（mutter-18/clutter/cogl，EGL/OpenGL on Turnip）；Chrome 159；IBus 中文输入。GTK4 apps 设有 GSK Vulkan env；GNOME Shell/Mutter 无 Vulkan 后端。Phosh 试验曾按 9R 方案跑通 Vulkan，但已按用户要求全卸、GDM 恢复 |
| 登录 | ✅ 已关闭 GDM 自动登录，开机后手动登录；旧登录 keyring 已备份并重置，使新的登录 keyring 能与新登录密码配套；Chrome 可能需要重新登录一次。文档不记录用户名/密码 |
| 挂起 / 唤醒 | ✅ **r5/kernel #61 修复**：patch 0064 面板首次初始化成功后保留 vddio/vdd/lab/ibb 电源轨（不改任何电压/电流值）；挂起后不再 IBB enable timeout，恢复时 `panel-novatek ... reusing retained panel power rails across unprepare` 并 `PM: suspend exit`。GNOME/GDM 下 logind suspend + RTC：success=1 fail=0、taint=0、GDM/gnome-shell 存活；此前 GNOME 用户会话 RTC 亦 success=1。详见 docs/status.md 2026-12-24 r5 节 |
| 传感器（#1） | ✅ SLPI Sensor Core：重力、陀螺仪、光线、距离、罗盘均读到数据；`iio-sensor-proxy` 正常；光线用平滑的 `tb9707f-als`；详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 方向 / 自动旋转 | ✅ **纯原生方案，helper 已彻底删除**：DTS 面板 `rotation = <90>` + iio-sensor-proxy 使用 Shio 180° 矩阵 + 属性广播补丁 0003/0005；GDM 使用原生 monitors.xml（DSI-1 2560x1600）。用户实测：横屏/竖屏方向正确、旋转跟随正常，锁定→解锁不再闪竖屏。连接鼠标时 Mutter 停止自动旋转（接受的行为）。应用列表“Y700 屏幕旋转”打开带当前状态开关的 GTK 窗口 |
| 自动亮度 | 当前**关闭自动调光**（2026-12-24 用户要求）：GNOME 原生 `ambient-enabled=false`；平滑 ALS `tb9707f-als.service` 已 **disabled/inactive**，手动亮度恢复为 **1234/2047**（与重启前 logind 保存值一致）。此前重启后自动调亮是因为该服务按 `graphical.target` 默认 enable，而“Y700 自动亮度”切换器只 stop/start、不持久；现服务已 disable，下次重启不会自动调亮。需要时可手动 `systemctl enable --now tb9707f-als.service`（原切换器仍可临时开/关）。 |
| 视频硬解（#1） | ✅ H.264 / HEVC / VP9 720p/1080p/4K 8-bit 及 HEVC Main10、VP9 Profile 2 10-bit 通过 FFmpeg VA-API；直接 V4L2 无 IRIS 错误；Chrome 本地 4K/10-bit 通过；登录后经用户指定代理播放 YouTube 2160p60，GPU 进程占用 `/dev/video0`。详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 相机（最终版 camera14） | ✅ 前后摄可用：S5K4H7（前，`cci0_i2c1`，CSIPHY3，7-bit 0x10，GRBG）与 OV13B10（后，`cci1_i2c1`，CSIPHY1，0x36，BGGR）经新驱动 `CONFIG_VIDEO_Y700_CAMERA=y` probe、采集 RAW10。“Y700 相机”GTK4 应用：前后摄切换/旋转/自动曝光/软件白平衡；预览 gamma LUT + RAW→4×4 binning + MemoryTexture（Xvfb 前 30.0 / 后 29.8 fps）；“拍照”始终全幅（前 3264×2448 / 后 4208×3120，后摄自动对焦），优先 EGL/GLES GPU 去马赛克（freedreno FD650）、失败回退 CPU；后摄预览先出缓存焦点首帧再同流自动对焦（模糊绿边评分 + 64-DAC 爬山，约 1–1.4 秒）；GT9768 VCM 0x0c（VAF PM8150A L7，3.008V）。“开始录像”= `/dev/video15` IRIS 硬件 H.264 + Pulse 麦克风 AAC，居中 pad 到前 896×624/后 1152×784。限制：ISP 是本机用户态/软件 ISP；Spectra IPE/BPS/DSP 未接入主线；录像为预览分辨率、无 HEVC；无闪光灯。详见 [docs/camera-bringup.md](docs/camera-bringup.md) |
| GPS / GNSS | ❌ 本机 APQ 配置无 GNSS 固件/DT/权限声明，硬件链路不存在，无法通过驱动修复 |

详细实测、失败记录与命令见 [docs/status.md](docs/status.md)、
[docs/sensors-video.md](docs/sensors-video.md)、[docs/lessons-learned.md](docs/lessons-learned.md)。

## 仓库内容

- `kernel/`：Y700 DTS、精简内核配置、initramfs 源码。
- `patches/`：46 个 ShioUmiusi 补丁 + 16 个 Y700 补丁（`0049`–`0064`，0057–0061 为相机源码、DTS、GT9768/VAF 与 libcamera 所需接口，0062 补 gauge voltage sysfs 属性，0063 suspend 时 charger I2C guard，0064 面板保留已初始化电源轨）；逐项审计见
  [patches/README.md](patches/README.md)。用户态 iio-sensor-proxy 补丁在
  `patches/userspace/`（0003/0005 属性广播；无矩阵补丁）。
- `rootfs/sensors/`：最终实机使用的 systemd 服务、udev/D-Bus/polkit 配置以及两个 GNOME 应用
  （“Y700 自动亮度”切换器、“Y700 屏幕旋转”状态窗口）；`rootfs/gdm/monitors.xml` 为 GDM
  原生方向配置。安装与构建说明见
  [rootfs/sensors/README.md](rootfs/sensors/README.md)。
- `rootfs/camera/`：相机用户态源码：动态构建的 V4L2 helper（`y700-cam.c` + EGL/GLES
  GPU 全幅去马赛克可选路径）、GTK4“Y700 相机”应用与 desktop 文件；
  安装、用法与限制见 [rootfs/camera/README.md](rootfs/camera/README.md)。
- `rootfs/etc/environment.d/90-gsk-vulkan.conf`：GTK4 GSK Vulkan 环境（仅 GTK4 apps；Phosh drop-in 已不保留）。
- `scripts/`：initramfs、boot image、打包与辅助脚本。
- `docs/`：安全红线、状态、充电、显示、传感器/视频、相机调研、经验记录等。
- `artifacts/`、`work/`、`downloads/`：本机镜像/日志/资料（已忽略，不提交）。
- 含局域网地址/接口 MAC 的 NetworkManager 配置只保存在设备本机，不提交到仓库。

## 构建与源码布局（占位符表示本机路径）

- WSL 源码树：`/home/<user>/y700/linux`，分支 `y700-7.3.10`，HEAD `a9c46c568`；
  `O=build-next`，Clang/LLD + ThinLTO。构建脚本 `work/build_final.sh`。
- 打包：`work/pack_stage.sh <name>`；最终产物复制到 `artifacts/boot/`。
- 内核源码必须放在 ext4 路径（不要放在 `/mnt/d` 的 NTFS 路径，大小写冲突）。
- 修改 DTB 后重新打包 boot image；不要写 boot_b、dtbo、vbmeta 或任何其它分区。
- 刷写只允许 `boot_a`；刷完等待约 30 秒再检查 `uname`，不要相信 0.5 秒内的旧会话重连。
- 源码/构建树与文档中的 `<user>`、`<IP>` 均为占位符；真实凭据不写入仓库。

## 安全边界（摘要）

- 只写 `boot_a`；不写原厂 `dtbo`、`vbmeta`、`xbl/abl/tz`、`modem` 等分区。
- 充电/电压/电流/GPIO 有效电平/时序必须与本机原厂 DTBO 逐项核对；不确定就保持原厂状态或
  不启用驱动。充电驱动默认只读，只有 cmdline 的 stock-policy 参数才启用写路径。
- 相机已恢复专项：只采用本机 DTBO/vendor sensor module 核对过的参数；未确认的
  EEPROM/flash 寄存器继续不启用，不猜写。
- 原厂专有固件、完整镜像、dump、私钥和真实凭据不提交到 Git。
- 更新文档前检查：不加入用户名、密码、IP、MAC、序列号、邮箱、真实账号/设备名。

## 最终正式版验证（2026-12-24，r5 / kernel #61）

- 运行内核：`7.3.10-y700 #61 SMP PREEMPT Thu Dec 24 07:57:50 CST 2026`。
- 镜像：`artifacts/boot/boot-y700-7.3.10-r5.img`（32,800,768 B，SHA-256
  `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`）；
  `Image-r5.gz` SHA-256
  `8b6e8203b0936a94cab03700d5ef46eb9b7c82341e8d23634440c667da876f22`。
- 发布 tag：`y700-7.3.10-r5`（当前最终正式版）；上一版 `y700-7.3.10-r3` /
  `camera14`（#58）与 `va6`、camera13 回退镜像保留。`r4` 花屏仅作历史撤回记录：
  tag 已从本地/双远端删除，坏镜像在 `artifacts/boot/withdrawn/`，请勿使用。
- **休眠/唤醒（r5/#61，标准 GDM/GNOME）**：
  - GNOME 用户会话 + RTC s2idle：success=1 fail=0，`taint=0`；日志
    `reusing retained panel power rails across unprepare`、`PM: suspend exit`；无
    `ibb: Enabled check timed out`、无 failed enable、无 NVT firmware failure。
  - GDM + logind `systemctl suspend` + RTC：success=1 fail=0，`taint=0`；GDM active，
    gnome-shell 存活，`bl_power=0`、`dpms=On`。
  - **用户手动 GNOME 桌面实测（2026-12-24 00:27–00:28，共三次循环）**：
    00:27:12→00:27:20、00:27:36→00:27:46、00:28:04→00:28:13；每次
    `Power key pressed short` → `PM: suspend exit` → `reusing retained panel power rails
    across unprepare`。`suspend_stats success=4 fail=0`（含前次 GDM RTC），`taint=0`，
    gnome-shell `--mode=ubuntu` 存活，bl_power=0/dpms=On；无 IBB enable/panel/NVT
    error。
  - 休眠修复 = patch 0063（`smb5_policy_work` suspend guard，消 I2C WARNING/taint）
    + patch 0064（面板首次 init 后保留四个电源轨，unprepare 不再 disable、resume
    不再 regulator_enable；不改任何电压/电流值/寄存器时序）。r4 禁 LAB/IBB 会花屏，
    已撤回，不能再用。
  - 既有残留：SLPI sensor_process crash→remoteproc 自动恢复；I2C/gauge temp 瞬态。
- **Vulkan（标准 GNOME 的现实边界）**：
  - GTK4 应用环境已设 `GSK_RENDERER=vulkan` + `VK_DRIVER_FILES=.../freedreno_icd.json`
    （`/etc/environment`、environment.d、仓库 `rootfs/etc/environment.d/90-gsk-vulkan.conf`）；
    Xvfb 下 GSK Vulkan 渲染成功且与 GL 输出逐像素一致。
  - **GNOME Shell / Mutter 50.1 无 Vulkan compositor**：libmutter-18、mutter-cogl、
    mutter-clutter、gnome-shell 中 Vulkan token 均为 0；仍用 Cogl EGL/OpenGL。
    GNOME 50/51 发布说明也没有 Shell Vulkan 后端。因此“标准 GNOME 全 Vulkan”不可
    通过配置实现，除另写 Mutter Vulkan 后端（大工程，未做）。
  - 按 OnePlus9R 实证路线试过 Phosh/Phoc 0.54 + `WLR_RENDERER=vulkan`（Phoc log
    确认 Turnip Adreno 650；截图正常）。用户明确要求“标准 GNOME，不是 Phosh”后，
    已禁用/卸载全部 Phosh/Phoc 包、删除 drop-in、恢复 GDM 默认。**当前默认仍是
    标准 GDM/GNOME 50.1**。GDM 回滚命令：`systemctl enable gdm3.service` 已是
    当前状态。
- 回退：仅写 `boot_a` 可刷回 r3/camera14 #58（`boot-y700-7.3.10-camera14.img`）、
  camera13 或 `va6`；GDM/GNOME 软件包仍在。r4 镜像在 `artifacts/boot/withdrawn/`。

## 历史

- 最终正式版 `y700-7.3.10-r5`（kernel #61；tag `y700-7.3.10-r5`）：标准 GDM/GNOME 下修复 s2idle resume（patch 0063+0064）；GTK4 Vulkan env 保留，Shell 仍 OpenGL。
- 撤回：`y700-7.3.10-r4`（kernel #59）禁用了 LAB/IBB 导致花屏，tag 删除、镜像移至 `artifacts/boot/withdrawn/`。
- 尝试并撤回：Phosh/Phoc Vulkan（按 OnePlus9R 方案）；用户要求标准 GNOME 后全部卸载、GDM 恢复。
- 发布 `y700-7.3.10-r1`（build #39，tag `y700-7.3.10-r1`）为早期稳定版；其细节保留在
  `docs/status.md` 历史记录与 `patches/README.md`。
- 最终正式版 `y700-7.3.10-r3`（kernel #58 / camera14；tag `y700-7.3.10-r3` 与
  `y700-7.3.10-camera14-final`）在 r2 基础上完成相机驱动/应用、GPU 拍照、硬件录像及告警修复。
- 发布 `y700-7.3.10-r2`（clean rebuild **#1**，tag `y700-7.3.10-r2`）在 r1 基础上增加了
  SLPI 传感器、IRIS/VA-API 视频硬解、A2DP 验证、纯原生自动旋转（helper 已删除）与
  自动亮度用户态修复。源码 HEAD 仍为 `0934a0ed2`，镜像为
  `artifacts/boot/boot-y700-7.3.10-va6.img`。

许可证：[GPL-2.0](LICENSE)。
