# 传感器、视频解码与相关子系统（2026-12-23）

本文记录 `y700-7.3.10-r1` 之后的实机工作。**未验证的项目不写成已完成。**

## 1. 当前结果总览

| 项目 | 状态 | 实机证据 / 备注 |
|---|---|---|
| 重力感应（加速度计） | ✅ 工作 | SLPI → libssc → iio-sensor-proxy；`HasAccelerometer=true`，方向 `normal`（横屏支架）；用户确认方向正确 |
| 陀螺仪 | ✅ 工作 | 同一个 SLPI Sensor Core；`ssccli --sensor gyroscope` 连续返回三轴角速度 |
| 光线传感器 | ✅ 工作 | `HasAmbientLight=true`，`LightLevel` 从约 4 到 60+ lux 随环境变化 |
| 距离传感器 | ✅ 工作 | `HasProximity=true`，`ProximityNear=false`；同属 SSC |
| 电子罗盘 | ✅ 工作 | `monitor-sensor` 能看到 heading 连续变化（约 137–142°） |
| GPS/GNSS | ❌ 本机无此硬件/固件 | `androidboot.baseband=apq`；原厂权限无 `android.hardware.location.gps.xml`；base DTB/DTBO 无 GNSS/Modem 节点；`modem_image` 无 `modem.mdt`/GNSS 固件；只有通用 `tloc_daemon`/`liblocation` 残留 |
| 相机 | ⏳ 未修复 | 硬件存在：后摄 OV13B10 + GT9768 + EEPROM，前摄 S5K4H7；mainline 有 OV13B10 与 GT9769 驱动但**没有 S5K4H7 驱动**，CAMSS/CAMCC 未启用/未验证；保持禁用，不冒险上电 |
| Bluetooth A2DP | ✅ 工作 | 已配对/连接 蓝牙耳机（`<MAC>`）；PipeWire 节点 `bluez_output.<MAC>`，codec `sbc`；通过默认 sink 播放 3 秒 440/660Hz 测试音，流显示 `playback_FL/FR -> 蓝牙耳机 [active]`；用户确认双耳都听到 |
| 视频硬解（V4L2/IRIS） | ✅ 工作 | H.264、HEVC、VP9 的 720p/1080p/4K 8-bit，HEVC Main10、VP9 Profile 2 10-bit；FFmpeg VA-API 与直接 V4L2 均实机通过 |
| Chrome 本地 4K 硬解 | ✅ 工作 | Chrome 159 播放 4K H.264/VP9、720p 10-bit HEVC/VP9，GPU 进程打开 `/dev/video0`，`corruptedVideoFrames=0` |
| Chrome YouTube 4K | ✅ 工作 | 用户登录后，Chrome 159 在 YouTube 将 `Gran Turismo 7 PC 4K (Early Release)` 切到 **2160p60**，实测 3840×2160、连续播放、`corruptedVideoFrames=0`；GPU 进程持有 `/dev/video0`，`dmesg` 无 IRIS 错误 |

当前内核：**7.3.10-y700 #44**，`2026-12-23 08:21:03 CST`。当前 `boot_a` 内容来自
`artifacts/boot/boot-y700-7.3.10-va3.img`（SHA-256
`b0331e4cab724538655b56a4e4cbe7a8957e63a24e085cfd4458ee3f1b9a22e5`）。

## 2. 内核改动

新增两个内核提交（`patches/0055`、`0056`）：

- `0055 media: iris: fix SM8250 HFI Gen1 decode EOS and add VA-API support`
  - SM8250 Venus 固件对 H.264/HEVC 的 EOS 输入地址必须是 NULL；VP9 保留原 `0xdeadb000`。
  - 接受与真实 capture buffer 分离的 drain EOS marker；对 LAST 之后重复的零长度空完成包不再把 session 置 ERROR。
  - 增加 `DISPLAY_DELAY` / `DISPLAY_DELAY_ENABLE` V4L2 控制、`HFI_PROPERTY_PARAM_VDEC_OUTPUT_ORDER`
    和 decoder capture queue 的 64 buffer 上限（qcom-va-driver 需要）。
  - Gen1 10-bit：识别 `event.bit_depth == 0x20002`，协商 P010，设置 256 对齐 stride，
    允许 HEVC Main10 / VP9 profile 2；8-bit 继续用 NV12。
