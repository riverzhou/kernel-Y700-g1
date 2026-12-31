# 历史补丁清单与审计（Y700 r12 及更早，Linux 7.3.11）

> 本文是 r13 重整前的历史 README，保留旧版 r12/r11/r10 审计与实验记录。
> 当前有效补丁清单、r13 重整结果与统计请见 [README.md](README.md)。

> **8 KiB 截断事故（2026-12-28）**：r9 刷新时 0013/0015/0016/0018/0057 被 Windows
> 8 KiB 管道截断；已用 WSL 直接重定向重导出并校验。以后任何 patch 导出都必须 WSL 内
> 直接写文件，禁止经 Windows 管道/命令替换；写后必须 `wc -c`、`cmp`、`git apply --check`。
> 详见 [docs/status.md](../docs/status.md) 和 [AGENTS.md](../AGENTS.md) 顶部红线。

当前正式版本：**Y700 Final r12**，内核 `7.3.11-y700-r12 #1`。
最终源码基线：`y700-7.3.11-r11`，commit **`729af9bf0bc4`**（r12 无新增内核代码补丁；
沿用 r10 `f1ddfab94352` + 0094 PM8150B AICL 热插重启；r10 含 0055 双 DSI 命令广播并移除 YRB3 recovery）。
正式配置：**`kernel/config/y700-r12.config`（唯一正式配置）**。正式补丁：
`0093-drm-msm-dsi-support-dual-DSI-command-broadcast.patch`（ShioUmiusi 0055）+
`0094-power-supply-pm8150b-restart-AICL-after-PD-contract-updates.patch`；
`0091`/`0092` 为 r9 历史补丁，r10/r11 已不再应用 recovery。
Boot：`artifacts/boot/boot-y700-7.3.11-r12.img`，32,776,192 B，SHA256
`5a1b7737b4ea65bd3c2ec1aa3ac1f3611fac9f0a0a2e7fb1cbe23e21458b6e51`；Image gz SHA256 `cd1d8a2e7fc74775e6e3acf638c3e29a6aefae5875074f474da2942975145748`。
A 型由 0055 修复；r11 新增 0094，连续 15 次热插通过，正式 r11 上标准充电器实测
Charging +2.906 A、AICL/ICL 3 A。r12 无新增代码补丁；将 FUSE 内建并调整 PipeWire
min-quantum 修复 44.1 kHz 低延迟 xrun（配置/用户态）。

## 当前补丁总览（7.3.11 rebase）

- **r12 未新增或修改 patch**；本目录 90 个 `.patch` 与 r11 相同。
- 本目录共 **90 个 `.patch`**：40 个 River Zhou、25 个 ShioUmiusi、21 个 Jiekai He、
  4 个其他上游作者。上游原样 patch 保留原作者；本项目 patch 全部 River Zhou 且全部
  含 `Signed-off-by`。
- **已从 7.3.11 提交重新导出 82 个 patch 文件**（其中 0075 被上游吸收、重放时跳过，
  保留为历史文件）。0019/0027 仍未应用；0072–0074 是历史失败实验；0075 已在
  Linux 7.3.11 上游，不再应用。上游编号 patch 0001–0048 仍保留原始来源。
- 我方 Y700 编号 patch `0049–0094`（有缺号）：r11 最终树包含 0090/h2、0064/rails_kept、
  0063/charger guard、0093（Shio 0055）和 0094（AICL 热插重启）；`0091`/`0092`
  是 r9 历史，`0070–0074` 是失败/未部署实验，仅作历史。
- **0028 是干净 v4 `07d02227d`**（7.3.11 重放，最终树一致）；不是早期 v1
  `4e895c4f6`，也不是带 T5 诊断打印的 `25b6e178b`。上游目前没有查到 v5。
- 0091 已加固：正式 header、Kconfig `depends on SPI && DRM_MSM_KMS`、
  READ_ONCE/WRITE_ONCE、DRM unregister 清理、touch remove `cancel_work_sync`、
  atomic active、拒绝嵌套 suspend。
- 0092 修复：删除最终树两个重复 `set_drvdata` 调用（nb7vpq904m 的
  `i2c_set_clientdata`、q6dsp-lpass-clocks 的 `dev_set_drvdata`）；6 个 Y700 源文件
  mode 100755→100644。
- **注意**：下方 7.3.10/r8 历史表中的 commit hash 是历史记录；当前 7.3.11 patch
  文件已重新导出（`From` hash 以文件为准）。7.3.11 重放只丢弃了已上游的 0075；
  其余 103 个提交保持原语义。
- 全量审计详见 [docs/patch-config-audit.md](../docs/patch-config-audit.md)。

## 历史状态汇总（7.3.10 / r8 及更早；保留追溯）
## 状态汇总

- `patches/0001`–`0048`：ShioUmiusi 原始 patch（保留原始编号与文件，便于追溯）。
  - 已应用：0001–0018、0020–0026、0028–0048（46 个）；
  - **0019 未应用**：`qcom_smbx` SMB5 充电写路径，出于硬件安全（充电/电压参数未逐项
    核对）跳过；**0027 不应用**：v7.3.10 上游已含等价修复；
  - **0004 部分被取代**：其“内嵌 DTB 交换”方案由我们的 0049 删除，改为 ABL-DTB；
    0004 其余效果保留在源码树历史中。
- `patches/0049`–`0064`：我们自己的 **16 个** patch（`git format-patch` 生成，含
  commit message），对应当前 WSL 分支顶部 16 个提交。主题分组：
  - 0049–0051：ABL-DTB/启动告警清理、CS35L45 修正、WiFi/BT/音频/DisplayPort DTS；
  - 0052–0054：bq27xxx charge voltage、Y700 PM8150B stock charger、PD sink PDOs；
  - 0055–0056：IRIS 硬解/VA-API、SLPI/CDSP/Venus DTS；
  - 0057–0061：前后摄传感器、CAMSS/CCI DTS、GT9768 VCM、VAF supply、libcamera 所需
    hblank/vblank + selection；
  - 0062–0064：`GAUGE_VOLTAGE` sysfs 属性、suspend 时 charger policy I2C guard、
    **s2idle 面板电源轨保留修复**（不改任何电压/电流值/时序）。
- 本目录共 **64 个 `.patch` = 48 个 Shio 编号 patch + 16 个我们的 patch**；另有 README 与
  `userspace/`。没有未审计文件。

### 2026-12-24 r6 全量审计（仅针对我们的 16 个补丁）

- WSL `git log` 共 **63 条** = 上游 v7.3.10 基线 1 + 46 个 Shio 已应用提交 + 16 个
  我们的提交（0049–0064）；`ea5adf2e9e93..HEAD` 共 62 个提交。0019、0027 未应用。
