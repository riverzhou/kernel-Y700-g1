# Y700 社区调研、吸收与 r13 测试总结（2027-01-01）

> 后续 r14 已完成 ShioUmiusi/TB-9707F_Mainline 全部 70 个补丁的源码级深审、GPU
> BCM DTS 前提修复、Iris Gen1 编码器修复与 ARMv8.2 ISA 编译优化；r15 又完成了
> dmesg/journal 审计与启动/性能优化（测试最好启动 4.471 s，正式首次 6.409 s；graphical 2.79–3.46 s；Slab 约 104 MB）。详见
> [shio-review-2027-01-01.md](shio-review-2027-01-01.md)、
> [dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md) 与
> [status.md](status.md) 末尾 r15 节。本文件保留 r13 调研/测试历史。

本文件记录 2026-12-30 晚至 2027-01-01 凌晨对 Y700 Gen1（TB-9707F / SM8250-AC）
社区最新进展的调研、筛选、吸收、实机测试和 r13 正式化结果。**只做本地维护与验证，
不发送任何上游邮件。**

## 1. 社区与上游来源

### ShioUmiusi/TB-9707F_Mainline

- 仓库：<https://github.com/ShioUmiusi/TB-9707F_Mainline>
- 调研时最新提交：2026-12-28（`d3ce7762e461`，main 分支）。
- README / `docs/hardware.md` / `docs/bringup.md` 显示：1600×2560@120Hz 双 DSI
  C-PHY、NT36523 触摸/手写笔、Adreno 650 GPU/Turnip、Iris H.264 4K60、双 CS35L45 +
  WCD9385 音频、USB-C DP/PD、WiFi/BT、传感器/FastRPC、UFS/microSD、s2idle、前后摄
  等已可用；已知问题包括后摄 OV13B10+GT9768 自动对焦/时序、VP9 直接 V4L2
  ERROR/LAST/同 fd 重播、仅 s2idle、SMB1396 快充未支持。
- 补丁 0049–0071 中，本轮重点核对了 0051–0071 的稳定性/性能项；0049/0050 为
  226 KB/83 KB 的 CS35L45 Halo DSP 与 APR/Q6/LPASS 生命周期大补丁，暂未吸收。

### Nioctris/legion-y700-g1-linux

- 仓库：<https://github.com/Nioctris/legion-y700-g1-linux>
- 调研时最新提交：2026-12-27（`1bde5fca6c`）。
- `docs/performance.md`、`docs/suspend.md`、`docs/status.md`、`docs/daily-use.md`
  记录了 CPU/GPU/视频审计与 s2idle 功耗调查：
  - 早期 s2idle 约 200 mA；PCIe D3cold 后约 65 mA；LCD bias 后约 46 mA；
    UFS lane clock、CPU-DDR active-only、QCE 关闭、AHB clock 后约 30 mA；
  - 原厂 Android 深睡约 6 mA；Nioctris 的内核仍未记录到 AOSD/CXSD/DDR 深睡
    （`qcom_stats` 计数为 0），剩余约 25 mA 是尚未解决的 SoC 深睡问题；
  - 其 7.2 内核缺 CPU7 3.1872 GHz OPP；**本机 7.3.11 树已含该 OPP 与
    `scaling_max_freq=3187200`，无需再补**；
  - 其 `0100` u_ether、`0101` PCIe D3cold、`0102` LCD bias、`0104` GMU RPMH stop
    guard、`0106` 60Hz、`0107` A650 BCM DDR votes 等补丁被逐一核对。
- 其 `docs/suspend.md` 也说明：`pcie_port_pm=force` 与
  `fw_devlink.sync_state=timeout` 是 D3cold/sync_state 生效的必要 cmdline 参数；
  `fw_devlink.sync_state=timeout` 会在启动约十余秒后打印 GCC/GPUCC
  `Timed out. Forcing sync_state()`，属于预期行为。

### 其他社区仓库

- ShioUmiusi/TB-9707F_Armada（最新 2026-12-29）：SPI 触摸/方向等 userspace
  集成；不是本轮内核补丁重点。
