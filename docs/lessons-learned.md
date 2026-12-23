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

- 当前工作构建目录是 WSL `/home/<user>/y700/linux/build-next`；`build-oldcfg` 是
  上一阶段旧配置，不要拿错。每次改 config 要同步 `kernel/config/y700-abl-lean.config`
  和 `build-next/.config`，再 `olddefconfig`。
- 内核版本号/时间戳是最直接的验证；`work/flash_boot.py` 可能在设备真正重启前就
  报 `RECONNECTED`（旧的 SSH 会话），**刷完等约 35 秒再查 `uname -a`/`uptime`**。
- 只写 `boot_a`；不要写 slot b、vbmeta、dtbo、xbl 等。每次改 boot 前确认分区大小
  （boot_a = 100,663,296 字节）和 sha256。
- 生产 initramfs 没有 RNDIS/ACM；PC USB 直连不会出网络/串口。LAN 失联时：
  - 让用户接回 USB 网卡 hub，恢复 <IP>；
  - 或用用户建立的 WiFi SSH 端口转发 `<IP>:2222`（用户名/密码不记录）；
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
  <IP>/24、网关 <IP>、DNS <DNS>，mode 600。
- 切换时可能短暂看到 `connected (externally)`：说明 NM 已识别设备但仍由外部
  （旧 networkd 配置）持有 IP；需要 `nmcli connection up y700-ethernet` 或
  重启 NM/networkd 才能变成 `connected:y700-ethernet`。改配置最好用
  `systemd-run --on-active=2s` 延迟重启网络服务，避免 SSH 中途断掉。
- 验证顺序：`nmcli device status` → `ip -br addr` → GNOME 设置有线面板 →
  **重启后**再验证一次自动连接。只验证当前会话不够。

## 5. 蓝牙键盘/鼠标（BLE HOG）

- `hci0` UP RUNNING、能扫描、能配对，不等于能输入。`蓝牙键盘` 与
  `蓝牙鼠标` 是 BLE HOG（GATT HID，UUID 0x1812），BlueZ 的 input 插件需要
  `/dev/uhid`。
- 原 config 是 `# CONFIG_UHID is not set`；加入 `CONFIG_UHID=y` 和
  `CONFIG_INPUT_UINPUT=y` 后（kernel #23）才出现 `/dev/uhid`、`/dev/uinput`，
  连接后出现 `蓝牙键盘 Keyboard`/`蓝牙鼠标 Mouse` 的 input event 节点。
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

## 10. 充电与电池保护（2026-12-22 晚–23）

- 原厂 PD 固定 sink PDO（DTBO `qcom,default-sink-caps`）：5V/3A、9V/3A、12V/2.25A。
  mainline DTS `sink-pdos` 与之一致；15V/20V 两边都没有。45W 是 PPS（APDO）+ 2×SMB1396 泵，
  未移植（mainline 不发 PPS 请求）。
- mainline TCPM 的 PDO 选择：`tcpm_pd_select_pdo()` 用**源 PDO 的功率**比较（不是被我们
  sink cap 限后的功率）；同功率才 tie-break 到更高电压。对 VG2781-4K（12V 3A 源 = 36W
  > 9V 3A 27W）→ 选 12V，Request 电流再被我们 12V/2.25A 的 sink cap 压到 2.25A。
- 原厂内核 `policy_engine.c`：收到 Source_Caps 只做 `pd_select_pdo(pd,1,0,0)`（默认 PDO1 5V），
  真正选择由 userspace 写 `/sys/class/usbpd/usbpd0/select_pdo`；原厂 userspace 是
  `/vendor/bin/hvdcp_opti`（stripped aarch64）：`switch_profile()` 读当前 PDO 并 ±1 逐档
  升降（cool_limited/hot 状态机），不是静态优先级。IDA 反编译文本在 work/hvdcp-*。
- 我们的策略：
  - `USBIN_ADAPTER_ALLOW_CFG` 按协商电压写 0x00/0x02/0x04（5/9/12V），否则 USBIN_OV。
  - ICL = min(3A, tcpm CURRENT_MAX)；**HC 模式**：`USBIN_LOAD_CFG.ICL_OVERRIDE_AFTER_APSD=1`
    （0x1365 0xa5→0xb5），否则 PMIC HW-auto 按 SDP 限 0.9A，写 0x1370 不生效。
  - typec CURRENT_MAX=0（Rp default）时读 APSD：SDP 0.5A / CDP 1.5A / DCP 3.0A
    （stock 常量 SDP=0.5 / CDP=1.5 / DCP=3.0，原来驱动里的 0.9/3/3.3 是错的）。
  - 已实测：PD 9V/3A、12V/2.25A（27W）、PC USB-C Rp3A（ICL 3A，AICL 稳到 1.55A）、
    SDP（500mA；负载>输入 → 电池 Discharging，GNOME 不显示充电是正常的）、DCP 未实测。
