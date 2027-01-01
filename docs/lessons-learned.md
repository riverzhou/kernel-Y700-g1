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

- **位深（2026-12-25，kernel #63）**：播放/采集现都走 `S32_LE` = 32-bit 容器 +
  24 valid bits（ADSP ASM 拒 bits_per_sample=32，q6asm-dai 的 S32_LE 映射到 24；
  不是真 32-bit 分辨率）。WirePlumber 配置在 `51-y700-format.conf`：sink、source
  都 `audio.format="S32LE"`。**采集不要用 S24_LE**：ADSP 的 24-bit 采集数据是
  MSB 对齐在 32-bit word（低 8 位 0），而 ALSA S24_LE 期望 low-24 对齐 →
  “8-bit 错位”；把采集按 S32_LE 暴露才对（patch 0065）。另外 `q6afe` TX CODEC
  DMA 端口拒 bit_width=32（`AFE enable for port 0xb037 failed -22`），故
  `q6dma_hw_params()` 对 S32_LE capture 传 bit_width=24。PipeWire 格式名坑：
  PipeWire `S24LE` = ALSA S24_3LE（采集不支持），24-in-32 是 `S24_32LE`；
  `S32LE` = ALSA S32_LE。用 `pw-record --format s32`（不是 s24_32），并看
  `/proc/asound/card0/pcm1c/sub0/hw_params` 的 format 验证。

## 7. DTS 告警与 dmesg

- 按 vendor fragment@47：`&vamacro` 加
  `vdd-micb-supply = <&vreg_s4a_1p8>`、`qcom,dmic-sample-rate = <600000>`
  （vendor 值是 `qcom,va-dmic-sample-rate = <0x927c0>`）。
- 按 vendor DTBO `<0x44 0x08>`：CS35L45 两个节点 interrupt 用
  `IRQ_TYPE_LEVEL_LOW`（不是 EDGE_BOTH），去掉 hwirq-68 type mismatch。
- r15 已修复：slave DSI PHY deferred probe `dsi_get_phy` ERROR（改为 debug）、
  FastRPC reserved-memory DMA range 警告（先设 DMA mask）、rx_macro
  `Unsorted reg_defaults`（驱动内排序）。
- r15 仍保留的非致命项：Bluetooth `HCI_IBS_WAKE_ACK in tx state 0`/偶发
  `Frame reassembly failed`；4 条 SoundWire din/dout port mismatch；一条
  `SWR read enable valid mismatch`；`MultiMedia1: no backend DAIs enabled`；
  启动/恢复偶发 QRTR `failed to announce new service`；`gcc/gpucc` 的
  `Forcing sync_state()`（cmdline 预期）；s2idle 时 `dwc3 ... HS-PHY not in L2`；
  接 hub 时另有 `typec_displayport -71`。完整分类见
  [dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md)。
  不要对外宣称“dmesg 无任何错误警告”，但可说明已知项均已分类且无功能影响。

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
  2) `git diff --check`、文档内链接、patch-id 对照（16/16 一致）；
  3) `work/build_final.sh` → pack → 只刷 boot_a → 回读 SHA → 重启 → uname/充电/dmesg；
  4) 正常相机 preview/AF/full/（至少一次 GUI 或直接 stdout 首帧计时）；
  5) 清理 /tmp 测试文件、Xvfb 包、无残留 y700-cam/app 进程；
  6) 更新 README/AGENTS/status/lessons/patch README；commit + annotated tag
     `y700-7.3.10-r3`（别名 camera14-final），push branch+tag 到 origin 和 github。
- 不夸大：Spectra IPE/BPS/ICP/DSP 仍未接入主线；硬件 ISP 调研/移植风险文档保留。
  颜色/AWB 保持“rough enough”，不要再碰稳定默认；任何新改动都要保留 va6/camera13
  回退镜像和技术边界。

## 19. 2026-12-24 r4 花屏回退教训：面板偏置导轨不能随手禁掉

- 为绕过 s2idle resume 的 `ibb: Enabled check timed out`，r4 曾在 DTS 中移除面板
  `lab-supply`/`ibb-supply` 并禁用 `pm8150l/labibb`。日志上的 resume 错误消失了，
  但重启后屏幕 **花屏**。刷回 r3/camera14 #58 后用户确认显示恢复正常。
