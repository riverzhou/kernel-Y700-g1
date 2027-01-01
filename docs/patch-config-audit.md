# 全量内核补丁与配置审计（Y700 r15.8，含 r15/r14/r13/r12/r11/r10/r9/r8 审计历史）

> **2027-01-01 r15.8 定版**：内核源码分支/tag `y700-7.3.11-r15.8`，commit
> `d651c8c3eb5927d2019405841b1c533b8a7f18c0`（父 `dccc9f0bb5a8` = r15 内核基线）；
> 唯一正式配置仍为 `kernel/config/y700-r15.config`（`CONFIG_LOCALVERSION="-y700-r15"`）；
> 正式 boot `artifacts/boot/boot-y700-7.3.11-r15.8.img`，31,510,528 B，SHA256
> `0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`；Image gz SHA256
> `37b4f6c893e1056c57c99a7b15c7d781511ffd95b7aee38448726959ae362463`；DTB SHA256
> `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。
> r15.8 新增触摸 shutdown 深睡补丁 `0134`，`patches/` 现为
> **121 个有效补丁 + 9 个历史归档**；121/121 有效补丁的 patch-id 与最终树提交匹配。
> initramfs 同时增加 `androidboot.mode=charger` 最小文本充电模式；实机验证接充电器
> 关机不启动 GNOME、拔充电器自动断电、正常拔充电器关机 RTC 冷启动通过。详见
> [status.md](status.md) r15.8 节。以下保留 r15/r14/... 审计历史。

> **2027-01-01 r15 定版**：内核源码分支/tag `y700-7.3.11-r15`，commit
> `dccc9f0bb5a8d74fba6846bc4c3d00bc370b02b0`（父 `442109fafbd0` = r14 内核基线）；
> 唯一正式配置 `kernel/config/y700-r15.config`（`CONFIG_LOCALVERSION="-y700-r15"`、
> `CONFIG_FUSE_FS=y`、`CONFIG_NR_CPUS=8`、`# CONFIG_KALLSYMS_ALL is not set`、
> `CONFIG_SECURITY_LANDLOCK=y`，无 DEBUG_INFO/DEBUG_FS）；正式 boot
> `artifacts/boot/boot-y700-7.3.11-r15.img`，31,510,528 B，SHA256
> `1474445a8d8ab5e6d5a99f4657a60aaad9b6897ee35e26cf77af4e056b62c9f4`；Image gz SHA256 `ce6baa80a96de26192893a8938fa1300182d989e488a6427a420f77c00d17dcc`；DTB SHA256
> `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。r15 修复 3 个 dmesg 告警源（`0131`–`0133`：DSI deferred probe、
> FastRPC DMA mask 顺序、rx_macro reg_defaults 排序），`patches/` 现为
> **120 个有效补丁 + 9 个历史归档**；120/120 有效补丁的 patch-id 与最终树提交匹配。
> 配置将 NR_CPUS 512→8、关闭 KALLSYMS_ALL、启用 LANDLOCK；rootfs 清理 FUSE 模块加载、
> AppArmor/Yama sysctl、cron、SCSI udev、蓝牙目录模式告警，并关闭 CS35L45 启动 DSP
> 预加载（首次播放再加载）。测试最好启动 4.471 s（正式首次 6.409 s；r14 约 6.30 s），Slab 约 104 MB
> （r14 约 141 MB）。完整分类见 [dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md)。
> 以下保留 r14/r13/r12/r11/r10/r9/r8 审计历史。

> **2027-01-01 r14 定版**：内核源码分支/tag `y700-7.3.11-r14`，commit
> `442109fafbd0061c7cbadddb10d9afdd072ef506`（父 `f530ee4ce829` = r13 内核基线）；
> 唯一正式配置 `kernel/config/y700-r14.config`（`CONFIG_LOCALVERSION="-y700-r14"`、
> `CONFIG_FUSE_FS=y`，无 DEBUG_INFO/DEBUG_FS）；正式 boot
> `artifacts/boot/boot-y700-7.3.11-r14.img`，32,784,384 B，SHA256
> `62b1c877819c707f4fcf5d01b729450f7e2cd28519abb55cd07f70bfff711ab4`；Image gz SHA256 `71bce67c44073e1921562899d90c1e5d68f2aa4cfecdac89a3a025f76b2b0849`；DTB SHA256
> `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。
> r14 完成 ShioUmiusi/TB-9707F_Mainline 全部 70 个补丁的源码级深审，新增 11 个
> 维护补丁（`0120`–`0130`）：camcc runtime PM、GPU BCM 的 OPP/interconnect DTS
> 前提、Iris Gen1 编码器 profile/level/timestamp/crop/QP 修复、CS35L45 preload
> clear、SoundWire IRQ trigger/hclk、q6core 假 ready、q6afe vote handle、
> q6asm prepare 回滚、q6afe-dai shutdown 顺序、双 CS35L45 codec 配置、FastRPC
> buffer/device 生命周期和 qcom_pas_stop 失败保护。`patches/` 现为
> **117 个有效补丁 + 9 个历史归档**；117/117 有效补丁的 patch-id 与最终树提交匹配。
> 构建保持 `CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y`（O2）+ ThinLTO，并增加
> `-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics`；`-mtune=cortex-a77`
> 实测回退 CPU7 syscall 路径，已拒绝。详细评估与测试见
> [shio-review-2027-01-01.md](shio-review-2027-01-01.md)。
> 以下保留 r13/r12/r11/r10/r9/r8 审计历史。

