# Y700 (TB-9707F) 工程协作指南 — 给后续 agent

本文件是 `D:\GitHub\Y700` 的操作入口。**先读 README.md、docs/safety.md、docs/status.md，以及经验集中版 docs/lessons-learned.md。**
时间基准：2026-12-22（Asia/Shanghai）。

## 0. 最高原则（用户明确要求，优先于一切进度）

> **绝对不能把硬件搞坏。** 电压、电流、时钟、GPIO 有效电平、时序、PDO、VBUS/充电参数
> 必须逐项与**本机**原厂 DTBO / 官方固件 / 实测证据核对后才能写入；不能从 K40S 或
> 其它 SM8250 机型猜参数；不确定就保持原厂状态或不启用驱动。

具体红线见 `docs/safety.md`。违反红线的“快一点出结果”一律不做。

## 1. 当前状态（2026-12-22 20:10；每次行动前以 docs/status.md 为准）

- 设备：Lenovo Legion Y700 Gen1，**TB-9707F**，SM8250-AC（Snapdragon 870），**12GB RAM**，
  256 GB UFS。本机 `MemTotal` ≈ 11.8 GB（11.53 GiB）。
- Bootloader 已解锁：`fastboot getvar unlocked → yes`；**不要再上锁**。
- **Ubuntu 26.04.1 ARM64 已安装并持久运行**：`/dev/sda18` ext4 rw（初始 4G，已
  `resize2fs` 到 224G）；systemd `running`，0 failed；`/etc/os-release` = 26.04.1 LTS；
  重启后 SSH 重新连入已验证（`uptime -p` 0 minutes）。
- **最新 boot_a（2026-12-23 07:00）= `artifacts/boot/boot-y700-7.3.10-subsystems23.img`**
  （26,120,192 B，SHA-256 `5cad7b6f88b4416265bacd14cf68977f514b1abdc6c00ac36317512c9be7286f`）：
  kernel 7.3.10 **#37**（06:58:40），在 #23 基础上加入充电修复 + BC1.2 三档 ICL + HC ICL mode + ITERM/auto-recharge + UCLAMP + 动态 ITERM/EXFG 维护步进 + ThinLTO/INIT_STACK_NONE/SQUASHFS_XZ；cmdline 带
  `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`，DTS sink PDO
  为 stock 5V/3A+9V/3A+12V/2.25A。上一版：`subsystems17`（#30，21:00）、`subsystems15`
  （#28，5V-only 只读阶段）、`subsystems16`（#29，阶段 2b）、`subsystems13`（#24）；
  `subsystems18`（#31）为 BC1.2 补丁前版本，`subsystems19`（#32）为 HC mode 补丁前版本，
  `subsystems20`（#33）为 ITERM/UCLAMP 补丁前版本，`subsystems21`（#34）为动态 ITERM/EXFG 前版本，`subsystems22`（#36）为 ThinLTO 前版本。
  kernel 7.3.10 **#31**，WiFi/QCA6390、BT/QCA、QDSP6/ADSP、WCD9385、
  双 CS35L45、USB-C DP 驱动全部 built-in；config 为当前
  `kernel/config/y700-abl-lean.config`（含 `CONFIG_PHY_QCOM_QMP_PCIE=y`、`GPIO_SHARED_PROXY=y`），
  工作构建目录 **`/home/river/y700/linux/build-next`**；initramfs 8,387,399 B 已含
  ADSP、BT、WiFi 与 regulatory.db（CS35L45 固件在 rootfs，不在 initramfs）。新增
  `CONFIG_UHID=y`、`CONFIG_INPUT_UINPUT=y`（BLE HID 键盘鼠标必需）；DTS 还按 vendor
  加了 vamacro `vdd-micb-supply`/`dmic-sample-rate=600000` 和 CS35L45
  `IRQ_TYPE_LEVEL_LOW`，去掉三条告警。新增
  patches `0049`（CS35L45 firmware-uid/boot remap/SYNC/no-hibernate）与 `0050`
  （DTS 开启 WiFi/audio/DP，`mdss_dp_out data-lanes=<0 1 2 3>` + HBR3 link-frequencies）。
  实机：WiFi 已连 `ttslow5G` 并上网、蓝牙键盘/鼠标已连接并用户实测可用、扬声器
  立体声+麦克风回环、PipeWire 48k 播放/采集、USB3 5Gbps 链路正常；**DP 外接显示器
  4K60 已由用户确认正常（4 lanes HBR2，533.28MHz，bpp 30）**。4-lane DP 与 USB3
  不能同时（同一端口全部高速 lane 给 DP）；USB3 5Gbps 是不接 DP 时验证的。
  **无 USB hub 的 4-lane 冷启动已恢复**（Page flip failed=0，用户确认进 GNOME）。
  当前 rootfs 已安装 Shio UCM/ids/jack/audio 服务，
  `rootfs/tb9707f-jack` 与 `rootfs/51-y700-format.conf` 是本仓库修正版；NetworkManager
  已启用且**同时管理 WiFi 与有线**（`/etc/NetworkManager/conf.d/10-globally-managed-devices.conf`
  覆盖 Ubuntu server 默认的 unmanaged 规则；`y700-ethernet` 静态 profile 192.168.3.109/24；
  networkd 的 `20-ethernet.network` 已 disable）。GNOME 有线设置已可见，重启自动连接。
  默认 PipeWire sink 曾经被 mute 成 0.00；已取消静音并设 1.00，用户确认音量正常。
