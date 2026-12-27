# 休眠/恢复全链路研究 + 疑点清单（2026-12-27，进行中）

> 原则：先把代码读透、疑点列全；**未完成研究前不试验**。试验要等整体计划。

## 0. 已实的结论（有时间证据，不再重复测）

- #147 20Hz DPU blocks（ctld0/lmd0/lmd1/intfd0–3/ppd0/ppd1）：screen-on 前后 3s 正常、无瞬态；`state` 正常。
- #148 DSI host 6 个 raw 状态（STATUS0/FIFO/ACK_ERR/TIMEOUT/DLN0_PHY/CLK）正常；无 dsi_err_worker。
- #149 DSI 7nm PHY 两个 status（CMN_PHY_STATUS=1 REFGEN ready；PLL_COMMON_STATUS_ONE=0x22）正常。
- #152 DSI host 18 个配置/时序寄存器（CTRL/VID_CFG0/1/ACTIVE_H/V/TOTAL/HSYNC/VSYNC_*/LANE_CTRL/SWAP/TRIG/CLKOUT/CLK_CTRL/CPHY/T_CLK_PRE_EXTEND/LP/HS_TIMER/EOT）在故障时与 boot 基线**逐字一致**。
- **时序**：screen-on（DSI_CTRL_ENABLE 完成）即出现条纹；WDT（NVT 0xFE→Recover for fw reset FD）在约 **1.68s 后**。→ WDT 不是瞬时条纹的原因。
- 纯 B 存在（没有 NVT/WDT/SMMU/DPU error 的条纹），所以 B 不依赖 A。
- SMMU 的 21 条 context fault 出现在 05:53:01，早于 05:53:25 的事件窗口；非每次同现。
- 纯 DPMS off→on 以前实测不条纹；以前日志显示它也会触发 panel prepare（docs/status.md:3250）。

## 1. 休眠时发生了什么（suspend 侧）

### 1.1 DRM 顶层：DPU 的 `.prepare = msm_kms_pm_prepare`
`msm_kms_pm_prepare()`（msm_kms.c:342）→ `drm_mode_config_helper_suspend()`：
1. `drm_kms_helper_poll_disable` + `drm_client_dev_suspend`
2. `drm_atomic_helper_suspend()`：
   - `state = drm_atomic_helper_duplicate_state()` 保存当时完整 atomic state
   - `drm_atomic_helper_disable_all()`：以 disable 提交关掉输出 → commit_tail → modeset_disables → bridge/panel disable
3. `dev->mode_config.suspend_state = state` 留着 resume 恢复

### 1.2 suspend 时 panel/DSI 做什么
- `nt36523_disable()`：两路 `mipi_dsi_dcs_set_display_off_multi`（0x28）→ `enter_sleep_mode`（0x10）→ msleep(70)。
- `nt36523_unprepare()`：`reset_gpio = 1`；**rails_kept=true 时直接返回**（vddio/vdd/lab/ibb 保留原样，6.4 patch 0064）。
- DSI `/sys` 对应 platform dev 的系统睡眠回调 = `pm_runtime_force_suspend`（dsi.c:205）。
- DSI PHY：`LATE_SYSTEM_SLEEP_PM_OPS(dsi_phy_suspend_late, dsi_phy_resume_early)`（dsi_phy.c:828）：
  - suspend：`pm_runtime_force_suspend` + `dsi_phy_unprepare_ahb_clk`（#0088 / msm-next 5d803e18）
  - resume：`dsi_phy_prepare_ahb_clk` + `pm_runtime_force_resume`