> **2027-01-01 r13 定版**：内核源码分支/tag `y700-7.3.11-r13`，commit
> `f530ee4ce82954338abbfc0dd1f7c77eddf340fc`（父 `729af9bf0bc4` = r12 内核基线）；
> 唯一正式配置 `kernel/config/y700-r13.config`（`CONFIG_LOCALVERSION="-y700-r13"`、
> `CONFIG_FUSE_FS=y`，无 DEBUG_INFO/DEBUG_FS）；正式 boot
> `artifacts/boot/boot-y700-7.3.11-r13.img`，32,776,192 B，SHA256
> `7b3bc7f756c463eae5ede4cd979846ddd953e1e273b2e85262efb08f67b91563`；Image gz SHA256 `79d2565fc9caeba89c79a3411191311bbb5a8d873481014dead6d3322e4c5562`；DTB SHA256
> `ec644a778e8af37fb393e93566889dc3311b6bb038af674dc79d5e0fe9686323`。
> r13 在 r12 基础上吸收 25 个上游/社区补丁（`0095`–`0119`）：RTC SDAM offset、
> typec CC debounce/PD PHY/wakeup-source、DisplayPort 非 host 静默拒绝、RX 0 dB
> 上限、q6dsp iommus 节点泄漏、hci_qca memdump work、bq27xxx 状态复查/缺失属性、
> CPU-DDR active-only、UFS lane clocks、A650 BCM DDR votes、SCM high VMIDs、
> PDR INDACK、WCD938x 复位/MBHC/CLSH/slave IRQ、Iris LAST/drain、u_ether wake TX、
> FastRPC freezable wait、PCIe D3cold 与 KTZ8866 LCD bias regulator。
> `patches/` 已重整为 **106 个有效补丁 + 9 个历史归档**；4 个旧导出（0053/0057/
> 0084/0089b）已按最终树重导出；`0019/0027/0070–0075/0091` 移入
> `patches/historical/`。所有 106 个有效补丁的 patch-id 均与最终树中的提交匹配。
> 正式 cmdline 增加 `pcie_port_pm=force fw_devlink.sync_state=timeout`；测试镜像
> 5 轮 s2idle 全部成功，PCIe/WiFi 每轮重新上电并自动重连，RTC/显示/音频/蓝牙/
> 传感器/视频正常。详细测试见 [community-2027-01-01.md](community-2027-01-01.md)。
> 以下保留 r12/r11/r10/r9/r8 审计历史。

