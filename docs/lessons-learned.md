# Y700 (TB-9707F) 7.3.10 修复经验与踩坑记录

本文集中记录这次 WiFi/蓝牙/音频/USB-C DP 修复中可复用的经验。时间线、原始日志
和每次实机结果见 [docs/status.md](status.md)；原厂内核研究见
[docs/stock-kernel-research.md](stock-kernel-research.md)。

## 1. 硬件安全原则（最高优先级）

- 任何电压、电流、PDO、GPIO 有效电平、复位时序都以**本机 TB-9707F 原厂 DTBO /
  固件**为准；不能拿别的 SM8250 机型参数猜。
- 充电（2026-12-22 21:44 起）：`CONFIG_CHARGER_QCOM_PM8150B=y` 只读默认（`init_hw=0`）；
  只有带 cmdline `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1` 的
  subsystems18/#31 启用 stock 30 W 策略（9V/3A、FCC 5.8 A、FV 4.48 V、ICL 3.0 A）。
  `CHARGER_QCOM_SMB2` 仍未设置，`QCOM_SPMI_ADC5=y` 必需。**不要开 `set_float_voltage=1`**
  （错误的 PMI8998 FV 公式），不要写 9.2 A（需 2× SMB1396 泵）。详见 docs/charging.md。
- 不要直接 raw I2C 读写 CS35L45。曾因 amp runtime suspend 时直接访问 0x4820
  造成 I2C/IRQ 线程卡住，只能重启恢复；寄存器调试应通过驱动 regmap/控件并保持
  amp 唤醒。
- 调音量优先查软件状态（PipeWire mute/volume）；不要为了变大音量随意把
  hardware digital 增益推到超过 stock 值。当前 stock 数字 409（0dB）、模拟 3
  （19dB）已经验证够用。
- 4-lane DP 只是标准 lane 配置，不改 VBUS/PDO；但仍要记住 **4K60 占满 4 条
  高速 lane 时不能同时走 USB3**，这是 USB-C Pin Assignment C/E 的取舍。

## 2. 构建、刷机与访问

- 当前工作构建目录是 WSL `/home/river/y700/linux/build-next`；`build-oldcfg` 是
  上一阶段旧配置，不要拿错。每次改 config 要同步 `kernel/config/y700-abl-lean.config`
  和 `build-next/.config`，再 `olddefconfig`。
- 内核版本号/时间戳是最直接的验证；`work/flash_boot.py` 可能在设备真正重启前就
  报 `RECONNECTED`（旧的 SSH 会话），**刷完等约 35 秒再查 `uname -a`/`uptime`**。
- 只写 `boot_a`；不要写 slot b、vbmeta、dtbo、xbl 等。每次改 boot 前确认分区大小
  （boot_a = 100,663,296 字节）和 sha256。
- 生产 initramfs 没有 RNDIS/ACM；PC USB 直连不会出网络/串口。LAN 失联时：
  - 让用户接回 USB 网卡 hub，恢复 192.168.3.109；
  - 或用用户建立的 WiFi SSH 端口转发 `192.168.3.2:2222`（用户 `y700`/密码 `y700`）；
  - 实在不行才用 `boot-y700-abl-mem.img` 救援镜像（RNDIS+COM8），它不是正常系统。
- **重启 GDM 会杀掉用户会话，也可能杀掉用户建立的 SSH 端口转发**。做显示/登录
  实验前先确保还有 LAN 或其他独立访问路径，别把唯一通道切断。
- 强制断电/长按电源重启可能让 journald 报 `corrupted or uncleanly shut down`；
  这类告警是上次异常关机留下的，不代表当前 boot 有新故障，可用
  `journalctl --list-boots` 对照具体 boot ID。
- WiFi 端口转发断了不代表 WiFi 坏了；用 `nmcli`/`iw dev` 区分。用户手动重启后
  需要先确认 `uname -a` 的 uptime 才是新 boot。

## 3. USB-C DP 与 4K60

- 2-lane HBR2（`rate=540000, num_lanes=2`）在 VG2781-4K 上只能 4K30。只加
  `link-frequencies`（HBR3 允许）并不能变成 4K60：该显示器 Type-C partner VDO
  `0x00141447` 只广告 **Pin Assignment C/E（4-lane DP-only）**。
- 把 `&mdss_dp_out` 的 `data-lanes` 从 `<0 1>` 改为 `<0 1 2 3>` 后，DP debug
  `rate=540000, num_lanes=4`，DP active 3840×2160@60、533.28MHz、bpp 30；
  `modetest -M msm -c` 能看到 `3840x2160 60.00`。EDID 型号是 ViewSonic VG2781-4K。