- `0056 arm64: dts: qcom: y700: enable SLPI, CDSP and Venus`
  - `&slpi`、`&cdsp`、`&venus` 改为 `status = "okay"`，固件路径保持 `qcom/sm8250/{slpi,cdsp,venus}.mbn`。

配置 `kernel/config/y700-abl-lean.config` 从只读基线改为：

```
CONFIG_QCOM_FASTRPC=y
CONFIG_MEDIA_SUPPORT=y
CONFIG_VIDEO_DEV=y
CONFIG_V4L2_MEM2MEM_DEV=y
CONFIG_VIDEO_QCOM_IRIS=y
# CONFIG_VIDEO_QCOM_VENUS is not set
CONFIG_VIDEOBUF2_CORE=y
CONFIG_VIDEOBUF2_V4L2=y
CONFIG_VIDEOBUF2_MEMOPS=y
CONFIG_VIDEOBUF2_DMA_CONTIG=y
# olddefconfig leaves VMALLOC/DMA_SG as m; not needed by IRIS
CONFIG_VIDEOBUF2_VMALLOC=m
CONFIG_VIDEOBUF2_DMA_SG=m
```

`scripts/build_initramfs.py` 现在把 `qcom/sm8250/slpi.mbn`、`cdsp.mbn`、`venus.mbn`
打进 initramfs（SLPI/CDSP 在 rootfs 挂载前启动；IRIS 在第一次 open 时请求 venus）。
同样的三个固件已安装到设备 `/lib/firmware/qcom/sm8250/`，供 rootfs 挂载后/remoteproc 重载使用。
固件来源是本机 `downloads/ota361/fw-mbn/`（由官方 `.361` 的 modem 分区拼接）。

## 3. 传感器栈

### 3.1 内核/固件状态

`/sys/class/remoteproc`：`slpi`、`cdsp`、`adsp` 均 running；FastRPC 设备：
`/dev/fastrpc-sdsp`、`/dev/fastrpc-adsp`、`/dev/fastrpc-cdsp` 存在。

### 3.2 用户态组件

按 ShioUmiusi 的 TB-9707F_Ubuntu 参考栈，在设备本机（arm64）编译：

- `hexagonrpcd` 0.5.0 + `platform/sources/hexagonrpc/patches` 7 个补丁（sns_registry、
  writable registry、静态 PD、大回调、虚拟目录等）；安装 `/usr/bin/hexagonrpcd` 与
  `libhexagonrpc.so.0.5`。
- `libssc` 0.4.4；安装 `/usr/lib/aarch64-linux-gnu/libssc.so.2`、`ssccli`。
- `iio-sensor-proxy` 3.9，`-Dssc-support=enabled`，带 `claim-before-driver` 补丁和
  本机挂载矩阵补丁；安装 `/usr/libexec/iio-sensor-proxy`、`monitor-sensor`。
- `tb9707f-als`（Shio 的环境光→背光守护进程），带平滑/迟滞/手动覆盖。

板级传感器配置来自本机 `vendor.img`：`/usr/share/qcom/sm8250/Lenovo/tb9707f/`
下 49 个 `sensors/config` 文件、`sns_reg.conf`、acdb/socinfo；**不把 persist 校准数据放进仓库**。

`tb9707f-sensors` 首次运行把 persist 的 `sensors/registry/registry` 复制到
`/var/lib/hexagonrpcd/registry`（264 个条目），以后 DSP 只写这个副本。
最初的 Shio unit 在 `ProtectSystem=strict` + `DevicePolicy=closed` 下既没有 `/run` 写权限，
也看不到 `/dev/sda2`，helper 会报 “cannot read persist”。已修正：
helper 的临时挂载点改为 `/var/lib/hexagonrpcd/persist-mnt`（位于可写状态目录），
unit 增加只读设备许可 `DeviceAllow=/dev/sda2 r` 和
`DeviceAllow=/dev/disk/by-partlabel/persist r`（仍是 `mount -o ro`）。
删除整个 `/var/lib/hexagonrpcd` 后做 fresh-state 实测：systemd 沙箱内 helper 输出
`seeded 264 registry entries from /var/lib/hexagonrpcd/persist-mnt`，服务正常启动。

