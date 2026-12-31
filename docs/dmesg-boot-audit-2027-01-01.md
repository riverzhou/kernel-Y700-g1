# Y700 r15：dmesg 彻底审计与启动/性能优化（2027-01-01）

本文件记录对 r14 正式镜像的完整 `dmesg`、`journalctl -b -p warning`、`systemd-analyze`
审计，以及 r15 中实际落地并实机验证的修复/优化。**只做本地维护，未发送任何上游邮件。**

## 1. r14 dmesg 警告/错误逐项结论

r14 正式镜像启动后 `dmesg --level=err,warn` 共 21 行。逐项分类如下：

| 日志 | 根因/影响 | r15 处理 |
|---|---|---|
| `msm_dsi ... *ERROR* dsi_get_phy: phy driver is not ready` | `dsi_get_phy()` 等待 PHY 驱动返回 `-EPROBE_DEFER`，属正常延迟探测；用 `DRM_DEV_ERROR` 打印会制造假错误。显示随后正常初始化。 | **修复**：该 defer 路径改为 `DRM_DEV_DEBUG`（0131）。 |
| `qcom,fastrpc ... reserved memory is beyond device's set DMA address range` | `fastrpc_rpmsg_probe()` 在设置 `rdev->dma_mask`/coherent DMA mask 之前调用 `of_reserved_mem_device_init_by_idx()`；实际保留堆在 32-bit 范围内。 | **修复**：先完成 SCM 检查并分配 data，设置 32-bit DMA mask，再初始化 reserved memory（0132）。 |
| `rx_macro ... Driver needs fixing: Unsorted reg_defaults, sorting the copy` | `rx_macro_probe()` 拼接公共默认值和版本专属默认值后未排序，regmap 只能在运行时排序并告警。 | **修复**：驱动内用 `sort()` 排序后再注册 regmap（0133）。 |
| `qcom-soundwire ... din/dout-ports mismatch` ×4 | SM8250 DT 描述 5 个活动端口，硬件寄存器报告 6/1 个端口（包含端口 0 语义）；驱动按 DT 覆盖后音频正常。 | 保留为已知非致命 DT/控制器计数差异；不贸然改 DT 端口数组。 |
| `qcom_swrm_irq_handler: SWR read enable valid mismatch` | 硬件中断位在首次音频启动时出现一次，驱动随后屏蔽该中断位；音频播放/采集均正常。 | 保留；属已知硬件/驱动行为。 |
| `MultiMedia1: ASoC: no backend DAIs enabled ...` | PipeWire/探测路径打开 MultiMedia1 FE 时未配置 backend；实际 `hw:0,0`/`hw:0,1` 播放采集正常。 | 保留；缺少 UCM profile 的非致命探测日志。 |
| `gcc-sm8250`/`sm8250-gpucc ... Timed out. Forcing sync_state()` ×2 | 正式 cmdline 刻意启用 `fw_devlink.sync_state=timeout` 以便未使用时钟/电源域关闭；12s 超时后强制 sync_state 是预期行为。 | 保留；不能删除该 cmdline（r13 PCIe D3cold/功耗依赖）。 |
| `dwc3-qcom-legacy ... port-1 HS-PHY not in L2`（每次 s2idle） | USB 处于 peripheral/OTG 且无连接时，suspend 检查到 port-1 HS PHY 未进入 L2；5 轮 s2idle 恢复、USB/显示/WiFi 正常。Nioctris 文档也记录为已知非致命日志。 | 保留；不影响 s2idle 成功，后续可单独研究 USB PHY 低功耗。 |
| `failed to announce new service` / `failed while handling packet from N:-2` | QRTR 命名空间在远端 DSP 刚注册、尚未完成 HELLO 握手时尝试 announce，返回 `-EAGAIN`；随后握手完成，服务可用。 | 保留；启动/恢复时偶发的 QRTR 握手竞争，不影响传感器/音频。 |
| `Bluetooth: hci0: Frame reassembly failed (-84)`、`Received HCI_IBS_WAKE_ACK in tx state 0` | QCA6390 UART 初始化阶段的控制帧/唤醒确认竞争；BT 固件下载成功、`hci0 UP RUNNING`，K380 绑定正常。 | 保留；不影响蓝牙功能。 |
| `hid-generic ... unknown main item tag 0x0` | Logitech K380 的 HID report descriptor 有非标准项，hid-generic 忽略该项；按键/连接正常。 | 保留；设备固件描述符问题。 |
| `printk: Suspending console(s)` | s2idle 休眠过程的正常控制台日志。 | 非错误。 |