- 逐个解析 16 个 patch 文件中的 `From <sha>`：**16/16 hash 存在于 WSL 仓库，顺序
  严格为 0049→0064，`git patch-id --stable` 与对应 commit 的 `git show` 完全一致
  （16/16）**。改动文件数（0049→0064）依次为 15, 3, 1, 3, 1, 1, 7, 1, 4, 1, 1, 1, 1, 1, 1, 1
  （合计 43 次文件修改；审计输出在本机 `work/camera/patch_audit_r6.txt`，不入库）。
- **独立重放**：以 0049 的父提交 `87a48caa333d` 为基点，在临时 `git worktree` 中按
  0049→0064 顺序 `git am` 16 个导出的 patch，产生 16 个提交；结果树的全部文件内容
  与 WSL HEAD `a9c46c568` 相同，唯一差异是
  `arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.dts` 的 CRLF 行尾（WSL HEAD 为
  CRLF，导出/重放为 LF；`git diff --ignore-space-at-eol` 为空，非内容差异）。
- 总文件数：**64 个 `.patch` = 48 个 Shio 编号 patch + 16 个我们的 patch**；另有
  `userspace/` 的 2 个用户态补丁（0003/0005）与 README，无未审计文件。
- 历史 Shio 审计备注（保留）：0025 的提交 Subject 为
  `usb: dwc3: disable for USB_ROLE_NONE`（文件 Subject 带 `[RFC/PATCH 1/2]`，
  对应提交 `33945948b`）；用户态 0003/0005 曾在 Shio 0001/0002 上做过顺序
  `patch --dry-run` 验证。0057–0061 的用户态配套源码在 `rootfs/camera/`
  （不增加内核补丁编号）。
- 依赖/主题说明：0053 的充电策略是唯一涉及充电参数写入的提交，最终回归后仍保持
  Charging；AICL 滞留排障见 docs/charging.md §11，未新增写参数补丁。0063 只加
  suspend guard；0064 只保留首次成功 init 的电源轨并跳过 resume 的 regulator_enable，
  没有修改电压/电流/寄存器值或 vendor 时序；**r4 的禁 LAB/IBB 方案已撤回，不能再试**。
- `patches/userspace/` 另存用户态补丁（不属于内核补丁计数）：
  - `0003-iio-sensor-proxy-broadcast-presence.patch`：iio-sensor-proxy 3.9 向所有
    客户端广播初始/热插拔 `Has*` 属性，修复 Mutter 的 claim 死锁；构建必须
    `-Dssc-support=enabled`。
  - 旧的 `0004-iio-sensor-proxy-proper-90deg-matrix.patch` 已删除；最终原生方案保留
    Shio 0002 的 180° fallback 矩阵和 DTS `rotation = <90>`。
  - `0005-iio-sensor-proxy-broadcast-orientation.patch`：把 orientation/tilt 属性变化
    也广播给未 claim 的客户端；与 Shio 180° 矩阵 + DTS rotation=90 一起使用。

## 我们的 patch（0049–0064）

| Patch | Subject | 提交 | 状态/说明 |
|---|---|---|---|
| `0049` | arm64: y700: boot from the ABL-provided DTB and clean up boot warnings | `b8f9d98c2` | 删除内嵌 DTB（ABL 在 boot.img DTB 段传主线 DTB）；清理 clk/PSCI/GPU/ktz8866/UFS/bq27xxx/NT36523 告警；保留 panel `rotation=<90>`（原生自动旋转所需） |
| `0050` | ASoC: cs35l45: fix boot remap, SYNC and hibernate handling | `aaef679bf` | flush 下载 work、core soft reset + PM_REMAP、SYNC 开关、`cirrus,firmware-uid`（spk1/spk2）、hibernate gating |
| `0051` | arm64: dts: qcom: y700: enable WiFi, Bluetooth, audio and DisplayPort | `2a179db99` | QCA6390 WiFi/BT、ADSP/Q6 音频（WCD9385 + 双 CS35L45）、USB-C DP 4-lane/HBR3；实机 4K60 |
| `0052` | power: supply: bq27xxx: expose the gauge charge voltage | `15c11e576` | 新增 `BQ27XXX_REG_CHGVOLT`(0x30)、`cache.charge_voltage`、`POWER_SUPPLY_PROP_GAUGE_VOLTAGE`；给 EXFG 维护步进用 |
| `0053` | power: supply: pm8150b: add the Y700 charger driver with the stock charging policy | `592e85b2e` | 合并了原先 0051–0058 的充电驱动改动（见下） |
| `0054` | arm64: dts: qcom: y700: advertise the stock PD sink PDOs | `da6fa913f` | DTS sink-pdos 用 stock 5V/3A + 9V/3A + 12V/2.25A |
| `0055` | media: iris: fix SM8250 HFI Gen1 decode EOS and add VA-API support | `7a4a8885f` | 0055 为解码 EOS/drain 修复（H.264/HEVC NULL EOS 地址、分离 drain marker、LAST 后的重复空完成包）、DISPLAY_DELAY 控制/HFI output-order/64 capture pool、10-bit（HEVC Main10/VP9 profile 2）P010 支持 |
| `0056` | arm64: dts: qcom: y700: enable SLPI, CDSP and Venus | `0934a0ed2` | SLPI 传感器、CDSP、Venus/IRIS 固件和节点；与 initramfs 中 slpi/cdsp/venus 固件配套 |
| `0057` | media: i2c: add Y700 S5K4H7 and OV13B10 sensor driver | `a3a909f7d` | 新 `VIDEO_Y700_CAMERA` 驱动，使用本机 vendor sensor module 的原厂 init/mode 寄存器；两摄 24 MHz MCLK；前摄曝光/增益控制、后摄曝光/增益控制；control 值在 start_streaming/s_ctrl 写入 |
| `0058` | arm64: dts: qcom: y700: enable front and rear cameras | `ea094649a` | CAMSS/CAMCC/CCI0/CCI1、3 路共享固定电源、前摄 `cci0_i2c1`（0x10, csiphy3, MCLK1, reset 109）、后摄 `cci1_i2c1`（0x36, csiphy1, MCLK3, reset 92） |
| `0059` | media: i2c: y700-camera: add GT9768 VCM power and focus control | `03ca85ed0` | 后摄 OV13 start_streaming 时在同 CCI 上对 7-bit 0x0c 做 GT9768 init（本机 vendor `actuatorDriver` 表）并写 DAC 0x03/0x04；`V4L2_CID_FOCUS_ABSOLUTE` 0..1023，默认 512；VAF 使能/禁用按 stock OV13 序列 |
| `0060` | arm64: dts: qcom: y700: add rear camera VAF supply | `7eb9629e6` | `camera_rear` 加 `vaf-supply = <&vreg_l7c_2p85>`（DTBO 2.856–3.104V；实测启动 3.008V） |
| `0061` | media: i2c: y700-camera: add hblank/vblank controls and selection rectangles | `ecf2f366c` | libcamera CameraSensor 要求 V4L2_CID_HBLANK/VBLANK 和 pad0 get_selection（CROP等）；前摄 HBLANK424/VBLANK82（HTS3688/VTS2530），后摄 HBLANK197/VBLANK76（由 pixel clock/fps/VTS 推导） |
| `0062` | power: supply: add the missing GAUGE_VOLTAGE sysfs attribute | `0bfcc8236` | `power_supply_sysfs.c` 的 `power_supply_attrs[]` 加上 `POWER_SUPPLY_ATTR(GAUGE_VOLTAGE)`；修复启动告警 `Property 76 skipped because it is missing from power_supply_attrs`，并让 `gauge_voltage` 出现在 sysfs；不改充电参数/逻辑。 |
| `0063` | power: supply: pm8150b: skip charger policy I/O while suspended | `d9d63e1a2` | `smb5_policy_work` 在 `pm_suspend_target_state != PM_SUSPEND_ON` 时重新延迟并 return，跳过 suspend 中 bq27xxx/I2C 访问，避免 `i2c i2c-15: Transfer while suspended` WARN/taint512；不改任何充电参数 |
| `0064` | drm: panel-novatek-nt36523: keep initialized power rails across unprepare | `a9c46c568` | 首次 prepare 正常按原 vendor 顺序启用 vddio/vdd/lab/ibb（不改电压/电流数值）；成功后 `rails_kept=true`；unprepare 不再 disable 四轨，resume prepare 跳过 regulator_enable 仅 reset/init；修 s2idle resume 的 IBB enable timeout → 黑屏。禁止改回 unprepare 关电或禁 LAB/IBB |

