# Lenovo Legion Y700 Gen1 (TB-9707F) — Linux 7.3.10 / Ubuntu 26.04.1 ARM64 移植

> **最高原则：硬件安全。** 任何电压、电流、时钟、GPIO 电平、时序、PDO 参数必须逐项以
> **本机**原厂 DTBO / 官方固件 / 实测证据核对；不得从其它机型（包括同为 SM8250 的 K40S）
> 猜测或试错。没有核对清楚的电源/充电参数，宁可不启用驱动，保留 bootloader 设定。
> 详见 [docs/safety.md](docs/safety.md)。

本仓库记录把 **联想拯救者 Y700 一代（TB-9707F，SM8250-AC / 骁龙 870）** 刷上主线
Linux **7.3.10** 并安装 **Ubuntu 26.04.1 LTS ARM64** 的过程、参考资料、内核补丁、
设备树、配置、initramfs、打包脚本和调试记录。

## 当前状态（2026-12-22，已启动并安装 Ubuntu 26.04.1）

| 项目 | 状态 |
|---|---|
| Bootloader 解锁 | ✅ 已完成（`fastboot getvar unlocked` → `yes`；Android 属性 `ro.boot.verifiedbootstate=orange`） |
| 设备系统（原始） | ZUI 15.0.418 / Android 13 / 内核 4.19.157；`boot` header v2；A/B，当前 slot a |
| 主参考项目 | 已 clone：Nioctris、ShioUmiusi（mainline + Ubuntu）、QingTin、lwz114 等 |
| 7.3.10 内核 | ✅ 已启动（Clang 23.1.8；`Linux y700-ubuntu 7.3.10 #13`，2026-12-22 16:28:44；提交 `de113e0fb`） |
| 内核源码/配置 | ShioUmiusi 的 48 补丁中应用 46 个（跳过 0019 充电；0027 已上游）+ 本轮 ABL/告警清理；**当前有效配置 `kernel/config/y700-abl-lean.config`**（构建目录仍为 `build-oldcfg`；补丁 `patches/y700-abl-lean-cleanup.patch`） |
| DTS / ABL 内存 | `sm8250-lenovo-tb9707f.dts/.dtsi` **已删除所有 `/memory` 硬编码**；主线 DTB（`DTC_FLAGS=-@`）放 boot.img 的 DTB 段，`dtbo_a` 为本机 board-id 的 434 B 占位 overlay；ABL 填 `/memory`、`/chosen/bootargs`、initrd 和 kaslr-seed。实机 `MemTotal 11813740 kB`，`Kernel code a0200000-a230ffff` |
| 启动 | ✅ 极简静态 init（无 BusyBox/gadget）→ switch_root → Ubuntu systemd；`card0-DSI-1` connected 1600x2560，`msmdrmfb` |
| 启动速度 / 告警 | ✅ `systemd-analyze` 1.321s kernel + 3.069s userspace = **4.391s**（graphical.target userspace 2.526s，GNOME Shell 约 7.2s）；`dmesg --level=err,warn` **0 行**，kernel journal warning 0 行（journal err 仅一条用户态 GDM GLib 非致命告警）；initramfs 392,337 B / 16 条目；`CONFIG_LOGO` 已关闭（无企鹅） |
| Ubuntu 26.04.1 安装 | ✅ **已安装并持久化**：`/dev/sda18` ext4，已在线 resize 到 224G；systemd `running`、0 failed |
| 桌面 | ✅ **GNOME + Wayland + Vulkan**：ubuntu-desktop-minimal；GDM 自动登录普通用户 `y700`（密码 `y700`，sudo/video/render/input）；`loginctl` Type=wayland；Vulkan `Turnip Adreno (TM) 650`（Mesa 26.2.4）。已关闭 GNOME 自动黑屏/锁屏/自动 suspend，电源键/挂起键由 logind ignore（长按仍关机） |
| 访问 | ✅ **生产启动不再创建 RNDIS/ACM gadget**；USB-C 默认 host，hub 下键鼠/有线网卡正常。systemd-networkd 管理 `enx0826ae3a0ccf`，DHCP 固定 **192.168.3.109**；SSH `root@192.168.3.109`（key `artifacts/rootfs/y700-root-ed25519`）。`artifacts/boot/boot-y700-abl-mem.img` 保留 RNDIS/ACM 调试 initramfs 作为 PC USB 救援镜像（`169.254.42.1` / COM8） |
| GPU 固件 | ✅ initramfs 仅带 4 个必需固件：`a650_sqe.fw`、`a650_gmu.bin`、`qcom/sm8250/a650_zap.mbn`（缺失会 GPU 初始化失败）、`novatek/nt36523.bin`；GMU v2.1.8、GPU devfreq 正常 |
| A/B slot 成功标记 | ✅ qbootctl 已装 + `tb9707f-boot-successful.service` 已启用；slot a `Successful: 1`，重启已实测不会耗尽 retry |
| 充电驱动 | **故意禁用**（最终 `y700-abl-lean.config` 中 `CONFIG_CHARGER_QCOM_PM8150B` / `CONFIG_CHARGER_QCOM_SMB2` 均未设置；此前旧 config 实际是 `=m` 但模块未安装/未加载，本轮已修正并重建 #13），仅靠 bootloader 留下的 PMIC 安全设置 |

