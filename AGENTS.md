# Y700 (TB-9707F) 工程协作指南

本文件是 Y700 仓库的操作入口。先读 [README.md](README.md)、[docs/safety.md](docs/safety.md)、
[docs/status.md](docs/status.md)、[docs/porting-lessons.md](docs/porting-lessons.md) 和
[docs/build-from-zero.md](docs/build-from-zero.md)。时间基准：**2027-01-01（Asia/Shanghai）**。

> **交接文档**：当前 r15.8 状态、dmesg/启动审计与优化先读
> [docs/dmesg-boot-audit-2027-01-01.md](docs/dmesg-boot-audit-2027-01-01.md)、
> [docs/shio-review-2027-01-01.md](docs/shio-review-2027-01-01.md)、
> [docs/community-2027-01-01.md](docs/community-2027-01-01.md)、
> [docs/status.md](docs/status.md) 末尾 r15/r15.8 节和 [patches/README.md](patches/README.md)。
> [docs/handover-2026-12-30.md](docs/handover-2026-12-30.md) 与 §7.1.1 仅作为
> 2026-12-30 阶段历史记录保留。

> **文档隐私规则：** 任何文档都不得写入用户名、密码、登录凭据、IP 地址、MAC 地址、
> 序列号或私人邮件地址。访问方式/凭据只保存在本机或密码管理器，不提交到仓库。
> 文档中的 `<user>`、`<IP>`、`<MAC>` 等均为占位符。**例外**：项目作者署名
> `River Zhou <riverzhou2000@163.com>`、上游 patch 原作者署名和公开上游邮件列表引用
> 不属于私人凭据，必须保留。

> **作者与署名规则（2026-12-28 用户要求）：** 本项目新增或修改的 Git 提交、patch
> 的 `From:`/author、`Signed-off-by:`/`Co-developed-by:` 必须使用
> **River Zhou <riverzhou2000@163.com>**。**禁止**使用任何 agent/占位作者署名。
> 上游原样引入且未修改的 patch 保留原作者署名；只要对本项目 patch 做了实质修改或
> 由本项目新建，就必须改为 River Zhou。提交前检查：
> `git log --format='%an <%ae> | %cn <%ce>'` 与 `grep '^From:' patches/*.patch`。

> **大文件/管道 8 KiB 截断红线（2026-12-28 事故，必须避免再犯）**：
> 禁止用 Windows 管道、`subprocess` 捕获或命令替换把 `git format-patch` 等大输出写进
> `patches/`。r9 刷新时有 5 个 patch（0013/0015/0016/0018/0057）在正好 **8192 字节**
> 被截断，因为大输出经过了 8 KiB 的 Windows 管道。所有大文件/patch 导出必须在 **WSL 内
> 直接重定向到文件**：
> `git format-patch -1 <commit> --stdout > /mnt/d/GitHub/Y700/patches/<file>.patch`
> （或用 WSL 脚本/`tee` 写文件）；写后必须 `wc -c`、尾部检查、`cmp`/`git apply --check`
> 校验，禁止用“看起来已生成”代替校验。详见 [docs/status.md](docs/status.md)
> 的“r9 patch 导出截断修复”节。