- 终止/回充（Lenovo 运行时值，不是 DT 静态值）：
  - ADC ITERM：冷带（≤15°C）−1200 mA，其它 −1700 mA（`CHARGE_TERM_CURRENT`）；公式
    raw = iterm_ma*32767/10000，byteswap 写 0x1067/68；`CHGR_ADC_TERM_CFG`(0x106C) bit0=1。
  - VBAT auto-recharge：`CHGR_CFG2`(0x1051) RECHG bits2:1=0b10（VBAT based）、
    `CHGR_ADC_RECHARGE_THRESHOLD`(0x107E/F) = VBAT_TO_VRAW_ADC(mV)=mV*1e6/194637。
  - EXFG 维护步进：读电量计 Charge Voltage（bq27xxx reg 0x30，4480/4400/4350/4200）→
    FV/recharge 对 (4490/4380, 4420/4250, 4380/4200, 4250/4100)；维护 FV 与 JEITA FV 取 min。
  - 热态 JEITA FV 4.20 < recharge → 循环：recharge 用 min(EXFG 值, FV−150)。
  - 实测：100% → ITERM −1700 立即 TERMINATE（0x1006=0x45）→ status=Full、Not charging、
    current 0；之前 taper 4.5→0.78→0.15A。auto-recharge 到 4.33V 的回升尚未等到实测。
  - 没做：JEITA 滞回（DTBO 无 step-jeita-hysteresis，stock 也是 0）、FG cc-cv 4340。
- DTBO 的 30 W profile 5.8A（不用 45W 的 9.2A）；`set_float_voltage=1` 依旧禁止。
- 电量计 CHGVOLT 通过 `POWER_SUPPLY_PROP_GAUGE_VOLTAGE` 暴露（没加 power_supply_attrs，
  sysfs 看不到，但内核 get_property 可用）。

## 11. CPU 调度 / 性能

- 三簇：4×A55 1.8048GHz(cap 253) / 3×A77 2.4192GHz(cap 777) / 1×A77 3.1872GHz(cap 1024)；
  qcom-cpufreq-hw + schedutil + EAS(sched_energy_aware=1) + EM + uclamp(UCLAMP_TASK +
  UCLAMP_TASK_GROUP)。
- 满载 `yes`×8：10s 全部满频（1804800/2419200/3187200）；20s 后 90°C passive trip
  （sm8250.dtsi，step_wise）→ mid 2342400、prime 2841600，60s 稳定；little 不变。
- 单线程：有时先落 mid 2.4192，再迁到 prime 3.1872。
- Geekbench 6.7.3 Preview：**1337 / 3658**（Integer 1400/3604, FP 1227/3761）；
  nanoreview SD870 均值 1298/3520；SD865 1169/3191；SD8Gen1 1662/4188。
  结果页 https://browser.geekbench.com/v6/cpu/19628846 。
  - 整理发布后 #39（ThinLTO + INIT_STACK_NONE）复测：**1333 / 3620**（−0.3% / −1.0%，噪声内，LTO 无可测收益），
    https://browser.geekbench.com/v6/cpu/19628929 。
- 不要为跑分去关温控 trip；90/95/110 是 mainline sm8250.dtsi 的 passive/critical。

## 12. 构建优化（#37 / #38）

- `CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y`（-O2）本来就有；`LTO_NONE` → `CONFIG_LTO_CLANG_THIN=y`；
  `INIT_STACK_ALL_ZERO=y`（-ftrivial-auto-var-init=zero）→ `INIT_STACK_NONE=y`。
  ThinLTO 构建 ~10 分钟成功。
- `CONFIG_LOCALVERSION="-y700"` → `uname -r` = `7.3.10-y700`；**make 命令行要带
  `LOCALVERSION=`**（空），否则 setlocalversion 会因未打 annotated tag 追加 `+`。
- SQUASHFS 原来只有 zlib → snap 的 xz 镜像挂不上；改成 XZ/LZ4/LZO/ZSTD + 多线程 + FILE_DIRECT
  （最终不用 snap，但配置保留无害）。
- 构建目录 `build-next`（O=），`work/build_final.sh` 是最终构建脚本（copy config →
  olddefconfig → dtb → Image）。
- 其他：CONFIG_DEBUG_INFO=y（体积，不影响运行）；FRAME_POINTER/PAC/BTI/STACKPROTECTOR/KASLR
  保留（安全取舍）。CONFIG_FTRACE/KASAN/UBSAN/CFI 都未设。

## 13. 系统运维事故：purge snapd-glib 连带删掉 GNOME

- 为了“彻底去 snap”执行 `apt-get purge gir1.2-snapd-2 libsnapd-glib-2-1 lxd-installer`，
  apt 自动移除了依赖它们的 gnome-shell、gdm3、ubuntu-desktop-minimal、ubuntu-session、
  gnome-control-center、gnome-settings-daemon、pipewire/wireplumber、cups 等 ~30 个包
  → 重启后停在字符界面（`systemctl is-active gdm3` → not-found，`--failed` 为空）。