- 读链路状态的首选：
  - `/sys/kernel/debug/dri/ae01000.display-controller/DP-1/dp_debug`
  - `modetest -M msm -c`
  - `/sys/class/drm/card0-DP-1/{status,enabled,modes,edid}`
  - Type-C partner VDO：`/sys/class/typec/port0-partner/port0-partner.0/vdo`
- **不要过早把相关性当因果**：第一次 4-lane 无 hub 启动出现 GNOME
  `Page flip failed: drmModeAtomicCommit: EINVAL`，一度怀疑 4-lane DTB。
  后来把有线管理修好（见下一节）后，4-lane 无 hub 冷启动正常、Page flip
  failed=0；真正相关的是当时网络管理切换后的中间状态。做单变量对照（2-lane 无
  hub、4-lane 无 hub、是否接 DP/是否有 hub）再下结论。
- `Page flip failed` 是 GNOME 的 KMS 提交错误，不是网络错误本身；但网络管理
  切换可间接改变启动时序/会话状态，造成表面上的“没网络就卡 kernel log”。
  复现时同时查 `journalctl -b _COMM=gnome-shell`、DRM status、`loginctl`。
- 4-lane 4K60 和 USB3 5Gbps 都已分别实机确认，但**同一端口不能同时**（C/E
  占满高速 lane）。当前最终镜像保留 4-lane 4K60；需要 USB3 时不要同时接 4K60
  显示器（该显示器只支持 C/E）。

## 4. 有线网络与 GNOME 有线设置

- 这台 Ubuntu 的 `/usr/lib/NetworkManager/conf.d/10-globally-managed-devices.conf`
  默认是 `unmanaged-devices=*,except:type:wifi,except:type:gsm,except:type:cdma`，
  **没有 except ethernet**；这是 GNOME 里没有有线设置、NM 不接管 enx 的根因。
- 在 `/etc/NetworkManager/conf.d/10-globally-managed-devices.conf` 覆盖：
  `unmanaged-devices=*,except:type:wifi,except:type:gsm,except:type:cdma,except:type:ethernet`。
- 同时要把 `/etc/systemd/network/20-ethernet.network` 移走（改名 `.disabled`），
  避免 networkd 和 NM 抢同一个 enx；NM keyfile 用
  `/etc/NetworkManager/system-connections/y700-ethernet.nmconnection`，静态
  192.168.3.109/24、网关 192.168.3.253、DNS 202.96.209.5，mode 600。
- 切换时可能短暂看到 `connected (externally)`：说明 NM 已识别设备但仍由外部
  （旧 networkd 配置）持有 IP；需要 `nmcli connection up y700-ethernet` 或
  重启 NM/networkd 才能变成 `connected:y700-ethernet`。改配置最好用
  `systemd-run --on-active=2s` 延迟重启网络服务，避免 SSH 中途断掉。
- 验证顺序：`nmcli device status` → `ip -br addr` → GNOME 设置有线面板 →
  **重启后**再验证一次自动连接。只验证当前会话不够。

## 5. 蓝牙键盘/鼠标（BLE HOG）

- `hci0` UP RUNNING、能扫描、能配对，不等于能输入。`QingLong 4.0` 与
  `Logi M196` 是 BLE HOG（GATT HID，UUID 0x1812），BlueZ 的 input 插件需要
  `/dev/uhid`。
- 原 config 是 `# CONFIG_UHID is not set`；加入 `CONFIG_UHID=y` 和
  `CONFIG_INPUT_UINPUT=y` 后（kernel #23）才出现 `/dev/uhid`、`/dev/uinput`，
  连接后出现 `QingLong 4.0 Keyboard`/`Logi M196 Mouse` 的 input event 节点。
- 排查时看：`ls -l /dev/uhid`、`bluetoothctl devices/info`、
  `journalctl -b -u bluetooth`、`/proc/bus/input/devices`、`/sys/bus/hid/devices`。
  配对后要用 `bluetoothctl connect <MAC>`（或 GNOME 点击连接）真正建立连接。

## 6. 音频（CS35L45 / WCD9385 / PipeWire）

- CS35L45 两个 amp 必须分别加载 `spk1`/`spk2` 的 protection firmware；驱动要读
  `cirrus,firmware-uid` 作为 wm_adsp system_name（patch 0049）。
