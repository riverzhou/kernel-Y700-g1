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

> **2026-12-28 当前正式状态：`y700-7.3.11-r9` / Y700 Recovery Baseline 3（YRB3）**：
> 内核 uname **`7.3.11-y700-rb3 #1`**；WSL 分支 `y700-recovery-baseline3`，commit
> `17be6a1a3`（基于 #164 s2idle baseline `ac16bd316`）。正式 boot
> `artifacts/boot/boot-y700-7.3.11-r9.img`，SHA256
> `acab1dbadbfc22036f86b158c4644b9180b4dcc7e2ef90252d2d5a691b782767`；Image SHA256
> `59a00fa314cc39b91fe5e79b9e74729173483c5aba5f1b8e0413e43ce7578c23`。唯一正式配置
> `kernel/config/y700-rb3.config`（`CONFIG_LOCALVERSION="-y700-rb3"`）；补丁
> `patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch`。
> 正式内核无调试信息：`DEBUG_INFO_NONE=y`、`DEBUG_FS` 关闭；优化为
> `CC_OPTIMIZE_FOR_PERFORMANCE` + ThinLTO（不是 O3/PGO/BOLT）。
> 新基线 tag：`y700-7.3.11-recovery-baseline3`；正式版本 tag：`y700-7.3.11-r9`。
> **A 型根因仍 open；YRB3 是用户批准的内核级兜底，不是根因修复，不得写成 A 型已修好。**
> 设备当前 r9：80 轮回归完成（1 次 A 型 timeout，recovery 后条纹需第二次唤醒才清）；亮度 1234、GDM 手动登录。

## 0. 最高原则

> **绝对不能把硬件搞坏。** 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数
> 必须逐项与本机原厂 DTBO / 官方固件 / 实测证据核对后才能写入；不能从其它 SM8250
> 机型猜参数；不确定就保持原厂状态或不启用驱动。详见 [docs/safety.md](docs/safety.md)。

> **优先 upstream 合规；非合规 hack 必须被删除或明确标为未批准实验。** 修复应遵循
> 子系统标准 API/状态机，先定位根因；不得为了绕过根因引入临时 hack。根因未明就保持
> blocked/未解决，并如实记录失败。**唯一例外**：用户明确批准的 YRB3 妥协（0091）
> 已写入正式基线；它是非上游跨子系统兜底，只能作为自动恢复，不能冒充根因修复，
> 也不能成为继续添加未批准 hack 的理由。

> **验证前不得写“修复/完成”。** 目视验证不可省；`dmesg` 干净不等于显示正常。
> 每次改动必须有可复现命令、前后对照、日志与 SHA。不要把随机通过当成稳定修复。

## 1. 当前状态（r9 / YRB3）

- 设备：Lenovo Legion Y700 Gen1，**TB-9707F**，SM8250-AC，12 GB RAM，256 GB UFS；
  bootloader 已解锁，**不要重新上锁**。
- 运行内核：Linux **7.3.11-y700-rb3 #1**；当前 boot_a 为正式 r9 镜像
  `artifacts/boot/boot-y700-7.3.11-r9.img`（32,698,368 B，SHA256
  `acab1dbadbfc22036f86b158c4644b9180b4dcc7e2ef90252d2d5a691b782767`）。
- 正式配置只有一份：`kernel/config/y700-rb3.config`；旧的 display/lean/old config
  已删除（git 历史仍可查）。构建脚本必须复制这份配置，不能再创建并行“官方配置”。
- 正式补丁：`0091`（DRM display-only recovery）；正式基线 commit `17be6a1a3`。
  0090/h2 是 B 型修复；0064 是面板保留电源轨；0063 是 charger I2C guard；
  这些不可回退。
