# Y700 移植与休眠修复经验总结（面向后续移植项目）

> 目的：把 Y700 TB-9707F 从 0 到可日常使用系统（r9→r12）的经验、失败路径、
> 休眠系统修复方法沉淀下来，供后续 SM8250/ARM64 平板移植参考。当前正式版本：
> **Y700 Final r12**，内核 `7.3.11-y700-r12 #1`。
> 详细时间线见 [status.md](status.md)，构建步骤见 [build-from-zero.md](build-from-zero.md)。

## 1. 先记住结论

1. **A 型和 B 型不是同一个 bug**。B 型（无日志横向色带/条纹）由 0090/h2 修复；
   A 型（s2idle resume 后全黑屏，NVT timeout/WDT）根因未解，由 0091/YRB2→YRB3 做
   内核级自动恢复兜底。
2. **YRB2/YRB3 不是根因修复**。A 型仍会发生；它把“黑屏卡死”变成一次约 0.64s 的
   display-only DRM recovery，不重启、不跳过 s2idle、不依赖用户态、不改电压/时钟。
3. **时间线索要测真实 wall time**。s2idle 下 dmesg 的 PM entry/exit 时间差不代表
   休眠时长（时钟停，常见都约 1.6s）；用 loop 日志/单调时钟算实际周期。
4. **不要把随机通过当修复**。vendor1 30s 150/75 轮通过曾误以为修好，复跑 cycle1
   就 WDT；post-off wait 300ms 一次到 cycle75，500ms 反而 cycle9。必须有对照、
   足够样本、重复验证、失败计数。
5. **dmesg 干净 ≠ 显示正常**。r4 禁 LAB/IBB 后日志无错但花屏；必须目视 + DPMS/
   输入设备/触摸事件/系统状态一起验。
6. **只写 boot_a**。硬件安全优先于一切进度；不确定的电压/电流/时钟/GPIO 参数
   宁可保持原厂或不启用驱动。

## 2. 项目/版本背景

- 设备：Lenovo Legion Y700 Gen1（TB-9707F，SM8250-AC，12GB/256GB）。
- 系统：Linux 7.3.11-y700 + Ubuntu 26.04.1 ARM64 + 标准 GDM/GNOME 50.1 Wayland。
- 关键基线：
  - `y700-7.3.10-s2idle-baseline`（#164，`ac16bd316`）：B 型修复后的安全基线，
    仍会发生 A 型；是回退首选。
  - `y700-7.3.10-r7`（YRB1，`a177aa34f`）：首次加入 DRM display-only recovery。
  - `y700-7.3.10-r8`（YRB2，`940352285`）：在 r7 上做全量补丁/配置审计：
    0091 加固（header/Kconfig/指针同步/清理/atomic/防嵌套）、删除重复
    set_drvdata、修复 6 个源文件 mode、单一正式 config。
  - **`y700-7.3.11-r9`（YRB3，`17be6a1a3`）**：把上述 103 个提交重放到
    Linux 7.3.11；0075 fastrpc 已在上游，重放时跳过；官方配置关闭
    `DEBUG_INFO`/`DEBUG_FS`；vmlinux 68M、无 debug sections。
- 关键 patch：0063（charger suspend guard）、0064（rails_kept）、0090/h2（B 型）、
  0091（DRM recovery）、0092（审计 cleanup）。上游原始 patch 保留原作者。

## 3. B 型：已修复的条纹问题

### 3.1 现象与定义

- **B 型** = s2idle resume 后屏幕出现无日志的横向色带/条纹，可能伴随 NVT WDT；
  **不是** A 型的全黑屏。
- 现场曾在同秒看到 QCA6390 WiFi SMMU context fault，但 display/WiFi 不在同一
  IOMMU group，后续同类 fault 无条纹；因果未证，不能把它写成根因。

### 3.2 修复 0090/h2

- 问题在 DRM resume 路径：`drm_atomic_helper_resume()` 里 `drm_mode_config_reset()`
  不在 modeset 锁保护下，与并发 modeset/panel 操作产生竞态。
- 0090/h2 将 `drm_mode_config_reset()` 移到 `DRM_MODESET_LOCK_ALL_BEGIN(...)` 之后
  （持有 modeset 锁时 reset）。
- 对照证据：
  - `#163`（clean+v4，无 h2）第 6 次 s2idle 出条纹 + WDT；
  - `#162`（h2）连续 100 轮 s2idle 无条纹、WDT0；
  - `#164` 新 baseline 再 50 轮无条纹。