> **2027-01-01 当前正式维护版本：`y700-7.3.11-r15.8`（Y700 r15.8）**：
> 内核 uname **`7.3.11-y700-r15 #3`**；内核源码 branch/tag `y700-7.3.11-r15.8`，
> commit `d651c8c3eb59`（父 `dccc9f0bb5a8` = r15 内核基线）。
> 正式 boot `artifacts/boot/boot-y700-7.3.11-r15.8.img`，31,510,528 B，SHA256
> `0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`；Image gz SHA256 `37b4f6c893e1056c57c99a7b15c7d781511ffd95b7aee38448726959ae362463`；DTB SHA256
> `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。唯一正式配置 `kernel/config/y700-r15.config`
> （`CONFIG_LOCALVERSION="-y700-r15"`、`CONFIG_FUSE_FS=y`、`CONFIG_NR_CPUS=8`、
> `# CONFIG_KALLSYMS_ALL is not set`、`CONFIG_SECURITY_LANDLOCK=y`）。
> 正式内核无调试信息：`DEBUG_INFO_NONE=y`、`DEBUG_FS` 关闭，vmlinux 无 debug/BTF 节；
> 优化为 `CC_OPTIMIZE_FOR_PERFORMANCE` + ThinLTO（不是 O3/PGO/BOLT）。
> 编译参数额外启用 `-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics`。
> 正式版本 tag：`y700-7.3.11-r15.8`；历史 tag `y700-7.3.11-r15`/`r14`/`r13`/`r12`/`r12.1`/`r11`/`r10`/`r9` 保留。
> **r15.8 维护修复**：新增 0134，NVT 触摸驱动在 `nvt_ts_shutdown()` 中调用
> `nvt_ts_suspend()`，关机前把触摸 IC 置入 deep sleep；initramfs 识别 bootloader
> 的 `androidboot.mode=charger`，接充电器关机时停留在最小文本充电模式
> （`Y700 CHARGER MODE`），不启动 systemd/GNOME，拔掉充电器自动断电。拔充电器正常
> 关机仍由 PSCI `SYSTEM_OFF` 彻底断电；10 分钟关机耗电与普通重启对照相当，没有可
> 测量的额外漏电。详见 `docs/status.md` r15.7/r15.8 节。
> **r15 修复**：修复 DSI deferred-probe 误报 `*ERROR*`（0131）、FastRPC DMA mask
> 顺序警告（0132）、rx_macro `reg_defaults` 未排序警告（0133）；`NR_CPUS=512→8`、
> 关闭 `KALLSYMS_ALL`、启用 `LANDLOCK`；移除 FUSE 模块加载、AppArmor/Yama sysctl、
> cron、SCSI udev、蓝牙目录模式等 journal 告警；关闭 CS35L45 启动 DSP 预加载，
> 首次播放再加载。测试镜像最好 `1.616s + 2.855s = 4.471s`，正式首次
> `1.924s + 4.484s = 6.409s`（r14 约 6.297s；总时长受 GDM greeter/NetworkManager
> 并行波动影响；graphical.target 2.79–3.46 s userspace），Slab 约
> 104 MB（r14 约 141 MB）。剩余 SoundWire/QRTR/HCI/MultiMedia1/sync_state/dwc3
> 日志均为非致命项，分类见 [docs/dmesg-boot-audit-2027-01-01.md](docs/dmesg-boot-audit-2027-01-01.md)。
> **r14 历史**：完成 ShioUmiusi/TB-9707F_Mainline 全部 70 个补丁的源码级深审，
> 吸收 11 个补丁（`0120`–`0130`）：GPU BCM 的 OPP/interconnect DTS 前提、camcc
> runtime PM、Iris Gen1 编码器 profile/level/timestamp/crop/QP 修复、CS35L45
> preload clear、SoundWire IRQ trigger/hclk、q6core 假 ready、q6afe vote handle、
> q6asm prepare 回滚、q6afe-dai shutdown 顺序、双 CS35L45 codec 配置、FastRPC
> buffer/device 生命周期和 qcom_pas_stop 失败保护。r13 的 25 个上游/社区补丁
> （`0095`–`0119`）包括 RTC SDAM offset、
> Type-C CC debounce/PD PHY/wakeup-source、DisplayPort 非 host 静默拒绝、RX 0 dB
> 上限、q6dsp iommus 泄漏、hci_qca memdump work、bq27xxx 状态、CPU-DDR active-only、
> UFS lane clocks、A650 BCM DDR votes、SCM high VMIDs、PDR INDACK、WCD938x 生命周期、
> Iris LAST/drain、u_ether、FastRPC freezable、PCIe D3cold 与 KTZ8866 LCD bias。
> 正式 cmdline 增加 `pcie_port_pm=force fw_devlink.sync_state=timeout`。r12 的
> FUSE 内建、PipeWire/QQM 缓冲规则、0094 AICL 热插重启、0055 A 型修复与 r10 起
> 移除 YRB3 recovery 继续保留。设备当前 r15.8：正式 boot 已刷 boot_a；
> K380 `Bonded: yes`；OSK `screen-keyboard-enabled=false`；外部方向监控服务已移除，方向完全使用
> GNOME 原生 panel orientation + iio-sensor-proxy；自动息屏已开启（`IDLE_TIMEOUT=180`，保存超时 180；桌面会话可 DPMS Off，GDM greeter 仅关闭背光，DPMS 保持 On）。

## 0. 最高原则

> **绝对不能把硬件搞坏。** 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数
> 必须逐项与本机原厂 DTBO / 官方固件 / 实测证据核对后才能写入；不能从其它 SM8250
> 机型猜参数；不确定就保持原厂状态或不启用驱动。详见 [docs/safety.md](docs/safety.md)。

> **尊重他人工作与署名（2026-12-30，接受 Jiekai He 的批评，强制）：** 必须尊重他人的
> 研究、发现、硬件验证、已发布补丁/WIP 和署名。不得把基于他人研究或补丁的改动改换
> 署名后提交；不得代提、重新署名、重复提交他人已声明负责的 patch，也不得提交与他人
> 已公开 WIP 重叠的改动。提交前必须做重叠与归属审查（目标上游树、邮件列表、相关作者
> 的公开仓库/WIP），确认改动来源以及是否已有作者在推进；发现重叠必须停止提交、联系
> 原作者并在原线程说明来源；当前停止上游提交阶段只记录、不发邮件，若用户以后恢复
> 提交，误发必须立即撤回。引用他人工作必须保留原作者署名和
> `From:`/`Co-developed-by:`/`Reported-by:`/`Tested-by:` 等；多个署名是否为同一人必须
> 由作者本人确认，不得自行推断。不得以 patch 数量为目标；上游提交必须以独立开发、
> 目标基线可应用、依赖明确、根因清楚、回归评估和运行验证为前提，本地构建、checkpatch
> 或局部测试不能替代这些证据，也不能把不必要的评审负担转嫁给维护者。不得 CC 作者明确
> 要求排除的人员。

> **绝对不发送未充分验证的 patch（2026-12-30，接受 Greg KH 的批评，强制）：** 在真正
> 知道补丁能工作并经过充分测试之前，不得发送 patch。不得以 RFC、“先发出来收集意见”、
> 本地 patch 栈能构建、编译通过、`checkpatch --strict` 通过或局部测试作为发送理由；
> 必须在目标基线上完成独立构建、实机/运行验证、回归评估、依赖与来源审查，并保留
> 可复现命令、日志和结果。不得把维护者当测试工具，不得反复发送版本再撤回；否则会
> 被维护者列入 ignore list。任何不确定是否验证充分的情况，一律不发送。

> **停止上游提交，只维护本地自用 patch（2026-12-30 用户决定，强制）：** 用户已决定
> 不再向上游提交 patch，所有补丁只在本地维护、验证和自用。不得向任何上游邮件列表、
> 维护者或作者发送新的 patch、RFC、版本更新、撤回或解释邮件；当前阶段也不回复上游
> 邮件（包括 Greg KH、Jake Steinman 等），除非用户以后明确要求。`work/upstream-v3/`
> 与 §7 仅作为历史记录保留，不再作为待发送队列。只有用户以后明确要求恢复上游提交时，
> 才可重新启用 §7 的发送流程；恢复前必须先完成充分验证。