- **A 型 / B 型定义**：
  - **A 型**：s2idle resume 后全黑屏，伴随 NVT `NORMAL_RUN` timeout（A1/62）或
    WDT all-FD/FE；根因入口已缩到 TDDI 异步硬件中断 45（int_mask3 bit4）→
    `sub_136A` → `E6AE` panic-FD，但硬件中断源未命名，根因仍 open。
  - **B 型**：无日志横向色带/条纹；已由 0090/h2 解决（`drm_atomic_helper_resume()`
    把 `drm_mode_config_reset()` 放进 modeset 锁）。#163 无 h2 第 6 次出条纹+WDT；
    #162/h2 100 轮、#164 再 50 轮无条纹。B 型修复不等于 A 型修复。
- **YRB3 妥协**：touch timeout/WDT 错误 work → `msm_kms_recover_display()` →
  `drm_mode_config_helper_suspend()` → `msleep(20)` → `resume()`；带 pending/active
  防重入；不重启、不跳过 s2idle、不依赖用户态、不改电压/时钟。验证：两轮 75 轮短
  休眠共 150 轮、20 次自动恢复（含 4 次 WDT）全部成功，长休眠 3 轮 sanity，正式 r8 20 轮 sanity 1 次恢复（r7 为 2 次）；r9 已构建/刷机，80 轮回归完成（1 次 A 型 timeout，recovery 后条纹需第二次唤醒才清）；DPMS On，无 WARNING/Call trace/DRM_ERROR/PLL。
- 回退：`y700-7.3.10-s2idle-baseline`（kernel #164，
  `artifacts/boot/boot-y700-7.3.10-s2idleb1.img`）是当前安全回退；更早 r3/camera14、
  camera13、va6 保留；r4 已撤回（禁 LAB/IBB 导致花屏，勿用）。
- 用户态状态：标准 GDM / GNOME 50.1 Wayland（Turnip EGL/GL；GTK4 apps 的
  `GSK_RENDERER=vulkan` 保留）；GDM 手动登录；自动亮度服务当前 disabled/inactive；
  相机/传感器/音频/视频/充电等状态见 [README.md](README.md) 与 [docs/status.md](docs/status.md)。
- 未完成：A 型根因；45W PPS（需 2× SMB1396）；GPS/GNSS 本机无硬件链路。

## 2. 不可回退的关键行为

- **0090/h2**：B 型修复，modeset 锁内 reset；不可用旧 workqueue panel reinit 替代。
- **0091/YRB3**：正式 recovery 兜底；保留 pending/active 防重入、timeout/WDT 两路径；
  不得改成用户态恢复、自动重启或跳过休眠。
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
  正式分支 `y700-recovery-baseline3`，commit `17be6a1a3`；正式配置
  `kernel/config/y700-rb3.config`。
- 正式构建入口（tracked）：[scripts/build_boot.sh](scripts/build_boot.sh)。它复制正式
  配置、`olddefconfig`、构建 DTB/Image、wrap/gzip、initramfs、pack_boot；内置
  `Y700_CMDLINE_EXTRA="qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1"`。
  默认 `BUILD_DIR=$KERNEL_DIR/build-rb3`，产物 `boot-y700-7.3.11-r9.img`。
- 必须使用 `LOCALVERSION=`（空）构建，避免 uname 追加 `+`；配置中
  `CONFIG_LOCALVERSION="-y700-rb3"`。正式 uname 应为 `7.3.11-y700-rb3 #1`。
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
2. 正式配置只保留 `kernel/config/y700-rb3.config`；旧配置不再并存。
3. 重新构建并实机验证：uname、SHA、DPMS On、无 debugfs；至少做短休眠 sanity；
   A 型/YRB3 改动需做包含 timeout/WDT 的 stress 并记录恢复次数。
4. 更新文档：README、AGENTS、docs/status.md、docs/lessons-learned.md、
   docs/porting-lessons.md、patches/README.md、docs/patch-config-audit.md（如审计范围变化）。
5. 提交并打 annotated tag（tagger River Zhou），推送 `origin` 与 `github`；核对
   `git ls-remote`。正式发布 tag 形如 `y700-7.3.11-rN`；基线 tag 形如
   `y700-7.3.11-*-baseline`。当前：`y700-7.3.11-r9` 与
   `y700-7.3.11-recovery-baseline3`。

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