## 2. 用户态 journal 警告清理

`journalctl -b -p warning` 中实际修复项：

| 日志 | 根因 | r15 处理 |
|---|---|---|
| `systemd-modules-load: Failed to find module 'fuse'` | FUSE 已内建（`CONFIG_FUSE_FS=y`），但设备仍保留 `/etc/modules-load.d/y700-fuse.conf`。 | 删除该文件；不再尝试加载不存在的模块。 |
| `Couldn't write ... kernel/apparmor_restrict_unprivileged_userns`、`kernel/yama/ptrace_scope` | 内核未编译 AppArmor/Yama LSM，Ubuntu 默认 sysctl 文件写入失败。 | 用 `/etc/sysctl.d/10-apparmor.conf`、`55-ptrace.conf` 空覆盖，避免无意义写入。 |
| `cron.service: Referenced but unset environment variable EXTRA_OPTS` | cron unit 引用 `$EXTRA_OPTS`，`/etc/default/cron` 未定义。 | 设置空 `EXTRA_OPTS=`。 |
| `55-scsi-sg3_id.rules: SCSI device sdX has no device ID` ×6 | UFS LUN 提供 VPD 0x80 serial，但没有 T10 vendor ID；默认 `.SCSI_ID_SERIAL_SRC="T"`。 | 增加 `00-scsi-sg3_config.rules` 设置 `TS`，使用 serial 作为 ID。 |
| `bluetooth.service ... ConfigurationDirectory 'bluetooth' already exists but mode is different` | `/etc/bluetooth` 是 0755，而 unit 期望 0555。 | 将 `/etc/bluetooth` 调整为 0555。 |
| `localsearch-3: Could not get landlock supported ABI` / `Refusing to extract file data` | 内核未启用 `CONFIG_SECURITY_LANDLOCK`。 | r15 启用 `CONFIG_SECURITY_LANDLOCK=y`（及 `SECURITY_NETWORK/PATH` 依赖）；启动日志出现 `landlock: Up and running.`，localsearch 不再拒绝文件数据提取。 |

仍保留的用户态警告（均为非致命/发行版或可选功能）：

- `systemd-networkd: Failed to open nftables netlink socket`：内核未启用 `NF_TABLES`，networkd 的 IPMasquerade/NFTSet 不可用；当前 WiFi/有线/`usb0` 配置不使用这些功能。为这一条启用整套 nftables 不划算，保留。
- `iio-sensor-proxy: Mount matrix provided by firmware is all 0, falling back to identity matrix!` ×6：SSC 传感器未提供非零 mount matrix；Y700 用户态已采用自定义 180° fallback，实测朝向 `right-up` 正常。保留。
- `colord: failed to get edid data: EDID length is too small`：内屏无 EDID，正常。
- `wireplumber ... Failed to connect to snapd`、`gsd-sharing ... gnome-user-share-webdav.service`、`gsd-usb-protection ... USBGuard`、`gsd-media-keys ... hibernate`、`gnome-shell ... experimental feature` 等：均为未安装/未启用的可选桌面功能或发行版单元提示，不影响核心功能。
- `systemd-logind: Couldn't add lingering user y700, ignoring: No such process`：linger 文件与 logind 启动时序的既有提示；linger 对 user@1000 提前启动有用，保留。
- `geoclue ... ModemManager ... File exists`：ModemManager 被 mask，geoclue 尝试启动失败；GPS/Modem 本机无硬件链路，非关键。
- `wireplumber`/`filter-chain` dependency failed（root SSH 会话）：PipeWire 用户单元带 `ConditionUser=!root`，root 的 `systemctl --user` 会话会出现依赖提示；UID 1000 桌面会话正常。
- `chronyd: Forward time jump detected!`（测试 s2idle 后）：测试 `rtcwake` 时间跳变引起，非内核错误。

## 3. 内核配置/构建优化