### 0053 覆盖的充电策略（原 0051–0058 已合并，旧文件删除）

- 默认只读（`init_hw=0`、`set_float_voltage=0`）；cmdline `qcom_pm8150b_charger.init_hw=1
  qcom_pm8150b_charger.stock_policy=1` 才启用写路径与策略。
- SMB5 状态枚举/解码修正；policy 独占 ICL（3.0 A，读回不一致就重写）。
- 电池过压只在 VBAT ≥ FV + 40 mV 时报（vendor 规则）。
- stock DTBO JEITA：FCC 1.92 / 5.8 / 1.92 A（30 W profile）、FV 4.48 V（>45 °C 4.20 V）、
  step-charging ≥4.25 V 限 6.4 A、`<0/>50 °C` 停充；HVDCP/APSD 位清掉只留 BC1.2。
- PD：`USBIN_ADAPTER_ALLOW` 按协商电压（9 V 0x02 / 12 V 0x04）；HC ICL 模式
  （`ICL_OVERRIDE_AFTER_APSD=1`）；BC1.2 SDP/CDP/DCP ICL 0.5/1.5/3.0 A。
- ADC ITERM（−1200/−1700 mA，冷带/其它）、VBAT auto-recharge、EXFG 维护步进
  （由 0052 的 gauge Charge Voltage 选 FV/recharge）、热态 recharge 跟 FV 走（FV−150）。
- 实测：PD 9V/3A、12V/2.25A（27 W）、5V 源、100% 终止（Full）、IEL 3.0 A、峰值 4.5 A / 37 °C。

## ShioUmiusi patch（0001–0048）

| `0001` | arm64: dts: qcom: sm8250: drop unit addresses from memory and soc | `7987f758d` | 已应用 |
| `0002` | arm64: dts: qcom: pm8150l: add a label to the PMIC node | `9962f46a4` | 已应用 |
| `0003` | arm64: dts: qcom: build the Lenovo Y700 device tree | `97d6c0686` | 已应用 |
| `0004` | arm64: use a device tree linked into the image on the Lenovo Y700 | `4d87ee899` | 已应用；内嵌 DTB 交换部分被 de113e0fb 取代 |
| `0005` | drm/msm/dsi: phy 7nm: program the lane config for C-PHY and start the PLL | `8c53c2c50` | 已应用 |
| `0006` | clk: qcom: dispcc-sm8250: do not park the MDP clock source at init | `d303134fa` | 已应用 |
| `0007` | drm/msm/dsi: do not gate the command DMA on a TE signal nobody provides | `01b7ef478` | 已应用 |
| `0008` | drm/msm/dsi: trigger read commands on the link that issued them | `f0b863ab9` | 已应用 |
| `0009` | drm/msm/dsi: start video mode after the panel has been initialised | `cd0333a59` | 已应用 |
| `0010` | drm/msm/dsi: keep the video engine down across a controller reset | `be36b5309` | 已应用 |
| `0011` | drm/panel: novatek-nt36523: match the documented reset sequence | `747ad040d` | 已应用 |
| `0012` | drm/panel: novatek-nt36523: support the additional supply rails | `5aae1ed03` | 已应用 |
| `0013` | drm/panel: novatek-nt36523: add the Lenovo Legion Y700 panel | `04c176c77` | 已应用 |
| `0014` | drm/msm: restore the MDSS core reset on the Lenovo Y700 | `1a571dca6` | 已应用 |
| `0015` | tty: serial: add an early console for the Lenovo Y700 | `625d892b0` | 已应用 |
| `0016` | power: supply: add a PM8150B charger driver for the Lenovo Y700 | `02f5886f7` | 已应用 |
| `0017` | input: touchscreen: add the Novatek NT36523 SPI driver | `af2583765` | 已应用 |
| `0018` | input: misc: add the Awinic AW8697 haptic driver | `67f6620ab` | 已应用 |
| `0019` | power: supply: qcom_smbx: add SMB5 (PM8150B) support with a hardware-gated write path | `未应用` | 充电写路径安全原因跳过；模块配置亦未启用 |
| `0020` | usb: typec: mux: nb7vpq904m: fix NULL pointer on remove | `a782d4e2a` | 已应用 |
| `0021` | usb: typec: mux: nb7vpq904m: stop touching the chip during removal | `195b80350` | 已应用 |
| `0022` | usb: typec: mux: nb7vpq904m: probe without a described vcc supply | `c3c6a781b` | 已应用 |
| `0023` | dt-bindings: usb: onnn,nb7vpq904m: document equalisation properties | `d38537c02` | 已应用 |
| `0024` | usb: typec: mux: nb7vpq904m: allow board specific equalisation settings | `6891f0126` | 已应用 |
| `0025` | 0025-usb-dwc3-disable-for-usb-role-none | `33945948b` | 已应用 |
| `0026` | usb: typec: mux: nb7vpq904m: register a typec mux so mode changes reach the redriver | `96b492a2f` | 已应用 |
| `0027` | ASoC: qcom: qdsp6: q6afe: fix clk vote response type mismatch | `上游已包含` | v7.3.10 已含等价修复，不重复应用 |
| `0028` | drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI (v4, clean) | `809f5847d` | 已应用（替换早期 `4e895c4f6`；不是带 T5 的 `25b6e178b`；上游无 v5） |
| `0029` | ASoC: qcom: q6afe: widen cdc_dma_cfg.sample_rate to u32 | `89ea1565d` | 已应用 |
| `0030` | ASoC: qcom: q6adm: mark endpoint_id_2 unused in device open | `82455eaa4` | 已应用 |
| `0031` | input: touchscreen: nt36523: defer HW init to DRM panel_enabled | `d379f29d4` | 已应用 |
| `0032` | ASoC: qcom: q6routing: handle S24_3LE in routing_hw_params() | `06e60beb4` | 已应用 |
| `0033` | ASoC: qcom: common: set ignore_pmdown_time on DPCM frontends | `f41dd420c` | 已应用 |
| `0034` | ASoC: codecs: wcd-clsh-v2: track active states as bitmask and guard v3 transitions | `09cda0df8` | 已应用 |
| `0035` | ASoC: codecs: wcd938x: fix wrong RDAC HD2 register in HPHL DAC POST_PMD | `f22526f2d` | 已应用 |
| `0036` | media: iris: defer CAPTURE buffers in iris_vdec_qbuf() until streaming | `7b4b687d3` | 已应用 |
| `0037` | drm/msm/dsi/phy: 7nm: configure slave PHY clock dividers before PLL start | `83e63279a` | 已应用 |
| `0038` | drm/msm/dsi: configure C-PHY mode before enabling DSI controller | `9560488cb` | 已应用 |
| `0039` | drm/msm/dsi: toggle 7nm PHY resync FIFO before panel init | `e50ff6a54` | 已应用 |
| `0040` | soundwire: qcom: follow PCM sample width on RX and keep 1-bit PDM on TX | `706706e9b` | 已应用 |
| `0041` | ASoC: qcom: q6asm: send V3 PCM format block and support 24/32-bit containers | `9d5c28380` | 已应用 |
| `0042` | ASoC: qcom: SM8250 MI2S 32-bit slots, IBIT clock vote, jack DAIs, and CS35L45 slot width | `26a488443` | 已应用 |
| `0043` | ASoC: qcom: qdsp6: set drvdata before registering clocks in q6dsp_clock_dev_probe() | `1355b968f` | 已应用 |
| `0044` | ASoC: qcom: qdsp6: q6afe: handle LPASS vote/devote basic rsp and guard NULL drvdata | `97e4678ba` | 已应用 |
| `0045` | ASoC: qcom: qdsp6: q6afe-dai: vote LPASS MACRO and DCODEC while MI2S IBIT is active | `74eece842` | 已应用 |
| `0046` | usb: typec: nb7vpq904m: disable chip during system suspend | `d493fd575` | 已应用 |
| `0047` | usb: typec: qcom-pmic-typec: write TYPEC_MODE_CFG and hold CCOUT on set_cc | `a65bd019a` | 已应用 |
| `0048` | usb: typec: qcom-pmic-typec: fix Hard Reset frame type, SIG_TX completion, and RX restart | `87a48caa3` | 已应用 |

