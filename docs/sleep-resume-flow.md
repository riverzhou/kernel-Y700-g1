# 休眠后 screen-on 的代码调用链研究（2026-12-27）

> 目的：弄清 resume→screen-on 到底走了什么、和“纯灭屏再点亮”可能差在哪。只读源码/日志，不做猜测性测试。

## 1. 实测时间线（#152 第12次，05:53:25，条纹+黑屏背光亮）

取自本机 `journalctl -b -k -o short-precise`（`work/incident-0553/journal_k.txt`）：

| 时间 | 事件 |
|---|---|
| 05:53:25.386996 | `PM: suspend exit` |
| 05:53:25.831091/.831289 | 两条 `DSI_CFG`（分别 master/slave）——`dsi_ctrl_enable` 末尾 |
| 05:53:25.831428 | `panel ... reusing retained panel power rails across unprepare`（实际在 `nt36523_prepare` 开头） |
| 05:53:27.495 | `NVT ... Unknown pen format id 0xFE (frame 1)` |
| 05:53:27.510724 | `NVT ... Recover for fw reset, FD` → WDT 路径 |
| 05:53:27.51+ | NVT WDT 重下固件 |

关键：**条纹在 screen-on（25.83）瞬间就出现，WDT 在 1.68s 后才发生** → WDT 不是这次条纹的原因（时序上在后）。

## 2. 调用链（读源码，clean tree 7.3.10）

`drm_atomic_helper_commit_modeset_enables()`（drivers/gpu/drm/drm_atomic_helper.c:1765）顺序：
1. `drm_atomic_helper_commit_crtc_enable()` → DPU CRTC enable
2. `drm_atomic_helper_commit_encoder_bridge_pre_enable()` → `drm_atomic_bridge_chain_pre_enable()`（**逆序**，panel 先）
3. `drm_atomic_helper_commit_encoder_bridge_enable()` → `drm_atomic_bridge_chain_enable()`（**顺序**，dsi→panel）

Bridge/panel 层：
- `panel_bridge_atomic_pre_enable()` → `drm_panel_prepare()`（drivers/gpu/drm/bridge/panel.c:129）→ `nt36523_prepare()`：
  - `keep_rails` → 打 `reusing...`；`nt36523_reset()`（GPIO reset 序列）→ `y700_init_sequence()`（含 0x11/0x29）
- DSI bridge:
  - `dsi_mgr_bridge_pre_enable()`：`dsi_mgr_bridge_power_on()` = dsi_mgr_phy_enable → `msm_dsi_host_power_on()`（两次，master/slave）→ `msm_dsi_phy_toggle_resync_fifo()` → `msm_dsi_host_enable_irq()`。
  - 注释（ShioUmiusi commit cd0333a595）：**pre_enable 故意不启 video**，为让 panel reset/init 时 lanes 保持 LP-11；video 在 `dsi_mgr_bridge_enable()` 才 `msm_dsi_host_enable()`→`dsi_ctrl_enable()`（DSI_CFG 打印点）。
  - `dsi_mgr_bridge_enable()` → `msm_dsi_host_enable()` → `dsi_ctrl_enable()` (dsi_host.c:2558) → `dsi_dbg_cfg()`.
  - `panel_bridge_atomic_enable()` → `drm_panel_enable()`。

## 3. 读源码发现的疑点（待验证，不是结论）

**日志顺序与上述“预期顺序”相反**：按 bridge chain，应是 panel prepare 先于 dsi bridge enable（DSI_CFG），但日志里 DSI_CFG 在 `reusing...` 之前 ~0.34ms。
- 可能原因：`drm_atomic_helper_commit_crtc_enable()` 最先（新的 DRM 顺序）→ DPU CRTC enable 可能先启某些流；或者两条打印来自不同 commit/调用路径；或 `msm_dsi_host_enable` 还有别的入口（grep 只找到 dsi_manager.c:338/345）。
- 需要下一步用 **ftrace function_graph（不改内核）** 抓一次 resume 的 `dsi_mgr_bridge_*`/`nt36523_*`/`msm_dsi_host_enable`/`dsi_ctrl_enable` 次序；并对比一次纯 DPMS off→on，看两者调用次序是否相同。

## 4. 与“纯灭屏再点亮”的差异（待查）

- 纯 DPMS off→on 以前实测也会触发 panel prepare（见 docs/status.md:3250），且无条纹。
- 因此差异更可能在 system-suspend 的额外路径：DPU/MDSS runtime PM、PHY power off/on、保留电源轨的 unprepare/prepare 等（都还要对照核心调用点）。
- 未排除：`nt36523_prepare` 每次 resume 都完整 reset+init；vendor 在 s2idle 是否也这么做？需要对照 vendor 行为（反编译/DT）。

## 5. 验证手段尝试（2026-12-27 06:00）

- 设备 `CONFIG_FTRACE is not set`（`/proc/config.gz`）→ **无 ftrace/tracefs**，不能用来抓调用序；不要为它重开配置硬折腾。
- 进一步读 `drm_bridge_attach`（drivers/gpu/drm/drm_bridge.c:619）：有 previous 时 `list_add(&bridge->chain_node, &previous->chain_node)` → chain 顺序 [dsi bridge → panel bridge]。
  - `drm_atomic_bridge_chain_pre_enable` 用 `list_for_each_entry_reverse` → **应 panel prepare 先**；enable 用 forward → dsi 先。
  - 因此源码预期：`panel_bridge_atomic_pre_enable`(drm_panel_prepare) → `dsi_mgr_bridge_pre_enable`(power,no video) → `dsi_mgr_bridge_enable`(DSI_CFG) → `panel_bridge_atomic_enable`(drm_panel_enable)。
  - 日志却 `DSI_CFG` 在 `reusing...` 前 0.34ms → 仍矛盾。
- 下一步：加 **ORDER printk** 在 `dsi_mgr_bridge_pre_enable` 入口/exit、`nt36523_prepare` 入口/exit、`dsi_mgr_bridge_enable` 入口、`dsi_ctrl_enable` 入口、`nt36523_enable` 入口；一次 resume 就能确定实际顺序（也可能发现两个/额外 commit）。
- 同时想对比“纯 DPMS off→on”的次序，确认 resume 是否走不同路径。

## 2026-12-27 20:1x 顺序更正（以本节为准）

- `nt36523_probe()` 设置 `panel.prepare_prev_first = true`（`include/drm/drm_panel.h:262–269`），`panel_bridge` 将其传给 `bridge.pre_enable_prev_first`。其含义是 **DSI 控制器先 prepare，再 prepare panel**，所以本机实际顺序是 **DSI pre_enable（PHY/host power_on，不启 video）→ panel prepare（reset+init）→ DPU encoder enable → DSI bridge enable（启动 video）→ panel enable → follower → touch resume_work**。
- 本文件前面“按 reverse 遍历所以 panel prepare 先于 DSI pre_enable”的推断已过时；`docs/sleep-resume-knowledge.md` 后段（05:53 日志 ORDER）和 `docs/panel-init-race-audit.md` §1 已按实际顺序更正。关闭侧 `panel unprepare` 在 DSI post_disable 之前（`prepare_prev_first=true` 对称），`nt36523_disable` 的 0x28/0x10 在 DSI video 仍 enabled 时发出，见 `docs/panel-init-race-audit.md` §1.4。