- 这说明 LAB/IBB 不只是“挂起恢复时会被卡住的供电”：它们是面板正常显示所需的偏置。
  看到 regulator enable timeout 时，**不能以去掉/禁掉稳压器来解决**；应保留偏置并
  研究安全的恢复/保持机制，且一定要实机目视验证画面，而不是只看 dmesg 和
  `suspend_stats` 通过。
- 用户明确要求不再乱动电压/电流/电源轨：这之后暂停一切 panel regulator 修复尝试，
  保持 r3/#58 的已知良好配置（bootloader 已上电的正常状态）；未经用户明确同意
  不得再刷相关实验内核。坏 r4 tag 删除、镜像移到 `artifacts/boot/withdrawn/`、
  WSL reset 到 `0bfcc8236`，文档恢复 r3 并把此次失败写入 status。
- 保留的用户态安全改动仅是 GTK4 GSK Vulkan 环境（Turnip ICD）：Xvfb 下
  `gtk4-rendernode-tool render --renderer=vulkan` 输出与 GL 逐像素相同；但 GNOME Shell
  仍无 Vulkan compositor。不要把“GTK4 Vulkan 已配置”说成“GNOME 完全 Vulkan”。
- 恢复已知良好镜像后，先确认屏幕/显示由用户目视正常；任何 `suspend_stats` 或
  dmesg 的“成功”都不能代替目视验证显示质量。

## 20. 2026-12-24 复盘：s2idle 真正修好（保留面板电源轨）与“标准 GNOME Vulkan”的边界

- **调试链**：挂起后背光亮、屏黑→先读上一 boot journal：`ibb: Enabled check timed out`
  → `panel-novatek-nt36523 ... failed to enable ibb regulator: -110` → NVT touch
  download firmware failed。面板 prepare 在 IBB 失败处提前返回，不执行 reset/init；
  触摸失败是次级症状。r4 删 LAB/IBB supply 虽消除日志错误却导致花屏（用户目视发现），
  已回退。**消除报错≠修好**；必须用户目视屏幕＋触摸。
- **r5 最终修复（patch 0064）**：面板首次 prepare 成功时四轨（vddio/vdd/lab/ibb）
  已按原厂顺序启用且电压不变；用 `bool rails_kept` 记住，此后 unprepare 不再 disable
  这些轨，resume prepare 跳过 regulator_enable 只做 reset/init，硬件与 boot 成功状态
  一致；不改任何电压/电流/寄存器值。patch 0063 是 suspend 期间
  `smb5_policy_work` 的 I2C guard（`pm_suspend_target_state`），只防止
  “Transfer while suspended” WARN/taint512。
- **验证**：GNOME 用户会话 RTC success=1；标准 GDM + `systemctl suspend` + RTC
  success=1 fail=0、taint=0、GDM/gnome-shell 存活、bl_power=0、dpms=On；resume 日志
  显示 `reusing retained panel power rails across unprepare` → `PM: suspend exit`。
  r5 可作回退之外的新正常基线；r3/#58 camera14 仍是 last-known-good 旧镜像。
  已知残留：SLPI sensor_process crash→自动恢复、I2C/gauge 温度瞬态；不夸大干净。
- **Vulkan 的边界与避免误读参考工程**：OnePlus9R 的“Vulkan solved”不是 GNOME
  Shell/Mutter，而是 **Phosh/Phoc + WLR_RENDERER=vulkan**（wlroots 合成器）。我们
  照做也实机验证了 Phoc 日志 Turnip/Vulkan 与截图，但用户要求标准 GNOME 后已全部
  卸载并恢复 GDM。标准 GNOME 50.1 的所有 mutter/cogl/clutter/gnome-shell 二进制
  均无 Vulkan token；GNOME 50/51 发布说明无 Shell Vulkan 后端；上游 issue #2606
  仍是“rewrite of compositor to use Wgpu or Vulkan”的需求。给 GNOME 加 Vulkan 需要
  重写 Cogl/Mutter 渲染链路（大工程），不是编译选项或小 patch。当前最大安全范围：
  GTK4 应用 GSK_RENDERER=vulkan（保留），Shell 仍 EGL/OpenGL。不要对用户声称
  “标准 GNOME 已全 Vulkan”。
