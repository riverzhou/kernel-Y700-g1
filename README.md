# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.11-y700 / Ubuntu 26.04.1 ARM64 移植

> **当前正式版：`y700-7.3.11-r9` / Y700 Recovery Baseline 3（YRB3）**
>
> - 正式内核：`7.3.11-y700-rb3 #1`（`CONFIG_LOCALVERSION="-y700-rb3"`）
> - 正式基线 tag：`y700-7.3.11-recovery-baseline3`；版本 tag：`y700-7.3.11-r9`
> - WSL 源码：`y700-recovery-baseline3`，commit `17be6a1a3`（基于 #164 s2idle baseline `ac16bd316`）
> - Boot：`artifacts/boot/boot-y700-7.3.11-r9.img`（32,698,368 B），SHA256 `acab1dbadbfc22036f86b158c4644b9180b4dcc7e2ef90252d2d5a691b782767`
> - Image SHA256：`59a00fa314cc39b91fe5e79b9e74729173483c5aba5f1b8e0413e43ce7578c23`
> - 正式配置：`kernel/config/y700-rb3.config`（唯一正式配置，无调试诊断）
> - 补丁：`patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch`
> - 无调试信息：`CONFIG_DEBUG_INFO_NONE=y`、`# CONFIG_DEBUG_INFO is not set`、`# CONFIG_DEBUG_FS is not set`；优化为 `CC_OPTIMIZE_FOR_PERFORMANCE` + ThinLTO（非 O3/PGO/BOLT）
>
> **A 型根因仍未解决。** YRB3 是用户批准的内核级兜底：NT36523 `NORMAL_RUN` timeout/WDT 后，由 MSM DRM 做一次 display-only `drm_mode_config_helper_suspend()/resume()`；不重启、不跳过 s2idle、不用用户态、不改电压/时钟。A 型仍会发生，但自动恢复，不再留下黑屏/WDT。详见 [docs/status.md](docs/status.md) 与 [docs/porting-lessons.md](docs/porting-lessons.md)。

![Kernel](https://img.shields.io/badge/kernel-7.3.11--y700--rb3-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

## English summary

A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F, Snapdragon 870 /
SM8250-AC)**: Linux **7.3.11-y700-rb3** (Y700 Recovery Baseline 3), minimal
initramfs, and Ubuntu 26.04.1 ARM64 with standard GDM / GNOME 50.1 Wayland.
The final release is **r9** (`y700-7.3.11-r9`). B-type s2idle stripes are fixed
by the h2/0090 modeset-lock change. A-type (resume black screen, NT36523 timeout/WDT)
root cause remains open; YRB3 is a kernel-level display-only DRM recovery fallback
and is **not** an upstream root-cause fix.

## 当前功能状态

| 子系统 | 状态 |
|---|---|
| 内核 / 启动 | Linux **7.3.11-y700-rb3 #1**；ABL-DTB boot；正式 r9 镜像已刷入 boot_a；无 A-DIAG/debugfs 诊断 |
| 显示 / 触控 | 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；DP 4K60（4-lane HBR2）已实机确认 |
| 休眠 / 唤醒 | B 型条纹由 0090/h2 修复（100+50 轮对照）；A 型由 0091/YRB3 自动 DRM display-only recovery 兜底（150 轮 stress：20 次恢复，含 4 次 WDT；长休眠 3 轮 sanity）；**A 型根因仍 open** |
| 音频 | QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | QCA6390 WiFi + BT；已配对蓝牙键盘/鼠标；A2DP 已验证 |
| 电源 / 充电 | PM8150B stock 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A 已验证；45W PPS 未移植 |
| 桌面 | Ubuntu 26.04.1 + 标准 GDM / GNOME 50.1 Wayland（EGL/GL on Turnip）；GTK4 应用 `GSK_RENDERER=vulkan`；Chrome、IBus 中文输入；GDM 手动登录 |
| 传感器 / 方向 | SLPI Sensor Core（重力/陀螺/光线/距离/罗盘）；iio-sensor-proxy + 原生自动旋转；`tb9707f-als.service` 当前 disabled/inactive |
| 视频硬解 | H.264 / HEVC / VP9 8/10-bit，qcom-iris + VA-API/V4L2；Chrome 2160p60 经用户代理已验证 |
| 相机 | 前 S5K4H7（GRBG）、后 OV13B10（BGGR），mainline CAMSS/CAMCC/CCI；GTK4 “Y700 相机”应用：预览、全幅拍照、GPU 去马赛克、后摄 AF、IRIS H.264 + AAC 录像 |
| GPS / GNSS | 本机 APQ 无 GNSS 固件/DT/权限，无法通过驱动修复 |
| 45W PPS | 需要 2× SMB1396 泵；尚未移植 |

## 安全边界（最高原则）

