# Y700 (TB-9707F) 工程协作指南

本文件是 Y700 仓库的操作入口。**先读 [README.md](README.md)、[docs/safety.md](docs/safety.md)、
[docs/status.md](docs/status.md) 和 [docs/lessons-learned.md](docs/lessons-learned.md)。**
时间基准：2026-12-23（Asia/Shanghai）。

> **文档隐私规则：** 任何文档都不得写入用户名、密码、登录凭据、IP 地址、MAC 地址、
> 序列号或邮件地址。访问方式/凭据只保存在本机或密码管理器，不提交到仓库。文档中的
> `<user>`、`<IP>`、`<MAC>` 等均为占位符。更新文档后要检查是否有真实凭据/网络地址残留。

## 0. 最高原则（用户明确要求，优先于一切进度）

> **绝对不能把硬件搞坏。** 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数
> 必须逐项与**本机**原厂 DTBO / 官方固件 / 实测证据核对后才能写入；不能从其它 SM8250
> 机型猜参数；不确定就保持原厂状态或不启用驱动。详见 [docs/safety.md](docs/safety.md)。

## 1. 当前状态（2026-12-23，release r2 + camera bring-up）

- 设备：Lenovo Legion Y700 Gen1，**TB-9707F**，SM8250-AC（Snapdragon 870），12 GB RAM，
  256 GB UFS。Bootloader 已解锁；**不要再上锁**。
- 内核：Linux **7.3.10-y700**；当前 boot_a 为**最终相机版内核 #58**，
  `artifacts/boot/boot-y700-7.3.10-camera14.img`（SHA-256
  `4f9a5250a588d5f33736d642fc271c0c44cecd63ee9b3ea11e41324490cc0e9d`）。
  WSL 源码树 HEAD `0bfcc8236`，分支 `y700-7.3.10`；46 个 ShioUmiusi patch +
  14 个 Y700 patch（`0049`–`0062`），详见 [patches/README.md](patches/README.md)。
- 当前发布 tag：`y700-7.3.10-r2`（clean rebuild，源码与 #44 相同，boot 仍为
  `artifacts/boot/boot-y700-7.3.10-va6.img`，SHA-256 `c7378ed0…34dd531`）。
- **最终相机发布 tag：`y700-7.3.10-camera14-final`**（kernel #58 / camera14；回退
  `va6` 与 camera13 镜像保留）。
- 历史发布：`y700-7.3.10-r1`（build #39，tag `y700-7.3.10-r1`）保留作回退参考。
- 运行环境：Ubuntu 26.04.1 ARM64，GNOME 50.1/Wayland + Vulkan Turnip，Chrome 159，
  IBus 中文输入；已关闭 GDM 自动登录，开机后手动登录。旧登录 keyring 已备份并重置，
  Chrome 可能需要重新登录一次。**用户名/密码/访问地址不写入文档。**
- 已实机验证：显示/触控、WiFi/BT、音频、USB-C DP 4K60、USB3、PD 充电（最高 27 W）、
  s2idle、电源键/息屏、中文输入、SLPI 传感器（重力/陀螺/光线/距离/罗盘）、
  Bluetooth A2DP、视频硬解（H.264/HEVC/VP9 8/10-bit）及 Chrome 经用户指定代理的
  YouTube 2160p60。
