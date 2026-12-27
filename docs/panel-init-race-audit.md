# Y700 面板初始化与竞态逐线审计（2026-12-27）

> 起因：用户在 #162 h2 连续 100 轮 s2idle 无条纹后指出：GPU/上层数据一直正常，B 型更像面板侧问题；要求逐行梳理 panel 驱动 + 固件初始化并逐项查竞态。
> 基线：clean `504871665`（#151 audio baseline）+ 官方 v4（`809f5847d`）+ h2（`c52d7f70d`，把 `drm_mode_config_reset()` 放进 modeset 锁）。
> 源码均在 WSL `/home/<user>/y700/linux`；行号以该 clean+h2 树（#162）为准。

## 1. 一次“面板点亮”的完整入口链

`drm_atomic_helper_commit_modeset_enables()`（`drivers/gpu/drm/drm_atomic_helper.c:1765`）分两大步：

1. `drm_atomic_helper_commit_crtc_enable()`
2. `drm_atomic_helper_commit_encoder_bridge_pre_enable()` → 遍历 bridge chain 的所有 pre_enable
3. `drm_atomic_helper_commit_encoder_bridge_enable()` → encoder atomic_enable + 遍历 bridge chain 的所有 enable

bridge chain 的 pre_enable 用 `drm_atomic_bridge_chain_pre_enable()`（`drm_bridge.c:984`）；enable 用 `drm_atomic_bridge_chain_enable()`（`drm_bridge.c:1053`，forward list）。**注意 `prepare_prev_first`**：Y700 `nt36523_probe()` 设置 `pinfo->panel.prepare_prev_first = true`（`panel-novatek-nt36523.c:1309`），`panel_bridge` 把它传给 `bridge.pre_enable_prev_first`（`bridge/panel.c:302`）。该字段的含义是“**前一个控制器（DSI）先 prepare，再 prepare panel**”（`include/drm/drm_panel.h:262–269`），因此 DSI pre_enable 在 panel prepare **之前**。

**实际顺序（`prepare_prev_first=true`）**：

1. `dsi_mgr_bridge_pre_enable()` → PHY/host power_on（`dsi_ctrl_enable`）但**不启动 video**
2. `panel_bridge_atomic_pre_enable()` → `drm_panel_prepare()`
3. DPU encoder 的 `atomic_enable`（KICKOFF/_helper）
4. `dsi_mgr_bridge_enable()` → `msm_dsi_host_enable()`（此时才 `dsi_op_mode_config(...,true)` 启动 video）
5. `panel_bridge_atomic_enable()` → `drm_panel_enable()` → follower → 触摸 resume_work

依据：`dsi_mgr_bridge_attach()` 把 `next_bridge` attach 在 DSI bridge 之后（`dsi_manager.c:469`），所以 chain 顺序 encoder→dsi→next_bridge（panel）；无 `pre_enable_prev_first` 时 pre_enable 是 reverse 遍历（panel 先），但 Y700 的 `prepare_prev_first=true` 把顺序改为 DSI pre_enable 先、panel prepare 后。`dsi_manager.c:307–321` 的 “pre_enable runs before drm_panel_prepare” 与本机 `prepare_prev_first=true` 一致；旧版本段“panel prepare 先于 DSI pre_enable”的推断已更正。video 启动仍被移到 DSI bridge 的 `enable`（第4步），所以 panel prepare 仍在 video start 之前，触摸 resume_work 仍在 panel enable 之后。

### 1.1 DSI 侧 pre_enable（在 panel prepare 之前）

`dsi_mgr_bridge_pre_enable()`（`drivers/gpu/drm/msm/dsi/dsi_manager.c:287`）：
- 仅 master DSI 执行；bonded 双 DSI 的 slave 直接返回。
- `dsi_mgr_bridge_power_on()`（同文件211）：
  1. `dsi_mgr_phy_enable(id, timings)`
  2. `msm_dsi_host_power_on(host)` → `dev_mutex`；`regulator_bulk_enable`、`pm_runtime_get_sync`、`link_clk_set_rate/enable`、pinctrl default、`dsi_timing_setup`、`dsi_sw_reset(true)`、`dsi_ctrl_enable`。`msm_host->power_on=true`
  3. bonded 的 dsi1 同样 `msm_dsi_host_power_on`
  4. 两条 link `msm_dsi_phy_toggle_resync_fifo(phy)`
  5. `msm_dsi_host_enable_irq(host)`（对双路都开）
- **这里刻意不启动 video mode**；video mode 推迟到 `dsi_mgr_bridge_enable()` 的 `msm_dsi_host_enable()`。这样 DSI PHY/host 先进入 LP-11，再执行 panel prepare（复位 + 471 条 LP DCS payload），最后才 video start；与 `prepare_prev_first` 的文档一致（见上）。