> **2026-12-30 r12 定版**：内核源码沿用 r11 `729af9bf0bc4`，无新增代码补丁；唯一正式配置
> `kernel/config/y700-r12.config`（`CONFIG_LOCALVERSION="-y700-r12"`、`CONFIG_FUSE_FS=y`，
> 无 DEBUG_INFO/DEBUG_FS，`olddefconfig` 后与仓库配置逐字节一致）；boot
> `artifacts/boot/boot-y700-7.3.11-r12.img`，32,776,192 B，SHA256
> `5a1b7737b4ea65bd3c2ec1aa3ac1f3611fac9f0a0a2e7fb1cbe23e21458b6e51`；Image gz SHA256 `cd1d8a2e7fc74775e6e3acf638c3e29a6aefae5875074f474da2942975145748`。
> r12 修复：FUSE 内建（AppImage 直接运行）；PipeWire `default.clock.min-quantum=2048`
> （sink 实际 1024 帧）加 `rootfs/99-y700-qqm-buffer.conf` 的 QQM 缓冲规则消除
> 44.1/48 kHz 低延迟 xrun（QQM 44.1/48 各 60 秒 ERR=0；干净 276 帧 pw-play 流 ERR=0）。
> 以下保留 r11/r10/r9/r8 审计历史。

> **2026-12-29 r11 定版历史**：在 r10 `f1ddfab94352` 基础上合入
> **0094 `power: supply: pm8150b: restart AICL after PD contract updates`**
> （WSL commit `729af9bf0bc4`，作者/SoB River Zhou，4,544 B，checkpatch 无输出）。
> 正式分支 `y700-7.3.11-r11`，commit `729af9bf0bc4`；唯一正式配置
> `kernel/config/y700-r11.config`（`CONFIG_LOCALVERSION="-y700-r11"`，无
> DEBUG_INFO/DEBUG_FS，`olddefconfig` 后与仓库配置逐字节一致）；boot
> `artifacts/boot/boot-y700-7.3.11-r11.img`，32,702,464 B，SHA256
> `a069eb7e7fe57e105a16faa0486c25ff99f57b88c3cfa8b4cc60732807751daa`；Image gz SHA256
> `c2f7a8ce14a62d251a04d6aeb08b2581b858f4e35f446064077da2aa63e1fecc`。
> 0094 只重启 PM8150B AICL 状态机，不改电压/电流/PDO；连续 15 次热插验证通过，
> r11 上标准充电器实测 Charging +2.906 A、AICL/ICL 3 A。以下保留 r10/r9/r8 审计历史。

> **2026-12-29 r10 定版历史**：在 r9 `17be6a1a3` 上合入 ShioUmiusi 的
> **0055 `drm/msm/dsi: support dual-DSI command broadcast`**（本地补丁编号 `0093`），
> 并移除 YRB3 `msm_kms_recover_display()` / touch recovery 调用（revert `ca565f49d`）。
> 正式分支 `y700-7.3.11-r10`，commit `f1ddfab94352`；正式配置
> `kernel/config/y700-r10.config`（`CONFIG_LOCALVERSION="-y700-r10"`，仍无
> DEBUG_INFO/DEBUG_FS）；boot `artifacts/boot/boot-y700-7.3.11-r10.img` SHA256
> `614bfa291c7ebead2c0b72537094a42f8c6e3e263bf1a669c64d609f5e7383c2`；Image gz
> `2579ccfa955838c5ff29c4ca7a71fa2325e031d844a38a57a853190554f46ac9`。
> r9+0055 manual80：80 轮 0 次 `NORMAL_RUN` timeout、0 次 WDT、0 次 A-type recovery、
> 0 条 WARNING/Call trace/BUG/DRM_ERROR/PLL；r10 已移除 recovery 代码。
> 本页下方“89 个 patch”是 r10 定版时审计快照；当前目录为 90 个 patch（40 River）。

