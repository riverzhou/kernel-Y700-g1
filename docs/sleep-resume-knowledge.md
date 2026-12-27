# Y700 (TB-9707F) s2idle 休眠/唤醒 — 知识文档

> 2026-12-27 06:45。**状态：根因未明、未解决；研究阶段。** 本文整合已证实事实、代码调用链、已排除项、覆盖缺口与疑点。
> 当前音频基线 tag `y700-7.3.10-audio-baseline`（kernel #151 `cleanaudio1`）。当前设备 #152 诊断（DSI_CFG）；#154 已 build 未刷。
> 原始研究与历次现场：`docs/sleep-resume-full-research.md`、`docs/sleep-test-plan.md`、`docs/status.md`、`work/incident-*`、`work/dpusamp/*`。

## 1. 现象（用户/现场）

### A 型 — NVT nt36523 触摸 resume 异常
- s2idle resume 后偶发 `nvt_check_fw_reset_state` 等不到 `NORMAL_RUN`。
  - 通常卡在 **A1 (REK baseline)**：timeout 采样 state=0xA1（`66 2B 23 20` 或 `62...`），20s 等待仍不动（#141/#142 实测）。
  - 也有 **A0 (INIT)** timeout：03:11:53 采样 `A0 01 2B 23 20`。
  - 也有 **WDT**：`nvt_ts_work_func: Unknown pen format id 0xFE` → `Recover for fw reset, FD`；11帧全 0xFD/0xFE 触发 `nvt_wdt_fw_recovery`。
- #147 抓到真实 WDT 序列：`DBG WDT frames cnt=11 first=fe fe fe fe fe fe last=fd fd fd fd fd fd dt_ms=12`（#149 为全 FD 11帧/12ms）。
- 不是“等得短”；不是 march 0x3F061 的普通计数（见 §2）。
- 失败后有 WDT 恢复/重下固件；恢复不可靠。

### B 型 — 无日志横向色带
- **s2idle resume 后首次 screen-on 瞬间**出现横向色带，常随后变黑（背光仍亮，dpms On、bl_power=0）。
- **纯灭屏再点亮（DPMS off→on）从未出现条纹**（用户确认）。
- 用户观察：“每次亮屏失败必然有条纹，没有无条纹的纯亮屏失败”。
- 屏幕截图/合成内容正常 → 故障在 scanout→DSI→panel 链路。
- 屏幕灭再亮（再次 modeset）可恢复（多次确认）。
- **纯 B 存在**：#146 第5次03:52 / #148 第3次04:25 等，无任何 NVT/WDT/SMMU/DPU 报错仍然条纹；所以 **B 不依赖 A**。A+B 也经常同现（04:03/04:16/04:37/05:53），可能共享 resume 诱因，但没有因果证据。
- #150 第4次(04:57) 曾“持续条纹、不黑屏、无 WDT/timeout”——形态可不同。

## 2. 已证实的关键证据（时间/数值）

### 2.1 时间顺序（#152 第12次，05:53:25，条纹+黑屏背光亮）
- 05:53:25.386996 `PM: suspend exit`
- 05:53:25.831091/.831289 两路 `DSI_CFG`（= `dsi_ctrl_enable` 末尾，**pre-video**）
- 05:53:25.831428 `panel ... reusing retained power rails...`（在 `nt36523_prepare` 开头）
- 05:53:27.495 NVT `Unknown pen format id 0xFE` → 27.510 `Recover for fw reset, FD`
- **条纹在 screen-on(25.83) 瞬间；WDT 晚 1.68s → WDT 不是瞬间条纹的原因。**
- SMMU context fault 21 条全部在 05:53:01（更早，24s前），不在事件窗口；以前也有同秒同现；非一致。

### 2.2 已验证为“正常”的 probe（故障现场）
| probe | 内容 | 结果 |
|---|---|---|
| #147 DPU blocks | 31 块：ctld0–5,lmd0–5,intfd0–3,ppd0–5,dscd0–3,dsppd0–3,wbd0；20Hz 3s（ctld0,lmd0/1,intfd0–3,ppd0/1）+ 全31一次 diff | 除 SSPP 外正常（见缺口） |
| #148 DSI host status | STATUS0/FIFO/ACK_ERR/TIMEOUT/DLN0_PHY/CLK；`dsi_err_worker=0` | 与正常值一致；无 DSI 报告错误 |
| #149 DSI PHY status | CMN_PHY_STATUS=1 (REFGEN ready), PLL_COMMON_STATUS_ONE=0x22 | 正常 |
| #152 DSI_CFG | 18 个 host config/timing (ctrl,vids,active,total,hsync,vsync,lane,swap,trig,clkout,clk,cphy,tpre,lp,hs,eot) | 与 boot 基线逐字一致（但为 video 之前） |
| #150 TDDI sync | 在 init 末尾补 `page0x2a/0x23=0x0d` | 第4轮仍纯 B 条纹无 WDT；未再证 |
| #146/#147 etc | DPU `dpu error`=0、WARNING=0；DPMS On、bl_power0 

- `DSI_CFG` 在 ctrl_enable（pre_enable 的 power_on）读；**video enable（msm_dsi_host_enable→dsi_op_mode_config true）后没采**。
- DPU `state`/blocks `state=...` 正常；fb id 变化正常。

### 2.3 A 型 firmware/视界
- 固件状态：A0 INIT / A1 REK baseline / A2 REK_FINISH / A3 NORMAL_RUN（公开 nt36xxx）。
- 20s 等仍 A1（#141/#142）→ gate 死等。timeout 关键差异 `0x3F061`：成功 PRE/OK bit2=1（0x04/0x14/0x1c/0x24），timeout=0x00；其余 gp-13C4=0x0D/gp-159E=0/ptr ok 等**成功也一样**。`0x3F061` 是全局模式选择位（`sub_DF1C` 三态），不是已证原因。
- A0 路径：`sub_99C4`（唯一调用者 0x15AC）→写A0→`sub_8F14(0x2C254)`→`sub_49B6(0x51)`→loop `sub_93BC` 读 `0x3F07F` bit4，等不到写 0x55→0x3F04A。**没有固件指令写 0x3F07F**（疑硬件）。但 btst 位序/raw 解读仍有不确定；成功 PRE `0x3F07F`=0x07(bit4=0) 可能不走该路径。
- 0x3F07F/0x3F04A 的 timeout 对比尚未拿到（#145 后未出现 timeout）。
- 上游/社区：NT36523 公共源码没这些 gate 命名；Yuanbao 搜 99degree/Rasenkai/LineageOS 无命中。
- 我们曾试 `nvt_ts_resume` 跳过 firmware upload（0078）→ DPMS/s2idle 均触摸死；已 revert（always upload，见 #99）。所以 **always re-upload** 是当前状态。

### 2.4 已排除/降级的候选（不一定全）
- SMMU 15000000.iommu（WiFi SID0x1c01）context fault：不同 IOMMU domain、不同时且多次没有条纹；不是 B 根因。
- DPU blend/LM stage 混叠误读：实际 lmd0/1 0x20 (stage1) 0x600/0xff0000 正常；差异只是未用 stage2。
- DPU runtime_resume 范围、UBWC HBB/配置、gamma/PCC、PSR/DSC（未启用）、DPU frame-done timeout 等旧结论仍有部分未逐项重验。
- msm_mdss 手写 PM：nabu 后来发现他们 force_suspend overlay 才是 bug、回上游(mdss_pm_suspend)正常；我们就是上游手写版 → 排除 force。
- `#150 TDDI 末尾同步`：第4轮仍 B（无黑/WDT）；未证明有效。
- `dsi_phy: Unprepare iface clock` 新 patch 作者撤回（5d803e181196=#0088 已吸收）；`PLL_SYSTEM_MUXES` 我们已有；`active CTL single-flush` 我们 core_major>=5 已等价。
- `nt36523_reset()` 时序与 vendor `<1 10><0 10><1 10><0 10><1 20>` 一致。
- H/W 视频没关；背光独立（ktz8866）正常。

## 3. 休眠/恢复代码调用链（已读）

### 3.1 suspend 侧
- DPU dev `.prepare = msm_kms_pm_prepare`（msm_kms.c:342）→ `drm_mode_config_helper_suspend`：
  - `drm_atomic_helper_suspend`：`drm_atomic_helper_duplicate_state()` 保存当前 state → `drm_atomic_helper_disable_all()`（disable 提交）→ `mode_config.suspend_state=state`。
- panel disable：`nt36523_disable()` → 两路 `set_display_off` (0x28) → `enter_sleep_mode` (0x10) → msleep70。
- panel unprepare：`reset_gpio=1`；**rails_kept=true → 直接 return**（0064，vddio/vdd/lab/ibb 保留）。
- DPU dev `SET_SYSTEM_SLEEP_PM_OPS(pm_runtime_force_suspend, pm_runtime_force_resume)`；dsi dev 同样。
- DSI PHY `LATE_SYSTEM_SLEEP_PM_OPS(dsi_phy_suspend_late, dsi_phy_resume_early)`：suspend=force_suspend+`dsi_phy_unprepare_ahb_clk`（#0088），resume=prepare ahb+force_resume。
- DSI host runtime suspend 只 `clk_bulk_disable_unprepare(bus_clks)`。
- MSM_MDSS 手写 `mdss_pm_suspend/resume`: if (pm_runtime_suspended(dev)) return0; else runtime_suspend/resume (`msm_mdss_disable/enable` = clk_bulk_disable_unprepare + icc bw0 / icc min + clk_bulk_prepare_enable + UBWC setup).
- `dsi_mgr_bridge_pre_enable`→`dsi_mgr_bridge_power_on`: `dsi_mgr_phy_enable`→`msm_dsi_host_power_on`(master+slave)→`msm_dsi_phy_toggle_resync_fifo`→enable_irq。
- `msm_dsi_host_power_on` 内部：regulators → pm_runtime_get → link_clk set_rate/enable → pinctrl → **dsi_timing_setup → dsi_sw_reset → dsi_ctrl_enable** → `power_on=true`.
- `msm_dsi_host_power_off`: `dsi_ctrl_disable`, pinctrl sleep, link clk disable, pm_put, regulator disable, sfpb off, `power_on=false`.

### 3.2 resume 侧（顺序）
- DPU `.complete=msm_kms_pm_complete` → `drm_mode_config_helper_resume` → `drm_atomic_helper_resume(dev,state)`:
  1. **`drm_mode_config_reset(dev)`** → 调 DPU `dpu_crtc_reset`/`dpu_plane_reset`（重新分配 initial state；只有 resume 走）
  2. `drm_atomic_helper_commit_duplicated_state(state)` → 把 saved new_* 的 old_state 改指现行 state → `drm_atomic_commit` → `msm_atomic_commit_tail`（=标准 helper）→ `commit_modeset_disables`/`commit_planes`/`commit_modeset_enables`
- `drm_atomic_helper_commit_modeset_enables`：
  1. `commit_crtc_enable` → `dpu_crtc_enable`（只 pm_runtime_get、bandwidth_ref、`dpu_encoder_assign_crtc`、`drm_crtc_vblank_on`；**不启 video**）
  2. `commit_encoder_bridge_pre_enable` → bridge chain **reverse**（链 = [dsi bridge→panel bridge]，故 panel first）→ `drm_panel_prepare` → `nt36523_prepare`（reset+init_seq）→ dsi pre_enable(power_on → DSI_CFG)
  3. `commit_encoder_bridge_enable`:
     - first **encoder `atomic_enable`** = `dpu_encoder_virt_atomic_enable` → slave/master ops.enable → `resource_control(KICKOFF)` → `_dpu_encoder_virt_enable_helper` → `dpu_enc->enabled=true`
     - then bridge chain **forward** → dsi bridge enable → `msm_dsi_host_enable` → `dsi_op_mode_config(...,true)` = **真正 video enable（DSI_CTRL_VID_MODE_EN）** → panel bridge enable → `drm_panel_enable` → follower.
- 关键更正：`DSI_CFG` 的 `dsi_ctrl_enable` 是 **pre_enable 里的 msm_dsi_host_power_on** 调用；`msm_dsi_host_enable` 只 `dsi_op_mode_config(true)`（没有打印）。#152 ctrl=0x171 的 bit1(VID_MODE_EN)=0 → 确认 record 是 pre-video。
- `drm_atomic_helper_duplicate_state`: state->duplicated=true，对每个 crtc/plane/connector 走 drm_atomic_get_*_state→驱动 duplicate（kmemdup driver state）。`commit_duplicated_state` 只改 old_state 指针，不重算 flags。`state->duplicated` 只在 connector best_encoder NULL、check_modeset unregistered 两处特殊。→ 没找到丢字段直接证据（要 dump 比）。
- `dpu_encoder_virt_atomic_disable`（:1405）置 `dpu_enc->enabled=false` → suspend 后 runtime_resume 的 `if (!enabled) goto out` 跳过 restore（疑点23排除）。
- `dpu_encoder_virt_runtime_resume`: if enabled → slave/master ops.restore + enable_helper。

### 3.3 touch 侧（panel follower）
- `drm_panel_enable`：panel.enabled=true → 对每个 follower 调 `panel_enabled`。
- `nt36xxx_panel_enabled`（nt36xxx.c:2096）：`ts->panel_on=true`；flush_workqueue；queue_work(resume_work)。
- `nvt_ts_resume`：if bTouchIsAwake return；lock；注释“make sure display reset(RESX) 和 mipi dsi cmds 已发送”；**无条件 nvt_update_firmware()** → `nvt_check_fw_reset_state(NORMAL_RUN)` → 可能等很久/失败 → `nvt_irq_enable` 等。
- `nt36xxx_panel_disabling` → nvt_ts_suspend。
- 观测：screen-on(25.83) 后 1.68s 才 NVT 0xFE/WDT →时间吻合 nvt_resume 超时。

### 3.4 vendor 约束（Y700 vendor DTBO 00.dts NT36523 video panel）
- `qcom,mdss-dsi-lp11-init;`
- `qcom,mdss-dsi-on-command-state = "dsi_lp_mode"`；off = dsi_hs_mode
- `qcom,mdss-dsi-reset-sequence = <01 0a 00 0a 01 0a 00 0a 01 14>`；**我们的 nt36523_reset 完全一致**（GPIO_ACTIVE_LOW：0=high、1=low；10/10/10/10/20 ms）。
- 8.8" 1600x2560 120Hz、3 lanes、C-PHY、RGB888、burst、bllp-pwrmode、lp11-init 等已体现。

## 4. 已排除/已降级（简要）
- SMMU WiFi SID0x1c01 context fault（不同 domain、时有时无、有时更早）→ 不是 B 根因。
- DPU blend/LM stage（之前误读；实际正确）→ 排除。
- DPU error/WARNING＝0；DPMS On/背光正常；页面合成正常。
- 0088 AHB clock 已吸收（5d803e181196）。（之前 iface clock 新 patch 已撤回）
- PLL_SYSTEM_MUXES（我们已有）、DPU active CTL single flush（我们 core_major>=5 已等价）。
- msm_mdss force_suspend（nabu overlay 才是 bug；我们=上游手写）。
- TDDI sync #150（第4轮仍B，未证有效，已 revert）。
- `dsi_phy` references 新 patch 等不是。
- ng `msm_mdss` etc.