## 安全与配置边界

- 0019 仍未应用；禁止在未完成本机原厂电压/电流/PDO 审计前启用充电写路径。
- 当前配置（`kernel/config/y700-abl-lean.config`）中：`CONFIG_CHARGER_QCOM_PM8150B=y`、
  `CONFIG_CHARGER_QCOM_SMB2` 未设、`CONFIG_QCOM_SPMI_ADC5=y`、`CONFIG_UCLAMP_TASK=y` +
  `CONFIG_UCLAMP_TASK_GROUP=y`、`CONFIG_LTO_CLANG_THIN=y`、`CONFIG_INIT_STACK_NONE=y`、
  `CONFIG_LOCALVERSION="-y700"`、SQUASHFS XZ/LZ4/LZO/ZSTD + 多线程解压、
  `CONFIG_LOGO=n`，相机专项追加 `CONFIG_VIDEO_QCOM_CAMSS=y`、`SM_CAMCC_8250=y`、
  `I2C_QCOM_CCI=y`、`VIDEO_Y700_CAMERA=y`、`VIDEOBUF2_DMA_SG=y`、`V4L2_FWNODE=y`、
  `V4L2_ASYNC=y`；以及电源键/RTC（`POWER_RESET_QCOM_PON=y`、`RTC_DRV_PM8XXX=y`、
  `INPUT_PM8941_PWRKEY=y`）等。详见 `docs/status.md`。
- 全部 stock 充电数值见 [docs/charging.md](../docs/charging.md)。

## 复现

1. WSL 源码树 `git log --oneline` 顶部应为 `a9c46c568`（0064）、`d9d63e1a2`（0063）、`0bfcc8236`（0062）、`ecf2f366c`（0061）、`7eb9629e6`（0060）、`03ca85ed0`（0059）、`ea094649a`（0058），
   其下 `0934a0ed2`（0056）→ … → Shio 的 46 个提交 → v7.3.10；
2. 复制 `kernel/config/y700-abl-lean.config` 为 `build-next/.config`，`make olddefconfig`；
3. 构建：`bash work/build_final.sh`（ARCH=arm64 LLVM=1，O=build-next，`LOCALVERSION` 由 config 给）；
4. 新的源码改动应导出为 `patches/NNNN-*.patch`（`git format-patch -1 --stdout`）并在本清单登记。

### 2026-12-25 追加：`0065` 音频采集 S32_LE（kernel #63）

- `0065-ASoC-qcom-q6asm-expose-MSB-aligned-24-bit-capture-as-S32_LE.patch`
  （WSL commit `9af8b31a7`）：q6asm-dai capture formats 由 `S16_LE|S24_LE` 改为
  `S16_LE|S32_LE`（ADSP 的 24-bit 采集是 32-bit 字里 MSB 对齐，ALSA S24_LE
  期望 low-24 对齐会 8-bit 错位）；q6afe-dai `q6dma_hw_params()` 对 S32_LE
  capture 传 bit_width=24（TX CODEC DMA 端口拒 32）。
- kernel #63；镜像 `artifacts/boot/boot-y700-7.3.10-audio32b.img` sha256
  `74848ffb7706f4d77deee92c1e73b537928fbb7c1b36c22ec18bf8e4c19adeb5`。
  用户态：`rootfs/51-y700-format.conf` sink+source 都 `audio.format="S32LE"`。
  详见 docs/status.md 2026-12-25 06:44 一节。

### 2026-12-25 追加：`0066` 采集 96 kHz（kernel #64）

- `0066-ASoC-qcom-q6asm-allow-96-kHz-capture.patch`（WSL commit `25ea02c2b`）：
  `q6asm_dai_hardware_capture` `.rates = SNDRV_PCM_RATE_8000_192000`、
  `.rate_max = 96000`；lpass-tx-macro / WCD938X TX 已支持 96k，之前是
  q6asm capture 的 `rate_max=48000` 卡住。