- 相机（最终发布 camera14，kernel #58）：前摄 S5K4H7 与后摄 OV13B10 已由
  `CONFIG_VIDEO_Y700_CAMERA=y` 驱动 probe、实机采集 RAW10；新增
  `camss`/`camcc`/`cci0`/`cci1` 内建启用与 `&cci0_i2c1`/`&cci1_i2c1` 节点。
  “Y700 相机” GTK4 应用可切换前后摄、自动曝光/软件白平衡、对焦并保存 JPEG；
  GT9768 VCM 在 7-bit 0x0c，经同 CCI 总线写入（VAF=PM8150A L7 3.008V）并做
  粗/细 DAC 扫描的梯度自动对焦；应用“拍照”用全分辨率双线性去马赛克（前
  3264×2448、后 4208×3120；全幅拍照优先 EGL/GLES GPU 去马赛克、失败回退 CPU），预览默认 raw→4×4 binning（约 30/30 fps，Xvfb 实测；前 GRBG / 后 BGGR；后摄预览先出缓存首帧再同流自动 AF，模糊绿边评分+64-DAC 爬山约 1–2 秒）
  的软件 ISP；录像用 IRIS 编码器 `/dev/video15`（h264_v4l2m2m + Pulse 默认
  麦克风 AAC，ffmpeg pad 到宽度 128 对齐）；
  libcamera 0.7 已能枚举两摄并以 30 fps 采全分辨率软件 ISP 流，但因缺 sensor helper
  输出偏暗（实验性），尚未打通 PipeWire；不得写成“发布完成”。上电参数均已回到本机 DTBO/vendor module 证据，
  后续仍须遵守最高原则，详见 [docs/camera-bringup.md](docs/camera-bringup.md)。
- 未完成/暂缓：
  - GPS/GNSS：本机 APQ 无 GNSS 固件/DT/权限声明，硬件链路不存在，不能通过驱动修复。
  - 45 W PPS 充电（需 2× SMB1396 泵）尚未移植。
- 网络/访问：设备通过局域网 SSH 访问；**地址、用户名、密码不记录在仓库**。具体连接信息
  由用户在本机提供/保存。生产 initramfs 不创建 RNDIS/ACM gadget；救援镜像保留 USB
  RNDIS/ACM 调试（链路本地地址，不在文档记录数值）。

## 2. 最近的关键用户态修复（不要回退）

### 传感器 / 自动旋转

- SLPI Sensor Core 由 `hexagonrpcd` + `libssc` + `iio-sensor-proxy` 3.9 SSC 栈提供。
  `hexagonrpcd-sdsp.service`、`iio-sensor-proxy.service`、`tb9707f-als.service` 均为系统服务。
- **iio-sensor-proxy 属性广播修复**：3.9 原始代码只向已 claim 的客户端发
  `PropertiesChanged`，而 Mutter 要先看到 `HasAccelerometer=true` 才 claim，形成死锁
  （`PanelOrientationManaged=false`，自动旋转不跟随）。已应用
  `patches/userspace/0003-iio-sensor-proxy-broadcast-presence.patch`：初始 `PROP_ALL` 与
  驱动变化时向总线广播 `Has*` 属性。**构建必须 `meson configure -Dssc-support=enabled`**
  （默认 `auto` 不会编入 SSC 驱动）。
- **加速度计矩阵（最终原生方案）**：保留 Shio 0002 的 180° 矩阵
  `parse_mount_matrix("-1,0,0;0,-1,0;0,0,1", &fixed)`，DTS 面板保持
  `rotation = <90>;`。**不要再应用旧的 0004 90° 矩阵补丁**（已删除）：90° 矩阵只在旧
  helper 直接设置 DisplayConfig transform 时有效；与 Mutter 原生 panel orientation 叠加会差 90°。
  用户实测最终组合：横屏/竖屏方向正确、旋转跟随正常，锁定→解锁不再闪竖屏。
- `iio-sensor-proxy.service` 使用 `Restart=always`、`RestartSec=1`、`StartLimitIntervalSec=0`
  重试到 SLPI 发现完成；**不要加 ExecStartPre sleep**（8 秒等待曾让开机黑屏从约 6 秒
  增至约 12 秒）。
- **自动旋转开关**：Mutter `PanelOrientationManaged=true` 时，GNOME 快速设置显示
  “自动旋转”开关。连接蓝牙鼠标/键盘后 GNOME 把设备当笔记本，`touch-mode=false`，
  该开关会隐藏，自动旋转停止（用户已接受此行为）；此时：
  - GNOME 应用列表的 **“Y700 屏幕旋转”** 打开 GTK 状态窗口（`y700-rotate-app`），
    显示当前旋转锁定状态并切换 `orientation-lock` GSetting；旧的 `y700-rotate-toggle`
    仍可作 CLI 切换。