- **流程教训**：改参考工程方案前先确认它实际用的是什么 shell/compositor；用户明确
  说“不是 Phosh”后立刻恢复原 GDM/卸载；关掉/卸载后检查 display-manager symlink、
  默认 target 和运行进程；截图可以用 grim 在 Wayland 上验证真实渲染（Phosh 试验时），
  但恢复 GNOME 后不把其配置留在系统。
- **Phosh 的 dconf 残留**：Phosh 会话会把用户 `org.gnome.desktop.wm.preferences
  button-layout` 改成 `'appmenu:'`，即使 purge 全部 Phosh 包，该用户配置仍保留
  并让标准 GNOME 窗口缺少最小化/最大化/关闭按钮。恢复 Ubuntu 默认
  `':minimize,maximize,close'` 即可，无需重装 GNOME、重启会话或重刷内核；要到
  登录用户的会话总线上改，改完同时检查 GTK4 的 `gtk-decoration-layout`。

## 21. 2026-12-24 傍晚：5 GHz WPA3-SAE 首连 4-way 超时的排查与 WiFi 配置固化

- **环境**：QCA6390 / ath11k，5 GHz AP 为 WPA2-PSK + SAE 过渡模式，
  `wpa_supplicant` 日志 `SME: Selected AP supports MFP: require MFP`；当前连接
  实际协商为 SAE（`wpa_cli status` → `key_mgmt=SAE`）。WiFi profile 由 netplan
  写回管理：`/etc/netplan/90-NM-<uuid>.yaml`，`nmcli connection modify` 的结果
  会回写该 yaml（重启仍生效）；运行时拷贝在
  `/run/NetworkManager/system-connections/netplan-NM-<uuid>-<ssid>.nmconnection`，
  每次启动由 netplan 重新生成。
- **症状（发生在长时间 s2idle 后强制重启，即 AP 认为客户端未正常 deauth）**：
  开机自动连接时 SAE 认证可完成、`Associated with ...` 后约 10 s 出现
  `Authentication with ... timed out`、`CTRL-EVENT-DISCONNECTED ... reason=3
  locally_generated=1`。PMF 没关时连续 5 次失败（每次都 `Added BSSID ... into
  ignore list`），随后 NetworkManager 放弃；很久后手动 `nmcli connection up`
  才成功。开 DEBUG 看到失败的那一次：SAE completed → Associated → **没有
  `WPA: RX message 1 of 4-Way Handshake`**（AP 没发/没送到 EAPOL-Key 1）→
  `Setting authentication timeout: 10 sec` 超时 → 本地 deauth。
- **有效的两项设置（已持久化）**：
  - `nmcli connection modify <conn> 802-11-wireless-security.pmf 1`
    （**1 = disable PMF**，不是关 WPA3；连接仍是 `key_mgmt=SAE`，只是
    `wpa_cli status` 不再出现 `pmf=` 行，wpa 日志有
    `WPA: not using MGMT group cipher`）。
  - `nmcli connection modify <conn> 802-11-wireless.powersave 2`（per-connection
    关省电；验证 `iw dev <if> get power_save` 必须是 `off`）。**坑**：全局
    `/etc/NetworkManager/conf.d/99-y700-wifi.conf` 的 `[connection] wifi.powersave = 2`
    设了之后 `iw ... get power_save` 仍是 `on`；**以连接属性 + `iw` 实测为准**。
- **实测效果**：干净 reboot（NetworkManager 正常 deauth）从 `Activation: starting`
  到 `CTRL-EVENT-CONNECTED` 约 3 s；硬重置（`echo b > /proc/sysrq-trigger`，模拟
  非正常断电）→ 第一次 4-way 10 s 超时，然后 wpa 自动 deauth + 重试，约 12 s
  连上。**PMF=1 把“反复失败、要等很久手动重连”变成“一次超时后自动恢复”**。
  分场景记录，不要把清理后的 3 s 说成“非正常断线也 3 s”。
- **根因判断（工作假设，无 AP 侧日志）**：干净重启每次 3 s；一切非正常断线
  （硬重置/断电）后恰好第一次 4-way 收不到 EAPOL-Key 1，deauth 后下一次即成功
  → **AP 保留了旧 station 状态**；PMF 开着时本地非保护 deauth 可能不被 AP 处理，
  于是每次重试都超时（循环）。这是 AP 侧行为，设备侧只能让它尽早发 deauth 重试。
  **不要把这项说成“已根治首连 10 秒超时”**。