- DSI host 的 runtime suspend（dsi_host.c:355）只 `clk_bulk_disable_unprepare(bus_clks)`。
- DPU platform dev：`SET_SYSTEM_SLEEP_PM_OPS(pm_runtime_force_suspend, pm_runtime_force_resume)`；runtime suspend/resume 管 `dpu_kms->clocks` 的 prepare_enable、`dpu_vbif_init_memtypes`、`dpu_encoder_virt_runtime_resume`。
- MSM_MDSS 是**手写**回调（msm_mdss.c:453-468）：
  - `mdss_pm_suspend`: if (pm_runtime_suspended) return 0; else `mdss_runtime_suspend` → `msm_mdss_disable`（clk_bulk_disable_unprepare + icc bw=0）
  - `mdss_pm_resume`: 同样 if suspended return 0 else runtime_resume → `msm_mdss_enable`（icc min bw、clk enable、UBWC 初始化）
  - 注意：nabu 的 KNOWN-ISSUES 说他们曾 overlay 成 force_suspend 才出错，后来回上游（手写版）正常 → 该手写版是上游。
- DSI bridge 的 `dsi_mgr_bridge_power_on`（pre_enable 里）：`dsi_mgr_phy_enable`→`msm_dsi_host_power_on`（master+slave）→`msm_dsi_phy_toggle_resync_fifo`→`msm_dsi_host_enable_irq`。

## 2. 恢复时发生了什么（resume 侧）

### 2.1 DPU `.complete = msm_kms_pm_complete`
`msm_kms_pm_complete` → `drm_mode_config_helper_resume` → `drm_atomic_helper_resume(dev, state)`：
1. **`drm_mode_config_reset(dev)`** ← 先把所有 modeset 状态软件 reset
2. `drm_atomic_helper_commit_duplicated_state(state, ctx)`：
   - 把 saved `new_*_state` 的 old_state 指向当前 state，然后 `drm_atomic_commit(state)`
   - → `msm_atomic_commit_tail`（msm_atomic.c:213）→ `drm_atomic_helper_commit_modeset_disables` → `commit_planes` → `drm_atomic_helper_commit_modeset_enables`
3. `commit_modeset_enables()`（drm_atomic_helper.c:1765）顺序：
   - `drm_atomic_helper_commit_crtc_enable(dev,state)`（DPU CRTC enable）
   - `drm_atomic_helper_commit_encoder_bridge_pre_enable` → `drm_atomic_bridge_chain_pre_enable`（**逆序**）
   - `drm_atomic_helper_commit_encoder_bridge_enable` → `drm_atomic_bridge_chain_enable`（**顺序**）
4. bridge chain（由 `drm_bridge_attach` list_add 得到）：`dsi bridge → panel bridge`
   - 逆序 pre_enable ⇒ **应 panel 先**：panel bridge → `drm_panel_prepare` → `nt36523_prepare`（registors if !kept；`nt36523_reset`；init_sequence）
   - 逆序接着 dsi bridge → `dsi_mgr_bridge_pre_enable`（PHY/host power on、resync FIFO、irq；**此处故意不启 video**，ShioUmiusi commit cd0333a595）
   - 顺序 enable ⇒ dsi bridge → `dsi_mgr_bridge_enable` → `msm_dsi_host_enable` → `dsi_op_mode_config(...,true)` = **真正 video mode 使能**（无打印）
   - **更正**：`DSI_CFG` 的打印在 `dsi_ctrl_enable`，它由 **`msm_dsi_host_power_on`**（pre_enable 的 power_on 里）调用（dsi_host.c:2574-2576），不是 `msm_dsi_host_enable`。（host_power_on 里 timing_setup→sw_reset→dsi_ctrl_enable）
   - 然后 panel bridge → `drm_panel_enable`（nt36523 的 funcs 没有 .enable；只负责让 follower 回 call）
5. `drm_atomic_helper_resume` 结束后才 `drm_mode_config_helper_resume` 做 `drm_client_dev_resume` / poll enable。