### 1.2 panel prepare（真正的“面板初始化”）

`panel_bridge_atomic_pre_enable()`（`drivers/gpu/drm/bridge/panel.c:109`）→ `drm_panel_prepare(panel)`（`drivers/gpu/drm/drm_panel.c`）。

`drm_panel_prepare()`：
- `if (panel->prepared) { dev_warn(...); return; }` ——**检查在 mutex 之前**
- `mutex_lock(&panel->follower_lock)`
- 调 `panel->funcs->prepare(panel)`（= `nt36523_prepare`）；失败 `goto exit`（**`prepared` 不会变 true**）
- `panel->prepared = true`
- 逐 follower 调 `panel_prepared`（触摸驱动未实现这个回调）
- unlock

`nt36523_prepare()`（`drivers/gpu/drm/panel/panel-novatek-nt36523.c:1009`）：
1. `keep_rails = pinfo->rails_kept`（一次性初始化的布尔，之后一直 true）
2. **首次**（`rails_kept=false`）才按序上电：
   - `regulator_enable(vddio)` → msleep(20)
   - `regulator_enable(vdd)`（可选）
   - `regulator_enable(lab)`（可选）
   - `regulator_enable(ibb)`（可选） → msleep(20)
3. 后续（`rails_kept=true`）：只打 "reusing retained panel power rails..."；**完全不碰 regulator**
4. `nt36523_reset(pinfo)`（同文件989）：
   - `gpiod_set_value_cansleep(reset_gpiod,0)`（高/释放）→ usleep 10ms
   - `1`（低/断言）→ 10ms
   - `0` → 10ms
   - `1` → 10ms
   - `0` → **usleep 20ms**
   - reset_gpios = `<&tlmm 75 GPIO_ACTIVE_LOW>`（dtsi:938）；**触摸驱动没有 reset-gpios，共享复位线排除**。
5. `pinfo->desc->init_sequence(pinfo)` = **`y700_init_sequence()`（1380–1859）**
6. 失败：若 keep_rails 直接 return ret；否则逐级关 ibb/lab/vdd/vddio
7. 成功：若 !keep_rails → `rails_kept=true`（之后永不重开/关这些 regulator）

#### 1.2.1 `y700_init_sequence`（456 条 DCS 写）结构统计
函数只做 `mipi_dsi_dual_dcs_write_seq_multi(&dsi_ctx, dsi0, dsi1, ...)`，一次给两路 DSI 同步写；没有任何读命令、没有读回校验、没有条件分支。

- 页选择用 `0xff,<page>`；出现过页：`0x10,0x20,0x22,0x23,0x24,0x25,0x26,0x27,0x2a,0xd0,0xe0,0xf0`（12 页）
- 各页写次数：10→13, 20→26, 22→42, 23→27, 24→95, 25→26, 26→74, 27→86, 2a→58, d0→5, e0→2, f0→2（另有 `0xff` 页切换）
- 全部 456 条写里**只有两处 delay**（都在末尾）：
  - line1855: DCS `0x11`（Sleep Out / 0x00）
  - line1856: `mipi_dsi_msleep(&dsi_ctx, 100)`
  - line1857: DCS `0x29`（Display On / 0x00）
  - line1858: `mipi_dsi_msleep(&dsi_ctx, 10)`
- 末尾 page0x10 的时序/电平：`0x35=0`, `0x51=07 ff`, `0x53=2c`, `0x55=01`, `0xbb=13`, `0x3b=03 ac 1a 04 04`
- page0x2a（touch sync 相关）：首段 `0x22=3f, 0x23=0d, 0x24=01, 0x25=47, ...` —— **`0x23=0x0d` 已在原 init 序列中**（此前部署的 vendor 差异项已经存在）
- 返回 `dsi_ctx.accum_err`（所有多写错误累积）；调用者只看这一返回值
- 无 vendor 原始时序逐行语义注释（寄存器语义来自 vendor sequence 表），无法从公开 datasheet 独立解释每个参数

### 1.3 panel enable → follower → 触摸固件重载

`drm_atomic_helper_commit_encoder_bridge_enable()`（`drm_atomic_helper.c:1706`）：
- 先 `encoder->atomic_enable`
- 再 `drm_atomic_bridge_chain_enable()`（forward）
  - `dsi_mgr_bridge_enable()`（`dsi_manager.c:323`）→ `msm_dsi_host_enable(host)`（双路）；这是 **video mode 真正 start** 的地方
  - `panel_bridge_atomic_enable()`（`bridge/panel.c:135`）→ `drm_panel_enable(panel)`（`drm_panel.c`）：
     - funcs->enable（nt36523 没有）
     - 逐 follower `panel_enabled` → `nt36xxx_panel_enabled()`（`nt36xxx.c:2096`）
        - `ts->panel_on=true`
        - `flush_workqueue(ts->event_wq)`（把队列里挂着的 work 全部跑完）
        - `queue_work(ts->event_wq, &ts->resume_work)`

