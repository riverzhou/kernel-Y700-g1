# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10-y700 / Ubuntu 26.04.1 ARM64 移植

> **⚠️ 2026-12-24 状态回退（当前有效）**：曾短暂发布的 `y700-7.3.10-r4`（kernel #59）禁用了
> 面板 LAB/IBB 电源轨并导致花屏，**已撤回并从远端删除 tag**。设备已回退到并确认运行
> `y700-7.3.10-r3` / camera14 / **kernel #58**，显示正常。请勿使用 r4 镜像（已移入
> `artifacts/boot/withdrawn/`）。休眠唤醒问题未解决、暂缓；用户明确要求不要再改动
> 电压/电流/电源轨之类的东西，后续没有用户批准不得再尝试此类修复。设备上另保留了
> GTK4 的 GSK Vulkan 环境配置（仅 GTK4 应用；Shell 仍是 EGL/OpenGL），见
> `docs/status.md` 末尾的 2026-12-24 记录。

![Kernel](https://img.shields.io/badge/kernel-7.3.10--y700%20final-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

**English summary** — A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F,
Snapdragon 870 / SM8250-AC)** tablet: Linux **7.3.10-y700** (46 ShioUmiusi patches +
14 Y700 patches, ABL-DTB boot), minimal initramfs, and Ubuntu 26.04.1 ARM64 with
GNOME/Wayland. **Final official release: `y700-7.3.10-r3`** (alias
`y700-7.3.10-camera14-final`), kernel **#58**, boot image
`artifacts/boot/boot-y700-7.3.10-camera14.img`, WSL source HEAD `0bfcc8236`;
rollback images (`va6` and camera13) are retained.