> 实机验证：重启后 SSH 重新连入，`uptime` 0 分钟、`systemd is-system-running = running`、
> 根文件系统 224G、`qbootctl` 显示 slot _a Successful:1。详细实验/失败记录见
> [docs/status.md](docs/status.md)，本轮 ABL DTB / dmesg / initramfs / 启动优化见
> [docs/boot-optimization.md](docs/boot-optimization.md)。尚未完成：音频/视频/摄像头/WiFi/
> BT/传感器/USB-C DP（相关节点本轮暂时 disabled）；真实 suspend/resume 未验证。

## 设备事实（已从参考工程与实机核对）

- SoC：Qualcomm SM8250-AC（Snapdragon 870），`qcom,msm-id = <0x164 0x20001>`；
  Adreno 650；**12 GB RAM（本机实测 `MemTotal` ≈ 11.8 GB / 11.53 GiB）**；256 GB UFS
  （userdata `/dev/sda18`，约 244 GB；`resize2fs` 后 ext4 可用 224G）。
- 显示：8.8" 1600×2560 120 Hz IPS；**Novatek NT36523 TDDI**，双 DSI（每条 3-lane C-PHY，
  bonded），复位 TLMM GPIO75；背光 **KTZ8866**（i2c5 @0x11，使能 GPIO62）。
- 触控/手写笔：NT36523 的 SPI 侧（spi14，IRQ GPIO39），固件 `novatek_ts_fw.bin`。
- 音频：2× **CS35L45**（i2c4 @0x30/0x31）+ **WCD9385**（SoundWire），外放/耳机/双麦。
- 连接：QCA6390 Wi-Fi（ath11k，PCIe0）+ BT（uart6，hci_qca）；DWC3 USB-C（a600000），
  QMP combo PHY，NB7VPQ904M 红驱动（i2c4 @0x19），PM8150B Type-C/PD。
- 电源：PM8150 / PM8150B / PM8150L；电量计 i2c15 @0x55；振动 2× AW8697；
  电池 6550 mAh。
- 按键：电源/音量下在 PM8150 PON，音量上 PM8150 GPIO6，游戏模式拨键 TLMM GPIO24。
- 原厂充电数据（参考 Nioctris 从本机 DTBO 提取）：FV 4.48 V、FCC 最高 10 A、JEITA、
  step charging；**bootloader 留给 Linux 的实际设置是 FCC 2.0 A / FV 4.35 V / ICL 1.5 A
  + 硬件 JEITA**。主线绝不能直接写 10 A/4.48 V。

## 参考资料（已 clone 到 `D:\GitHub`）