`nvt_ts_resume()`（`nt36xxx.c:1973`，在 `nvt_resume_work` 里）：
1. `if (bTouchIsAwake) return 0`（**在锁外读 plain uint8**）
2. if `ts->dev_pm_suspend` → `pm_stay_awake`
3. `mutex_lock(&ts->lock)`；`ic_state=RESUME_IN`
4. `#if NVT_TOUCH_SUPPORT_HW_RST`：若 `ts->reset_gpiod`（Y700 为 NULL）→ set 1。注释："please make sure display reset(RESX) and mipi dsi cmds sent before this"
5. `nvt_update_firmware(ts->fw_name)` → `request_firmware("novatek/nt36523.bin")` → `nvt_download_init` → 若 `ts->hw_crc`：`nvt_download_firmware_hw_crc()` else `nvt_download_firmware()` → `nvt_get_fw_info()`
   - hw_crc path: `nvt_bootloader_reset()` → set bld hw crc → `nvt_write_firmware()` → `nvt_bld_crc_enable/fw_crc_enable/boot_ready` → `nvt_check_fw_reset_state(RESET_STATE_INIT)`，失败 retry ≤2
   - 非 hw_crc: eng_reset → bootloader_reset → write → boot_ready → check INIT → checksum
6. `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)`：循环读 event 区，每次 `usleep_range(10000,10000)`，`retry_max=200`（约2s）；**仍失败只 log “firmware not NORMAL_RUN”**（不放弃/不恢复）
7. 若 IRQ 未启则 `nvt_irq_enable(true)`；ESD：`nvt_esd_check_enable(false); queue_delayed_work(nvt_esd_check_wq,…,1500ms)`
8. `bTouchIsAwake=1`；`disable_pen_input_device(false)`；`mutex_unlock`
9. 若 `dev_pm_suspend`→`pm_relax`；log end

`nvt_ts_suspend()`（1879；由 `panel_disabling` 2111 同步调用）：
- `if (!bTouchIsAwake) return 0`（锁外）
- disable IRQ；cancel_delayed_work_sync(esd)
- `mutex_lock` → `ic_state=SUSPEND_IN` → `bTouchIsAwake=0` →（非 db_wakeup）SPI 写 EVENT_MAP_HOST_CMD 0x11 → `mutex_unlock`
- release touches；msleep(50)；`ic_state=SUSPEND_OUT`；`pm_relax`

`nt36xxx_panel_disabling()`：
- `ts->panel_on=false`
- if event_wq: `flush_workqueue(event_wq)`
- return `nvt_ts_suspend(&ts->client->dev)` **同步**（不是 queued）

### 1.4 关闭顺序（按 core）
- `drm_panel_disable()` → 先 followers `panel_disabling`（触摸同步 suspend + SPI sleep）→ 再 `panel->funcs->disable` = `nt36523_disable`：
  - 逐路 `mipi_dsi_dcs_set_display_off_multi`（0x28）
  - 逐路 `mipi_dsi_dcs_enter_sleep_mode_multi`（0x10）
  - `msleep(70)`
- `drm_panel_unprepare()` → `nt36523_unprepare()`：
  - `gpiod_set_value_cansleep(reset_gpio,1)`（断言）
  - `if rails_kept return 0` → **不再断四条电源轨**

## 2. 并发/锁/队列事实表