r15 在 r14 基础上做以下**保守**配置调整（仍保持 O2 + ThinLTO + ARMv8.2 ISA flags）：

| 选项 | r14 | r15 | 说明 |
|---|---|---|---|
| `CONFIG_NR_CPUS` | 512 | **8** | 本机 8 核（0-7）；减少每 CPU 静态数组/启动内存开销。实测 `online=0-7`、`nproc=8`。 |
| `CONFIG_KALLSYMS_ALL` | y | **n** | 保留 `CONFIG_KALLSYMS=y` 供函数级栈回溯；去掉全数据符号，减小 Image。 |
| `CONFIG_SECURITY_LANDLOCK` | n | **y** | 修复 localsearch 警告，提供可用沙箱；依赖 `SECURITY_NETWORK`/`SECURITY_PATH` 随之为 y。 |
| `CONFIG_CPUMASK_OFFSTACK` | y | 随 NR_CPUS=8 消失 | 小 NR_CPUS 下无需动态 cpumask 分配。 |

结果（r14 正式 vs r15 测试镜像）：

- boot 镜像：32,784,384 B → 约 31,510,528 B（减小约 1.27 MB；主要是 KALLSYMS_ALL 关闭与压缩后 Image 变小）。
- Image gz：17,950,539 B → 16,678,074 B。
- 启动后 `Slab`：约 141,288 kB → 约 103,264–104,704 kB（减少约 37 MB）；`MemFree` 约 7.84 GB → 约 8.97 GB（同机同桌面负载下，部分来自 Slab/启动差异）。
- 内核启动到 `/init`：r14 约 1.77–1.88 s → r15 约 1.62–1.73 s（多次重启）。
- 未采用/未改动：`CONFIG_HZ=250`（保持功耗/延迟平衡）、`TRANSPARENT_HUGEPAGE_ALWAYS`（保持大页性能）、`FRAME_POINTER`（保留可靠栈回溯）、`NUMA_BALANCING`（单节点运行时已为 0）、`SLUB_DEBUG`/`IKCONFIG`（进一步减小体积有限，未冒险改动）。

## 4. 启动速度优化：ALSA DSP preload 与 systemd

### 4.1 最大单点：CS35L45 DSP 预加载

r14 启动时 `alsa-restore.service` 耗时约 2.492 s：保存的 `/var/lib/alsa/asound.state`
把 `SPK1 DSP1 Preload Switch` 和 `SPK2 DSP1 Preload Switch` 设为 `true`，`alsactl restore`
在启动阶段触发两颗 CS35L45 的 DSP 保护固件加载（日志显示每颗 amp 在 3.5–5.4 s 加载一次，
6.5–8.7 s 又重复加载一次）。该预加载只在空闲时保持 DSP 固件，首次播放时 DAPM 仍会按
正常电源序列加载保护固件。

处理：将两个 preload 开关在保存状态中设为 `false`（设备上修改 `/var/lib/alsa/asound.state`；
仓库提供 `rootfs/alsa/disable-dsp-preload.sh` 复现）。结果：

- `alsa-restore.service`：2.492 s → 约 0.23 s（r15 后续 0.40 s 以内）。
- r14（仅关闭 preload，同一内核）：`Startup finished in 1.773s (kernel) + 3.266s (userspace) = 5.039s`，
  `graphical.target` 3.174 s（userspace），比 preload 开启时的 6.297 s 快约 1.26 s。
- 首次 `aplay`/`arecord` 时两颗 amp 的 DSP 固件仍正常加载（5.5–7.7 s，各一次），播放/采集 rc=0；
  连续 5 次播放、休眠后播放/采集均通过。
- 代价：首次播放前多约 1.5 s 的固件加载延迟；空闲时不预加载 DSP，减少启动 CPU/功耗开销。

### 4.2 r15 实测启动时间

r15 测试镜像（`7.3.11-y700-r15 #2`，含 Landlock 增量构建）：

- `Startup finished in 1.616s (kernel) + 2.855s (userspace) = 4.471s`
- `graphical.target reached after 2.791s in userspace`
- 另三次 r15 测试重启（不含 Landlock 的同一配置）内核时间 1.721/1.727/1.730 s，`init_time`
  1.677/1.695/1.714 s；userspace 因 GNOME/GDM 并行服务波动为 3.10–4.37 s，`graphical.target`
  3.04–3.46 s。