> **优先 upstream 合规；非合规 hack 必须被删除或明确标为未批准实验。** 修复应遵循
> 子系统标准 API/状态机，先定位根因；不得为了绕过根因引入临时 hack。r10 起已由
> 0055 修复 A 型并移除 YRB3 recovery；0091 的 recovery 已归档到
> `patches/historical/`，0092 的重复 `set_drvdata`/源文件 mode 清理仍保留在正式树。

> **上游 patch 合规优先于速度（强制，见 §7；当前已停止提交，仅在用户明确恢复后
> 适用）。** 发送前必须按当前上游树重做/拆分、写完整 commit message、通过
> `checkpatch --strict`、在干净上游树 `git am`、完成构建/实机验证、以完整正文发送
> 并核对 Sent；任一项不满足不得发送。

> **验证前不得写“修复/完成”。** 目视验证不可省；`dmesg` 干净不等于显示正常。
> 每次改动必须有可复现命令、前后对照、日志与 SHA。不要把随机通过当成稳定修复。

> **避免不必要的 hack（2027-01-01 用户要求，强制）**：优先通过根因修复、标准内核/
> 子系统/桌面机制和原生配置解决问题；不得用外挂轮询监控、强制重启服务、吞掉日志、
> 硬编码时序或反复试错式兜底来掩盖问题。若暂时只能采用妥协方案，必须明确记录根因、
> 为何无法原生解决、影响范围、验证证据和退出条件，并在文档中标注为临时/非上游方案；
> 一旦有标准接口或根因修复路径，应删除 hack。不要为了“看起来已修复”增加守护进程、
> systemd 重启循环或额外内核参数。

## 1. 当前状态（r15.8 / Y700 r15 基线）

- 设备：Lenovo Legion Y700 Gen1，**TB-9707F**，SM8250-AC，12 GB RAM，256 GB UFS；
  bootloader 已解锁，**不要重新上锁**。
- 运行内核：Linux **7.3.11-y700-r15 #3**；当前 boot_a 为正式 r15.8 镜像
  `artifacts/boot/boot-y700-7.3.11-r15.8.img`（31,510,528 B，SHA256
  `0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`）。
- 正式配置只有一份：`kernel/config/y700-r15.config`；旧 r14/r13/r12/display/lean/old config
  已删除（git 历史仍可查）。构建脚本必须复制这份配置，不能再创建并行“官方配置”。
- 正式补丁：**121 个有效补丁**（`patches/*.patch`）：0001–0048 基础 46、0049–0094
  项目 35、0095–0119 吸收 25、0120–0130 Shio 深审吸收 11、0131–0133 r15 dmesg 修复 3、
  0134 触摸 shutdown 深睡 1；**9 个历史归档**在 `patches/historical/`。正式内核源码
  branch/tag `y700-7.3.11-r15.8`，commit `d651c8c3eb59`（父 `dccc9f0bb5a8`）。
  0090/h2（B 型）、0064（rails_kept）、0063（charger guard）、0093（0055 双 DSI）、
  0094（AICL 热插）、0092（清理）等不可回退。
- **r15.8 维护修复**：新增 0134，NVT 触摸驱动在 `nvt_ts_shutdown()` 中调用
  `nvt_ts_suspend()` 进入 deep sleep；initramfs 识别 bootloader 的
  `androidboot.mode=charger`，接充电器关机停留在最小文本充电模式（不启动
  systemd/GNOME），拔掉充电器自动断电。实机已验证充电模式显示/方向、拔充电器自动
  断电、再按电源键正常启动；拔充电器正常关机 + RTC 冷启动回归通过。
- **r15 变更**：完整审计 r14 dmesg/journal，修复 3 个内核告警源（DSI/FastRPC/rx_macro），
  配置 `NR_CPUS=8`、关闭 `KALLSYMS_ALL`、启用 `LANDLOCK`，清理 FUSE/sysctl/cron/SCSI/
  蓝牙目录等 journal 告警，并关闭 CS35L45 启动 DSP 预加载；测试最好启动 4.471 s（正式首次 6.409 s；
  graphical 2.79–3.46 s）、Slab 约 104 MB。
- **r14 变更**：完整深审 ShioUmiusi 全部 70 个补丁，新增 11 个补丁（GPU BCM DTS
  前提、camcc runtime PM、Iris Gen1 编码器修复、CS35L45 preload clear、SoundWire
  IRQ trigger/hclk、q6core 假 ready、q6afe vote handle、q6asm prepare 回滚、
  q6afe-dai shutdown 顺序、双 CS35L45 codec 配置、FastRPC buffer/device 生命周期、
  qcom_pas_stop 失败保护）。构建保持 O2 + ThinLTO，并启用
  `-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics`；不使用实测回退的
  `-mtune=cortex-a77`。
- **r13 变更**：吸收 25 个上游/社区补丁（RTC SDAM offset、Type-C CC debounce/PD PHY/
  wakeup-source、DisplayPort 非 host 静默拒绝、RX 0 dB 上限、q6dsp iommus 泄漏、
  hci_qca memdump、bq27xxx、CPU-DDR active-only、UFS lane clocks、A650 BCM DDR
  votes、SCM high VMIDs、PDR INDACK、WCD938x 复位/MBHC/CLSH/slave IRQ、Iris
  LAST/drain、u_ether、FastRPC freezable、PCIe D3cold、KTZ8866 LCD bias）。
  正式 cmdline 增加 `pcie_port_pm=force fw_devlink.sync_state=timeout`。
  r12 的 `CONFIG_FUSE_FS=y`、PipeWire/QQM 缓冲规则、44.1/48 kHz 音频支持继续保留。