> **2026-12-28 7.3.11 更新**：已把 YRB2/r8 的补丁系列 rebase 到 Linux **7.3.11**，
> 新正式版为 **YRB3 / r9**（`7.3.11-y700-rb3 #1`，tag `y700-7.3.11-r9` /
> `y700-7.3.11-recovery-baseline3`）。0075 fastrpc 已在上游 7.3.11，重放时跳过；
> 其余 103 个提交按原语义重放。82 个 patch 文件已从 7.3.11 提交重新导出；
> 0019/0027/0072–0074/0075 保留为历史/未应用说明。官方配置改为
> `kernel/config/y700-rb3.config`，并关闭 `DEBUG_INFO`/`DEBUG_FS`
> （`CONFIG_DEBUG_INFO_NONE=y`、`# CONFIG_DEBUG_INFO is not set`、
> `# CONFIG_DEBUG_FS is not set`）。r9 构建 Image SHA256
> `59a00fa314cc39b91fe5e79b9e74729173483c5aba5f1b8e0413e43ce7578c23`，boot
> `acab1dbadbfc22036f86b158c4644b9180b4dcc7e2ef90252d2d5a691b782767`，vmlinux 68M
> 且无 debug sections。下面保留 r8 的完整审计记录作为历史依据。

> 审计时间：2026-12-28。范围：`patches/*.patch`（r10 后 89 个文件）、
> `kernel/config/y700-rb2.config`（唯一正式配置）、WSL 最终分支
> `y700-recovery-baseline2`（commit `940352285`）、`scripts/build_boot.sh` 及最终发布文档。
> 目标不是“把历史都改一遍”，而是保证**最终树、正式配置、正式补丁与文档**没有差错，
> 并把历史失败实验明确标注。

## 1. 结论摘要

- **补丁文件 89 个**：39 个 River Zhou（本项目，0049–0093 及 0070–0074 历史实验）、
  25 个 ShioUmiusi、21 个 Jiekai He、4 个其他上游作者（Chaz Bailey、John Keeping、
  Val Packett、Arpit Saini）。上游原始 patch 保留原作者署名；本项目 patch 全部 River。
- **最终树** `y700-recovery-baseline2` 基于 `ac16bd316`（#164 s2idle baseline），
  顶部两个提交：
  - `1f008d0a6` YRB2 harden DRM display-only recovery
  - `940352285` YRB2 audit cleanup（重复 set_drvdata + 6 个文件 mode）
- **修复的真实问题**：
  1. `drivers/usb/typec/mux/nb7vpq904m.c`：`i2c_set_clientdata()` 被调用两次
     （v7.3.10 基线已有，旧 patch 0020 又加一次）→ YRB2/0092 删除重复。
  2. `sound/soc/qcom/qdsp6/q6dsp-lpass-clocks.c`：`dev_set_drvdata()` 重复
     （v7.3.10 基线已有，旧 patch 0043 又加一次）→ YRB2/0092 删除重复。
  3. 6 个 Y700 源文件 mode 100755（DTS/DTSI、aw8697、qcom_pm8150b_charger、
     y700-earlycon、y700_font8x16）→ 统一 100644。
  4. 0091 结构/并发加固：正式 header、Kconfig 依赖、设备指针 READ/WRITE_ONCE、
     DRM unregister 清理、touch remove cancel_work_sync、atomic active、拒绝嵌套
     suspend（`mode_config.suspend_state` 已存在时返回 `-EBUSY`）。