| 对象 | 保护/串行 | 备注 |
|---|---|---|
| 所有 DRM atomic commit tail | modeset locks / CRTC commit lock；h2 后 `drm_mode_config_reset` 也在锁内 | h2 = c52d7f70d；此前 reset 在锁外（#161 及之前） |
| panel_`prepared` | 检查在 `follower_lock` 外；锁内不复查 | DRM 约定 caller 持 modeset 锁；若并发调用会双重 prepare |
| panel `follower_lock` | `drm_panel_prepare/enable/disable/unprepare` 都取 | 只保护 follower 列表和回调调用；不含 vars 的全部 |
| touch `event_wq` | `alloc_workqueue("nvt-event-queue", …, 1)` | **max_active=1**：resume_work / suspend_work 串行 |
| `ts->lock` | nvt_ts_resume/suspend、esd work、irq work、fw update 等都取 | 但 bTouchIsAwake 的 early check 在锁外 |
| `ts->dev_pm_suspend` | 置 true/false 的 dev_pm_ops 无锁；irq thread 等待 completion | 若 500ms 超时，IRQ 读到 “system(spi) can't finished resuming procedure, skip it” |
| ESD delayed work | `queue_delayed_work` 1500ms；`cancel_delayed_work_sync` on suspend；与 irq/fw 共用 `ts->lock` | 可能在屏幕正常扫描时后台重载固件 |
| WDT 恢复 | `nvt_ts_work_func`（IRQ work）中，持 `ts->lock` 调 `nvt_update_firmware` | A 型；最近 h2 100轮 WDT0 |
| `NVT_USE_MI_DRM_NOTIFIER` | **0**（无编译） | 触摸 resume 唯一入口 = panel follower |
| `panel_on` | panel_enabled 置 true/panel_disabling 置 false | **全文件从未被读取**，仅写赋值——不是同步机制 |
| panel reset GPIO | tlmm75，仅 panel driver 用 | 触摸节点只有 irq-gpios 39；无 reset-gpios → `ts->reset_gpiod=NULL`；共享复位线**排除** |
| regulators | 仅 panel driver：首次开4轨，成功后 `rails_kept=true` 永不关；resume 不重新 enable | 触摸 IC 共享这些 rail（DTS 注释） |
| DSI host | `msm_host->dev_mutex`；DSI IRQ 在 panel_prepare 前就 enable | dsi_err_worker 可能并行（现场测量为0） |

## 3. 竞态候选逐项核对

| # | 怀疑点 | 代码证据 | 判定 |
|---|---|---|---|
| P1 | 面板 reset/init 与 `drm_mode_config_reset` 并发 | #161 之前 reset 在 modeset 锁外；h2 移入锁内；#161(8轮内出条纹) vs #162 h2 100轮无条纹 | **已有一个强的正面修复**；机制仍需说明；不是面板特有代码 |
| P2 | `drm_panel_prepare` 双重 prepare | prepared 检查在 mutex 前、锁内不复检（drm_panel.c:142等） | 只有调用者在无 modeset 锁下并发才可能；正常 atomic 路径串行 → **理论/低**；h2 让 reset 不再破坏此串行 |
| P3 | 面板 & 触摸共享 reset GPIO | panel reset<tlmm75>，触摸只有 irq-gpios，无 reset-gpios；驱动 `reset_gpiod=NULL` | **排除** |
| P4 | 触摸固件重载与 panel init 重叠 | follower 只在 panel prepare+enable 后 queue_work；`event_wq` max_active=1；`NVT_USE_MI_DRM_NOTIFIER=0` | 正常顺序下**不重叠**；§10.1已用 `drm_panel.c:270–278` 源码确认 follower 在 panel enable/backlight 之后 |
| P5 | panel en/dis 与 touch suspend/resume 并发 | `panel_disabling` 先 flush event_wq，再同步 `nvt_ts_suspend`；panel_enabled 先 flush 再 queue resume_work；follower_lock 串行 follower 回调 | 正常 DRM 路径**串行**；`bTouchIsAwake` plain 变量在临界区外读 → 只有非正常并发才危险 |
| P6 | panel rail kept + reset sequence when unprepare | keep_rails=true 后 unprepare 只拉 reset gpio1，不断电；下次只 reset+init | **不是竞态，但状态假设强**；若 panel 需要真的掉电才清内部状态，可能残留。需与原厂断电行为对照。 |
| P7 | ESD delayed work 重载固件与显示并发 | 1500ms delayed work；esd_check 在触摸事件后 true；在 ts->lock 内 update firmware；与 panel prepare无同级锁 | **真实可并发**（display active）。若条纹在持续亮屏任意时刻出现可能是它；观测多为点亮瞬间时分，未定。 |
| P8 | WDT recovery 与 panel init | only in nvt_ts_work_func, ts->lock; recent 100轮 WDT=0 | 当前无证据（A 型相关） |
| P9 | `dev_pm_suspend` / completion race | irq work 取 ts->lock 后 wait completion 500ms；nvt_pm_resume 不休锁直接 complete | 超时只丢一次读；无 stripe 证据；需要 PM callback 顺序日志 |
| P10 | DSI power_on 失败后仍会调 panel_prepare | `dsi_mgr_bridge_pre_enable` 返回 void，power_on ret!=0 只 dev_err return；core 不因 pre_enable失败停止 | 无 error日志（正常 B 现场 dsi_err=0）；低 |
| P11 | init_sequence 无读回/状态校验；只有末尾2 delay | 456条写，仅 accum_err；没有 DCS read | 不是竞态，是缺口：DCS错误只能靠 transport error；若 panel 内部没接受，软件不知。 |
| P12 | rails never disabled → touch MCU never loses firmware but still reload | rails_kept; `nvt_ts_resume` still `nvt_update_firmware` 每次 | 可能冗余；未必竞态。每次 resume 重传 firmware 在 display active 前(?)；需 measure start vs DSI video |

