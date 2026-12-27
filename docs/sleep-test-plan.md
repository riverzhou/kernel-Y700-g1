# 休眠 A/B 问题 — 集中试验计划（2026-12-27，等待执行）

> 先把研究做完；这个计划把剩余试验一次性设计好，集中执行，避免盲测。
> 原则：先取**正常基线**，再有对照（纯 DPMS off→on），最后才是 s2idle 复现；
> 出现条纹立即停手、保留现场（不要 reboot）；每个结果都写 docs/status.md。

## 准备：当前诊断 build
- **#153 `order1`**：在 #152 基础上加 ORDER printk（`dsi_mgr_bridge_pre_enable`/`enable`/`post_disable`、`nt36523_prepare`/`disable`/`unprepare`、`nt36523 prepare init ret`、`dsi_ctrl_enable_enter`、`msm_dsi_host_enable_enter`、`msm_atomic_commit_tail_enter`、`modeset_enables_begin/end`）。已 build（UTS 06:00:58），**未刷**。
- #152 现有 DSI_CFG（18 regs，在 `dsi_ctrl_enable` 末尾、pre-video）。
- **尚需 build #154**（在 #153 上追加）：
  1. `DSI_CFG2`：`msm_dsi_host_enable()` 里 `dsi_op_mode_config(...,true)` 之后读同 18 regs（看 video enable 后状态）。
  2. `PHY_CFG`：`dsi_7nm_phy_enable` 末尾（lane settings 之后）读 CMN timing / lane / PLL 配置（选定清单：CMN_TIMING_CTRL_0..13 或主要10个 + CMN_LANE_CTRL1 + CMN_CTRL_0 + PLL_SYSTEM_MUXES），print 成一行。
  3. （可选）把 `sspp/9/src_blk` 等也加入 dmesg 记录？无需改内核：用户态 debugfs 采样即可。
- 需要用户配合：手动电源键触发 s2idle（一次一次次来，别自动循环）。

## T0：ORDER 验证（#153，先做，不改其它）
**目的**：确认实际调用顺序；对比 正常 boot vs 纯 DPMS off→on vs resume。

步骤：
1. 刷 #153 → 重启；`D=$(dmesg -T | tail)` 前先清 dmesg? 用 `dmesg -C` 再等一次正常亮屏；记录启动后第一次屏幕 enable 的 ORDER 序列。
2. **纯 DPMS off→on 对照**：用 GNOME ScreenSaver 或 `drm` 关屏（**不要 suspend**）→ 等 2s → 开屏；记录 ORDER 序列。
3. 做 **1 次 s2idle**（用户按电源键）→ 唤醒；记录开始到 screen-on 的 ORDER 序列（`journalctl -b -k -o short-precise | grep ORDER`）。
4. 比较三种序列：步骤 1/2/3 的 bridge/panel/DSI/encoder 次序。
**判定**：
- 若 resume 与纯 DPMS 序列**不同**（比如缺/多一步/顺序颠倒）→ 找到方向，立即围绕该差异读码。
- 若相同 → “顺序矛盾”是日志时间戳错觉/无关；记录并进入 T1/T2。
- 预期正确顺序（按当前代码）：panel_prepare_enter → panel_prepare_init_ret → dsi_pre_enable_enter → … → dsi_enable_enter → host_enable_enter → panel_disable??? etc. 只记录实际值。

## T1：正常 active 基线快照（#154，无故障）
**先 build #154 再刷**；开机登录 GNOME 正常亮屏后，趁 active 状态保存：
- `/sys/kernel/debug/dri/0/state`（active）
- `/sys/kernel/debug/dri/0/debug/sspp/9/src_blk` + `features`、`clk_ctrl`、`xin_id`（活跃sspp_8=DMA0）
- `/sys/kernel/debug/dri/0/debug/sspp/1..4,10..12`（备用） & `vbif/*`
- `DSI_CFG`（#152 已有）+ `DSI_CFG2`（新）+ `PHY_CFG`（新）
- `cat /sys/kernel/debug/clk/clk_summary`（dispcc/DSI相关行）
- `/sys/kernel/debug/regulator/regulator_summary`（面板4轨）
- `/sys/kernel/power/suspend_stats` + 当时 dmesg 的 ORDER
存到 `/tmp/sleep-base/` 再取回本地 `work/sleep-base/`（**active 时采**；不要用 DPMS off 状态）。

## T2：纯 DPMS off→on 对照（#154）
- 记下正常亮屏后，用 GNOME ScreenSaver/屏幕 off → 等 2s → on。
- 记录 ORDER、DSI_CFG/2、PHY_CFG（如果此时 dmesg 也打）；采同一套基线。
- 判定：与 T1 是否一致（应当）。
- 正常情况应**无条纹**（用户确认过纯灭屏从不出条纹）。