- **A 型 / B 型定义**：
  - **A 型**：s2idle resume 后全黑屏，伴随 NVT `NORMAL_RUN` timeout（A1/62）或
    WDT all-FD/FE；r9+0055 80 轮 manual80 中 0 次，r10 定案为 0055 双 DSI 命令
    广播时序修复；136A/E6AE 是下游最终 panic 入口。
  - **B 型**：无日志横向色带/条纹；已由 0090/h2 解决（`drm_atomic_helper_resume()`
    把 `drm_mode_config_reset()` 放进 modeset 锁）。#163 无 h2 第 6 次出条纹+WDT；
    #162/h2 100 轮、#164 再 50 轮无条纹。B 型修复不等于 A 型修复。
- **A 型修复与 recovery 移除**：r9+0055 80 轮 manual80 完成，`NORMAL_RUN` timeout=0、
  WDT=0、`A-type display recovery start`=0、WARNING/Call trace/BUG/DRM_ERROR/PLL=0；
  r10 起已移除 `msm_kms_recover_display()` 及 touch recovery 调用。YRB3 recovery 不再
  属于正式版本；r9 历史镜像/说明仅作回退。
- 回退：`y700-7.3.11-r15` 是当前上一正式版（boot
  `artifacts/boot/boot-y700-7.3.11-r15.img`）；更早 r14/r13/r12/更早
  `y700-7.3.10-s2idle-baseline`（kernel #164，
  `artifacts/boot/boot-y700-7.3.10-s2idleb1.img`）保留；r4 已撤回（禁 LAB/IBB
  导致花屏，勿用）。
- 用户态状态：标准 GDM / GNOME 50.1 Wayland（Turnip EGL/GL；GTK4 apps 的
  `GSK_RENDERER=vulkan` 保留）；GDM 手动登录；自动亮度服务当前 disabled/inactive；
  相机/传感器/音频/视频/充电等状态见 [README.md](README.md) 与 [docs/status.md](docs/status.md)。
- 中文/字体：`zh_CN.UTF-8`、简中语言包、Noto Sans/Serif CJK 全套（含 Extra）、
  文泉驿/AR PL 可选字体、IBus libpinyin；使用发行版默认 fontconfig（无自定义 99
  规则，sans/serif/system-ui → Noto SC，monospace → DejaVu + Noto 中文后备）。
  TMOG 使用原版 AppImage，仅 `applicationLanguage=en`（`applicationFont=Selawik`、
  `theme=system`），界面英文，无 AppImage/字体补丁。
- 未完成：45W PPS（需 2× SMB1396）；GPS/GNSS 本机无硬件链路。A 型已由 0055 修复
  （80 轮 manual80 未见复发）。

## 2. 不可回退的关键行为

- **0090/h2**：B 型修复，modeset 锁内 reset；不可用旧 workqueue panel reinit 替代。
- **0055/0093**：双 DSI 命令广播；r10 起已移除 YRB3 recovery，不得把 recovery 代码
  加回正式镜像。
- **0064/rails_kept**：首次 init 成功后保留 vddio/vdd/lab/ibb 电源轨；不可回退到
  unprepare 关轨，也不可禁 LAB/IBB 或改电压/电流值。
- **0063**：suspend 时 charger policy work 跳过硬件 I/O；不可删掉。
- **0094**：每次 `usbin-plugin` / PD allow / ICL 更新后按 vendor 语义发
  `AICL_CMD.RESTART_AICL`；不可只按 ICL 数值变化触发，不可改电压/电流/PDO 数值。
- **r13 RTC**：SDAM RTC offset cell 必须在有效窗口 `0x60`（`rtc-offset@60`），
  不可改回超出 nvmem 窗口的 `0xa0`；否则 `/dev/rtc0` 与 `rtcwake` 失效。
- **r13 PCIe D3cold**：保持 `0118` 清除 HPC/HPS，以及正式 cmdline 的
  `pcie_port_pm=force fw_devlink.sync_state=timeout`；删除会退回 PCIe/WiFi 常供电。
  `gcc-sm8250`/`sm8250-gpucc` 的 `Forcing sync_state()` 是预期日志。
- **r13 LCD bias**：保持 `0119` 的 KTZ8866 `lcd-bias` regulator 与面板 DTS 的
  `lcd-bias-supply`；不要改用 `kinetic,enable-lcd-bias`（会写 0x9f 覆盖 bootloader
  的 0x9e），也不要破坏 0064 的 LAB/IBB rails_kept 行为。
- **r13 其他**：保持 CPU-DDR active-only、UFS lane clock 单独开关、A650 BCM、
  SCM high VMIDs、PDR INDACK、WCD938x 两项、Iris LAST/drain、u_ether 与 FastRPC
  freezable wait；这些是 r13 稳定性/功耗验证通过的关键项。
- **r15 dmesg 修复**：保持 DSI deferred-probe 用 `DRM_DEV_DEBUG`、FastRPC 先设
  32-bit DMA mask 再初始化 reserved memory、rx_macro 排序 `reg_defaults`；不要回退
  这三项（0131–0133）。
- **r15 配置**：保持 `CONFIG_NR_CPUS=8`、`# CONFIG_KALLSYMS_ALL is not set`、
  `CONFIG_SECURITY_LANDLOCK=y` 及 `SECURITY_NETWORK/PATH=y`；保持 O2 + ISA flags。