### 2.2 touch 的 follower
- `drm_panel_enable`：panel->enabled=true → 逐个 follower `panel_enabled`。
- `nt36xxx_panel_enabled`（nt36xxx.c:2096）：`ts->panel_on=true`；`flush_workqueue(event_wq)`；`queue_work(resume_work)`。
- `nvt_ts_resume`（nt36xxx.c:1965 左右）:
  - if bTouchIsAwake return 0；mutex_lock
  - 注释：“please make sure display reset(RESX) sequence and mipi dsi cmds sent before this”
  - `nvt_update_firmware(ts->fw_name)`（无条件）
  - `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)` 可能等 ~若干秒（watchdog / timeout 消息）
  - `nvt_irq_enable`、bTouchIsAwake=1 …
- `nt36xxx_panel_disabling` → `nvt_ts_suspend`。
- 观察到 0xFE frame 和 WDT 在 screen-on 后 1.68s → 时间上吻合 nvt_update_firmware+check 的超时。

## 3. 疑点清单（待研究 / 待验证）

### 高优先（可能与 B 直接相关）
1. **调用顺序矛盾**：按源码应 panel_prepare(有 `reusing...` 日志) 先于 dsi bridge pre_enable 里的 power_on→dsi_ctrl_enable（DSI_CFG），但实测日志 DSI_CFG 在 `reusing...` 之前 ~0.34ms。
   - 可能：`commit_crtc_enable` 先导致部分 DPU 逻辑；CPU 时钟 skew 让日志有时序错觉；或**实际 chain 顺序/DRM helper 行为与认为的不同**；或发生了额外 commit。
   - 若实际真的是“DSI video 先于 panel init”，**这是 resume 特有的方向性线索**（vendor 要求 LP-11 后才 0x11/0x29）。
   - 需要：ORDER printk（#153 已 build 未刷）确认 resume、纯 DPMS 两种路径次序。