## T3：s2idle 复现（#154）
- 用户按前次方式做 s2idle→唤醒，**逐次**做（不是自动循环）；每一轮后记 success 数。
- 若出现条纹：**立刻停手**，不重启，通知我。
- 若 20–30 轮仍无 → 继续或按用户决定。

## T4：故障现场取证（只读，一次采完）
当条纹出现时立即（不 reboot、不关屏）：
1. `journalctl -b -k -o short-precise` 保存（含 ORDER、DSI_CFG/2、PHY_CFG）
2. `state`、`sspp/9/src_blk`+features、vbif、clk_summary、regulator_summary
3. `cat /sys/class/drm/card0-DSI-1/dpms`、bl_power、backlight
4. 若可能，用脚本在 3s 内 20Hz 采 `sspp/9/src_blk` + `state`（看是否随帧变化）
5. `suspend_stats`、`uname -v`
保存到 `work/incident-<HHMM>/`。

**判定表**：
- 若 T4 的 `DSI_CFG2`/`PHY_CFG` 与 T1/T2 不同 → 该层就是方向，读对应驱动源码。
- 若 SSPP 寄存器/state 与 T1 不同 → 查 DPU plane/multirect 计算路径。
- 若 ORDER 在 T3/T4 与 T2 不同 → 查顺序差异。
- 若全部相等（又一轮“全正常”）→ 说明 B 不在这些数字可见的配置里（时序/模拟/硬件），需转方向或接受未解。

## 记录
- 每轮结果追加 `docs/status.md`；关键现场目录 `work/incident-*`；不改正式代码（诊断 commit 不导出 patch）。
- 结束诊断后，设备回到 clean baseline #151 或改进后的正式版本。

## T5（第136轮新增候选）：DPU pending-flush 软件 mask 检验（需另加诊断）
- 背景：2026-08 未合 patch 称 stale `pending_*_flush_mask` 会阻止 re-enable 后第一次 commit；我们 #154 的寄存器 dump 看不到这些软件变量。
- 需加 printk（#155?）在 `dpu_encoder_helper_phys_cleanup()` 入口 / reset 后 / trigger 后 / `clear_pending_flush` 后，以及 `dpu_encoder_virt_atomic_enable`/`dpu_crtc_atomic_begin` 里打印 `ctl->pending_flush_mask` 等（含 `pending_intf_flush_mask`,`pending_periph_flush_mask` 等）。
- 判定：正常时 re-enable 前不应有 pending；若 s2idle 后残留 → 强证据。
- 另需看 `dpu_hw_ctl_clear_pending_flush` 已在 7.3.10 含 pending_periph_mask（已核）。

## T6（第138轮）：MDSS/DPU runtime PM 与 GDSC 状态
- 在 s2idle 后 DPMS-on 前后读：
  `/sys/bus/platform/devices/ae00000.display-subsystem/power/runtime_status`
  `/sys/bus/platform/devices/ae01000.display-controller/power/runtime_status`
  `/sys/kernel/debug/pm_genpd/pm_genpd_summary`（display相关/gdsc）
- 判定：若 MDSS 在 disable→enable 间一直 active（没 collapse），Y700 gen5 split-encoder stall 模型（需 slave timing 没停）可能适用（虽我们 disable 顺序已 slave-first）。

## T7（第140轮新候选）：duplicated state 的旧 SSPP pipe 残留（MDP5 同类 bug）
- 在 DPU 的 `dpu_crtc_atomic_check` / `dpu_plane_virtual_assign_resources` 打印 state->duplicated、crtc_state->mode_changed/connectors_changed/color_mgmt_changed、pstate->pipe[i].sspp、old_plane_state pipe。
- 尤其看 resume commit 是否因 flags=false 跳过 assign_resources 而残留旧 SSPP；然后 GNOME DPMS-on 是否重新分配。
- 对照：纯 DPMS off→on 与 s2idle 后 DPMS-on 的 flags/指针。

## 安全红线（2026-12-27 #158 round17 事故后新增）
- **禁止在 success 变化后（显示功率域尚未上电）用 /dev/mem 直接读 DPU CTL/SSPP MMIO**：会 SIGBUS；第17次用 fork 子进程循环重试此读法导致设备自动重启（调试引入，非原 bug）。
- **禁止 fork 探测反复读断电 MMIO**。
- 安全方式：DPU blocks 用 debugfs（ctld0 读速 ~7000/s；20Hz sampler 已安全16轮）；DSI/PHY 的 /dev/mem 在之前10+轮安全（仍谨慎）。
- 一次 stipe 前停手：出现条纹立即停试验，no reboot。

## 2026-12-27 20:1x 顺序更正

- 本文件旧“预期正确顺序 panel_prepare_enter → dsi_pre_enable_enter”已过时。`prepare_prev_first=true` 下实际顺序是 **DSI pre_enable → panel prepare → DPU encoder enable → DSI bridge enable（video）→ panel enable → follower → touch resume_work**；见 `docs/panel-init-race-audit.md` §1。B 型条纹已解决，本测试计划仅作历史记录，不再执行。