## 4. 下一步最值得做的核对（尚未做）
1. **确认 DSI host_enable(video) 与 panel_enable(touch resume) 在真实日志中的先后**（补打印/读取 dmesg — 目前 clean baseline 去掉了 ORDER 诊断）。
2. 查 P6：`rails_kept` 是 **a9c46c568（2026-12-24，r5 patch 0064）** 引入，被 #151 baseline 继承（不是 #151 新增）。它把原本每轮 unprepare 的 regulator_disable 改为保留 rails。对比原厂 suspend/unprepare 是否掉电再上电。如果原厂每轮掉电，我们的 keep_rails 可能让 panel 内部某些数字状态不复位 → 条纹的“残留易感”。
3. 查 P7：测量 ESD work 是否在 B 条纹窗口里跑过（clean baseline 需加一条 print 或在 debugfs 计数；当前是 NVT_LOG debug 可能 KERN_DEBUG 已关）。
4. 对 bridge enable 顺序的 DSI vs panel 做记录。
5. 对 known h2 修复尝试写清“为什么与面板相关”：reset inside locks eliminates concurrent state reset during commit / panel prepare.

## 5. 2026-12-27 11:16 对 #162 100轮运行 journal 的核对
- `ESD recovery` 计数 **0**、`firmware not NORMAL_RUN` 0、WDT/Recover 0 → **P7 的 ESD 后台固件重载在这100轮没有实际触发**（NVT_LOG 是 pr_debug，成功路径不刷屏；NVT_ERR是pr_err会显示）。
- journal 仅 2 条 NVT 日志（input: NVTCapacitiveTouchScreen/Pen 注册），1 条 `dsi_dev_probe: dsi_get_phy: phy driver is not ready` 是 boot 早期 probe defer 的 benign 既有提示（之后正常 probe），不是运行期 DSI error。
- P6 vendor 源码未在现有工程中找到（只有 vendor DTBO/DTS 与旧笔记）；下一步如需验证 P6 要反编译 vendor display 模块或找原始 `dsi_panel` 实现。

## 6. P6 归属修正（11:18）
- git: `a9c46c568 drm: panel-novatek-nt36523: keep initialized power rails across unprepare` (2026-12-24, r5 patch 0064) 是 `rails_kept` 的引入 commit，**#151 baseline 只是继承**。
- 其前代码：`nt36523_unprepare` 会 `regulator_disable(ibb/lab/vdd/vddio)`；0064 改成成功后保留 rails、resume 跳 regulator_enable。
- 之前 web_search 找到上游 NT36523 驱动 patch（Shio 系列）但没有直接提供 vendor unprepare 行为；仍无法回答 vendor 是否每轮 power-cycle。

## 7. DSI dual write helper 的语义（11:20）
- `mipi_dsi_dual_dcs_write_buffer_multi`（drm_mipi_dsi.c:1021）是 **先写 dsi1，再写 dsi2**（串行，不是同时）。
- `mipi_dsi_dcs_write_buffer_multi`：只要 `ctx->accum_err` 已非0 → **直接 return**（后续写不再发）。第一条 link 失败时，第二条 link 同一条命令也不会收到。
- `mipi_dsi_msleep(ctx,delay)` 仅在 `accum_err==0` 时 msleep。
- ⇒ 任何一次 DCS 发送失败（-EIO等） = panel init 立刻半途而止，两路 DSI 寄存器可能不同步；只会 dev_err `sending dcs data ... failed` 并最终 return accum_err。#162 的 journal：`sending dcs data`=0、`failed to initialize panel`=0（这100轮正常）。**这是错误路径的缺口，不是本次条纹必然原因。**

## 8. P1 机制核对：drm_mode_config_reset 会 free/realloc state（11:24）
- `drivers/gpu/drm/drm_mode_config.c:279` 遍历 colorop/plane/crtc/encoder/connector 的 reset 回调。
- MSM `dpu_crtc_reset` (dpu_crtc.c:1147): 若有旧 `crtc->state` → `dpu_crtc_destroy_state()`（free），然后 kzalloc 新 cstate → `__drm_atomic_helper_crtc_reset`。`dpu_plane_reset` (dpu_plane.c:1731) 同理 free 旧 plane state 再 kzalloc。
- `drm_atomic_helper_resume` 在 #161 及之前先（不持 modeset 锁）做这一步 → 与并发 atomic commit 的 state 访问/交换存在 UAF/丢失竞态窗口；h2 先拿 modeset 锁再 reset，所以将其串行化。**这是 h2 为何可能和 B 有关的合理机制**（尚未用动态证据抓到，但源码成立）。
- `drm_mode_config_reset` 的 kernel-doc 明确：“drm_private_obj structures are expected to be stable across suspend/resume cycles, and drm_mode_config_reset() does not affect these structures.” → code-review #4（DPU 私有状态/rc_state/frame_pending 等不随 reset 复位）仍是一个独立的未消除候选；`dpu_crtc_reset`/`dpu_plane_reset` 只 make 新 state，并不清 `struct dpu_crtc`/`dpu_plane` 自己的运行字段。
- 没有 lockdep WARN/现成动态捕获；这是静态成立的竞争窗口，需更多证据证明其能造成非崩溃条纹。