- 恢复：`apt-get install -y ubuntu-desktop-minimal ...` 全部装回；`/etc/gdm3/custom.conf`
  被 purge 删掉 → 重写 `[daemon] WaylandEnable=true AutomaticLoginEnable=true
  AutomaticLogin=<user>`；`systemctl start gdm3`；用户重启后正常。
- **教训**：purge 一个库前先 `apt-get purge -s` 看连带删除；`gir1.2-snapd-2` 和
  `libsnapd-glib-2-1` 是 gnome-shell 的依赖，不能删（只是 GLib 库，不是 snapd 系统）。
  snapd 本身已 purge、/snap /var/snap /var/lib/snapd 已删、`/etc/apt/preferences.d/nosnap.pref`
  把 snapd Pin 为 -1；不要 purge snapd-glib。
- 重启 GDM 时用户建立的 SSH 端口转发会短暂断（本机是 <IP>:2222 → 平板 WiFi）；
  等用户重启后恢复。<IP> 有线口在没接网线时不通。

## 14. Chrome

- Ubuntu 26.04 ARM64 上 Chromium 只有 snap 版（`chromium-browser` 是 snap transitional），
  Google 官方 Chrome 现在有 **linux arm64** deb：`google-chrome-stable_current_arm64.deb`
  （dl.google.com/linux/direct/），装完有 `/etc/apt/sources.list.d/google-chrome.sources`。
- 已装 Google Chrome 159.0.8154.112（google-chrome-stable），`--headless=new --dump-dom`
  可用。装 deb 会新增依赖（fonts-liberation 等），不影响桌面。

## 15. 2026-12-23 复盘：传感器/自动旋转/充电/启动/补丁审计

### 15.1 自动旋转：原生校准优先，helper 是症状掩盖
- 最终方案是纯原生：DTS 面板 `rotation = <90>` + iio-sensor-proxy 使用 Shio 0002 的
  180° 矩阵 `-1,0,0;0,-1,0;0,0,1` + iio 0003/0005 广播补丁 + GDM 原生 `monitors.xml`；
  `y700-autorotate` helper 已从设备和仓库彻底删除。
- **面板方向与传感器矩阵会叠加**：Mutter 的 `meta_output_crtc_to_logical_transform`
  会把 `panel_orientation_transform` 叠到朝向 transform 上。旧 helper 直接调用
  `ApplyMonitorsConfig` 写 DSI transform，绕过了 panel orientation，所以当时 90° 矩阵
  看似正确；改回 Mutter 原生管理后，90° 矩阵就会差 90°。不要只看“传感器朝向字符串”
  或“DisplayConfig transform”其中一个；要同时看 `AccelerometerOrientation`、
  logical transform、CRTC 实际模式/旋转和面板 `rotation`。
- 失败组合留作教训：DTS `rotation=0` 时面板只暴露 1600x2560 模式，用户看到竖屏；
  `rotation=90` + 90° 矩阵时原生 Mutter 多转 90°；最终 `rotation=90` + 180° 矩阵正确。
- `orientation-lock=true` 会持久化并让屏幕停在锁定方向。排查“重力横屏但屏幕竖屏”时
  先读 `gsettings get org.gnome.settings-daemon.peripherals.touchscreen orientation-lock`，
  不要先怀疑矩阵。解锁后用户实测横屏恢复。
- Mutter 连接鼠标时把 `touch-mode` 设为 false、`PanelOrientationManaged=false`，原生自动
  旋转停止；用户明确接受此取舍。不要再为了鼠标场景引入后台 helper。
- iio-sensor-proxy 3.9 的 `PropertiesChanged` 只发给已 claim 客户端，而 Mutter 要先看到
  `HasAccelerometer=true` 才 claim，形成死锁；0003 广播 `Has*` 是根因修复。构建必须
  `-Dssc-support=enabled`（默认 auto 不启用 SSC）。0005 再广播 orientation/tilt。
- GDM greeter 使用独立的 `XDG_CONFIG_HOME=/var/lib/gdm3/seat0/config`（不是 greeter 的
  HOME）；设置 greeter 的 `ambient-enabled` 必须带这个环境变量。GDM 登录屏忽明忽暗是
  greeter 原生 ambient 与系统 `tb9707f-als` 争抢背光；将两者同时关闭原生 ambient，
  只保留平滑 ALS。`monitors.xml` 放 `/var/lib/gdm3/seat0/config/monitors.xml`；
  提交到仓库的版本只含 DSI-1，绝不能带入外接显示器序列号。

### 15.2 开机黑屏：不要在依赖链上放 ExecStartPre sleep
- 给 `iio-sensor-proxy.service` 加 `ExecStartPre=/bin/sleep 8` 会让依赖它的
  `tb9707f-als` 和 `y700-screen-toggle` 一起延后，开机黑屏从约 6 秒变成约 12 秒。
  正确做法是 `Restart=always`/`RestartSec=1`/`StartLimitIntervalSec=0` 让 iio 重试到
  SLPI 传感器就绪；配合 0003 广播修复 Mutter 收不到后到实例的问题。