## 5. 覆盖矩阵（截至 2026-12-27 06:30）
| 层 | 状态 |
|---|---|
| DPU 31 blocks（ctld/lmd/intfd/ppd/dscd/dsppd/wbd） | **一次故障 diff 正常**；但20Hz只采9个文件 |
| **SSPP（活跃 sspp_8→debugfs sspp/9）** | **仅单次故障 dump（incident-0352）；无正常active对照；未20Hz** |
| DSI host status6 | 正常（#148） |
| DSI host config18（pre-video） | 正常（#152） |
| **DSI config video enable 后** | **未采**（#154 DSI_CFG2 待刷） |
| DSI PHY status2 | 正常（#149） |
| **DSI PHY config/timing/lane** | **未采**（#154 PHY_CFG 待刷） |
| clock rates/parents | 仅早期单次快照；未系统比 |
| regulator(vddio/vdd/lab/ibb) | 未测 |
| DPU top/vbif | 单次 drip dump（vbif部分）；无系统基线 |
| panel reset 时序 | 已比，匹配vendor → 排除 |
| memory/fb 内容 | 未读回 |
| ORDER 实际次序 | #154 ORDER 待刷 |

**SSPP 索引映射（易错）**：SM8250 catalog 名 `sspp_0..3`=VIG0–3(enum1–4)，`sspp_8..11`=DMA0–3(enum9–12)。debugfs 目录名是 enum id → 活跃 plane-0 `sspp_8` = debugfs **sspp/9**。lists 1,2,3,4,9,10,11,12（无5–8 RGB SSPP 非缺）。
incident-0352 state 与 baseline 差：仅 fb id/address、cursor 位置；plane-0 = XR30, modifier0x500000000000001, 1600x2560, stage1, multirect parallel, src0=800x2560+0+0, src1=800x2560+800+0；sspp9 值与之相符（0xa00=2560,0x320=800）。

## 6. 疑点/待读（按优先级）
1. **调序矛盾**：源码上 pre_enable 应 panel_prepare 先于 DSI_CFG（panel bridge 先）；实测日志 DSI_CFG 在 `reusing...` 前0.34ms。需 ORDER 验证；若是真的（resume时 video先于panel准备）极关键。
2. **`drm_mode_config_reset` 后 commit duplicated state**：resume 特有；已读 `duplicate_state`，未发现丢字段；需 dump flags 比对。
3. **DSI config video 后**（#154 DSI_CFG2）是否偏离。
4. **PHY config**（#154 PHY_CFG）是否偏离。
5. **SSPP active 基线**是否正常（先拿正常 active bas）。
6. **DPU top/vbif**、UBWC config。
7. **PM 回调次序/state**：DPU/DSI force suspend-resume、DSI PHY late/early、MSMD MSS hand-written; 实际回调顺序未打印。
8. **时钟/父时钟** resume 后 rates/parents是否正常（dispcc core/PLL, DSI byte/pixel, MDP OPP）。
9. **rail** 保留后 vddio/vdd/lab/ibb 是否一直稳定；regulator summary。
10. **Shio delayed-video patch**改变了顺序：DPU encoder KICKOFF 早于 DSI host video enable（vs 上游 DSI pre_enable 先开video）。这是新疑点（可能影响系统？普通DPMS同样）。
11. vendor s2idle 是否也每次完整 reset+init？mainline每次 resume都是 reset_gpio+init_seq（0x11/0x29）。我们不知道 vendor 的 s2idle 行为，需 vmlinux 反编译对照。
12. `dsi_mgr_bridge_power_on` 每次 toggle resync FIFO；`dsi_sw_reset(stop_video=true)`等。
13. `dpu_encoder` KICKOFF/_enable_helper 与 DSI bridge enable 的先后。
14. **`dpu_crtc_enable`**先于 pre_enable（只 vblank_on,不 video）— 它on的vblank与IRQ有没有 resume异常。
15. **`nvt_ts_resume` 无条件 re-upload firmware**（0078 revert）；WDT后重下。
16. WDT 晚于条纹1.68s → 不是因；但可能共享同一原因。
17. SMMU fault 时序（05:53:01 早24s）非一致 → 弱。
18. async commit path 在 resume 是否启用（duplicated state flags）。
19. `drm_mode_config_reset`→DPU crtc/plane reset（重新分配 state）有没有副作用（缓存/旧plane分配）。
20. `dpu_encoder_virt_runtime_resume` 在 suspend disable 后 enabled=false → skip restore ✅排除。
21. 记忆：`msm_dsi_host_power_on` 里 `regulator_bulk_enable` + `link_clk_set_rate/enable` → `dsi_timing_setup`→`dsi_sw_reset`→`dsi_ctrl_enable`；`msm_dsi_host_enable` → dsi_op_mode_config(true)。
22. panel `nt36523_prepare` 的 init sequence（每次 resume）与 vendor 是否一致（时间/顺序）。
23. (已解) 疑点23 同上 20。

## 7. 整体试验计划（详细 docs/sleep-test-plan.md）
- **T0**：刷 #154 (ORDER) → 正常 boot → 纯 DPMS off→on → 1次 s2idle；比较 ORDER。
- **T1**：正常 active 基线：#154 DSI_CFG2/PHY_CFG + `sspp/9/src_blk` + vbif + clk_summary + regulator_summary + state。
- **T2**：纯 DPMS off→on 对照。
- **T3**：s2idle 逐次（用户配合；20–30轮）；出现条纹立即停手、不重启。
- **T4**：故障现场一次采全套（ORDER/DSI_CFG2/PHY_CFG、SSPP、vbif、clk、regulator、state、dpms、bl_power、suspend_stats）。按与 T1/T2 的差异判定方向。
- 记录：每轮 docs/status.md；工作目录 work/incident-*。

## 8. 诊断 build 状态
- **#152**（设备上）：DSI_CFG 18 regs（pre-video）。UTS 05:48:32，刷 05:49:58。
- **#153 order1**：ORDER printk（已 build，未刷）。
- **#154 order2**：= #153 + `DSI_CFG2`（msm_dsi_host_enable→dsi_op_mode_config(true) 之后）+ `PHY_CFG`（dsi_7nm_phy_enable 末尾；CMN_CTRL0/2-5, LANE_CTRL0/1, PHY_STATUS, PLL_COMMON_STATUS_ONE, PLL_SYSTEM_MUXES, TIMING_CTRL0–13, LN_CFG2(0–4), LN_TX_DCTRL(0–4)）。UTS #154 06:12:38；`boot-y700-7.3.10-order2.img`；**未刷**。
- 正式干净基线：#151 `cleanaudio1`（=#140 edda7648b + 音频0086；tag audio-baseline）。
- 已弃：#150 TDDI sync 候选（#147–150 diag 已从 clean baseline 去掉）。

## 9. 关键路径
- docs/sleep-resume-full-research.md、docs/sleep-test-plan.md、docs/status.md
- docs/nt36523-firmware-notes.md（A型固件逆向）
- work/incident-0553/journal_k.txt（#152 第12次全时序）
- work/incident-0404/{blocks.txt,blocks.diff,state.txt,journal*.txt}（04:03 stripe+WDT）
- work/incident-0352/{dri_dbg_dump.txt,state,journal*.txt}（03:52 pure B）
- work/blockdiag-147/{baseline.txt,baseline-state.txt}
- work/dpusamp/success*.txt（20Hz DPU blocks：success9-149, success3-148, success11 etc）
- work/dpusamp.py（FILES=ctld0,lmd0,lmd1,intfd0-3,ppd0,ppd1）

## 10. 谁触发 s2idle 后的 screen-on？（用户态时序，2026-12-27 06:20 补）

- helper `/usr/local/sbin/y700-screen-toggle.py`：空闲计时/电源键只做屏幕开关；`gnome_screensaver_set(False)` 用 `gdbus` 调 GNOME `org.gnome.ScreenSaver.SetActive(false)` → mutter DPMS off/on。它轮询 `/sys/power/suspend_stats/success`，变化后打 `resume detected (success=N); forcing screen on`，成功后打 `gnome screen saver inactive`、`screen on`。它**不**调 suspend。
- **04:16 #147 第11次（boot -5）**：PM exit 09.301；helper `resume detected` 09.656 → （SetActive(false)） → 高采 sample12 09.687 DPU blocks 上电编程 → `gnome screen saver inactive` 09.692 → `screen on`09.693。sample0–11 (09.33–09.64) blocks 全0 → **resume 后没有自动亮屏**（saved state inactive）→ 这次的 screen-on 是 helper 的普通 DPMS on，仍然条纹。
- **05:53 #152 第12次**：PM exit25.386 → **DSI_CFG 25.831** → helper `resume detected` 25.880 → `screen saver inactive`26.146 → `screen on`26.147。**DSI_CFG 比 helper 早 0.049s** → 这次 screen-on 来自内核 resume 的 `drm_atomic_helper_resume`（saved state active）。
- ⇒ 两条路径都会条纹：
  1) s2idle 后 saved state active → DRM resume 提交即点亮（#152 05:53）
  2) s2idle 后 saved state inactive → helper SetActive(false) 的普通 DPMS on 点亮（#147 04:16），依然条纹。
- ⇒ B 不是“userspace DPMS on 本身”（用户说纯DPMS off→on从不出），而是 **s2idle 系统 resume 后的状态** 导致随后的任何 screen-on 都坏（DRM resume commit 或 resume 后的 DPMS on）。
- 这也是要把 `drm_mode_config_reset`/省电/PHY/DSI等 **s2idle-only** 后效作为重点的原因。
- 注意：下次试验要记录 **该次 s2idle 前屏幕状态（是否已被 idle 熄灭）**，并区分上述两种 screen-on 触发路径；纯 DPMS off→on 对照用同一 helper 方式。

## 11. 更正 §10：05:53 那次不是 DRM resume commit（PM core 时序）

- `suspend_devices_and_enter()`（kernel/power/suspend.c:508）顺序：
  `dpm_suspend_start` → … → **`dpm_resume_end`** → `console_resume_all` → `platform_resume_end` → return →
  `enter_state()` return → `pm_suspend()` 末尾才 `pr_info("suspend exit\n")`（suspend.c:650）。
- `dpm_resume_end` = `dpm_resume` → `dpm_complete`（drivers/base/power/main.c:1371,1329）；`.complete` 回调（DPU→`msm_kms_pm_complete`→`drm_mode_config_helper_resume`）都在 **“PM: suspend exit” 之前**。
- 05:53 现场 **没有**在 25.386(PM exit) 之前出现 DSI_CFG；DSI_CFG 是 **25.831 after PM exit** → 不是 `.complete` 的 DRM resume commit。
- ⇒ `.complete` 时 restored state 是 inactive（suspend 前屏幕已熄/DPMS off）→ 没点亮；25.831 的 screen-on 是 **resume 后用户态的 DPMS-on**（GNOME auto-unblank 或 helper；比 helper 日志 25.880 早 49ms，具体 actor 未知）。
- 04:16 也同理：helper SetActive(false) → DPMS-on 09.687。
- **统一后的理解**：两次（可能所有）s2idle 的 screen-on 都是 **s2idle 后 userspace DPMS-on**，不是 DRM resume commit 自动点亮；“DRM resume 自动点亮也会条纹”的推测撤回。
- 下次试验需记录：**s2idle 前屏幕是否 idle 熄灭 / saved state active or not**；以及在 DSI_CFG 打印 `current->comm` 等 actor 信息（可选）。
- B 的触发条件因此是：**DPMS-on after s2idle**（纯 DPMS-on without s2idle 不出条纹）——是 s2idle 留下的状态。

## 12. 第132轮：DSI PLL save/restore 状态（读码，未发现 s2idle 特有差异）

- `dsi_mgr_bridge_post_disable`（每次 DPMS off）→ `msm_dsi_phy_pll_save_state(phy)` → `dsi_7nm_pll_save_state`：enable_pll_bias → 读 `PLL_OUTDIV_RATE` 低2位、`CMN_CLK_CFG0` bit/pix div、`CMN_CLK_CFG1` DSICLK_SEL → disable_pll_bias；`state_saved=true`。
- `msm_dsi_phy_enable` 成功后（非 slave）→ `msm_dsi_phy_pll_restore_state`（仅 state_saved）→ 写回 outdiv/clk_cfg0/mux → `dsi_pll_7nm_vco_set_rate(vco_current_rate)` → `state_saved=false`。
- s2idle 的顺序（屏幕已 DPMS off 时）：off 时已 save（state_saved=true）→ system suspend（`pm_runtime_force_*`, AHB unprepare）→ resume `.complete` 恢复 inactive state（不 enable PHY）→ 用户 DPMS on → phy enable → restore。
- ⇒ 与普通 DPMS on 的 restore 路径相同，暂未发现 s2idle 特有差异。需在基线/故障中比较 PLL 相关寄存器/状态（PHY_CFG 已含 FPLL muxes等）。

## 13. 第133轮：DPU private/global state 在 resume 的路径 — 不再可疑

- `drm_mode_config_reset()` 文档注释明确：“drm_private_obj structures are expected to be stable across suspend/resume cycles, and drm_mode_config_reset() does not affect these.” → DPU 的 `dpu_global_state`（pingpong/mixer/ctl/sspp 等到 crtc 的分配表）**不被 reset**。
- 但 `drm_atomic_commit(state)`（drm_atomic.c:1854）开头会 **`drm_atomic_check_only(state)`** → 跑 `atomic_check`（dpu_kms atomic_check 会重建）；DPU 代码用 `dpu_kms_get_global_state(s)` → `drm_atomic_get_private_obj_state()` 按需分配/duplicate private state（`dpu_kms_global_duplicate_state` = kmemdup obj->state）。
- ⇒ resume duplicated-state commit 会重新走 check，global state 不缺/会更新；该疑点排除。

## 14. 第134轮：上游对 “delayed video enable” 改动的讨论（Shio cd0333a595 的来源对照）

- 找到 2026-09-11 RFC 09/10 "drm/msm/dsi: separate host link enable from video stream enable"（YİĞİTCAN KAVAKLI）：
  - 理由几乎相同：video mode DSI 的 host enable 在 atomic_pre_enable 就启动 video engine；panel prepare 发送 DCS sleep-out/初始化时并发 video → DMA timeouts(-110)。建议 pre_enable 留 command mode、atomic_enable 开 video。
  - 它新增 `msm_dsi_host_enable_video()`，pre_enable 的 host enable 改成 `dsi_op_mode_config(false,true)`，atomic_enable 调 `enable_video()`。
- Dmitry Baryshkov 回复（09-14）：“I've not seen this kind of issue with the DSI mode panels. Do you have a more exact issue description or a downstream reference? ... This sounds plausible, but I'd like to check it out.”
  → 上游对该改法持怀疑，RFC 未合入。
- 我们树的 ShioUmiusi commit cd0333a595（2026-11-07，“drm/msm/dsi: start video mode after the panel has been initialised”）实现相同思路（移动 `msm_dsi_host_enable` 到 dsi_mgr_bridge_enable；pre_enable 只 power_on）。
- → 这是**本地（非上游）顺序改动**，可能是 B 的可疑点：需在 #154 ORDER 里确认它实际造成的顺序（DPU encoder KICKOFF 早于 DSI video）；不过正常 boot/纯 DPMS 也用它，看是否是 s2idle 状态才放大。

## 15. 第135轮：外部同类候选核对（SM6115 AHB clock / X1 Gamma LUT）

- **SM6115/SM4250 patch** “MDSS register access during runtime resume — garbled compressed scanout after display power cycling，缺 DISPCC AHB clock”：
  - 查我们 `sm8250.dtsi` mdss（4690）：`clocks = <&dispcc DISP_CC_MDSS_AHB_CLK>, <&gcc GCC_DISP_HF_AXI_CLK>, <&gcc GCC_DISP_SF_AXI_CLK>, <&dispcc DISP_CC_MDSS_MDP_CLK>`，`clock-names = "iface","bus","nrt_bus","core"`。
  - **我们已包含 AHB clock（iface）** → 不适用。