- **补丁文件结构修复**：
  - 0019：原文件缺 `diff --git`、diffstat 截断 → 从 WSL commit `e61703da5` 重新导出；
  - 0089：原文件含两封 mbox → 拆为 `0089a-...`（firmware reload）和
    `0089b-...`（0xFE reset）；
  - 0028：原文件是错误/过期的 v4 变体（多了一层 `is_master`，会破坏 D-PHY/单链路
    启动）→ 替换为干净 v4 `809f5847d`（上游 v4 `25b6e178b` 含 T5 调试打印，不用）；
    最终树本来就是干净 v4，补丁文件现已与树一致；
  - 0072–0074：历史失败实验，纳入 git 历史并保留在 patches（未在最终树），不再
    留在 untracked；`incident-0706/` 含真实网络信息，已移到忽略的 `work/`；
  - 39 个 River patch 全部含 `Signed-off-by: River Zhou <riverzhou2000@163.com>`；
    无 agent/占位作者。
- **没有 TEST/A-DIAG/debugfs 补丁**进入正式树；正式 r8 无 `nvt_adbg_dump`、
  无 `nvt_adbg_per_retry`。

## 2. 配置审计

- **唯一正式配置**：`kernel/config/y700-rb2.config`（320,554 B，实际 r8 构建的
  `.config`，含 `CONFIG_LOCALVERSION="-y700-rb2"`）。
- 旧 `kernel/config/y700-abl-lean.config`、`y700-display.config`、
  `y700-old-display-prev.config`、`y700-old-26patch.config` 已删除（git 历史可查）。
- 旧 lean → 最终配置的关键差异（`olddefconfig` 解析后的真实差异，约 35 行）：
  - `LOCALVERSION`：`-y700` → `-y700-rb2`；
  - `CONFIG_LTO=y` / `CONFIG_LTO_CLANG=y`（ThinLTO，`LTO_CLANG_THIN=y`）；
  - `DVB_CORE`、`MEDIA_TUNER` 及 10 个 tuner、`QCOM_VADC_COMMON` 从 `=m` 变 `=y`；
  - `SQUASHFS_DECOMP_SINGLE` → `SQUASHFS_DECOMP_MULTI`；
    `SQUASHFS_MOUNT_DECOMP_THREADS` 显式 not set；
  - `UCLAMP_BUCKETS_COUNT=5` 等。
- 关键正式选项：`CONFIG_MODULES=y`、`CONFIG_DRM_MSM_KMS=y`、
  `CONFIG_TOUCHSCREEN_NT36523_SPI=y`（0091 的 Kconfig 依赖已加
  `depends on SPI && DRM_MSM_KMS`）、`CONFIG_CHARGER_QCOM_PM8150B=y`、
  `CONFIG_QCOM_FASTRPC=y`、`CONFIG_VIDEO_QCOM_IRIS=y`、
  `# CONFIG_VIDEO_QCOM_VENUS is not set`、`CONFIG_VIDEO_Y700_CAMERA=y`。
- 构建脚本 `scripts/build_boot.sh` 已修正：
  - 复制 `y700-rb2.config`；默认 `BUILD_DIR=build-rb2`；
  - 内置 `Y700_CMDLINE_EXTRA="qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1"`；
  - 使用 `y700-initramfs-next.cpio.gz`（不是旧 min）；
  - 输出 `Image-7.3.10-r8.*` / `boot-y700-7.3.10-r8.img`，并校验 hash。
- 不再把未跟踪的 `work/build_final.sh` 当作唯一构建入口。

## 3. 补丁结构审计结果

| 项目 | 结果 |
|---|---|
| 文件数 | 88（`patches/*.patch`，含 0072–0074 历史实验） |
| 作者 | River Zhou 39；ShioUmiusi 24；Jiekai He 21；其他 4 |
| River patch SoB | 39/39 |
| TEST/A-DIAG/debugfs patch | 0 |
| 0019 | 从 `e61703da5` 重新导出，含 2 个 `diff --git`，不再截断 |
| 0028 | 干净 v4 `809f5847d`（最终树一致；不是 v1/不是带 T5 的 25b6） |
| 0089 | 拆为 0089a/0089b 两封独立 mbox |
| 0072–0074 | 历史失败实验，已纳入 git，未进入最终树 |
| 最终树重复 set_drvdata | 0（YRB2/0092 修复） |
| 6 个 Y700 源文件 mode | 100644（YRB2/0092 修复） |
| 0091 重放 | 与 0092 一起 `git am` 到 #164 应得到 `940352285` 树 |