- 每次改 systemd ordering 后跑 `systemd-analyze time`、`critical-chain graphical.target`，
  并实际重启验证，不要只看服务 active。

### 15.3 充电：tcpm 的电压不是 PMIC 实际 VBUS
- 第三方充电器显示 `online=1` 但 `Not charging`、电池放电：先读 PM8150B ADC
  `in_voltage_usb_in_v_div_16_input`（约 12.1V），再读 regmap 0x1006/0x1007/0x1310；
  0x1310 的 `USBIN_OV` 置位、0x1006=DISABLE_CHARGE+ZERO_CHARGE_CURRENT。
- tcpm 在非 PD 源上仍可能报 5V，不能拿它代替 VBUS ADC。非 PD 却输出 12V 的充电器
  属于不兼容源；不能为了它把 `USBIN_ADAPTER_ALLOW` 改成 12V，也不能绕过 USBIN_OV。
  使用标准 5V USB-C 或 PD 充电器。
- 不要用 unbind/rebind 充电驱动“复位”：会因 wake IRQ 已存在返回 -EEXIST，导致驱动
  暂时消失，只能重启恢复；这不是修复手段。
- 原厂 PD 9V/3A（27W）已验证；45W PPS 需移植 2× SMB1396 泵，未做。0019 的写路径仍
  不应用，stock 策略写路径只在已审计的 PM8150B 驱动中启用。

### 15.4 补丁审计与 clean rebuild
- `patches/0001`–`0048` 为 Shio 原始补丁，已应用 46 个（跳过 0019/0027）；0025 的提交
  Subject 与文件 Subject 不同（提交 `33945948b`），不是遗漏。0049–0056 为我们的 8 个
  补丁，提交哈希和上表一致。`patches/userspace/0004` 90° 矩阵补丁已删除，只保留 0003/0005。
- 审计脚本按 Subject 对照 WSL `v7.3.10..HEAD` 并做用户态补丁 dry-run；最终 54 个提交 =
  46 Shio + 8 ours。仅看文件数或只做 `git apply --reverse` 会被后续上下文变化误导，
  应同时核对提交清单、Subject 和关键哈希。
- 发布前必须做一次 **clean rebuild**（新 O= 目录、复制当前 config、olddefconfig、DTB、
  Image），不要只复用旧 build-next 的对象。clean rebuild 的 build 号会从 #44 变 #1
  （内核版本字符串的 build 号是每次构建自增，不是源码差异）；记录清楚，避免误以为源码
  回退。打包后校验 SHA、只写 boot_a、回读校验，再重启检查 `uname`、GDM/传感器状态。
- 发布产物：`artifacts/boot/boot-y700-7.3.10-va6.img`，SHA
  `c7378ed0…34dd531`；tag `y700-7.3.10-r2`。工作树必须干净，README/AGENTS/status/
  lessons-learned/patches/rootfs README 同步更新。

### 15.5 文档与操作习惯
- 任何文档、配置、仓库提交前都做敏感信息扫描：真实用户名/密码/邮箱/IP/MAC/序列号不写；
  GDM `monitors.xml` 要去掉外接显示器序列号；`NetworkManager` 含 IP/MAC 的配置不提交。
- 结论要写明证据、失败尝试和边界；未验证的能力写“未验证/暂缓”，不要夸大。
- 用用户实测作为体验问题的最终判定；用户确认后把结果写回 README/AGENTS/status。

## 16. 相机 bring-up 历史记录（2026-12-23 晚）

> 本节是 bring-up 过程记录；后摄 CFA、最终对焦算法、IRIS pad 对齐和拍照质量策略在 §17 有最终修正，以 §17 为准。

- **CCI 拓扑要从 DTBO `__fixups__` 读**：`fragment@44:target` = `cam_cci0`，
  `fragment@45:target` = `cam_cci1`；两者 `cci-master=<1>` 指各自 CCI 的
  bus1。于是前摄 S5K4H7 是 `cci0_i2c1`，后摄 OV13B10 是 `cci1_i2c1`，不要
  按“两个 camera 节点同在 cci1”猜。前后摄分别在 CSIPHY3/1、MCLK1/3（GPIO95/97）、
  reset GPIO109/92。
- **地址要用芯片 ID 验证**：前摄 qtech 模块的 `slaveAddr` 数组和实测给出 7-bit
  0x10，chip ID 读 0x487b；后摄 7-bit 0x36 读 3 字节 chip ID 0x560d42。模块里
  0xb0 的 slaveAddr 属于 EEPROM 段（regSetting 940），不能当 sensor 地址。
- **原厂模块读取**：`qti-chromatix-parser` 可离线解析 QTI Chromatix V2 .bin 的
  init/mode 寄存器；parser 对 powerSetting 等结构不完整，需结合 downstream
  `enum msm_camera_power_seq_type`（0 MCLK,1 VANA,2 VDIG,3 VIO,4 VAF,8 RESET,
  9 STANDBY）解释。S5K 模式 0 默认曝光 2 行很暗，要发出曝光/增益控制。