- ShioUmiusi/TB-9707F_Ubuntu（最新 2026-12-29）：GNOME 外接指针旋转保持、
  Y7C1 校准等 userspace 修复；与本轮内核目标不冲突，未改本地 rootfs。
- QingTin-YL/y700-arch-steamos（2026-12-15 初始）：Ubuntu/Arch SteamOS 风格
  配置与 12GB DTS 参考。
- Atu12138/UniXNU-tb9707f（2026-12-31）：iPadOS 目标，非 Linux 内核方向。

### 上游/linux-next

- 2026-12-30 已核对 mainline/linux-next 与 lore 上截至该日的相关线程。
- 本地 7.3.11 树已包含或已吸收：RX 数字音量 0 dB 上限、q6asm/q6dsp 小修复、
  hci_qca memdump work 取消、bq27xxx 状态复查/缺失属性、typec CC debounce 两项、
  PD PHY 启动顺序、typec wakeup-source 绑定/驱动/DTS、RTC SDAM offset 修复、
  typec DisplayPort 非 host 静默拒绝等。
- 未发送任何上游 patch/RFC/回复；`work/upstream-v3/` 仅保留历史记录。

## 2. 本轮吸收的 25 个补丁（0095–0119）

完整清单见 [`patches/README.md`](../patches/README.md)。按主题归纳：

### 2.1 上游/主线回移（13 个）

| 补丁 | 内容 | 作用 |
|---|---|---|
| 0095 | `ASoC: qcom: sm8250: Limit RX digital gain to 0 dB` | 防止 PipeWire/PulseAudio 满音量时 +40 dB 削波 |
| 0096 | `Bluetooth: hci_qca: Cancel memdump work items in qca_close()` | 修复关闭时 delayed work/use-after-free 路径 |
| 0097 | `bq27xxx: Recheck the status after an external power change` | 插拔充电器后更快刷新电池状态 |
| 0098 | `bq27xxx: Don't report missing battery properties as invalid` | 去掉缺失 DT 属性的误报 |
| 0099 | `ASoC: qcom: qdsp6: Fix device node leaks when parsing iommus phandle` | 修复 q6asm/q6apm/q6usb probe 节点泄漏 |
| 0100 | `usb: typec: qcom-pmic-typec: wait for CC debounce in get_cc()` | 等待 PMIC CC debounce，避免错误 Rp/attach |
| 0101 | `usb: typec: qcom-pmic-typec: drop the software CC debounce` | 移除 2 ms 软件 debounce 与延迟工作 |
| 0102 | `usb: typec: qcom-pmic-typec: start the PD PHY before the port` | 先启动 PD PHY，再启动端口 |
| 0103 | `dt-bindings: usb: qcom,pmic-typec: document wakeup-source` | 文档化 wakeup-source |
| 0104 | `usb: typec: qcom-pmic-typec: support waking system from USB events` | 使 Type-C IRQ 可在 s2idle 唤醒 |
| 0105 | `arm64: dts: qcom: sm8250-lenovo-tb9707f: mark Type-C port as wakeup source` | Y700 Type-C 启用 wakeup-source |
| 0106 | `arm64: dts: qcom: sm8250-lenovo-tb9707f: fix RTC SDAM offset` | RTC offset 从 SDAM 0xa0 移到有效窗口 0x60，恢复 `/dev/rtc0` 与 `rtcwake` |
| 0107 | `usb: typec: altmodes: displayport: reject non-DFP_U match quietly` | 非 host 数据角色返回 `-ENODEV`，消除启动 `typec_displayport -71` 错误日志 |

### 2.2 社区稳定性/性能补丁（12 个）

