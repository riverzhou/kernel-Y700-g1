# Y700 (TB-9707F) 工程协作指南

本文件是 Y700 仓库的操作入口。先读 [README.md](README.md)、[docs/safety.md](docs/safety.md)、
[docs/status.md](docs/status.md)、[docs/porting-lessons.md](docs/porting-lessons.md) 和
[docs/build-from-zero.md](docs/build-from-zero.md)。时间基准：**2026-12-28（Asia/Shanghai）**。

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

> **2026-12-29 当前正式状态：`y700-7.3.11-r10`（Y700 Final r10）**：
> 内核 uname **`7.3.11-y700-r10 #1`**；WSL 分支 `y700-7.3.11-r10`，commit
> `f1ddfab94352`（r9 `17be6a1a3` + 0055 双 DSI 命令广播 + 移除 YRB3 recovery）。
> 正式 boot `artifacts/boot/boot-y700-7.3.11-r10.img`，SHA256
> `614bfa291c7ebead2c0b72537094a42f8c6e3e263bf1a669c64d609f5e7383c2`；Image gz SHA256
> `2579ccfa955838c5ff29c4ca7a71fa2325e031d844a38a57a853190554f46ac9`。唯一正式配置
> `kernel/config/y700-r10.config`（`CONFIG_LOCALVERSION="-y700-r10"`）；新增补丁
> `patches/0093-drm-msm-dsi-support-dual-DSI-command-broadcast.patch`。
> 正式内核无调试信息：`DEBUG_INFO_NONE=y`、`DEBUG_FS` 关闭；优化为
> `CC_OPTIMIZE_FOR_PERFORMANCE` + ThinLTO（不是 O3/PGO/BOLT）。
> 正式版本 tag：`y700-7.3.11-r10`；历史 tag `y700-7.3.11-r9` 保留。
> **A 型：0055 双 DSI 命令广播修复；r9+0055 80 轮 manual80 中 `NORMAL_RUN` timeout=0、
> WDT=0、A-type recovery=0；r10 已移除 YRB3 recovery 代码。** 设备当前 r10：
> 亮度 1234、DPMS On、GDM 手动登录、无测试 unit。
>
> **2026-12-29 诊断与 K380 重配**：屏幕约 30 s 变暗来自 GNOME 电源模式
> `power-saver`（不是 `idle-dim`），约 180 s 完整息屏来自 `y700-screen-toggle.service`
> 的 `IDLE_TIMEOUT=180`；外接显示器以 PD 12 V/2.25 A 实充；K380 是经典蓝牙 3.0，
> 首次 `Paired: yes / Bonded: no`，BlueZ 的 `ClassicBondedOnly` 拒绝 HIDP；
> 经授权重新配对后 `Bonded: yes`、`store_hint=1` 并生成 K380 输入设备（实际按键待实测）。
> 新增 GTK4/libadwaita 桌面应用“Y700 自动息屏”（`rootfs/screen-off/`），拨片通过
> root helper 将 `IDLE_TIMEOUT` 在 0 与上次非零值（默认 180）间切换；关闭时电源键
> 亮/熄屏仍保留，不控制 GNOME `power-saver` 的 30 秒变暗。当前用户已用 App 关闭
> 自动息屏：`IDLE_TIMEOUT=0`、保存超时 180、`y700-screen-toggle.service` active。
>
> **2026-12-29 后续（已实机）**：设备当前 boot_a 为 **r10 + 0094 AICL hotplug
> 修复候选** `artifacts/boot/boot-y700-7.3.11-r10-aicl.img`，32,698,368 B，SHA256
> `b116a036bbb6b3374f38d40864d22a0b5fad3f9f234fd1c73f167da8f327f0dd`；uname 仍
> `7.3.11-y700-r10 #1`，正式 r10 产物/tag 未替换。0094 在每次 usbin-plugin/PD 合约
> 更新后发 `AICL_CMD.RESTART_AICL`，不改电压/电流/PDO；用户 15 次连续热插均恢复充电。
> OSK 的 `screen-keyboard-enabled` 已改 false，恢复 GNOME 原生“触屏显示/实体键盘隐藏”
> 自动逻辑；电脑模式方向记忆 user service `y700-desktop-orientation.service` active/enabled，
> 保存 `~/.config/y700/desktop-orientation=0`，平板模式仍由 GNOME 原生自动旋转。