- **寄存器控制要实机确认语义**：S5K 的 0x0202/0x0203（big-endian，行数）动曝光
  生效；0x0204/0x0205 在 0x40–0x200 范围内确实改变亮度，超过 0x200 后增益不再
  增长，0x0200/0x0201 改动未起作用，不能仅凭模式表猜为 gain。后摄由主线
  ov13b10 寄存器定义（0x3500..02 曝光，0x3508/09 增益）控制。
- **CAMSS 需要完整 media pipeline**：sensor→csiphy link 被驱动设为
  ENABLED|IMMUTABLE；还需 `media-ctl -l` 使能 csiphy→csid→vfe_rdi；每段用
  `SGRBG10_1X10/宽x高`。software helper 先对该链路发 `media-ctl` 配置、设
  `/dev/video0`/`/dev/video3` 的 `pgAA`，然后 V4L2 mmap；不能用默认 UYVY。
- **RAW10 打包**：`V4L2_PIX_FMT_SGRBG10P` 每 4 像素 5 字节，前 4 字节是
  pixel[9:2]，第 5 字节按 2-bit/像素放低位；最初把前 4 字节当低位会得到
  16/783 双峰假亮度。后摄 VFE 输出 stride 5264（有效 5260 + 4 填充）。
- **控制不能在多次 streamon/off 中盲目替换**：反复开关 pull 流程曾导致 CCI
  timeout/STREAMON 挂起；改为一次 stream 中通过 s_ctrl 更新控制（helper 只在
  首帧后发新值，缓冲需跳过几帧）。切换 camera 后若偶发 timeout，重试流程可恢复。
- **用户态验收要看证据**：Xvfb+openbox 可截 GTK 窗口（Pillow `ImageGrab.grab(xdisplay=...)`），
  xdotool 可点按钮；只启动进程或看到 window 对象不代表预览正常。要检查状态栏、
  实际前后摄画面和保存的 JPEG 文件。测试完应卸载 Xvfb/openbox/xdotool。
- **GT9768 VCM**：i2c 扫描时 rear sensor streaming 才会把 VAF 拉高；本机唯一响应
  地址是 7-bit **0x0c**（不是 actuatorDriver 数据里第一眼看到的 0x12/0x18）。
  VAF 在主线是 `vreg_l7c_2p85`（boot 3.008V，DTBO 2.856–3.104V）。GT9768 上电
  默认 `06=01,07=20`；按 vendor `actuatorDriver` 写 init 后读回 `06=00,07=01`
  （`08=20` 写后读回 0，可能为只读/状态位）。DAC 是 `0x03/0x04` big-endian
  10-bit；本机场景焦点峰值约 DAC 416–464，512/448 清晰、再大/小变虚。
  `v4l2_ctrl` 的默认值并不保证在我们的 `start_streaming` 前已写入（实测未显式
  set focus 时 DAC=0），所以应显式设 `focus_absolute` 或 `--focus N`。
  自动对焦用 16×16 原始块 2×2-binned luma 的相邻块梯度；早期只用 8×8 green
  像素块会被暗光噪声带偏，选了 568 结果虚焦。设 focus 后要等 VCM 稳定并丢旧 buffer
  （helper 等 85ms + 丢 2 帧）。
- **libcamera 0.7 SimplePipeline**：需驱动提供 V4L2_CID_HBLANK/VBLANK 和
  subdev pad0 的 crop get_selection（CROP/CROP_DEFAULT/CROP_BOUNDS）；否则只看到
  “Mandatory control … not available / Unable to get rectangle”。本机
  `linux,cma` dma-heap 无法分配 52MB frame，会打印 `dma-heap allocation failure`；
  必须用 system heap（本机 camera13 起 `CONFIG_DMABUF_HEAPS_SYSTEM=y`,
  `CONFIG_DMABUF_HEAPS_CMA` 禁用，重启后只有 `/dev/dma_heap/system`）。
  `cam -c1 -C1` 第一帧可能全 255，应多帧（≥5）再判断。能枚举/30fps 出流不等于
  可用：缺 CameraSensorHelper 时后摄 AGC 无法正确提亮，仍是实验。
- **熄屏：单一执行器**：用户 dconf 可能回落到 GNOME 默认
  `idle-delay=300/idle-dim=true`，而自定义 `y700-screen-toggle` 还在跑，会变成
  双系统且看视频 180s 被熄背光。GNOME 的 `org.gnome.SessionManager.IsInhibited(8)`
  能正确反映 Chrome “Video Wake Lock”等；root 守护查询用户 bus 需降到对应 uid
  （`setpriv --reuid/--regid --init-groups`，不要每秒用 runuser，会刷 PAM 日志）。
  GNOME 的 `power-button-action` 没有“只熄背光不挂起”的选项，所以这条刚需只能
  由独立守护实现，并让 GNOME 原生 idle blank/dim 保持关闭。
