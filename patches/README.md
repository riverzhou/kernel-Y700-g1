# Kernel patch 清单与审计（2026-12-22）

基线：上游 Linux v7.3.10（`ea5adf2e9e93`），WSL 源码树 `/home/river/y700/linux`，分支 `y700-7.3.10`。
当前 HEAD：`de113e0fb`（我们的 ABL-DTB / dmesg 清理提交），在 v7.3.10 之上共 48 个提交：
ShioUmiusi 的 48 个编号 patch 中应用 **46** 个（跳过 0019、0027），再叠加我们的 1 个提交。

## 状态汇总

- `patches/0001`–`0048`：ShioUmiusi 原始 patch（保留原始编号与文件，便于追溯）；
  - 已应用：0001–0018、0020–0026、0028–0048（46 个）；
  - **0019 未应用**：`qcom_smbx` SMB5 充电写路径，出于硬件安全（充电/电压参数未逐项核对）跳过；
  - **0027 不应用**：v7.3.10 上游已包含等价修复；
  - **0004 部分被取代**：其“内嵌 DTB 交换”方案已由 `de113e0fb` 删除，改为 ABL-DTB；
    0004 其余效果保留在源码树历史中。
- `patches/y700-abl-lean-cleanup.patch`：我们的 `de113e0fb` 提交，已应用并实机验证；
  包含 ABL DTB（删除内嵌 DTB）、DTS 清理、clk/PSCI/GPU/ktz/UFS/bq27xxx/NVT 告警修复等。
- 本目录共 59 个 patch 文件 = 48 个 Shio 编号 patch + 11 个我们的 patch
  （`0049`–`0058`、`y700-abl-lean-cleanup`）；没有未审计文件。

## 逐项清单

| Patch | Subject | 应用提交 | 状态/说明 |
|---|---|---|---|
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
| `0028` | drm/msm/dpu: start only the master INTF timing engine for dual-DSI | `4e895c4f6` | 已应用 |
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
| `0049` | ASoC: cs35l45: Y700 firmware UID, no runtime hibernate, vendor-style DSP boot remap and SYNC | 工作树（2026-12-22） | 已应用并实机验证立体声/保护固件；详见 status |
| `0050` | arm64: dts: qcom: tb9707f: enable WiFi, audio, 4-lane USB-C DP, vendor VA-macro/IRQ settings | 工作树（2026-12-22） | 已应用并实机验证：4K60、无 hub 冷启动、DMIC/IRQ 告警清理 |
| `0051` | power: supply: pm8150b: true read-only mode (no ICL write on plug, no wdog pet, no user ICL write), SMB5 status enum fix; DTS sink PDO 5 V only (stage 1) | 工作树（2026-12-22，#24） | **已构建（subsystems13）未刷**；待上一次 boot 取证后再实机验证 |
| `0052` | power: supply: pm8150b: stock DTBO JEITA/step-charge policy (30 W profile), adapter-allow, HVDCP/APSD hardening; DTS stock sink PDOs (stage 2) | 工作树（2026-12-22，#26） | **已构建（subsystems14）未刷**；待实机验证 |
| `0053` | power: supply: pm8150b: fix SMB5 status decode (SMB2 bit wrongly reported Not charging); policy owns ICL 3.0 A with readback re-assert | 工作树（2026-12-22，#30） | 已构建（subsystems17）待刷；阶段 2b 实测 9V/3A 快充/显示正常 |
| `0054` | power: supply: pm8150b: report battery overvoltage only when VBAT >= FV + 40 mV (vendor rule); stop the `battery over-voltage` log spam at full charge | 工作树（2026-12-22，#31） | 已构建（subsystems18）并刷入验证 |
| `0055` | power: supply: pm8150b: stock BC1.2 SDP/CDP/DCP input current tiers (0.5/1.5/3 A) when tcpm reports 0 (Rp default); stock constants | 工作树（2026-12-23，#32） | 已构建（subsystems19）并刷入；PD 回归正常，BC1.2 非 PD 实测待做 |
| `0056` | power: supply: pm8150b: switch to vendor HC ICL mode (ICL_OVERRIDE_AFTER_APSD=1) so the programmed ICL applies after APSD (PC USB-C Rp 3A case) | 工作树（2026-12-23，#33） | 已构建（subsystems20）并刷入；PC 口实测 3A 设置生效，AICL 稳定 1.55A |
| `0057` | power: supply: pm8150b: stock ADC ITERM (-1100 mA) and VBAT auto-recharge 4330 mV; plus CONFIG_UCLAMP_TASK(_GROUP)=y (config) | 工作树（2026-12-23，#34） | 已构建（subsystems21）并刷入：100% 时已见 TERMINATE/FULL |
| `0058` | power: supply: pm8150b: dynamic ITERM (-1200/-1700), EXFG maintenance FV/recharge; bq27xxx: expose gauge Charge Voltage (0x30) | 工作树（2026-12-23，#36） | 已构建（subsystems22）并刷入：iterm=-1700、recharge=4380 实测 |
| `y700-abl-lean-cleanup` | arm64: y700: boot from ABL DTB and clean up warnings | `de113e0fb` | 已应用；当前源码 HEAD |