- 经验：B 型是 **锁/时序**问题，适合单变量 A/B 对照；不要用用户态 DPMS 重初始化
  掩盖，也不要退回旧 workqueue 裸调 `drm_panel_*`。

### 3.3 与 A 型的边界

- B 型修复不解决 A 型。A 型在 #164 50 轮内仍出现（NVT `NORMAL_RUN` timeout，
  DPMS off→on 才恢复黑屏）。必须分开定义、分开统计、分开回归。

## 4. A 型：根因未解，YRB2 是兜底

### 4.1 现象

- s2idle resume 后全黑屏，触摸可能失效；dmesg 常见 NVT `nvt_check_fw_reset_state`
  timeout（state A1/62）、`firmware not NORMAL_RUN`，或 WDT all-0xFD/0xFE；
  `0x3F061` bit2 健康=1、失败=0；FW history 活跃环尾 `0x2B` 指向 `sub_136A`。
- A 型不是每轮必现：短休眠（alarm5/sleep3，约 10s/轮）常在 cycle5–34 失败；
  长休眠更少但**不绝对**：vendor1 30s 曾 150/75 通过，复跑 cycle1 WDT；
  baseline 30s 也曾在 cycle50 timeout。

### 4.2 已确认的根因入口

- 固件向量表 NDS32 interrupt 45（`0x12c + 45*4`）= **int_mask3 bit4** → `sub_136A`。
- `sub_136A` 只做：写 `858E(0x2B)` → nullsub → `sub_2296()` → `sub_E6AE`；
  `E6AE` → `EFBC` → `2296` → `E684` 填 0xFD（panic-FD）→ `2C54(1)` → 死循环；
  host IRQ 读到 all-FD/FE → `nvt_wdt_fw_recovery` → 驱动重下固件。
- 136A **不读任何状态/中断源寄存器**，固件无 timer/watchdog/心跳/约 1000ms 阈值；
  它不是软件定时器，也不是 host 心跳依赖。硬件中断源在固件/公开资料里没有名字。
- 3F061 bit2=1 健康、0 失败；0x2FEF6==0xEC 是 TDDI mailbox ack，0x11 handler 会等
  两次且无超时；这些是症状/次生路径，不是最终根因。

### 4.3 已排除/失败的 host 候选（不要重复）

- **vendor1**（REK gate 提前开 IRQ/awake + 0x51 resume）：150/75 通过是运气；
  复跑 cycle1 WDT；把 A1 timeout 变成 A1 WDT。
- **vendor1full**（REK+charger+edge+game restore）短休眠 cycle3 WDT；
  **vendor1full-a3**（A3 gate + unlock 后异步 restore）cycle24 WDT。
- **P1–P4** 电源/时序/偏置：固定 rails、vddio/vdd cycle、vendor off timing、
  KTZ8866 bias 等，cycle3/10/15/28/2/26 等失败；未稳定修复。
- **fps120**：错改 elish 序列（cycle16 WDT）、修正 Y700 init（cycle8 A1 timeout）、
  runtime post DCS（cycle31 WDT）均失败。
- **0x11 ack-poll / 200ms 延时**：每轮 ack timeout，cycle34 A1 timeout。
- **no-0x11**（跳过 touch deep-sleep 命令）：cycle24 A1 timeout。
- **post-off wait**：300ms 一次 74/75 通过、第75轮失败；500ms cycle9 失败；
  不是稳定改善。
- **旧 0076/0077 从 workqueue 裸调 drm_panel_* / flush_work / PM notifier /
  power_on guard**：不合规，曾造成 DRM/DSI/PLL 错误；0087 删除是安全止损。
- **0069 MHI keep-DMA**：上游反对，revert；去掉后 SMMU fault 仍在。
- **用户态 ScreenSaver/DPMS 恢复**：用户明确拒绝；不是内核方案。

### 4.4 用户接受的内核级兜底（YRB2/0091）

- 机制：touch `NORMAL_RUN` timeout 或 WDT 错误 work → `msm_kms_recover_display()` →
  `drm_mode_config_helper_suspend()` → `msleep(20)` → `resume()`。
- 只重走 display/panel suspend-resume，不重启、不跳过 s2idle、不改电压/时钟；
  带 pending/active 防重入。