2. **`drm_atomic_helper_resume` 调 `drm_mode_config_reset(dev)` 后再 commit duplicated state**：normal DPMS off→on 不经过这个“software reset all states + duplicated state”的路径。需要看各个 `atomic_reset`（DPU CRTC/plane/connector encoder）是否留下与普通状态不同的东西（例如 encoder's `crtc` / split / `pending` 字段、DPU catalog fields）。
3. **`commit_duplicated_state` 的 state 是否完整**：它把 saved `new_*` 的 old_state 改指向当前，但 duplicated state 里的 `self_refresh_active`、`async_flip`、`commit`、`connectors_changed` 等 flags 是否等于正常？某些 buffer/plane 状态或 `fb` 是否 stale？（duplicated state 复制于 disable 之前，应该对，但需逐字段）。
4. **DPU/DSI/PHY/MDSS 系统睡眠 PM 与 runtime PM 的交互/顺序**：DPU & DSI 用 force_suspend/resume；MDSS 用手写 `pm_runtime_suspended` 判断；DSI PHY 有 late/early。**不同驱动的 resume 顺序**（device tree/子父关系）可能使某时钟/电源与普通 DPMS 不同；具体顺序还没打印过。
5. **vendor 是否在 s2idle 重新跑完整 panel reset+init**？我们的 mainline 每次 resume `nt36523_prepare` 都 `reset_gpio` + 全套 init sequence（含 0x11/0x29）；vendor 状态机可能只做 panel-on/息屏点亮。若如此，resume 特有的“完整 init_sequence”可能就是触发条件；需要对照 vendor 驱动/源码（我们只有 vmlinux）。
6. **PHY 配置寄存器**（timing/lane/PLL settings）从未比对过，只比过 2个 PHY status。需要 dump `dsi_7nm_phy_enable` 后的 `CMN_TIMING_CTRL_*`/lane 寄存器。
7. **屏幕亮后（sleep>0）的 DSI/PHY 状态没有采样**：DSI_CFG 是 enable 瞬间读出的，DPU blocks 是20Hz采的是 DPU；DSI host config 可能在之后被改/被某些路径覆盖。需要延迟采样/20Hz debugfs。
8. **`dsi_mgr_bridge_power_on` 里 `msm_dsi_phy_toggle_resync_fifo` 每次 enable 都 toggle** —— 在 resume 反复 toggle 是否可能使 FIFO 不对齐？正常 DPMS 也 toggle；需看状态机和 vendor。
9. **panel 的 48M 时钟/rail 保留**：0064 让 vddio/vdd/lab/ibb 跨 suspend 一直开着；`nt36523_prepare` 不重新 enable。若 suspend 期间某个供电/电流发生变化（掉压）或者寄存器因没断电而保留旧状态，是否存在区别？（是否要对比 regulator voltage/status；但不要乱设置）。
10. **`msm_mdss` 的 UBWCs setup**：resume mdss_enable 会重新 `msm_mdss_6x_setup_ubwc`；normal DPMS 是否也会？如果有差异影响data path?
11. **DPU `dpu_encoder_virt_runtime_resume`** 在 dpu_runtime_resume 会做什么、是否与 normal modeset 有不同的 encoder 状态（frame_done/irq）？
12. **`msm_atomic_commit_tail` 的 async path**：resume commit 的 `can_do_async(state)` 会选择 async 吗？如果 resume commit 走 async/vblank 定时器，可能与正常路径不同。`drm_atomic_helper_resume` 的 duplicated state flags 可能让 async=false? 需要确认。
13. **`commit_modeset_enables` 先 `crtc_enable` 再 bridge pre_enable**：新 DRM 顺序使 DPU CRTC 在 panel prepare 之前就“enable”。DPU的 `dpu_crtc_atomic_enable` 会启 CTL/INTF？若它在 panel init 前启视频，可能和“LP-11”要求冲突。要读 DPU `atomic_enable` 具体做什么（哪些寄存器）。
### 中/低优先
14. **`nt36523_prepare` 的 init sequence 是否与 vendor 完全一致**（我们由 vendor 转录，但版本/延时有差异）；每次 resume 完整跑一遍是否安全。
15. **`nvt_ts_resume` 总是无条件 re-download firmware**（我们#99 revert 0078 后）；一直在 resume 时重下。重下期间是否会干扰共享 TDDI 的显示？但条纹在下载开始前已经出现（时间上 WDT晚1.68s）。
16. **WDT 与禁用 sequence**：稍微 WDT 晚于条纹；或许两者共用同一错因（TDDI/LP11/Dsi sync）但不是因果。
17. **SMMU fault**：是否真是无关 WiFi 静默？05:53:01 早于事件 24s。之前也有同秒。未证明是 cause。
18. **显示时钟 rates/父时钟**：以前比对过一次 clk_summary 与 normal 相同；但需系统化在正常 DPMS vs resume 对比（dispcc core/PLL、DSI byte/pixel）。
19. **PHY 的 PLL lock/status** 已正常（1/0x22）；但 PLL 配置值（M/N/分频）未对比。
20. **DPU UBWC 压缩参数 / 内存**：DPU blocks 值正常，但读的 fb 地址/内存内容是否正常？可能 framebuffer 内容/内存一致性（dma-buf cache）。后期可读回 fb 或截图比对。
21. **crtc state 里 `self_refresh_active` / PSR** 等是否参与。
22. **背光/面板自身**：背光独立且亮；WDT/DDIC 内部可能因 TDDI 状态导致。

## 4. 下一步（研究阶段，不试验）
- 继续读源码：`atomic_reset` 的 DPU/DSI 实现；`commit_duplicated_state` 与正常 modeset state 差异；DPU `crtc_atomic_enable` 内容；`dpu_encoder_virt_runtime_resume`；`msm_dsi_host_power_on/off` 与 dsi bridge enable 的寄存器序列。
- 对照 vendor：mainline resume 时 panel 完整 reset+init 与 vendor 是否一致（vendor vmlinux/DTBO 反编译）。
- 清单收敛后写 **整体试验计划**（一次集中的测试，含对照、测点、判定标准）。
- #153 ORDER 探针已 build（UTS 06:00:58）但**未刷**；设备仍 #152。