服务单元（均已 enable）：

- `hexagonrpcd-sdsp.service`：为了打破 “graphical.target → hexagon → graphical.target” 的
  ordering cycle，改为 `After/Wants=display-manager.service`；并去掉对
  `tb9707f-fastrpc.service` 的依赖（本内核 FastRPC 是 built-in，不需要 modprobe）。
- `iio-sensor-proxy.service`：After/Wants `hexagonrpcd-sdsp.service`。
- `tb9707f-fastrpc.service`：已 disable（不参与启动）。
- `tb9707f-als.service`：已 enable（见 3.4）。

`60-iio-sensor-proxy.rules` 给 `fastrpc-adsp*` / `fastrpc-sdsp*` 增加
`IIO_SENSOR_PROXY_TYPE="ssc-accel ssc-proximity ssc-light ssc-compass"`；系统重启后
udev 自动触发 `iio-sensor-proxy.service`。

### 3.3 挂载矩阵与朝向

固件上报的加速度计挂载矩阵全 0，iio-sensor-proxy 原本退回单位矩阵。
Shio 的补丁先用了 180° 矩阵，但在本机**横放在手机支架**时 D-Bus 报 `right-up`，GNOME 变成竖屏。
实测原始加速度约 `X=+8.8, Y=0, Z=+5.65 m/s²`（横放、向后倾）。
把 fallback 矩阵改为 **90° 旋转**：

```
0,-1,0
-1,0,0
0,0,1
```

**最终方案（2026-12-23 11:xx，纯原生，helper 已彻底删除）**：

- 保留 Shio 0002 的 **180° 矩阵**
  `parse_mount_matrix("-1,0,0;0,-1,0;0,0,1", &fixed)`，DTS 面板保持
  `rotation = <90>;`。
- iio-sensor-proxy 只应用 `0003`（初始/热插拔 `Has*` 广播）和 `0005`（orientation/tilt
  广播）；**旧的 `0004` 90° 矩阵补丁已删除**。90° 矩阵只在旧 helper 直接设置
  DisplayConfig transform 时有效；它与 Mutter 原生 panel orientation 叠加会差 90°。
- `y700-autorotate.py` / `y700-autorotate.service` 已从设备和仓库彻底删除，不再有用户级
  或 gdm-greeter 级轮询/校正服务。
- GDM 使用原生 `rootfs/gdm/monitors.xml`（DSI-1 2560x1600，scale 2）；GDM 与用户会话的
  `ambient-enabled` 都设为 false，避免与 `tb9707f-als` 抢背光。
- 用户实测：**横屏/竖屏方向正确，旋转跟随正常；锁定→解锁不再闪竖屏。** 连接鼠标时
  Mutter 的 `touch-mode=false`，自动旋转停止（用户已接受）。
- 调试过程中的失败组合（不要再使用）：DTS `rotation=0` 时面板只剩 1600x2560 模式，
  GDM/用户会话变成竖屏；`rotation=90` + 90° 矩阵时原生 Mutter 多转 90°；早期 helper
  直接 ApplyMonitorsConfig 掩盖了 panel orientation 的叠加关系。

`iio-sensor-proxy.service` 已移除 8 秒 ExecStartPre sleep，改用
`Restart=always`/`RestartSec=1`，开机 userspace 从约 10.2s 降到约 4.2s。
自动亮度新增
GNOME 应用列表的“Y700 自动亮度”切换器（控制 `tb9707f-als.service`）；原生
`ambient-enabled` 仍为 false，原生 Settings 中的 Automatic Screen Brightness 不控制
该平滑 ALS。GNOME 快速设置的“自动旋转”开关只在 `PanelOrientationManaged=true` 时显示；
连接蓝牙鼠标后 GNOME 会把设备当笔记本、隐藏该开关，此时打开 GNOME 应用列表的
“Y700 屏幕旋转”GTK 状态窗口（`y700-rotate-app`），可看到当前“自动旋转已开启/旋转已锁定”
并切换 `orientation-lock`；旧 `y700-rotate-toggle` 仍可作 CLI 切换。