| 补丁 | 来源 | 内容 | 作用 |
|---|---|---|---|
| 0108 | Shio 0056 | `sm8250: mark CPU-DDR interconnect votes active-only` | CPU→DDR 带宽投票带 `ACTIVE_ONLY`，s2idle 时释放 |
| 0109 | Shio 0066（Nioctris 0103 同源） | `ufs-qcom: Enable only lane clocks in lane clock APIs` | 只开关 3 个 lane clock，避免 UFS 非 lane clock 引用泄漏、阻塞 CXO 关闭 |
| 0110 | Shio 0063（Nioctris 0107） | `drm/msm/a6xx: add BCM list for A650` | 让 A650 GMU 正确投 DDR 带宽票 |
| 0111 | Shio 0070 | `firmware: qcom: scm: Keep VMIDs >= 32 in qcom_scm_assign_mem()` | 修复 VMID ≥32 时的 `BIT()`/`int` 截断 |
| 0112 | Shio 0051 | `soc: qcom: pdr: send synchronous INDACK before UP callbacks` | UP 回调前同步等待 INDACK，DOWN 保持回调后 ACK |
| 0113 | Shio 0053 | `wcd938x: symmetric reset pulse, MBHC deinit lock, and CLSH guard` | 改善 ADSP SSR/unbind 时 codec 复位与 MBHC/CLSH 并发 |
| 0114 | Shio 0061 | `wcd938x: synchronize slave IRQ dispatch and teardown` | slave IRQ 发布/销毁与 SoundWire 回调同步，修复 UAF 窗口 |
| 0115 | Shio 0069 | `media: iris: record LAST on error and complete pending drain` | 错误/损坏尾帧仍完成 LAST/EOS 与 drain |
| 0116 | Nioctris 0100 | `usb: gadget: u_ether: wake TX on RX after suspend` | UDC 只报 suspend 不报 resume 时，RX 完成即恢复 TX |
| 0117 | Shio 0059 中的 freezable hunk | `misc: fastrpc: make userspace invoke wait freezable` | 避免 s2idle freezer 伪信号导致 SLPI sensor 进程 `-ERESTARTSYS` |
| 0118 | Nioctris 0101 | `PCI: qcom: clear hotplug capability for D3cold suspend` | 清除 Root Port HPC/HPS，配合 `pcie_port_pm=force` 进入 L2/D3cold |
| 0119 | Nioctris 0102（本地适配） | `backlight: ktz8866: add LCD bias regulator for panel power management` | KTZ8866 LCD bias 作为 regulator，panel prepare/unprepare 时开关；保留 0064 的 LAB/IBB rails_kept 行为 |

## 3. 评估但未吸收的项

- **Shio 0049（226 KB CS35L45 Halo DSP）与 0050（83 KB APR/Q6/LPASS）**：
  体积大、涉及音频 DSP/生命周期主路径；本地现有音频已通过 48k/96k 采集与播放
  验证，且 r13 不引入 Halo DSP 保护路径，暂不吸收。
- **Shio 0052（SoundWire IRQ trigger/recovery/SSR，17 KB）**：与本地已有的
  SoundWire RX/TX 宽度补丁在 `qcom.c` 冲突，未强行适配；保留为后续候选。
- **Shio 0057/0058/0062 与 Nioctris 0105**：相机/标准 S5K4H7+GT97xx/Iris VA-API
  与本地 y700-camera、Iris VA-API/P010 实现重叠或冲突；本地现有相机与视频路径
  工作，未替换。
- **Shio 0059/0071 完整 FastRPC 大补丁**：本地已有 context leak/hang、remote heap
  等 FastRPC 修改；只吸收 0059 中最小且直接针对 s2idle 的 freezable wait hunk。
- **Shio 0060（cs35l45 preload clear）**：依赖本地未采用的 0049 Halo DSP
  代码，当前 `cs35l45` 结构不匹配，未吸收。
- **Shio 0067/0068（Iris Gen1 大改/HEVC visible size）**：本地 Iris 已含
  DRC/VA-API/P010 等不同实现，0069 可干净应用并已吸收；0067/0068 不强行合并。
- **Nioctris 0104（GMU RPMH stop guard）**：本地 `a6xx_rpmh_stop()` 已是
  `if (!test_and_clear_bit(...)) return;` 的正确 guard，无需重复。
- **Nioctris 0106（60Hz mode）**：补丁上下文落在本地非 Y700 的 mode 数组上
  （直接应用会改错面板）；本轮未加入 60Hz 模式，保留为手工适配候选。