- kernel #64；镜像 `artifacts/boot/boot-y700-7.3.10-audio96.img` sha256
  `ccd5d739f65d3d8d9a52b12ea2e400e453fcec6a8f3359be2fbba38e1fee1c60`。
  用户态：PipeWire `default.clock.rate=96000`、WirePlumber input `audio.rate=96000`
  （`rootfs/99-y700-rates.conf`、`rootfs/51-y700-format.conf`）。

### 2026-12-25 追加 `0067`–`0071`（suspend 相关；最终 r7 = #71）

- `0067`（ath11k 不释放 HAL SRNG on crash recovery failure）、`0068`（ath11k tx_status kvmalloc）
  已应用并保留在最终树；未直接解决 IOVA 损坏但属上游错误路径修复。
- `0069`（MHI 保 BHI buffer / device context 跨 suspend）曾应用；**已撤**（上游拒绝，见文末 2026-12-26 20:05）。
- `0070`（fastrpc sensors-PD 走 remote heap）与 `0071`（sdsp fastrpc 挂 sdsp_region
  remote-heap）在本机 **boot loop**，最终树已 git revert（补丁文件保留记录，不部署）。
- 最终 **r7 kernel #71**：`artifacts/boot/boot-y700-7.3.10-r7.img` sha256
  `71aec188f8735ce89509660de119a0021fe97482206845259b2d2e82890cb235`（debug 日志已移除）。
  用户态修复：`rootfs/99-y700-sensor-stack`（systemd sleep hook 停/重启 SLPI 传感器栈）。

### 2026-12-25 13:01 最终内核 #73：0075 fastrpc interrupted-invoke 修复

- `0075-misc-fastrpc-fix-context-leak-and-hang-on-signal-interrupted-invoke.patch`
  = upstream v4 3/3（Anandu Krishnan E，`3f645f6884b5`，linux-next 已含，未进 mainline）。
  7.3.10 已有 1/3、2/3；本补丁仅 1 处手工上下文调整（旧的 `invoke_interrupted_mmaps`
  清理循环在 r7 树中已不存在）。
- **#73 = r7（#71）+ 0075**。sensors active、sleep hook disabled 下：GDM 81 + GNOME 已登录
  30 轮 suspend/resume，sensor_process crash = 0、iova WARN = 0、NVT reset = 0。
  **0070–0074 全部是失败/未部署实验，已不在 #73 树中**（只留补丁文件记录）。
- 已向上游 patch 3/3 的 To/Cc 发送 Tested-by 测试报告（163 网页显示发送成功）。

### 2026-12-25 最终 r8：0076 NVT resume NORMAL_RUN wait + panel reinit recovery

- `0076-input-touchscreen-nt36523-recover-failed-resume-via-panel-reinit.patch`
  （WSL commit `4d275a5c9`，基于 #73 `1f3360724`）：
  resume 不再只等 `RESET_STATE_REK` 就开 IRQ，而是等 `RESET_STATE_NORMAL_RUN`；
  若等失败（firmware 可长期卡在 0xA0/0xA1，已实测 30s 不动）则
  `schedule_work(&reinit_work)` 做 `drm_panel_disable/unprepare → prepare/enable`
  全套 panel reinit，**最多 10 次**；成功后 dev_info 确认。
  （最初上限 3；用户手动测时 18:05 一次 A1 超时后连续 3 次 reinit 仍卡在 0xA0 直至用尽，
  按电源几次才恢复，故 #84 把上限提高到 10。）
- **r8 = #73（r7 + 0075 fastrpc） + 0076**；最终重新 build 为 kernel **#86**（与 #84 代码等价，
  去掉了仅用于测试的 fail_normals 参数），镜像 `artifacts/boot/boot-y700-7.3.10-r8.img`，sha256
  `9c1bb3a6798dfc121aa236aed708bf317f391f86f390bd2fa8b5562bf05fa175`。
- 验证：#83 曾发生 1 次 NORMAL_RUN 超时，1 次 panel reinit 后 dev_info 确认恢复；
  #84（上限 10）屏保式 suspend/resume 共 171 次，其中没有再次触发 NVT timeout。
  用 TEST-ONLY 的 fail_normals 参数强制前 3 次 NORMAL_RUN check 失败（#85）：走了
  attempt1/2/3 三次 reinit 后 dev_info `reached NORMAL_RUN after 3 panel reinit attempt(s)`，
  证明“3 次失败后才成功”的路径在 #84/#86 的 limit10 下能自动恢复（#83 的 limit3 会用尽）。
  无 debug 日志、无 sleep hook（`rootfs/99-y700-sensor-stack` 已从仓库删除）。

### 2026-12-25 r9 / kernel #89：0077 WDT(all-0xFD) 恢复改走内核 panel reinit

- `0077-input-touchscreen-nt36523-route-WDT-recovery-through-panel-reinit.patch`
  （WSL commit `249d060d9`，基于 4d275a5c9 / 0076）：
  `nvt_ts_work_func()` 的 `nvt_wdt_fw_recovery()` 分支不再在 IRQ 里
  `nvt_update_firmware(ts->fw_name)`（这会复位 TDDI，导致半屏/黑屏），改为
  `nvt_schedule_panel_reinit(ts, "WDT all-0xFD/0xFE frame")` 调度既有 `reinit_work`
  （panel disable/unprepare/prepare/enable → follower 重走 nvt_ts_resume → 重下固件）。
  新增 `reinit_pending` 防重入：pending 期间后续 WDT 中断不再排队/消耗 attempts；
  attempts 仍上限 10（与 0076 共用），成功后 dev_info 清零。
- r9 = r8 + 0077；kernel **#89**，镜像 `artifacts/boot/boot-y700-7.3.10-r9.img` sha256
  `fbbfbb51e0d8a61b1f5252040df69fb78ed062427d4b60afdf40f57d52c8c1fd`。
- 验证：#88（带 TEST-ONLY force_wdt 参数的同一代码）强制 WDT 分支 →
  `WDT all-0xFD/0xFE frame; scheduling panel reinit attempt 1` → 8 s 后
  `touch firmware reached NORMAL_RUN after 1 panel reinit attempt(s)`；随后 GDM 3 次
  suspend 无 NVT/WDT 错误。#89 去掉测试参数的同代码 GDM 3 次 suspend 正常。

### 2026-12-26 r10 / kernel #92：0078 已 NORMAL_RUN 就不再重下固件

- `0078-input-touchscreen-nt36523-skip-firmware-upload-when-already-NORMAL_RUN.patch`
  （WSL commit `f8fabca5f`，父 `249d060d9`）：
  实测 suspend→resume 后（panel prepare 之后）`RESET_STATE` 已是 `NORMAL_RUN(0xA3)`。
  新增 quiet `nvt_fw_is_in_normal_run()` 单次读 state；resume 若已 NORMAL_RUN 就**跳过
  `nvt_update_firmware()`**，只有 state 无效（冷启动 0x97）才重下并检查。
  （#91 先用 `nvt_check_fw_reset_state` 做预检查，冷启动会多 0.5s+误 log；#92 改成 quiet peek。）