- YRB2 加固：正式 header `include/linux/soc/qcom/msm_kms_recovery.h`；Kconfig
  `depends on SPI && DRM_MSM_KMS`；`READ_ONCE/WRITE_ONCE` 保存 `drm_device`；
  DRM unregister 清理；touch remove `cancel_work_sync`；atomic active；若
  `mode_config.suspend_state` 已存在则返回 `-EBUSY` 拒绝嵌套 suspend。
- 验证数字：
  - r7 代码（恢复语义与 r8 相同）两轮 75 轮短休眠：150 轮、20 次自动恢复
    （含 4 次 WDT）全部成功；
  - 长休眠 3 轮 sanity：无误触发；
  - r7 20 轮 sanity：2 次恢复；r8 20 轮 sanity：1 次恢复；
  - 每次 DPMS On，`WARNING/Call trace/BUG/DRM_ERROR/PLL=0`；正式 r8 无 debugfs。
- **限制**：A 型仍会发生；这是非上游跨子系统兜底，不是根因修复；不能保证所有黑屏
  类型。恢复失败时要回退 #164 并记录。

### 4.5 A 型/休眠修复的方法学（给后续项目）

1. **先定义 A/B 型，分开统计**；不要把所有 resume 黑屏混为一谈。
2. **先做只读证据**：dmesg、固件向量表/ILM、寄存器快照、FW history、状态寄存器；
   不要先试电源参数。
3. **时间要测实际 wall time**：s2idle 下 PM entry/exit 时间差不代表 wall sleep；
   用 loop 日志/单调时钟，记录 alarm、sleep、实际周期。
4. **单变量对照**：同一镜像、同一配置、同一采集；先复现健康态，再改一个变量。
5. **样本要够**：75 轮是基线；单次 30/150 通过不算修复；失败循环要记录 cycle、
   succ、timeout/WDT、DPMS、亮度、是否恢复。
6. **观察者效应**：每 retry 采寄存器/频繁轮询可能改变时序；把诊断和正式验证分开，
   正式版本不含 A-DIAG/debugfs。
7. **不要混淆计数**：`suspend_stats.success` 在 A 型 timeout 也会先 +1；`firmware not
   NORMAL_RUN` 字符串可能同时出现在错误与 recovery 日志中，导致 nf 误计数。
8. **只读状态优先**：136A 无状态寄存器时，不要猜写未知寄存器/电压/时钟；没有
   硬件中断源资料就承认 blocked。
9. **妥协要显式**：YRB2 是用户批准的内核兜底；记录非上游性质、验证边界、回退路径；
   不能伪装成上游根因修复。
10. **安全回退**：只写 boot_a；保留 #164、r7；boot 卡住长按电源 10–15s；不写
    boot_b/dtbo/vbmeta；不上锁 bootloader。

## 5. 补丁/配置/文档审计经验

- **全量审计会抓到“看似无害”的真问题**：
  - v7.3.10 基线已经包含 `i2c_set_clientdata` / `dev_set_drvdata`，旧 patch 又加了
    一次，形成重复调用；r8/0092 删除。
  - 6 个 Y700 源文件 mode 100755；统一 100644。
  - 0028 patch 文件曾与最终树不一致：最终树用干净 v4（`809f5847d`），不是 v1
    `4e895c4f6`，也不是带 T5 诊断的 `25b6e178b`；v5 目前未查到。
  - 0019 patch 文件缺 `diff --git`/diffstat 截断（已从 WSL commit 重新导出）；0089
    是一个文件两封 mbox（已拆为 0089a/0089b）；River patch 缺 SoB（已补齐）。
- **单一正式配置**：只保留 `kernel/config/y700-rb2.config`；旧 lean/display/old
  config 删除；`olddefconfig` 会改变 LTO/DVB/SQUASHFS 等 35 项，必须用最终
  `.config`，不能只改 LOCALVERSION 后拿旧配置。
- **构建脚本要 tracked**：`scripts/build_boot.sh` 必须内置 `Y700_CMDLINE_EXTRA`
  （stock 充电参数）、正确 BUILD_DIR、`y700-initramfs-next.cpio.gz`、`r8` 输出名；
  不要依赖未跟踪 `work/` 脚本。
- **文档要收敛**：README 只保留当前发布块 + 索引；历史放 status/patches README；
  不要让多个“最终正式版”横幅并存；旧内部 r7=#71 与正式 r7/r8 必须消歧。
- **隐私**：真实 MAC/IP/邮箱/SSID/序列号不提交；`incident-0706/` 已移入忽略的 work。
  作者署名邮箱/上游 patch 作者是规则例外。

## 6. 其他子系统的移植教训（摘要）