- **Nioctris cs35l45 两个补丁**：依赖其 Halo DSP/本地不同 codec 版本，未吸收。

## 4. 实机测试结果

### 4.1 测试镜像（社区补丁）

- 测试分支：`community-20270101`，基于 `upstream-20261230-test`
  （`3f7cf29618e2`），顶部 `f530ee4ce829`。
- 测试内核：`7.3.11-y700-r12 #3 SMP PREEMPT Fri Jan 1 02:31:20 CST 2027`。
- 测试镜像：`artifacts/boot/test-community-20270101.img`，32,776,192 B，SHA256
  `00f12b902e2f423f70d14581465c309996a9762039076d525cf8a0843fb27b9e`；已仅刷
  `boot_a` 并回读校验。
- cmdline 额外参数：`pcie_port_pm=force fw_devlink.sync_state=timeout`。

### 4.2 启动后静态检查

- `boot_a` SHA256 与测试镜像一致；`systemctl --failed` 0 项。
- RTC：`rtc-pm8xxx ... registered as rtc0`，`/dev/rtc0` 存在，启动时间
  `2026-12-31T18:32:10 UTC`，`hwclock -r` 与系统时间一致。
- 显示：`card0-DSI-1/status=connected`，`dpms=On`，`brightness=1234`；
  `/sys/class/regulator/regulator.22 name=lcd-bias state=enabled`。
- 网络/蓝牙：`wlp1s0` UP 且已连接；`hci0` UP RUNNING，rfkill 未阻止。
- 音频：`card0 TB9707F`；RX_RX0/1/2 Digital Volume 最大值均 84（0 dB）；
  48 kHz S16_LE 采集 rc=0、96 kHz S32_LE 采集 rc=0、48 kHz 播放 rc=0。
- GPU/UFS：`3d00000.gpu` devfreq 305–670 MHz；`1d84000.ufshc` devfreq
  37.5–300 MHz；UFS 分区可见。
- 新增预期日志：`gcc-sm8250 ... Timed out. Forcing sync_state()` 与
  `sm8250-gpucc ... Timed out. Forcing sync_state()`（`fw_devlink.sync_state=timeout`
  的预期结果）；其余为既有非致命警告。休眠时还可见
  `dwc3-qcom-legacy ... port-1 HS-PHY not in L2`（每次 suspend 一条，Nioctris
  文档亦记录，非致命）及偶发 `failed to announce new service` /
  `failed while handling packet from 7:-2`（既有 ADSP 服务日志），不影响恢复。

### 4.3 5 轮 s2idle

- 设备端后台脚本执行 5 轮 `rtcwake -m mem -s 5`：`success=5 fail=0`，
  `rtcwake rc=0`。
- 每轮恢复后：
  - `qcom-pcie ... PCIe Gen.2 x1 link up`，MHI power on，ath11k 重新加载
    `fw_version 0x10121492`；WiFi `wlp1s0` 自动重新认证/关联（5 轮均重连）；
  - 显示 `connected`、`dpms=On`；LCD bias `state=enabled`；亮度被桌面会话
    调到 628（测试结束已恢复 1234）；
  - 48 kHz 采集与 48 kHz 播放 rc=0；
  - `hci0` UP RUNNING；SLPI/CDSP/ADSP remoteproc 均 `running`；
    `hexagonrpcd` 与 `iio-sensor-proxy` 存活；`systemctl --failed` 0 项；
  - 新增日志中无 `WARNING`/`Call trace`/`BUG`/`Oops`/`DRM_ERROR`/`NVT timeout`/
    `error in ftb`/`error in etb`/`Watchdog`/`panic`。
- 休眠前读取 PCIe `power/control=auto`；恢复后 WiFi 芯片固件每次重新加载，说明
  PCIe/ath11k 确实经历下电再上电（D3cold 生效）。

### 4.4 视频/GPU 补充验证

- `vulkaninfo --summary`：`Turnip Adreno (TM) 650`，Mesa 26.2.4。
- `vainfo`：`Iris V4L2 stateful VA-API backend`，H.264/HEVC/VP9 解码与
  H.264/HEVC 编码 profile 枚举正常。