### 3.4 光线传感器与自动亮度

原始 `iio-sensor-proxy` 读数在 4–60 lux 间变化；`LightLevelUnit=lux`，`HasAmbientLight=true`。
GNOME 自带的环境光处理过于敏感，用户反馈“忽亮忽暗”。已做：

1. `gsettings set org.gnome.settings-daemon.plugins.power ambient-enabled false`
   （持久化在用户 dconf；实测 `ambient-enabled=false`）；
2. `systemctl enable --now tb9707f-als.service`。

ALS 曲线默认：3 lux→3%、10→6%、50→12%、100→18%、300→32%、1000→55%、3000→80%、10000→100%；
使用 EWMA/中值滤波、2% deadband、10% hold band，并以 30/14 计数的步进调整背光，用户手动亮度
会转成 offset/hold。服务启动日志 `started: max=2047 value=1114 offset=0.00 knots=8 claimed=1`，
随后稳定；读取 5 秒背光无抖动。需要自定义曲线时写 `/etc/tb9707f/als.conf`（每行 `lux percent`）。

### 3.5 陀螺仪

`iio-sensor-proxy` 3.9 的 D-Bus 接口不暴露陀螺仪；libssc 本身支持。实测：

```
ssccli --sensor gyroscope --timeout 5
Gyroscope sensor measurement: X=-0.006490 Y=-0.000233 Z=0.002330 m/s
```

静止时接近零；移动设备可见三轴变化。因此陀螺仪驱动/固件链路工作，但标准
GNOME D-Bus 接口没有 gyro 属性；可用 `ssccli --sensor gyroscope` 直接读取。

## 4. 视频硬解

### 4.1 内核

`/dev/video0` 是 `iris_driver` / `Iris Decoder`，V4L2 stateful M2M，支持 H.264、HEVC、VP9。
`v4l2-ctl -d /dev/video0 --list-ctrls` 包含 `display_delay` / `display_delay_enable`。
`VIDEO_QCOM_VENUS` 已关闭，避免与 `VIDEO_QCOM_IRIS` 抢 `qcom,sm8250-venus`。

### 4.2 VA-API 桥接

从 `radxa-pkg/qcom-va-driver` 固定 commit `0980a1decf26d34c9aa71cd0a4a0d25703a7a17f`
在设备本机构建，选项：

```
-Dcdsp_vpp=disabled -Dvulkan_vpp=disabled -Dgpu_copy=enabled -Dtests=false
```

安装 `/usr/lib/aarch64-linux-gnu/dri/qcom_drv_video.so` 及 `msm_drv_video.so` 兼容软链。
`vainfo` 显示 `Iris V4L2 stateful VA-API backend`，声明 H.264 Baseline/Main/High、HEVC Main/Main10、
VP9 Profile 0/2 解码。环境：`LIBVA_DRIVER_NAME=qcom IRIS_VAAPI_DEVICE=/dev/video0`。

### 4.3 FFmpeg VA-API 测试矩阵

测试命令（`-vf hwdownload,format=...` 强制经过 VA-API 硬件帧，不会偷偷回退到软件）：

```
ffmpeg -nostdin -hide_banner -loglevel info \
  -hwaccel vaapi -hwaccel_device /dev/dri/renderD128 -hwaccel_output_format vaapi \
  -i <file> -vf hwdownload,format=nv12|p010le -an -f null -
```

