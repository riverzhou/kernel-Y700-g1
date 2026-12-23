# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10-y700 / Ubuntu 26.04.1 ARM64 移植

![Kernel](https://img.shields.io/badge/kernel-7.3.10--y700%20final-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

**English summary** — A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F,
Snapdragon 870 / SM8250-AC)** tablet: Linux **7.3.10-y700** (46 ShioUmiusi patches +
15 Y700 patches, ABL-DTB boot), minimal initramfs, and Ubuntu 26.04.1 ARM64 with
GNOME/Wayland. **Final official release: `y700-7.3.10-r4`**, kernel **#59**, boot image
`artifacts/boot/boot-y700-7.3.10-r4.img`, WSL source HEAD `77c9b5d40`;
rollback images (`va6`, camera13, r3/camera14) are retained.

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

## 当前状态（2026-12-24，最终正式版 r4 / kernel #59）

| 项目 | 状态 |
|---|---|
| 内核 / 启动 | ✅ Linux **7.3.10-y700** #59；当前 boot_a 为 **最终 r4** `artifacts/boot/boot-y700-7.3.10-r4.img`（SHA-256 `c3152170199cd0eafd1275f28a1871d9e69796d63278482910ab2ce728901aa7`）；WSL HEAD `77c9b5d40`，46 个 Shio patch + 15 个 Y700 patch（`0049`–`0063`）。历史 r3/#58（camera14）、camera13、`va6` 回退镜像保留；dmesg 终审见 docs/status.md |
| 显示 / 触控 | ✅ 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；外接 DP 4K60（4-lane HBR2）已实机确认 |
| 音频 | ✅ QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | ✅ QCA6390 WiFi + BT；已配对蓝牙键盘和蓝牙鼠标；A2DP 用蓝牙耳机验证（SBC，双耳测试音） |
| 电源 / 充电 | ✅ PM8150B stock 30 W 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A 已验证（12V/2.25A 已广告）；45W PPS 未移植。最终回归时遇到 AICL 卡在 500mA：重启重新初始化恢复，电量 28→40% 且持续上升，非硬件损坏；详见 [docs/charging.md](docs/charging.md) §11 |
| 桌面 | ✅ Ubuntu 26.04.1 + GNOME 50.1/Wayland + Vulkan Turnip；Chrome 159；IBus 中文输入；息屏/挂起/电源键可用 |
| 休眠 / 唤醒 | ✅ v7.3.10-r4 修复 NT36523 面板 resume 的 IBB regulator 超时（patch 0063）：不再让 kernel 禁用/重启用 bootloader 配置的 PM8150L LAB/IBB，面板 prepare 不再失败、触摸恢复不再因缺省面板 reset 而失败。RTC s2idle 自动唤醒验证 success=1 fail=0。GNOME 内手点挂起 + 电源键路径同 resume，待用户手测确认 |
| Vulkan 边界 | 🟡 GTK4 apps 默认 `GSK_RENDERER=vulkan`（Turnip freedreno ICD，env 已验证渲染成功）；GNOME Shell/Mutter 50.1 无 Vulkan compositor，仍用 Cogl EGL/OpenGL，无法叫“整个 GNOME 完全 Vulkan” |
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
- `patches/`：46 个 ShioUmiusi 补丁 + 15 个 Y700 补丁（`0049`–`0063`，0057–0061 为相机源码、DTS、GT9768/VAF 与 libcamera 所需接口，0062 补 gauge voltage sysfs 属性，0063 修复 suspend/resume 的面板 LAB/IBB 生命周期）；逐项审计见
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

- WSL 源码树：`/home/<user>/y700/linux`，分支 `y700-7.3.10`，HEAD `77c9b5d40`；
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

## 最终正式版验证（2026-12-24，r4 / kernel #59）

- 运行内核：`7.3.10-y700 #59 SMP PREEMPT Thu Dec 24 07:39:14 CST 2026`。
- 镜像：`artifacts/boot/boot-y700-7.3.10-r4.img`（32,804,864 B，SHA-256
  `c3152170199cd0eafd1275f28a1871d9e69796d63278482910ab2ce728901aa7`）；
  `Image-r4.gz` SHA-256
  `722f75bd387bf91458a2e8ef3f4aeb98757fff3cf5e0d819d5e5eab0c480fc6c`。