- 上一版 / 回滚镜像：`artifacts/boot/boot-y700-7.3.10-abl-lean.img`（16,220,160 B，
  SHA-256 `f79b9ae1038aa251537f59876af1d7591c92965b34e011780bf801c6518043f8`）：
  mainline 7.3.10（Clang 23.1.8，`#14`，16:51:31）+ Shio 48 补丁中的 46 个 +
  **ABL-DTB 模式**（boot.img DTB 段放带 symbols 的主线 DTB；`dtbo_a` 为 434 B
  占位 overlay，原厂 `dtbo_a` 整分区备份 `artifacts/boot/dtbo_a-backup-before-abl.img`）+
  `kernel/config/y700-abl-lean.config`（含 `POWER_RESET_QCOM_PON=y`、`RTC_DRV_PM8XXX=y`、
  `INPUT_PM8941_PWRKEY=y`）+ 极简 initramfs（392,337 B / 16 条目，仅静态 init + 4 个固件）+
  `CONFIG_LOGO=n` + dmesg/启动优化。rootfs `/lib/firmware` 同时有四个 resume 所需固件。
  - 工作构建目录是 **`/home/river/y700/linux/build-oldcfg`**（不要误用 `build/`）。
  - 内核源码 WSL 分支 `y700-7.3.10` 当前提交 `de113e0fb`，补丁
    `patches/y700-abl-lean-cleanup.patch`；构建脚本 `scripts/build_boot.sh`；
    逐项 patch 审计/状态见 `patches/README.md`（46 Shio + 我们的提交；0019 安全跳过、
    0027 上游已有、0004 内嵌 DTB 部分被 de113e0fb 取代）。
  - 当前 `dtbo_a` 与 `artifacts/boot/dtbo-y700-abl.img` 相同；**不要只回刷旧 boot
    而不恢复原 dtbo_a**（旧方案用 vendor DTB + 内嵌 DTB）。
- 显示：DRM 成功，`card0-DSI-1 connected 1600x2560`，`msmdrmfb`；
  启动时间 `systemd-analyze` 1.341s kernel + 3.144s userspace = 4.486s，
  GNOME Shell 约 7.7s 注册；`dmesg --level=err,warn` 0 行、`journalctl -b -p err` 为空。
  仍余两条 KERN_INFO `sync_state pending due to 3d6a000.gmu`（不是 warning）。