- **r15 启动优化**：保持 `alsa-restore` 中 CS35L45 两颗 `DSP1 Preload Switch` 为 false
  （首次播放时 DAPM 仍加载保护固件）；保持移除 `/etc/modules-load.d/y700-fuse.conf`、
  AppArmor/Yama 空 sysctl 覆盖、cron `EXTRA_OPTS=`、SCSI udev `TS` 规则和
  `/etc/bluetooth` 0555。不要为了“预加载”把它们改回 true，否则启动增加约 2.5 s。
- **GDM greeter 息屏（最终 r15.3）**：保持 `/etc/gdm3/greeter.dconf-defaults` 的
  `[org/gnome/desktop/screensaver] lock-enabled=false` 与
  `idle-activation-enabled=false`、`[org/gnome/desktop/session] idle-delay=0`
  （仓库副本 `rootfs/gdm/greeter.dconf-defaults`）。`scripts/y700-screen-toggle.py`
  必须无条件跳过 `pw.pw_name.startswith("gdm")` 的会话：**不要**对 greeter 调
  ScreenSaver、**不要**重启 gdm。GDM greeter 只关闭背光（`bl_power=1`，DPMS 保持
  On），这样无黑主界面、无“亮→黑→亮”闪两次且唤醒瞬时；普通已登录桌面用户会话仍
  保留完整 ScreenSaver DPMS Off/On。
- **关机与充电模式（r15.8）**：`systemd poweroff.target` → PSCI `SYSTEM_OFF`，
  无 PS_HOLD/pinctrl 接管；拔掉充电器关机是真正断电，10 分钟关机测试的 9–13 mAh
  与普通重启对照 13 mAh 相当，没有可测量的额外关机耗电。接充电器关机时 bootloader
  传 `androidboot.mode=charger`；initramfs 必须停留在最小文本充电模式
  （`Y700 CHARGER MODE`），不得启动 systemd/GNOME；拔掉充电器自动断电。`nvt_ts_shutdown()`
  必须调用 `nvt_ts_suspend()` 让触摸 IC 进入 deep sleep。不要回退 0134 或 initramfs
  charger mode；`boot_a` 已为 r15.8 正式镜像。
- **r14 GPU BCM DTS**：保持 `gpu_opp_table` 7 个 OPP 的 `opp-peak-kBps` 与 `&gpu`
  的 `gfx-mem` interconnects 成对存在；缺少任一项会让 0110 A650 BCM 列表不生效。
  暂不加 ACD 的 `qcom,qmp`/`qcom,opp-acd-level` 实验。
- **r14 CPU ISA**：正式构建保持 O2 + `-march=armv8.2-a+fp16+dotprod+lse+rcpc
  -mno-outline-atomics`；不要改回会回退 CPU7 syscall 的 `-mtune=cortex-a77`。
- **r14 Shio 修复**：保持 camcc runtime PM、Iris Gen1 编码器 profile/level/timestamp/
  crop/QP 修复（H.264 输入必须用对齐尺寸）、q6core 假 ready、q6afe vote handle、
  q6asm prepare 回滚、q6afe-dai shutdown 顺序、FastRPC buffer/device 生命周期与
  qcom_pas_stop 失败保护；详见 [docs/shio-review-2027-01-01.md](docs/shio-review-2027-01-01.md)。
- **FUSE 内建**：正式配置保持 `CONFIG_FUSE_FS=y`，不要改回 `=m` 或依赖设备
  `/lib/modules` 下的临时 `fuse.ko`；AppImage 直接运行验证。
- **音频 min-quantum 与 QQM 缓冲规则**：PipeWire `default.clock.min-quantum=2048`
  （sink 实际 1024 帧）和 `rootfs/99-y700-qqm-buffer.conf`（只匹配
  `application.name="QQM"`，`pulse.min.req=2048/44100`、
  `pulse.min.quantum=1024/44100`）两处都必须保留；QQM 44.1 kHz 节点 2048 帧、
  48 kHz 节点 2230 帧。降低或删除会复现 xrun/爆音/卡顿。
- **正式无调试内核**：不得重新引入 A-DIAG、`nvt_adbg_dump`、`nvt_adbg_per_retry`
  或诊断日志到正式镜像；诊断只能单独分支/镜像。
- 相机：前摄 GRBG / 后摄 BGGR；全幅拍照与录像路径；不要改回 GRBG 或启用未匹配的
  vendor CCM；相机用户态与内核状态见 [docs/camera-bringup.md](docs/camera-bringup.md)。
- 传感器/旋转：原生方案（DTS rotation + iio-sensor-proxy 属性广播）；不要恢复旧
  autorotate helper，也不要恢复已删除的外部 `y700-desktop-orientation` 监控/回写
  服务（其轮询会在 `PanelOrientationManaged` 短暂翻转时造成二次方向调整）。桌面模式
  方向由 GNOME 写回用户 `~/.config/monitors.xml`，该文件**不得设置 immutable**
  （否则 GNOME 保存失败、重连鼠标后方向丢失；用 `lsattr`/`chattr -i` 检查修复）。
  Mutter 50.1 本地已打上游 MR 4898（`50.1-0ubuntu2.6+local1`）：鼠标接入/桌面模式退出
  自动旋转时改为 logical normal，避免面板 `rotation=90` 下被重置为竖屏；修改需注销/
  重启 GNOME 会话生效。自动亮度服务默认 disabled，需用户同意才启用。
- 充电：`qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1` 才启用
  stock 写路径；不要开 `set_float_voltage=1`，不要写 9.2 A。

## 3. 环境、路径与构建

- Windows 工作区：`D:\GitHub\Y700`（本仓库）。WSL1：`wsl.exe -d Ubuntu-26.04 -u root -- bash ...`。
- WSL 源码：`/home/<user>/y700/linux`（**ext4 路径**，不要放 `/mnt/d` NTFS）；
  内核源码 branch/tag `y700-7.3.11-r15.8`，commit `d651c8c3eb59`；正式配置
  `kernel/config/y700-r15.config`。