- **预览吞吐**：小 C helper 中逐像素 `powf` 是首个瓶颈；4096 项 gamma LUT 后前
  18.3/后 11.8 fps（Xvfb），再改用 4×4 binning 预览（前 816×612/后 1052×780）
  达 28.2/18.5 fps。app 的 PIL 二次解码和 GdkPixbuf 拷贝也去掉，用
  `Gdk.MemoryTexture.new(..., Gdk.MemoryFormat.R8G8B8, GLib.Bytes.new(data), stride)`
  直接上传纹理。四分之一预览的“拍照”是预览分辨率，高清照片要 `--full`。
- **免掉中间像素数组**：RAW10 每 5 字节正好是 4 像素；把解码、4×4 bin 与 RGB 平均
  融合成一次 pass 后，前/后预览从 28.2/18.5 提到 30.0/29.8 fps（Xvfb）。extract
  finish 共用函数时别忘了里面依赖的全局初始化（`init_gamma_lut()`）也要移进去，
  否则所有输出为黑。
- **IRIS 编码器**：`/dev/video15` 的 `h264_v4l2m2m` 在 ffmpeg 中可实时 30fps 硬件
  H.264。直接喂 816×612 或 832×640 会花屏，pad 到宽高均为 128 倍数
  （front 896×640 / rear 1152×896）后正常；不要误以为是 DTS/首包警告。ffmpeg 解码
  首包仍会报一次 `missing picture in access unit with size 27`，完整解码返回 0。

## 17. 相机/GPU/对焦/充电/dmesg 最终复盘（2026-12-23 晚）

### 17.1 颜色：先验证 CFA，再谈校色
- 用户描述“红色完全变绿”时，首先怀疑 Bayer 相位，而不是继续调 AWB/饱和：
  错相位会把红色主光线计入 G 通道。原先把前后摄都按 SGRBG 解；查 vendor
  `ov13b10` init `0x3813=0x08` 与 upstream SGRBG 模式 `0x3813=0x09` 差一行，
  得出后摄应为 **BGGR**。`camera_desc.cfa_bggr` 必须传遍 bin2/bin4/full/GPU/AF
  所有位置；用户确认修正后红/黑变绿消失。这是 2026-12-23 后摄颜色的真正修复。
- 用户明确“校色大概即可，不用精细”。vendor CCM 分离实验多次出现绿/品红/青偏
  （自有的 gray-world AWB 与 CCM 不匹配）；不要为了“用了原厂矩阵”而硬上造成回归。
  当前 gray-world + 动态饱和 + 低光保守去饱和即可，原厂 CCM 仅记录研究。
- 所有“看起来像修好”的颜色变更都必须由用户实际红物/肤色/黑物目视确认；仅截图
  均值或灰色场景不能证明颜色正确。

### 17.2 自动对焦：好评分 + 少移动 + 先出画面
- 旧 `raw_sharpness`（16×16 block luma 均值梯度）对细密网罩/网格会混叠，同一 DAC
  的分数可差 2 倍，AF 会选中 0/56/128 等明显错误位置；85ms settle 也不足。
  试过 250/450/700ms 与 18 点 coarse/fine，证明“只缩步数或加等待”不够。
- 最终评分：取半分辨率绿色平面（按 BGGR/GRBG 正确位置），两遍 5-tap Gaussian
  (σ≈1.4) 后算全图中心差分梯度平方均值。30 帧/焦点固定曝光扫描：峰值在
  448–576 DAC，896/1023 明显低；与目视清晰度一致。
- 最终搜索：从缓存 DAC（无则512）出发，64-DAC hill-climb，左右邻点各评估，
  向更高分方向走直至两边不再提升；典型 4–6 次评估。**不要退回固定的 18 点全扫**。
  250ms settle + drain 4 帧；起始 `gain=cam->gain_max` (0x7c0) 再 AE 到3180，提高评分信噪比。
- 写出 `/tmp/y700-cam-focus-<uid>`，无缓存时用 driver default 512；`Y700_AF_SETTLE_MS`
  只供调试。DAC 448/512 多次实验都能明确合焦。
- **打开速度和自动对焦不是二选一**：预览先输出一帧（缓存/默认焦点），然后在同一
  stream 做 AF；用户先看到画面（实测首帧 0.494/0.523s），1.1–1.4 秒后出清晰帧
  （总计 1.65–1.87s）。后摄预览每次带 `--autofocus`；按“重新对焦”只是重启这个流程。
  `--autofocus` 不是每帧都跑，只在 frame_no==1 时跑一次。
- 别把“AF 不准”当成“色彩/曝光/暂停”问题；能打印每个候选 DAC 的分数和选中的 DAC，
  并对照固定曝光的实拍/扫焦图，才能定位。

### 17.3 GPU 与录像：硬件加速要看真实收益与回退
- EGL surfaceless 在 SSH/无显示也能用 Mesa/freedreno：`EGL_PLATFORM=surfaceless`
  → EGL 1.5/GLES3.2，renderer `freedreno FD650`，可用 dlopen 避免硬依赖。