- 主线 DSP 上电缺少 vendor 的 `CORE_SOFT_RESET` + `CCM_PM_REMAP`，runtime
  autosuspend 还会 hibernate；会导致首播 `Failed to set mailbox cmd 2`、
  POST_PMU -42 或 watchdog。需要 boot remap/SYNC，且不要允许 hibernate
  （除非专门验证过）。`tb9707f-jack` 先开 AMP、设路由、最后开 Preload。
- **路由用 stock 值**：`DSP_RX1=ASP_RX1`、`DSP_RX2=ASP_RX2`，两个 amp 的默认
  ASPRX slot 是 `0x100`（SPK1 slot0/SPK2 slot1）。不要交换 SPK1 的 DSP_RX1/2，
  不要改成 1/0 槽位；曾试过会导致保护 DSP 几乎无声。已撤回。
- 测试结果：`aplay -D hw:0,0` S24_3LE 左 440Hz/右 660Hz，同时 `arecord`/PipeWire
  采集，双声道均检出对应频率。`PipeWire` 播放规则 S24LE；采集规则固定
  `audio.rate=48000`，否则 GNOME Settings 采集会尝试 44.1k，WCD TX 报
  `Invalid TX sample rate: 44100`。
- GNOME Settings 打开时 PipeWire 会占用采集设备，直接 `arecord -D hw:0,1` 可能
  busy；桌面录音用 `pw-record --target 43 --rate 48000 ...`。
- 音量问题先看 `wpctl get-volume @DEFAULT_AUDIO_SINK@`：我们曾把 sink 留在
  `Volume: 0.00 [MUTED]`，导致“100% 仍很小”。取消静音并设 1.0 后用户确认正常。
  硬件 `SPK1/2 Digital PCM Volume=409`、`Analog PCM Volume=3` 是 stock 值。

## 7. DTS 告警与 dmesg

- 按 vendor fragment@47：`&vamacro` 加
  `vdd-micb-supply = <&vreg_s4a_1p8>`、`qcom,dmic-sample-rate = <600000>`
  （vendor 值是 `qcom,va-dmic-sample-rate = <0x927c0>`）。
- 按 vendor DTBO `<0x44 0x08>`：CS35L45 两个节点 interrupt 用
  `IRQ_TYPE_LEVEL_LOW`（不是 EDGE_BOTH），去掉 hwirq-68 type mismatch。
- 目前 `dmesg --level=err,warn` 仍不干净，剩余：slave DSI PHY probe
  `dsi_get_phy` ERROR；Bluetooth `HCI_IBS_WAKE_ACK in tx state 0`；rx_macro
  `Unsorted reg_defaults`；4 条 SoundWire din/dout port mismatch；一条
  `SWR read enable valid mismatch`；`MultiMedia1: no backend DAIs enabled`；
  接 hub 时另有 `typec_displayport -71`。不要对外宣称“dmesg 无错误警告”。

## 8. 原厂内核研究结论（避免重复劳动）

- `.361` 的 `work/stock-4.19.elf` 是 vmlinux，目标 WiFi/音频驱动实际在 vendor
  分区 `.ko`；已抽出 `work/stock-vendor-modules/` 的 21 个目标模块。`.418`
  的 ELF 已准备（`work/stock-418-4.19.elf`），尚未逐函数 IDA 反编译。
- 原厂 `.418` IKCONFIG 无 `/proc/kcore`、`/dev/mem`、debugfs、kprobes、函数级
  ftrace，MODULE_SIG_FORCE；root Android 仍不能通用读取内核/DMA/ADSP 内存，只能
  看 dmesg/sysfs/mixer。没有必须依赖运行时状态的问题前，不要切 Android。
- 若将来必须 root：先完整备份并验证 Ubuntu，走 slot a（原厂 .418 dtbo + Magisk
  .418 boot），保持 slot b 不动，不写 vbmeta；userdata 已被 Ubuntu ext4 覆盖。

## 9. 每次改动的复现清单

1. 修改 DTS/config/rootfs → 同步仓库与 WSL 源码/构建目录。
2. 只重建需要的对象；打包新 `boot-y700-7.3.10-subsystemsN.img`，记录 sha256。
3. 刷 `boot_a`，等 35 秒；`uname -a`/`uptime` 确认新 boot。
4. 查 `systemctl --failed`、`dmesg --level=err,warn`、GNOME `Page flip failed`、
   `nmcli`、`wpctl`、`modetest`/`dp_debug`。
5. 更新 [docs/status.md](status.md)、README 状态表、AGENTS 状态、patches/README；
   提交 git。不要把 `work/`、`artifacts/`、专有固件或镜像提交。