- 正式构建入口（tracked）：[scripts/build_boot.sh](scripts/build_boot.sh)。它复制正式
  配置、`olddefconfig`、构建 DTB/Image、wrap/gzip、initramfs、pack_boot；内置
  `Y700_CMDLINE_EXTRA="qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1 pcie_port_pm=force fw_devlink.sync_state=timeout"`。
  默认 `Y700_KCFLAGS="-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics"`；
  默认 `BUILD_DIR=$KERNEL_DIR/build-r15`，产物 `boot-y700-7.3.11-r15.8.img`。
- 必须使用 `LOCALVERSION=`（空）构建，避免 uname 追加 `+`；配置中
  `CONFIG_LOCALVERSION="-y700-r15"`。正式 uname 应为 `7.3.11-y700-r15 #3`。
- 完整从零构建步骤、外部输入、固件提取、rootfs 安装、验收与故障恢复见
  [docs/build-from-zero.md](docs/build-from-zero.md)。不要依赖未跟踪的 `work/` 脚本作为
  唯一构建入口。
- 内核/用户态镜像、完整原厂镜像、dump、私钥不提交 Git。
- **本地修改/源码编译的系统 deb 包必须 `apt-mark hold`**，防止 `apt upgrade` 覆盖：
  当前 hold 包含 `libmutter-18-0`、`gir1.2-mutter-18`、`mutter-common`、
  `mutter-common-bin`、`iio-sensor-proxy`。重新安装本地包后检查 `apt-mark showhold`
  （apt 可能在版本替换后清除部分 hold）。`hexagonrpcd`/`libssc` 是手工安装、非 dpkg
  包，apt 不会直接覆盖；若以后打包需同样 hold。

## 4. 设备访问与刷机

- 生产系统通过局域网 SSH 访问；凭据由用户本机提供。**不要**把地址、用户名、密码写进
  README/AGENTS/docs 或提交 Git。
- 只允许写 `boot_a`；**不要**写 `boot_b`、`dtbo`、`vbmeta`、`xbl/abl/tz`、`modem` 等分区。
- 刷机流程：上传镜像 → 校验 SHA → `dd` 到 `boot_a` → 回读 SHA → reboot；等约 30 秒
  （最好 30–35 秒）再检查 `uname -a`/`uptime`，不要相信立即出现的旧 SSH 会话。
- 若回滚后 boot 卡住、SSH/COM 无响应：让用户长按电源键约 10–15 秒强制重启；
  不要把“等待 SSH”误判为硬件损坏。
- 不要用 Linux `qbootctl -s`（会破坏 A/B GPT type GUID）；`tb9707f-boot-successful.service`
  已启用。slot b 原厂 Android 保留；不要自行上锁。
- 测试脚本只写 `/tmp`/设备临时目录，结束后确认无 active `y700-a-*` unit；恢复亮度到
  1234，DPMS On，记录最终状态。

## 5. 发布与审计流程

1. 代码/配置/patch 改动后，先审计：`git status` 干净（除本机忽略目录），作者全为
   River Zhou（上游原样 patch 除外），无 TEST/A-DIAG/占位作者，无真实凭据。
2. 正式配置只保留 `kernel/config/y700-r15.config`；旧配置不再并存。
3. 重新构建并实机验证：uname、SHA、DPMS On、无 debugfs；至少做短休眠 sanity；
   0055/A 型改动需做 manual80 对照并记录 timeout/WDT 次数。
4. 更新文档：README、AGENTS、docs/status.md、docs/lessons-learned.md、
   docs/porting-lessons.md、patches/README.md、docs/patch-config-audit.md（如审计范围变化）。
5. 提交并打 annotated tag（tagger River Zhou），推送 `origin` 与 `github`；核对
   `git ls-remote`。正式发布 tag 形如 `y700-7.3.11-rN`。当前正式：
   `y700-7.3.11-r15.8`；历史 tag `y700-7.3.11-r15`/`r14`/`r13`/`r12`/`r12.1` 保留。

## 6. 文档与沟通约定

- 与用户用简体中文。重要发现/失败/状态变化立刻写进 `docs/status.md`；README/AGENTS
  的“当前状态”同步更新，历史细节不要复制到 README 顶部。
- 不要夸大：未实机验证的硬件支持只能写“未验证/计划/暂缓”；妥协方案必须明确标为
  “非上游兜底，不是根因修复”。
- 文档不写真实用户名/密码/IP/MAC/序列号/私人邮箱（作者署名邮箱例外，见顶部）。
- 不提交 `downloads/`、`artifacts/`、`work/` 下的日志/镜像；提交前检查 `git status`。
- 关键文档：
  - [docs/build-from-zero.md](docs/build-from-zero.md) — 从零到完整系统操作手册。
  - [docs/porting-lessons.md](docs/porting-lessons.md) — 移植与休眠修复经验总结。
  - [docs/patch-config-audit.md](docs/patch-config-audit.md) — patch/config 全量审计。
  - [docs/safety.md](docs/safety.md) — 硬件安全红线。
  - [docs/status.md](docs/status.md) — 完整时间线、实验与失败记录。
  - [docs/shio-review-2027-01-01.md](docs/shio-review-2027-01-01.md) — Shio 全 70 补丁深审、r14 吸收项与 CPU ISA 编译优化。
  - [docs/dmesg-boot-audit-2027-01-01.md](docs/dmesg-boot-audit-2027-01-01.md) — r15 dmesg/journal 彻底审计与启动/性能优化。
  - [docs/lessons-learned.md](docs/lessons-learned.md) — 经验集中版。
  - [patches/README.md](patches/README.md) — 补丁来源、顺序与审计。
  - [docs/camera-bringup.md](docs/camera-bringup.md)、[docs/sensors-video.md](docs/sensors-video.md)、
    [docs/charging.md](docs/charging.md)、[docs/audio-design-goals.md](docs/audio-design-goals.md)。