- **qcom X1 GAMMA_LUT corruption on DPMS wake**（2026-07，Daniel Blueman）：
  - 现象 purple banding/right half blank after DPMS wake；在 dual-LM panel 时 DSPP_1 registers 间歇无响应；怀疑 LUT SRAM clock / dual block。
  - 我们 state 显示 DSPP 未分配（`#`），没有 gamma LUT 使用；且我们使用 2 LM 但无 DSPP → 大概不适用。记录其“MDSS resume 后部分显示子块无响应”的相似性，留作弱提示。

## 16. 第136轮：两条 2026 DPU 修复核对（resume 带宽 / 频率）

### 16.1 「drm/msm/dpu: compute the CRTC bandwidth from the state being checked」 — 已在 7.3.10
- 2026-10-02 Joonhoe Kim，合入 msm-next **480ba24aa340**（Dmitry applied）。
- 描述：`_dpu_core_perf_calc_bw()` 被传入 new CRTC state，却用 `drm_atomic_crtc_for_each_plane()` 遍历 committed state 的 planes；**CRTC 重新 enable（DPMS on、system resume）时 committed state 没有 planes → bw_ctl=0 → MDP path 没有 average bandwidth vote**，直到后续 commit 动 plane；静态锁屏可能很久都不变 → 欠载/异常。
- 查我们树（7.3.10 原生，git blame ea5adf2e9）：`_dpu_core_perf_calc_bw()` 已经使用 **`drm_atomic_crtc_state_for_each_plane_state(plane, plane_state, state)`** → **修复已在树**，不是缺的。
- 但它提醒：**resume/DPMS-on 时 committed plane state 可能还没有/陈旧**，任何仍用 committed plane 的 perf 计算都值得查。

### 16.2 `_dpu_core_perf_calc_clk()` 仍用 committed plane —— 同类剩余可疑点！
- 代码（dpu_core_perf.c:88-105）：
  `mode_clk = vtotal*hdisplay*vrefresh(state->adjusted_mode)`；
  `drm_atomic_crtc_for_each_plane(plane, crtc) { pstate = to_dpu_plane_state(plane->state); mode_clk=max(pstate->plane_clk,mode_clk); }`
- → resume 时 committed state plane 可能为空/旧（正如 16.1 修的那类），取不到新 state 的 plane_clk，只剩 mode_clk。
- 对我们：只有一个 full-screen plane（1600x2560），plane_clk 可能==mode_clk（或 >?）；需验证 plane_clk 是否比 mode_clk 大（缩放/带宽等）。如能大于，可能算出过低 core_clk → 欠载/条纹。**列为新疑点**（upper priority）；需要看 `dpu_plane` 的 plane_clk 计算、与 mode_clk 比较，并在 #154 的基线/Core clock 看。

### 16.3 「drm/msm/dpu: fix mismatch between power and frequency」 — 不适用
- 2026-01，Yuanjie Yang：旧代码 `dpu_runtime_suspend()` 里 `dev_pm_opp_set_rate(dev,0)` 把 MMCX 降到 MIN_SVS 而 core clock 还高；runtime_resume 会电压/频率不匹配。“instability or system crash”。修法用 min/max OPP vote。
- 查我们树 `dpu_runtime_suspend()`（dpu_kms.c:1434）**并无 dev_pm_opp_set_rate(dev,0)**，只有 `clk_bulk_disable_unprepare` + `icc_set_bw(0,0)`。全 dpu1 里 opp_set_rate 只在 dpu_core_perf.c:397 与 init（1308）。
- → 该补丁针对的旧调用不存在 → 不适用。

### 16.2b calc_clk 疑点自解（同轮）
- `_dpu_plane_calc_clk`：`plane_clk = dst_width * mode->vtotal * fps`（若 src_height>dst_height 再 scale）。我们 plane 有 2 个 parallel multirect rect，每个 dst_width=800 → 每 pipe plane_clk=800*vtotal*fps。
- `mode_clk = mode->vtotal * mode->hdisplay * fps = 1600*vtotal*fps` → max(plane_clk, mode_clk) 总是 mode_clk。
- ⇒ 即使 resume 时 committed plane 为空/旧、plane_clk 取不到，也用 mode_clk（正确）。**本配置下 calc_clk 假说无影响，排除**。

## 17. 第136轮续：DPU pending-flush 状态相关补丁

- **`drm/msm/dpu: clear pending flush state before physical cleanup`**（Saim Shujah，2026-08-26）：
  - 机制：硬件 consumed active-frame CTL flush 但 cached software pending-flush mask 仍留 bits；video-mode disable 在 physical cleanup 前停 timing engine，teardown 把 bits 加到 stale mask；teardown trigger 可能 replay source-pipe bits after timing停 → 留下 one pending，**阻止 re-enable 后第一次 commit**。
  - 补丁 = 在 `dpu_encoder_helper_phys_cleanup()` 的 `ctl->ops.reset(ctl)` 前加 `ctl->ops.clear_pending_flush(ctl)`。
  - 我们树 `dpu_encoder.c:2267` **该调用只有末尾**（trigger_flush/start 之后 line2354），**没有 reset 前 clear** → 7.3.10 的确不含此 patch。
  - 后续：Dmitry 给了 Reviewed-by（09-13），但 09-14 报告它**破坏 sc7180 的数个 IGT**（kms_plane_alpha_blend constant-alpha-max/mid、kms_rotation_crc cursor/primary-rotation-180）→ thread 结束，**未合入**。→ 机制可能相关，但补丁有回归，不盲用。
- **`drm/msm/dpu: clear pending peripheral flush state`**（同作者，08-27，已合 2026-09-14）：
  - 修 `dpu_hw_ctl_clear_pending_flush()` 漏清 `pending_periph_flush_mask` → 后续 peripheral flush 可写 stale interface bits。
  - 我们树 `dpu_hw_ctl.c:113-127` **已有** `ctx->pending_periph_flush_mask = 0;`（line121） → **已在树**。
- → “pending flush state 阻止 re-enable 后首次 commit” 是一个有文本的好假说（与 B 时序高匹配），但可用修复只有被拒的那个；如果后续要试，需要先验证机制/找不破坏 IGT 的方式。列为**高优先待查**。

## 18. 第137轮：Y700 gen5 (SM8850) bonded-DSI split encoder 黑屏 bug — 我们已含“正确修法”

- 2026-09-29 Joonhoe Kim `[PATCH v2] drm/msm/dpu: stop the slave video interfaces before disabling a split encoder`：
  - 设备：**Lenovo Legion Tab Y700 gen5 (TB323FU, SM8850)**, bonded DSI video panel。
  - 机理：`dpu_encoder_virt_atomic_disable()` 逐个 disable phys；master 的 `phys_cleanup()` reset 共享 CTL 时 slave 的 timing engine 还在跑 → source pipe 开始取 slave 下一帧并卡住（SM8850 SSPP_CMN_STATUS 0x10030）。若 MDSS 在 disable 后 **没有 power collapse**（例如 full modeset 一个 commit / DP 等其他 MDSS active user），下一次 enable **全黑、背光亮、CRC0**；CTL reset 也清不掉。
  - 它声称仅 `clear pending flush` patch 不解决（仍 black 3/3）。
- Dmitry 回复：“**Drop.** 更正确的方式照 enable path：在 dpu_encoder_virt_atomic_disable() 里**先 disable slave，再 master**。”
- 查我们 7.3.10：`dpu_encoder.c:1414` 先 `cur_slave->ops.disable`，1417 再 `cur_master->ops.disable` → **已按 Dmitry 的正确顺序**（blame 整树 squash，无法知道具体 commit）。→ 该补丁不适用。
- 但我们配置 `lm[0]=0,ctl[0]=0; lm[1]=1,ctl[1]=0` = split encoder 两 LM/两 interface **共用一个 CTL**，与这一 bug 的结构相同，所以这个失败模型记着（若以后发现 disable 顺序被改/其他路径绕开它，可回来查）。
- 另：该例“MDSS 保持 runtime-active 时复现”提示我们查 **MDSS/DPU runtime PM 在此 s2idle 流程中是否真的 power collapse**（以及 GDSC 是否关闭）。→ 可列为后续静态/测试项。

## 19. 第138轮：MDSS power collapse / GDSC（Y700 gen5 bug 的条件检查）

- `dispcc-sm8250.c:1151 mdss_gdsc`：`pwrsts = PWRSTS_OFF_ON`, `flags = HW_CTRL | RETAIN_FF_ENABLE` → **可掉电**（非 always-on）。
- 当前（#152, 屏幕 DPMS off）：
  - `/sys/bus/platform/devices/ae00000.display-subsystem/power/runtime_status` = suspended
  - `ae01000.display-controller` = suspended
  - `ae90000.displayport-controller` = suspended
  - pm_genpd_summary: `ae01000.display-controller suspended 0 SW`, `ae90000.displayport-controller suspended 0 SW`（未见 mdss gdsc 行，可能 summary 投影不含它）。
- 含义：正常空闲时 MDSS/DPU 都 runtime-suspended → MDSS_GDSC 有机会 collapse；gen5 bug 的“MDSS 保持 runtime-active”条件未必满足。但 **s2idle 过渡瞬间**（disable→DPMS-on）它是否/何时掉电、是否有别的 MDSS user 保持它上电，还未观测。
- 下一步（试验计划里加 T6 读数）：在 s2idle 后、DPMS-on 前后读 `runtime_status` / `pm_genpd_summary`；若 MDSS 在 disable 后仍 active（没 collapse）→ 该 split-encoder 失败模型条件成立（即使我们能修法是 slave-first）。

## 20. 第139轮：若屏幕已 DPMS-off（DPU/DSI 已 runtime-suspended），s2idle 的 PM 回调大多直接跳过

读 `drivers/base/power/runtime.c` 的 `pm_runtime_force_suspend()`（:2020）：
- `pm_runtime_disable(dev);`
- **`if (pm_runtime_status_suspended(dev) || dev->power.needs_force_resume) return 0;`** ← 已 runtime-suspended 的设备**直接返回**，不调 runtime_suspend、不设 needs_force_resume。
- `pm_runtime_force_resume()`（:2082）：`if (!needs_force_resume && (!smart_suspend || status_suspended)) goto out;` → 对已 suspended的 device 走 out，**不调 runtime_resume**。

→ 若 s2idle 前屏幕已 idle DPMS-off（我们已经知道 04:16/05:53 都是这个情况：saved state inactive），那么：
- DPU dev 的 system sleep/pm_runtime_force = **no-op**（不会跑 dpu_runtime_suspend/resume）；
- DSI dev 的 system sleep = no-op（不跑 msm_dsi_runtime_*）；
- `msm_mdss` 的 mdss_pm_suspend/resume 看到 pm_runtime_suspended → return 0（no-op）；
- 只有 DSI PHY 的 `late_suspend/resume_early` 里 `dsi_phy_suspend_late` 仍会 `pm_runtime_force_suspend` + **unprepare AHB clock**（#0088），resume_early 再 prepare+force_resume（其 runtime 回调? 也可能 skip）。
- **主要差异来自** PM core 的 `.prepare/.complete`（DPU device）：`msm_kms_pm_prepare`→`drm_mode_config_helper_suspend`（duplicate inactive state + disable_all）和 `msm_kms_pm_complete`→`drm_mode_config_helper_resume`→**`drm_atomic_helper_resume`: `drm_mode_config_reset(dev)` + commit duplicated state**。
→ 把 s2idle-only 化的可疑点收敛到 **drm_mode_config_reset 之后状态 vs 普通 DPMS on**（以及 PHY AHB prepare/unprepare、其他非显示子系统）。
- 下一步（研究）：`drm_mode_config_reset` 重置后的 state 与 normal DPMS-on 的 old/new state 差异；要 dump `mode_changed/connectors_changed/active_changed` 等 + DPU/DSI state字段（#154 后）。

## 21. 第140轮：**MDP5 的 resume 旧 pipe bug（2026-12-24 v2）→ DPU 同类可能**（新高优先）

- `[PATCH v2] drm/msm/mdp5: Assign new pipes to planes restored on resume`（Erik Peterson, 2026-12-24，仅 MDP5）：
  - 机制：`drm_atomic_helper_suspend()` 提交的 state 把所有 plane disable → **释放其 hardware pipes**（MDP5 global state）。`drm_atomic_helper_resume()` 再提交**挂起前保存的 plane state**，它们**仍指向已释放的 pipes**；plane check “keeps a pipe the plane state already has” → resume 后 plane 从 global state 认为 free 的 pipe 扫描；另一个 plane 可拿到同一 pipe → 下次 suspend 释放非自己的 pipe → WARN/`msm_kms_pm_prepare returns -22`。Nexus5 每次继第二次 suspend 失败。
  - 修法：`state->duplicated` 时从 **current old_plane_state** 取 pipe（suspend 后当前 state 没 pipe）→ 重新分配。
- **DPU 有没有同类**：
  - grep `duplicated` in dpu1 只有无关两处 → **DPU 完全没处理 state->duplicated**。
  - `dpu_plane_atomic_check` 只调 `dpu_plane_atomic_check_nosspp` 并设 `crtc_state->planes_changed`；**真正 SSPP 分配** 在 `dpu_crtc_atomic_check`→`dpu_crtc_assign_resources`（仅当 `mode_changed || connectors_changed || color_mgmt_changed`）→ `dpu_plane_virtual_assign_resources` 先 `pstate->pipe[i].sspp=NULL` 再 `dpu_rm_reserve_sspp`。
  - 如果 resume `drm_atomic_helper_resume` 的 duplicated-state `atomic_check` 里 **`mode_changed` 为 false**，就不会重新分配 → pstate 旧 `pipe.sspp`/multirect/ stage 之类 pointer 可能带着旧（已被 disable_all 释放的）SSPP → 之后 DPMS-on check? (GNOME 那次 commit 应会 mode_changed=true 重新分配?) 
  - **待查**：resume commit 的 crtc_state->mode_changed/connectors_changed/color_mgmt_changed 实际值；以及 DPMS-on 时是否重新 assign。需 dump `state->duplicated` 后 check 的 flags / pstate->pipe.sspp 指针。
  - 注意：我们 04:16/05:53 都是 resume 到 inactive state（屏幕已熄）→ resume commit 可能不 assign（inactive 时 early return）；随后 GNOME DPMS-on 是一个新 commit，可能 mode_changed=true。需要确认。
- 已加 **T7** 到试验计划：dump resume/inactive commit 及之后 DPMS-on 的 `mode_changed/connectors_changed/color_mgmt_changed`、`dpu_plane_state->pipe[i].sspp`、global state 的 sspp_to_crtc。

## 22. 第141轮：DPU duplicate_state 确认复制硬件指针；assign_resources 有 flag 条件

- `dpu_plane_duplicate_state`（dpu_plane.c:1644）：`kmemdup(old_state, sizeof(*old_state))` → **`dpu_plane_state.pipe[].sspp`（硬件 SSPP 指针）/multirect/stage/plane_clk…全部被复制**；`pstate->pending=false`。
- `dpu_crtc_duplicate_state`（dpu_crtc.c:1164）：`kmemdup(old_cstate)` → **`num_mixers`、`mixers[i].hw_lm / lm_ctl / hw_dspp` 指针**也复制。
- `dpu_crtc_assign_resources`（:1436）：`dpu_rm_release(global_state,crtc)` →（if !enable return 0）→ `dpu_rm_reserve` → 写回 cstate->mixers/hw_*、num_mixers。
  - 由 `dpu_crtc_atomic_check` 只在 **`crtc_state->mode_changed || connectors_changed || color_mgmt_changed`** 时调用。
  - 若 resume/DPMS-on 的 check 这些 flag 不置位 → **不 release/re-reserve**，duplicated cstate/pstate 的旧指针（在 `disable_all` 时 global state 已被 release 过）可能 stale → 与 MDP5 bug 同类。
  - 另外 `dpu_crtc_assign_resources` 在 `!crtc_state->enable` 时在 `dpu_rm_release` 后直接 return，**不会把 cstate->num_mixers 清零**（保留 kmemdup 来的值）。这一点的正常/异常语义需 T7 看。