- **GNOME + Wayland + Vulkan 已工作**：`ubuntu-desktop-minimal` + `mesa-vulkan-drivers`
  + `vulkan-tools`；GDM 50.3，普通用户 **y700**（密码 y700；sudo/video/render/input/audio）
  GDM autologin；`loginctl` Type=wayland Active=yes；`gnome-shell --mode=ubuntu` 在跑；
  Vulkan = `Turnip Adreno (TM) 650`（Mesa 26.2.4，API 1.3.354）。root 不能 GDM autologin。
  dock 磁盘/卷图标已过滤（dash-to-dock `show-mounts=false`、ding `show-volumes=false`）。
  自动黑屏/自动 suspend 已关闭，改由 `y700-screen-toggle.service` 管理：闲置 180 秒
  （`/etc/default/y700-screen`）熄 `bl_power`，触摸/键鼠/电源键亮屏；短按电源键只切
  `bl_power` 0↔1，不 suspend/不关机，500ms 去抖。logind `HandlePowerKey/HandleSuspendKey/
  HandleHibernateKey=ignore`（长按仍 poweroff），GNOME power-button-action=`nothing`。
  **软件菜单挂起已实测**：`CanSuspend=yes`、`mem_sleep=[s2idle]`；应用菜单“休眠”启动项
  `/usr/share/applications/y700-suspend.desktop` + GNOME 电源菜单“挂起”；用户确认
  挂起后按电源键可唤醒、触摸正常；`suspend_stats success=3 fail=0`。`CanHibernate=na`
  （无 swap；真正 S4 hibernate 未配置，不声称支持）。
- **中文化**：已装 `language-pack-zh-hans`、`language-pack-gnome-zh-hans`、`fonts-noto-cjk`/
  `extra`、`ibus-libpinyin`/`ibus-gtk3`/`ibus-gtk4`；系统 `LANG=zh_CN.UTF-8`、
  `LANGUAGE=zh_CN:zh`，GNOME 进程环境/Noto CJK 已确认；IBus sources
  `[('xkb','us'),('ibus','libpinyin')]`，Super+Space 切换；主目录和 `user-dirs.dirs`
  保持英文，`user-dirs.locale=zh_CN` 防下次登录自动改成中文名。
- 访问：
  - **生产启动不再创建 RNDIS/ACM gadget**；USB-C 默认 host（`role-switch-default-mode="host"`）。
    需 USB hub（带键盘/网卡）；有线网卡 cdc_ncm 为 enx0826ae3a0ccf。
  - **有线与 WiFi 现由 NetworkManager 管理**（`10-globally-managed-devices.conf` 覆盖
    Ubuntu server 的 unmanaged 规则；`y700-ethernet` 静态 profile 固定
    **192.168.3.109/24**，网关 192.168.3.253，DNS 202.96.209.5；networkd 的
    `20-ethernet.network` 已 disable）；apt 代理
    `http://192.168.3.251:8888`。SSH `root@192.168.3.109`，key
    `artifacts/rootfs/y700-root-ed25519`；`work/remote.py --host 192.168.3.109 "<cmd>"`。
  - **PC USB 救援镜像**：`artifacts/boot/boot-y700-abl-mem.img`（旧 #8 + 调试 initramfs，
    RNDIS+ACM）直连 PC 后出现 `169.254.42.1` + COM8，SSH root@169.254.42.1；
    用于 LAN 失联时恢复。`work/flash_boot.py` 可通过 SSH 上传/写 boot_a/重启并等待。
- qbootctl + `tb9707f-boot-successful.service` 已装且 enabled，slot a Successful:1，
  **重启不会再消耗 retry**（`qbootctl` 查看）。
- **无 PC USB 慢启动根因**：旧 `systemd-networkd-wait-online` 2 分钟超时挡住 GDM
  （journal `Startup finished ... 2min 36.023s`），不是 dmesg 里 systemd reexec 的
  314s。两个 wait-online 已 mask，`systemd-user-sessions` 去掉 network/remote-fs
  排序，open-iscsi/iscsid 已 disable；新版 initramfs 无 gadget/ttyGS0 等待。