| 文件/格式 | 分辨率 | 输出 | 帧数 | 结果 |
|---|---|---:|---:|---|
| H.264 High，B 帧 | 720p | NV12 | 120 | rc=0 |
| H.264 High，B 帧 | 1080p | NV12 | 120 | rc=0 |
| H.264 High，B 帧 | 4K | NV12 | 90 | rc=0 |
| HEVC Main | 720p | NV12 | 120 | rc=0 |
| HEVC Main | 1080p | NV12 | 120 | rc=0 |
| HEVC Main | 4K | NV12 | 90 | rc=0 |
| VP9 Profile 0 | 720p | NV12 | 120 | rc=0 |
| VP9 Profile 0 | 4K | NV12 | 90 | rc=0 |
| HEVC Main10 | 720p | P010 | 90 | rc=0 |
| VP9 Profile 2 | 720p | P010 | 90 | rc=0 |

测试前后 `dmesg` 差分为空（无 IRIS/SMMU/vb2 错误）。直接 V4L2（`-c:v h264_v4l2m2m`）
也解码 120 帧、rc=0，且不再出现 `error in ftb done`（0055 的重复空完成包修复）。

### 4.4 Chrome 本地 4K 与 10-bit

Chrome 159.0.8154.112，独立测试 profile，环境 `LIBVA_DRIVER_NAME=qcom
IRIS_VAAPI_DEVICE=/dev/video0`，启动参数：

```
--ozone-platform-hint=auto --ignore-gpu-blocklist
--enable-features=VaapiVideoDecoder,VaapiVideoDecodeLinuxGL,VaapiVideoDecodeLinuxZeroCopyGL,AcceleratedVideoDecoder,AcceleratedVideoDecodeLinuxGL,AcceleratedVideoDecodeLinuxZeroCopyGL,PreferV4L2VideoAcceleration
--proxy-server=http://<IP>:8888
```

`chrome://gpu` 显示 `Video Decode: Hardware accelerated`，Video Acceleration Information 列出
H.264/HEVC/VP9 解码范围到 8192×8192。通过 CDP 让页面 `<video>` 播放本地文件，结果：

| 文件 | 分辨率 | totalVideoFrames | dropped | corrupted |
|---|---:|---:|---:|---:|
| H.264 High（B 帧） | 3840×2160 | 90 | 3 | 0 |
| VP9 Profile 0 | 3840×2160 | 90 | 0 | 0 |
| HEVC Main10 | 1280×720 | 90 | 1 | 0 |
| VP9 Profile 2 | 1280×720 | 90 | 1 | 0 |

播放时 Chrome GPU 进程持有 `/dev/video0` fd（`/proc/<gpu-pid>/fd`），且 `dmesg` 无新 IRIS 错误。
（短片段启动时 dropped 0–3 帧属于解码器启动/窗口首帧，非 corrupt。）

### 4.5 YouTube 4K（已通过）

经 `http://<IP>:8888` 可以打开 `https://www.youtube.com/`，首页与搜索正常；
未登录时打开任何 watch 视频（Big Buck Bunny 4K、Costa Rica 4K、普通 1080p 视频）都提示
“Sign in to confirm you’re not a bot / 请登录，以便我们确认你不是聊天机器人”。
`youtube.com/embed`、`m.youtube.com`、`youtube.com/tv`（Smart TV UA）和 `yt-dlp` 也被拦截；
不是解码器问题。

用户在平板默认 Chrome profile 登录 Google/YouTube 后，YouTube 首页、搜索结果和 watch 页面
恢复正常。Chrome 136+ 对默认 `user-data-dir` 会忽略 `--remote-debugging-port`，因此测试时把
已登录的 `/home/<user>/.config/google-chrome` 复制到非默认目录
`/home/<user>/.cache/y700-chrome-auth`，再用相同账号状态、代理
`http://<IP>:8888` 和 `--remote-debugging-port=9222` 启动。原始 profile 不被修改。

通过 CDP 对已打开的 YouTube watch 页面（`Gran Turismo 7 PC 4K (Early Release)`）调用
`movie_player.setPlaybackQualityRange('hd2160','hd2160')` 并 `playVideo()`，结果：