## 0. 最高原则

> **绝对不能把硬件搞坏。** 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数
> 必须逐项与本机原厂 DTBO / 官方固件 / 实测证据核对后才能写入；不能从其它 SM8250
> 机型猜参数；不确定就保持原厂状态或不启用驱动。详见 [docs/safety.md](docs/safety.md)。

> **优先 upstream 合规；非合规 hack 必须被删除或明确标为未批准实验。** 修复应遵循
> 子系统标准 API/状态机，先定位根因；不得为了绕过根因引入临时 hack。r10 已由 0055
> 修复 A 型并移除 YRB3 recovery；0091/0092 仅保留为 r9 历史，不再属于正式镜像。

> **验证前不得写“修复/完成”。** 目视验证不可省；`dmesg` 干净不等于显示正常。
> 每次改动必须有可复现命令、前后对照、日志与 SHA。不要把随机通过当成稳定修复。

## 1. 当前状态（r10 / Y700 Final r10）

- 设备：Lenovo Legion Y700 Gen1，**TB-9707F**，SM8250-AC，12 GB RAM，256 GB UFS；
  bootloader 已解锁，**不要重新上锁**。
- 运行内核：Linux **7.3.11-y700-r10 #1**；当前 boot_a 为 **r10 + 0094 AICL 热插修复
  候选** `artifacts/boot/boot-y700-7.3.11-r10-aicl.img`（32,698,368 B，SHA256
  `b116a036bbb6b3374f38d40864d22a0b5fad3f9f234fd1c73f167da8f327f0dd`）。
  正式 r10 产物 `artifacts/boot/boot-y700-7.3.11-r10.img`（SHA256
  `614bfa291c7ebead2c0b72537094a42f8c6e3e263bf1a669c64d609f5e7383c2`）和 tag 保留；
  0094 尚未整合为新的正式发布。
- 正式配置只有一份：`kernel/config/y700-r10.config`；旧的 display/lean/old config
  已删除（git 历史仍可查）。构建脚本必须复制这份配置，不能再创建并行“官方配置”。
- 正式补丁：`0093`（0055 双 DSI 命令广播）；正式基线 commit `f1ddfab94352`。
  0090/h2 是 B 型修复；0064 是面板保留电源轨；0063 是 charger I2C guard；
  这些不可回退。
- **A 型 / B 型定义**：
  - **A 型**：s2idle resume 后全黑屏，伴随 NVT `NORMAL_RUN` timeout（A1/62）或
    WDT all-FD/FE；r9+0055 80 轮 manual80 中 0 次，r10 定案为 0055 双 DSI 命令
    广播时序修复；136A/E6AE 是下游最终 panic 入口。
  - **B 型**：无日志横向色带/条纹；已由 0090/h2 解决（`drm_atomic_helper_resume()`
    把 `drm_mode_config_reset()` 放进 modeset 锁）。#163 无 h2 第 6 次出条纹+WDT；
    #162/h2 100 轮、#164 再 50 轮无条纹。B 型修复不等于 A 型修复。
- **A 型修复与 recovery 移除**：r9+0055 80 轮 manual80 完成，`NORMAL_RUN` timeout=0、
  WDT=0、`A-type display recovery start`=0、WARNING/Call trace/BUG/DRM_ERROR/PLL=0；
  r10 已移除 `msm_kms_recover_display()` 及 touch recovery 调用。YRB3 recovery 不再
  属于正式版本；r9 历史镜像/说明仅作回退。
- 回退：`y700-7.3.10-s2idle-baseline`（kernel #164，
  `artifacts/boot/boot-y700-7.3.10-s2idleb1.img`）是当前安全回退；更早 r3/camera14、
  camera13、va6 保留；r4 已撤回（禁 LAB/IBB 导致花屏，勿用）。
- 用户态状态：标准 GDM / GNOME 50.1 Wayland（Turnip EGL/GL；GTK4 apps 的
  `GSK_RENDERER=vulkan` 保留）；GDM 手动登录；自动亮度服务当前 disabled/inactive；
  相机/传感器/音频/视频/充电等状态见 [README.md](README.md) 与 [docs/status.md](docs/status.md)。
