# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10-y700 / Ubuntu 26.04.1 ARM64 移植

> **2026-12-28 12:27 最终正式版 r7 / Y700 Recovery Baseline 1（YRB1）** — 在 #164 s2idle baseline 之上加入内核级 **DRM display-only recovery**（touch `NORMAL_RUN` timeout/WDT 错误 work → `msm_kms_recover_display()` → `drm_mode_config_helper_suspend()/resume()`），不重启、不跳过 s2idle、不依赖用户态、不改电压/时钟。正式内核 uname **`7.3.10-y700-rb1 #1`**（构建 12:27:07）；Image SHA256 `bc2e4c41043bb2b49f0a567ff8456fff8db1557d4b477bd7a5bcd70298be3c6a`，boot `artifacts/boot/boot-y700-7.3.10-r7.img` SHA256 `3744249a3a4cdf79a3e7e567487db1c9c46814836c295305f3acd2a968375424`。**A 型根因仍未解**；YRB1 是非上游跨子系统兜底：两轮 75 轮短休眠 stress 共 150 轮、20 次自动恢复（含 4 次 WDT）全部成功，长休眠 3 轮 sanity 通过；正式 r7 20 轮 sanity 2 次恢复、DPMS On、无 WARNING/Call trace/DRM_ERROR/PLL。补丁 `patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch`。正式 tag：`y700-7.3.10-r7`；新基线 tag：`y700-7.3.10-recovery-baseline`。设备已刷入 r7。

> **2026-12-27 20:0x A 型深读（无新试验，候选补丁已构建未刷机）**：**A 型 = s2idle resume 后全黑屏，不是条纹屏；B 型条纹已由 0090/h2 解决。** 本轮以 dmesg 的 NVT `NORMAL_RUN` timeout（A1）/WDT 错误串为中心；公开 dmesg 调研未找到 Y700 直接根因/修复（详见 `docs/a-type-deep-audit-20261227.md` §7）。本机 `01.dts` 原厂用 `qcom,qpnp-amoled-regulator`（AB/IBB `qcom,swire-control`，enable/disable 仅软件状态），主线却绑定 `qcom,pmi8998-lab-ibb`；主线 IBB `enable_mask=0xC0/enable_val=0x80` 会清 bit6=`SWIRE_RDY`（downstream `qpnp-labibb` 命名），vendor 从不写 0xdc46。r5 `rails_kept` 还把 vddio/vdd 的 vendor power-cycle 去掉。**这是目前最强代码级候选，但 0x3F061 bit2 掉 0 的因果仍未实机验证。** 候选分支 `y700-a-candidate`（P1 fixed SWIRE rails + P2 删 rails_kept/恢复 off 10+120ms）已 BUILD_OK，未刷机、未合并 master；详见 [docs/a-type-deep-audit-20261227.md](docs/a-type-deep-audit-20261227.md) 与 docs/status.md 末尾。设备仍在 #164 clean baseline。

> **2026-12-27 11:37 新 s2idle baseline（tag `y700-7.3.10-s2idle-baseline`）：kernel #164 `s2idleb1`** — clean#151 + v4 + h2（`drm_atomic_helper_resume()` 把 `drm_mode_config_reset()` 移进 modeset 锁内）。单变量对照：#163 无 h2 第6次出条纹+WDT；h2 版100轮s2idle无条纹、WDT0，此后 DPMS-on 正常；新 baseline #164 又完成50轮无条纹。**但 #164 的 succ50 出现 A 型 NVT `NORMAL_RUN` timeout(0xA1) + 黑屏，DPMS off→on 后恢复——A 型根因未解。** 镜像 `artifacts/boot/boot-y700-7.3.10-s2idleb1.img` SHA `93c674d3…`。