- 播放器 `getPlaybackQuality() = hd2160`、`getPlaybackQualityLabel() = 2160p60`；
- `<video>` 的 `videoWidth=3840, videoHeight=2160`，`currentTime` 连续前进，状态 playing；
- 连续采样到 `totalVideoFrames` 从 104 增到 714+，`droppedVideoFrames=14`，
  `corruptedVideoFrames=0`；
- Chrome GPU 进程持有 `/dev/video0` fd（`/proc/<gpu-pid>/fd`），Chrome 日志有
  `media/gpu/chromeos/video_decoder_pipeline.cc: PickDecoderOutputFormat(): Initializing frame pool
  with up to 25 VideoFrames`；
- 播放期间 `dmesg` 无新增 IRIS/SMMU/vb2 错误。

因此 **Chrome 经指定代理在 YouTube 播放 4K（2160p60）并使用硬件解码已验证通过**。

## 5. GPS / GNSS：本机无此子系统

证据（均为本机只读数据）：

- 内核 cmdline：`androidboot.baseband=apq`；没有 `modem` 分区固件。
- 官方 `.361` `modem_image` 的 293 个文件只有 adsp/cdsp/slpi/venus 等固件族，**没有**
  `modem.mdt`、`modem.bNN` 或 GNSS 固件。
- 原厂 `vendor.img` 的 `/etc/permissions` 有 camera/sensor XML，但**没有**
  `android.hardware.location.gps.xml`。
- 原厂 base DTB 和 DTBO 中没有 `gnss`/`gps`/`location` 节点；只有通用 `tloc_daemon`、
  `liblocation`/`libizat` 等 BSP 残留（没有 modem/DT 支撑，无法启用）。
- 没有可运行的 GNSS 固件/DT 证据时，不应创建假 GPS 设备或声称定位工作。当前结论：
  TB-9707F 为 Wi-Fi-only/APQ 平板，本机没有可用的 GNSS 硬件链路；此项无法通过驱动“修复”。

## 6. 相机：硬件已识别，尚未 bring-up

本机原厂 DTBO（`work/vendor-dtbo-entries/01.dts`）与 vendor 权限确认存在两路摄像头：

- 后摄 `qcom,cam-sensor0`：`cell-index=0`，`reg=0x03`，`csiphy-sd-index=1`，`cci-master=1`，
  reset `gpios = TLMM 0x5c = 92`，MCLK3，带 `actuator0`（GT9768）和 `eeprom0`；
  Shio 文档标为 OV13B10。
- 前摄 `qcom,cam-sensor1`：`cell-index=1`，`reg=0x01`，`csiphy-sd-index=3`，`cci-master=1`，
  reset `gpios = TLMM 0x6d = 109`，MCLK1，带 `eeprom1`；Shio 文档标为 S5K4H7。
- 共享 GPIO 固定电源（来自原厂 DTBO）：`camera_vana_ldo` 2.8 V @ GPIO 84，
  `camera_vdig_ldo` 1.2 V @ GPIO 99，`camera_vio_ldo` 1.8 V @ GPIO 78；
  后摄 VAF 来自 PM8150A L7（原厂 DTBO phandle 需在 base DTB 中解析）。

主线 7.3.10 有 `ov13b10.c` 和 `dw9768.c`（compatible `giantec,gt9769`），但**没有 S5K4H7
驱动**；`ov13b10.c` 目前只有 ACPI `acpi_match_table`（OVTIDB10/OVTI13B1/OMNI13B1），
**没有设备树 `of_match_table`**，不能直接用 DT 实例化；Shio 配置里的 `CONFIG_VIDEO_GT97XX`
在本树不存在。CAMSS/CAMCC 节点/驱动在主线
SM8250 存在，但 Y700 DTS 目前 `camss/cci0/cci1/camcc` 都 disabled，且 Shio/Nioctris 均把
摄像头列为未支持/开发中。未做任何相机上电/寄存器写入。要完成需要：
S5K4H7 主线驱动、OV13B10 驱动适配、VCM/EEPROM、CAMSS/CSIPHY/CCI 与 camcc runtime PM、
按本机 DTBO 核对的电源/时钟/reset 时序，然后才可上电验证。当前保持禁用。