- 未完成：45W PPS（需 2× SMB1396）；GPS/GNSS 本机无硬件链路。A 型已由 0055 修复
  （80 轮 manual80 未见复发）。

## 2. 不可回退的关键行为

- **0090/h2**：B 型修复，modeset 锁内 reset；不可用旧 workqueue panel reinit 替代。
- **0055/0093**：双 DSI 命令广播；正式 r10 已移除 YRB3 recovery，不得把 recovery 代码
  加回正式镜像。
- **0064/rails_kept**：首次 init 成功后保留 vddio/vdd/lab/ibb 电源轨；不可回退到
  unprepare 关轨，也不可禁 LAB/IBB 或改电压/电流值。
- **0063**：suspend 时 charger policy work 跳过硬件 I/O；不可删掉。
- **正式无调试内核**：不得重新引入 A-DIAG、`nvt_adbg_dump`、`nvt_adbg_per_retry`
  或诊断日志到正式镜像；诊断只能单独分支/镜像。
- 相机：前摄 GRBG / 后摄 BGGR；全幅拍照与录像路径；不要改回 GRBG 或启用未匹配的
  vendor CCM；相机用户态与内核状态见 [docs/camera-bringup.md](docs/camera-bringup.md)。
- 传感器/旋转：原生方案（DTS rotation + iio-sensor-proxy 属性广播），不要恢复旧
  autorotate helper；自动亮度服务默认 disabled，需用户同意才启用。
- 充电：`qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1` 才启用
  stock 写路径；不要开 `set_float_voltage=1`，不要写 9.2 A。

## 3. 环境、路径与构建

- Windows 工作区：`D:\GitHub\Y700`（本仓库）。WSL1：`wsl.exe -d Ubuntu-26.04 -u root -- bash ...`。
- WSL 源码：`/home/<user>/y700/linux`（**ext4 路径**，不要放 `/mnt/d` NTFS）；
  正式分支 `y700-7.3.11-r10`，commit `f1ddfab94352`；正式配置
  `kernel/config/y700-r10.config`。
- 正式构建入口（tracked）：[scripts/build_boot.sh](scripts/build_boot.sh)。它复制正式
  配置、`olddefconfig`、构建 DTB/Image、wrap/gzip、initramfs、pack_boot；内置
  `Y700_CMDLINE_EXTRA="qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1"`。
  默认 `BUILD_DIR=$KERNEL_DIR/build-r10`，产物 `boot-y700-7.3.11-r10.img`。
- 必须使用 `LOCALVERSION=`（空）构建，避免 uname 追加 `+`；配置中
  `CONFIG_LOCALVERSION="-y700-r10"`。正式 uname 应为 `7.3.11-y700-r10 #1`。
- 完整从零构建步骤、外部输入、固件提取、rootfs 安装、验收与故障恢复见
  [docs/build-from-zero.md](docs/build-from-zero.md)。不要依赖未跟踪的 `work/` 脚本作为
  唯一构建入口。
- 内核/用户态镜像、完整原厂镜像、dump、私钥不提交 Git。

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
2. 正式配置只保留 `kernel/config/y700-r10.config`；旧配置不再并存。
3. 重新构建并实机验证：uname、SHA、DPMS On、无 debugfs；至少做短休眠 sanity；
   0055/A 型改动需做 manual80 对照并记录 timeout/WDT 次数。
4. 更新文档：README、AGENTS、docs/status.md、docs/lessons-learned.md、
   docs/porting-lessons.md、patches/README.md、docs/patch-config-audit.md（如审计范围变化）。
5. 提交并打 annotated tag（tagger River Zhou），推送 `origin` 与 `github`；核对
   `git ls-remote`。正式发布 tag 形如 `y700-7.3.11-rN`。当前：`y700-7.3.11-r10`。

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
  - [docs/lessons-learned.md](docs/lessons-learned.md) — 经验集中版。
  - [patches/README.md](patches/README.md) — 补丁来源、顺序与审计。
  - [docs/camera-bringup.md](docs/camera-bringup.md)、[docs/sensors-video.md](docs/sensors-video.md)、
    [docs/charging.md](docs/charging.md)、[docs/audio-design-goals.md](docs/audio-design-goals.md)。