## 4. 文档审计

- README 已重写为当前 r8/YRB2 单一块：版本/uname/hash/tag、支持矩阵、安全边界、
  仓库结构、构建快速入口、文档导航、回退与历史；不再保留多个“最终正式版”横幅。
- AGENTS 已重写为当前 r8/YRB2：最高原则、A/B 定义、不可回退项、环境/构建、刷机、
  发布/审计流程、文档索引；作者邮箱例外与隐私规则统一。
- `docs/status.md`：r7 节已移到历史 08:11 块之后；r8 节追加在末尾；早期历史中
  `y700-rb1.config` 误替换处已恢复为历史名（见下）。
- 新增：
  - [docs/build-from-zero.md](build-from-zero.md)：从 0 到完整系统的操作手册；
  - [docs/porting-lessons.md](porting-lessons.md)：移植/休眠修复经验总结；
  - 本文件。
- `docs/lessons-learned.md` 追加 A/B、时间线索、失败候选、YRB2 方法学；旧的
  “s2idle 已修好”必须理解为 B 型，不能覆盖 A 型。
- 旧休眠研究/历史文档保留为证据，不作为当前结论；当前结论以 README、本文件、
  porting-lessons、status 末尾 r8 节为准。

## 5. 验证命令与证据

```bash
# 文档仓库
git status
git log --format='%an <%ae> | %cn <%ce>' -5
grep -RniE 'TEST-ONLY|A-DIAG|nvt_adbg_dump|nvt_adbg_per_retry' README.md AGENTS.md \
  kernel/config/y700-rb2.config patches/0091* patches/0092* || true

# 最终树
wsl.exe -d Ubuntu-26.04 -u root -- bash -lc \
  'cd /home/<user>/y700/linux && git status --short && git log --oneline -3 \
   && git diff --check y700-s2idle-baseline..y700-recovery-baseline2 \
   && git ls-tree -r y700-recovery-baseline2 | grep "^100755" | grep -E \
     "sm8250-lenovo-tb9707f|aw8697.c|qcom_pm8150b_charger.c|y700-earlycon|y700_font" || true'

# 最终设备
# uname -a -> 7.3.10-y700-rb2 #1
# /sys/class/drm/card0-DSI-1/dpms -> On
# /sys/kernel/debug/nvt_adbg_dump -> No such file
# 无 active y700-a-* unit
```

YRB2/r8 实机验证：20 轮短休眠完成，1 次 A 型 timeout → 1 次
`A-type display recovery start/done`，DPMS On，无 WARNING/Call trace/BUG/DRM_ERROR/PLL；
`work/a-type-hw-r8-sanity/`。r7 同恢复语义的两轮 150 轮 stress（20 次恢复含 4 WDT）与
3 轮长休眠 sanity 仍为恢复语义的有效证据。
`scripts/build_boot.sh` 已在 WSL 用正式配置重新构建并 pack，得到与发布 r8 完全相同的
boot SHA256 `bc1b43d236cf58fc98c2b9b6d51f908ad0d814cf0a676cba640591ded5036cd5`
（输出 `check-r8/boot-y700-7.3.10-r8.img`）。

## 6. 仍 open/明确不声称

- **A 型根因仍 open**：136A 的 TDDI 硬件中断源未知；YRB2 是用户批准的兜底。
- 未验证/未移植：45W PPS、GNSS（硬件链路不存在）、Spectra ISP。
- 历史内部版本号（旧 r7=#71）与正式 `y700-7.3.10-r7/r8` 不同；文档已消歧。
- 上游 v4 0028 已核对，当前没有 v5；未来若出现新版本必须重新审计。
