# Y700 有价值修复清单 / 候选清单（2026-12-26，r17 / #133）

> 本文只做盘点，不替代各 patch 的详细记录。当前正式机 **r17 / kernel #133**（UTS #133，镜像
> `artifacts/boot/boot-y700-7.3.10-nvtformal2.img`，sha256 `a163b8fd…e279`）。
> 正式支持声音 **44.1/48 kHz**（96k 需求取消）。最高原则见 AGENTS.md §0：禁止非通行/非合规 hack。

## A. 正式 #133 中值得保留的修复（已验证/已用）

### 显示 / 面板 / DSI（高价值）
- **0064** panel-novatek: 保留首次初始化的 vddio/vdd/lab/ibb 电源轨跨 unprepare → 修 **s2idle 黑屏**根因（r5 后正式保留，勿恢复 regulator_disable）。
- **0037/0038/0039** DSI 7nm C-PHY：slave PHY clock divider、C-PHY 模式先于 controller、resync FIFO before init（显示正常的基础）。
- **0049** boot from ABL-provided DTB + clean warnings。
- **0079** `dpu: delete timeout timer when encoder is not busy`（timeout 清理）。
- **0083** `dpu: count the pending frame before kicking it off` → 修 `frame done wait timed out; frame_pending stuck 1` 与 dpu_crtc_disable timeout。
- **0087** `nt36523: stop reinit panel from touch recovery work`：拆除 0076/0077 直接调 `drm_panel_*` 的不合规 write → **安全止损（不是根因修复）**，勿再启用 DRM reinit。
- 注：7.3.10 基线已含 `4e895c4f6`（master-only INTF timing engine for dual-DSI，Jiekai He）等多条 C-PHY/DSI 修复。

### 音频（高价值）
- **0050** cs35l45 boot remap/SYNC/hibernate 处理。
- **0029/0030/0032/0033** q6afe/q6adm/q6routing：cdc DMA u32、endpoint id、S24_3LE routing、DPCM ignore_pmdown_time。
- **0034/0035** wcd-clsh v2 状态 bitmask 保护、wcd938x HPHL DAC POST_PMD 的 RDAC_HD2 寄存器错误。
- **0040/0041/0042/0043/0044/0045** SoundWire PCM width/PDM、q6asm 24-bit block/container、MI2S 32-bit slot/IBIT vote + sm8250 jack、qdsp6 drvdata、q6afe LPASS vote、LPASS MACRO/DCODEC vote。
- **0065/0066** q6asm 24-bit capture S32_LE 暴露；96 kHz capture（**注意**：定案“正式只支持44.1/48”主要针对播放/96k音乐需求；若连 capture 也要限 48k，则需另行删除 0066）。
- **0086** sm8250_snd_startup：playback ALSA rate constraint **44100–48000** → CS35L45 protection DSP 采样率不失配、消除音量提示音后杂音/啸叫。**这是正式支持边界**（96k 已放弃）。

### 相机 / 传感器 / 连接 / 充电
- **0055** iris SM8250 HFI Gen1 decode EOS/VA；**0056** DTS SLPI/CDSP/Venus。
- **0057/0058/0059/0060/0061** 前后摄 S5K4H7/OV13B10、GT9768 VCM 对焦、VAF supply、hblank/vblank/selection rectangles、dts。
- **0051** DTS WiFi/BT/audio/DP；**0067/0068** ath11k crash recovery HAL SRNG/kvmalloc TX completion；**0069** mhi suspend 保持 DMA/context（上游拒绝，已撤；不在 #140 及后续）。
- **0070–0074** fastrpc SDSP remote heap / VMIDs / DMA pool / revert SCM VMID；**0075** fastrpc signal-interrupted invoke context leak/hang。
- **0052/0054/0062** gauge voltage / PD sink PDO / sysfs gauge voltage；**0053** pm8150b charger stock policy；**0063** suspend 时不跑 stock policy work（避免 i2c while suspended WARN）。
- **0046/0047/0048** USB-C nb7vpq904m suspend、pmic typec set_cc、pdphy hard reset tx_sig/rx restart。
- **0081/0082** NVT resume 始终重传固件（撤销0078 skip）、post-resume pen SPI 与 touch IRQ 的锁竞争修复。
- **0084** NVT NORMAL_RUN 等待 500ms→2s（有效缓解，非根因；不能当 A 的最终修复）。
- **0080** hci_qca reset IBS on power off / break crash loop（**试验性未证实**，保留但有风险）。