- r10 = r9 + 0078；kernel **#92**，镜像 `artifacts/boot/boot-y700-7.3.10-r10.img` sha256
  `c860188537df19f9fcdc9a477c86d4a694c835f4ed6aeb02d0e23e149331148e`。
- 验证：#90 日志 pre-update reset_state=0xA3（冷启动 0x97）；#91/#92 skip-upload 后
  共 27 次 suspend（15+12）无新增 NVT error/reinit/WDT；#92 冷启动不再打
  nvt_check_fw_reset_state 的 500ms 超时日志。

### 2026-12-26 03:09 r11 / kernel #93：0079 修复 DPU `enc35 timeout pending`（测试中可见条纹）

- `0079-drm-msm-dpu-delete-timeout-timer-when-encoder-is-not-busy.patch`
  （WSL commit `483f1ea04`，父 `f8fabca5f` / 0078）。来自上游 2026-09-03 Jun Nie 的
  “drm/msm/dpu: delete timeout timer when encoder is not busy”：
  frame_done IRQ 可能落在 kickoff() 清 busy bits 与 arm timer 之间；early-return 分支没清
  `frame_done_timeout_ms`/timer，后来假 timeout 并可能有视觉 defect。
  修复：在 `!frame_busy_mask[0]` early-return 前若 timeout_ms 非0 则置0 + timer_delete。
- r11 = r10 + 0079；kernel #93，镜像 sha256
  `698ff4ec9ffb983516029423b75dc749d60b27f75e58fd42db9c04f3852dc41c`。