- → 高优先假说保持，T7 直接 dump `crtc_state->mode_changed/connectors_changed/color_mgmt_changed`、`num_mixers`、`mixers[].hw_lm/lm_ctl`、`plane_state.pipe[i].sspp` 来验证（normal active / pure DPMS / post-s2idle DPMS）。
- **#155 order3**（06:46:26）：#154 + `PHY_CFG2`（CMN_CLK_CFG0/1、CMN_LANE_CFG0/1、CMN_RBUF_CTRL），仍未刷。

## 23. 第142轮：disable_all 的 flag 推导（仍是 T7 需实测）

- `drm_atomic_helper_disable_all()`（drm_atomic_helper.c:3560）：对每个 CRTC：`crtc_state->active=false`；`drm_atomic_set_mode_prop_for_crtc(crtc_state, NULL)`；把 connector/plane 从 CRTC 摘掉（`drm_atomic_set_crtc_for_connector/plane(NULL)`）→ `drm_atomic_commit(state)`。
- `drm_atomic_helper_check_modeset()`（:652）：
  - `!drm_mode_equal(old_crtc_state->mode, new_crtc_state->mode)` → `mode_changed=true`
  - `old_crtc_state->enable != new_crtc_state->enable` → `mode_changed=true; connectors_changed=true`
  - `active` 变化 → `active_changed=true`
  → disable_all 的 commit 几乎必然 mode_changed=true → **DPU `dpu_crtc_assign_resources()` 会执行 → `dpu_rm_release()`**（释放该 CRTC 的 SSPP/LM/CTL 等）；若 `!crtc_state->enable` 则 release 后 early-return（**不清 `num_mixers`**，保留 kmemdup 来的旧值）。
- resume `drm_mode_config_reset` 把 crtc state 换成 fresh（mode 空、num_mixers=0）。然后 `commit_duplicated_state(saved inactive state)`；
  - check 时 old=reset state vs new=saved（inactive）→ mode 不等 → **mode_changed=true** → assign_resources 又会跑；若 `enable` 为 false → release 后早退（num_mixers 保留 saved 值? 因为 cstate 是 saved duplicate，num_mixers=old值）。如果 enable=true（DPMS off 可能保持 enable true）→ 会 `dpu_rm_reserve` 重新分配 mixers。
  - 随后 GNOME DPMS-on 的 commit：old = resumed inactive state；new 设置 active/mode；flags 是否 `mode_changed`（还是仅 active_changed）**取决这些字段**：若 active_changed 且 mode 与 old 相等 → DPU check 的 `mode_changed||connectors_changed||color_mgmt_changed` 可能为 false → 不 assign_resources。
- ⇒ 需要 T7 dump（`mode_changed/connectors_changed/color_mgmt_changed/active_changed`、enable/active、num_mixers、mixers/hw 指针）在 resume commit + DPMS-on commit 两处；逻辑推不出来，别猜。

## 24. 当前高优先假设 ↔ 试验 T 编号（2026-12-27 07:00）

| 假设 | 简述 | 对应测点 |
|---|---|---|
| H1 DPU stale hw handle | MDP5 同类：resume duplicated state 的 pipe.sspp / mixers.hw_lm/ctl 指针旧，global 已 release | **T7**（#156 T7_* printk：dup/flags/num_mixers/pointers） |
| H2 pending flush 残留 | software pending_flush_mask 有旧 bit → 首帧 commit 阻塞（补丁因 IGT 回归被拒） | **T5**（要加 print soft mask/CTL_FLUSH） |
| H3 调用顺序异常/video先于panel | 日志里 DSI_CFG 早于 `reusing...`（0.34ms） | **T0**（#156 ORDER） |
| H4 DSI/PHY 配置偏差（post-video / PHY config） | DSI_CFG2 或 PHY CMN_CLK_CFG0/1 (0x11/0x33 master,0x11/0x37 slave)、LANE_CFG、RBUF_CTRL | #156 DSI_CFG2+PHY_CFG/2 |
| H5 SSPP active 管线异常 | 20Hz未覆盖SSPP；无正常active基线 | T1/T4 + debugfs sspp/9 20Hz |
| H6 MDSS/GDSC 没 collapse（Y700 gen5 模型） | 若 MDSS runtime-active across disable → next enable fail | T6 runtime_status/pm_genpd |
| H7 state flags 导致不 reallocate | `mode_changed` vs `active_changed` 决定 assign_resources；num_mixers 残留 | T7 |
| H8 clock/regulator 状态 | clock parents/rates、rails | T1/T4 clock_summary/regulator_summary |

- **#156 order4**（UTS 06:55:30）：= #155 + T7 print（`dpu_crtc_atomic_check` 的 T7_CRTC_PRE/POST + 每个visible plane 的 T7_PLANE id/vis/p0/p1；只在 dup||mc||cc||ac||cmc 时打）。未刷。
- 等第二波元宝子代理结果后，把新线索再加进来。

## 25. #156/#157 诊断 build 汇总（2026-12-27 07:00）
- **#156 order4**（06:55:30）= #155（ORDER + DSI_CFG2 + PHY_CFG + PHY_CFG2）+ **T7**：
  - `dpu_crtc_atomic_check`: T7_CRTC_PRE/POST（dup、mc/cc/ac/cmc、enable/active、num_mixers、mixer0 hw_lm idx/lm_ctl idx）；
  - visible plane loop: `T7_PLANE id=%d vis=%d p0=%px p1=%px`（pipe[0/1].sspp 指针）。
- **#157 order5**（06:59:20）= #156 + **T5**：
  - `dpu_encoder_helper_phys_cleanup`: T5_CLEANUP_IN → T5_CLEANUP_RESET → T5_CLEANUP_PRE_TRIGGER → T5_CLEANUP_AFTER_CLEAR，打印
    pending_flush_mask、pending_intf_flush_mask、pending_wb_flush_mask、pending_cwb_flush_mask、pending_periph_flush_mask、pending_merge_3d_flush_mask、pending_dsc_flush_mask、pending_cdm_flush_mask。
  - `dpu_encoder_virt_atomic_enable`: T5_ENABLE_IN_MASTER（mutex_lock 后）、T5_ENABLE_END_MASTER（enabled=true 后），打印 master ctl 的上述 masks。
- 全部**未刷**；设备 #152。计划集中试验时刷最新 #157（包含以上全部）。

## 26. 第二波元宝子代理（已核一手源）结果整合（2026-12-27 07:05）

- **没有任何已证实的、针对 SM8250 bonded DSI s2idle 后首次 DPMS-on 色带的修复**。
- 仍然最高优先：**DPU saved duplicated state vs dpu_global_state ownership**（MDP5 同类），及 ys 的 `drm_mode_config_reset` 后 flags/handles。
- 新发现相关（DPU stale hardware block pointers 确有其事）：
  - `drm/msm/dpu: clear the DSPP pointer when no DSPP is assigned`（Dmitry, v5 2026-10-24，未合）：`dpu_crtc_assign_resources()` 只在 i<num_dspp 才写 `mixers[i].hw_dspp`；`duplicate_state` kmemdup → 曾用 DSPP 的 CRTC 保留旧 pointer。→ 查我们：`dpu_crtc.c:1488` 也仅 i<num_dspp 赋值，不回 NULL（树无此 patch）；但 **baseline state 未显示已分配 dspp（`dspp=#` 行），当前 mixer[].hw_dspp 未打印** → 这条暂不适用（需 T7 看 mkxer hw_dspp 是否非空）。**这说明 DPU 确有 stale block pointer 类 bug**，支持 H1。
  - `drm/msm/dpu: only reassign resources when the encoder is reprogrammed`（Dmitry v5 10-24，未合）：`color_mgmt_changed` 会 re-reserve 资源，但 `crtc_set_mode()` 仅在 mode/connectors changed 时调 atomic_mode_set → 得到新 CTL 但 `phys->hw_ctl` 仍旧 → flush mask写 old、trigger new，CTL_FLUSH=0 → pipe 不再重编程。我们 B 无 color-mgmt 场景，暂低。
  - `drm/msm/dpu: clear pending flush...` 状态：Patchwork “Under Review” 非正式 Rejected；Dmitry 报 sc7180 4 IGT 回归，无有效 v2 → 未合。
  - `drm/msm/dpu: [...] sc8180x: restore dp_phy_intf_sel on runtime resume`（2026-12-12 msm-next 已收）→ 证明 DPU runtime resume 会漏“hw_init 写一次的寄存器”。我们已查 runtime_resume=clk+VBIF memtypes+encoder restore；对 SM8250 DSI 是类比（可查是否有类似 one-time 寄存器没恢复；但 31 blocks 故障正常，基本排除）。
  - v15 DRM_MODE_ATOMIC_RESET 系列（Maxime，仍未合）：created state num_mixers=0；**patch 原文也承认 disabled CRTC 在 dpu_rm_release 后会把刚释放的 mixers 留在 state 里** → 支持 H1/H7。
  - `drm/msm/dpu: round up the compressed INTF width`（6b93e8b453fa, v7.3.10 已含）只 DSC 相关；compressed INTF width 已 DIV_ROUND_UP。
- 确认：`calc_bw` 480ba24 在树；slave-before-master 在树；AHB 5d803e18 在我们的分支（r6 没有）——**注意 7.3.10 vanilla 没有 AHB/PLL_SYSTEM_MUXES**，我们是本地 backport（0088/0005..）。
- 修订：子代理称 7nm PHY 无 save_pll_state/restore_pll_state，但我们源码 `dsi_phy_7nm.c:1337` 有 `.save_pll_state = dsi_7nm_pll_save_state`（已在读码中读到）→ 以本地源码为准。
- 中文社区：无 TB-9707F 可核实一手报告。
- 新弱线索：`serialize cross-CRTC SSPP reassignment`、`don't reuse an SSPP...`（多 CRTC/virtual plane；我们单 CRTC 不符）。
- 建议 diagnostic dump 还包括 `dpu_global_state` maps：sspp_to_crtc_id / mixer_to_crtc_id / ctl_to_crtc_id / pingpong...；`plane_state.pipe[i].sspp->idx`；`mixers[i].lm_ctl->idx`；`phys->hw_ctl->idx`；`new_perf.bw_ctl/cur_perf.bw_ctl`；`plane_fetch_bw`。
- SSPP 寄存器（SM8250 DPU6，dpu_hw_sspp.c，别用 v13 的 CMN_STATUS）：FETCH_CONFIG 0x48, SRC0..3_ADDR 0x14..0x20, SRC_SIZE 0, OUT_SIZE 0xc, MULTIRECT_OPMODE 0x170, CLK_CTRL 0x330, UBWC_ERROR_STATUS 0x138。**不要用 SM8850 的 SSPP_CMN_STATUS 0x10030/0x10003**。

## 27. 2026-12-27 07:03 T0/T1/T2 实测（#157）

- **T0 ORDER 解消 H3**：boot 顺序实测（07:01:46）：
  `T7_CRTC_PRE(dump0 ...) → T7_CRTC_POST nmix2 → T7_PLANE → ORDER dsi_pre_enable_enter → PHY_CFG/2 ×2 → dsi_ctrl_enable_enter → DSI_CFG ×2 → ORDER panel_prepare_enter → reusing... → panel_prepare_init_ret=0 → T5 ENABLE_IN/END → ORDER dsi_enable_enter → host_enable_enter → DSI_CFG2 ×2 (ctrl=0x173, bit1 VID_MODE_EN=1) → panel enable`
  → **实际就是 dsi pre_enable 先、panel prepare 后**（与我们之前按 chain 逆序的推断相反）。05:53 的 DSI_CFG 早于 reusing… 是**正常顺序**，H3 排除。
- **T1 正常 active 基线**（`work/t1-157.tgz`）：fb=101, plane0 sspp_8 parallel, src0 800x2560, src1 800x2560+800; state color_mgmt_changed=0; sspp9 src_blk `[24000] 0a000320`, `[24010] ...020b7000...`。runtime_status display-subsystem/controller=active, DP= suspended; dpms On bl_power0。
- **T7 boot**：PRE dup=0 mc=1 cc=1 ac=1 cmc=0 en=1 act=1 nmix=0 lm=-1 ctl=-1 → POST nmix=2 lm0=1 ctl0=1 → PLANE id47 vis1 p0=p1=ffff000087049080。
- **T5 boot**：ENABLE_IN_MASTER flush=208c0 intf0 → ENABLE_END_MASTER flush=800208c0 intf6。
- **T2 pure DPMS off→on**（通过 GNOME ScreenSaver.SetActive true/false；07:03:04–06）：
  - off: T7_CRTC_PRE dup=0 mc=1 cc=1 ac=1 cmc=0 **en=0 act=0 nmix=2 lm0=1 ctl0=1** → POST nmix2 lm0=1 ctl0=1（**disable 后 state 保留 mixers**）。
  - T5 cleanup 两次：IN flush=208c0 intf0 → ... → PRE_TRIGGER 808208c0/intf6/m3d1 → AFTER_CLEAR 0；第二次 IN 0 → PRE_TRIGGER 80800000 → AFTER_CLEAR 0。
  - on: T7_CRTC_PRE dup=0 mc=1 cc=1 ac=1 **en=1 act=1 nmix=2** → POST nmix2 lm0=1 ctl0=1；PLANE id47 p0/p1=9080, PLANE id83 (cursor) p0=8e80 p1=0（cursor 出现）。
  - T5 on: ENABLE_IN flush=218c0 intf0 → END flush=800218c0 intf6（注意比 boot 的 208c0 多 0x1000）。
  - T1 vs T2 state diff: 仅 fb id/地址（101→99）、cursor plane(512x512 KMS thread AR24) 等正常差异；sspp9 地址变→ normal。
  - 用户确认纯 DPMS off→on 从不条纹（此前）；本次自动化也未见异常。
- 下一步：T3 s2idle 复现（单次触发，用户按电源键）→ 看 T7 flags/pointer、T5 masks、ORDER 是否与 boot/T2 不同。

## 28. T3 第1次 s2idle（#157，07:03:45 → 07:04:00）：T7/T5 无异常

- 07:03:45.102 PM suspend entry；07:04:00.654 suspend exit；success=1。07:03:21 已 DPMS-off（T7 en0; cleanup flush→0; unprepare; post_disable）。
- resume commit（07:04:00.646）：**crtc95 dup=1 mc=0 cc=0 ac=0 cmc=0 en=0 act=0 nmix=2 lm0=1 ctl0=1**（crtc96/97 dup1 nmix0）→ inactive duplicated state 保留旧 mixers，**且 flags 全0，所以不 assign_resources**。
- 之后 userspace DPMS-on（07:04:01.081）：**dup=0 mc=1 cc=1 ac=1 cmc=0 en=1 act=1 nmix=2** → 与 T2 正常 DPMS-on 的 flags **完全相同** → mode_changed 触发 assign_resources；POST nmix=2 lm0=1 ctl0=1；plane id47 p0/p1 9080，id83 cursor 8e80（同 T2）。
- T5：07:04:01 ENABLE_IN flush=218c0 intf0 → END 800218c0 intf6 → **与 T2 正常 on 完全相同**（与 boot 的 208c0 差 0x1000 是正常差别）。
- PHY/DSI/ORDER 全部同 T2。
- ⇒ 本次（若用户无条纹）没抓到 H1/H7/H2 的直接差异。**仍需问用户是否看到条纹**。

## 29. T4 现场（第4次 s2idle，07:06:54 resume，用户确认条纹→闪黑背光亮）