- **自动旋转 helper 已彻底删除**：设备上的 `/usr/local/bin/y700-autorotate.py`、系统级和
  用户级 `y700-autorotate.service` 及仓库文件均已删除。GDM 使用原生
  `rootfs/gdm/monitors.xml`（DSI-1 2560x1600，无个人序列号）；iio 使用 0003/0005
  广播补丁。不要再恢复 helper；不要把矩阵改回 90° 或删除 DTS rotation=90。

### 自动亮度

- GNOME 原生 `ambient-enabled` 当前为 **false**（原生线性曲线会忽明忽暗）。
- 当前生效的是 `tb9707f-als.service` 的平滑 ALS；GNOME 应用列表中的
  **“Y700 自动亮度”** 是它的开关（`y700-als-toggle` + `.desktop` + polkit 规则，规则按
  UID 1000 授权，不写用户名）。用户如果找到的是 GNOME 原生 Settings→Power 的
  Automatic Screen Brightness 开关，那是原生处理器的开关，**不控制**当前平滑 ALS。
- `tb9707f-als.service` 仍为系统服务；不要在没有确认的情况下同时启用 GNOME 原生环境光处理，
  否则两个处理器会争抢背光。

### 登录 / keyring

- GDM `AutomaticLoginEnable=false`；需要手动登录。登录账号已按用户要求改名并改密码，
  主目录已迁移；**具体用户名/密码不写入仓库**。
- 旧 `login.keyring` 已备份到系统管理目录并从用户 keyring 目录移出，让首次手动登录创建
  新的登录 keyring。旧 Chrome 保存的密码/cookie 可能需要重新登录。
- 旧的系统备份（`/etc`、旧 keyring）在系统管理目录，不在仓库；不要在文档记录其完整路径
  中的用户名。

## 3. 环境与路径（占位符）

- Windows 工作区：`D:\GitHub\Y700`（本仓库）。Git 远端配置在本机；**文档不写 GitHub
  用户名或含用户名的远端 URL**。
- WSL1：`wsl.exe -d Ubuntu-26.04 -u root -- bash ...`；源码在
  `/home/<user>/y700/linux`（分支 `y700-7.3.10`），构建在 `O=build-next`
  （Clang 23 + LLD + ThinLTO）；`O=build-gcc` 为 GCC 对照。
- WSL 构建必须用 ext4 路径（不要放在 `/mnt/d` 的 NTFS 路径，大小写冲突）。
- 常用工具：Windows Python（paramiko/requests/websocket-client）、WSL Python3、
  7-Zip、Android SDK platform-tools（adb/fastboot）；WSL 内 `clang 23`、
  `aarch64-linux-gnu-gcc`。路径中的用户目录用 `<user>` 占位。
- 外网慢时可用用户指定的 HTTP 代理；**代理地址不写入文档**，由用户在本机提供。
- 关键文档：
  - [docs/safety.md](docs/safety.md) — 硬件安全红线。
  - [docs/status.md](docs/status.md) — 时间线、实验/失败记录与当前状态（敏感信息已脱敏）。
  - [docs/lessons-learned.md](docs/lessons-learned.md) — 经验集中版。
  - [docs/sensors-video.md](docs/sensors-video.md) — 传感器、视频硬解、YouTube/A2DP 证据。
  - [docs/camera-bringup.md](docs/camera-bringup.md) — 相机 bring-up 证据、限制与待办。
  - [docs/camera-isp-dsp-research.md](docs/camera-isp-dsp-research.md) — 原厂 ISP/DSP 架构、主线 CAMSS 能力边界与其他厂商方案调研。
  - [patches/README.md](patches/README.md) — 内核补丁审计；
    [rootfs/sensors/README.md](rootfs/sensors/README.md) — 用户态传感器配置/补丁。

## 4. 设备访问与刷机（文档不记录凭据）