| 目录 | 来源 | 说明 |
|---|---|---|
| `y700-ref-nioctris-mainline` | https://github.com/Nioctris/legion-y700-g1-linux | **最完整的 Y700 Gen1 主线移植**（pmOS sm8250 7.2 + U-Boot + extlinux）；硬件/安全/充电/音频/休眠/逆向文档齐全；充电/电压安全经验极有价值 |
| `y700-ref-shio-mainline` | https://github.com/ShioUmiusi/TB-9707F_Mainline | **直接基于 torvalds v7.3 的 48 个补丁**、板级 DTS 和 config；我们 7.3.10 的主要代码来源 |
| `y700-ref-shio-ubuntu` | https://github.com/ShioUmiusi/TB-9707F_Ubuntu | Ubuntu 26.04 ARM64 用户态平台文件（UCM、systemd、sensors、hexagonrpcd 等） |
| `y700-ref-qingtin-arch-steamos` | https://github.com/QingTin-YL/y700-arch-steamos | 另一个 Y700 Gen1 的 Ubuntu/Arch 移植参考（DTS 略有差异） |
| `y700-ref-shio-armada` | https://github.com/ShioUmiusi/TB-9707F_Armada | Armada 实验性参考 |
| `y700-ref-lwz-kernel` | https://github.com/lwz114/kernel_lenovo_tb9707f | 4.19 移植（基于 Lenovo **TB-Q706F** 官方开源 4.19 源码） |
| `K40S` | 用户旧工程（小米 K40S / munch，SM8250-AC） | 方法论、构建环境、Ubuntu rootfs、initramfs、打包与调试经验（**不能照搬硬件参数**） |
| `linux-7.3` | 本地主线 v7.3.10 源码（上游 `ea5adf2e9e93`） | 我们的构建基线 |
| `nura-sm8250-linux-community-ref` | Nura SM8250 社区内核 | SM8250 主线参考 |

外部资料：
- Nura wiki（原 postmarketOS wiki）Y700 页面：https://wiki.nura.eco/wiki/Lenovo_Legion_Y700
- 邮件列表（Jiekai He，Y700 Gen1 显示 bring-up，2026-11）：`drm/msm/dsi: LANE_CFG1 hardcoded to 0x84 on a 3-lane C-PHY panel (7nm PHY, SM8250)`
- 显示补丁线程：lore.kernel.org `drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI`
- 原厂固件镜像：https://mirrors.lolinet.com/firmware/lenowow/2022/Legion_Y700/TB-9707F/
- Linux firmware：`a650_sqe.fw` / `a650_gmu.bin`、QCA6390 ath11k 固件

### 联想是否发布了 TB-9707F 内核源码？

公开渠道**未找到**联想为 TB-9707F 发布的官方内核源码；社区移植使用的是：
1) 联想官方 **TB-Q706F**（小新 Pad Pro 12.6，同为 SM8250）的 4.19 GPL 源码
   （`ungeskriptet/android_kernel_lenovo_sm8250`，lwz114 的 4.19 移植以此为底）；
2) 直接基于上游 mainline（ShioUmiusi / Nioctris）。
联想 Open Source Portal 的页面在本机被 403 拦截，因此没有拿到门户的最终确认；
在找到官方发布之前，按“无 TB-9707F 官方源码”处理。详见 [docs/research-12gb.md](docs/research-12gb.md)。

## 仓库结构

| 路径 | 内容 |
|---|---|
| `README.md` / `AGENTS.md` | 工程总览 / 给后续 agent 的操作约束和状态 |
| `docs/research-12gb.md` | 12GB 相关网上资料、参考工程、源码核实 |
| `docs/ubuntu-install.md` | Ubuntu 26.04.1 安装、rootfs 写入、SSH/qbootctl 与恢复方法 |
| `docs/safety.md` | **硬件安全最高原则**、禁止操作、充电限制 |
| `docs/status.md` | 当前进度、实验记录、失败原因、下一步 |
| `kernel/dts/` | `sm8250-lenovo-tb9707f.dts/.dtsi`（来自 ShioUmiusi，GPL-2.0） |
| `kernel/config/y700.config` | 基于 ShioUmiusi 的配置片段，**已关闭充电驱动** |
| `kernel/initramfs/y700-init` | 调试/启动 initramfs 的 init（RNDIS+ACM、firmware、自动挂 rootfs） |
| `scripts/pack_boot.py` | 用原厂 boot.img 作骨架打包 v2 boot（替换 Image/initramfs，保留 vendor DTB） |
| `patches/` | 相对 v7.3.10 的 Y700 补丁导出（来源 ShioUmiusi，保留原作者） |
| `work/` `downloads/` `artifacts/` | 本地日志、下载、镜像（gitignore，不入库） |

## 构建（WSL1，clang 23）

