# ShioUmiusi/TB-9707F_Mainline 全补丁深审与 r14 CPU 编译优化

本文件记录 2027-01-01 对 ShioUmiusi/TB-9707F_Mainline（HEAD `d3ce776`，2026-12-28）
全部 70 个补丁（`0001`–`0003`、`0005`–`0071`）的逐项复核、源码级问题分析、
r14 吸收结果，以及 CPU 指令集编译参数实验。**只做本地维护，未发送任何上游邮件。**

## 1. 复核方法

1. 从 Shio 仓库下载全部补丁，按 `git patch-id --stable` 与本地 r13/r14 树中的提交做
   等价映射。
2. 对 patch-id 不匹配的补丁，逐个 hunk 对照最终源码，而不是只看 Subject/commit message。
3. 重点检查 0001–0048 中本地版本与 Shio 2026-12-25 重写版本的差异，以及
   0049–0071 中尚未吸收的音频、SoundWire、FastRPC、相机、Iris 和 DTS 配置。
4. 所有吸收项都在 r14 测试镜像上做构建、实机启动、音频、相机、视频编码/解码、
   GPU、Wi-Fi/BT、sensor 与 5 轮 s2idle 验证。

## 2. 全量补丁结论

### 2.1 已在本地树中（原样或等价）

- 基础设备树/显示/触摸/USB/音频/相机基础补丁 `0001`–`0048` 的绝大多数已按原样或
  本地改进版本存在；patch-id 完全匹配的项不再重复。
- 已确认在树/等价的关键项：
  - `0003` 板级 DTB 构建（本地 `Makefile` 已有 dtb 行，构建脚本统一传 `-@`）；
  - `0014` MDSS core reset（本地 commit `110653a4ff40`）；
  - `0020` nb7vpq904m NULL pointer（本地 `827aad667c05`，最终树只有一处
    `i2c_set_clientdata`）；
  - `0027` q6afe vote response（7.3.11 上游已有）；
  - `0030` q6adm endpoint_id_2（本地 `065139796a31`）；
  - `0043` q6dsp-lpass-clocks drvdata（本地 `f9e3aa0d156b` + `17be6a1a364f`）；
  - `0051` PDR synchronous INDACK（r13 已吸收）；
  - `0053`/`0054`/`0055`/`0056`/`0061`/`0063`/`0066`/`0069`/`0070`
    （r13 已吸收或本地等价）；
  - `0064`/`0065` A6xx secondary rail / stale boot BW（基线
    `d79d88f793a2` 已包含，源码与 Shio 一致）。
- 本地有意保留不同实现的项：`0019`（不用 qcom_smbx，改用本地
  `qcom_pm8150b_charger` stock policy/AICL 修复）、`0028`（本地仅 bonded C-PHY
  跳过 slave timing，Shio 无条件跳过 D-PHY 不采用）。

### 2.2 r14 新吸收（0120–0130）