## 9. 动态锁验证能力核对（11:26）
- `build-next/.config` 只有 `CONFIG_DEBUG_KERNEL=y`；**没有 `CONFIG_DRM_DEBUG_MODESET_LOCK`，没有 `CONFIG_PROVE_LOCKING`/`LOCKDEP`**（grep 无输出）。
- 所以此前“没有 lockdep WARN”**不能作为没有缺锁竞态的证据**；h2 的机制证据仍是源码分析 + 100轮行为学。
- 可能的后续动态验证：在诊断 build 中启用 `CONFIG_DRM_DEBUG_MODESET_LOCK`（drm_modeset_lock.c:83 的上下文跟踪），对照 pre-h2/h2 是否报 context/lock misuse；注意会改变时序、仅作诊断。

## 10. DRM core 文档对 state 生命周期的约束（11:31）

- `drm_atomic_state_helper.c:45-66` DOC：“Both the drm core and the atomic helpers assume that there is always the full and correct atomic software state for all connectors, CRTCs and planes available… after system suspend… simplest solution drm_mode_config_reset()… complete recipe in drm_atomic_helper_suspend()/resume().”
- `drm_atomic.c:49-86` state lifetime：`drm_atomic_commit` 在 prepare/commit 期间持有 old/new state 指针；“object states … kept alive as long as they are active in the device”；resume 时 `drm_mode_config_reset()` 把 object->state 换为 reset 后的新状态。
- ⇒ 若 reset 在不持锁时把 object->state free/替换，同时有 commit 在创建/使用 state，就违背“总是完整正确 state”的前提，可能 UAF/撕裂。h2 把 reset 放入 `DRM_MODESET_LOCK_ALL_BEGIN` 的锁区，消掉这一窗口；这与 #162 的行为学结果一致（尚无动态抓取）。

## 10.1 2026-12-27 12:45 内核代码复核：panel follower 的顺序与厂商 vmlinux 对照