- 时间：07:06:44.427 entry → 07:06:54.543 exit；screen on 07:06:54.96；07:06:57.464 `nvt_check_fw_reset_state retry=201 buf[1]=0xA1 (66 2B 23 20)` → firmware not NORMAL_RUN；07:06:57.516 `Recover for fw reset, FD`；58.028 WDT all-FD reload。**A 与 B 同轮再次同现**（WDT 在 screen-on 后 ~2.5s）。
- 但该轮 **T7/T5/DSI_CFG2/PHY 全部同正常**（07:06:54.95 on：dup0 mc1 cc1 ac1 en1 act1 nmix2→POST nmix2；PLANE 9080/8e80；T5 218c0→800218c0 intf6；DSI_CFG2 ctrl0x173）。
- T4 现场 dump（`work/incident-0706/`）：
  - state：fb=100，plane0 仍 XR30/modifier UBWC/800x2560×2/sspp8 parallel；diff T1 仅 fb/cursor（同 T2/T3）
  - sspp9：地址随 fb 变；`[240d0] 00046bc0 ... [240e0] 00046373 ... [240f0] ...05a005a0`，与前几轮 normal 一样变动；非配置项（offset 无 DPU6 定义命名，疑似动态 counter）
  - clk_summary diff：只 CPU freq/UFS 等无关；regulator diff：mmc-phy/ufs phy 等非显示；runtime display active 同
  - WARNING/DPU error/SMMU=0；dpms On bl=0
- ⇒ **H1（T7 flags/num_mixers/pipe handles）、H7、H2（pending masks）在本轮没有支持证据**；T7/T5/DSI/PHY 捕获不到这次 B。
- 仍需思考：B 发生时这些寄存器/软件状态都正常 → 可能不是 DPU/DSI 配置、可能是时序/模拟/panel，或我们的探针时机未覆盖。

## 30. success5（第5次 s2idle，正常）SSPP9 20Hz 瞬态基线

- sampler `/tmp/dpusamp2.py` 等待 success 变化，3s 以 ~20Hz 读 SSPP9 src_blk；DPU blocks 路径已不在 #157（#151 回退#147 debugfs）→ blocks 全ERR，只有 SSPP有效。
- 数据 `work/dpusamp2-success5.txt`，135 samples，start t0=1798326619.593256 (07:10:19.593)。
- **transition**：
  - 0–16样本（到 t0+0.36s）：src_blk 全 0（SSPP 未编程/未开）
  - n=17 **t0+0.377s**：`[24000]=0a000320 00000000 00000000 0a000320`（start active），24020 出现 `19001900 00800080` 等 → SSPP active
  - 至 n≈34：`240f0=000f000f 00010303 00000000 00000000`
  - n≈35+0.773s：`240f0`→ `000f000f 00010030`，之后计数器（如 064d/069f…）跳动
  - 其余固定(24030=800277ff… 24040=00000000 40000000...) 同正常 active
- → **正常第5次的 SSPP 瞬态基线**：`success` 变化后 ~0.377s 才 SSPP编程/active；本轮无条纹（用户确认正常唤醒）。
- 下一轮若条纹，比较同样时间线：看 SSPP 是否没编程/慢/错值/中途 stall。

## 31. **第7次 s2idle：纯 B + SSPP 20Hz 正常**（关键阴性）

- 07:14:39.891 PM exit → T7 DPMS-on 40.340（dup0 mc1 cc1 ac1 nmix2）→ T5 ENABLE_IN 40.643（218c0） → …。用户确认 **有条纹、黑屏、亮背光**。
- **纯 B**：本轮 `WDT=0, Recover=0, nvt_check=0, Unhandled context=0, dpu error=0, WARNING=0` → 无 A/WDT。
- success7 sampler：132 samples（`work/dpusamp2-success7.txt`）：
  - t0 后 +0.072s `[24000]=0a000320 … →` SSPP active（success6 +0.083、success5 +0.377）
  - +0.36s `240f0=00010030`，counter 正常跳
  - **首个 active 样本逐字段与 success6 normal 完全相同**（仅 fb 地址不同 020b7000→010b7000）
  - 所有非计数器寄存器与 normal5/6 相同；仅 240d0/e0/f0 的随机 counter 不同
- ⇒ **SSPP 20Hz（源管线）也正常** → H5 排除。
- kmsgrab：能抓帧（`-vf hwdownload,format=x2rgb10 → png`），但 fb 是 UBWC modifier 0x500000000000001，kmsgrab 不解 UBWC，图呈噪声不能作证据（需与正常同法对照才知道）。
- **长 DPMS-off 对照**（重要未测变量）：第7次屏在 suspend 前 idle 已熄，DPMS-off 的累计时长比 T2（仅2s）长很多。07:17 先短 DPMS 恢复（用户之前确认可恢复），然后 **纯 DPMS off 45s → on（无 s2idle，success 仍7）**。待用户视觉确认是否也条纹。
- 若长纯 DPMS 也条纹 ⇒ 不是 s2idle-specific，是“长时间灭屏后首次 on”的路径。若正常 ⇒ 继续 s2idle 方向。

## 32. T4' 第27次 s2idle：条纹 + WDT；**ICC/SSPP 全部同正常**

- 07:31:15.036 PM exit → T7 DPMS-on 15.456（dup0 mc1 cc1 ac1 en1 act1 nmix2）→ T5 15.760（flush208c0）→ 用户确认条纹、黑屏亮背光。
- 07:31:16.827 `Recover for fw reset, FD`；16.831 WDT all-FD reload → **A 同轮**（比 screen-on 晚 ~1.4s）。T7/T5 正常。
- success27 sampler 116 样本：**ICC avg_bw=1270886（非0）**、core_clk 460000000；SSPP n2(t0+0.054s) 0a000320 active，240f0 于 +0.351s 变10030；均同 normal。
- state：fb=100，plane0 sspp8 parallel 800x2560；diff T1 仅 fb/cursor。vbif T4 无 diff。core_irq计数正常增长。
- **无 DSI debugfs**（只有 /sys/kernel/debug/clk/dsi* clk 文件）。
- ⇒ 到目前：DPU blocks(早期)、DPU state、SSPP 20Hz、T7/T5、DSI_CFG2、PHY_CFG、ICC avg_bw、core_clk、vbif、clocks/regulators 在条纹时都正常。**测量手段只剩 PHY/DSI 的“after-enable 瞬态”未覆盖**（需要新的 diagnostic，或devmem）。

## 33. 测试效率讨论（第29次后）
- 现状：每轮需要用户按电源键 + 回一句 → 我探测/记录/调度下一次，约1min/轮；3/29 条纹率约10%。
- 自动循环候选：
  1) 半自动：设备端脚本检测 success 增加 → 等 N 秒（屏幕由 helper 点亮）→ 自动 `systemctl suspend`；用户只需在每次屏幕亮时按电源键唤醒（若出现条纹，立即告知我 stop）。减少聊天往返。
  2) 全自动：用 `/sys/class/rtc/rtc0/wakealarm`（RTC wake，此前 r5 验证过 s2idle RTC 可用）让设备自己醒→隔几秒自动再睡，N 轮无需用户。缺点：B 是纯视觉、数据里无自动标记（纯 B 时 T7/T5/SSPP/ICC 全正常）；需用户在场目视或事后报告看到了几次条纹；且唤醒源不同（RTC vs 电源键）可能影响现象，需先验证。
  3) 提升每轮信息：用 `/dev/mem`（存在，busybox devmem 也在）读 DSI/PHY 寄存器，在 20Hz sampler 里加 after-enable 瞬态；这是目前唯一未覆盖的层。需要找出 dsi phy/ctrl 的 phys base 与 reg offset，验证 /dev/mem 是否允许读（STRICT_DEVMEM）。
- 建议：用 2) 快速多轮（不需要按键）前先小试 RTC 1-2 轮确认无差异；同时用 3) 补最后盲区。需用户同意再做自动循环。

## 34. #158 order6 全量诊断 build + /dev/mem sampler v4（2026-12-27 07:44）

- #158 UTS 07:42:42：在 #157 基础 + **restored e8a064c76 DPU blocks debugfs(31)** + **T8**：
  - T8_GS：`dpu_global_state` map（mixer/ctl/pingpong/sspp/dspp/dsc/cwb/cdm→crtc）
  - T8_PERF：`cstate->new_perf.bw_ctl/max_per_pipe_ib/core_clk_rate`
  - T7_PLANE 现在也打 `bw=%llu clk=%llu`（plane_fetch_bw/plane_clk）
- **/dev/mem**：`CONFIG_STRICT_DEVMEM=n`；busybox devmem 可读；**Python os.pread(/dev/mem) 会 EFAULT**；必须用 mmap（mmap 0x8000 @ 0xae90000，覆盖 DSI0/1+PHY0/1）。
- DSI base 0xae94000 / 0xae96000 (size0x400)；PHY0: cmn0xae94400, lane0xae94600, pll0xae94900；PHY1: 0xae96400/0xae96600/0xae96900 (sizes cmn0x200/lane0x280/pll0x260 from DT).
- DSI regs: 19 cfg offsets + status status0(4),fifo(8),ackerr(64),dln0phyerr(b0),timeout(bc),lanestat(a4),clkstat(11c),errmask(108),intrctrl(10c)；PHY raw blocks via mmap → hex in sampler.
- **dpusamp4.py** (PID3736, started0): 每样本 = 31 blocks(全) + 8 SSPP src_blk(全) + DSI0/1 selected regs + PHY0/1 full cmn/lane/pll raw + ICC mdp avg_bw + core_clk_rate；n%10 加 clk_summary/regulator_summary；结尾 state/interrupts/runtime。
- 07:44 刷 #158 后 `success=0`，blocks 31 文件存在。#158 是 **#157 的诊断超集**，正式基线仍 #151。

## 35. #158 success5（条纹+A）全量数据的首次分析 — 唯一“差异”是采样顺序 artifact

- 数据：58样本，31 blocks+8 SSPP+DSI0/1(修正+4)+PHY0/1 raw+ICC；和 normal success3/4 比。
- 全量 last-sample diff（s5 vs s4）有差异的 block：dsppd0–3、intfd1/2、sspp9。**normal s4 vs s3 也是同一组差异** → 这些是动态/U 未用 LUT/counter，非条纹特异。
- 对齐到 first DSI ctrl=0x173 后，s5-off0 的 ctld0(s5 CTL_TOP=1f00/INTF_ACTIVE0/INTF_MASTER0 vs normal 0/6/2) 看似唯一差异；但 timing: 31-block debugfs 读完要 **28ms**, SSPP1.2ms；T5_ENABLE_END→DSI_CFG2 只 **0.8ms**。
  - sampler 以前顺序 blocks→SSPP→DSI；所以 first-active sample 的 blocks 实际是 ~30ms前的旧值 → normal 恰好 blocks 读发生在 T5 之后。
  - → **ctld0 差异是采样相位 artifact，不是根因证据**。
- 修正 sampler：**DSI 先读 → SSPP → blocks** + `==timing start/dsireads_end/blocks_end/ctrl_late`。重建后再次重跑。
- 其它：DSI_CFG/PHY 值在 active 后同 normal；DSI transition (first173) s5=n7/s3=n7/s4=n5 落在正常变动范围。
- success5 还有 WDT/A 同轮（07:50:02）。

## 36. #158 success14：**纯 B**（无WDT），DSI-first 20Hz 干净对照仍全 normal；起 fast transition sampler

- 07:57:xx 后 success14 条纹（黑屏亮背光），**无 WDT/Recover/SMMU/DPU err/WARNING** → 纯 B（上好 case）。
- DSI-first 对齐 first ctrl=0x173 (s6/s13/s14 都 index7)：
  - 31 blocks+8 SSPP：normals agree but stripe differs 仅 off8 的 sspp/10（动态范围）；**ctld0 在 off0 已与 normal 一致**（artifact 修正有效）。
  - DSI/PHY：s14 与 normal s6/s13 的 DSI全同（off0 timeout/intrctrl 差1样本后消失，读内边界相位）。PHY0 PLL 4 个校准寄存器不同（0x1b8 9e vs95, 0x1c0 7c vs95, 0x1f4 71 vs65, 0x218 9e vs95）；但 **normal success7 的值 9e/7c/65/9e**、success12 有 95/95/5f/95 → 自然波动，不是 stripe特异。
- → 20Hz 全量仍找不到 stripe 特异。下一步 **fast transition sampler**（微秒级）：等 success 变化 2.5s，高频读 24 个关键 reg（DSI0/1 ctrl/status/timeout/intrctrl/clkstat；CTL0 TOP/FLUSH/ACTIVE；SSPP9 size；PHY status/mux/clk），只记变化。地址已用 busybox 验证：CTL0=ae01000+0x1000；SSPP9=ae01000+0x24000（0xae25000）；等。
- 07:59 已启动 fastsamp4 + 调度第15次。

## 37. 事故：第17次 s2idle 后自动重启 — 我们的 fork-probe fast sampler 引入（2026-12-27 08:04）

- 第16次（#158）fastsamp got `code=killed status=7/BUS`：success变化后、DPMS-on前(/T7 27.020 前)读 /dev/mem DPU/DSI MMIO → SIGBUS。
- 第17次改成 fork safe_probe 重试读同样 MMIO → 08:03:53 suspend entry 后没有 exit，08:04:29 重启；pstore空/无panic日志。
- 前16轮无此前因；用户明确以前从未有休眠重启 → **测试代码造成**，非原问题。停止 fork probe。
- 安全替代：DPU block 用 debugfs（ctld0 7008次/s；sampler4已安全16轮）；DSI/PHY /dev/mem从t0读在sampler4过了10+轮（但不确定完全安全）。
- Post-reboot: /tmp tmpfs清空（sampler/logs丢失），success=0，启动仍#158。

## 38. 2026-12-27 08:40:48 #158 b41：**纯 B 条纹（3kHz 捕获）** — 3kHz 时序也无 stripe特异

- 用户确认 b41 条纹/黑屏/亮背光；journal WDT=0, Recover=0, nvt_check=0, dpu error=0 → **纯 B**。
- 数据：`work/dpusamp4-success41.txt` 7.58MB（20Hz 全量，n=54）；`work/fastsamp5-success41.txt` 360KB（3kHz，641 changes）。
- 用户后来说背光又灭、按电源键亮；无再 suspend/重启；success=41。
- 3kHz vs 10个正常轮（1,5,6,10,15,16,20,30,35,40）：
  - ctrl171→173：normal 0.264–0.309s，stripe 0.252s（略短，同量级）
  - CTL ready 提前于 ctrl173：normal {0.000, 0.314–0.497ms}；stripe **0.000ms**，与 normal s5/s6/s10同。
  - T5_ENABLE_END→首DSI_CFG2：stripe 0.366ms；整个 boot 42次 normal 分布 0.025–0.678ms（0.366在中间）。
  - anchor 时 15个DSI/PHY字段完全一致；anchor+0.01/+0.1s 曾见 FIFO/CLK_STATUS差异，但 normal 轮间同样在这些值间波动；解码无 overflow/underflow（FIFO）无 PLL_UNLOCKED。各轮状态直方图同型。
  - → **3kHz 级也无 stripe特异差异**；不再把“CTL 早 0.338ms”当差异（normal 有多轮0ms）。
- 仍待：若数字状态/时序全normal，只剩内容/面板/模拟等。

### 38.1 b41 20Hz 全量对照（b40 normal）
- 对齐 first173（idx12/54）：差异只有 dsppd0-3（未用动态）、intfd1/2计数(±1)、phy0_pll1行(校准)、sspp/9 fb基址+计数器。
- sspp9 [24010] 0x030a3000 亦见 normal s10；正常轮有0x010a3000/0x020a3000/0x030a3000 三种（地址轮换）。计数240d0/e0/f0同属动态。→ 无条纹特异。