## 安全与配置边界

- `kernel/config/y700-abl-lean.config`（2026-12-22 20:49 起）：`CONFIG_CHARGER_QCOM_PM8150B=y`
  （默认 `init_hw=0`、`set_float_voltage=0` 的**只读**模式；阶段 2 通过 cmdline
  `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1` 启用写路径）、
  `CONFIG_CHARGER_QCOM_SMB2` 仍未设置、`CONFIG_QCOM_SPMI_ADC5=y`（20:49 起，之前 =m 导致
  PM8150B 驱动拿不到 IIO 通道而 deferred probe）。0051 补上了 gating、把 SMB5 充电状态
  枚举改成 vendor 顺序；0053 删掉了 SMB2 风格的 VBATT_GTET_INHIBIT_BIT 误判（之前把
  Charging 报成 Not charging），并让 policy 独占 ICL（3.0 A，读回不一致就重写）。
- 0051 同时把 DTS `sink-pdos` 暂时改回 **5 V only**（阶段 1 安全止血；stock 默认 caps 是
  5V/3A + 9V/3A + 12V/2.25A，但需要 charger 驱动在协商后设置 USBIN_ADAPTER_ALLOW，
  当前未实现）。在 SMB5 写路径审计完成前，不恢复 9V/12V sink PDO。
- 0019 仍未应用；禁止在未完成本机原厂电压/电流/PDO 审计前启用充电写路径。
  全部 stock 充电数值与分阶段计划见 [docs/charging.md](../docs/charging.md)。
- 当前最终配置额外内建（仅配置变更，不属于源码 patch）：
  `POWER_RESET_QCOM_PON=y`、`RTC_DRV_PM8XXX=y`、`INPUT_PM8941_PWRKEY=y`，
  用于电源键输入、RTC 唤醒和软件菜单挂起；`HIDRAW=y`、`HW_RANDOM_QCOM=y`、
  `QCOM_ICC_BWMON=y`、`INTERCONNECT_QCOM_OSM_L3=y`、`CONFIG_LOGO=n` 等。

## 复现

1. WSL 源码树 `git log --oneline` 应看到 `de113e0fb` 在顶部、其下为 46 个 Shio 提交；
2. 复制 `kernel/config/y700-abl-lean.config` 为 `build-oldcfg/.config`，`olddefconfig`；
3. 在 WSL 运行 `bash /mnt/d/GitHub/Y700/scripts/build_boot.sh`；
4. 新的源码改动应导出为新的 `patches/*.patch`，并在本清单登记；不要修改编号 patch 原文件。