- **音频**：CS35L45/WCD9385；44.1/48k 原生、24-bit S32_LE；不要重开 88.2/96k；
  PipeWire 测试先看实际 sink/source。r12：QQM 44.1 kHz 在 256 帧 quantum 下持续
  xrun/爆音/卡顿；最终需要 `default.clock.min-quantum=2048`（sink 实际 1024 帧）
  加 QQM 的 PulseAudio 缓冲规则（节点 44.1=2048、48k=2230 帧），44.1/48 各 60 秒
  ERR=0；不要急着禁用 44.1。
- **相机**：先确认 CFA（前 GRBG/后 BGGR）和硬件链路；ISP 是自研用户态；V4L2
  streamoff 必须正常，避免强杀造成 WARNING；GT9768 AF 用缓存 + hill-climb。
- **传感器/旋转**：SLPI + iio-sensor-proxy 属性广播；DTS rotation + 180° mount
  matrix；不要恢复旧 autorotate helper；自动亮度默认 disabled。
- **充电**：不要改 FV/FCC/ICL 绕过；先查 ICL/AICL；stock policy 必须带 cmdline；
  AICL 滞留时重启可恢复；45W PPS 需泵，未移植。
- **显示/触控**：ABL-DTB、rails_kept、0090/h2、0091/YRB2；不要退回旧 panel reinit。
- **启动/恢复**：只写 boot_a；等 30–35s；boot 卡住长按电源；救援镜像保留；记录
  每次 uname/SHA；目视验证。

## 7. 推荐的项目收尾/发布 checklist

1. 代码：作者/SoB 检查；`git diff --check`；编译（WSL ext4）；实机 boot/sanity。
2. Patch：全部 patch 头/结构/重复/SoB/文件 mode/历史失败标记；0091/0092 可重放；
   0028 与最终树一致（v4 clean）。
3. Config：单一正式 config；`olddefconfig` 后与构建实际 `.config` 一致；关键选项核对。
4. 文档：README/AGENTS 当前版；build-from-zero、porting-lessons、patch-config-audit；
   status 最新节；lessons-learned A/B；patches README 总数/状态。
5. 发布：commit（River Zhou）→ annotated tag（River Zhou）→ push origin/github →
   `git ls-remote` 核对；保留 r7/#164 回退；最终设备状态记录（DPMS On、brightness、
   battery、无 active unit）。

## 8. 2026-12-28 追加：升级到 Linux 7.3.11 / YRB3 / r9

- 通过代理 + Google kernel mirror 的 git 方式拉取 `v7.3.11`
  （`5e357b17c0c...`，2026-12-23）；在 `y700-7.3.11-rebase` 上把 7.3.10 的
  104 个提交 rebase，只有 0075 fastrpc 冲突并确认 **7.3.11 已包含同修复**，跳过；
  其余 103 个提交按原语义重放（最终重命名分支 `y700-recovery-baseline3`）。
- 0075（`misc: fastrpc: fix context leak and hang on signal-interrupted invoke`）现在是
  上游 7.3.11 内容；保留 patch 文件作历史，但不再应用。
- 7.3.11 的 0028 干净 v4 变为新 commit `07d02227d`；0090/h2 变为 `86f11bf80`；
  0091/0092 变为 `ca565f49d` / `17be6a1a3`；其余 patch 文件已从 7.3.11 提交重新导出。
- 官方配置 `y700-rb3.config` 由 r8 配置 `olddefconfig` 生成，并显式关闭：
  `CONFIG_DEBUG_INFO_NONE=y` + `# CONFIG_DEBUG_INFO is not set`、
  `# CONFIG_DEBUG_FS is not set`；保留 `CC_OPTIMIZE_FOR_PERFORMANCE=y`、ThinLTO、
  PREEMPT、schedutil、HZ=250。注意 `DEBUG_INFO` 是隐藏 bool，必须先选
  `DEBUG_INFO_NONE` 再显式 disable，否则 olddefconfig 会保留 `DEBUG_INFO=y`。
- r9 构建：`7.3.11-y700-rb3 #1`；Image `59a00fa3...`；boot
  `boot-y700-7.3.11-r9.img` SHA256 `acab1dba...`；vmlinux 68M（r8 带 debug info
  766M），无 debug sections。
- r9 刷机后 GDM 已关闭自动登录（`AutomaticLoginEnable=false`），亮度恢复正常
  **1234/2047**（旧测试脚本用的 102 太暗，已修正）。半自动 80 轮：手工 Wayland 登录后
  由 `y700-a-manual80-wait.service` 启动 `y700-a-manual80-run`；每轮 suspend 后等用户
  按电源键，恢复后 6s 再 suspend，共 80 轮，无 RTC 唤醒。