进一步只读核对（见 [camera-bringup.md](camera-bringup.md)）：原厂 `vendor.img` 中有
`com.qti.sensormodule.qtech_s5k4h7.bin` / `TXD_ov13b10.bin` 等 Chromatix 数据，但
主线 `ov13b10.c` 还要求 19.2 MHz 外部时钟，而本机 DTBO 配置的是 24 MHz；后续需要先
解析/审阅原厂寄存器序列并移植 sensor driver，不能只把 CAMSS 状态改成 okay。

## 7. Bluetooth A2DP（已通过）

- 内核/BlueZ：`CONFIG_BT_HCIUART_QCA=y`、hci0 UP RUNNING；`bluetoothctl show` 的控制器 UUID
  包含 `Audio Source (0000110a)`、`Audio Sink (0000110b)`；BlueZ 5.85。
- 用户态：PipeWire 1.6.2、WirePlumber 0.5.13、`libspa-0.2-bluetooth` 已安装；BlueZ 注册了
  A2DPSource/Sink 的 SBC、AAC、aptX、LDAC 等 endpoint（本机日志可见）。
- 用户配对并连接 **蓝牙耳机**（`<MAC>`，`audio-headset`，
  `Paired/Bonded/Trusted/Connected=yes`，UUID 含 Audio Sink 0x110b 与 Handsfree 0x111e）。
- `wpctl inspect 67`：`api.bluez5.profile=a2dp-sink`、`api.bluez5.codec=sbc`、
  `node.name=bluez_output_internal.48_05_E2_90_70_6B.1`；默认 sink 为公开节点 68
  `bluez_output.<MAC>`（`蓝牙耳机`）。
- 生成 48k/16-bit 立体声 3 秒 WAV（左 440 Hz、右 660 Hz），`wpctl set-mute @DEFAULT_AUDIO_SINK@ 0`
  后 `pw-play /tmp/a2dp-test.wav`：`PW_PLAY_RC=0`，播放期间 `wpctl status` 显示
  `pw-play` 的 `output_FL/output_FR > 蓝牙耳机:playback_FL/FR [active]`。
- 用户确认：**双耳都听到了测试音**。因此 A2DP 端到端（配对、profile、SBC 编码、播放到耳机）
  已验证通过。HFP/麦克风回传未测，不在此结论内。

### 7.1 2026-12-29：K380 经典蓝牙 HID 未绑定诊断与重新配对（按键待实测）

- K380 官方规格为 Bluetooth classic 3.0；本机 BlueZ 5.85 / 内核看到的是 BR/EDR
  经典 HID：`LegacyPairing: yes`、Class `0x00002540`、UUID `0x1124`、Logitech
  Modalias。适配器支持 BR/EDR，`CONFIG_BT_BREDR=y`、`CONFIG_BT_HIDP=y`（hidp 已加载）、
  `CONFIG_UHID=y`、`/dev/uhid` 存在；因此不能把现象归因于“不支持蓝牙 3.0”。
- 当前属性是 `Paired: yes`、**`Bonded: no`**、`Connected: yes`、`ServicesResolved: yes`，
  `org.bluez.Input1` 存在，但没有 K380 的 `hid-generic`/input 节点。GNOME 一次尝试
  报 `Page Timeout`，随后 `bluetoothd` 记录
  `profiles/input/device.c:hidp_add_connection() Rejected connection from !bonded device`。
  BlueZ 存储中的 K380 `info` 没有 `[LinkKey]` 段；`input.conf` 未覆盖
  `ClassicBondedOnly`，而 BlueZ 5.85 源码默认 `true`，所以没有长期密钥的经典 HID
  会被 input 插件拒绝。ACL 显示 Connected 只表示基带/L2CAP 有连接，不代表 HIDP
  已建立，更不代表按键输入可用。
