# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.11-y700 / Ubuntu 26.04.1 ARM64 移植

> **当前正式版：`y700-7.3.11-r11`（Y700 Final r11）**
>
> - 正式内核：`7.3.11-y700-r11 #1`（`CONFIG_LOCALVERSION="-y700-r11"`）
> - 版本 tag：`y700-7.3.11-r11`
> - WSL 源码：`y700-7.3.11-r11`，commit `729af9bf0bc4`（r10 `f1ddfab94352` + 0094 PM8150B AICL 热插重启）
> - Boot：`artifacts/boot/boot-y700-7.3.11-r11.img`（32,702,464 B），SHA256 `a069eb7e7fe57e105a16faa0486c25ff99f57b88c3cfa8b4cc60732807751daa`
> - Image gz SHA256：`c2f7a8ce14a62d251a04d6aeb08b2581b858f4e35f446064077da2aa63e1fecc`
> - 正式配置：`kernel/config/y700-r11.config`（唯一正式配置，无调试诊断）
> - 新增补丁：`patches/0094-power-supply-pm8150b-restart-AICL-after-PD-contract-updates.patch`
> - 无调试信息：`CONFIG_DEBUG_INFO_NONE=y`、`# CONFIG_DEBUG_INFO is not set`、`# CONFIG_DEBUG_FS is not set`；优化为 `CC_OPTIMIZE_FOR_PERFORMANCE` + ThinLTO（非 O3/PGO/BOLT）
>
> **A 型已由 0055 双 DSI 命令广播修复；r10 起移除 YRB3 recovery；r11 新增 0094：标准 PD 充电器热插后重新启动 PM8150B AICL，15 次连续插拔验证通过。** r9+0055 的 80 轮 manual80 结果：`NORMAL_RUN` timeout=0、WDT=0、A-type recovery=0、WARNING/Call trace/BUG/DRM_ERROR/PLL=0。详见 [docs/status.md](docs/status.md)、[docs/charging.md](docs/charging.md) 与 [docs/porting-lessons.md](docs/porting-lessons.md)。