- 本轮已实机完成：WiFi/蓝牙驱动与扫描、WiFi 连接上网、音频（扬声器立体声+麦克风回环）、
  USB3 5Gbps、USB-C DP 外接显示器 4K60。尚未完成/待实测：蓝牙配对/A2DP、视频硬解/
  摄像头/传感器；原厂 `.ko`/`.418` ELF 尚未做逐函数 IDA 反编译。
- slot b 的原厂 boot 等仍未动，但 userdata 已被 Linux ext4 覆盖，Android 不再可直接启动。
- 原厂 .361 OTA / .586 QPST firehose loader 已有；.418 QPST 下载可用；历史失败镜像都在
  `artifacts/boot/`，只用于对照。

## 2. 环境与路径

- Windows 工作区：`D:\GitHub\Y700`（本仓库）。Git：`origin` 指向内网 gitlab，`github`
  指向 `https://github.com/riverzhou/kernel-Y700-g1.git`（空仓库，可能稍后推送）。
- WSL1：`wsl.exe -d Ubuntu-26.04 -u root -- bash ...`；内核源码在
  `/home/river/y700/linux`（v7.3.10，分支 `y700-7.3.10`，46 commits），构建在
  `O=build`（Clang）与 `O=build-gcc`（GCC 13）。
- WSL 构建必须用 ext4 路径（/home/river/...），不要用 /mnt/d（NTFS 大小写冲突）。
- WSL 里 git 访问 /mnt/d 的仓库需 `git config --global --add safe.directory '*'`
  （已设）。
- 常用工具：`/c/Users/River/AppData/Local/Android/Sdk/platform-tools/{adb,fastboot}.exe`；
  WSL clang 23 在 `/usr/lib/llvm-23/bin`；aarch64-linux-gnu-gcc 13.3；
  WSL Python3；Windows Python 3.14；7-Zip 在 `C:\Program Files\7-Zip`。
- 外网慢时可用代理 `http://192.168.3.251:8888`（curl `-x`）。lolinet 镜像直连有时快
  有时慢；GitHub release 下载需要代理时再加。
- 关键本地资料：
  - `docs/lessons-learned.md` — **本轮经验/踩坑集中版**（硬件安全、刷机、4K60、NM、UHID、音频、dmesg）。
  - `docs/stock-kernel-research.md` — 原厂内核、vendor `.ko` 与 Android root 内存可行性。
  - `rootfs/` — 设备端持久化文件副本（`y700-screen-toggle.service`、`/etc/default/y700-screen`、
    `/usr/share/applications/y700-suspend.desktop`）；`scripts/y700-screen-toggle.py` 是守护脚本。
  - `patches/README.md` — 48 个 Shio patch + 我们的 patch 的逐项应用状态/提交/安全说明。
  - `docs/power-suspend-chinese.md` — 电源键/RTC/自动息屏/s2idle/中文输入法配置与实测。
  - `downloads/ota361/extracted/boot.img` — ZUI 15.0.361 OTA 的 stock boot（v2，4 DTB）
  - `downloads/ota361/extracted/{dtbo,vbmeta,vbmeta_system,modem,bluetooth,dsp,vendor,odm,recovery}.img`
  - `downloads/ota361/fw-mbn/{adsp,cdsp,slpi,venus}.mbn` — pil_squash 拼接好的固件
  - `downloads/ota361/vendor_firmware/firmware/` — 触控/CS35L45/GPU 固件
  - `downloads/firehose/prog_firehose_ddr.elf`（sha1 `09363db802d1f236ce198843cb927ca8ef77dfb9`）
  - `downloads/TB-9707F_ZUI15.0.418_QPST.7z`（下载中，/ .parts 目录）
  - `work/` — 日志、watcher 输出（gitignore）
  - `artifacts/boot/boot-y700-debug.img`（gzip Image 版）与 `boot-y700-debug-raw.img`（raw Image 版）