## 5. 第121轮补读：reset hooks / DPU enable order / encoder enable

- `drm_mode_config_reset()`（drm_mode_config.c:279）：逐个 `plane->funcs->reset` / `crtc->funcs->reset` / `encoder->funcs->reset` / `connector->funcs->reset`。
  - DPU: `dpu_crtc_reset`（dpu_crtc.c:1147）重新分配 `dpu_crtc_state`；`dpu_plane_reset`（dpu_plane.c:1731）销毁旧 state 再 allocate 新 `dpu_plane_state`；`dpu_crtc_duplicate_state` 是 kmemdup old state + helper duplicate。
  - 即 resume 的 `drm_atomic_helper_resume` 先 **把所有 modeset state 清回零**，再 commit saved duplicated state（该 state 的 old_state 已改指当前 state）。
- `dpu_crtc_enable`（dpu_crtc.c:1273）只做：pm_runtime_get、bandwidth inc、`dpu_encoder_assign_crtc`、`drm_crtc_vblank_on`；**不启动 video**。所以“crtc_enable 在 bridge pre_enable 前”本身不直接启视频。
- DRM helper `drm_atomic_helper_commit_encoder_bridge_enable`：先
  `encoder->helper_private->atomic_enable()`（= DPU `dpu_encoder_virt_atomic_enable`，dpu_encoder.c:1336）→ `cur_slave/master->ops.enable` → `dpu_encoder_resource_control(KICKOFF)` → `_dpu_encoder_virt_enable_helper` → dpu_enc->enabled=true；
  **然后**才 `drm_atomic_bridge_chain_enable()`（→ dsi_mgr_bridge_enable → msm_dsi_host_enable → dsi_op_mode_config(true) 真正 video 使能）。
  （更正：DSI_CFG 的 dsi_ctrl_enable 在 pre_enable 的 power_on 里已调用。）
- **ShioUmiusi 的 delayed-video patch 改变了时序顺序**：上游顺序 dsi bridge pre_enable（host enable→video 先启）→ DPU encoder enable。
  现在：panel prepare → dsi bridge pre_enable（不启 video；但 power_on 里已 dsi_ctrl_enable→DSI_CFG）→ DPU encoder atomic_enable（KICKOFF/_helper，先动 DPU CTL/INTF）→ dsi bridge enable（msm_dsi_host_enable→dsi_op_mode_config true 才启 video）→ panel enable。
  → 产生了“**DPU encoder KICKOFF 早于 DSI host video enable**”的新顺序。需对照未打此 patch 时（上游）的笔记，确认这是不是问题方向；
    纯 DPMS off→on 也走同路径（若无条纹，则只是 resume 的额外状态才触发）。
- 疑点23答案：`dpu_encoder_virt_atomic_disable` 在 dpu_encoder.c:1405 置 `dpu_enc->enabled=false`，所以 suspend disable 后 runtime_resume 的 `if (!enabled) goto out` 会跳过 restore。→ 排除。
- 读 `dpu_encoder_virt_runtime_resume`（dpu_encoder.c:1316）：如果 `dpu_enc->enabled`，会 `cur_slave/master->ops.restore()` + `_dpu_encoder_virt_enable_helper`。DPU system resume 的 `dpu_runtime_resume` → `dpu_encoder_virt_runtime_resume` 会对**尚 enabled 的 encoder** 做 restore（与 normal DPMS 可能不同！因为 suspend 时 encoder被 disable 吗？需确认）。
  → 新疑点23：如果 suspend disable 之后 `dpu_enc->enabled` 仍为 true，resume 时 runtime_resume 会提前 restore/KICKOFF；需看 disable 是否清 enabled 以及何时。

## 6. 第123轮：duplicated resume state 的进一步阅读