> **2026-12-27 14:43 A 型逐 retry 时间线（#172 adiag7）**：第 1 个 s2idle 周期即命中 event=0x62；retry1..30 逐条时间线显示前 ~190ms REK 正常走完 `62→0A→66`（CC18 轮次 38D41=0..3 后清 0），随后新一轮 9176 开头 ~10ms 内 `0x3F061` bit2 掉 0、AC6/8FC 停止、gp12EC 回 0，冻结在 A1/62；本次 gp1324=0、DE60 计数=0（无 9F6）。**AC6 停止是 mask 被清还是中断源停仍未区分**（旧快照未读 3F040）；设备已回 #164 clean baseline。详见 [docs/a-type-static-decision-table.md](docs/a-type-static-decision-table.md) §7 与 docs/status.md 末尾。

> **2026-12-27 15:15 A 型 #174 adiag9 两次现场**：无 9F6 子型 `3F042=00`（无 8632/E3AE、无 mask clear）→ 指向 TDDI 中断源停；9F6-positive 子型 `3F042=C0` 且 `2FEF6` 全程 00、`2FEF0=12` → **E3AE(r0=2) 卡在 `[0x2FEF6]==0xEC` 等待，CPU 停在 9F6 ISR**。两类子型汇总见 docs/a-type-static-decision-table.md §9–10。设备已回 #164 clean baseline。
> **2026-12-27 14:56 A 型 #173 adiag8：成功对照 + 3F042 证明 8632 已进入** — 成功时间线为 `62→0A→66`（CC18 轮次 38D41=0..3）后直接 A3/0C（retry16，~172ms）；本次失败在 retry3（30ms）已冻结 A1/62、3F061 bit2=0、gp1324=1、DE60=1（9F6 执行），AC6 停在 01。全量 `3F042` 由 00→C0 = E48C(0,6) = 9F6 的 `8632(r0=2,r1=0,r2=6)`，但 `3F040/3F041/3F0DA` 仍 00 → **E3AE(r0=2) 已进入、在清 mask 之前停住**（候选：等 `[0x2FEF6]==0xEC` 或 sub_24C2 的 wait）。设备已回 #164 clean baseline。详见 docs/a-type-static-decision-table.md §8 与 docs/status.md 末尾。

> **2026-12-27 05:45 音频 PASS + 干净基线（tag `y700-7.3.10-audio-baseline`）：kernel #151 `cleanaudio1`（已刷机）** — 音频设计目标与全系统复查见 [docs/audio-design-goals.md](docs/audio-design-goals.md)：playback 44.1/48 原生、录音固定48k、24 valid bits in S32LE（32位容器）、不再允许88.2/96；WSL 树恢复 #140 `edda7648b`（去掉 #141–#150 全部诊断与 TDDI 候选）。用户听感确认 44.1/48 交替播放音质正常、无爆音，麦克风48k正常 → **音频 PASS/结案**。

> **2026-12-27 01:37 最新状态：kernel #140（已刷机）** — #140 = #138 去掉 0069（MHI keep-DMA）。0069 上游从未合入且被 Greg KH/Baochen 反对，已 revert（WSL edda7648b）；去 0069 后 SMMU fault 仍出现 → 不是其直接原因。patches/0069 文件已删除。
> #135 = #134 + 0088（msm-next AHB clock 5d803e181196）；#134 = 完整删除 0076/0077 不合规 NVT panel reinit（0087）。#141–#144 只是已弃的诊断试验（NVT 20s wait / gate 读取），不产生正式 patch。
> **当前唯一待办**：A 型（s2idle resume 后全黑屏；NVT timeout/WDT 根因未解）。B 型（无日志横向色带/条纹）已由 0090/h2 修复并经用户 150 轮确认，不再调研。调研见 [docs/s2idle-ab-research.md](docs/s2idle-ab-research.md)；社区清单 [docs/sm8250-community-fixes.md](docs/sm8250-community-fixes.md)、审核矩阵 [docs/sm8250-community-audit.md](docs/sm8250-community-audit.md)。
> A 诊断（#141/#142）：卡 A1 时等 20s 仍 `state=0xA1` 不动 → 不是等得短，是固件 REK gate 死等。gate 读数：成功 PRE/OK 的 0x3F061 bit2=1（mode2）；timeout 0x00（sub_DF1C 返回1）；其余 gate 值相同。语义未公开。
> B 现场：19:50:47 与 15:05 条纹都在 resume 同秒见 10/20 条 QCA6390 WiFi SMMU context fault（SID 0x1c01）；但 display 与 WiFi 不同 IOMMU group，之后同类 fault 无条纹确认 → 因果未证。
> 最高原则：**禁止非通行/非合规 hack；优先给社区/上游做可贡献的修复**（AGENTS.md §0、docs/lessons-learned.md）。
> 测试期间 GDM 临时 auto-login（backup2 可恢复，测试后还原手动）；boot i2c 挂死 / 蓝牙 hci0 只列已知问题。