- 对比 r14 正式（preload 开启）6.297 s；r14 关闭 preload 5.039 s；r15 正式镜像结果见 §5。

### 4.3 仍可做但本轮未采用的启动优化（权衡）

- `cups/cups-browsed`、`avahi-daemon`、`rsyslog` 等非核心服务当前仍启用；禁用可再省约
  0.1–0.3 s 及少量 CPU，但会失去打印/mDNS/传统 syslog，需按用户需求决定。
- `systemd-remount-fs` 约 0.5–0.6 s、`systemd-journal-flush` 约 0.2 s 在 critical chain 上；
  运行时单独 `mount -o remount,rw /` 仅 0.06 s，启动阶段耗时更像等待/ordering；进一步优化
  需改 initramfs/rootfs 或 journal 存储策略，未在本轮冒险。
- 内核启动仍有大量 built-in 驱动探测/固件加载；`initcall_debug` 级别逐项排查可作为后续实验。
- initramfs 为 14.6 MB gzip（包含 ADSP/SLPI/CDSP/Venus/ath11k/BT 固件）；可尝试 zstd
  initramfs（内核已 `CONFIG_RD_ZSTD=y`）进一步缩短解压时间，但需单独验证 bootloader/打包链。
- 传感器 `iio-sensor-proxy`/`hexagonrpcd` 空闲 CPU 约 2%/1.2%；降低采样率可省电但影响
  自动旋转响应，未改。

## 5. r15 正式镜像与验证

- 内核源码分支/tag：`y700-7.3.11-r15`，commit `dccc9f0bb5a8`（父 `442109fafbd0` = r14）。
- 唯一正式配置：`kernel/config/y700-r15.config`。
- 正式 boot：`artifacts/boot/boot-y700-7.3.11-r15.img`，SHA256 `1474445a8d8ab5e6d5a99f4657a60aaad9b6897ee35e26cf77af4e056b62c9f4`；
  Image gz SHA256 `ce6baa80a96de26192893a8938fa1300182d989e488a6427a420f77c00d17dcc`；DTB SHA256 `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。
- 正式镜像首次启动：`1.924s (kernel) + 4.484s (userspace) = 6.409s`，`graphical.target` 3.464 s（userspace）；相比测试镜像最好 4.471 s 的差异来自 GDM greeter/NetworkManager 并行服务时序波动。
- 正式镜像实机验证：`正式内核 `7.3.11-y700-r15 #1` 启动，`boot_a` 回读 SHA256 与正式镜像一致；`systemctl --failed` 0；DSI connected / DPMS On、brightness=1234、LCD bias enabled；48 kHz S16_LE 采集、96 kHz S32_LE 采集、44.1/48 kHz 播放及连续 5 次播放均 rc=0；VA-API H.264 640×368 48 帧解码 0 错误；H.264 720p/1080p、HEVC 720p 编码均 rc=0（HEVC 1080p 另手动验证 rc=0）；`y700-cam snapshot` 前后摄均 rc=0；5 轮 `rtcwake -m mem -s 5` 全部成功（`success=5 fail=0`），每轮 PCIe 重新上电、ath11k 重载并自动重连 WiFi，显示/蓝牙/传感器/音频恢复；无新增真实 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout；测试后亮度 1234、DPMS On。正式镜像首次启动 `1.924s (kernel) + 4.484s (userspace) = 6.409s`，`graphical.target` 3.464s（userspace）；测试镜像最好一次 `1.616s + 2.855s = 4.471s`（graphical 2.791s），启动总时长受 GDM greeter/NetworkManager 并行波动影响。`。
- 已知未修复项（非致命）：QRTR 握手竞争、SoundWire port mismatch/SWR interrupt、HCI IBS
  wake-ack/frame reassembly、MultiMedia1 no backend、dwc3 HS-PHY not in L2、sync_state timeout。
  与 r14 相比，内核 `dmesg --level=err,warn` 的启动行数从 21 降到约 13（去掉 DSI/FastRPC/
  rx_macro 三类，同时受启动时序影响 QRTR/HCI 行数有波动），journal 中 FUSE/sysctl/cron/
  SCSI/蓝牙目录/Landlock 告警已消失。
