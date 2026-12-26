# s2idle A/B 两个休眠问题 — 调研与思路（2026-12-26）

> **状态**：仅文档/调研，本篇不含新代码或新测试。
> 当前正式机：**r17 / kernel #133**（含 0086 声音 44.1/48k 约束、0087 移除 NVT 不合规 DRM reinit，后者只是安全止损）。
> **最高原则（AGENTS.md §0）**：禁止非通行、非合规的“自作聪明 hack”；修复须遵循子系统标准 API/状态机/上游做法；根因未明保持未解决/blocked。

## 0. 已定案 / 不做的事

- **声音**：正式只支持 **44.1/48 kHz**。96 k 需求取消（之前 r16/0086 的 ALSA rate constraint 保留为正式支持边界）。
  - 证据仅能说明 Linux 下本机 >48k 的 CS35L45 protection 固件 `L_SAMPLE_RATE_HW` 不更新 → 会出杂音；**不能证明原厂支持或不支持 96k**（未实测原版）。
- **启动期 `geni_i2c 990000.i2c: Timeout abort_m_cmd`** 与 **蓝牙 hci0 tx timeout**：列为已知问题，**我们自己暂不处理**；只做社区调研（见 §4）。
- **唯一当前待办 = A、B 两个 s2idle 休眠相关问题**；解决后出最终正式版方案。

## 1. 问题定义与当前状态

### A 型 — NVT nt36523 触摸 resume 异常（根因未解）
- 现象日志（偶发，多与 s2idle/resume 及连续快速挂起相关）：
  - `nvt_check_fw_reset_state` 等不到 `NORMAL_RUN` → `firmware not NORMAL_RUN (ret=-1)`；
  - 或 `nvt_ts_work_func: Unknown pen format id 0xFE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE frame`。
- 过去的 **不合规 workaround**（0076/0077，已由 0087 拆除）：
  `nvt_schedule_panel_reinit` → `nvt_panel_reinit_work` 直接调 `drm_panel_disable/unprepare/prepare/enable`。
  在 resume/suspend 竞态时序下出现 DSI `sending dcs data ff 10 failed: -22`（或 -110）、
  `clk_branch_toggle` WARN、`dsi_pll_disable_pll_bias: imbalance`、`failed to initialize panel`。
- #123 loop6 / 17:07 都伴随 NVT 失败/WDT 路径。
- **已试且失败的“非合规修法”**（已全部撤回）：#124 `nvt_ts_suspend` 里 flush_work → DRM modeset 锁死锁；#126 PM notifier rwsem → 到得太晚（systemctl→PM ~1.5s，work ~0.4s 已运行）；#128 `panel->enabled/prepared` guard → 与 DSI power_on 不同步；#129/#130 DSI host `power_on` guard（DSI0→DSI0+1）→ 仍 pifail（TOCTOU/状态不同步）。
- 0087 只是**安全止损**：停掉 work、只打印 `leaving panel recovery to the next resume`。**NVT timeout/WDT 根因未找**；下一次正常 resume 会重传固件并检查（`fail_normals` 注入下可成功）。

### B 型 — 无日志横向色带（根因未解）
- s2idle resume（偶发；历史长 DPMS off→亮屏也出现过）后屏幕出现横向大色带（照片：上灰紫/中暗/下蓝）。
- **GNOME PrintScreen 截图与正常桌面一致** → UI 合成内容正确，故障在 scanout→DSI→panel 链路。
- 屏幕灭再亮（重新 modeset）恢复。
- 典型现场（15:05）：DPU/DSI/panel error 计数全 0（无 `frame done timeout`、无 `enc35 timeout`、无 underrun），仅 `arm-smmu 15000000.iommu` 的 WiFi SID0x1c01 context fault ×20。
  17:07 那次条纹伴随 NVT WDT→panel reinit。
- 已排除：DPU frame-done timeout/enc35；UBWC HBB/配置；apps_smmu stale-TLB（device_reset 有 TLBI）；gamma/PCC LUT 未重写（resume 的 needs_modeset 会重写）；PSR/DSC 未启用；DPU runtime_resume 范围；等。
- 自动化 120+ 次 s2idle（RTC、电源键模拟、鼠标重绘）未再复现；缺条纹发生时的状态。