- `drm_atomic_helper_duplicate_state`（drm_atomic_helper.c:3725）：`state->duplicated=true`，然后对每个 crtc/plane/connector 调 `drm_atomic_get_*_state` —— 走到驱动的 atomic_duplicate_state（DPU crtc/plane duplicate 是 kmemdup 整个 driver state 再 base helper duplicate），所以驱动私有字段也复制。
- `drm_atomic_helper_commit_duplicated_state`（3866）：只把每个 new_*_state 的 `old_state` 改为当前对象 state，然后 `drm_atomic_commit(state)`。没有看到重算 `mode_changed` 等 flags 的动作。`state->duplicated` 特殊处理只有：
  - helper `connector_best_encoder` 里，duplicated 且 crtc NULL 时允许 best_encoder NULL（:234-235）
  - check_modeset 里 `!state->duplicated` 才用 unregistered connector 条件（:352）
- ⇒ 目前没找到 “duplicated state 丢字段/flag” 的直接证据；但要确认 `drm_atomic_crtc_needs_modeset(new_state)` 为真（实际 bridge pre_enable/enable 确实被调用了）以及字段是否与正常 commit 等同，需要 dump/比较 state flag（列为待核，非结论）。

## 7. 第124轮：重大覆盖缺口 —— 20Hz DPU blocks 没包含 SSPP（源管线）

- #147 的 `dpu_debugfs_blocks_init` 暴露的 31 个块：ctld0-5, lmd0-5, intfd0-3, ppd0-5, dscd0-3, dsppd0-3, wbd0 —— **没有 SSPP**。`work/dpusamp.py` FILES 只有 ctld0/lmd0/lmd1/intfd0-3/ppd0/ppd1 → 高采样**从未覆盖源管线 SSPP**。
- 映射（重要，避免误读）：
  - `enum dpu_sspp`: VIG0..3=1..4, RGB0..3=5..8, DMA0..3=9..12。
  - SM8250 catalog 的 **名字** 是 `sspp_0..3`(VIG0–3) 和 `sspp_8..11`(DMA0–3)，但 enum id 是 1–4 和 9–12。
  - debugfs 目录名 = `hw_pipe->idx`（enum id）→ 活跃 plane-0 的 state `sspp_8` = DMA0 = **debugfs `sspp/9`**。
  - `ls /sys/kernel/debug/dri/0/debug/sspp` = 1,2,3,4,9,10,11,12（没有5–8因 SM8250 无 RGB SSPP；并非缺）。
- 过去单次 `incident-0352/dri_dbg_dump.txt` **有 sspp/9** 的 src_blk（含 fb地址等，看起来 active）→ 当时总结“和正常比只差 fb addr”；但**没有把正常 baseline dump 保存下来**（当时只是现场比较）。
- 刚才想拿当前 #152 的 sspp/9 比：当前 `dpms=Off`, `crtc-0 active=0` → sspp/9 全0属正常，不能作为差异。
- ⇒ 需要用**正常 active** 的 SSPP 寄存器做基线，并在故障时再采（高采样或事件触发），确认 SSPP（源管线：格式/多重矩形/缩放/地址/UBWC）是否曾异常。
- 这项缺口意味着前面“DPU 全部 blocks 正常”的说法要修正为“DPU blocks(除SSPP外的31块)正常；**SSPP 未经20Hz验证**”。

## 8. 第125轮：incident-0352 SSPP dump 的静态解码

- `work/incident-0352/state`（文件名是 state 不是 state.txt）与 `blockdiag-147/baseline-state.txt` 的 diff：
  仅 fb id 101→99、fb start 0010d308 vs 001125a2、cursor 位置/src 尺寸变化（512x512+1598+1440 vs +1590+1432；2x512 vs 10x512）。
  → **active plane-0 的 state 相同**：format=XR30, modifier=0x500000000000001, 1600x2560, stage=1, sspp_8 (DMA0), multirect parallel, src0=800x2560+0+0, src1=800x2560+800+0。