- **诊断命令/日志特征（只读）**：
  - `journalctl -b -u wpa_supplicant -u NetworkManager`，
    `journalctl -b -k | grep wlp`；`journalctl --list-boots` 的索引会随新 boot
    变化，跨 boot 定性用 boot ID 找，不要用固定 `-b -2`。
  - `wpa_cli -i <if> status`（看 `key_mgmt`、`pmf=`、`wpa_state`）；
    `iw dev <if> get power_save`。
  - `wpa_cli -i <if> log_level DEBUG` 只对当前进程有效（重启失效）；要开机即
    DEBUG，可临时给 `wpa_supplicant.service` 加 drop-in（`ExecStart=` 清空后
    再加 `-d`），测完**必须删除**（本机已删）。
  - 失败链路特征：`SAE completed` → `Associated with` → 无
    `RX message 1 of 4-Way Handshake` → `Setting authentication timeout: 10 sec`
    → `Authentication with ... timed out`。
  - `WPA: drop TX EAPOL in non-IEEE 802.1X mode (type=1 len=0)` 是正常的
    EAPOL-Start 被丢，不是错误；`nl80211: send_event_marker failed: Source based
    routing not supported` 也无害。
- **失败尝试 / 不要做**：
  - **不要用换 MAC 绕 AP 的旧 station**：`cloned-mac-address=random` + 静态 IPv4
    （保留原 IP）设备端确实能连成功，但网关的端口转发随即不可达（疑为静态
    ARP/DHCP 绑定到原 MAC），直接失联。已用事先备份的 netplan 原档 +
    `setsid sh -c 'sleep N; cp 备份 ...; reboot'` 自动恢复并重启回滚。做任何
    可能断网的实验前：先备份 `/etc/netplan/90-NM-*.yaml`、挂自动恢复、永远留
    另一条访问路径。
  - `nmcli connection down/up` 在只有 WiFi 一条路时会断掉自己的 SSH；要假定
    命令会中途死掉。
  - `rfkill block wifi; sleep 2; rfkill unblock wifi` **不能**复现“首连 4-way
    超时”（解锁后一次就成功）。
  - **绝对不要读 `/sys/kernel/debug/regmap/*/registers`**：读它让系统死锁
    （`khugepaged ... blocked for more than 122 seconds`、
    systemd-resolved watchdog timeout），只能强制重启。这次已踩过。
  - `/sys/class/regulator/regulator.*/state` 对 lab/ibb 显示 `disabled`，但
    `num_users=1`、`regulator_summary` 有消费者、屏幕正常——该 state 走
    `ops->is_enabled`（enable bit 回读）并不可信，**不要以它判断偏置有没有开**。
    这也解释了 r3 的 `ibb: Enabled check timed out` 的检查逻辑。
- **当前已落地状态**：连接 `pmf=1`、`powersave=2`、MAC 保持原样、DHCP 自动
  （换 MAC 实验已回滚）；`wpa_supplicant -d` 调试 drop-in 已删除；
  `systemctl --failed` 空；`iw dev ... get power_save` = off。
- **遗留**：非正常断线后第一次 4-way 约 10 s 超时仍未消除；可考虑
  NetworkManager 侧“ASSOCIATED 超过 2 s 未 COMPLETED 就强制断开重试”的看门狗
  （尚未做）。详见 docs/status.md 的 2026-12-24 傍晚一节。

## 22. 2026-12-25：GDM greeter 不能驱动 ScreenSaver；默认 96 kHz/24-bit