## 2. 社区/上游调研 — A 型（NVT touch）

### 2.1 上游主线现状
- 主线 `drivers/input/touchscreen/novatek-nvt-ts.c` 存在（Hans de Goede），支持 `novatek,nt11205-ts`、`novatek,nt36672a-ts`；**没有** `novatek,nt36523-ts`。
- 2020/2023/2024 三套独立 `nt36xxx` 驱动均仍未合入；2026-12 有 Qianhui Xu 的 **[v5, 0/7] novatek-nvt-ts** 在审系列：
  transport ops 抽象、拆 core、SPI 总线、NT36536 解码、no-flash firmware download。
  （[v5 series](https://patchwork.kernel.org/series/1229165)、[v4 2/7](https://lkml.iu.edu/2612.0/03984.html)、[v5 7/7 no-flash](https://lkml.iu.edu/2612.0/04527.html)）
- 注意：`drivers/gpu/drm/panel/panel-novatek-nt36523.c` 是 **panel** 驱动，不是触摸。

### 2.2 上游怎么做 resume / reset / 固件（已确认/在审）
- 已合入 mainline `novatek-nvt-ts`：`nvt_ts_suspend()/resume()` 是空桩；电源/复位放 `open/close`（regulator + 可选 `reset-gpios`），**不碰 DRM**。
- 在审 RFC `novatek-nt36672a-spi`（2026-09）：
  - `drm_panel_follower`：`panel_prepared` → cancel 后 `queue_delayed_work(..., 1500 ms)` 的 `fw_reload_work`（**1500ms 只是 delayed work 调度延时，不是硬件 reset/固件完成超时**）；`panel_unpreparing` → cancel；
  - 轮询 reset state 20×10 ms，`buf[1]` 在 0xA0–0xAF 才算 fw running；状态不合法则“firmware boot timeout”；
  - 触摸只走 SPI + panel follower，不调用 DRM panel API。
  - 来源：[RFC 06/10](https://lists.freedesktop.org/archives/dri-devel/2026-September/595821.html)、[LKML 版](https://lkml.iu.edu/2609.1/09981.html)
- 上游规则（准确表述：**生命周期所有权**，并非“导出符号禁止调用”）：
  - DRM modeset 的 atomic/pre_enable/post_disable 链拥有 panel prepare/enable/disable/unprepare 的生命周期；**从无 atomic 状态、无 prepare/enable 配对的 touch recovery work 反向调用 drm_panel_* 会重入/重复上电序列**。
    commit `c8f67cd1d931f2e61a3456d0122ffdeb90b699f7` 的 message 原文 "Panel drivers shouldn't be calling these functions themselves."
  - `drm_panel_prepare()...` 现返回 void（Dmitry Baryshkov, 2025-04），因为它们本来只能从 atomic 回调链里调用。
  - `drm_panel_follower`（Douglas Anderson, 2023-05）：触摸做 follower，在 panel prepare 之后/unprepare 之前被通知：[link](https://lore.kernel.org/all/20230523122802.3.Icd5f96342d2242051c754364f4bee13ef2b986d4@changeid/)

### 2.3 同类社区报告
- Xiaomi Pad 5 (nabu) `NVT-ts-spi`：resume 后同样 `nvt_check_fw_reset_state ... err retry=11 buf[1]=0x00`，随后 `nvt_update_firmware` 成功；
  作者的规避是 **systemd system-sleep hook：休眠前 modprobe -r nvt_ts_spi，唤醒后重新加载**（等价于 unbind/rebind 触摸设备），而不是动 panel/DSI。
  [link](https://www.cnblogs.com/xvsu/p/19764162)
- 未找到任何上游 commit/issue 把 `NORMAL_RUN` timeout 或 all-0xFD/0xFE 帧定性为“已知固件 bug”。

### 2.4 合规思路（待进一步验证，不是已定方案）
1. 查清 `nvt_check_fw_reset_state` 失败/WDT 的根因：固件状态机？SPI 事务竞态？resume 后上电/复位时序？IRQ 使能时机？——看 mainline / 在审驱动如何做 0xA0–0xAF 轮询与重下。
2. 触摸恢复只在触摸子系统内：reset GPIO/SPI 命令 + 重下固件 + 再检查 NORMAL_RUN；**不再调用 drm_panel_***。
3. 用 `drm_panel_follower`（本机驱动已有）在 panel ready 后重新初始化触摸；可参考 NT36672A RFC 的 `fw_reload_work` 模式。
4. 只有在确实需要重初始化 panel 时，才让 DRM 核心按标准 atomic/DPMS 流程做，不能从 workqueue 裸调。
5. 验收（未来）：故障注入 NVT timeout → 触摸恢复、零 DRM/DSI 错误；不引入超时 hack/guard 碰运气。

## 3. 社区/上游调研 — B 型（无日志色带）

### 3.1 最强候选：C-PHY dual-DSI 两链路相位差（在审补丁，同平台）
- 作者 Jiekai He，**drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI**（v2/v3/v4，2026-12-07/08；**未检索到已合入**，v4 最新）。
- v4 链接：https://lkml.iu.edu/2612.1/00165.html
- 论点：
  - bonded dual-DSI 下，DPU 在 `dpu_encoder_kickoff()` 之后为每个物理 encoder 调 `enable_timing(phys,1)`；
  - C-PHY 没有转发时钟 lane，每条链路各自从数据流恢复时钟，共享 PLL 只锁频率、不锁相位；两个 INTF 各自 start 会随机产生链路间相位差；
  - 症状：一侧垂直模糊但仍 live、另一侧卡旧帧（相位错位）；
  - 补丁仅对 **C-PHY bonded dual-DSI + video mode**：只在 master 启 INTF timing engine（slave 不启）；D-PHY/single 保持原样。
- 作者自述测试平台：**Lenovo TB-9707F (SM8250) + Novatek NT36523 C-PHY bonded dual-DSI video mode**；
  改后 halves 正常、crtc 两个 800×2560 mixer、frame count rising、dmesg 无 DPU error、trace 显示每周期只 master 一次 timing-enable。
- **重要限定**：作者明说 “The intermittent corruption that motivated this change did not reproduce during the test window.” → 没有证明能消除间歇症状；patch 未合入。
- 本机核对（只读）：DTS `mdss_dsi{0,1}_phy { phy-type = <PHY_TYPE_CPHY>; }`、`qcom,dual-dsi-mode; qcom,sync-dual-dsi;`；
  当前树没有该补丁的 `msm_dsi_host_is_cphy`/`dpu_encoder_is_cphy`/`single_start`，`dpu_encoder_phys_vid_handle_post_kickoff` 仍无条件 `enable_timing(phys_enc->hw_intf,1)`。
- 适配性判断：**同 SoC/同板/同 panel/同 dual C-PHY 形态、症状无日志+截图正常+灭屏再亮恢复也一致** → B 型最优先的调研对象。
  需要后续（不是现在）：评估 7.3.10 的回移植接口差异（`msm_host->cphy_mode`/cphy accessor），再决定按上游系列完整回移还是等其合入。

### 3.2 其他相关线索（较弱）
- `drm/msm/dsi/phy: Unprepare iface clock across system suspend`（2026-12-13，`Fixes` 0b3ccb76b95b）：suspend 时 iface clock 仍 prepared → XO 无法关机/深睡；
  与 s2idle 相关但非直接色带（[link](https://lists.freedesktop.org/archives/dri-devel/2026-December/626037.html)）。
- DP/MST 的 s2idle：suspend 未拆链、resume 跳过 link training → hang（[lp515](https://lkml.iu.edu/2611.0/22301.html)）；现象不同，仅供机制类比。
- 已合入 DSPP 相关宽度取整修复（DSC 场景）等，只作参考；本机未启用 DSC。

## 4. 已知问题（仅社区调研，不自行修复）

### 4.1 启动偶发 `geni_i2c 990000.i2c: Timeout abort_m_cmd`
- 之后连带 `cs35l45 … DSP … Failed to write 168 bytes … -110`、`POST_PMU SPK1 DSP1 Preloader event failed: -5`、`watchdog: BUG: soft lockup … [hexagonrpcd]`、`rcu_preempt detected stalls`（照片/console），CPU 卡死。
- 上游在审（2026-07）：`i2c: qcom-geni: use cancel command before abort on transfer timeout` v3 —— 超时先发 cancel，再 abort；不能保证修根因。
  [lkml](https://lkml.iu.edu/2607.2/00173.html)
- cs35l45 -110 视为总线卡死的下游症状（未证实）。

### 4.2 蓝牙 `hci0` timeout（resume 附近）
- 上游有 `Bluetooth: hci_qca: Reprobe QCA6390 after hibernation`（2026-10）：针对 hibernation，作者明确 “Suspend-to-idle is unaffected”；不适用于本机 s2idle。
  [link](https://lore.kernel.org/linux-arm-msm/20261017174310.22484-1-nbryskin@gmail.com)
- 不要在问题归因上混同 ath11k（WiFi）与 Bluetooth（HCI/UART）。
- 目前没有确认的 s2idle 修法。

### 4.3 96k
- 已定案放弃；正式支持 44.1/48 kHz（见 §0）。

## 5. 待办顺序与验收

1. **B 型（最高优先候选）**：先读 v4 补丁 + 对照 7.3.10 代码做适配性分析（不回移植之前先出 diff 计划）。
2. **A 型**：按 §2.4 查根因 + 标准触摸恢复；不得回归到旧 hack。
3. 调研到的“上游在审/未合入”状态需随日期更新；任何回移植前要标注未合入/作者未复现。

## 6. 关键来源（外链）
- C-PHY dual-DSI v4: https://lkml.iu.edu/2612.1/00165.html
- C-PHY v3: https://lkml.iu.edu/2612.1/00072.html ; v2: https://lkml.iu.edu/2612.0/20747.html
- 主线 novatek-nvt-ts / 2026-12 v5: https://patchwork.kernel.org/series/1229165 ; https://lkml.iu.edu/2612.0/03984.html
- NT36536 no-flash fw: https://lkml.iu.edu/2612.0/04527.html
- NT36672A SPI RFC: https://lists.freedesktop.org/archives/dri-devel/2026-September/595821.html
- panel follower: https://lore.kernel.org/all/20230523122802.3.Icd5f96342d2242051c754364f4bee13ef2b986d4@changeid/
- nabu 社区报告: https://www.cnblogs.com/xvsu/p/19764162
- QCOM GENI i2c v3: https://lkml.iu.edu/2607.2/00173.html
- QCA6390 hibernation patch: https://lore.kernel.org/linux-arm-msm/20261017174310.22484-1-nbryskin@gmail.com


## 7. 元宝子代理核验补充（2026-12-26 18:40）

- **C-PHY dual-DSI v4** 一手邮件链接：https://lists.freedesktop.org/archives/dri-devel/2026-December/623910.html （另有 lkml 镜像）。截至 12/26 元宝未检出 v5、Reviewed/Applied、主线 commit；Patchwork 状态有滞后。按“在审、未证实合入”处理。
- 重要限定：作者报告的原症状是“**一半竖向模糊而 live、另一半卡旧帧**”；**没有报告 s2idle resume 触发，也不是横向色带**；作者明确“intermittent corruption did not reproduce during the test window”。→ 只是同机同拓扑、同 C-PHY 相位机理候选，**非确认修复**。
- 修正：`drm_panel_*` 是导出函数，不能写“符号禁止外部调用”。准确问题是生命周期所有权/重入：正常由 DRM atomic 链拥有；touch work 没有 KMS atomic 状态却直接动 panel 会重复/重入。
- 主线 `novatek-nvt-ts` 是 I2C 老驱动，支持 NT11205/NT36672A，**尚未支持 NT36523**；2026-12 v5 系列针对 NT36536/no-flash 并兼容既有族，**没有 NT36523 support**；其 Patchwork 状态可能 Superseded（需再确认，当前仅“在审/状态不定”）。NT36672A SPI RFC 是 SM6125 RFC，不可直接套到 SM8250。
- 其它弱线索：
  - `drm/msm/dsi: ...` DSI AHB clock 在 s2idle 期间仍 enabled 的修复已进 msm-next（commit 5d803e181196，2026-12-12 Applied）；只确认 prepare_count 泄漏，**无画面 corruption 证据**，不能当 B 修复。
  - DSC 1.2 RC table（SM8750，持续 horizontal banding，非 resume 偶发）、slave video interface stop（SM8850，DPMS 后稳定黑屏非色带）均不是同症。
  - 未检索到与本机“SM8250 + s2idle resume 后偶发 + 无 dpu/dsi/panel error + 截图正常 + 灭屏再亮恢复”精确匹配的已合入修复/开放 issue。

## 8. 2026-12-26 19:00 重要更正：C-PHY master-only 补丁已在 7.3.10 树中；新候选 CTL/LM swap

### 8.1 C-PHY 候选不成立（已覆盖）— 看树内 git 才发现

- Linux 7.3.10 基线 (`ea5adf2e9`) **已含 commit `4e895c4f60`**
  “drm/msm/dpu: start only the master INTF timing engine for dual-DSI”（Jiekai He，2026-12-08 14:57 +0800，1 file +2/−1）。
  它把 `dpu_encoder_phys_vid_handle_post_kickoff()` 改为 `if (dpu_encoder_phys_vid_is_master(phys_enc)) enable_timing(...)`。
- 该 commit 就是我们之前调研到的 v2–v4 系列的**更早版本**：v4 只是把范围**收窄到 C-PHY**、并恢复 D-PHY 两个 engine 都启（`single_start` 条件）。
  对本机 C-PHY：v4 的行为与树里现有 `if (is_master)` **完全相同**。
- 15:05 与 17:07 两次条纹的 #122/#133 都包含这个 commit。**B 型在已含 master-only 的树上仍发生 → C-PHY 的这条不是缺失修复，排除。**
- 教训：调研前先看本机树内已有 commit，不要只看 patchwork。

### 8.2 新候选（中低证据）：`fix CTL/LM swap on color management changes` v5（2026-12-24，在审）

- Beat M. Liechti：[v5 3/4] `drm/msm/dpu: don't reassign resources on color management changes`
  https://lore.kernel.org/dri-devel/20261224-dpu-no-resource-swap-v3-v5-3-986dfb46f037@softbase.tech/
- Bug：`dpu_crtc_atomic_check()` 在只有 `color_mgmt_changed`（非 modeset）时调用 `dpu_crtc_assign_resources()`；
  CTL/LM/DSPP 资源可能被移到另一对，但 active pipeline 没有 disable/enable，硬件仍扫描旧 block →
  花屏、显示 SMMU context fault、vblank/frame-done timeout，需 disable/enable（或重启）。
- 我们 #133 树里：`dpu_crtc_atomic_check` 仍含 `mode_changed || connectors_changed || color_mgmt_changed` 条件；
  无 v5 的 `dpu_crtc_has_dspps` 修复 → 该 bug 存在。（7.3.10 于 12-19 发布，v5 12-24 未进。）
- 与 B 的契合度：**中低**。
  - 契合：无报错 garbage、灭屏再亮恢复；
  - 不契合：需要 `color_mgmt_changed` 的非 modeset commit（目前没证据 resume 后 GNOME 做过）；15:05 没有 display SMMU fault，
    也没有 vblank/frame-done errors；s2idle resume 是 modeset（active_changed）时该路径应走正常重分配、不是此 bug。
  - 下一步（未来）：加 trace/看 resume 后是否有 `color_mgmt_changed` 的 commit；或看 `drm.debug` 中 `dpu_rm_reserve` 是否换 CTL/LM。
- 其它 7.3.10 之后的新系列（供记录）：`drm/msm: fix unbind/rebind of msm_dpu`(v3, 12-21)；MDP5 resume pipes (不适用 DPU)；
  DSC RC table (非同症)。未找到 B 的精确匹配修复。

## 9. 元宝子代理2核验（2026-12-19..26 窗口新修复 / AHB clock / 公开 issue）

- 12/19–12/26 窗口内 **没有确认新合入 mainline/stable 的 DPU/DSI 修复**；列出的都是 in-review。
  - CTL/LM swap v4/v5 确认在 **SM8250 + GNOME（Xiaomi Pad 6）** 复现过，但需 lid/外接屏/color management 变化，日志会有 SMMU fault / vblank / frame-done timeout —— 不是我们 s2idle 后无报错横向色带（提高为“确实适用 SM8250 的低契合候选”）。
  - 其它同窗口：drm/msm unbind/rebind v3、SDM845 bootloader timing、10bpc DSC cmd-mode link clock、vrefresh div0、rework layer mixer allocation…均不适用/不同症。
- `drm/msm/dsi/phy: Unprepare iface clock across system suspend`：是 `0b3ccb76b95b` 把 iface 移到 pm_clk 后，probe 时 clk_prepare 而 pm_clk_suspend 只 clk_disable → prepare_count 泄漏钉住 bi_tcxo（XO 低功耗）；最终 msm-next 修复是 Arpit Saini 的 **5d803e181196**（12-12 Dmitry 确认已入 msm-next；我们 7.3.10 没有）。SM8250 pocknix PR #181 已合入其分支并实测 s2idle 干净。**是功耗/vote 问题，不是像素通路故障；没有 corruption 报告 → 不能算 B 原因**。
- 搜索没有与我们“SM8250 + s2idle resume 后无 DPU/DSI/panel error + 横向色带 + 灭屏再亮恢复”逐项吻合的公开 issue。
  - 最接近：FEX-Emu/FEX #5561（Retroid Pocket5 SM8250 freedreno，wake from sleep/brightness 花屏，无 panel errors，resume systemd 做 double blank/unblank 可恢复）；但只在 Steam/FEX 下、不是横向色带，根因可能不同。
  - 同机 Jiekai He v4：半屏模糊/半屏旧帧，非横向色带，且 4e895c4f60 已在树里。
- 结论：截至 12-26，无确认的 B 修复；CTL/LM v5 是唯一适用 SM8250 的在审候选（低契合），AHB clock 已排除为 B 原因。

### 9.1 7.3.11 stable changelog 核对（2026-12-23 发布）

- 拉取 kernel.org ChangeLog-7.3.11 并 grep `drm/msm/dpu/dsi`：**0 条**，本轮 stable 没有 msm 显示修复可回迁。

## 10. 2026-12-26 19:30 第33轮：A 型根因线索（REK baseline）与下一步诊断

- 历史 timeout 的 `nvt_check_fw_reset_state` 日志：**`buf[1]=0xA1` = RESET_STATE_REK（baseline 标定中）**；
  不是 0xA0（reset）也不是坏值。枚举：0xA0 INIT → 0xA1 REK → 0xA2 REK_FINISH → 0xA3 NORMAL_RUN。
- 早先观察：等 REK(0xA1) 就 `nvt_irq_enable(true)` 会让固件在 baseline 中报告 all-0xFD → WDT；
  改为等 NORMAL_RUN(0xA3) 后 WDT 0。但 **500ms→2s 等待仍偶发卡 A1 超时**（~2.5%）。
- `nvt_ts_resume()`（#135）流程：等 `RESET_STATE_NORMAL_RUN` **之前 IRQ 关闭**；`nvt_update_firmware()` 之后检查；
  若 ret!=0 仅 NVT_ERR，**仍然 `nvt_irq_enable(true)` + `bTouchIsAwake=1` 继续**。
  → 在 baseline 未完成时开 IRQ，固件会 WDT（老观察）。#135 去掉 reinit 后 timeout 了也没有恢复动作。
- **下一步诊断**（不是修法）：做一个 test-only kernel，把 NORMAL_RUN 等待从 2s 拉长到如 20s，并每 2s 记 state，
  看卡 A1 是否只是“baseline 需要更久”、还是永久 stuck（保持 IRQ 关、不要再 reset firmware）。
  若最终到 A3，则后续的合规修复方向是尊重 firmware 的 baseline 等待/不在超时后开 IRQ；
  若一直 A1，则需查为何 baseline 不完成（例如 touch/noise、重复 resume、固件 bug）。
  重复 nvt_ts_resume 是否会在 resume 中多次 re-upload/重置 baseline，也要用日志确认。