## 39. 2026-12-27 08:55–09:00：s2idle 之后**普通 DPMS on 也能出条纹**（重大修正）

- 08:52:00 b42 s2idle 正常退出；08:52:01.7 → T7 DPMS on / T5 / DSI_CFG2 正常；用户确认屏幕正常。
- **08:55:03.198**（正好约3min后）普通 DPMS off（T7 en0 act0；panel_disable/unprepare）——空闲自动熄屏。
- **08:56:22.566** 普通 DPMS on（T7 en1 act1 → T5 22.911 → DSI_CFG2 22.912）→ **用户确认条纹**。此时 succ=42，**没有新的 suspend**。
- 条纹持续到 **08:59:23.158** 又一次空闲自动 DPMS off（约180s后）。09:00:23.445 用户按电源→普通 DPMS on → **这次正常**（用户确认）。
- 即：**s2idle 正常之后的普通 DPMS off→on 也可能条纹，是概率性的**；不是 s2idle→首次 screen-on 专属。之前“纯 DPMS off→on 不出”应限定为“未经历 s2idle/该状态时”。
- 08:56:49 抓到活体快照 `work/live-stripe42.txt`（430KB，26s after on）：与 normal active 稳态比仅动态值差异（DSPD/INTF计数、PLL校准、SSPP地址/计数），DSI ctrl=173；danger=0，safe正常，core_irq正常，core_clk460MHz，无WDT。**即条纹持续期间状态仍 normal**。
- 09:00:23 正常 DPMS-on 已由 watcher 捕获：`work/dpmsfast-watch42.txt`（3kHz，1468 changes，20s）、`work/dpmsfull-watch42.txt`（20Hz全量24.8MB）。首次可在 DPMS-on（非 s2idle）路径取 3kHz。
- 08:56:22 那次条纹 DPMS-on 的 3kHz没有采到（success 没变，原 sampler 不触发）——只有26s后 live快照。09:00 这次是 normal。

## 40. 09:00–09:01 普通 DPMS 多次 on：08:56条纹、09:00正常、09:01主动SetActive正常

- 09:00:23 用户按电源 DPMS on 正常；第一次 watcher 因 sleep bug只到ctrl171（数据无效作transition基线）。
- 09:01:34/09:01:36 通过 GNOME ScreenSaver.SetActive true/false 主动 DPMS off→on；用户确认**正常**。09:01:51 又自动 off。
- 修正后续 watcher 连续采样（无sleep）：`work/dpmsfast-watch42b.txt`（5.18MB，9197 changes，60s）；`work/dpmsfull-watch42b.txt`（63.46MB，459 samples，30s）。**首次完整捕获 normal DPMS-on 3kHz+20Hz**（ctrl173 等齐全）。
- 结论：s2idle 之后，普通 DPMS on 也**概率性**出现条纹（08:56 一次）；09:00/09:01 两次 normal。故 B 并非严格 s2idle 首次亮屏专属。
- `work/dpmsfast-watch42.txt`/`dpmsfull-watch42.txt` 有 bug（检测On后sleep）仅到ctrl171，不再当完整基线。
- 正常 DPMS-on 时序(good capture): ctrl off→0@09:01:34.470 → ctrl171@09:01:35.9186 → ctrl173@09:01:36.2150（差0.2964s，正常范围0.264–0.309）；CTL ready在窗口内。证明watcher工作（含ctrl173等）。

## 41. 2026-12-27 v1–v4 逐行对照（INTF timing engine）
- v1(12-07 20:41 EST)：大改；split_link_en 经 dpu_encoder_helper_split_config→dpu_hw_intf.c 写 INTF_REG_SPLIT_LINK=0x3，command-mode clear；gate is_cphy&&tiles==2&&video&&core>=5；master-only only when split_link_en。
- v2(12-07 22:30 EST)：split_link_en 移到 dpu_hw_intf_timing_params；仍写0x3/clear；msm_dsi_host_is_cphy accessor。
- v3：**删除** INTF_REG_SPLIT_LINK及split_link_en、command clear；只留 single_start(split_role!=SOLO&&is_cphy&&video)→master-only enable_timing；8文件+52−1。
- v4：代码=v3；只改commit text/Fixes tag。（已 web_fetch patchew v4/v3、lkml v2/v1 原文）
- 我们 4e895c4f6(12-08 14:57 CST)：只1文件2+/1−：`if (dpu_encoder_phys_vid_is_master(phys_enc)) enable_timing(...1)`。is_master 对 SOLO=splite_role!=SLAVE=True（不会误禁单链路）。差别：D-PHY dual 我们也会 master-only，v4不；**C-PHY bonded video 上行为完全= v4**。所以后续版本对本案无实质改进，不是漏更新。

## 42. b43 rtwatch（2026-12-27 09:09:55 success43）
- `work/rtwatch-b43.txt`（116KB，1296行，1kHz 左右，2.5s）。起始 DPU/MDSS 均 suspended。
- success 变化后0.04s起 runtime_status 在 resuming/active/suspending/suspended 间**毫秒级反复跳动**（0.04–0.86s），之后到2.5s稳定 active。
- 解读：DPU 每次 drm commit 都 pm_runtime_get/put，GNOME有频繁commit→runtime status 高频跳动，**无法从中单独分辨出 `.complete` 空提交的 get/put**；#1仍未被确认。active_time 持续增也可见。需打点（printk）才能验证。

## 43. 2026-12-27 09:11–09:18 autoloop 成功运行：success44→66（23轮自动 s2idle），无 WDT
- 之前以为 autoloop 没启动：**实际已成功**。通过后台高速 TCP poll 抓到了 succ66 的亮窗；`systemctl stop y700-autoloop` 停掉（原本 cap succ68）。
- `/tmp/y700-autoloop.log` 记录：`alarm=1798334202` 等（`echo +20 > wakealarm` 被内核转成绝对 epoch，RTC 有效）；每轮 `before fold`/`resumed succ`；user 说自动循环期间“中间条纹屏过一次”（无精确时间）。
- 44→66 数据：dpusamp4 success44..66 都在（共66文件1..66），fastsamp5 除25缺失（历史）外都在（65文件）。23轮 WDT/Recover/nvt_check 0 → **无 A 型**。fast44..66 已下载到本地（8.78MB）。
- **status0 的 0x2000/0x2008/0x200b 只是 suspend cutoff**：只出现于轮44/50/52/58/62，恰与 dpusamp4 n 低（45-48 vs 正常~55）重合。例：success58 sample start09:16:45.256，异常时段≈anchor+. ~09:16:47.5；journal T7_CRTC en=0 @09:16:47.497 → PM suspend entry @09:16:47.766 → 采样器被冻结。其余18轮 status0正常。不是 B 特异。
- 记录：用户看见的那次“中间条纹”尚未知道具体轮次（等用户给大概时间或回看）。