> **2026-12-24 最终状态：r6 / kernel #61（标准 GDM/GNOME）** — **r6 是文档、配置
> 与补丁审计发布，不含新内核**：WSL 源码仍为 `a9c46c568`，16 个我方 patch
> (`0049`–`0064`)，r6 镜像与 r5 **字节相同**（SHA-256
> `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`），无需重刷。
> r5 起 s2idle 黑屏已修（0064 保留面板首次初始化后的 vddio/vdd/lab/ibb 电源轨，
> 不改电压/电流；0063 为 suspend 时 charger I2C guard）；用户已在 GNOME 桌面手动
> 多轮挂起→物理电源键唤醒并正常恢复（含最新 boot 的两次 s2idle）。用户要求关闭
> 自动亮度：原生 `ambient-enabled=false`，`tb9707f-als.service` 已 **disabled/inactive**，
> 手动亮度恢复为 1234/2047，重启不会再自动拉高。标准 GNOME Shell 无 Vulkan
> compositor；Phosh 试验已全卸并恢复 GDM；GTK4 应用的 `GSK_RENDERER=vulkan` 保留。
> 完整状态、已知限制与验证证据见 docs/status.md 末尾和 docs/lessons-learned.md。

> **2026-12-24 傍晚补记（未解决，见 docs/status.md 末尾）**：一次约 7 h 43 min 的
> s2idle 唤醒后出现「花屏→黑屏」，日志无 ibb/panel 错误（0064 未回退，短 s2idle
> 仍正常）；根因未定位，待受控长时复现。其后强制重启导致 5 GHz WPA3-SAE 首连
> 4-way handshake 超时；按 9R 经验把 WiFi 连接 `802-11-wireless-security.pmf`
> 设为 disable 并关闭 powersave 后，干净重启 3 s 连上，硬重置后先有一次约 10 s
> 超时再自动重试成功（未完全消除）。不要把该 WiFi 配置说成"已根治"。

![Kernel](https://img.shields.io/badge/kernel-7.3.10--y700%20final-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

**English summary** — A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F,
Snapdragon 870 / SM8250-AC)** tablet: Linux **7.3.10-y700** (46 ShioUmiusi patches +
16 Y700 patches, ABL-DTB boot), minimal initramfs, and Ubuntu 26.04.1 ARM64 with
**standard GDM / GNOME 50.1 Wayland**. **Final official release: `y700-7.3.10-r6`**,
kernel **#61** (unchanged since r5), boot image `artifacts/boot/boot-y700-7.3.10-r6.img`
(byte-identical to the r5 image), WSL source HEAD `a9c46c568`. r6 is a documentation,
configuration and patch-audit release. GTK4 applications use GSK Vulkan via Turnip;
GNOME Shell itself remains EGL/OpenGL because Mutter 50.1 has no Vulkan compositor.
s2idle suspend/resume is fixed and user-verified; automatic brightness is disabled
(`tb9707f-als.service` inactive/disabled, manual brightness 1234/2047).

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

## 当前状态（2026-12-24，最终正式版 r6 / kernel #61）