- 生产系统通过局域网 SSH 访问；凭据由用户在本机提供。**不要**把地址、用户名、密码写进
  README/AGENTS/docs 或提交到 Git。
- 有线网卡/生产 initramfs 不创建 RNDIS/ACM；救援镜像 `artifacts/boot/boot-y700-abl-mem.img`
  保留 USB RNDIS/ACM 调试通道，链路本地地址不在此记录。
- fastboot 命令用 Python `subprocess.run(..., timeout=...)` 并确保超时后 kill；不要用
  shell `timeout` 包 Windows fastboot（可能留下占用 USB 的僵尸进程）。
- 只允许写 `boot_a`。**不要**写 `boot_b`、`dtbo`、`vbmeta`、`xbl/abl/tz`、`modem` 等分区。
- 刷机流程：上传镜像到设备临时目录 → `dd` 到 `boot_a` → 回读 SHA 校验 → reboot；
  等约 30 秒再检查 `uname -a`/`uptime`，不要相信刷新后立即出现的旧会话。
- `qbootctl` + `tb9707f-boot-successful.service` 已安装启用；不要用 Linux `qbootctl -s`
  （会破坏 A/B GPT type GUID）。
- 救援：slot b 原厂 Android 仍在；重试耗尽 ABL 会回 fastboot 或 slot b。不要自行上锁。

## 5. 构建与补丁要点

- 最终构建脚本：`work/build_final.sh`（复制 config → olddefconfig → dtb → Image）。
- 打包：`work/pack_stage.sh <name>`（wrap → gzip → pack_boot → rootfs artifacts）。
- 必须带 `LOCALVERSION=`（空串）以免 `uname -r` 追加 `+`；`CONFIG_LOCALVERSION="-y700"`。
- 配置中保留：`CONFIG_LOCALVERSION="-y700"`、`CONFIG_QCOM_FASTRPC=y`、`MEDIA_SUPPORT=y`、
  `VIDEO_QCOM_IRIS=y`、`# CONFIG_VIDEO_QCOM_VENUS is not set`、SLPI/CDSP/Venus 节点 okay；
  相机专项已启用 `CONFIG_VIDEO_QCOM_CAMSS=y`、`SM_CAMCC_8250=y`、`I2C_QCOM_CCI=y`、
  `VIDEO_Y700_CAMERA=y`、`VIDEOBUF2_DMA_SG=y`、`V4L2_FWNODE/ASYNC=y`，
  设备树 `camss`/`camcc`/`cci0`/`cci1` status okay。initramfs 需带
  `qcom/sm8250/{adsp,slpi,cdsp,venus}.mbn`。
- 充电：`CONFIG_CHARGER_QCOM_PM8150B=y` 默认只读；只有 cmdline
  `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1` 才启用 stock 写路径；
  **不要开 `set_float_voltage=1`**，不要写 9.2 A（需先移植泵）。
- 补丁：`patches/0001`–`0048` 为 ShioUmiusi 原始 patch（0019/0027 未应用，理由见
  patches/README）；`patches/0049`–`0062` 为 Y700 补丁；用户态补丁在
  `patches/userspace/`；相机用户态源码在 `rootfs/camera/`。
- 内核/用户态镜像、完整原厂镜像、dump、私钥不提交 Git。

## 6. 文档与沟通约定

- 与用户用简体中文。重要发现/失败/状态变化立刻写进 `docs/status.md`，README 状态表同步更新。
- 不要夸大：未实机验证的硬件支持只能写“未验证/计划/暂缓”。
- 文档不写真实用户名/密码/IP/MAC/序列号/邮箱/设备名；用 `<user>`、`<IP>` 等占位符。
- 不提交 `downloads/`、`artifacts/`、`work/` 下的日志/镜像；提交前检查 `git status`。
- 相机专项已恢复：只能使用本机 DTBO/vendor module 证据，保留相机测试镜像与
  `va6` 回退镜像；不确定的参数继续禁用，不猜写。