- 只写 `boot_a`；**不要**写 `boot_b`、`dtbo`、`vbmeta`、`xbl/abl/tz`、`modem` 等分区；不要重新上锁 bootloader。
- 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数必须逐项对照本机原厂 DTBO / 官方固件 / 实测证据；不得从其它 SM8250 机型猜参数。
- 不确定的硬件参数保持原厂状态或不启用驱动。详见 [docs/safety.md](docs/safety.md)。
- 文档不写真实用户名、密码、登录凭据、IP、MAC、序列号；用 `<user>`、`<IP>` 等占位符。
- 原厂专有固件、完整镜像、dump、私钥不提交 Git。
- 本项目的 Git 提交/新增或修改 patch 的作者统一为 **River Zhou**；上游原样 patch 保留原作者。详见 [AGENTS.md](AGENTS.md)。

## 仓库内容

- `kernel/`：Y700 DTS、正式配置 `config/y700-rb3.config`、initramfs 源码。
- `patches/`：上游 ShioUmiusi 原始 patch 与 Y700 patch 历史；正式补丁为 `0091`；完整说明见 [patches/README.md](patches/README.md)。
- `rootfs/`：用户态配置、传感器/相机源码与服务、GDM monitors.xml 等。
- `scripts/`：initramfs、boot image、打包与辅助脚本；正式构建入口是 [scripts/build_boot.sh](scripts/build_boot.sh)。
- `docs/`：完整操作手册、经验总结、安全、状态与各子系统记录。
- `artifacts/`、`work/`、`downloads/`：本机镜像/日志/资料，已忽略，不提交。

## 文档导航

- **从 0 到完整系统构建操作手册**：[docs/build-from-zero.md](docs/build-from-zero.md)
- **移植与休眠修复经验总结（重点）**：[docs/porting-lessons.md](docs/porting-lessons.md)
- **全量 patch / config 审计**：[docs/patch-config-audit.md](docs/patch-config-audit.md)
- **硬件安全红线**：[docs/safety.md](docs/safety.md)
- **完整时间线与实验记录**：[docs/status.md](docs/status.md)
- **历史经验与踩坑**：[docs/lessons-learned.md](docs/lessons-learned.md)
- 子系统细节：[docs/sensors-video.md](docs/sensors-video.md)、[docs/camera-bringup.md](docs/camera-bringup.md)、[docs/charging.md](docs/charging.md)、[docs/audio-design-goals.md](docs/audio-design-goals.md)
- 补丁与作者审计：[patches/README.md](patches/README.md)

## 快速构建与刷机

```bash
# 在 WSL 内，使用正式配置；需要 Linux 7.3.11 源码树在 /home/<user>/y700/linux
export Y700_ROOT=/home/<user>/y700
export KERNEL_DIR=$Y700_ROOT/linux
export FW_DIR=$Y700_ROOT/initramfs-fw
export OUT_DIR=$Y700_ROOT
bash /mnt/d/GitHub/Y700/scripts/build_boot.sh

# 产物：$OUT_DIR/boot-y700-7.3.11-r9.img
# 刷机只写 boot_a，回读 SHA 校验，重启后等 ≥30 秒再核对 uname -a / uptime。
# 预期 uname：Linux y700-tablet 7.3.11-y700-rb3 #1 ...
```

完整步骤、依赖、固件提取、rootfs 安装、首次启动验收与故障恢复见
[docs/build-from-zero.md](docs/build-from-zero.md)。正式配置包含
`CONFIG_LOCALVERSION="-y700-rb3"`；构建时必须使用 `LOCALVERSION=`，避免 uname 追加 `+`。
`scripts/build_boot.sh` 已内置 stock 充电 cmdline 参数
`qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`。

## 发布与回退

- 当前正式版：`y700-7.3.11-r9`（YRB3）；新基线：`y700-7.3.11-recovery-baseline3`。
- 安全回退基线：`y700-7.3.10-s2idle-baseline`（kernel #164，`artifacts/boot/boot-y700-7.3.10-s2idleb1.img`）。
- 更早回退：`y700-7.3.10-r3` / camera14（kernel #58）、camera13、va6；r4 已撤回（禁用 LAB/IBB 导致花屏），不要使用。
- 旧内部版本号（如 “r7 = #71”）只属于 YRB3 之前的历史实验，不能与正式 `y700-7.3.11-r9` 混淆；细节以 [docs/status.md](docs/status.md) 与 [patches/README.md](patches/README.md) 为准。
- 历史：r1（早期稳定版）、r2（clean rebuild / 传感器 / 视频）、r3/camera14（相机）、r5（s2idle 电源轨修复）、r6（文档审计）、r7（YRB1 recovery baseline）、r8（YRB2 audit-hardened recovery baseline）、r9（YRB3 7.3.11 rebase）。

许可证：[GPL-2.0](LICENSE)。