- 发布 tag：`y700-7.3.10-r4`（当前最终正式版）；上一版 `y700-7.3.10-r3` /
  `camera14`（#58）及 `va6`、camera13 回退镜像保留。
- 安装后验证：仅刷 `boot_a` 并回读 SHA；重启进入 #59。
- **挂起/唤醒回归**：s2idle 共三次自动唤醒验证：suspend1 一次、r4 两次（直接
  `rtcwake -m mem -s 12`，以及 `rtcwake -m no -s 15` 后 `systemctl suspend` 的
  logind/GNOME session 路径）。恢复后 r4 `suspend_stats success=2 fail=0`、`PM:
  suspend exit`；GNOME Shell PID 3918 与会话存活，恢复后无 `ibb: Enabled check
  timed out`、`panel-novatek ... failed to enable ibb regulator`、`NVT-ts-spi ...
  download firmware failed`，taint=0。根因及 0063 DTS 修复见
  [docs/status.md](docs/status.md) 与 [docs/power-suspend-chinese.md](docs/power-suspend-chinese.md)。
  **RTC 与 logind 挂起恢复已验证；物理电源键唤醒需用户最终手测（先前失败 boot
  已证明 power key 会产生 resume，只是当时 panel prepare 失败）。**
- 恢复后仍可见既有 SLPI `sensor_process` crash（remoteproc 自动恢复）与
  `geni_i2c 884000`/bq27xxx 温度瞬时读错，未在本轮修复；它们不影响显示/触摸恢复。
- **Vulkan 边界**：GTK4 apps 的环境已设 `GSK_RENDERER=vulkan` +
  `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/freedreno_icd.json`（system、user
  environment.d 与 `/etc/environment`）；Xvfb 下 `gtk4-rendernode-tool render
  --renderer=vulkan` (仅 Turnip ICD) 渲染成功，与 GL 输出逐像素相同。GNOME Shell /
  Mutter 50.1 只链接 Clutter/Cogl + EGL/GLES（libmutter 无 Vulkan 字符串），没有
  Vulkan compositor，因此不能声称“整个 GNOME 完全跑在 Vulkan”；Files、Settings 等
  GTK4 应用才走 GSK Vulkan。下次登录生效，验证：
  `systemctl --user show-environment | grep GSK_RENDERER`。
- dmesg：干净启动 `tainted=0`、无 `WARNING:`/Call trace；仍有 11 条既有驱动提示
  （DSI PHY deferred probe、FastRPC DMA range、Bluetooth HCI_IBS×2、rx_macro
  reg_defaults、SoundWire×4+SWR×1、ASoC MultiMedia1 路由）；恢复后的 SLPI/I2C
  瞬态见上。旧 r3 阶段缓解的 `Property 76` 仍为 0，`gauge_voltage` 可读。
- 回退镜像：`artifacts/boot/boot-y700-7.3.10-va6.img`（r2）、
  `boot-y700-7.3.10-camera13.img`、`boot-y700-7.3.10-camera14.img`（r3/#58）。

## 历史

- 最终正式版 `y700-7.3.10-r4`（kernel #59；tag `y700-7.3.10-r4`）修复 suspend/resume 面板 LAB/IBB 问题，并将 GTK4 应用设为 Vulkan 渲染；其余同 r3。
- 发布 `y700-7.3.10-r1`（build #39，tag `y700-7.3.10-r1`）为早期稳定版；其细节保留在
  `docs/status.md` 历史记录与 `patches/README.md`。
- 上一最终正式版 `y700-7.3.10-r3`（kernel #58 / camera14；tag `y700-7.3.10-r3` 与
  `y700-7.3.10-camera14-final`）在 r2 基础上完成相机驱动/应用、GPU 拍照、硬件录像及告警修复。
- 发布 `y700-7.3.10-r2`（clean rebuild **#1**，tag `y700-7.3.10-r2`）在 r1 基础上增加了
  SLPI 传感器、IRIS/VA-API 视频硬解、A2DP 验证、纯原生自动旋转（helper 已删除）与
  自动亮度用户态修复。源码 HEAD 仍为 `0934a0ed2`，镜像为
  `artifacts/boot/boot-y700-7.3.10-va6.img`。

许可证：[GPL-2.0](LICENSE)。