![Kernel](https://img.shields.io/badge/kernel-7.3.11--y700--r11-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-26.04.1%20ARM64-E95420)
![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)

## English summary

A mainline Linux port for the **Lenovo Legion Y700 Gen1 (TB-9707F, Snapdragon 870 /
SM8250-AC)**: Linux **7.3.11-y700-r11**, minimal initramfs, and Ubuntu 26.04.1 ARM64
with standard GDM / GNOME 50.1 Wayland. The final release is **r11**
(`y700-7.3.11-r11`). B-type s2idle stripes are fixed by the h2/0090 modeset-lock
change. A-type is fixed by the 0055 dual-DSI command-broadcast change; the YRB3
display-only recovery has been removed. r11 adds 0094, restarting PM8150B AICL
after PD contract updates and USB-C replug events; 15 consecutive replugs passed.

## 当前功能状态

| 子系统 | 状态 |
|---|---|
| 内核 / 启动 | Linux **7.3.11-y700-r11 #1**；ABL-DTB boot；正式 r11 镜像已刷入 boot_a；无 A-DIAG/debugfs 诊断 |
| 显示 / 触控 | 8.8" 1600×2560 120 Hz IPS、NT36523；GNOME Wayland；DP 4K60（4-lane HBR2）已实机确认；2026-12-29 诊断见下 |
| 休眠 / 唤醒 | B 型条纹由 0090/h2 修复（100+50 轮对照）；A 型由 0055 双 DSI 命令广播修复（r9+0055 manual80 80 轮 0 timeout/WDT/recovery）；r10/r11 已移除 YRB3 recovery |
| 音频 | QDSP6 ADSP、WCD9385 SoundWire、2× CS35L45；扬声器/麦克风/耳机；PipeWire 播放/采集正常 |
| 网络 / 蓝牙 | QCA6390 WiFi + BT；BLE 键盘/鼠标、A2DP 已验证；K380 经典 3.0 重新配对后已持久绑定并生成输入设备（实际按键待实测） |
| 电源 / 充电 | PM8150B stock 策略、JEITA、BC1.2、终止/自动回充；PD 9V/3A 与外接显示器 12V/2.25A 均已实测；0094 热插 AICL 修复已纳入 r11，连续 15 次插拔通过；45W PPS 未移植 |
| 桌面 | Ubuntu 26.04.1 + 标准 GDM / GNOME 50.1 Wayland（EGL/GL on Turnip）；GTK4 应用 `GSK_RENDERER=vulkan`；Chrome、IBus 中文输入；GDM 手动登录；含“Y700 自动息屏”拨片应用、电脑模式方向记忆 |
| 传感器 / 方向 | SLPI Sensor Core（重力/陀螺/光线/距离/罗盘）；iio-sensor-proxy + 原生自动旋转；`tb9707f-als.service` 当前 disabled/inactive |
| 视频硬解 | H.264 / HEVC / VP9 8/10-bit，qcom-iris + VA-API/V4L2；Chrome 2160p60 经用户代理已验证 |
| 相机 | 前 S5K4H7（GRBG）、后 OV13B10（BGGR），mainline CAMSS/CAMCC/CCI；GTK4 “Y700 相机”应用：预览、全幅拍照、GPU 去马赛克、后摄 AF、IRIS H.264 + AAC 录像 |
| GPS / GNSS | 本机 APQ 无 GNSS 固件/DT/权限，无法通过驱动修复 |
| 45W PPS | 需要 2× SMB1396 泵；尚未移植 |

**2026-12-29 实机诊断**：屏幕约 30 秒变暗来自当前 GNOME 电源模式 `power-saver`，
约 180 秒完整息屏来自 `y700-screen-toggle.service`（`IDLE_TIMEOUT=180`），不是背光
硬件故障；外接显示器以 PD 12 V/2.25 A 实充（72%→79%）；K380 是经典蓝牙 3.0，
首次 `Paired: yes / Bonded: no` 被 BlueZ 的 `ClassicBondedOnly` 拒绝，重新配对后
`Bonded: yes`、`store_hint=1` 且已生成输入设备（实际按键待实测），不是协议不兼容。
前述诊断未改显示/充电配置，详见 [docs/status.md](docs/status.md) 与
[docs/sensors-video.md](docs/sensors-video.md)。

**新增桌面应用“Y700 自动息屏”**：在应用列表里打开即可用拨片开启/关闭 180 秒无操作
自动息屏；关闭时守护服务仍运行，短按电源键亮/熄屏保留。该拨片不改变 GNOME
`power-saver` 的 30 秒自动变暗。源码、安装和权限说明见
[rootfs/screen-off/README.md](rootfs/screen-off/README.md)。当前用户已通过该应用将
自动息屏关闭（`IDLE_TIMEOUT=0`，保存的超时为 180 秒）。

**2026-12-29 充电热插修复（0094，已纳入 r11）**：复现确认 PD 9 V/3 A 合约、编程 ICL 3 A 与充电使能
均正确，但热插后 PM8150B `ICL_STATUS=0x00 / AICL_STATUS=0x12`，输入电流为 0、电池
放电。0094 按 vendor 语义在 `usbin-plugin`/PD 合约更新后写 `AICL_CMD.RESTART_AICL`，
不改电压/电流/PDO；连续拔插 15 次全部恢复充电，r11 正式 boot 上标准充电器实测
Charging +2.906 A、AICL/ICL 3 A。详见
[docs/charging.md](docs/charging.md) §13。

**屏幕键盘与方向**：GNOME 50.1 本身有“触屏显示、实体键盘/鼠标连接时隐藏”的内建逻辑；
之前是 `screen-keyboard-enabled=true` 强制始终显示，已改为 false，无需额外服务。
电脑模式手工方向由 `y700-desktop-orientation.service` 持久化到用户配置，平板模式仍走
GNOME 原生重力自动旋转；实测重启服务可恢复保存的方向。

## 安全边界（最高原则）

- 只写 `boot_a`；**不要**写 `boot_b`、`dtbo`、`vbmeta`、`xbl/abl/tz`、`modem` 等分区；不要重新上锁 bootloader。
- 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数必须逐项对照本机原厂 DTBO / 官方固件 / 实测证据；不得从其它 SM8250 机型猜参数。
- 不确定的硬件参数保持原厂状态或不启用驱动。详见 [docs/safety.md](docs/safety.md)。
- 文档不写真实用户名、密码、登录凭据、IP、MAC、序列号；用 `<user>`、`<IP>` 等占位符。
- 原厂专有固件、完整镜像、dump、私钥不提交 Git。
- 本项目的 Git 提交/新增或修改 patch 的作者统一为 **River Zhou**；上游原样 patch 保留原作者。详见 [AGENTS.md](AGENTS.md)。

## 仓库内容

- `kernel/`：Y700 DTS、正式配置 `config/y700-r11.config`、initramfs 源码。
- `patches/`：上游 ShioUmiusi 原始 patch 与 Y700 patch 历史；r11 新增 `0094`；完整说明见 [patches/README.md](patches/README.md)。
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

# 产物：$OUT_DIR/boot-y700-7.3.11-r11.img
# 刷机只写 boot_a，回读 SHA 校验，重启后等 ≥30 秒再核对 uname -a / uptime。
# 预期 uname：Linux y700-tablet 7.3.11-y700-r11 #1 ...
```

完整步骤、依赖、固件提取、rootfs 安装、首次启动验收与故障恢复见
[docs/build-from-zero.md](docs/build-from-zero.md)。正式配置包含
`CONFIG_LOCALVERSION="-y700-r11"`；构建时必须使用 `LOCALVERSION=`，避免 uname 追加 `+`。
`scripts/build_boot.sh` 已内置 stock 充电 cmdline 参数
`qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`。

## 发布与回退

- 当前正式版：`y700-7.3.11-r11`（Y700 Final r11）；历史版本：`y700-7.3.11-r10`、`y700-7.3.11-r9`。
- 安全回退基线：`y700-7.3.10-s2idle-baseline`（kernel #164，`artifacts/boot/boot-y700-7.3.10-s2idleb1.img`）。
- 更早回退：`y700-7.3.10-r3` / camera14（kernel #58）、camera13、va6；r4 已撤回（禁用 LAB/IBB 导致花屏），不要使用。
- 旧内部版本号（如 “r7 = #71”）只属于 YRB3 之前的历史实验，不能与正式 `y700-7.3.11-r9` 混淆；细节以 [docs/status.md](docs/status.md) 与 [patches/README.md](patches/README.md) 为准。
- 历史：r1（早期稳定版）、r2（clean rebuild / 传感器 / 视频）、r3/camera14（相机）、r5（s2idle 电源轨修复）、r6（文档审计）、r7（YRB1 recovery baseline）、r8（YRB2 audit-hardened recovery baseline）、r9（YRB3 7.3.11 rebase）、r10（0055 dual-DSI + 移除 recovery）。

许可证：[GPL-2.0](LICENSE)。