- **GDM 登录界面“卡住”**: `y700-screen-toggle` 的 `gnome_screensaver_set()` 起初对
  所有 `/run/user/*/bus` 调 `org.gnome.ScreenSaver.SetActive`，把 **GDM greeter** 也
  算进去了。greeter 的 dconf 是 `lock-enabled=true`、`idle-delay=300`（普通用户是
  false/0）；在 greeter 上调 SetActive(true) 进入它的 screen-shield/lock 后，
  从电源键唤醒时的 SetActive(false) 不能恢复登录 UI，且完全没有 gdm-password
  认证日志 → 登录界面“卡住”。**修复：`pw.pw_name.startswith("gdm")` 的会话跳过
  ScreenSaver 调用，只给 greeter 留 bl_power 回退**；普通用户会话的 DPMS off/on
  不受影响。验证：idle 熄屏日志只有 `screen off`（没有 `gnome screen saver active`），
  `bl_power=1`、`dpms=On`；uinput 唤醒后 `screen on`。`systemctl restart gdm3` 可以
  把卡住的 greeter 换新（用户随即成功登录 07:25:47）。
  **2027-01-01 r15.2 更新**：尝试在 greeter `lock-enabled=false` 下重新驱动 greeter
  ScreenSaver，并在唤醒时 `systemctl restart gdm` 重建界面；但仍有黑主界面/“亮→黑→亮”
  闪两次和 2–4 s 慢唤醒。**r15.3 最终回退**：greeter 永远跳过 ScreenSaver、不重启 gdm，
  只用 `bl_power=1` 关背光（DPMS On），唤醒瞬时且无闪烁；普通桌面用户会话仍完整 DPMS。
- **默认 96 kHz/24-bit**：PipeWire `default.clock.rate=96000`（allowed-rates 仍
  [44100 48000 88200 96000]，所以 44.1/48/88.2/96 的流会按源 rate 走，不改源而
  不重采样；空闲 clock 回 96000）、WirePlumber input `audio.rate=96000`。
  采集 48k 上限在 `q6asm_dai_hardware_capture`：`.rates` 改成
  `SNDRV_PCM_RATE_8000_192000`、`.rate_max=96000`（patch 0066 / kernel #64）；
  其余链路（lpass-tx-macro、WCD938X TX）本来就支持 96k。`pw-record --rate 96000`
  后看 `/proc/asound/card0/pcm1c/sub0/hw_params` 应为 `S32_LE rate 96000`。
- **别把"默认 96k"理解成强制 SRC**：allowed-rates 让 48k 流用 48000 硬件率；要
  强制全 96k 就得把 allowed-rates 只留 96000（会对 44.1/48 重采样）。

## 2026-12-26：最高原则补充——拒绝非通行、非合规 hack（用户明确要求）

> **绝对禁止用非通行、非合规的“自作聪明 hack”来解决问题。** 必须遵循各子系统标准 API、状态机、上游通行做法，先找根因；根因未明保持未解决/blocked，如实记录失败与取舍。

### 本次 A 型调试的反面教材（必须记住）

- 原始 `nvt_panel_reinit_work`（0076/0077）从 workqueue 直接调 `drm_panel_disable/unprepare/prepare/enable`，
  绕开 DRM/DSI bridge 的 atomic/power_on 状态机：非标准、非合规。它在 resume/suspend 竞态下产生
  `dsi_host_transfer -EINVAL`、`clk_branch_toggle` WARN、PLL bias imbalance、`failed to initialize panel`。
- 之后连续四个“修法”都犯了头痛医头/碰运气的错：
  - #124 在 `nvt_ts_suspend` 里 `flush_work(&ts->reinit_work)` → DRM modeset 锁死锁；
  - #126 PM notifier `PM_SUSPEND_PREPARE` rwsem → 到得太晚（systemctl→PM ~1.5s，work 0.4s 已跑完）；
  - #128 `panel->enabled/prepared` guard → 与 DSI `power_on` 不同步，不触发；
  - #129/#130 检查 DSI `power_on`（DSI0→DSI0+1）→ 仍 pifail（TOCTOU/状态不同步）。
- 正确做法应是：修 **NVT firmware `not NORMAL_RUN`/WDT 的根因**（resume 时序、固件状态机、SPI 竞态等）；
  触摸恢复限定在触摸驱动内（reset GPIO/SPI/固件重传）；若确需重初始化 panel，必须让 DRM 核心按
  atomic/DPMS 标准流程做，不能从 touch work 裸调 `drm_panel_*`。
- #133/0087 把不合规 work 停掉（只打印），是“拆不良 hack/安全止损”：屏幕不再被该路径弄坏，
  但 **NVT timeout 的 auto panel reinit 恢复也被去掉（下一次 resume 重试）**，不能称为 A 型根因修复。
  README 已改为“安全止损”，A 型根因（NVT timeout/WDT）仍未解决。

## 23. 2026-12-27/28：s2idle A/B 与 YRB2 内核级 recovery