- 记录是 2026-12-29 12:42:54 本次新建，不是旧记录。BlueZ 在认证完成时可先置
  `Paired=true`；`Bonded=true` 要等内核 `NEW_LINK_KEY` 的 `store_hint=1` 且 BlueZ
  保存长期密钥。内核 `hci_persistent_key()` 在双方均未要求 bonding 时返回 false，
  因此首次配对也可能停在 `Paired: yes / Bonded: no` 的临时认证结果。缺那次的
  HCI 事件日志，不能进一步断言是 GNOME/BlueZ 发起流程、时序还是键盘侧状态导致。
- 发现慢不等于发现协议有 bug。Logitech 官方说明 K380 必须按住 Easy-Switch 约
  3 秒进入 discovery mode（LED **快速闪烁**，保持约 3 分钟）；慢闪是重连状态。
  只有持续快速闪烁的 3 分钟内仍长时间不可见，才需要用 `btmon`/HCI inquiry
  日志判断是否适配器/射频问题。
- 经用户授权删除未绑定记录后重新配对：扫描已在 13:09:20 开启，用户进入配对模式后
  约 10 秒，13:10:14.448 首次收到 K380 的 BR/EDR Inquiry Result（Class
  `0x002540`，RSSI -40 dBm）。`btmon` 抓到主机 DisplayYesNo/Dedicated Bonding、
  键盘 KeyboardOnly、六位数字 passkey 完成，Simple Pairing Success；Link Key
  为 Authenticated Combination key from P-192，MGMT `NEW_LINK_KEY` 的
  **Store hint: Yes (0x01)**；E0 加密启用、key size 16，Pair Device 成功。SDP 后
  HIDP PSM 17/19 出现，13:10:39 创建 `Keyboard K380 Keyboard` 输入设备
  （uhid，`/dev/input/event8`，kbd/leds）；dmesg 有 HID descriptor
  `unknown main item tag 0x0` 提示。此时 `bluetoothctl info` 的
  Paired/Bonded/Trusted/Connected/WakeAllowed 全为 yes，info 386 B 且含
  `[LinkKey]`（`Type=5`，密钥值未打印）。
- 这证明同一台机器、同一 K380 的经典蓝牙 3.0 + SSP + HIDP 通路可用，首次失败是
  没有形成持久密钥而非协议不兼容；首次未抓 HCI，具体漏在哪一步不能确定。
  `evtest` 监听 25 秒没有捕获到按键事件，尚待用户实际按键确认，暂不写“输入完全
  验收通过”。没有关闭 `ClassicBondedOnly` 或放宽加密。

## 8. 构建与复现要点

- 内核：`bash work/build_final.sh`；打包 `bash work/pack_stage.sh va3`（或复制到更清晰的名字）。
- 本轮实验镜像：`boot-y700-7.3.10-va3.img`（当前 boot_a），`Image-va3.gz`。
- initramfs：`python3 scripts/build_initramfs.py --fw-dir /home/<user>/y700/initramfs-fw --out /home/<user>/<credentials-redacted>-initramfs-next.cpio.gz`。
- 新内核补丁：`patches/0055-...patch`、`patches/0056-...patch`；WSL HEAD `0934a0ed2`。
- 传感器用户态二进制是本机编译的（非仓库内）；服务单元/udev/dbus 规则来自 ShioUmiusi
  TB-9707F_Ubuntu 参考并做了上述启动排序和挂载矩阵修正。
- 当前实机设置（2026-12-24 用户要求手动亮度后）：GNOME `ambient-enabled=false`，`tb9707f-als.service` **disabled/inactive**（原 enabled/active；重启后自动调亮即此服务重启导致，已恢复 brightness=1234/2047）；
  `tb9707f-fastrpc.service` disabled；`iio-sensor-proxy`、`hexagonrpcd-sdsp` enabled/active。

## 9. 安全声明

- 没有修改充电/电压/电流/PDO 参数；仍使用原 release 的 stock 30W 策略与安全边界。
- 没有给相机上电；`camss`、`camcc`、`cci*` 保持 disabled。
- 没有启用 GPS 假设备；本机无 GNSS 证据。
- 没有把 persist 的私有校准数据提交到仓库；传感器 registry 只保留在设备 rootfs。
