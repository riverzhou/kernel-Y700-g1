# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10-y700 / Ubuntu 26.04.1 ARM64 移植

![Kernel](https://img.shields.io/badge/kernel-7.3.10--y700%20r2-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

**English summary** — A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F,
Snapdragon 870 / SM8250-AC)** tablet: Linux **7.3.10-y700** (46 ShioUmiusi patches + 8
Y700 patches, ABL-DTB boot), minimal initramfs, and Ubuntu 26.04.1 ARM64 with
GNOME/Wayland. Current release: **y700-7.3.10-r2**, clean rebuild **#1** from source
HEAD `0934a0ed2` (same source as previous development build #44).

**Working:** display + touch (NT36523), WiFi/BT (QCA6390), speakers/mics (WCD9385 +
2× CS35L45), USB-C DP 4K60, USB3, USB-C PD charging up to 27 W, s2idle suspend,
power key/screen toggle, Chinese IME, GNOME/Vulkan (Turnip), Google Chrome (official
ARM64 deb), SLPI sensors (accelerometer, gyroscope, light, proximity, compass),
Bluetooth A2DP, and hardware video decode (H.264/HEVC/VP9, 8/10-bit via qcom-iris +
VA-API/V4L2); Chrome YouTube 2160p60 through the user-specified proxy is verified.

**Not yet / parked:** 45 W PPS charging (needs 2× SMB1396 charge pump); camera
bring-up is **parked for a dedicated follow-up session** (mainline lacks a S5K4H7
driver and the OV13B10 driver lacks DT/clock support; camera stays disabled).
GPS/GNSS is absent on this APQ configuration (no modem/GNSS firmware, DT nodes or
permission declarations), so it cannot be fixed by a driver.

> **硬件安全最高原则：** 任何电压、电流、时钟、GPIO 电平、时序、PDO 参数必须逐项以
> **本机**原厂 DTBO / 官方固件 / 实测证据核对；不得从其它机型（包括同为 SM8250 的
> 设备）猜测或试错。没有核对清楚的电源/充电参数，宁可不启用驱动。详见
> [docs/safety.md](docs/safety.md)。

> **文档隐私约定：** 本仓库的文档不记录用户名、密码、登录凭据、IP 地址、MAC 地址、
> 序列号或邮件地址。访问方式与凭据只保存在本机/密码管理器，不提交到仓库；后续更新
> 文档时也不得加入这些信息。本文中的 `<user>`、`<IP>` 等均为占位符。

## 当前状态（2026-12-23，发布 r2 / clean rebuild #1）

| 项目 | 状态 |
|---|---|
| 内核 / 启动 | ✅ Linux **7.3.10-y700** clean rebuild **#1**；ABL-DTB 启动，极简静态 initramfs；当前 boot_a 为 `artifacts/boot/boot-y700-7.3.10-va6.img`（SHA-256 `c7378ed0…34dd531`）；WSL 内核树 HEAD `0934a0ed2`，46 个 Shio patch + 8 个 Y700 patch（`0049`–`0056`）。clean rebuild 后测得 kernel 1.746s + userspace 3.893s = 5.640s，graphical.target 3.850s |
| 显示 / 触控 | ✅ 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；外接 DP 4K60（4-lane HBR2）已实机确认 |
| 音频 | ✅ QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | ✅ QCA6390 WiFi + BT；已配对蓝牙键盘和蓝牙鼠标；A2DP 用蓝牙耳机验证（SBC，双耳测试音） |
| 电源 / 充电 | ✅ PM8150B stock 30 W 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A、12V/2.25A（27W）；45W 未移植。详见 [docs/charging.md](docs/charging.md) |
| 桌面 | ✅ Ubuntu 26.04.1 + GNOME 50.1/Wayland + Vulkan Turnip；Chrome 159；IBus 中文输入；息屏/挂起/电源键可用 |
| 登录 | ✅ 已关闭 GDM 自动登录，开机后手动登录；旧登录 keyring 已备份并重置，使新的登录 keyring 能与新登录密码配套；Chrome 可能需要重新登录一次。文档不记录用户名/密码 |
| 传感器（#1） | ✅ SLPI Sensor Core：重力、陀螺仪、光线、距离、罗盘均读到数据；`iio-sensor-proxy` 正常；光线用平滑的 `tb9707f-als`；详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 方向 / 自动旋转 | ✅ **纯原生方案，helper 已彻底删除**：DTS 面板 `rotation = <90>` + iio-sensor-proxy 使用 Shio 180° 矩阵 + 属性广播补丁 0003/0005；GDM 使用原生 monitors.xml（DSI-1 2560x1600）。用户实测：横屏/竖屏方向正确、旋转跟随正常，锁定→解锁不再闪竖屏。连接鼠标时 Mutter 停止自动旋转（接受的行为）。应用列表“Y700 屏幕旋转”打开带当前状态开关的 GTK 窗口 |
| 自动亮度 | ✅ GNOME 原生 `ambient-enabled=false`（原生线性曲线会忽明忽暗）；当前由平滑 ALS 服务控制。GNOME 应用列表中有“Y700 自动亮度”切换器；它才是当前平滑 ALS 的开关。原生 Settings→Power 的 Automatic Screen Brightness 不控制该服务 |
| 视频硬解（#1） | ✅ H.264 / HEVC / VP9 720p/1080p/4K 8-bit 及 HEVC Main10、VP9 Profile 2 10-bit 通过 FFmpeg VA-API；直接 V4L2 无 IRIS 错误；Chrome 本地 4K/10-bit 通过；登录后经用户指定代理播放 YouTube 2160p60，GPU 进程占用 `/dev/video0`。详见 [docs/sensors-video.md](docs/sensors-video.md) |
| 相机 | ⏸ **暂缓（专项处理）**：后摄 OV13B10 + GT9768、前摄 S5K4H7；主线缺 S5K4H7 驱动，OV13B10 驱动只有 ACPI 匹配且要求 19.2 MHz（本机 DTBO 为 24 MHz）；camss/camcc/cci 仍 disabled，未上电。见 [docs/camera-bringup.md](docs/camera-bringup.md) |
| GPS / GNSS | ❌ 本机 APQ 配置无 GNSS 固件/DT/权限声明，硬件链路不存在，无法通过驱动修复 |

详细实测、失败记录与命令见 [docs/status.md](docs/status.md)、
[docs/sensors-video.md](docs/sensors-video.md)、[docs/lessons-learned.md](docs/lessons-learned.md)。

## 仓库内容

- `kernel/`：Y700 DTS、精简内核配置、initramfs 源码。
- `patches/`：46 个 ShioUmiusi 补丁 + 8 个 Y700 补丁（`0049`–`0056`）；逐项审计见
  [patches/README.md](patches/README.md)。用户态 iio-sensor-proxy 补丁在
  `patches/userspace/`（0003/0005 属性广播；无矩阵补丁）。
- `rootfs/sensors/`：最终实机使用的 systemd 服务、udev/D-Bus/polkit 配置以及两个 GNOME 应用
  （“Y700 自动亮度”切换器、“Y700 屏幕旋转”状态窗口）；`rootfs/gdm/monitors.xml` 为 GDM
  原生方向配置。安装与构建说明见
  [rootfs/sensors/README.md](rootfs/sensors/README.md)。
- `scripts/`：initramfs、boot image、打包与辅助脚本。
- `docs/`：安全红线、状态、充电、显示、传感器/视频、相机调研、经验记录等。
- `artifacts/`、`work/`、`downloads/`：本机镜像/日志/资料（已忽略，不提交）。
- 含局域网地址/接口 MAC 的 NetworkManager 配置只保存在设备本机，不提交到仓库。

## 构建与源码布局（占位符表示本机路径）

- WSL 源码树：`/home/<user>/y700/linux`，分支 `y700-7.3.10`，HEAD `0934a0ed2`；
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
- 相机在驱动/时钟/寄存器审计完成前保持 disabled，不给相机上电。
- 原厂专有固件、完整镜像、dump、私钥和真实凭据不提交到 Git。
- 更新文档前检查：不加入用户名、密码、IP、MAC、序列号、邮箱、真实账号/设备名。

## 历史

- 发布 `y700-7.3.10-r1`（build #39，tag `y700-7.3.10-r1`）为早期稳定版；其细节保留在
  `docs/status.md` 历史记录与 `patches/README.md`。
- 发布 `y700-7.3.10-r2`（clean rebuild **#1**，tag `y700-7.3.10-r2`）在 r1 基础上增加了
  SLPI 传感器、IRIS/VA-API 视频硬解、A2DP 验证、纯原生自动旋转（helper 已删除）与
  自动亮度用户态修复。源码 HEAD 仍为 `0934a0ed2`，镜像为
  `artifacts/boot/boot-y700-7.3.10-va6.img`。

许可证：[GPL-2.0](LICENSE)。