- **实际 DRM core 顺序（不是推测）**：`drivers/gpu/drm/drm_panel.c` `drm_panel_enable()` 在持 `panel->follower_lock` 时先调用 `panel->funcs->enable`（若有），再 `backlight_enable()`，**最后**才遍历 followers 调用 `panel_enabled`（270–278行）。Y700 的 `nt36523_panel_funcs`（`panel-novatek-nt36523.c:1191–1194`）只有 `.disable/.prepare/.unprepare`，**没有 `.enable`**。因此当前 core 的正常串行路径是：`DSI pre_enable`（PHY/host power_on）→ `nt36523_prepare`（reset+init）→ DSI video enable → `drm_panel_enable`（无 panel enable 回调、先 backlight）→ `nt36xxx_panel_enabled` → `flush_workqueue(event_wq)` → `queue_work(resume_work)`。故 P4/H1b 的“重传固件与 panel reset/init 抢跑”在当前主线实现中**不成立**（异步只是安排在 panel enable 之后，不是与 reset 并发）；不能以加 delay 解释A。对应的关闭侧 `drm_panel_disable()`（315–337行）先调用 followers 的 `panel_disabling`，再 backlight/panel->disable；`nt36xxx_panel_disabling` 先 flush 再同步 `nvt_ts_suspend`，也未重叠。
- **共享 TDDI 的表述修正**：驱动层没有给触摸节点独立 reset-gpios 只能说明触摸 driver 不单独拉线，**不能推出 panel reset 不会复位 TDDI 触摸区**。`nt36523_unprepare()` 在 `panel-novatek-nt36523.c:1125–1132` 明确把 panel reset 拉低（逻辑1）；厂商/同芯片资料都说该 TDDI 的 panel reset 会清触控SRAM，这正是要把重下固件放在 prepare 之后的原因。当前用 panel follower 正是正确方向；之前“共享复位线排除”仅能理解为驱动不重复操作同一GPIO。
- **当前内核 driver 在 resume 中的实际行为**（`nt36xxx.c:1973–2034`）：持 `ts->lock` → `nvt_update_firmware()` → 无论 `nvt_update_firmware` 返回什么都继续 `nvt_check_fw_reset_state(NORMAL_RUN)`（ret 被第二次调用覆盖；download失败仍检查）→ 即使 A3 检查失败也 `nvt_irq_enable(true)`、清/排 ESD、`bTouchIsAwake=1`、`disable_pen_input_device(false)` →解锁。`nvt_check_fw_reset_state`（549–584）每次读 EVENT_BUF+0x60六字节，间隔10ms，NORMAL_RUN上限200次(~2s)。它只读取观察，不主动让固件走REK；返回失败后下一层只做了“开IRQ让WDT救”，没有合规恢复设计。
- **官方原版内核 vmlinux 对照（`work/stock-4.19.elf`，IDA Hex-Rays已确认）**：
  - `nvt_drm_panel_notifier_callback @0xffffff8008b61a68`：未唤醒且 blank=0 时拿 mutex → `nvt_update_firmware("novatek_ts_fw.bin")`；**只有update成功才调用`nvt_check_fw_reset_state(0xA1)`，且返回值未使用** → 无论检查结果都enable_irq、`bTouchIsAwake=1`、解锁、`complete(&tp_completion)`、`nvt_set_charger(usb_in_out)`、`queue_work_on(...,&ts_restore_cmd_work)`。因此 vendor正常从不等A3；不能把“只等REK”直接当修复（#75已证会all-FD/WDT）。
  - vendor `nvt_set_charger @0xffffff8008b5f7e8` 实际是拉HOST_CMD页后写两字节：未充电路径 `0x50←0x51`，充电路径 `0x50←0x53`（另有20ms sleep/ts lock）；`nvt_restore_cmd_func @0xffffff8008b61fe8`再次 set_charger，再 edge reject/game mode。我们的驱动全文没有 set_charger/restore_cmd（只有pen的0x7B host cmd）。所以“厂商检查后还会发一组host命令”是事实；但现无证据这些命令影响REK校准，不能把它断言为解药。它是需要优先核实的厂商差异（可能只是充电/边拒/游戏模式状态恢复）。
  - 这组后续命令的具体值已反编译：`nvt_set_charger`写`0x50←0x51`(未充电)或`0x53`(充电)；`nvt_edge_reject_set`按模式写`0xBA/0xBB/0xBA/0xBC`；`nvt_game_mode_set`调`nvt_ext_cmd_store(0x79, 0/1/2)`。它们都通过HOST_CMD机制发给固件，主要在恢复边拒/游戏模式/充电状态，像用户态功能状态恢复；没有证据是REK校准必需项。
  - 与主线头文件对齐：`nt36xxx.h:203–204`定义`EVENT_MAP_HOST_CMD=0x50`、`EVENT_MAP_HANDSHAKING_or_SUB_CMD_BYTE=0x51`，所以vendor写`0x50←0x51/0x53`确实是在EVENT_BUF的HOST_CMD字节写命令，不是写别页寄存器。固件中0x2FE50/51有多处消费者(如1151C读2FE50判断触摸状态命令)，但尚未追踪所有HOST_CMD号到最终处理分支；0x51/53对REK是否有关仍不能从静态下结论。报告里把它列为“厂商后处理存在而主线缺失”的事实与待证假设，不当作已确认修复。
  - 对固件里立即数`0x51/0x53`的搜索不能和HOST_CMD号混为一谈：例如`sub_40BE..40FE`用0x50→0x51→0x52→0x53是**0x2FEF0内部协议状态**的握手/轮询(配置到`sub_DE60/DE60清位`)，不是`nvt_set_charger`的HOST_CMD分支。要证明vendor0x51/0x53作用，需先找到固件消费EVENT_BUF.HOST_CMD(0x2FE50)的异步入口/命令表；现有静态笔记尚未定位该入口，不能把值相同当同一协议。此项为下一步内核-固件对照的明确缺口。
  - 再看厂商命令传送实现：`nvt_cmd_store @0xffffff8008b64800`在ts lock内set_page(EVENT_BUF|0x50)，CTP_SPI_WRITE两字节`[0x50, cmd]`→msleep20→CTP_SPI_READ从0x50读2字节直到返回ack字节0；最多重试5次（每次20ms），非零最终error。`nvt_ext_cmd_store @0xffffff8008b64aa0`写三字节`[0x50, cmd(0x79), val]`后同样轮询ack。故vendor的set_charger/edge/game恢复是同步等固件应答的HOST_CMD事务，不是只丢进缓冲；主线只保留pen的0x7B写无ack轮询。此进一步说明两驱动post-resume协议不同，但仍不证明这些cmd与REK校准直接相关。
  - vendor `nvt_update_firmware` 会缓存`request_firmware`并置`request_and_download_normal_complete`，但成功路径仍执行下载；这与当前“每次resume重下”的实质相同。vendor `nvt_check_fw_reset_state @0xffffff8008b5f088` 对INIT=11次、其他=51次，接受`[a1,0xAF]`；我们改成200次并坚持A3，是已知有意差异。