构建在 **WSL1 Ubuntu-26.04** 的 ext4 文件系统里做（不能在 NTFS 上直接编译，大小写冲突）：

```bash
# WSL1 内：源码 /home/river/y700/linux，分支 y700-7.3.10
# 需要 /home/river/y700/initramfs-fw/{qcom,novatek} 下四个固件
bash /mnt/d/GitHub/Y700/scripts/build_boot.sh
```

等价的手动步骤（注意 DTB 必须带 `-@` symbols；Image 必须先过 `wrap_image.py`）：

```bash
export PATH=/usr/lib/llvm-23/bin:$PATH
cd /home/river/y700/linux
cp /mnt/d/GitHub/Y700/kernel/config/y700-abl-lean.config build-oldcfg/.config
make ARCH=arm64 LLVM=1 O=build-oldcfg olddefconfig
make ARCH=arm64 LLVM=1 O=build-oldcfg DTC_FLAGS=-@ -j16 qcom/sm8250-lenovo-tb9707f.dtb
make ARCH=arm64 LLVM=1 O=build-oldcfg LOCALVERSION= -j16 Image
python3 /mnt/d/GitHub/Y700/scripts/wrap_image.py build-oldcfg/arch/arm64/boot/Image Image.wrapped
gzip -9 -n -c Image.wrapped > Image.gz
python3 /mnt/d/GitHub/Y700/scripts/build_initramfs.py --fw-dir /home/river/y700/initramfs-fw --out y700-initramfs-min.cpio.gz
python3 /mnt/d/GitHub/Y700/scripts/pack_boot.py <stock_boot.img> Image.gz y700-initramfs-min.cpio.gz <mainline.dtb> boot-y700.img
```

刷写（仅在确认备份/风险后）：

```bash
fastboot flash boot_a boot-y700.img
fastboot flash dtbo_a artifacts/boot/dtbo-y700-abl.img   # 首次从内嵌 DTB 旧方案切到 ABL DTB 时必须
fastboot set_active a      # 重置 retry 计数（当前 slot a）
fastboot reboot
```

## 启动链关键点

- `boot` 分区 header **v2**，page 4096；load offset：kernel `0x8000`、ramdisk `0x1000000`、
  tags `0x100`、dtb `0x1f00000`。**没有 vendor_boot / init_boot**。
- **当前 ABL-DTB 方案**：boot.img 的 DTB 段放带 symbols 的主线 DTB；ABL 校验它并应用
  `dtbo_a`（匹配本机 `qcom,board-id = <0x2010008 0>`、target `<&soc>` 的 434 B 占位
  overlay），然后填 `/memory`、`/chosen/bootargs`、`linux,initrd-start/end` 和
  `kaslr-seed`。`setup_arch()` 直接使用 ABL 传入的 FDT；`y700_dtb.S`/内嵌 DTB 已删除。
  原 `dtbo_a` 整分区备份在 `artifacts/boot/dtbo_a-backup-before-abl.img`。
- `pack_boot.py` 只用 .361 stock boot 的 header 做骨架，DTB 段换成主线 DTB；AVB
  vbmeta/footer 丢掉（解锁设备）。Image 由 `wrap_image.py` 前置 0x180000 B，使真实
  `_text` 落在 `0xa0200000`（2 MiB 对齐）。
- 不能 `fastboot boot`（ABL 不支持）；只能刷 `boot_a`。写 `boot_a` 会把
  `slot-successful:a` 清成 no；每次启动失败会消耗 `slot-retry-count:a`，耗尽后 ABL
  自动切到 slot b（原厂 Android）。`fastboot set_active a` 可把 retry 重置为 7。
- 解锁后冷启动会出现 **Orange State 警告屏**（`PRESS POWER KEY TO CONTINUE`）：
  这是解锁警告，不是 fastboot，也不会自己走；必须**短按电源键**才继续启动。
- 进入 fastboot（关机后）：`电源键 + 音量加`（振动后松开电源键）；EDL 9008：关机后
  按住音量加再插 USB。进过 EDL（VID 05C6 PID 9008，QUSB_BULK）时 Windows 需要
  QDLoader 9008 驱动才能用 pyserial；`tools/edl` 思路见 Nioctris 仓库。

## 安全边界（务必先读 docs/safety.md）