| 新 patch | 来源 | 内容与理由 |
|---|---|---|
| `0120` | Shio 0057 | camcc-sm8250 去掉 `cam_cc_gdsc_clk` 的 `CLK_IS_CRITICAL` 注册，probe 直接置位 `0xc16c` 并加入 runtime PM；避免 CCF 长期持有父 XO vote。前后摄快照已验证。 |
| `0121` | Shio DTS + 本地 0110 前提 | 给 `gpu_opp_table` 7 个 OPP 加 `opp-peak-kBps`，并给 `&gpu` 加 `gem_noc/mc_virt` `gfx-mem` interconnects。**此前本地 0110 A650 BCM 列表因缺这两个 DTS 前提实际不生效**（`nr_gpu_bws==1`，`a6xx_gmu_scales_bw()` 为 false）。两者必须成对加入；未加入 ACD 的 `qcom,qmp`/`qcom,opp-acd-level` 实验。 |
| `0122` | Shio 0067/0068 + Nioctris 0105 | 修复 Gen1 Iris 编码器：`iris_set_profile_level_gen1()` 4 字节堆越界写（payload 4 字节但 handler 写 8 字节）；V4L2 profile/level 到 HFI Gen1 值转换；编码器 timestamp ns↔us；HEVC 可见 crop；header/prepend、FORCE_KEY_FRAME 回滚和 Gen1 I/P/B QP。保留本地更强的 decoder（DRC/P010/VA-API/LAST drain）。实测修复 H.264 720p/1080p、HEVC 720p/1080p 编码；H.264 输入必须保留本地固件要求的对齐尺寸，不能使用可见 1080 crop。 |
| `0123` | Shio 0060 | `cs35l45_component_remove()` 在 `wm_adsp2_component_remove()` 前清 `dsp.preloaded`，避免 DAPM 已下电后残留 preload 状态。 |
| `0124` | Shio 0052 低风险 hunk | SoundWire IRQ 保留 DT trigger type（本地 `swr1` 为 level-high），检查 probe/IRQ handler 的 `clk_prepare_enable()`，wake_irq 失败走 `err_clk`；保留本地 runtime-PM IRQ disable/enable 配对。 |
| `0125` | Shio 0050/0044 最小 hunk | 修复 `__q6core_is_adsp_ready()` 超时被当成“不支持命令→ready”的假阳性；q6afe VOTE 等待专用响应、DEVOTE basic rsp、在 AFE 锁内捕获 vote handle，并检查 payload 长度；q6afe probe 提前检查 ADSP ready。 |
| `0126` | Shio 0050 最小 hunk | `q6asm-dai` prepare 格式块/`q6asm_read()` 失败时关闭 routing/stream 并 unmap，避免后续 prepare 永久 `Buffer already allocated`。 |
| `0127` | Shio 0045 | `q6afe-dai` shutdown 先停 AFE port，再释放 IBIT，最后 unvote；port_stop 失败保留状态/vote。 |
| `0128` | Shio 0042 子集 | `sm8250` 对双 CS35L45 codec DAI 都设置 `set_tdm_slot`/`set_fmt` 并检查错误；jack 在 exit/card remove 清理。保留本地 44.1–48 kHz 播放上限，不吸收 Shio 0042 的 rate-open 语义。 |
| `0129` | Shio 0059/0071 最小 hunk | `fastrpc_buf` 保存原始 `dma_handle` 并在分配时 `get_device()`、释放时 `put_device()`，attach/mmap/free 不再依赖可能已释放的 `buf->fl->cctx`，避免 rpmsg remove/of_platform_depopulate 后 kworker free 的 UAF。 |
| `0130` | Shio 0071 最小 hunk | `qcom_pas_stop()` shutdown 失败立即返回，不在 `rproc_stop()` 保留设备时继续通知 AOSS offline 或拆 carveout 映射。 |

### 2.3 未吸收项与确定理由

- **0049 整体（CS35L45 Halo DSP）**：6933 行替换本地 upstream `wm_adsp2` 驱动为
  Cirrus vendor Halo 架构；硬依赖 `cirrus/tb9707f-speakers.bin` 与 6 个
  `spk{1,2}_fast_switch_*.txt`，本地 rootfs 当前没有这些校准/场景文件；
  DT 也缺 `cirrus,dsp-part-name`/fast-switch/BPE 等属性。缺少 calibration 时
  `cs35l45_factory_data()` 失败会拒绝 RESUME，且会丢掉本地已有的 boot remap/SYNC、
  `firmware-uid`、`allow-hibernate` 和 0086 的 48k 保护策略，安全/回归风险高。
  因此只吸收独立的 0060 preload clear；Halo DSP 整体留待独立分支并完成原厂
  calibration/UCM/声学验证后再评估。
- **0059 整体（FastRPC PD lifecycle/static PD）**：freezable hunk 已由 r13 0117
  吸收；本地已有 `bbc173d0ed8f` signal-interrupted context 修复、
  `496fd670f0a8` lock-free put_work 等，与 0059 旧基线 IDR/invoke_lock/dead 重构冲突。
  只吸收与本地兼容的 buffer/device 生命周期修复（0129）。
- **0071 整体（FastRPC fixed ADSP heap）**：依赖 0059 的 fixed-heap 大重构，跨
  fastrpc/remoteproc/qcom_common/qcom_q6v5_pas/header/DTS/Kconfig，属于
  next-20261215 WIP；本地 `sm8250.dtsi` 已是 `no-map`。只吸收独立的
  `qcom_pas_stop` 失败 early return（0130）。
- **0050 整体（APR/Q6/LPASS lifecycle 2811 行）**：涉及 APR service dispatch、
  clock_ops/pm_clk、q6core completion/stopping、q6asm client lifecycle、ADM/routing
  等大重构；本地音频/休眠已通过，盲改核心状态机风险过高。吸收最小真实缺陷修复
  （0125/0126），其余待独立 ADSP SSR 压测分支。