**Working:** display + touch (NT36523), WiFi/BT (QCA6390), speakers/mics (WCD9385 +
2× CS35L45), USB-C DP 4K60, USB3, USB-C PD charging up to 27 W, s2idle suspend,
power key/screen toggle, Chinese IME, GNOME/Vulkan (Turnip), Google Chrome (official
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

## 当前状态（2026-12-23，最终正式版 r3 / camera14 kernel #58）

| 项目 | 状态 |
|---|---|
| 内核 / 启动 | ✅ Linux **7.3.10-y700**；当前 boot_a 为**最终相机版内核 #58** `artifacts/boot/boot-y700-7.3.10-camera14.img`（SHA-256 `4f9a5250a588d5f33736d642fc271c0c44cecd63ee9b3ea11e41324490cc0e9d`）；WSL 内核树 HEAD `0bfcc8236`，46 个 Shio patch + 14 个 Y700 patch（`0049`–`0062`）。回退镜像 `boot-y700-7.3.10-va6.img`（`c7378ed0…34dd531`）保留，ABL-DTB 启动，极简静态 initramfs；dmesg 终审见 [docs/status.md](docs/status.md)（tainted=0，残留为已知无害驱动提示） |
| 显示 / 触控 | ✅ 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；外接 DP 4K60（4-lane HBR2）已实机确认 |
| 音频 | ✅ QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | ✅ QCA6390 WiFi + BT；已配对蓝牙键盘和蓝牙鼠标；A2DP 用蓝牙耳机验证（SBC，双耳测试音） |
| 电源 / 充电 | ✅ PM8150B stock 30 W 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A 已验证（12V/2.25A 已广告）；45W PPS 未移植。最终回归时遇到 AICL 卡在 500mA：重启重新初始化恢复，电量 28→40% 且持续上升，非硬件损坏；详见 [docs/charging.md](docs/charging.md) §11 |
| 桌面 | ✅ Ubuntu 26.04.1 + GNOME 50.1/Wayland + Vulkan Turnip；Chrome 159；IBus 中文输入；息屏/挂起/电源键可用 |
| 登录 | ✅ 已关闭 GDM 自动登录，开机后手动登录；旧登录 keyring 已备份并重置，使新的登录 keyring 能与新登录密码配套；Chrome 可能需要重新登录一次。文档不记录用户名/密码 |
| 传感器（#1） | ✅ SLPI Sensor Core：重力、陀螺仪、光线、距离、罗盘均读到数据；`iio-sensor-proxy` 正常；光线用平滑的 `tb9707f-als`；详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 方向 / 自动旋转 | ✅ **纯原生方案，helper 已彻底删除**：DTS 面板 `rotation = <90>` + iio-sensor-proxy 使用 Shio 180° 矩阵 + 属性广播补丁 0003/0005；GDM 使用原生 monitors.xml（DSI-1 2560x1600）。用户实测：横屏/竖屏方向正确、旋转跟随正常，锁定→解锁不再闪竖屏。连接鼠标时 Mutter 停止自动旋转（接受的行为）。应用列表“Y700 屏幕旋转”打开带当前状态开关的 GTK 窗口 |
| 自动亮度 | ✅ GNOME 原生 `ambient-enabled=false`（原生线性曲线会忽明忽暗）；当前由平滑 ALS 服务控制。GNOME 应用列表中有“Y700 自动亮度”切换器；它才是当前平滑 ALS 的开关。原生 Settings→Power 的 Automatic Screen Brightness 不控制该服务 |
| 视频硬解（#1） | ✅ H.264 / HEVC / VP9 720p/1080p/4K 8-bit 及 HEVC Main10、VP9 Profile 2 10-bit 通过 FFmpeg VA-API；直接 V4L2 无 IRIS 错误；Chrome 本地 4K/10-bit 通过；登录后经用户指定代理播放 YouTube 2160p60，GPU 进程占用 `/dev/video0`。详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 相机（最终版 camera14） | ✅ 前后摄可用：S5K4H7（前，`cci0_i2c1`，CSIPHY3，7-bit 0x10，GRBG）与 OV13B10（后，`cci1_i2c1`，CSIPHY1，0x36，BGGR）经新驱动 `CONFIG_VIDEO_Y700_CAMERA=y` probe、采集 RAW10。“Y700 相机”GTK4 应用：前后摄切换/旋转/自动曝光/软件白平衡；预览 gamma LUT + RAW→4×4 binning + MemoryTexture（Xvfb 前 30.0 / 后 29.8 fps）；“拍照”始终全幅（前 3264×2448 / 后 4208×3120，后摄自动对焦），优先 EGL/GLES GPU 去马赛克（freedreno FD650）、失败回退 CPU；后摄预览先出缓存焦点首帧再同流自动对焦（模糊绿边评分 + 64-DAC 爬山，约 1–1.4 秒）；GT9768 VCM 0x0c（VAF PM8150A L7，3.008V）。“开始录像”= `/dev/video15` IRIS 硬件 H.264 + Pulse 麦克风 AAC，居中 pad 到前 896×624/后 1152×784。限制：ISP 是本机用户态/软件 ISP；Spectra IPE/BPS/DSP 未接入主线；录像为预览分辨率、无 HEVC；无闪光灯。详见 [docs/camera-bringup.md](docs/camera-bringup.md) |
| GPS / GNSS | ❌ 本机 APQ 配置无 GNSS 固件/DT/权限声明，硬件链路不存在，无法通过驱动修复 |

详细实测、失败记录与命令见 [docs/status.md](docs/status.md)、
[docs/sensors-video.md](docs/sensors-video.md)、[docs/lessons-learned.md](docs/lessons-learned.md)。

## 仓库内容

- `kernel/`：Y700 DTS、精简内核配置、initramfs 源码。
- `patches/`：46 个 ShioUmiusi 补丁 + 14 个 Y700 补丁（`0049`–`0062`，0057–0061 为相机源码、DTS、GT9768/VAF 与 libcamera 所需接口，0062 补上 gauge voltage sysfs 属性）；逐项审计见
  [patches/README.md](patches/README.md)。用户态 iio-sensor-proxy 补丁在
  `patches/userspace/`（0003/0005 属性广播；无矩阵补丁）。
- `rootfs/sensors/`：最终实机使用的 systemd 服务、udev/D-Bus/polkit 配置以及两个 GNOME 应用
  （“Y700 自动亮度”切换器、“Y700 屏幕旋转”状态窗口）；`rootfs/gdm/monitors.xml` 为 GDM
  原生方向配置。安装与构建说明见
  [rootfs/sensors/README.md](rootfs/sensors/README.md)。
- `rootfs/camera/`：相机用户态源码：动态构建的 V4L2 helper（`y700-cam.c` + EGL/GLES
  GPU 全幅去马赛克可选路径）、GTK4“Y700 相机”应用与 desktop 文件；
  安装、用法与限制见 [rootfs/camera/README.md](rootfs/camera/README.md)。
- `scripts/`：initramfs、boot image、打包与辅助脚本。
- `docs/`：安全红线、状态、充电、显示、传感器/视频、相机调研、经验记录等。
- `artifacts/`、`work/`、`downloads/`：本机镜像/日志/资料（已忽略，不提交）。
- 含局域网地址/接口 MAC 的 NetworkManager 配置只保存在设备本机，不提交到仓库。

## 构建与源码布局（占位符表示本机路径）

- WSL 源码树：`/home/<user>/y700/linux`，分支 `y700-7.3.10`，HEAD `0bfcc8236`；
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

## 最终正式版验证（2026-12-23）

- 运行内核：`7.3.10-y700 #58 SMP PREEMPT Wed Dec 23 18:12:00 CST 2026`。
- 镜像：`artifacts/boot/boot-y700-7.3.10-camera14.img`（32,804,864 B，SHA-256
  `4f9a5250a588d5f33736d642fc271c0c44cecd63ee9b3ea11e41324490cc0e9d`）；
  `Image-camera14.gz` SHA-256
  `65ddb96845b68550b5fe882d910658c42ba52c51ef0e7181379afc71b6b514ce`。
- 发布 tag：`y700-7.3.10-r3`（最终正式版；同一提交的相机发布别名
  `y700-7.3.10-camera14-final`）。
- 安装后验证：仅刷 `boot_a` 并回读 SHA；重启进入 #58。
- 充电：最终启动后 `pm8150b-charger online=1,status=Charging,current_max=3000000`；
  `bq27z561-0 status=Charging`、current 约 +3–4 A、capacity 38%→40%（持续上升）。
- 相机回归：后摄 AF 预览选中 DAC 448/512（峰值 448 或 512）；全幅 GPU 拍照
  `isp(gpu)` 4208×3120 成功；无新 kernel WARNING/Call trace。
- dmesg：`tainted=0`，无 `WARNING:` 字样、无 Call trace；仍有 11 条既有驱动提示
  （DSI PHY deferred probe、FastRPC DMA range、Bluetooth HCI_IBS×2、rx_macro
  reg_defaults、SoundWire×4+SWR×1、ASoC MultiMedia1 路由），已逐条记录在
  [docs/status.md](docs/status.md) 的最终审计节，不影响已验证功能。
- 唯一最终内核 dmesg 修复：patch `0062` 加 `POWER_SUPPLY_ATTR(GAUGE_VOLTAGE)`，
  启动 `Property 76 skipped...` 归零，`/sys/class/power_supply/bq27z561-0/gauge_voltage`
  可读（4480）。
- 回退镜像保留：`artifacts/boot/boot-y700-7.3.10-va6.img`（r2）与 camera13
  `boot-y700-7.3.10-camera13.img`。

## 历史

- 发布 `y700-7.3.10-r1`（build #39，tag `y700-7.3.10-r1`）为早期稳定版；其细节保留在
  `docs/status.md` 历史记录与 `patches/README.md`。
- 最终正式版 `y700-7.3.10-r3`（kernel #58 / camera14；tag `y700-7.3.10-r3` 与
  `y700-7.3.10-camera14-final`）在 r2 基础上完成相机驱动/应用、GPU 拍照、硬件录像及告警修复。
- 发布 `y700-7.3.10-r2`（clean rebuild **#1**，tag `y700-7.3.10-r2`）在 r1 基础上增加了
  SLPI 传感器、IRIS/VA-API 视频硬解、A2DP 验证、纯原生自动旋转（helper 已删除）与
  自动亮度用户态修复。源码 HEAD 仍为 `0934a0ed2`，镜像为
  `artifacts/boot/boot-y700-7.3.10-va6.img`。

许可证：[GPL-2.0](LICENSE)。