- 验证：r10 50 次 suspend 有10次 `dpu_encoder_virt_atomic_disable ... enc35 timeout pending`
  且无 NVT error（用户看到条纹）；r11(#93) 30 次 suspend 后 `dpuerr=0 nvterr=0`。

### 2026-12-26 03:33 r12 / kernel #94：0080 应用两个未合入 hci_qca 候选补丁（试验，用户批准）

- `0080-Bluetooth-hci_qca-reset-ibs-on-power-off-and-break-crash-loop.patch`
  （WSL commit `49567367a`；包含用户批准的两个 upstream list 补丁：
  `hci_qca: Reset the in-band sleep state on power off` 与
  `hci_qca: Break endless crash and recovery loop`）。
- r12 = r11 + 0080；kernel **#94**，镜像 `artifacts/boot/boot-y700-7.3.10-r12.img` sha256
  `d0eeaefe4efb315107dda85228ac7bd271bab6eb85e6a538b692b180efb6024f`。
- 验证：power off→on 成功、无 timeout；BLE scan on +10 次 rtcwake20 suspend `btto=0 bterr=0 nvterr=0`。
  原 hci0 timeout 本来就无法复现 → **这两个补丁的有效性仍未验证**（只是候选缓解）。
- 新用户报告：suspend/resume 测试中打开声音后内置扬声器有杂音、自动恢复；日志未见新音频 error，
  已记录 docs/status.md，待查。

### 2026-12-26 09:15 r13 / kernel #100：0081 撤销 0078 skip-upload（触摸回归），0082 修 SPI 序列竞态

- **0081** `0081-input-touchscreen-nt36523-always-re-upload-firmware-on-resume.patch`（WSL `8a24db266`）：
  revert 0078。实测 0078 的“NORMAL_RUN 跳过 nvt_update_firmware()”会让 DPMS 和 s2idle resume 后
  touch 完全无反应（IRQ 不增长，DIAG 里 fwcheck ret0/irq_enabled=1）。改回每次 resume 无条件上传
  重新初始化（0076 的失败 reinit 重试保留）。**0078 作废**。
- **0082** `0082-input-touchscreen-nt36523-serialize-post-resume-pen-SPI-with-touch-IRQ.patch`
  （WSL `2c8c0455a`）：把 `nvt_ts_resume` 中原本在 `mutex_unlock(&ts->lock)` 之后的
  `disable_pen_input_device(false)` 移入锁内（该函数做 set_page(HOST_CMD)+CTP_SPI_WRITE）；
  避免与已使能的触控 IRQ `set_page(EVENT_BUF)+CTP_SPI_READ` 的 set_page→transfer 序列交错。
- r13 = r12 + 0081 + 0082；kernel #100，`artifacts/boot/boot-y700-7.3.10-mutex1.img` sha256
  `45d43c19f7d28e986e66e33283a80920310ff8abcba1ac50375bbddf63aec5b4`。
- 验证：2 秒 DPMS off→on 后触摸正常，NVT error/WARNING 0。s2idle 路径的 always-upload 触摸恢复
  已在 #96/#97 对照验证。

### 2026-12-26 09:50 #101 / dpu2：0083 修 DPU CRTC frame-done timeout（frame_pending 顺序）

- `0083-drm-msm-dpu-count-the-pending-frame-before-kicking-it-off.patch`（WSL `497b60a96`）：
  上游 2026-10-13 Michael Burch。`dpu_crtc_commit_kickoff` 先 `atomic_inc(frame_pending)` 再 kickoff；
  clone-mode kickoff 失败则 `atomic_dec` 回退；删除原来的 kickoff 后 increment。
  修 `frame done wait timed out;frame_pending1`（在 #100 的50次 s2idle 里出现1次）。
- #101 / `boot-y700-7.3.10-dpu2.img` sha256 `a87f0e8a79894a74e855793917cef746add9010b31708328d1d42db57dcac290`。
- 验证：#101 50 次 rtcwake20 s2idle：success50，fdto=0，enc35=0，btto=0；但 nvt=39（A1 timeout+reinit 与下一次 suspend 并发，见 docs/status.md）。

### 2026-12-26 10:31 #102 / timeout1：0084 NORMAL_RUN 等待 500ms→2s（A1 timeout 修复）

- `0084-input-touchscreen-nt36523-allow-up-to-2s-for-NORMAL_RUN-after-resume.patch`：
  `nvt_check_fw_reset_state` 的 NORMAL_RUN retry_max 50→200（500ms→2s）；INIT仍10次。
- #101 50次 s2idle 中 nvt=39、A1 timeout→reinit 与下一次 suspend 并发（DSI -22/SPI -108）；
  #102 同50次 after timeout: success50，nvt=0，fdto=0，enc35=0，btto=0。
- #102 / `boot-y700-7.3.10-timeout1.img` sha256 `23eae9c86c4287e5ec09a39c0972b2c2e800dbd6c1113641a1749dfbfebb1174`。

### 2026-12-26 14:04 r15 / kernel #118：0085 修复 CS35L45 高采样率/s2idle 后 DSP protection 采样率失配（音频杂音）

- `0085-ASoC-cs35l45-reinitialize-protection-DSP-after-rate-change-or-system-resume.patch`
  （WSL `37ab16a0b`）：
  - 根因：CS35L45 protection firmware 的 `L_SAMPLE_RATE_HW` 只在固件加载时刷新；
    44.1/48k 正常，但 >48k（88.2/96k）或 s2idle 后 `hw_params` 只改 `GLOBAL_SAMPLE_RATE`/PLL，
    固件仍按48000，PRE_PMD 的 PAUSE mailbox 超时 -> DAPM下电失败 -> 功放滞留 On -> 持续杂音。
  - 修复：`hw_params` 记录 rate，rate 改变置 `rate_changed`；`cs35l45_sys_resume` 也置位；
    `dsp_audio_ev(POST_PMU)` 在 `rate_changed` 时 STOP_PRE_REINIT（RDY status2）→
    `wm_adsp_power_down`/`wm_adsp_power_up`/`wm_adsp_run` 重新加载 fw+coeff → 当前采样率正确。
  - 未修改 mailbox 超时（仍5×1ms）、未忽略错误、未调 watchdog。
- #118 / `boot-y700-7.3.10-audiofinal1.img` sha256
  `9455d9afd8cd8a274c26f4a25b1a6837e286006200949f0e98284f1d4e4adab2`。
- 验证：#118 自动登录下 boot→96k音量键、s2idle→96k音量键 均 errs0/WD0、L_SAMPLE_RATE_HW=96000；
  之前 #117 diag版还验证了 96k→48k→96k 双向都不出错。已恢复 GDM 手动登录。

**撤回 2026-12-26 14:40**：#118/#119（0085）音频修复实测导致无声（#118 卡 RDY_FOR_REINIT；#119 reload后watchdog），已回滚设备到 #102；0085 不是正式修复，勿使用。

### 2026-12-26 14:56 r16 / kernel #122：0086 从源头防住 CS35L45 采样率失配——播放速率约束 ≤48k

- `0086-ASoC-qcom-sm8250-cap-Y700-playback-to-48kHz-for-CS35L45-protection-DSP.patch`
  （WSL `ff45e06e3`）：在 `sm8250_snd_startup()` 为 playback runtime 加
  `snd_pcm_hw_constraint_minmax(..., SNDRV_PCM_HW_PARAM_RATE, 44100, 48000)`。
  - 这是对 #118/#119/#120/#121 (DSP reload) 失败后的正确落地：CS35L45 protection 固件的
    `L_SAMPLE_RATE_HW` 只随固件加载更新，>48k 会与硬件寄存器/算法失配，导致 PRE_PMD PAUSE 超时、
    DAPM 下电失败→功放滞留 On→杂音。约束把协商从一开始限制在 codec/DSP 支持的 44.1/48k。
  - 96k 源会自动重采样到 48k；不会触发采样率失配。
- #122 / `boot-y700-7.3.10-audioratecap.img` sha256
  `fbf2e62e11969c8f14826166f86295ee7fc66192ac1088b20a9fcdd54449146e`。
- 验证：boot→音量键 errs0 WD0 HW48000；s2idle 唤醒→音量键 errs0 WD0 HW48000（volume 0.4→0.52）；
  96k 源 `pw-play` → 重采样48k成功 errs0 WD0 HW48000。

### 2026-12-26 17:58 r17 / kernel #133：0087 移除 NVT recovery work 里直接 drm_panel_* 的重初始化

- `0087-input-touchscreen-nt36523-stop-reinit-panel-from-touch-recovery-work.patch`（WSL `4d87a9e7d`）
  - 根因 A 型：`nvt_schedule_panel_reinit()`（NORMAL_RUN timeout 与 WDT all-0xFD 分支都走）schedule 的
    `nvt_panel_reinit_work` 直接调 `drm_panel_disable/unprepare/prepare/enable`，绕过 DRM/DSI 状态机；
    在 resume 中/suspend 准备时执行会 `sending dcs data ff10 failed -22`（或 -110）、`clk_branch_toggle` WARN、
    PLL bias imbalance、`failed to initialize panel`。实测 #126/#128/#129/#130 的各种 serialise/guard 均失败。
  - 0087：`nvt_schedule_panel_reinit()` 改为仅 `NVT_ERR("%s; leaving panel recovery to the next resume")`，不调度 work。
    代价：NVT timeout 后不再立即 panel reinit；下一次正常 resume 仍重传固件并检查 NORMAL_RUN。
  - 验证（#131 带 fail_normals）：forced fail 后 nvtfail=2 pifail0 disabled1；随后正常 resume success1→2 nvtfail不增；
    race 3次 pifail0 dpuerr0 success2→8。镜像 #133 sha256
    `a163b8fd8c97b13570f7568d97d7b59c6bdf6c7d5e88b3e187208faa14d6e279`。已被 #133 取代 #132 的 TEST comment 版本。

**2026-12-26 18:25 用户定案**：声音正式只支持 44.1/48kHz；96k 需求取消。当前唯一待办为 A 型 NVT timeout/WDT 根因 + B 型无日志横向色带（见 docs/s2idle-ab-research.md）；boot i2c/蓝牙 hci0 列已知问题仅调研。

**2026-12-26 19:07 清理（用户要求）**：0076/0077/0078/0085 的 patch 文件已删除；旧 0087(no-op) 由
`0087-input-touchscreen-nt36523-remove-noncompliant-panel-reinit-recovery.patch`（基于 #122 的完整删除：#134）替换。
0080/0084 保留但仍是“未证实/缓解”，不是根因。AGENTS.md §0 新增最高原则“不瞎折腾，优先社区贡献”。

### 2026-12-26 19:15 0088 drm/msm/dsi: fix AHB clock staying enabled across suspend（吸收 msm-next 5d803e181196）

- 原作者 Arpit Saini，Reviewed-by Dmitry Baryshkov；`git am` 原封不动（WSL commit 56c59d8a7）。
- 修 `disp_cc_mdss_ahb_clk` prepare_count s2idle 不归零（钉 bi_tcxo）；把 prepare/unprepare 移到 suspend_late/resume_early。
- 验证：build #135 ahbfix1，boot OK；1 轮 s2idle success1 fail0，mdss_ahb/dsi_phy/WARNING/Call trace 计数0。

### 2026-12-26 19:30 0089 恢复 vendor WDT 恢复路径（#137/#138）

- 基于 vendor 4.19 vmlinux 反汇编/Hex-Rays：`nvt_ts_work_func` WDT 分支是 0xFE→SWRST_N8_ADDR=0xAA+msleep(15)→`nvt_update_firmware()`；
  0077 把它换成 panel reinit、#134 清理时漏恢复。0089 恢复该 vendor 路径（无 DRM 调用）。
- 内容：#137 b3b67b5c8 restore nvt_update_firmware；#138 814ee6ee7 add 0xFE SW reset sequence。
- #138 已刷 boot；s2idle 1轮 success1 fail0 err0。

### 2026-12-26 20:05 撤 0069（上游从未合入、被维护者反对）

- 元宝子代理核验：Muhammad Usama Anjum 2025 MHI keep-DMA series v1/v2 从未合入，Greg KH 明确反对，Baochen 反对保留 BHI；chaning device context 有 rp/wp stale 风险。
- WSL revert 78cf71ced = edda7648b → **#140 / no0069**。去0069后 SMMU fault 仍出现（20:07:11）→ 不是直接原因。patches/0069 文件删除。

## 候选 patch（未最终）— 2026-12-27

### 0090-drm-atomic-helper-hold-modeset-locks-across-resume-reset.patch
- 来源：WSL `y700-h2` 分支 `c52d7f70d`（父 `809f5847d` = clean #151 + v4）。
- 改动：`drm_atomic_helper_resume()` 中把 `drm_mode_config_reset(dev)` 移到 `DRM_MODESET_LOCK_ALL_BEGIN(dev,ctx,0,err)` 之后，即在持有 modeset 锁时做 reset。
- 理由：#151（不含 h2）的 clean candidate 在 s2idle succ=8 出现条纹，随后普通 DPMS on 又出现（#161）；#162 h2 在用户确认下 **succ1→100 连续100轮 s2idle 无条纹**，WDT0/WARNING0/BUG0。`drm_mode_config_reset` 的 crtc/plane reset 会 free 旧 state 再重建；原代码在锁外做，可能与并发 commit 竞争。本补丁把它串行化。
- 状态：**候选/未定案**。需要更长期/对照验证与动态机制证据；不改动 panel/DSI init 时序。原有 #151 的 rails_kept 行为、v4 补丁均保留。
- 设备当前 boot：`#162` 即 clean #151 + v4 + h2（无调试点）。

**2026-12-27 11:20 追加验证**：#162 h2 的100轮 s2idle 后，空闲 DPMS off→用户按电源点亮（succ仍100、无新s2idle）屏正常。此前 #161（无 h2）该路径曾条纹。h2 仍未最终定案。

### 2026-12-27 11:41 新 s2idle baseline：`y700-7.3.10-s2idle-baseline` (#164)
- WSL tag / branch：`y700-7.3.10-s2idle-baseline`，commit **ac16bd316**；tree = clean `504871665` + v4 `809f5847d` + h2 commit（同 c52d7f70d 内容，提交信息整理为 drm/atomic-helper 风格）。
- Boot image：`artifacts/boot/boot-y700-7.3.10-s2idleb1.img`，32,804,864 B，SHA256 `93c674d3d0a27ba7dcf2122d757d36693e486c27964bb624a430b889b721a7c1`（Image-s2idleb1.gz `9f3037a5...`），UTS **#164 Sun Dec 27 11:37:32 CST 2026**。
- 0090 已从 ac16bd316 重新导出，内容 h2：`drm_atomic_helper_resume` 把 `drm_mode_config_reset` 放入 `DRM_MODESET_LOCK_ALL_BEGIN` 后。
- 单变量对照：#163 ctrl1（clean#151+v4，无h2/无skip）succ6 条纹+WDT；#162/本基线 h2 100轮s2idle无条纹+WDT0+DPMS-on正常。新 baseline #164 正做最后50轮半手工验证。

### 2026-12-28 12:27 最终正式版 r7 / Y700 Recovery Baseline 1（YRB1）：0091

- WSL branch/tag：`y700-recovery-baseline` / `y700-7.3.10-recovery-baseline` / `y700-7.3.10-r7`，commit **a177aa34f**（父 `ac16bd316` = #164 s2idle baseline）。
- 补丁：`patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch`。改动：MSM KMS 增加 `msm_kms_recover_display()`（`drm_mode_config_helper_suspend/resume` display-only reset），NT36523 在 timeout/WDT 错误路径调度 workqueue，带防重入；不含任何 A-DIAG/debugfs。
- 性质：**内核级兜底妥协，非上游合规根因修复**；A 型（TDDI 异步硬件中断 45→136A→E6AE）仍会发生，但自动恢复，不重启、不跳过 s2idle、不改电压/时钟。
- 验证：两轮 75 轮短休眠 stress 共 150 轮、20 次自动恢复（含 4 次 WDT）全部 `done(0)`、DPMS On、无 WARNING/Call trace/DRM_ERROR/PLL；长休眠 3 轮 sanity 通过；正式 r7 20 轮 sanity 2 次恢复通过。
- 正式镜像：`artifacts/boot/boot-y700-7.3.10-r7.img`，SHA256 `3744249a3a4cdf79a3e7e567487db1c9c46814836c295305f3acd2a968375424`；uname `7.3.10-y700-rb1 #1`。

### 2026-12-29 0094 AICL 热插修复（已纳入 r11）

- 来源：WSL `y700-7.3.11-r11` commit `729af9bf0bc4`，父 `f1ddfab94352`；作者/SoB
  River Zhou；`checkpatch.pl --no-tree --terse` 无输出，patch 4,544 B。
- 现象与寄存器证据：标准 PD 9 V/3 A 合约、`0x370=0x3c`、`0x360=0x02`、`0x340=0`
  均正确，但热插后 `0x107 ICL_STATUS=0x00`、`0x108 AICL_STATUS=0x12`（或 0x3c），
  USB 输入电流≈0、电池放电；`AICL_CMD=2`（RESTART_AICL）可立即恢复，
  `AICL_CMD=1`（RERUN）无效。
- 改动：`smb5_handle_usb_plugin()` 记 `policy_replug`；stock policy 在 PD allow、
  ICL 或 replug 更新且 `typec_ua>0` 后写 `AICL_CMD.RESTART_AICL`。不修改电压、
  电流、PDO、FCC/FV 或 AICL 运行时限流。
- 验证：候选 boot `artifacts/boot/boot-y700-7.3.11-r10-aicl.img`（SHA256
  `b116a036bbb6b3374f38d40864d22a0b5fad3f9f234fd1c73f167da8f327f0dd`，32,698,368 B）
  仅刷 boot_a 并回读；用户连续插拔 15 次全部恢复充电，dmesg 21 次 AICL restart，
  无 charger err/warn。第一版只按 ICL 变化 restart 的候选 `53cedb61...` 在第三次
  快速重插复现失败，已由 v2 取代。
- r11 正式化：配置改名 `kernel/config/y700-r11.config`，WSL 分支/tag
  `y700-7.3.11-r11`；正式 boot `artifacts/boot/boot-y700-7.3.11-r11.img`，32,702,464 B，
  SHA256 `a069eb7e7fe57e105a16faa0486c25ff99f57b88c3cfa8b4cc60732807751daa`，
  uname `7.3.11-y700-r11 #1`；正式 r11 上插标准充电器实测 Charging +2.906 A、
  AICL/ICL 3 A。正式 r10 产物/tag 保留。