### 基础（继承的 0001–0048 ShioUmiusi）
——为上游化基础系列，不是本文重点，详见 patches/README.md。

## B. 不要使用 / 已撤回（反面清单）

- **0085 / #118/#119**：CS35L45 DSP reload → 无声 / watchdog，已撤回。
- **0078**：NORMAL_RUN skip firmware upload → resume 后触摸停滞；由 0081 撤销。
- **0076/0077**：`nvt_panel_reinit_work` 直接 `drm_panel_*` 的不合规 workaround → 已由 0087 停掉（DRM/DSI -22/-110、clk WARN、PLL imbalance、panel init fail）。勿重新启用。
- 试验失败的 A 型“修法”（未导出 patch）：#124 flush_work 死锁、#126 PM notifier 太晚、#128 panel enabled guard、#129/#130 DSI power_on guard（仍 pifail/TOCTOU）。
- 96k 播放相关需求已取消；不要为它恢复 0085/0078 类东西。

## C. 调研到的上游候选（潜在价值，未采用/在审）

> 均为 2026-12-26 查询状态（可能在审/未合入）。用前需再次确认最新状态与适配性。

1. **drm/msm/dpu: fix CTL/LM swap on color management changes** — Beat M. Liechti, v4 12-19 / v5 12-24，**在审**。
   - 修 `dpu_crtc_atomic_check` 仅因 `color_mgmt_changed` 就重新分配 CTL/LM，可能让 active CRTC 换 LM/CTL → SMMU fault、garbage、vblank/frame-done timeout。
   - 已在 SM8250 + GNOME 复现（Xiaomi Pad 6）；**需要 color-management/lid/外接屏变化**，不是我们的 s2idle 无日志色带，但作为 DPU 资源分配正确性修复有潜在价值。
   - 确认我们 7.3.10 **没有**这个修复（源码仍有条件、无 `dpu_crtc_has_dspps`）。
   - https://lore.kernel.org/dri-devel/20261224-dpu-no-resource-swap-v3-v5-0-986dfb46f037@softbase.tech/
2. **drm/msm/dsi: fix AHB clock staying enabled across suspend** — 已进 msm-next 的 **5d803e181196** (Arpit Saini)，不在 7.3.10。
   - 修 DSI iface/`disp_cc_mdss_ahb_clk` prepare_count 在 s2idle 不归零，钉住 bi_tcxo；**功耗/XO vote 问题，不是画面色带**；SM8250 有 pocknix PR#181 实测 s2idle 显示正常。
   - 有潜在省电价值，值得单独回迁验证。先前 Lorenzo 的 `Unprepare iface clock across system suspend` 已由作者撤回。
3. **i2c: qcom-geni: use cancel command before abort on transfer timeout** — v3 在审（2026-07）；与 boot `990000.i2c Timeout abort_m_cmd` 相关候选，未证根治，列表已知问题参考。
4. **Novatek nvt-ts 在审 v5 SPI/no-flash**（2026-12-02）— 主线触摸驱动不支持 NT36523；RFC 的 `drm_panel_follower` + 1500ms delayed fw_reload 做法可作为 A 型合规恢复的参考模式，不能直接套 nt36523。
5. **drm/msm: fix unbind/rebind of the msm_dpu** v3（12-21，在审）；`drm/msm/dsi: Fix link clock 10bpc DSC command-mode` 等，通用但本机不直接适用。
6. **NVT timeout 社区同类**：Xiaomi Pad 5 用 systemd hook 休眠前移除/唤醒后重新加载触摸驱动（unbind/rebind），不是 panel reinit，可参考做合规触摸恢复。

## D. 仍未解决（blocked）