- 用本机 FFmpeg 生成 48 帧 640×368 H.264 测试片：
  - `ffmpeg -hwaccel vaapi ... -vf hwdownload,format=nv12`：48 帧解码、
    `0 decode errors`，`VAAPI driver: Iris V4L2 stateful VA-API backend`；
  - GStreamer `v4l2h264dec` 直解：rc=0；
  - 该时段 `iris/venus/ftb/etb/smmu/iommu` 无新错误。
- 说明：`vkcube` 未能在当前 GDM greeter 会话中找到可用的 Wayland socket，
  未做 GPU 窗口负载测试；Vulkan/Turnip 设备枚举与显示/视频路径已确认。

### 4.5 正式 r13 镜像验证

- 正式镜像：`artifacts/boot/boot-y700-7.3.11-r13.img`，32,776,192 B，
  SHA256 `7b3bc7f756c463eae5ede4cd979846ddd953e1e273b2e85262efb08f67b91563`；Image gz SHA256 `79d2565fc9caeba89c79a3411191311bbb5a8d873481014dead6d3322e4c5562`；
  DTB SHA256 `ec644a778e8af37fb393e93566889dc3311b6bb038af674dc79d5e0fe9686323`。
- 正式内核：`7.3.11-y700-r13 #1`；已仅刷 `boot_a` 并回读校验。
- 正式镜像实机验证结果：正式内核 `7.3.11-y700-r13 #1` 已启动；`boot_a` SHA256 与正式镜像一致；`systemctl --failed` 0 项；RTC 注册与时间正确；DSI connected / DPMS On；LCD bias regulator enabled；48 kHz S16_LE 采集、96 kHz S32_LE 采集与 48 kHz 播放均 rc=0；Vulkan Turnip 与 Iris VA-API 正常；5 轮 `rtcwake -m mem -s 5` 全部成功（正式镜像累计 10 轮 `success=10 fail=0`）；每轮 PCIe 重新上电、ath11k 固件重载并自动重连 WiFi；蓝牙、SLPI/CDSP/ADSP、hexagonrpcd、iio-sensor-proxy 保持正常；无新增真实 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout；测试后亮度已恢复 1234、DPMS On。

## 5. 结论与剩余问题

1. 本轮社区调研确认：Y700 的主要近期增量集中在 **s2idle 功耗（PCIe D3cold、
   LCD bias、UFS lane clock、CPU-DDR 投票）**、**GPU DDR 带宽投票**、**Type-C/PD
   唤醒与 CC 去抖**、**RTC 持久化**、**音频 codec/PDR/FastRPC 生命周期**和
   **Iris drain**。这些低风险、可验证项已吸收到 r13。
2. 本机测试表明：5 轮 s2idle 稳定，PCIe/WiFi 每轮成功下电再上电并自动重连；
   LCD bias 恢复；显示、音频、蓝牙、传感器、RTC 均正常；未引入新的内核错误。
3. 仍未解决/未测量的项：
   - SoC 级深睡（AOSD/CXSD/DDR）仍未达到；Nioctris 在 2026-10 的调查中
     即使 APSS 侧投票干净，`qcom_stats` 计数仍为 0，剩余约 25 mA 来自 APSS
     之外的子系统/固件/ABL 状态；本机正式内核关闭 DEBUG_FS，未复测该计数器。
   - 本轮未在电池上测量 s2idle 平均电流；D3cold/LCD bias 的收益来自机制验证
     （固件重载、regulator 状态）与 Nioctris 的对照数据，不把未测电流写成实测值。
   - 未吸收的 0049/0050/0052/0057/0058/0060/0067/0068/0106 等保留为后续候选，
     需在单独分支逐项适配和验证。
   - 既有非致命告警（DSI phy not ready、SoundWire port mismatch、fastrpc DMA
     range、rx_macro reg_defaults、MultiMedia1 no backend DAIs 等）未改变。
4. 维护策略：**只维护本地自用补丁，不发送上游邮件**；`patches/` 已按有效系列
   重整（106 个有效补丁，9 个历史归档），`patches/HISTORY.md` 保留旧审计记录。