| 项目 | 状态 |
|---|---|
| 内核 / 启动 | ✅ Linux **7.3.10-y700 #61**；当前 boot_a 为 **最终 r6** `artifacts/boot/boot-y700-7.3.10-r6.img`（32,800,768 B，SHA-256 `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`；与 r5 镜像字节相同）；WSL HEAD `a9c46c568`，46 个 Shio patch + 16 个 Y700 patch（`0049`–`0064`），详见 [patches/README.md](patches/README.md)。回退镜像 r3/camera14 #58、camera13、`va6` 保留 |
| 显示 / 触控 | ✅ 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；外接 DP 4K60（4-lane HBR2）已实机确认 |
| 音频 | ✅ QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | ✅ QCA6390 WiFi + BT；已配对蓝牙键盘和蓝牙鼠标；A2DP 用蓝牙耳机验证（SBC，双耳测试音） |
| 电源 / 充电 | ✅ PM8150B stock 30 W 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A 已验证（12V/2.25A 已广告）；45W PPS 未移植。最终回归时遇到 AICL 卡在 500mA：重启重新初始化恢复，电量 28→40% 且持续上升，非硬件损坏；详见 [docs/charging.md](docs/charging.md) §11 |
| 桌面 | ✅ Ubuntu 26.04.1 + **标准 GDM / GNOME 50.1 Wayland**（mutter-18/clutter/cogl，EGL/OpenGL on Turnip）；Chrome 159；IBus 中文输入。GTK4 apps 设有 GSK Vulkan env；GNOME Shell/Mutter 无 Vulkan 后端。Phosh 试验曾按 9R 方案跑通 Vulkan，但已按用户要求全卸、GDM 恢复；Phosh 留下的 `button-layout='appmenu:'` 已恢复为 Ubuntu 默认 `':minimize,maximize,close'` |
| 登录 | ✅ 已关闭 GDM 自动登录，开机后手动登录；旧登录 keyring 已备份并重置，使新的登录 keyring 能与新登录密码配套；Chrome 可能需要重新登录一次。文档不记录用户名/密码 |
| 挂起 / 唤醒 | ✅ **r5 引入、r6 沿用（kernel #61）**：patch 0064 面板首次初始化成功后保留 vddio/vdd/lab/ibb 电源轨（不改任何电压/电流值）；挂起后不再 IBB enable timeout，恢复时 `panel-novatek ... reusing retained panel power rails across unprepare` 并 `PM: suspend exit`。GNOME/GDM 下 logind suspend + RTC：success=1 fail=0、taint=0、GDM/gnome-shell 存活；此前 GNOME 用户会话 RTC 亦 success=1。详见 docs/status.md 2026-12-24 r5 节 |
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

## 最终正式版验证（2026-12-24，r6 / kernel #61）

- **r6 内容**：文档/配置/补丁审计发布；**无新内核，无新驱动改动**。WSL HEAD
  `a9c46c568`，16 个 Y700 patch（`0049`–`0064`），全量审计见
  [patches/README.md](patches/README.md)（16/16 patch-id、顺序与 hash 通过，干净
  `git am` 重放内容一致）。
- 运行内核：`7.3.10-y700 #61 SMP PREEMPT Thu Dec 24 07:57:50 CST 2026`。
- 镜像：`artifacts/boot/boot-y700-7.3.10-r6.img`（32,800,768 B，SHA-256
  `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`，与 r5 镜像
  **字节完全相同**）；`Image-r6.gz` SHA-256
  `8b6e8203b0936a94cab03700d5ef46eb9b7c82341e8d23634440c667da876f22`。无需重刷。
- 发布 tag：`y700-7.3.10-r6`（当前最终正式版）；r5 为同内核的上一版。
  `y700-7.3.10-r3` / camera14 #58、camera13、va6 回退镜像保留。**r4（#59）已撤回**：
  禁用 LAB/IBB 导致花屏，tag 已删，坏镜像在 `artifacts/boot/withdrawn/`，请勿使用。