- **内核侧判定与依赖顺序假设**：当前主线用panel follower放在真正panel enable之后，顺序比旧vendor notifier更清晰，无证据表明内核并发/延迟是A的原因；厂商差别集中在“不等待A3、检查后无条件enable_irq并发后续HOST_CMD”。`nvt_ts_resume`在等A3期间保持host IRQ disabled且不发送vendor的后续命令；若A3依赖host中断服务或HOST_CMD应答，就构成“主机等A3、固件等主机”的依赖倒置。vendor在A1后即开IRQ/发命令，与此方向相符；但#75只模仿“REK就开IRQ”就触发all-FD/WDT，说明若该依赖存在也必须按固件状态正确服务，不能简单提前读取或放宽判据。现未有固件host命令/中断服务的证据，不能断言这是根因。

## 11. 2026-12-27 20:0x 原厂电源语义复核（P6/P12 的后续）

- 本机 board-id `0x2010008` 的 `work/vendor-dtbo-entries/01.dts` 中，`qcom,pm8150l@5/qcom,amoled` 使用 **`qcom,qpnp-amoled-regulator`**，`ab@de00`/`ibb@dc00` 只有 `qcom,swire-control`、没有 `qcom,aod-pd-control`。原厂 `qpnp_ab_regulator_enable/disable`、`qpnp_ibb_regulator_enable/disable` **只改软件 enabled 标志**；`set_mode` 在本机只存模式；`set_voltage/get_voltage` 返回 0。vendor 在这块板上**从不写 0xdc46/0xde46**。
- 原厂 `dsi_panel_pwr_supply`（panel 的 `qcom,panel-supply-entries = <0x1b>`）包含 `vddio/vdd/lab/ibb` 四路；`dsi_pwr_enable_vregs()` 对四路都调用 `regulator_enable/disable`，但 **lab/ibb 只是软件计数，真正被上下电的是 vddio/vdd（RPMH LDO）**。此外原厂 `dsi_panel_post_unprepare()` 还做 `lcd_set_bias(0)` + `turn_on_ktz8866_hw_en(0)`，`dsi_panel_power_on()` 反向恢复；主线 KTZ8866 驱动只做背光，不随面板切换 LCD bias/hw_en。
- 原厂 01.dts 还含 `qcom,lcdb@ec00`（`qcom,qpnp-lcdb-regulator`）但 **`status = "disabled"`**，且 display supply 的 lab/ibb 指向 ab@de00/ibb@dc00 的 AMOLED phandle；所以不能用“PM8150L 有 LCDB”来替代 Y700 的 AB/IBB 路径。主线新增的 `qcom-lcdb-regulator` 不适用于本机这个已禁用的节点。
- downstream `qpnp-labibb-regulator.c` 的 `IBB_ENABLE_CTL` 位义：`BIT(6)=SWIRE_RDY`、`BIT(7)=MODULE_EN`；主线 `qcom-labibb` 的 `enable_mask=0xC0`、`enable_val=0x80` 会在 enable 时清掉 bit6。vendor `qpnp-amoled` 从不写 0xdc46。这个直接位操作与 SWIRE 控制冲突，是 r3 timeout 与 A 型的强候选结构原因。
- 主线把 `pm8150l/labibb` 绑定到 `qcom,pmi8998-lab-ibb`，其 enable 写 0xdc46/0xde46 bit7，`is_enabled` 读回 `(0x46&0xC0)==0x80`；这与 PM8150L 的 SWIRE/软件-only 语义不匹配。r3 的 `ibb: Enabled check timed out`/`-110` 与“`state` 显示 disabled 但屏正常”都与此吻合。
- 因此 **P6 的 `rails_kept`（patch 0064）不仅跳过 LAB/IBB，还跳过 vddio/vdd 的 power cycle**；原厂每次 suspend/resume 都会对 vddio/vdd（以及 KTZ8866 bias）做真实上下电。主线当前 resume 只剩 RESX 复位 + SPI 0x69 软复位。这个结构性偏离是 A 型目前最强的静态候选（中–强，因果尚未实机验证）。
- 原厂 off-command 是 `0x28 wait 10ms → 0x10 wait 120ms`；主线 `nt36523_disable()` 两条命令后只 `msleep(70)`。见 `docs/a-type-deep-audit-20261227.md` §2.3/§6。
- **更正**：r4 曾同时移除 panel 的 lab/ibb supply 并禁用 labibb 节点，不能简单用 `regulator_late_cleanup` 解释 r4 花屏；但新方案若用 fixed regulator 建模 lab/ibb，仍必须 `regulator-always-on`/`regulator-boot-on`，否则注册后无人使用会被 late cleanup 关掉。