- **A 型**：NVT `not NORMAL_RUN` / WDT all-0xFD/0xFE 根因未明。需要触摸固件/SPI 状态机/时序根因或合规的触摸控制器恢复设计。
- **B 型**：无 DPU/DSI/panel 日志的横向色带根因未明。候选仅 CTL/LM color_mgmt（低契合）；需要条纹再现时现场 state/寄存器。
- 已知仅调研：boot geni_i2c 挂死；蓝牙 hci0 timeout。

## E. 上游反馈导向：我们的 patch/config 怎么理（用户 2026-12-26 指示）

> 最终目标是把通用部分以可审的 patch series 反馈社区（不是把手机的全部改动一锅端）。分类需逐条核实后
> 才发；本表是**候选分类**，不是已获上游认可。

### E1. 通用子系统修复候选（可先整理/送 upstream）

- **drm/msm (DSI/DPU)**：0037/0038/0039（7nm C-PHY：slave PHY 时钟、C-PHY 模式时序、resync FIFO）、0079（DPU 删 idle timeout timer）、0083（DPU frame_pending 顺序）。
- **ASoC/qdsp6/soundwire**：0029/0030/0032/0033/0034/0035、0040–0045、0050、0065/0066、0086（0086 需硬件证据/board quirk 论证）；q6asm 24bit、MI2S slot、wcd938x 寄存器等属通用 bug。
- **WiFi/BT/MHI/fastrpc**：0067/0068（ath11k crash recovery）、0069（MHI suspend DMA，已撤）、0070–0075（fastrpc SDSP remote heap/VMID、signal-interrupted invoke；含板级 DTS 部分要拆）。
- **USB-C/充电/电源**：0046/0047/0048、0052/0053/0062/0063。
- **panel/touch**：0064（nt36523 panel 电源轨策略，通用 panel 修复候选）；0081/0082（NVT firmware 重传、pen SPI 竞争；但 nt36523 驱动不在主线，独立驱动上游难度大）；0084 是等待2s→3s类时序缓解，**不能当根因 upstream**。
- 每条要 rebase 到 mainline、补 Fixes/Tested-by、查是否有重复/上游已修；不要带 0087 的“拆 hack”混入。

### E2. Y700 板级 DTS/平台启用（board support series）

- 设备树文件：`arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.dts`、`…sm8250-lenovo-tb9707f.dtsi`（WSL 树）。
- 相关 patch：0049（ABL DTB）、0051（WiFi/BT/audio/DP）、0054（PD PDO）、0056（SLPI/CDSP/Venus）、0058（相机 DTS）、0060（VAF supply）、0071–0073（sdsp remote heap/VMID/pool）、0053/0063 的板级充电策略等。
- 应拆成“新增 board DTS + 外设 enable”的 series；依赖通用驱动/绑定就位；不能把完整手机 YAML/专有 blob 一起发。

### E3. 用户态配置/工具（不是内核 patch 提交）

- rootfs 配置：`rootfs/51-y700-format.conf`、`rootfs/99-y700-rates.conf`、`rootfs/NetworkManager/*`、`rootfs/etc/*`、`rootfs/gdm/monitors.xml`、`rootfs/sensors/*`（iio-sensor-proxy 的用户态补丁在 patches/userspace）、`rootfs/camera/*`（自研相机 app/GPU helper）、`rootfs/tb9707f-jack`。
- 这些属于发行版/独立项目/文档，**不要混进内核补丁 series**；先整理 README 说明依赖与适用设备。
- 内核 bring-up config fragments：`work/y700-connectivity.config`、`work/y700-subsystems.config`（本地 fragment，不是 upstream 提交格式；若要上游需转为 arch/arm64/configs 的 defconfig/说明）。

### E4. 不上游 / 绝不提交

- **0076/0077** 直接 drm_panel_* 的 NVT recovery work（已由 0087 停用；不合规，勿 upstream）。
- **0078** skip upload（被 0081 撤销）、**0085** DSP reload（撤回）、A 型试验 #124/#126/#128/#129/#130 全失败（未导出）。
- **0080** hci_qca 两候选（未验证，谨慎）；**0084** 等待2秒（时序缓解，不是根因修复）；**0087** 只拆自己的 hack，不是通用修复；**0086** rate 约束仅在本板有硬件/固件依据时可作为 board quirk 候选。
- 所有 fail_normals/test-only 注入从未进入正式树。