## 3. 设备访问（关键操作经验）

- **ADB** 在 Android 启动时可用（解锁后曾需要用户重新打开 USB 调试）。序列号 `HA1KDQE6`。
- **fastboot**：`fastboot devices` 应显示 `HA1KDQE6 fastboot`。
  - 进入：先长按电源键约 15 秒强制关机；同时按住「电源键 + 音量加」；振动后松开电源键、
    音量加继续按；出现 FASTBOOT MODE。
  - **橙色警告屏**（“The boot loader is unlocked… PRESS POWER KEY TO CONTINUE”）不是
    fastboot，也不会自动走；必须**短按电源键**继续。用户曾多次把它误认为 fastboot。
  - **超时陷阱**：MSYS `timeout 20 fastboot ...` 经常不会杀掉 Windows 的 fastboot.exe，
    留下 `fastboot.exe getvar current-slot` 僵尸进程占住 USB，后续 `fastboot devices`
    都看不到设备。**用 Python `subprocess.run(..., timeout=...)`（会 kill）**，不要用
    bash 的 timeout 包 fastboot。出问题先 `Get-CimInstance Win32_Process | ? Name -match
    'fastboot'` 清理。
  - `fastboot getvar all` 输出很长，可能超时；逐项 `getvar current-slot` /
    `slot-retry-count:a` / `slot-successful:a` / `slot-unbootable:a` / `unlocked` 更快。
  - `fastboot flash boot_a <img>` 会把 `slot-successful:a` 变成 no；`fastboot set_active a`
    会把 retry 重置为 7（安全，由 ABL 执行）。**不要**用 Linux 的 `qbootctl -s`
    （0.2.2 不会换 GPT type GUID，会搞坏 A/B，需要 EDL 修复）。
  - 当前 `boot_a` 只有 96 MiB（0x6000000）；userdata 0x38DB4D3000。
- **EDL / 9008**：曾观察到 `USB\VID_05C6&PID_9008`（`QUSB_BULK_CID:0412_SN:...`），
  此时 Windows PnP 状态是 Error、没有 COM 口（没有 QDLoader 9008 驱动）。可用 Nioctris
  `y700-ref-nioctris-mainline/tools/edl/{sahara_up.py,firehose.py}` + 上面的 firehose
  loader（需要先让 9008 有 COM 口，装 Qualcomm QDLoader 驱动或走 libusb/WinUSB）。
  EDL 命令会写 flash，**只在目标分区/字节范围核对后使用**。
- **生产 initramfs 不再建 gadget**（极简 `kernel/initramfs/init.c` 只挂根/switch_root）；
  USB-C 默认 host。只有救援镜像 `boot-y700-abl-mem.img` 仍带旧的 RNDIS+ACM initramfs：
  直连 PC 时 Windows 出现 RNDIS + COM8，设备侧 172.16.42.1/24 与 169.254.42.1/16。
- 若刷坏 boot：slot b（原厂 Android）仍在；重试耗尽 ABL 会自动切 b，或 fastboot
  `set_active b`。我们从未写 slot b、vbmeta、dtbo、xbl/abl/tz 等。
- 注意：fastboot 的 `secure boot - yes` 是 SoC 的签名保险丝/引导链 secure boot，
  解锁后仍会显示；unlocked=yes 允许刷自定义 boot（已经刷过多次），不是 hang 原因。

## 4. 内核构建要点

```bash
# WSL1：自动复制 y700-abl-lean.config、构建 DTB/Image、wrap/gzip、initramfs、打包
bash /mnt/d/GitHub/Y700/scripts/build_boot.sh
```

- **ABL-DTB 模式**：主线 DTB 必须用 `DTC_FLAGS=-@` 构建并放进 boot.img 的 DTB 段；
  `y700_dtb.S`/内嵌 DTB 已删除。DTB 修改后只需重编 DTB 并用 `pack_boot.py` 重新打包。