### 23.1 定义与最终状态

- **B 型**：s2idle resume 后无日志横向色带/条纹；由 **0090/h2** 修复：
  `drm_atomic_helper_resume()` 把 `drm_mode_config_reset()` 移进
  `DRM_MODESET_LOCK_ALL_BEGIN` 之后。证据：#163（无 h2）第 6 次条纹+WDT；
  #162/h2 100 轮无条纹；#164 再 50 轮无条纹。
- **A 型**：resume 后全黑屏，伴 NVT `NORMAL_RUN` timeout（A1/62）或 WDT all-FD/FE。
  **根因仍未解**；136A 对应的 TDDI 硬件中断 45 在固件/公开资料里没有名字。
- **最终 YRB2/r8**：`7.3.10-y700-rb2 #1`；0091 是用户批准的内核级兜底，
  **不是根因修复**。A 型仍会发生。

### 23.2 时间线索与反例

- 用户说“BUG 和时间有关”应测**实际 wall sleep**。s2idle 下 dmesg 的
  `PM: suspend entry/exit` 时间差不代表 wall time（时钟停，常见都约 1.6s）；
  实际周期看 loop 日志：alarm5/sleep3 ≈10s/轮，alarm30/sleep8 ≈40s/轮。
- 长休眠也不是绝对安全：vendor1 30/8 曾 150/75 通过，复跑 cycle1 WDT；
  baseline 30/8 也曾在 cycle50 timeout。时间影响概率/平均寿命，不是干净阈值。
- 136A 在 panel prepare 后约 1.05–1.27s 出现，不是固定定时器；固件无
  timer/watchdog/心跳依赖（fw-semantics 全 ILM 审计）。
- 健康/失败：`0x3F061 bit2` 健康=1、失败=0；0x2FEF6==0xEC 是 TDDI mailbox ack，
  0x11 handler 等两次且无超时；不是最终根因。

### 23.3 失败候选清单（避免重复烧时间）

- vendor1（REK gate 提前开 IRQ/awake + 0x51）：150/75 通过是运气；复跑 cycle1 WDT。
- vendor1full：短休眠 cycle3 WDT；vendor1full-a3（异步 restore）cycle24 WDT。
- P1–P4（rails/偏置/off timing/KTZ8866）：多轮失败，未稳定修复。
- fps120：错改 elish 序列 cycle16 WDT；Y700 init cycle8 A1 timeout；runtime post
  DCS cycle31 WDT。
- 0x11 ack-poll/200ms 延时 cycle34 A1 timeout；no-0x11 cycle24 A1 timeout。
- post-off wait 300ms 一次 74/75 通过、第75轮失败；500ms cycle9 失败。
- 旧 0076/0077 workqueue 裸调 `drm_panel_*`/flush_work/PM notifier 等不合规且
  产生 DSI/PLL 错误；0087 删除只是安全止损。
- 0069 MHI keep-DMA 上游反对，已 revert；不是 SMMU fault 根因。
- 用户明确拒绝用户态恢复、自动重启、跳过 s2idle；0091 是内核级兜底。

### 23.4 YRB2/0091 机制与验证

- touch timeout/WDT 错误 work → `msm_kms_recover_display()` →
  `drm_mode_config_helper_suspend()` → `msleep(20)` → `resume()`；只重走
  display/panel suspend-resume，不改电压/时钟、不重启、不跳过 s2idle。
- YRB2 加固：正式 header/Kconfig 依赖、`READ_ONCE/WRITE_ONCE`、DRM unregister
  清理、touch remove `cancel_work_sync`、atomic active、拒绝嵌套 suspend。
- 验证：r7 语义两轮 75 轮共 150 轮、20 次恢复（含 4 次 WDT）全部成功；
  长休眠 3 轮 sanity；r7 20 轮 sanity 2 次恢复；r8 20 轮 sanity 1 次恢复；
  DPMS On、`WARNING/Call trace/BUG/DRM_ERROR/PLL=0`；r8 无 debugfs。
- 结论边界：A 型仍会发生；不能保证所有黑屏；恢复失败回退 #164。

### 23.5 验证方法学（必须遵守）