## 7. 上游 patch 提交规范（已停止提交；历史规则保留）

> **当前状态（2026-12-30 用户决定）：已停止所有上游提交。** 不再向上游发送任何
> patch、RFC、版本更新、撤回或回复邮件；以下 §7 规则仅作为历史规范保留，只有用户
> 以后明确要求恢复上游提交时才适用。当前工作重点是本地自用 patch 系列的构建、实机
> 验证、回归记录与维护。绝对不得发送未充分验证的 patch（见 §0）。

> **合规优先于速度。** 任何 upstream patch 在发送前必须完成本节检查；任一项不满足，
> 不得发送。不得用“先发出去再说”“维护者会帮忙改”作为理由。

> **他人 patch、重叠工作与未合入依赖红线（强制，2026-12-30）：** 必须尊重他人的工作
> 与署名。禁止代提交、代发、重新署名或重复提交他人已声明负责的 patch（包括 WIP/base
> patch），禁止提交与他人已公开 WIP 重叠的改动。自己的改动若依赖他人尚未合入的 base
> patch，必须等待该 base patch 上游合入，或与作者明确协调后再提交；不得仅凭“本地
> patch 栈能构建/checkpatch 通过”就发到上游。发现误发必须立即在原线程撤回（保留
> Message-ID）并登记；当前停止提交阶段不发送撤回邮件，按 §7.1.1 误发处置先报告用户。

### 7.1 基线与拆分

- 先读目标子系统的 `MAINTAINERS`、文档和近期邮件；用内核树
  `scripts/get_maintainer.pl` 生成收件人/抄送列表，不凭记忆猜收件人。
- 必须基于**当前上游代码**（对应子系统的 `for-next` / `linux-next` / 维护者树）重做并
  rebase；不得把基于 Y700 私有树或旧版本（如 7.3.11）的 patch 直接发到当前上游。
- 发送前在干净的当前上游树执行 `git am`（或至少 `git apply --check`）验证每个 patch
  能按顺序应用；任何 hunk 冲突、依赖缺失或上下文不匹配都必须先修好。
- **一个 patch 只做一个逻辑改动。** 不相关的修复、清理、板级支持、DT binding、
  userspace/HAL 改动必须拆开；多 patch 系列必须有 cover letter，编号连续，不能
  缺 patch。**单 patch 系列不发 cover letter**：变更说明写入 patch 的 commit
  message，纯行政说明放在 `---` 之后（不进入 commit message），避免增加邮件量
  和把重要信息与 changelog 分离。
- 通用驱动里不得塞入 Y700 板级特判、Y700 注释或仅本机需要的 hack；确需 workaround
  时必须有明确证据、最小范围，并优先通过通用 DT property/兼容性设计实现。
- 不照搬 out-of-tree 驱动或他人 patch；其他作者已声明要提交的改动（例如
  `cirrus,firmware-uid`）必须让出 ownership，不重复提交。

### 7.1.1 他人 patch 与未合入依赖（强制）

- **不得代提交他人 patch。** 其他作者已声明由其本人负责提交的 base patch、WIP
  patch、驱动或 DTS，不得由我们提交、代发、重新署名，也不得作为自己系列的一部分
  提交。不得把他人 WIP 实现当作 upstream-ready patch。
- **不得重复提交。** 不得重复提交他人已在处理的补丁；发现同一改动已有作者在推进
  时，必须让出 ownership 并等待/协调，而不是抢先发送。
- **重叠与归属审查（强制）。** 提交前必须检查目标子系统近期邮件、维护者树和相关
  作者的公开仓库/WIP，确认改动不是他人已发表或正在推进的工作。若与任何他人工作
  重叠，不得以自己署名提交；必须先联系原作者、如实说明来源并取得明确协调，必要时
  放弃该改动或让出 ownership。仅修改命名、注释、拆分方式或 commit message 不构成
  独立工作。
- **来源与署名真实。** 基于他人研究、发现、补丁或硬件验证的改动必须如实说明来源，
  并按作者要求保留署名/标签；不得把他人 WIP 重新署名后作为自己的独立工作提交。
  作者使用多个署名时以作者本人明确声明为准，不得自行推断。
- **不以数量为目标。** 不得为了“有多少 patch 被接受”而提交未独立验证、来源不清或
  与他人重叠的改动；必须尊重原作者的时间和上游维护者的评审负担。
- **依赖未合入 base patch 的系列不得发送。** 如果自己的 patch 修改的文件在目标
  上游树中不存在，或依赖他人尚未合入的 base patch，必须先确认目标基线与前置依赖，
  等待 base patch 上游合入或取得作者明确协调后再提交；不得只发 follow-up 并声称
  可应用。RFC 状态也不豁免此要求。
- **署名与引用。** 引用他人工作时必须保留原作者/`From:`/`Co-developed-by:`，不得
  改成自己的署名；作者使用多个署名时，以作者明确声明为准，不得自行推断或误认。
- **通信对象。** 不得在给某位作者的通信中 CC 其明确要求排除的人员；回复线程时
  遵守作者关于收件人/抄送的要求。