- 检查：`strings Image | grep 'Linux version 7.3.10'`；`/proc/iomem` 的 Kernel code 应为
  `a0200000` 开头；`/proc/device-tree/memory/reg` 应为 ABL 填的三组 bank。
- GCC 对照构建：`O=build-gcc CROSS_COMPILE=aarch64-linux-gnu-`（Shio 原配工具链是 GCC）。
- 配置安全（2026-12-22 21:44 起）：`CONFIG_CHARGER_QCOM_PM8150B=y`（默认 `init_hw=0`、
  `set_float_voltage=0` 只读；只有 cmdline `qcom_pm8150b_charger.init_hw=1
  qcom_pm8150b_charger.stock_policy=1` 才启用 stock 策略写路径），
  `CONFIG_CHARGER_QCOM_SMB2` 仍未设置，`CONFIG_QCOM_SPMI_ADC5=y`（IIO 通道必需）。
  `CONFIG_BATTERY_BQ27XXX=y`（只读电量计）保留。充电参数/审计/实测见 docs/charging.md。
  **不要开 `set_float_voltage=1`**（FV 公式仍是错误的 PMI8998 尺度）。
- 当前配置为音频启用了 PAS/ADSP；CDSP、SLPI、相机、视频（venus/iris）节点仍 disabled，
  不要在没有固件/验证时重新打开。旧 config 中的 `QCOM_Q6V5_PAS` 曾未设置，已改 =y。
- 当前产物：`artifacts/boot/boot-y700-7.3.10-subsystems23.img`（26,120,192 B，sha256
  `5cad7b6f…286f`）、`Image-7.3.10-snap.gz`、`y700-initramfs-next.cpio.gz`（8,387,399 B，含
  ADSP/BT/WiFi/regulatory.db 等）；DTB 179,803 B（4-lane DP + HBR3 link-frequencies）。Image 先过
  `scripts/wrap_image.py`（前置 0x180000 B）。
- `scripts/pack_boot.py` 参数：`<stock_boot.img> <Image.gz> <initramfs.cpio.gz>
  <mainline.dtb> <out.img>`；`struct` 的 dtb_size 偏移 1648，header_size 1644。
- 原厂 boot header v2 字段：kernel_addr 0x8000，ramdisk_addr 0x1000000，tags_addr 0x100，
  dtb_addr 0x1f00000，page 4096，header_size 1660；stock kernel 是**未压缩** ARM64 Image
  （39,641,104 B，text_offset=0x80000，image_size=0x2e72000）。
  旧配置问题定位前的 gzip/raw 卡 logo 记录已过时；当前 gzip Image 已实机启动。

## 5. 已解决的调试经验（保留备查）

- **12GB memory（历史）**：旧 DTS 硬编码过 3 个 bank（0x80000000 0x39900000 /
  0xc0000000 0x140000000 / 0x200000000 0x180000000，共 11.9GiB）；**当前已删除硬编码，
  由 ABL 填 `/memory`**。不要重新加回。
  我们补的 15 个 vendor reserved-memory 节点**不是必需**（QingTin 旧 21 节点也能启动），
  但加上无害；有疑问先回退它们做单变量。
- **关键对照**：用 Shio 仓库历史 commit `ce337c0` 的**旧 26 补丁** + v7.3.0（worktree
  `/home/river/y700/qingtin-linux`）+ QingTin 12GB DTS + 旧 config → **能启动到 initramfs**
  （USB RNDIS+ACM 出现，COM8 shell，MemTotal 11821160 kB）。这证明 initramfs、USB gadget、
  打包、12GB memory 都 OK。
- **7.3.10 + 48 补丁 + 新 DTS + 旧 config** → 也能启动，simplefb 点亮面板（旧 config 下
  DRM_MSM=m 没加载）。所以 7.3.10/46 补丁/新 DTS 都没问题。