- GPU 全幅去马赛克：raw 用 `GL_R16UI`，输出 RGBA8 FBO；**GLES3 glReadPixels 只有
  GL_RGBA/UNSIGNED_BYTE 可靠**，GL_RGB 会 GL_INVALID_OPERATION。旧静态 glibc 二进制
  dlopen Mesa EGL 会段错误，GPU 版 helper 必须动态链接（或保证同等加载环境）。
- 实测收益有限：后摄全幅固定曝光 CPU 738–865ms → GPU 630–688ms（约80–150ms）；
  前摄 GPU 几乎不省，一次还出现进程退出/EGL清理 60s timeout。因此应用把 GPU
  放首选、20s 超时自动回退 CPU，不能只留 GPU 单路径。GPU bin4 预览虽能正确出图，
  2秒 helper CPU ticks 反而升高（前106→123、后127→137），默认预览保持 CPU。
  **“用了 GPU”不是成功，必须实测端到端时间/画质/CPU 和回退。**
- IRIS H.264：宽必须128倍数、高16倍数（896×612 测试段错误、896×624 正常），
  因此 pad 到前896×624/后1152×784并保持居中；不要只 `-b:v 6M` 假设能控制码率
  （实测仍约30Mbps，V4L2没有成功）。ffmpeg Pulse 默认源录 AAC；root 因 pulse uid
  检查不行，真实测试/运行要登录用户；ffmpeg log 按 uid 命名，避免 root 遗留文件
  导致用户会话打开日志 PermissionError 的静默失败。
- `-shortest`、-map 0:v/1:a、H264 hw + AAC 全链路；解码首个 SPS 包一次
  “missing picture”警告但完整解码 rc=0。Xvfb/root 测试结束清理，不留文件/包。

### 17.4 V4L2 生命周期与 dmesg 审计
- `_stop_preview` 直接 SIGTERM 会留下 subdev `s_stream_enabled=true`；后续
  STREAMON 报 `v4l2-subdev.c:484 call_s_stream` WARNING，DQBUF 永久卡住。
  正确做法：helper 安装 SIGTERM/SIGINT handler，设置 flag、退出循环后
  `v4l2_stream(0)`+`v4l2_close`；`v4l2_dequeue_copy` 前 `poll(3s)` 防无限睡。
  测试相机时要正常停流或彻底重启；不要用杀进程反复压测后把其 warning 当作 boot 状态。
- 大量压力/异常终止测试会让 dmesg 留下多条 WARNING/CCI timeout；最终验收必须
  **重启得到干净 boot dmesg** 后测正常用例，再看 `dmesg --level=err,warn` 与
  `/proc/sys/kernel/tainted`。最终 #58：tainted=0，无 WARNING:/Call trace，仍保留
  11 条既有已知驱动 err/warn（见 status 最终审计）；不能宣称“完全干净”。
- 自己新增 property 要同步 sysfs 表：`include/linux/power_supply.h` 加 enum 但
  `power_supply_attrs[]` 漏项会启动警告 `Property 76 skipped...`，且 sysfs/uevent
  出现 `(null)`。patch0062 添加后 `gauge_voltage` 可读4480，警告消失。

### 17.5 充电异常：先读 battery 和 AICL，再决定是否动参数
- “充电器显示 Charging、PD 9V/3A、USB online=1，但电池 Discharging -2.1A”时，
  不能只看 charger 的 status。要同时看 bq27 gauge `status/current_now/voltage_now/
  capacity`，以及 PMIC `ICL_STATUS=0x1106`、`AICL_STATUS=0x1108`。本次
  0x1106=0x3c(3A) 但 0x1108=0x0a(500mA)，0x1310=0x10 无USBIN_OV，0x1340=0 无suspend，
  0x1042=01 充电使能，说明 AICL 状态滞留。
- 不要急着写 FV/FCC/ICL 或 unbind 驱动；先 `reboot`。本次重启后 charger
  3A、battery Charging +4.0A，capacity 28→32→38→40%，刷 #58 后仍正常。相机提交
  没有动充电寄存器/逻辑：这是软件 AICL 状态，不是硬件被调坏。复发先拔插/换原厂
  线，仍无效则重启；详见 charging.md §11。
- 重启/刷机后充电会恢复，但还需持续观测：用多时间点 capacity/current 确认不是瞬时。

### 17.6 发布前收口
- 交付给用户前重新：
  1) 记录最终 `git status`、未跟踪文件、通配敏感字符检查（用户名/IP/MAC/邮箱）；
  2) `git diff --check`、文档内链接、patch-id 对照（14/14 一致）；
  3) `work/build_final.sh` → pack → 只刷 boot_a → 回读 SHA → 重启 → uname/充电/dmesg；
  4) 正常相机 preview/AF/full/（至少一次 GUI 或直接 stdout 首帧计时）；
  5) 清理 /tmp 测试文件、Xvfb 包、无残留 y700-cam/app 进程；
  6) 更新 README/AGENTS/status/lessons/patch README；commit + annotated tag
     `y700-7.3.10-r3`（别名 camera14-final），push branch+tag 到 origin 和 github。