- 先定义 A/B、分开统计；先复现健康态，再做单变量对照；同一镜像/配置/采集。
- 不要只看 `suspend_stats.success`：A 型 timeout 也会先 +1；不要用
  `firmware not NORMAL_RUN` 字符串同时计错误和 recovery 调度日志（r7 循环曾因此
  nf 误报；正式 0091 已改为 `A-type display recovery start/done` 标记）。
- 每次刷机等 ≥30–35s，核对 `uname -a`/`uptime`；只写 boot_a；boot 卡住长按电源
  10–15s。
- 目视验证不可省；`dmesg` 干净不等于显示正常。
- 诊断与正式版本分开；正式版不得含 A-DIAG/debugfs。

### 23.6 全量审计发现的补丁/配置问题（YRB2 已修）

- 最终树重复 `i2c_set_clientdata()`（nb7vpq904m）和 `dev_set_drvdata()`
  （q6dsp-lpass-clocks）：v7.3.10 基线已有，旧 patch 又加一次；0092 删除。
- 6 个 Y700 源文件 mode 100755 → 100644。
- 0028 补丁文件曾是错误 v4 变体（多一层 `is_master`，会破坏 D-PHY/单链路）；
  最终树是干净 v4 `809f5847d`，补丁文件已更新；上游没有 v5。
- 0019 缺 diff --git/截断 → 重新导出；0089 两封 mbox → 拆为 0089a/0089b；
  36 个 River patch 缺 SoB → 补齐；0072–0074 历史实验纳入 git；incident 日志移出仓库。
- 唯一正式配置 `kernel/config/y700-rb2.config`；旧 lean/display/old config 删除；
  `olddefconfig` 会改变 35 项（LTO/DVB/SQUASHFS 等），必须用最终 `.config`。
- 构建脚本 `scripts/build_boot.sh` 修正 cmdline、BUILD_DIR、initramfs-next、r8 输出。

## 24. 2026-12-28：升级 Linux 7.3.11 / YRB3 / r9

- 通过代理 + Google kernel mirror 的 git 方式拉取 `v7.3.11`（`5e357b17c0c...`）。
  把 r8 的 104 个提交 rebase 到 7.3.11；只有 0075 fastrpc 冲突，确认 7.3.11
  已包含同修复后跳过；其余 103 个提交重放，最终 commit `17be6a1a3`。
- 82 个 patch 文件重新导出；0028 新 commit `07d02227d`，0090 `86f11bf80`，
  0091/0092 `ca565f49d`/`17be6a1a3`；0075 作为“已上游”历史保留，不再应用。
- 正式配置 `y700-rb3.config`：关闭 `DEBUG_INFO`/`DEBUG_FS`。注意 `DEBUG_INFO` 是
  隐藏 bool：必须 `CONFIG_DEBUG_INFO_NONE=y` + 显式 `--disable DEBUG_INFO`，
  只 `--disable DEBUG_INFO` 会被 olddefconfig 重新选回 `DEBUG_INFO=y`。
- 优化项：`CC_OPTIMIZE_FOR_PERFORMANCE=y`（-O2）、ThinLTO、PREEMPT、schedutil、
  HZ=250；**不是** O3/PGO/BOLT。vmlinux 68M（r8 带 debug info 766M），
  debug sections=0。
- r9 uname `7.3.11-y700-rb3 #1`；boot SHA256 `acab1dba...`；已刷 boot_a。
- 回归环境教训：GDM 手工登录需 `AutomaticLoginEnable=false`；正常亮度是
  **1234/2047**，不是测试脚本用过的 102。80 轮半自动：登录后启动，每轮手工电源键
  唤醒，恢复后 6s 再 suspend，无 RTC 闹钟。测试进行中，未提前记通过。

## 25. 2026-12-29：r11 充电热插修复与桌面输入

- **充电驱动要看有效状态，不只看编程值**：Y700 标准 PD 充电器热插失败现场，
  `0x370=0x3c`、`0x360=0x02`、`0x340=0` 都正确，但 `0x107=0x00`、
  `0x108=0x12`，输入电流为 0、电池放电。`RERUN_AICL` 无效，
  `RESTART_AICL` 立即恢复；修复必须在每次 usbin-plugin/PD 合约更新后 restart，
  不能只在 ICL 数值变化时做。修复不改变任何电压/电流/PDO 数值。
- **GNOME 屏幕键盘**：`screen-keyboard-enabled=true` 是强制显示，会压过
  “接实体键盘自动隐藏”的原生逻辑；应设 false，不要误加额外 OSK 服务。