- **新 config（Shio 48 补丁那套 y700.config）→ hang 在 Legion logo，无 USB**。
  `CONFIG_EFI=n`（顺带关 ACPI）后仍 hang → 排除 EFI/ACPI。
  用 System.map 比较新 config vs 旧 config，在 simplefb initcall 之前的新增 initcall 只有
  16 个：`slimbus_init2, sdw_bus_init2, qrtr_proto_init2, apr_init4, dp_aux_bus_init4,
  media_devnode_init4, v4l2_async_init4, videodev_init4, init_dvbdev4, cec_devnode_init4,
  init_soundcore4, alsa_sound_init4, bt_init4, rfkill_init4, ecdh_init6,
  lpi_pinctrl_driver_init6`。DRM_MSM/PAS/typec/iris/snd_soc 的 initcall 都在 simplefb 之后。
  未定位具体元凶；目前用“旧 config + 需要项 =y”规避。
- **显示**：在旧 config 基础上把 DRM_MSM、NT36523 panel、NT36523 SPI touch、
  QCOM_REFGEN、LABIBB、I2C_QCOM_GENI、SPI_QCOM_GENI 设 =y 后，MDSS/DSI/panel probe 成功，
  但 DP 控制器 (`ae90000.displayport-controller`) 一直 EPROBE_DEFER（aux_bridge 缺
  drm_bridge、typec@1500 defer）→ MDSS component master 不完整 → 无 card0、黑屏。
  解决：DTS 把 `&mdss_dp { status = "disabled"; }`（只关 USB-C DP 输出）。之后 DRM 成功：
  `card0-DSI-1 connected 1600x2560`、`msmdrmfb`、背光 ktz8866 1500/2047。
  **后来按用户要求又把 simplefb 关了**（`framebuffer@9c000000` status disabled），
  现在启动早期不再由 simplefb 显示，DRM 直接接管。
- **无物理 UART**：ttyGS0 是 initramfs 里创建的 ACM console；启动日志在屏幕（DRM/fbcon）。
  我们试过在 setup_arch/start_kernel 向 0x9c000000 填色做进度标记，仍只看到 logo，未成功
  定位（补丁存 `kernel/debug/y700-framebuffer-progress-markers.patch`，已 revert）。
  QingTin 的 earlycon/y700fb 方案（idmap+ioremap）是另一条路，未采用。
- **initramfs（当前）**：`kernel/initramfs/init.c` 编译的静态 ELF，仅挂伪文件系统/根 ext4/
  switch_root；固件为早期 probe 所需（`nt36523.bin`、`a650_gmu.bin`、`a650_sqe.fw`、
  `a650_zap.mbn`、`qcom/sm8250/adsp.mbn`、QCA6390 BT/WiFi、`regulatory.db`）。旧 `y700-init` RNDIS/ACM/telnetd 调试脚本已删除（副本在
  `work/legacy-y700-init-debug.sh`，只在 `boot-y700-abl-mem.img` 救援镜像里使用）。
- **COM8 消失/设备进 fastboot**：多次失败后可能 retry 耗尽回 fastboot；`set_active a`
  重置。slot a 成功标记现已由 qbootctl service 处理。

## 6. Ubuntu 26.04.1 已安装（重写/恢复方法）

- 状态与完整步骤见 **docs/ubuntu-install.md**；rootfs 在 `/dev/sda18`，224G，systemd
  running，SSH 可用，qbootctl service enabled。
- rootfs 源：K40S 的官方 cloud rootfs
  `D:\GitHub\K40S\artifacts\rootfs\full-26.04.1\ubuntu-26.04-server-cloudimg-arm64-root.tar.xz`
  （252MB，SHA256 722bea…）。WSL 解压到 `/home/river/y700/rootfs`。