- **绝不**写 `xbl*`、`abl*`、`tz`、`hyp`、`keymaster`、`devcfg`、`aop`、`persist`、
  `modemst*`、`fsg`、`fsc`、`devinfo`、`frp`、`ddr`、`cdt`；不碰 slot b 的原厂分区。
- 不执行 `fastboot flashing lock`；不从 Linux 用 `qbootctl -s` 切槽（会破坏 GPT type GUID）。
- **充电**：不要启用 `CONFIG_CHARGER_QCOM_PM8150B` / `CHARGER_QCOM_SMB2` 的写路径，
  不要把 4.48 V/10 A 等原厂快充参数直接写进主线。Nioctris 记录显示 pmOS fork 的
  FV 公式在 PM8150B 上会写成 ~4.93 V（危险），Shio 的驱动/补丁默认也带有写路径。
  我们初始 bring-up **全部关闭充电驱动**，让 bootloader 的 FCC 2.0 A / FV 4.35 V /
  ICL 1.5 A + 硬件 JEITA 保持；Linux 只读电量计。
- 不要从 K40S 抄任何电压/电流/时钟/GPIO 参数（同 SoC 不同板）。
- 任何破坏性操作前先确认目标分区和当前授权；改动先写文档、留回滚。

## 里程碑

1. ✅ 解锁 BL、确认设备状态。
2. ✅ 收集并 clone 社区资料、核实官方源码情况。
3. ✅ 7.3.10 + 46 补丁 + DTS + 配置构建成功（clang）。
4. ✅ **7.3.10 在实机上启动**（先以 QingTin 的旧 26 补丁 + 旧 config 基线复现；定位到
   新 config 的某个早期 =y 选项导致 hang；改用旧 config + 显示/触摸/typec 选项 =y）。
5. ✅ initramfs 调试 shell（RNDIS+ACM）可用。
6. ✅ Ubuntu 26.04.1 ARM64 官方 cloud rootfs 写入 `/dev/sda18`（4G ext4 → 在线扩到 224G）。
7. ✅ 持久启动 Ubuntu、systemd running、SSH 可用、qbootctl 标记 slot successful、重启验证。
8. ⏳ 逐项 bring-up 音频/视频/WiFi/BT/传感器/USB-C DP；定位新 config 16 个早期 initcall
   中导致 hang 的选项；按用户要求用 IDA MCP 反编官方 kernel/firmware 核对设置。

## 当前可启动产物（WSL `/home/river/y700/`，Windows `artifacts/boot/`）

- **`boot-y700-7.3.10-abl-lean.img` — 当前 boot_a 上的最终启动镜像**（16,220,160 B，
  SHA-256 `57a88586d302fec72a57236c17b271245a4b6f4f2e9feef7497efcb355cee7d3`）：
  7.3.10 #13 + 46 补丁 + ABL 填内存的主线 DTB + 极简 initramfs（392,337 B，仅 4 个
  固件）+ `CONFIG_LOGO=n` + dmesg 清零/启动优化。需配合 `dtbo_a` 的
  `artifacts/boot/dtbo-y700-abl.img`（434 B）使用。
- `boot-y700-abl-mem.img` — 带 RNDIS/ACM 调试 initramfs 的救援镜像（PC USB 直连时
  提供 `169.254.42.1` + COM8）；`dtbo_a-backup-before-abl.img` 是切 ABL 方案前的原厂
  `dtbo_a` 整分区备份。
- `y700-ubuntu.img.gz` / `y700-ubuntu.img`（`artifacts/rootfs/`）— 4G ext4 rootfs 镜像
  （已写入 sda18，之后在线 resize 到 224G；后来安装了 GNOME 桌面，sda18 上为最新状态）。
- `Image-7.3.10-abl-lean.gz`、`y700-initramfs-min.cpio.gz`、`mainline-y700-abl.dtb`；
  源码在 `/home/river/y700/linux/build-oldcfg`（配置 `.config`）。
- `downloads/linuxfw/a650_{sqe.fw,gmu.bin}` — 从 kernel.org linux-firmware 取的新 GPU 固件。
- 详细命令/实验见 [docs/status.md](docs/status.md)、
  [docs/boot-optimization.md](docs/boot-optimization.md) 与 [docs/ubuntu-install.md](docs/ubuntu-install.md)。