- 不夸大：Spectra IPE/BPS/ICP/DSP 仍未接入主线；硬件 ISP 调研/移植风险文档保留。
  颜色/AWB 保持“rough enough”，不要再碰稳定默认；任何新改动都要保留 va6/camera13
  回退镜像和技术边界。

## 18. 2026-12-24 复盘：s2idle 恢复黑屏 / Vulkan 边界

### 18.1 背光亮但屏黑：先把 IBB enable 失败和 UI/背光分开

- 看到“按电源键背光亮、屏黑”，不要先重装 GNOME 或换 GNOME；先取上一 boot
  journal：`journalctl -b -1 | grep -iE "suspend exit|panel|ibb|nvt"`。本次关键
  错误是 `ibb: Enabled check timed out` → `panel-novatek-nt36523 ... failed to
  enable ibb regulator: -110` → `NVT-ts-spi ... download firmware failed`。
- 面板 `nt36523_prepare()` 顺序：vddio→vdd→lab→ibb→reset→init；`regulator_enable`
  返回错误就 return，不执行 reset/init。`bl_power` daemon 只会写背光，所以仍
  会“亮背光”。触摸 resume 依赖 panel reset/init，所以 NVT download failure 是
  第二级症状，不需要单独修触摸。
- 根因回归：0049 增加 panel `lab-supply`/`ibb-supply` 并启用 qcom-labibb；boot 时
  bootloader 已配置 LAB/IBB，所以 boot 看似正常；挂起 unprepare 关闭后，resume
  的 re-enable on PM8150L 一直等不到 VREG_OK/ENABLE。之前 #14 没有 kernel 管这
  两条 rail，挂起/触摸验证正常。**删掉 supply 引用并 disable labibb 节点**后，
  回到 bootloader 配置状态即可；不改电压、时序、寄存器值。
- 进程教训：DTS 里“按 vendor 顺序加齐 supply”不一定更好；每加一个 regulator
  消费者都要测 **boot→挂起→唤醒**。boot 通过不代表 resume 通过；bootloader 留下
  的 regulator 状态可能掩盖 enable 路径 bug。对无法验证 re-enable 的 regulator
  先不要纳入 kernel 生命周期（或标记好备选回退）。
- 验证约定：`rtcwake -m mem -s 12` 可无人值守触发 `/sys/power/suspend_stats`
  并核 `success/fail`、`PM: suspend exit`、错误是否消失；这验证内核 resume，
  但仍要用户手测物理电源键 + GNOME 挂起入口。恢复后 `PDM: sensor_process crash`
  → SLPI remoteproc recover、geni_i2c/bq27xxx 温度读错仍存在（既往，另一问题），
  不要在文档宣称“恢复后 dmesg 完全干净”。不要把 SLPI crash 误认为本次屏黑的
  原因；panel error 才是直接阻断。
- 构建：仅改 DTS 不会自动增加 uname build 号。要区分发布内核，可 touch
  `init/version-timestamp.c` 强制 version.o 重建/relink，让 `scripts/build-version`
  将 `.version` 从58→59；最终 `boot-y700-7.3.10-r4.img` = #59。记录 SHA，
  保留上一版 r3 image。

### 18.2 “GNOME 完全 Vulkan”不是环境变量能实现的

- 先验证技术事实：`strings /usr/lib/aarch64-linux-gnu/libmutter-18.so.0` 无
  `vulkan`；gnome-shell ldd 只链接 libmutter-clutter/cogl/mtk，不链接 libgtk4；
  Mutter 50.1 无 Vulkan compositor（只有 GTK4 的 GSK 有 Vulkan renderer）。
  不要设置一个 `GSK_RENDERER=vulkan` 就宣称“整个 GNOME 已 Vulkan”。
- 能做的最好准备：GTK4 应用（Files/Settings 等）设置
  `GSK_RENDERER=vulkan` + `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/freedreno_icd.json`。
  写入 `/etc/environment`、`/etc/environment.d/*.conf`、用户
  `~/.config/environment.d/*.conf`，下次登录生效。
- 验证方式：`gtk4-rendernode-tool render --renderer=vulkan` 在临时 Xvfb 下成功，
  强制 `VK_DRIVER_FILES=freedreno_icd.json` 仍成功，输出与 GL 输出逐像素一致；
  `vulkaninfo --summary` = Turnip Adreno (TM) 650/Mesa 26.2.4。测试完 purge Xvfb。
  `runuser -l` 不走 systemd user environment generator，不能用它断言登录环境为空；
  真实验证用用户登录后的 `systemctl --user show-environment | grep GSK_RENDERER`。
- 如果用户要“整个 GNOME Shell 也 Vulkan”，唯一诚实答复是目前未实现/需要
  新的 Mutter Vulkan 后端，属于大工程，不是配置项；不要重写或冒险改 GNOME 包。