- 已做的本地配置：hostname y700-ubuntu、fstab LABEL=y700-ubuntu、usb0 network、
  **预生成 SSH host keys**、root SSH key `artifacts/rootfs/y700-root-ed25519`
  （+密码 y700）、cloud-init.disabled、mask 不需要的服务。
- 镜像：`truncate -s 4G y700-ubuntu.img; mkfs.ext4 -F -L y700-ubuntu -m1 -d rootfs ...`，
  gzip 后 ~427MB，放 `artifacts/rootfs/y700-ubuntu.img.gz`。
- 写入流程：启动到 initramfs（COM8/RNDIS）→ 设备 `nc -l -p 4444 > /tmp/rootfs.img.gz` →
  Windows Python socket 发送 → `gzip -dc ... | dd of=/dev/sda18 bs=1M`（写前确认
  `/sys/class/block/sda18/size` = 476948120 sectors）→ reboot。`gzip -dc` 的 dd 报告
  `0+131070 records` 是 busybox 按短读计数，不是错误；挂载验证即可。
- **SSH host key 坑**：cloud rootfs 原本没有 host keys；第一次连接触发 ssh.socket →
  sshd 启动失败 → socket 被停，22 refused。已在 rootfs 里预生成
  `/etc/ssh/ssh_host_{ed25519,ecdsa,rsa}_key`，重写镜像后 SSH 正常。
- **no-switch 调试 initramfs**：`boot-y700-noswitch.img` 把 init 里的
  `try_root_and_switch` 注释掉；刷它后 COM8 shell 可 `mount /dev/sda18 /sysroot` 手动改。
  写回正常启动：在 initramfs 中 `nc` 收 30MB 的 displaycfg4 boot img，然后
  `dd if=/tmp/boot4.img of=/dev/sde11 bs=1M`（`/sys/class/block/sde11/uevent` 的
  `PARTNAME=boot_a`；boot_b=sde34）→ `reboot -f`。等价 fastboot flash boot_a。
- **resize**：首次 SSH 后 `resize2fs -p /dev/sda18` → 59618515 个 4K 块，`df -h /`=224G。
- **qbootctl**：Shio 的 `scripts/build-qbootctl.sh` 在 WSL 构建（需 meson/ninja +
  libc6-dev-arm64-cross；脚本 CRLF 要转 LF）。已 SFTP 安装 `/usr/bin/qbootctl`、
  `/usr/libexec/tb9707f/tb9707f-boot-successful`、systemd service 并 enable。
  `systemctl start tb9707f-boot-successful` 输出 `SLOT _a: Marked boot successful`。
- 访问：正常启动用 `work/remote.py --host 192.168.3.109`（paramiko，key
  `artifacts/rootfs/y700-root-ed25519`）；有线由 NetworkManager 管理。生产 initramfs 无 RNDIS/
  ACM；LAN 失联时用救援镜像 `boot-y700-abl-mem.img` 直连 PC，再 SSH 169.254.42.1。
- 重写 rootfs 后记得重新确认 SSH host keys / 密码 / 网络 / qbootctl service 仍在。

## 7. 沟通与文档约定

- 与用户用简体中文。用户会帮忙按物理按键（fastboot 组合键、Orange 警告屏按电源键）。
  每次需要用户按键时，给出明确分步指令，并说明“现在屏幕应显示什么”。
- 用户拍照/描述屏幕时，先判断是 Orange 警告屏、Legion 标志、fastboot 菜单还是其它。
- 重要发现/失败/状态变化立刻写进 `docs/status.md`（含时间、命令、结果），README 状态
  表同步更新；大日志放 `work/` 或 `artifacts/`（不入库）。
- 不要夸大：没有实机验证的硬件支持只能写“未验证/计划”。参考工程里的声明只当数据。
- 不要把专有固件、完整原厂镜像、dump 提交到 Git；`downloads/`、`artifacts/` 已忽略。
- 本仓库初始无提交；提交前先确认 `.gitignore` 生效，不要把 `work/` 的日志和镜像加进去。