## 44. 2026-12-27 用户要求改用 v4：0028 从 early 4e895 更新为官方 v4
- WSL: revert early `4e895c4f6`（commit 58fbc60f1）→ `git am --3way` 官方 v4（新 commit `25b6e178b`）；8 files +52/−1。行为对 C-PHY bonded video 与 early 等价，但范围正确（cphy&&video&&split_role!=SOLO），不再影响 D-PHY。
- `patches/0028-...patch` 替换为 v4 导出；`patches/README` 行 0028 更新为 v4/`25b6e178b`。
- `work/build_final.sh` 全量构建（olddefconfig+dtb+Image）到 `BUILD_RC=0`。**尚未刷机**。devcfg (#158) 诊断树仍带 T7/T5 等（本 rebuild 包含它们）。
- 还需更新 docs 中“early 已足够、无改进”旧表述为“改用官方 v4 以保持 upstream 对齐；效果相同”。

## 45. #159 v4 上 autoloop2：succ1→16 成功；随后未醒（疑似我的高频 SSH 轮询干扰）
- #159 boot后 09:25:06 autoloop2 started succ0→6；后重启从6→16，日志 woke succ7…16每25s 正常，数据完整。
- 09:32:55–58 我在一个长 poll loop 中抓到 succ16 并连续/高频 SSH 多次（每秒数次）；之后端口不再 open，直到09:38仍不可达。
- 推测：高频 SSH 连接使 systemd suspend 被延迟到 alarm 过期后，或者该次 RTC 偶发 failure；两者都可能。**自动循环期间禁止高频 SSH 轮询**。
- 待用户按电源醒后看 /tmp/y700-autoloop2.log: 是否 alarm set 时间/是否 sleep 超越 alarm、systemctl suspend 返回时间等才能确认。
- 备好 autoloop3: 用绝对 epoch now+30 设 alarm 并读回校验，log now/alarm；唤醒后等success变化再sleep5；外部不高频轮询。仍待用户按醒 #159 后看 autoloop2 log 确认是否 alarm过期，再决定用 autoloop3。

## 46. #159(v4) autoloop2 完整31轮（success1→31）完成，数据完整/WDT=0
- 09:39:58 done max rounds, succ31 fail0, WDT/Recover/nvt_check0, WARNING/dpu error0.
- dpusamp4/fastsamp5 success1..31齐全（31文件各），full data已下载 work/v4-*；fast status0 无0x2000异常（新等success→sleep5逻辑有效）。
- autoloop2 8→16 时我误判为“卡住”，实际完整log显示17→31正常每24s；是长poll进程自己卡住不输出，设备一直正常。
- 未观察到用户报告条纹（用户外出吃饭期间）。#159 v4 是否改善B需用户回来观察/更大样本判断。

## 47. #160 rt1 诊断：跳过 inactive commit 的 runtime get/put（succ1→26）
- Patch: msm_atomic.c `msm_atomic_commit_tail`: 计算 old/new CRTC active；只有 need_power（old||new active）才 `enable_commit`(pm get) / `disable_commit`(pm put)；否则打 `RTDBG skip inactive commit runtime get/put mask=%x`。
- #160 UTS 09:44:35；boot后先做1次 RTC s2idle(succ1, 未开sampler) → journal 3条 RTDBG，成功醒。
- 随后 autoloop2 从1→26（sampler覆盖2..26 25轮）：succ26 fail0，WDT0，WARNING0；RTDBG=53（每轮约+2）；dpusamp4 n=54–56 完整；fast lines612–737。数据 rt1-* 已下载 201MB。
- **尚无视觉 ground truth**（用户未看这些轮次）；不能说 B 修复。仅为因果诊断 build，**非正式合规修复**，未把它做成 clean baseline。

## 48. 2026-12-27 10:09–10:18 #160 rt1（skip inactive commit runtime get/put）自动50轮：用户目视 0条纹
- watcher 在最后时刻已切到 autoloop50：start10:09:09 succ32 → end10:18:42 succ82（50轮, RTC ~25s）。
- **用户在场看屏：50轮都没有条纹**（“50轮跑完了，没有条纹屏”）。
- 全程 #160：succ1→82；WDT0，WARNING0，RTDBG=165。第2..82有sampler数据；extrawatch从27起有。
- 统计：历史诱发率模糊（#157 3/29、#158 2/16、#158后reboot14/41等）；若按~1/9，50轮无条纹概率~0.3%. 但用户有过去40轮正常经历，**仍不能定案**；是支持“inactive commit空runtime周期为B因素/根源”的强信号。
- 该 msg_atomic skip 是诊断性改动（无 upstream; 含 pr_err），待清理成候选 fix、并考虑再确认。

## 49. 2026-12-27 10:33 **#161 clean candidate 上仍出现 B** — skip-inactive-commit 不是充分修复
- #161=504871665+v4(809f5847d)+clean skip(3a8387796), no debug prints; boot10:26:05, auto-login river GNOME normal.
- 10:31 manual50c(sleep6) start；10:33:13 **success=8 后用户看到条纹**（用户随后说“又出现条纹了…自动关机了”；自动关机是manual50c 6s后suspend），并非重启。
- 之后用户按 power 到 succ9/10；10:35:29 harness caught succ10、stop manual50c；设备保持醒着。已收 dpusampclean/fastclean/extrawatch success1..10（39.6MB）；WDT0 WARNING0。
- success8 fastclean: ctrl171→173=248.0ms；events1081；status0/fifo/clk 分布与7/9/10同型；extrawatch danger0/safe正常/core_clk460MHz/perf0/hwlog1；runtime_status 的首帧“全active”与别轮相位差，不足信号。
- → **#160 的50轮无条纹不可重复；skip 不是充分修复**。该候选撤销。可能“50轮正常”是运气或 debug printk 的观察者效应。

## 50. #161 clean candidate 之后：success=10 再次条纹（没有新的 s2idle）
- 10:38:50 用户“现在又条纹了”。succ=10（仍10，未增加），dpms=On；journal 自10:35:30之后没有新的 PM suspend entry/exit → **不是新的 s2idle**。
- 已抓 live 快照 `work/live-stripe161.txt`（154KB, 10:39, dpusampclean.sample）：dsi0 ctrl=0x173、status0=8、normal 值；danger MDP=0；core_irq 12/5015/11；无 WDT/WARNING。
- 待用户确认：是否中间空闲自动熄屏→按电源点亮（普通 DPMS on）？若是，与 #158 的“s2idle 后普通 DPMS on 也可条纹”一致；若屏从未熄，则 B 可在非休眠自发出现（更强）。
- 注：#161 clean candidate 于 succ8 (10:33:13) 已有一次条纹；故 skip 候选已经被否。
- **用户确认**（后续）：这次是屏幕自动熄灭后按电源键点亮造成的 → **普通 DPMS on 条纹**（非 s2idle、非纯非休自发）。与 #158 08:56 一致：s2idle 后，后续 DPMS on 也可触发 B。
- => “纯 DPMS off→on 不出”只在没经历s2idle时成立；s2idle 会留下某种持续的易感状态（一直持续到重启？）。

## 51. 2026-12-27 10:39–10:52 #162 h2 候选（reset-under-modeset-lock）50轮半手工测试完成
- #162 = clean #151 + v4(809f5847d) + h2 c52d7f70d: drm_atomic_helper_resume() 把 drm_mode_config_reset() 移到 DRM_MODESET_LOCK_ALL_BEGIN 后（modeset 锁内），基于 #2 假设（reset 无锁 vs IRQ/commit 竞争）。
- 10:42:32 manual50c(sleep6)从 succ0 开始；10:52:12 done 50 rounds succ=50；fail0；WDT0、WARNING0、BUG0。dpusampclean/fastclean/extrawatch 各50份（约200MB）已下载 work/h2-*。
- 用户全程配合按电源（50轮）；截至本记录未见用户报告条纹（待用户明确确认）。若确认无条纹 → h2 50轮暂未复现；#161(no h2) 是8轮内两条纹（succ8 + 后续DPMS on）。
- 仍为候选，不可定案。下一步需考虑更长期验证/对照；#1 skip 候选已被 #161 否定。
- **用户确认（10:53）**：“50次做完了，这次没有条纹”；登录查日志：succ50 fail0、WDT/NVT0、WARNING0/BUG0、dpmsOn，manual50c done/inactive。→ #162 h2 首轮50次无条纹得到目视确认。

## 52. 2026-12-27 11:08 #162 h2 第二轮50轮（succ51→100）完成：累计100轮无条纹
- manual50c 从 succ50→100，11:08:10 succ100、11:08:16 done 50 rounds；fail0、WDT0、WARNING0、BUG0。
- 三sampler各100份；51..100数据下载约197.7MB到 work/h2-*；dpusampclean n93–118、fastclean lines959–1308（完整）。
- **用户确认**（11:10 左右）：“50轮做完了，没有异常。” → #162 h2 下累计100轮无异常/无条纹（succ1→100）。
- 用户方向（新）：GPU/上层正常，直觉问题在**面板**；要求逐行理清面板初始化流程（驱动+固件），逐项核对竞态。

## 53. 2026-12-27 11:20 #162 h2：s2idle 后普通 DPMS on 验证正常
- 100轮后空闲 dpms=Off（11:20:10），用户按电源点亮：gnome screensaver inactive 11:20:34、dpms=On，**succ 仍100（没有新 s2idle）**。
- **用户确认屏正常**。WDT0/WARNING0/BUG0。
- 此路径在 #161（无 h2）曾两次出现条纹（succ8 后首次 screen-on；以及 10:38 空闲 DPMS on）；h2 下现在100轮 s2idle + 该 DPMS-on 路径均无条纹。是 h2 正面的进一步证据（仍非机械论证）。

## 54. 归因严谨性缺口（11:34）
- #161 = clean#151 + v4 + **skip**（无 h2）→ succ8 条纹、之后DPMS-on条纹。
- #162 = clean#151 + v4 + **h2**（无 skip）→ 100轮 s2idle 无条纹 + DPMS-on 正常。
- 两者同时差 **skip 被移除** 与 **h2 被加入** → 不是单变量对照。不能单凭这组对比断言“h2 修了 B”。
- 需要 **ctrl 对照**：clean#151+v4（809f5847d，无 skip 无 h2）作为空白基线，再看能否复现条纹；或 h2+skip 复测。未控制前 h2 只是“很有希望的候选”。

## 55. 2026-12-27 11:30 ctrl1 #163（clean#151+v4，无h2/无skip）单变量对照：succ6 条纹 + WDT
- 用户：“第六次就条纹了，要不就是第七次；条纹了我就没继续开”。
- journal 对齐：PM exit **11:30:11.788（succ6）** → 之后 11:30:13.184 `Unknown pen format id 0xFE (frame 1)`；13.200 `Recover for fw reset, FD`；13.588 `WDT all-0xFD/0xFE frame; reloading firmware`。→ **条纹在succ6，伴随A型WDT（晚1.4s）**（#161 skip时条纹无WDT）。
- 随后 PM exit 11:31:42.5 succ7、11:31:54.6 succ8、11:32:06.0 succ9（用户说条纹后没继续开；可能是我请按一次电源让它醒时多按的3次；需问用户7/8/9屏是否正常）。
- #163 kernel（clean#151+v4, 809f5847d）boot 11:23:31；ctrl1 succ9；WDT=2（两行含WDT?），WARNING0 BUG0。数据1–9已下载 work/ctrl1-*（36.3MB）。
- **单变量对照**：#163（无h2）succ6 条纹+WDT；#162 h2（same base+h2）100轮s2idle无条纹+WDT0 + DPMS-on正常。h2 now 有真正的同基线对照支持。
- **后续确认（11:35）**：用户说 succ7/8/9（11:31:42/11:31:54/11:32:06）这3次唤醒屏幕**都正常**。
- → ctrl1 #163（无h2）在succ6出条纹+B/WDT，之后重启点亮3次正常，符合B型间歇性（重新初始化可恢复）。
- 完整单变量对照：#163(ciean#151+v4) succ6 stripe+WDT；#162(same+h2) 100轮无stripe/WDT0 + DPMS-on正常。#161的skip混淆已不适用。**h2 的因果证据已强（静态机制：锁外reset free/realloc atomic state + 对照复现）**。
- 用户再确认（11:36）：**条纹只出现一次**（succ6）；succ7–9 均正常。→ 对照轮次中只发生一次偶发B + A(WDT)。

## 56. 2026-12-27 11:38 新 clean baseline #164（tag y700-7.3.10-s2idle-baseline）
- baseline = clean#151(504871665)+v4(809f5847d)+h2（ac16bd316，提交信息改为 drm/atomic-helper 风格）；无调试打印（diff grep RTDBG/ORDER/T5/T7/DSI_CFG=0）。
- image `boot-y700-7.3.10-s2idleb1.img` SHA 93c674d3…，UTS #164，boot 11:37:32；gdm/graphical active、river 自登录 tty2。
- 用户确认后刷入并部署 clean samplers + manual50c（succ0→50，sleep6）做最后50次半手工验证；本基线下若完成50轮无条纹，则按用户指示暂时告一段落。

## 57. 2026-12-27 11:41–11:51 新 baseline #164 最后50轮半手工验证完成
- manual50c start 11:41:53 succ0 → 11:51:36 succ50 → 11:51:42 done 50 rounds；fail0、dpmsOn。
- **WDT=0、WARNING=0、BUG=0**；dpusampclean/fastclean/extrawatch 各50份（success1–50全部），dpusampclean n93–116、fastclean lines985–1289（完整）。数据下载约202.7MB到 work/s2idleb1-*。
- 基線 tag `y700-7.3.10-s2idle-baseline` (ac16bd316), build #164, image s2idleb1 SHA 93c674d3…
- 此前的 #162 h2 100轮 + DPMS-on正常；ctrl1 #163 succ6条纹+WDT。新 baseline #164 最终50轮无WDT/警告/数据异常。**待用户确认50轮屏无条纹后按指示暂时告一段落。**

## 58. 2026-12-27 11:51 #164 50轮后：无条纹，但 succ50 出现 A 型 NVT timeout + 黑屏
- 11:51:38.958 `nvt_check_fw_reset_state retry=201 buf[1]=0xA1 0x66 0x2B 0x23 0x20`；`nvt_ts_resume: firmware not NORMAL_RUN (ret=-1)`（A型 timeout，不是WDT；WDT/Recover count0）。
- 用户报告“50轮跑完没条纹”，随后“黑屏了，屏幕点不亮了”。系统仍活：dpms=On、bl_power=0、brightness628、gdm/gnome-shell active、ScreenSaver GetActive=false、session active。
- 11:53:41 我通过 gdbus ScreenSaver SetActive true→false 做软件DPMS off→on：用户确认**屏幕亮了**。11:53:44 panel prepare重新log `reusing retained...`；之后无新的NVT error。11:53:59 dpms又Off（idle屏保重新熄屏）。
- 结论：**B条纹没有出现（h2 50轮）；但A型 NVT timeout 仍复现且伴随黑屏**。软件DPMS重初始化可恢复显示。50轮并非完全无异常。
- 11:53:44 DPMS off→on 重新 prepare 后，到11:54:39无新的NVT错误；NVT IRQ计数483。若NVT再次timeout会有NVT_ERR打印；没有 → 很可能DPMS重初始化同时也成功完成touch resume（待用户摸屏确认）。

## 59. 2026-12-27 B 型结案（用户确认）
- **用户定论：B型已解决；连续150次测试没有异常**（#162 h2 的100轮 s2idle + DPMS-on正常，加上 #164 新baseline的50轮 = 150轮无条纹）。
- 单变量对照：#163 ctrl1（clean#151+v4，无h2/无skip）succ6 出现条纹（伴WDT晚1.4s，之后7–9正常）；#162（同基线+h2）100轮无条纹/WDT0；#164（同+h2 baseline）50轮无条纹。
- 修复：0090/h2 — `drm_atomic_helper_resume()` 把 `drm_mode_config_reset()` 移入 `DRM_MODESET_LOCK_ALL_BEGIN` 锁内；机制为不再在锁外 free/替换 atomic state。
- 新基线 tag `y700-7.3.10-s2idle-baseline` (ac16bd316, kernel #164, image s2idleb1 SHA 93c674d3…)。
- **A型仍未解决**；#164 succ50 出现 A1 timeout（详见§58）。后续只做代码/资料/固件逆向研究，不靠现场抓取。

## 60. 2026-12-27 A型静态研究收尾：A1 直接闭包全读，异步清门仍未解释

- **覆盖**：以固件 `sub_9A36` 为根的直接 `jal/ifcall` 闭包共 **201 个 ILM 函数**，本轮补完剩余 **114 个（2210 条指令）**，逐行记录见 `docs/nt36523-firmware-notes.md` 14:xx 节；ILM 全量 958 个里其余不在这条闭包内，不宣称全读。另补读入口 `sub_758→sub_894→sub_15AC→sub_9A36` 和向量表项 `sub_9F6`/`sub_130A`。
- **新关键点**：`sub_9F6`（镜像表项0x15c）和 `sub_130A`（表项0x1c4）是异步向量处理程序，都会 `EFBC` 清 **0x3F403**；`sub_9F6` 先 `DE60(1)` 置邻接 **0x3F060 bit2**、递增0x38D26，再清门。`DE60` 是0x3F060的唯一写者（r0==1置bit2，否则清bit2，同时计数）；0x3F061在ILM只有3处读、无固件写者。故清除逻辑存在，但硬中断是否可达/是否被屏蔽未知——不能再说“没人能清”。
- **先前推断撤回**：正常成功读数是 `0x3F061 bit2=1→DF1C()=2`，`sub_9050` 在DF1C!=0时立即返回，成功不走它；`sub_9176` 也走mode2分支，不能凭 gp13C4=0xD 断言卡9288。`sub_CD24`/`sub_95EE` 的3F403等待也主要是非mode2分支，mode2跳过。A1 timeout 的具体等待行仍未定位。
- **范围仍是假设**：bit2=1 与成功相关、bit2=0 与 timeout 相关，但4次左右成功与少数timeout的样本不能证明因果；bit2 的 TDDI 硬件语义无公开命名。H1（显示侧未就绪→固件走异常分支）仍是工作假设；可能来源：panel init 尾未重写 touch-rate 同步页、resume时固件重下与video时序抢跑、或0x69软复位影响TDDI显示侧。A根因未明、未修复；B结论不变。
- **外部一手资料对照（2026-12-27）**：Google NT36523 驱动/`nt36xxx_mem_map.h`、nabu-touchscreen、kawaaii/nt36xxx 等公开驱动均没有 `0x3F061/62/7F/4A` 的命名；公开驱动 `nvt_check_fw_reset_state()` 对非INIT请求只要读到 `REQ...0xAF` 即成功（我们仍等NORMAL_RUN，且20s仍A1，所以不是把等待时间延长的问题）。同一 NT36523 的 [nabu-display 3189fe6](https://github.com/CFM880/nabu-display/commit/3189fe6d12b24bc060fc4c2561e4c51a66334c83) 报告 reset/power cycle 会丢 DSI touch-sync 页(page0x2a/0x23)，需在 panel init 尾重写，否则 WDT/0xFD storm；[nabu-touchscreen f6e6751](https://github.com/CFM880/nabu-touchscreen/commit/f6e6751e82ac5f536cbbd96bed101c3663ee04e0) 把重下固件放到 panel reset+init 之后，并警告 blanking 时 WDT recovery 与 panel reset 竞态会停在 bootloader。它们是**同系列不同机型**的代码/注释，可作假设，不能把其频率数值或时序直接套到Y700。NT36672A 的另一份 RFC 更称写0x69可能复位整个TDDI显示侧；我们和厂商NT36523路径都写0x69，因此它单独不是充分解释。公开无 datasheet 正文可读，Black Alps 演讲也无公开 slides/MMIO 表；`0x3F061` 的位义仍未知。

### 60.1 随后从旧日志的事件码精确定位：timeout 停在 `sub_CC18` 的 REK 校准握手

- **纠正 `buf[2]` 的含义**：`buf[0]`是地址回显，`buf[1]=0x2FE60` reset state，**`buf[2]=0x2FE61` 固件事件码**（49B6写），不是无关数据。#141/#164 的 `buf[1]=0xA1, 0x66, 0x2B…` 即最后事件码 **0x66**；此前部分500ms快照只见0x62，可能是较早阶段。
- **唯一写0x66处**：`sub_9176@925c`。顺序为 49B6(06)→…→**49B6(66)→`9262: jal sub_CC18`→返回后必达927e:49B6(68)**。因此20s时buf[2]仍为66，说明主固件流程**没从sub_CC18返回**，而不是 “在9A02/1171C/某种泛泛的gate”。这比先前定位具体很多。
- **进入0x66路径时mode2曾成立**：9252须 gpD5FC=1、9258须gp11DA=0；而gp11DA在CA4C里由CADE成功返回才置1且此后不会归零。若11DA=0，则9222/9226要求D5FC=1且`DF1C()==2`才能继续到0x66。故至少9226那次读3F061时bit2=1；timeout后gate读3F061=0，说明bit2可在这段校准期间后掉0，或两次读处于不同阶段。此前“bit2=0让固件一开始走错分支”的简单描述不充分。
- **`sub_CC18`（含被IDA误拆的inline块CC80，需按0xCC18..0xCCCA整段读）**：r7=0..4五轮REK校准；r7<4时F8DA写`0x38D40=3,0x38D41=r7`，r7=4写0。每轮先 `cc6e..cc72` **等`[gp13BC]==0`**；通过后调用2296/CB96等，当0x38D40==3时再 `cc9c..cc9e` **等`[gp13BC]==1`**，且2296为真时还要 `cca6..cca8` **等gp13C4==0xA**；r7=4轮只等13BC=1。五轮完成才E330(0)并返回0。
- 因而20s时卡点只可能是三处之一：**(a) cc70等13BC==0；(b) cc9c等13BC==1；(c) cca8等13C4==0xA**。现有timeout gate仅有gp13C4=0xD、gp159E=0、gp1131=1及13BC指针值，**没有读[0x38D30]/[0x38D31]/38D40/41或PC**，所以静态不能再三选一；无需也不应为此再抓大现场。
- **异步握手线索**：9176置gp13BC=1，CC18内部不清0。向量表0x18c的`sub_10CE`按`3F07F bit4`（93C6）分流到`EF2`或`1058`；两函数在各自前置条件满足时可清gp13BC=0并写gp13C4=0xD。`1058`要求gp157C!=0（仅CADE/D1E8置1）、gp159E=0、13BC/1410=1。`E330/E344/E380`分别改int_mask2 bit23/15/1；若向量从0x150按IRQ号线性映射，三个使能位对应表项`0x18c=10CE`(bit15)、`0x1ac=D50`(bit23)、`0x154=8FC`(bit1)，职责吻合但中断号映射仍待手册证实。`EF2/1058`是否已使能、前置是否满足是下一层未证问题。B结案仍不变，A仍未修复。
- 补读 `sub_1118A`（由状态分发续段 `sub_120B0` 调用）：明确 `E344(1)` → 等13BC==1 → 调95EE → 等13BC==0再==1 → 2296真时等13C4==0xA，与CC18同一套异步握手协议；支持E344使能10CE的映射判断，也说明该协议在多个校准阶段复用。直接调用闭包全读后仍需继续追这些间接回调链。
- 中断使能归属进一步校验：`E380(1)`开启的处理程序`sub_8FC`在结束时自己调用`E380(0)`，坐实`int_mask2 bit1→0x154`；由此bit15→0x18c(10CE)、bit23→0x1ac(D50)的线性映射证据更强。但`D50`及其可达路径只写gp13C4=D、不写gp13BC；CC18开头的`E330(1)`开的是D50，不等于能自清13BC。能清13BC的是10CE→EF2/1058，需另查E344 bit15是否保持使能及分支门槛。`8632→E3AE`仅r7==2时才清mask，不能见到8632就认定全部内部中断被关。
- 掩码失联候选机制（待证）：INIT的8F14在DF1C==2后E344(1)开10CE；9176在924e可能调用90FA→9156→9050→113D0。113D0默认路径的8632(r0=1)不清mask，但其状态9兜底114d4..11518会调用8632(r0=2)，E3AE此时清零int_mask2/3。如果该路径在进入CC18前发生且没有E344(1)重开bit15，CC18只E330(1)重开D50，便等不到10CE清gp13BC。该路径是否由gp123A触发、[0x2C4BE]是否1，旧数据未采；这只是有代码依据的候选，不是已证根因。
- 进一步读入口`sub_98D2/sub_1151C`：98D2返回8时15AC跳过A0→REK，返回1才走9A36。1151C在state3/4且selector1时会E344(1)+E330(1)；在部分state8/9/11只E330(1)；并在116e2有8632(r0=2,r1=0x15,..)清全部mask的分支。因此“进入CC18时bit15一定开着”没有保证，是否重开取决于98D2/1151C所走状态分支。这条初始化/恢复回调层仍未读完，继续为下一步。
- `gp13EC`由`894→8620→DFC6`读`0x3F00E`硬件事件位后赋值：bit8→8,bit1→1,bit3→3,bit2→2,bit4→4,bit0后按bit6/5/7/9/0xA..0xE分别→6/5/7/9/0xA..0xE,bit0xF→0xF；否则读0x3F01A bit1→0x11或0x18。DFC6清相应状态后返回，894存gp13EC再调15AC。因此98D2/1151C的中断使能分支实际由TDDI事件号选择；具体事件语义未公开，旧timeout也未保存3F00E/gp13EC。
- 1151C分支真值：state3/4或6且selector1→E344(1)+E330(1)、ret8；state8 selector2仅event6/9(DF1C2)/17(2296false)直接ret8，其余清mask后ret8；state9/11 selector2先E330再按event6/7/17(2296false)ret8，否则清mask ret8；stateA selector2/3 ret8；其余ret1。ret8会跳过15AC的INIT调用，所以若清mask发生在ret8路径，后续不会再经8F14重开E344；但此路径是否走到REK/CC18以及真实gp13EC值未证。
- 补读7CD8(INIT入口第一段)：它初始化gp13BC→38D30、gp1410→38D31、gp1464→38D32，两个目标字节初值都为2，gp1464状态初值0；gp159E=0,gp1547=1；未见写gp13C4。因此读到的gp13BC指针内容正常并不代表握手完成；9A36写2→9A02→9176写1，若ISR未清0则CC18可卡第一/第二等待。
- 补齐4002/8BD0/81E8：99C4先在DF1C()==2时用4002循环等gp13BC==0（排空上一次异步握手）；条件gp1243=1、gp13C4=A、gp1242=0满足时写C4=D/gp1519=1并调89FE上报。直到13BC非0或r6==2返回。timeout已到A1/event66说明该排空曾成功，不能把全部13BC waits混为一个。8BD0和81E8是初始化包装，内部众多子函数仍未全部读，不能计为已读。
- 90FA的时序关键：到event66的路径在924e会调用90FA(0x2C4BE)。若[2C4BE]==1→9156→9050→113D0，之后90FA在9166..916a还要等gp13BC==0才返回、才写66；若[2C4BE]!=1→9132直接跳916C返回，不经过该等待/掩码链。若flag=1且113D0走r0=2清mask分支，则“90FA刚成功等过13BC清零，CC18紧接着等不到同一门”高度自洽；flag=0则无此链。旧日志未存[2C4BE]/gp123A，故只能列为待核机制。

## 61. 2026-12-27 12:45 回到内核代码核对：主线顺序明确，厂商逻辑有实质差异

- `drm_panel_enable()`在drm_panel.c:270–278先panel->enable/backlight，再调用followers的panel_enabled；Y700 panel funcs只有disable/prepare/unprepare，没有enable。因此正常串行顺序是 prepare(reset+init)→DSI video enable→panel_enable→backlight→`nt36xxx_panel_enabled`→queue resume_work。`nt36xxx_panel_enabled`(nt36xxx.c:2096)先flush event_wq再queue_work；`drm_panel_disable`先followers panel_disabling再panel disable。故当前内核中触摸重传不与panel reset/init抢跑，不能用“加延迟”当解释。完整源码对照见docs/panel-init-race-audit.md §10.1。
- 触摸没有reset-gpios只说明不另行拉线，不代表panel reset不会复位TDDI；`nt36523_unprepare`确实将panel reset拉低，panel follower把它重传放after-init正是正确做法。
- 当前`nvt_ts_resume`(nt36xxx.c:1973)在ts->lock内update firmware→check NORMAL_RUN→失败也只会继续enable IRQ/awake=1/pen、解锁；它没有可用的合规恢复策略。且download ret会被后面check的ret覆盖，失败仍check；这是错误处理事实，不是A根因。
- 厂商vmlinux回调在update成功后只调用`check(0xA1)`且**忽略返回值**，随即enable_irq/awake=1/unlock，再`complete(&tp_completion)`、`nvt_set_charger(usb)`、queue restore command。vendor的check retry INIT11/其他51，接受[req,0xAF]；我们200且等A3。不能退回只等REK（#75已证WDT）。vendor的后续host命令：set_charger写0x50←0x51(未充电)或0x53(充电)，restore_cmd再set_charger并恢复edge reject/game mode；主线驱动完全没有这三项。若校准需要这些host命令，当前“先等A3、后发命令”可能构成依赖锁死；但无证据命令参与REK，只是新的内核对照假设。
- 厂商后续命令具体值：`nvt_edge_reject_set`写0xBA/0xBB/0xBA/0xBC，`nvt_game_mode_set`调nvt_ext_cmd_store(0x79,0/1/2)，都经HOST_CMD，看起来是功能区状态恢复而非REK必需。另一个内核层依赖倒置假设：主线等A3期间host IRQ disabled且没发vendor后续HOST_CMD；若固件REK/A3需要主机中断服务或命令应答，就会互等。vendor A1后即开IRQ/发命令与方向一致；但#75直接提前开IRQ已致WDT，即使存在该依赖也不能简单照搬，需固件host命令/中断服务证据。
- 头文件对齐：头文件EVENT_MAP_HOST_CMD=0x50、SUB_CMD=0x51，vendor set_charger的`0x50←0x51/0x53`确为向EVENT_BUF的HOST_CMD字节写命令。固件里0x2FE50/51有多处读取/处理，尚未把所有0x51/0x53命令追踪到最终分支，不能断言其影响REK。主线缺失厂商这些恢复命令是确定事实，是否促成A型timeout仍待证。
- 搜索固件里的0x51/0x53要区分同名不同物：`sub_40BE..40FE`中0x50→51→52→53是0x2FEF0内部握手状态，不是vendorHOST_CMD处理分支。我们尚未定位固件消费EVENT_BUF.HOST_CMD的异步入口/命令表，因此不能因数值相同把它当作证据；这是下一步kernel↔firmware对照缺口。
- 厂商nvt_cmd_store/ext_cmd_store已反编译：它们set_page(EVENT_BUF|0x50)，写`[0x50,cmd]`/`[0x50,cmd,arg]`，msleep20后从0x50轮询读ack0，最多5次×20ms；set_charger/edge/game恢复都是同步等应答的HOST_CMD事务，不是仅丢缓冲。主线只有pen0x7B写、无ack轮询。协议差异确认，但尚不能证明cmd参与REK。

## 62. 2026-12-27 13:22 无人工干预首次抓到真实A型（#167 adiag2）

- 用户批准诊断和自动测试后，只读TEST-ONLY内核#167跑RTC自醒s2idle，GNOME保持non-blank/panel active，亮度最低1/2047。boot后**第11个周期命中**：cycle1–10 WDT/NVTFAIL0，cycle11 `state=A1,event=0x66,NVTFAIL=1`，8s观察内WDT0；脚本停止并已恢复#164 clean baseline。原始日志`work/adiag2-dmesg.txt`/`adiag2-loop.log`。
- **实际读数（去掉首字节地址回显）**：PRE state=0xA0,event00,gp13BC=2,gp1410=2,gp1464low0,state1,38D40=0,38D41=0,38D43=AD,38D44=B0,gp13C4=D,gp13EC=1,gp123A=0,[2C4BE]=0,gp1131=1,gp159E=0,3F061=04,3F062=0E,3F07F=07,3F00E=0。MID(~1s)与TIMEOUT(~2s)完全相同：**stateA1,event66,gp13BC=0,gp1410=0,gp1464low1,stateD,38D40=3,38D41=1,38D43=CD,38D44=B0,gp13C4=D,gp13EC=1,gp123A=0,[2C4BE]=0,gp1131=1,gp159E=0,3F061=0,3F062=2,3F07F=07,3F00E=0**。FW历史128B读回成功，末记录尾含`02 00 66 9B`。
- **H-MASK的90FA→113D0清mask路径被实测排除**：门控[0x2C4BE]=0且gp123A=0，90FA走直接返回。`gp13BC=0`排除cc70等0。3F061 PRE=04→MID=00证明bit2中途掉下。
- **新关键**：0x38D43是`sub_AC6`专用递增计数；PRE AD→MID CD=+32，MID→TIMEOUT不再增长。AC6入口会置gp13BC=1/gp12F0=1；结合r7=1/38D40=3/13BC=0，最符合 **`cc9c`等gp13BC==1时，置1中断AC6停止或1被清0覆盖**（简称B等待）。若主循环曾在两次采样间看到1并进入cca8等C4A，随后又被清0，也能给出同快照；2s采样不能严格排除。下一步聚焦AC6中断源、约1s后停发原因及其与清0处理器的时序。
- 观察者效应教训：#166曾每轮成功打印16行snapshot，延后IRQ造成一次`Unknown pen format id 0xBE`后的WDT，不是A现场；#167成功路径静默后11轮无WDT，命中才是真timeout。诊断只读snapshot未改超时/状态机；在timeout打印后立即停止测试，避免额外背光循环。
- 由38D43停增推出的强候选：boot默认`int_mask2=0x29C1007C`含bit3/bit5（表项0x15c=9F6、0x164=AC6）等。bit2掉0使9F6条件`DF1C()!=0`成立→它调用`DE60(1)→EFBC→8D04→EFF2→8632(r0=2,r1=0,r2=6,...)`，后者E3AE清空int_mask2/3，关闭AC6/9F6；后面E330/E344只重开bit23/15，永远不重开bit5，于是AC6停增、gp13BC无人置1。此链条时间上与实测吻合。待读gp1324/DE60计数确认9F6是否真执行；根因则转向“谁令3F061 bit2在REK中途掉0”。
- **#168第二次自动抓现场否定了H-9F6**：boot后第4个s2idle命中。新增读数gp1324始终00、DE60计数38D25/26始终00 ⇒ `sub_9F6`未执行。AC6计数PRE B6→MID C4(+14)后停，再次复现“早期运行后停止”。3F00E本次MID/TIMEOUT=0x10(bit4=1)，而上一次为0；3F061仍PRE14(bit2=1)→00；3F060 bit2一直1。说明停止AC6/bit2掉0发生在A0→A1早期主流程或别的异步原因，H-9F6不能解释；继续查该阶段哪些路径能关闭AC6或使3F061状态丢失。#168已停并恢复#164。
- **#169第三次捕获（cycle7）直接证实9F6执行，修正结论为“不止一条子型”**：括号内为PRE→MID→TIMEOUT：gp1324[2C374] 00→01→01；DE60(1)计数38D26 00→01→01；AC6计数gp122D[2C46B]00→0x22(34)→同、38D43 CD→EF→同；8FC计数gp1344 01→2B(43)→同；gp12E4 07→00→00、gp12EC00→01→01。3F061仍14→00，3F06004→04，3F00E00→00。因此#169中9F6 error分支确实执行，支持“DE60→8632(r0=2)可能清mask→AC6/8FC停止”；但#168 gp1324/DE60均为0、AC6同样停，所以9F6不是所有A的唯一必要路径，需解释该差异。三次捕获共有stateA1/event66/13BC0/1410=0/C4D/38D40=3/41=1，实证很稳。设备已恢复#164。
- #168非9F6子型的候选：调用图显示直接向量根只有9F6可达8632；但99C4→8F14在等待DF1C==2的8f2a循环也有8632(r0=2,...)（DF1C短暂≠2时触发），之后bit2恢复即可继续到A1/event66，而AC6已被关。这样可同时解释#168 gp1324=0且AC6停止。#169则由9F6走DE60→8632实证。两者共同点是早期r0=2的8632清中断掩码；差异只在触发者。该#168路径是可达性候选，未有8F14中间trace；不能据此直接宣称已证根因/已批准修复。
- 静态阶段已收敛为可判别但缺值的决策问题，汇总见`docs/a-type-static-decision-table.md`：三处候选等待的判别变量、H-M(host依赖)/H-MASK(10CE掩码失联)/H-DISPLAY三个假设及最小只读诊断集合已列表。没有新运行时值前不再把假设升级为根因；A仍开放。

## 63. 2026-12-27 20:0x A型静态审计新方向（无新试验）

- 原厂 `01.dts`（board-id 0x2010008）的 PM8150L AMOLED 节点是 `qcom,qpnp-amoled-regulator`：`ab@de00`/`ibb@dc00` 带 `qcom,swire-control`、无 `qcom,aod-pd-control`；vendor `qpnp_ab/ibb_regulator_enable/disable` 只改软件标志，`set_mode` 本机只存模式，从不写 0xdc46/0xde46。vendor 的 `dsi_panel_pwr_supply` 四路 vddio/vdd/lab/ibb 中，lab/ibb 是软件 only；真正被每次 suspend/resume power-cycle 的是 **vddio/vdd（RPMH LDO）**，另有 KTZ8866 `lcd_set_bias` + hw_en GPIO 62 的上下电。主线却把 PM8150L 绑到 `qcom,pmi8998-lab-ibb`（直接写 0xdc46/0xde46、读回 poll），r3 的 IBB enable timeout 与此语义错配吻合；r5/0064 `rails_kept` 之后连 vddio/vdd 也不再循环，TDDI 只剩 RESX 复位 + SPI 0x69 软复位。**目前最强的结构性根因候选**（中–强，缺实机因果闭环）。
- 原厂 off-command 是 `0x28 wait10ms → 0x10 wait120ms`；主线是两条命令后 `msleep(70)`。原厂还有 `fps120`（page0x2a/0x23=0x0d、0x26/0x01=0x30）但只在首切 120Hz 发、resume 不重发；主线 init 写 0x26/0x01=0xb0 且不发 fps120（基线差异，优先级低）。KTZ8866 的 `enable-lcd-bias` 属性写固定 0x9F 是错的，不能直接启用；vendor 实际是 0x9c→0x9e/0x98 序列。
- 固件侧更正：`3F042=00` 不能证明无 8632/E3AE（`E48C(0,0)` 也写 0）；`3F040=00` 只能证明 E3AE 未到 e420。`2FEF6=0xEC` 在失败路径（`gp1131=1` → `sub_2296()!=0`）没有固件写者，只能来自硬件/另一核；ILM 唯一写 EC 的是 E3AE 自己的 `sub_2296()==0` 分支。9F6-positive 的 E3AE 等待是 bit2 掉 0 后的次生死锁；9F6-negative 的 AC6/8FC 全停仍可能是某个 ISR（如 10CE 的 mailbox 等待）自旋或硬件中断源停，静态不能唯一判定。`sub_DF1C` 实际 88 个调用点（文本反汇编漏 6 处）。
- HOST_CMD 不能写 0x3F061，也不能从 A1 重新触发 REK（class1 在 A1 入口 r3=0 被忽略；0x23 属 class2 直接不处理）；`2C2F0` bit2 被 class5 修改但全 ILM 无读。故 H-M 依赖倒置进一步降级。
- 已准备候选分支 `y700-a-candidate`（基于 `y700-s2idle-baseline`）：P1 用 fixed always-on 建模 SWIRE lab/ibb 并解绑 qcom-labibb；P2 删除 rails_kept、恢复 vddio/vdd 循环，并把 off 时序改为 10ms+120ms。未刷机、未合并 master；详细见 `docs/a-type-deep-audit-20261227.md` §6。