- **0052 整体（SoundWire SSR notifier/adsp_down/init 错误传播）**：与本地
  runtime-PM `disable_irq`/`enable_irq` 深度配对冲突；resume 在 codec 未 attach
  时返回错误对 s2idle/冷启动敏感。只吸收 IRQ trigger/clk 错误检查（0124）。
- **0058/0062 相机**：本地 `y700-camera` 已支持前后摄、后摄 4208×3120 4-lane、
  GT9768/VAF/AF、runtime PM 和 selection；Shio 标准驱动后摄仅 2-lane 2104×1560、
  含 BRINGUP-ONLY chip ID 失败绕过、后摄电源顺序与本地审计不一致、supply/clock
  pinctrl 名不兼容。0058 整体拒绝；0062 仅是 GT97xx 的 Kconfig 依赖，本地无该驱动，
  单独无意义。
- **0067 decoder/P010/drain/display-delay hunk**：本地 0055/0115 已有且更强
  （DRC、P010/TP10、display-delay、capture pool 64、error LAST/drain 完成），
  不重复吸收；只吸收本地缺失的编码器部分。
- **0042 的 rate-open/移除 48k fixup**：本地 0086 为 CS35L45 protection DSP 保留
  44.1–48 kHz 播放上限，不吸收。
- **0049/0058 的可选小项**（fwnode rotation/orientation、S5K4H7 ID 校验、
  camera pinctrl idle）：记录为后续可选增强，不影响当前功能。

## 3. CPU 指令集编译参数实验

当前 r13/r14 内核使用 Clang 23.1.8、`CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y`（O2）+
ThinLTO；默认 ARM64 目标为通用 ARMv8-A。设备 CPU0（Kryo 585 Silver / Cortex-A55）
与 CPU7（Kryo 585 Gold / Cortex-A77）的 `/proc/cpuinfo` 均报告：
`fp asimd evtstrm aes pmull sha1 sha2 crc32 atomics fphp asimdhp cpuid asimdrdm
lrcpc dcpop asimddp`，即两簇都支持 FP16、dotprod、LSE atomics、RCpc 和 crypto。

### 3.1 变体与基准（3 次中位数，performance governor）

| 变体 | 编译参数 | boot 大小 | CPU7 getpid | CPU7 open+close | CPU7 sched_yield | CPU7 mmap | CPU0 pipe | 结论 |
|---|---|---:|---:|---:|---:|---:|---:|---|
| r13 基线 | O2，默认 armv8-a | 32,776,192 B | 130.9 ns | 708.3 ns | 236.0 ns | 1711 ns | 616 MB/s | 基线 |
| ISA1 | O2 + armv8.2-a+fp16+dotprod+lse+rcpc + **-mtune=cortex-a77** + -mno-outline-atomics | 32,542,720 B | **173.6 ns** | **803.7 ns** | **276.3 ns** | 1645.7 ns | 737.8 MB/s | CPU7 syscall 明显回退，拒绝 |
| ISA2 | O2 + armv8.2-a+fp16+dotprod+lse+rcpc + -mno-outline-atomics（无 mtune） | 32,776,192 B | 131.5 ns | 709.0 ns | 235.8 ns | 1701 ns | 737.7 MB/s | 持平/略优，采用 |

- ISA1 镜像虽然小约 235 KB，但 CPU7 `getpid` 慢约 32%、`open+close` 慢约 10%、
  `sched_yield` 慢约 17%，因此确认回退来自 `-mtune=cortex-a77` 调度模型，而不是
  `lse/dotprod/fp16/rcpc` 本身。
- ISA2 去掉 `-mtune` 后 CPU7 getpid/clock/sched_yield 与基线持平，mmap 快约 8%、
  open/close 快约 3%，CPU0 pipe 快约 20%、open/close 快约 5%，无可见回退。
- 未采用 `-mcpu=cortex-a77`：其额外 `ssbs`/`ras` 等特性未被 `/proc/cpuinfo` 证明
  两簇均支持，且 `-mtune=cortex-a77` 已显示调度回退；`-mno-outline-atomics` 避免
  kernel 依赖 libgcc/compiler-rt outline helper。
- 未采用 `-O3`：用户要求优先保留 O2；`CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y` 保持。
- 说明：这些是内核 syscall/pipe/mmap 微基准，不是电池电流或整机跑分；未测长时
  高负载温度/功耗。

## 4. r14 实机验证摘要

- r14 测试镜像：`artifacts/boot/test-r14-20270101.img`，SHA256
  `b510bd7f7974abd6a22e5843fcd322a3643b06f86d52a036ec5a67b6e517ce6b`（测试内核
  `7.3.11-y700-r14 #3`）。