- **误发处置。** 当前停止提交阶段不得再发送撤回邮件；如发现历史误发，先报告用户，
  由用户决定是否处理。若用户以后明确恢复上游提交并发生误发，必须立即在原线程发送
  撤回邮件（保留原 Message-ID/References），如实说明来源并致歉，核对 Sent，并更新
  `work/upstream-v3/TRACKER.md`、`README.md` 与 `docs/status.md`。
- **本地验证不等于上游可提交。** 本地 patch 栈上的构建、checkpatch、实机验证只能
  证明该栈上的行为，不能替代目标基线的可应用性、依赖关系和回归评估。

### 7.2 Commit message、作者与标签

- 每个 patch 必须有完整 Subject 和正文：**问题现象、根因、修改内容、测试环境/结果**。
  禁止空正文、禁止把正文折进 Subject、禁止 Subject 截断、禁止只写 `Signed-off-by`。
- 作者、提交者和 `Signed-off-by` 必须是 `River Zhou <riverzhou2000@163.com>`；
  禁止 agent/占位作者。DCO 链完整；引用他人工作时按规则保留原作者/`From`/
  `Co-developed-by`，不得伪造。
- 正确使用 `Fixes:`、`Reported-by:`、`Tested-by:`、`Cc: stable` 等标签；不得编造或滥用。
- 不在通用代码注释里写 Y700/本机路径；不在 patch 中保留 lab-only `module_param`、
  调试开关、A/B 测试代码、临时 `printk`、未验证的 hack 或私有凭据。

### 7.3 发送前验证

- 运行 `scripts/checkpatch.pl --strict`：必须 **0 errors / 0 warnings / 0 checks**；
  有告警先修，不能带着 checkpatch 问题发送。
- 完成相关构建/编译验证和实机验证；记录命令、日志、内核/固件版本和结果。未验证的
  改动必须明确标注，不能写成“已验证/修复完成”。
- 检查 patch 文件本身：Subject 完整、正文含 commit message、diffstat/diff 完整、
  `---` 分隔正确、行尾 LF、没有 CRLF/DOS line endings、没有尾随空白。
- 检查发送内容：必须从 patch 文件或经核对的 `git send-email` 发送；发送后核对 Sent
  邮件的**正文**确实包含 commit message、diffstat 和 diff，Subject 未被截断，系列
  没有缺 patch。禁止只从缺 commit message 的本地 commit 直接发送。

### 7.4 收件人、线程与回复（当前停止提交阶段不回复）

> 当前停止提交阶段：不回复任何上游邮件，以下规则仅在用户以后明确恢复上游提交后适用。

- 使用 `get_maintainer.pl` 和维护者邮件列表收件；回复评审必须 **reply-all** 到原线程
  （维护者 + 列表 + 原 Cc），保留 `In-Reply-To` / `References` 线程头。
- 不得只回复个人而漏掉列表，不得重复发送同一版本，不得把不同系列混在一个线程。
- 列表审核、退信、限流或“缺 patch/无法应用”提示必须跟进处理；不能把“SMTP 发送成功”
  当成“列表已接受”。
- 收到“不能应用/缺 patch/checkpatch/缺 commit message/需拆分/影响其他板子/请让给
  他人”等意见时，**先修正并重新验证，再发 vN+1**；不得原样重发，不得跳过评审意见。
- 每个 reviewer 的每个问题都要有明确答复；需要实验/数据的先补实验。一个线程只有在
  维护者接受/合并，或维护者明确拒绝且原因已记录后，才能标记为闭环。

### 7.5 记录与安全

- 每次发送/回复后登记：线程主题、版本、收件人、Message-ID、发送结果、待办和下一步；
  本地记录可放在 `work/upstream-v3/README.md`，重要状态同步到 `docs/status.md`。
- 邮箱授权码、密码等凭据只能保存在本机被 Git 忽略的目录；不得写入 patch、邮件正文、
  AGENTS/README/docs 或 Git。文档不写真实邮箱、IP、MAC、序列号等私人信息。
- 发送前自检清单（全部打勾才可发送）：
  1. 基于当前上游树，干净树 `git am`/`git apply --check` 通过；
  2. 每个 patch 单一逻辑改动，多 patch 系列编号连续且 cover letter 齐全；
     单 patch 系列不发 cover letter；
  3. commit message 完整，Subject 未截断，作者/DCO/标签合规；
  4. `checkpatch --strict` 0 errors/0 warnings/0 checks；
  5. 构建/实机验证完成并记录；
  6. 收件人由 `get_maintainer.pl` 生成，reply-all 与线程头正确；
  7. 从 patch 文件发送，Sent 正文核对包含 commit message/diffstat/diff；
  8. 发送后登记 Message-ID、状态和后续待办。

### 7.6 已发生事故（不得重犯）

- 2026-12-30 发现：部分 v2 邮件只发出了 `Signed-off-by` 和 diff，commit message
  没有进入正文；部分 Subject 被截断；media iris 的正文被折进 Subject。修复方式是
  改为从 patch 文件发送（`work/mail/mail.py send-series`），并在发送后核对 Sent
  正文。后续任何 upstream 系列发送都必须按 §7.3/§7.5 核对，不能只看 SMTP 返回成功。
- 2026-12-30 Mark Brown 指出：单个 patch 的系列仍发送了 cover letter，增加邮件量
  并把说明与 patch changelog 分离。今后单 patch 系列不发 cover letter，变更说明
  写入 commit message，纯行政说明放在 `---` 之后。
- 2026-12-30 Greg KH 警告：继续发送未真正验证、未充分测试的补丁会被维护者列入
  ignore list。用户随后决定停止所有上游提交，只维护本地自用 patch 系列，并不再
  回复上游邮件。此事故不得重犯：绝对不发送未充分验证的 patch。