- **休眠/唤醒（r5 起修复，r6 沿用）**：
  - 根因：r3 的面板 unprepare 关闭 vddio/vdd/lab/ibb；resume 执行
    `regulator_enable(ibb)` 超时（`ibb: Enabled check timed out` /
    `failed to enable ibb regulator: -110`）后跳过 reset/init，导致背光亮、屏黑和
    NVT touch firmware failure。patch 0064 在首次 init 成功后设置 `rails_kept`，
    之后 unprepare 不再关四轨、resume 不再 regulator_enable 只做 reset/init；**未改
    任何电压/电流数值或寄存器时序**。patch 0063 在 suspend 期间跳过 charger policy
    work 的 I2C I/O，避免 `Transfer while suspended` WARN/taint512。
  - 自动回归：GNOME 用户会话 + RTC s2idle success=1 fail=0；GDM + logind
    `systemctl suspend` + RTC success=1 fail=0，taint=0，GDM/gnome-shell 存活。
  - **用户手动 GNOME 桌面验证**：2026-12-24 00:27–00:28 三轮
    （00:27:12→00:27:20、00:27:36→00:27:46、00:28:04→00:28:13）；
    最新 boot（00:30 起）又完成两次 s2idle：00:30:41→00:30:49、00:31:33→00:32:54。
    每次 `PM: suspend entry (s2idle)` → `Power key pressed short` → `PM: suspend exit`
    → `reusing retained panel power rails across unprepare`。最新 boot
    `suspend_stats success=2 fail=0`、taint=0；/sys/power/mem_sleep 为 `[s2idle]`。
  - 残留：SLPI sensor_process crash→remoteproc 自动恢复；少量 I2C/gauge 温度
    瞬态。均为既有现象，未阻断唤醒。
- **自动亮度（2026-12-24 00:36 处理）**：
  - 根因：重启后 `tb9707f-als.service` 由于 `graphical.target` 默认 enable 被重新
    启动；先前“Y700 自动亮度”切换器只 stop，不持久，导致重启后恢复自动调光，
    brightness 从保存的 1234 涨到 2047。GNOME 原生 `ambient-enabled=false`。
  - 处理：`systemctl disable --now tb9707f-als.service`，手动亮度恢复
    **1234/2047**（约 60%，与重启前 logind 保存值一致），并重置 screen-toggle
    daemon 状态；现在 `inactive/disabled`，重启后保持关闭。
  - 如需重新启用自动亮度，需 `systemctl enable --now tb9707f-als.service`（原切换器
    只对当次启动生效）。
- **Vulkan（标准 GNOME 的现实边界）**：GTK4 应用有 `GSK_RENDERER=vulkan` +
  freedreno ICD 环境（Xvfb 下验证与 GL 逐像素一致）；**GNOME Shell / Mutter 50.1
  无 Vulkan compositor**（mutter-18/cogl/clutter/gnome-shell 的 Vulkan token 均为 0；
  GNOME 50/51 发布说明无 Shell Vulkan 后端，上游 issue #2606 仍是重写需求）。
  按 OnePlus9R 试过的 Phosh/Phoc Vulkan 已按用户要求全部卸载、恢复 GDM，不保留。
- **最终系统复核（2026-12-24 00:36）**：taint=0；系统级 `systemctl --failed` 空；
  根分区 224G 用 9.2G（5%）；内存 11.5G/可用约 9G；WiFi 已连接；电池 95%
  Discharging；gdm3、graphical.target、NetworkManager、bluetooth、iio-sensor-proxy、
  hexagonrpcd-sdsp、y700-screen-toggle active；Phosh 未安装；`bl_power=0`、
  `dpms=On`、亮度 1234；触摸设备存在；dmesg 无 `WARNING:`/`Call trace`。
  已知非关键项：用户级 `xdg-document-portal.service` failed（内核无 `/dev/fuse`，
  flatpak 文档 portal 不可用），与休眠/桌面无关。
- **回退**：只写 `boot_a` 可刷 r3/camera14 #58（`boot-y700-7.3.10-camera14.img`）、
  camera13 或 va6；r6/r5 镜像与当前 boot_a 相同。GDM/GNOME 软件包仍在。

## 历史

- 最终正式版 `y700-7.3.10-r6`（kernel #61；tag `y700-7.3.10-r6`）：文档/配置/补丁审计发布；镜像与 r5 字节相同，仍用 #61。
- `y700-7.3.10-r5`（kernel #61）：标准 GDM/GNOME 下修复 s2idle resume（patch 0063+0064）并完成用户手动验证；GTK4 Vulkan env 保留，Shell 仍 OpenGL。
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