- 启动：`systemctl --failed` 0；DSI connected / DPMS On；LCD bias enabled；
  RTC/时钟正确；WiFi/BT 正常；UFS/GPU devfreq 正常。
- GPU：DTB 中 `gpu-opp-table/opp-670000000/opp-peak-kBps = 0xa3140c`，`&gpu`
  `gfx-mem` interconnects 存在；GMU firmware 加载，dmesg 无 OPP/BCM/GMU 错误。
- 音频：48 kHz S16_LE 采集、96 kHz S32_LE 采集、44.1/48 kHz 播放均 rc=0；
  连续 5 次 48 kHz 播放均 rc=0；休眠后采集/播放 rc=0。
- 视频：VA-API H.264 640×368 48 帧解码 0 错误；H.264 720p、H.264 1080p、
  HEVC 720p 编码均 rc=0（r13 基线这些编码均失败）；HEVC 1080p 编码 rc=0。
  已知限制：VA-API H.264 显式 `-level 4.0` 被用户态 `iris-vaapi` 拒绝，默认 level
  可正常编码。
- 相机：`y700-cam snapshot --camera rear/front` 均 rc=0，后摄 4208×3120、前摄
  3264×2448 成功；camcc runtime PM 改动未破坏相机。
- 5 轮 `rtcwake -m mem -s 5`：`success=5 fail=0`；每轮 PCIe 重上电、ath11k 重载、
  WiFi 自动重连；显示/蓝牙/传感器/音频恢复；无新增真实 WARNING/BUG/Oops/DRM_ERROR/
  NVT timeout。
- 正式 r14 镜像：`artifacts/boot/boot-y700-7.3.11-r14.img`，SHA256
  `62b1c877819c707f4fcf5d01b729450f7e2cd28519abb55cd07f70bfff711ab4`；Image gz SHA256 `71bce67c44073e1921562899d90c1e5d68f2aa4cfecdac89a3a025f76b2b0849`；DTB SHA256 `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`；
  实机验证结果：`正式内核 `7.3.11-y700-r14 #1` 启动，`boot_a` 回读 SHA256 与正式镜像一致；`systemctl --failed` 0；DSI connected / DPMS On、brightness=1234、LCD bias enabled；48 kHz S16_LE 采集、96 kHz S32_LE 采集、44.1/48 kHz 播放均 rc=0；VA-API H.264 640×368 48 帧解码 0 错误；H.264 720p/1080p、HEVC 720p/1080p 编码均 rc=0（HEVC 1080p 另手动验证 rc=0）；`y700-cam snapshot` 前后摄均 rc=0；5 轮 `rtcwake -m mem -s 5` 全部成功（`success=5 fail=0`），每轮 PCIe 重新上电、ath11k 重载并自动重连 WiFi，显示/蓝牙/传感器/音频恢复；无新增真实 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout；测试后亮度 1234、DPMS On。`。

## 5. 剩余限制与后续

- 未在电池上测量 s2idle 平均电流；AOSD/CXSD/DDR 深睡仍未解决。
- 0049 Halo DSP、0050 完整 APR/Q6/LPASS、0052 SSR gate、0059/0071 完整 FastRPC
  fixed-heap、0058 标准相机栈均保留为后续独立分支；需要原厂 calibration/UCM、
  ADSP SSR 20–50 轮压测或相机硬件验证。
- H.264 1080p 的 VA-API 显式 level 4.0 仍受用户态 `qcom-va-driver` 限制；默认 level
  已可编码。
- 既有非致命日志：DSI phy not ready、SoundWire port mismatch、fastrpc DMA range、
  rx_macro reg_defaults、MultiMedia1 no backend DAIs、`Forcing sync_state()`、
  `dwc3 ... HS-PHY not in L2` 等。

## 6. r15 后续（2027-01-01）

r15 在 r14 基础上进一步完成 dmesg/journal 彻底审计与启动优化：修复 DSI deferred probe、
FastRPC DMA mask 顺序、rx_macro reg_defaults 排序三个告警源；`NR_CPUS=8`、关闭
`KALLSYMS_ALL`、启用 `LANDLOCK`；关闭 CS35L45 启动 DSP 预加载；清理 FUSE/sysctl/cron/
SCSI/蓝牙目录 journal 告警。测试最好启动 `4.471 s`（正式首次 `6.409 s`），Slab 约 `104 MB`。r14 的 Shio 深审结论与
ARMv8.2 ISA 选择不变。详见 [dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md)。