- incident dump 的 active SSPP（debugfs sspp/9）src_blk： [24000] `0a000320`(0xa00=2560,0x320=800) 与 state 的 800x2560 一致；似乎无异常（如地址 030b7000 等来自 fb；与 baseline 的差别只是 fb 地址）。
- 注意：以上是“语义上合理 + state 正常”；**没有同时间正常 active 的 sspp/9 对照 dump**，仍需在计划中补基线/故障同采（20Hz 或事件触发）。

## 9. 第126轮：覆盖矩阵 + vendor lp11 确认

vendor 00.dts 的 `qcom,mdss_dsi_nt36523_panel_vid` 节点确有：
- `qcom,mdss-dsi-lp11-init;`
- `qcom,mdss-dsi-on-command-state = "dsi_lp_mode"` / off-command-state="dsi_hs_mode"
- reset-sequence `<0x01 0x0a 0x00 0x0a 0x01 0x0a 0x00 0x0a 0x01 0x14>`（与我们的 reset 可能略不同！待比）
→ pre_enable 期间 lanes 需 LP-11 是原厂约束。

### 覆盖矩阵（截至06:30）
| 层 | 状态 | 证据 |
|---|---|---|
| DPU 31 blocks (ctld/lmd/intfd/ppd/dscd/dsppd/wbd) | 一次故障 diff 正常 | incident-0404 etc |
| 20Hz DPU | 只采 9 个文件（ctld0,lmd0,lmd1,intfd0-3,ppd0,ppd1），无SSPP | #147 samples |
| SSPP(active=sspp_8→debugfs9) | 单次故障 dump（incident-0352），无正常active对照，未20Hz | §7-8 |
| DSI host status 6 | 正常（一次 #148 故障） | #148 |
| DSI host config 18 | 正常（#152 第12次；但为 pre-video 时刻） | #152 |
| DSI config **video enable 后** | **未采样** | — |
| DSI PHY status 2 | 正常 #149 第9次 | #149 |
| DSI PHY config/timing/lane | **未采样** | — |
| clock rates/parents | 单次快照同normal（很早）；未系统比对 | 早期 clk_summary |
| regulator(vddio/vdd/lab/ibb)状态 | 未测（0064 rail保留） | — |
| DPU top / vbif | 单次 drip dump（vbif部分）；无系统比对 | incident-0352 |
| panel reset-sequence vs vendor | 未逐项比（vendor值上；我们 driver 是 GPIO sleep10/10/10/20） | 新待核 |
| 内存/framebuffer | 未读回 | — |

→ 下一步计划要优先补：**正常 active SSPP 基线、video 后 DSI config、PHY config、clock/rail、reset 时序对照**。

## 10. 第127轮：reset-sequence 对照 — 一致，排除

- vendor DT：`mdss-dsi-reset-sequence = <0x01 0x0a 0x00 0x0a 0x01 0x0a 0x00 0x0a 0x01 0x14>`
- `nt36523_reset()`（panel-novatek-nt36523.c:989）注释：“Matches the vendor reset sequence <1 10><0 10><1 10><0 10><1 20>”；代码 GPIO_ACTIVE_LOW: logical0=high; usleep 10–11/10–11/10–11/10–11/20–21 ms。
- → reset 时序/极性一致，**排除**（之前待核）。

## 2026-12-27 20:1x 顺序更正

- 旧文“panel prepare → dsi bridge pre_enable”推断错误。Y700 `prepare_prev_first=true`，实际是 **DSI pre_enable（PHY/host power_on，不启 video）→ panel prepare（reset+init）→ DPU encoder enable → DSI bridge enable（启动 video）→ panel enable → touch resume_work**。详见 `docs/panel-init-race-audit.md` §1 与 `docs/sleep-resume-knowledge.md` 的 05:53 ORDER 日志。