- **电脑模式方向**：用独立 user service 保存/恢复 `PanelOrientationManaged=false`
  且检测到实体键盘/鼠标时的手工 DSI transform，平板模式仍由 GNOME/iio 原生自动旋转。
- **发布纪律**：先确认设备实测通过、正式配置只保留一份、无 DEBUG_INFO/DEBUG_FS 和
  A-DIAG；boot_a 写入后回读 SHA；再提交、打 annotated tag、推双远端并核对
  `git ls-remote`。r11 的正式产物与 tag 为 `y700-7.3.11-r11`。

## 26. 2026-12-30：r12 FUSE 内建与 44.1 kHz 低延迟 xrun

- **AppImage type 2 需要 `/dev/fuse`**。`CONFIG_FUSE_FS=m` 但 rootfs 的 `/lib/modules`
  为空时，`modprobe fuse` 报找不到模块，直接运行报 `fuse: device not found` /
  `Cannot mount AppImage`。r12 正式配置改为 `CONFIG_FUSE_FS=y`，无需 `fuse.ko` 或
  `modules-load.d`；不要用临时模块掩盖配置缺口。
- **`pw-top` 的 ERR 是累积 xrun 计数**。QQM（miniaudio）44.1 kHz 播放时
  `node.latency=276/44100`、sink quantum=256，sink/stream ERR 持续增加并伴随可闻
  爆音/卡顿；`clock.force-rate 48000` 后 20 秒 ERR 不增，恢复 44.1 又增长。
- **先调 quantum，但 512 帧仍不够**：44.1 下 `clock.force-quantum 1024` 或
  `clock.min-quantum 1024` 时 sink=512，短测 ERR 暂稳；重启后 QQM 仍轻微卡顿，
  ERR 继续 8→…→90。最终 `default.clock.min-quantum = 2048`（sink 实际 1024 帧），
  并用 `rootfs/99-y700-qqm-buffer.conf` 按 `application.name="QQM"` 设置
  `pulse.min.req=2048/44100`、`pulse.min.quantum=1024/44100`，把 QQM 节点从
  276 帧提升到 44.1 的 2048 帧、48k 的 2230 帧；两处缺一不可。
- **验证要看实际链路**：`pw-metadata -n settings`、`/proc/asound/card0/pcm0p/sub0/hw_params`、
  `pw-top -b -n 2` 三处一起核对；最终 QQM 44.1/48 各 60 秒 ERR=0，干净的 276 帧
  `pw-play` 流 44.1/48 各 15 秒 ERR=0，sink 两者均 1024 帧。
- r12 发布：配置 `kernel/config/y700-r12.config`，`CONFIG_LOCALVERSION="-y700-r12"`，
  内核源码沿用 r11 commit `729af9bf0bc4`（无新增代码补丁）。

## 27. 2027-01-01：关机、充电模式与触摸 shutdown

- **关机耗电要用普通重启做对照**：10 分钟关机测试的 `charge_now` 差值 9–13 mAh，
  普通重启对照也掉 13 mAh，说明差值主要来自开机启动负载/电量计校准，不能直接算成
  关机漏电。拔掉充电器关机由 `poweroff.target` → PSCI `SYSTEM_OFF` 真正断电；
  `qcom-pon` 只注册重启原因，SM8250 pinctrl 没有 `ps_hold`，不要误加旧 PS_HOLD 驱动。
- **接充电器关机是 bootloader charger mode**：bootloader 会传
  `androidboot.mode=charger`；如果 rootfs 不识别，就会启动完整 GNOME。r15.8 在
  initramfs 中识别该参数，不挂载 rootfs、不启动 systemd/GNOME，只显示文本充电界面；
  拔掉充电器后 `reboot(RB_POWER_OFF)` 断电。给 VBUS/PD 协商留出 10 秒去抖，避免
  `online=0` 瞬时误判。
- **触摸 IC 的 shutdown 语义**：`nvt_ts_shutdown()` 原来只禁用 IRQ/销毁工作队列，
  没有调用 `nvt_ts_suspend()` 发送 deep sleep；r15.8 补丁 0134 补上。它是关机流程
  完整性修复，不是可测量漏电修复（PMIC 最终会切断触摸供电轨）。