- 教训：**亮度“正常”是 1234/2047，不是 102**；文档/脚本不能把旧测试的 brightness 1
  或恢复值 102 当正常。**自动登录**检查 `/etc/gdm3/custom.conf` 的
  `AutomaticLoginEnable`，并确认登录 PAM 是 `gdm-password`（手动）而非 `gdm-autologin`。
- r9 80 轮手工回归结果：cycle75 一次 A 型 timeout（A1/0x66）→ `A-type display
  recovery start/done`（约 0.61s）；**recovery 没有清掉条纹**，用户重新唤醒一次
  （cycle76，即第二次 suspend/resume）才恢复；cycle76–80 正常，`REC=1 DONE=1
  WDT=0`，`WARNING/Call trace/BUG/DRM_ERROR/PLL=0`。0090/h2 仍在树中，因此这次
  不是独立的标准 B 型回归，而是 A 型 timeout 后 recovery 未完全清屏的限制。

## 9. 2026-12-29：r11 的 AICL 热插修复与桌面输入经验

- **充电协商成功 ≠ 正在充电**。标准 PD 充电器热插后可能 TCPM 报 9 V/3 A、
  `USBIN_CURRENT_LIMIT_CFG=0x3c`、`USBIN_ADAPTER_ALLOW=0x02`、充电使能=1，但
  `ICL_STATUS=0x00 / AICL_STATUS=0x12`，PMIC 输入电流≈0、电量计放电。必须同时看
  `bq27z561` 的 `status/current_now` 和 PM8150B 的 `0x107/0x108`，不能只看
  `pm8150b-charger.status=Charging`。
- **AICL_CMD 语义要按 vendor**：只写 `AICL_CMD=1`（RERUN）可能无效；vendor
  `smblib_run_aicl()` 的 `RESTART_AICL`（bit1）才能把锁住的状态机重新启动。只在 ICL
  数值变化时重启仍不够：快速重插可能 ICL 值不变，必须由 `usbin-plugin` IRQ 标记并
  在每次 PD allow/合约更新后 restart。只重启 AICL 状态机，不改电压/电流/PDO，
  不覆盖 AICL 运行时保护限流。
- **GNOME OSK 内建自动逻辑**：GNOME Shell 的 `KeyboardManager._syncEnabled()` 为
  `enabled = screen-keyboard-enabled || (touch_mode && last_device_is_touchscreen)`。
  `screen-keyboard-enabled=true` 是“强制始终显示”，不是“允许自动显示”；应保持
  false，让 GNOME 在接实体键盘/鼠标（touch_mode=false）时自动隐藏。
- **电脑模式方向记忆**：GNOME 在 `PanelOrientationManaged=false` 时不管理内置屏方向。
  单独的 user service 只在检测到真实键盘/鼠标且 `orientation-lock=false` 时保存/
  恢复 DSI-1 transform；不要抢平板模式的 iio/Mutter 原生自动旋转，也不要改
  `monitors.xml` 的临时布局。
- **发布 r11**：0094 作为正式补丁，配置改名 `y700-r11.config`，构建目录
  `build-r11`；验证无 DEBUG_INFO/DEBUG_FS、15 次热插和正式 boot_a 回读后再打 tag、
  推双远端。候选内核的临时诊断模块/工具不得进入正式树或仓库。
- **发布 r12**：配置 `y700-r12.config`（`CONFIG_FUSE_FS=y`、localversion
  `-y700-r12`），构建目录 `build-r12`；r12 无新增代码补丁，内核源码仍为 r11
  commit `729af9bf0bc4`。FUSE 内建与 PipeWire min-quantum=2048 + QQM 缓冲规则
  实机验证后再打 tag、推双远端。
- **关机与 charger mode（r15.8）**：拔掉充电器关机由 PSCI `SYSTEM_OFF` 真正断电；
  关机耗电测试必须用普通重启做对照，不能把启动负载/电量计校准误算成漏电。接充电器
  关机时 bootloader 会传 `androidboot.mode=charger`，initramfs 必须识别并停留在最小
  文本充电模式，拔掉充电器后自动断电；否则 rootfs 会启动完整 GNOME。触摸
  `nvt_ts_shutdown()` 应调用 `nvt_ts_suspend()` 进入 deep sleep（0134）。
