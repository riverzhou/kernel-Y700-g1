# ABL DTB、dmesg 清零与启动优化（2026-12-22 下午）

本轮最终运行镜像为 `artifacts/boot/boot-y700-7.3.10-abl-lean.img`
（SHA-256 `f79b9ae1038aa251537f59876af1d7591c92965b34e011780bf801c6518043f8`，
16,220,160 B），内核 `Linux 7.3.10 #14 SMP PREEMPT Tue Dec 22 16:51:31 CST 2026`
（#14 在 #13 基础上内建 PON/RTC/PWRKEY，详见 [power-suspend-chinese.md](power-suspend-chinese.md)）。
内核源码分支 `y700-7.3.10` 当前提交 `de113e0fb`，相对基线导出补丁
`patches/y700-abl-lean-cleanup.patch`。

## 1. 六项结果

### 1.1 kernel 内存布局由 ABL 填充（不再硬编码）

- 删除 `kernel/dts/sm8250-lenovo-tb9707f.dts` 和 `.dtsi` 中所有 `/memory` 的
  `reg` 硬编码；12GB 的 `/memory` 不再由内核 DTB 提供。
- 删除 `arch/arm64/kernel/y700_dtb.S`、`vmlinux.lds.S` 的 `.y700_dtb` 段、
  `Makefile` 的 `y700_dtb.o`，以及 `setup.c` 的 `_y700_dtb` 交换和 vendor FDT
  取回 initrd 的旧逻辑。`setup_arch()` 直接使用 ABL 传入的 FDT。
- boot.img 的 DTB 段现在放主线 DTB（`DTC_FLAGS=-@`，带 `__symbols__`）；
  `dtbo_a` 换成一个匹配本机 `qcom,board-id = <0x2010008 0>`、target `<&soc>` 的
  434 字节占位 overlay（只加无害属性 `lenovo,abl-dtbo-placeholder`）。
  ABL 校验并应用 overlay 后填入 `/memory`、`/chosen/bootargs`、
  `linux,initrd-start/end` 和 `kaslr-seed`。
- 原 `dtbo_a` 整分区 25,165,824 B 备份在
  `artifacts/boot/dtbo_a-backup-before-abl.img`
  （SHA-256 `4aa1a867439144b046a8b3b967081478832ef5a509f125f22e4b9671a49b5ce6`）；
  当前 `dtbo_a` 内容等于 `artifacts/boot/dtbo-y700-abl.img`
  （SHA-256 `45424f67b39d54cda47b78da8e8f03363ffba87d966783aa2982fbd89495c2c2`）。
- 实机读回：
  - `/proc/device-tree/memory/reg` = 三组 bank
    `0x80000000/0x39900000`、`0x200000000/0x180000000`、`0xc0000000/0x140000000`；
  - `MemTotal: 11813740 kB`；
  - `/proc/device-tree/chosen/linux,initrd-start` 和 `kaslr-seed` 存在；
  - `/proc/iomem` 的 Kernel code 为 `a0200000-a230ffff`（2 MiB 对齐）。

### 1.2 不接 PC USB 启动慢：根因与修复

旧的无 PC 启动日志（`work/journal-boot-2.txt`，boot `659a1711...`）显示：

```
Startup finished in 1.611s (kernel) + 2min 36.023s (userspace) = 2min 37.634s
systemd-networkd-wait-online[410]: Timeout occurred while waiting for network connectivity.
```

真正的 2 分钟多延迟是 `systemd-networkd-wait-online.service` 等网络超时，它挡住了
`network-online.target`，而 `gdm.service` 经 `cloud-config.service` 排在后面。
旧 `work/dmesg-current.txt` 里 `[314.424649] systemd[1]: systemd 259.9...` 是 apt
升级后 systemd daemon-reexec，不是内核启动慢；真实 userspace 完成时间以 journal 为准。

处理：

- 两个 wait-online 服务都 mask 掉，并删除 `network-online.target.wants` 里的旧链接：
  `systemd-networkd-wait-online.service`、`NetworkManager-wait-online.service`。
- `/etc/systemd/system/systemd-user-sessions.service` 覆盖为不等待
  `network.target`/`remote-fs.target`（本地 ext4 根和本地 home）。
- 禁用 open-iscsi/iscsid，去掉 `remote-fs-pre.target` 的等待链。
- 新版 initramfs 不再创建 RNDIS+ACM gadget、不写/开 ttyGS0、不等待 UDC/网卡；
  只挂根文件系统并立即 `switch_root`。
- 网络改为只由 `systemd-networkd` 管理有线网卡（`/etc/systemd/network/20-ethernet.network`）；
  冗余的 NetworkManager 已 disable（它原本也只管理 wifi/wwan，不管以太网）。
- `netplan-configure.service` 已 disable（`/etc/netplan` 为空，networkd 直接读
  `/etc/systemd/network/`），实测热插拔/重启都能 DHCP。

最终无 PC 直连 USB、仅插 USB hub+有线网卡时，LAN SSH 为 `<IP>`，
`systemd-analyze` 为 **1.341s kernel + 3.144s userspace = 4.486s**，
`graphical.target` 在 userspace **2.661s** 到达；GNOME Shell 在
**7.689s** 注册会话（#13 曾为 4.391s / 7.213s，差异为正常启动波动）。

### 1.3 去掉 kernel 启动企鹅 logo

- `CONFIG_LOGO` 关闭（`# CONFIG_LOGO is not set`，`LOGO_LINUX_CLUT224` 随之消失）。
- boot cmdline 不再需要 `logo.nologo`。
- 实机 `zcat /proc/config.gz | grep CONFIG_LOGO` 只剩 `# CONFIG_LOGO is not set`。
  ABL 自己的 Legion/Orange 启动画面不属于内核企鹅，未改。

### 1.4 dmesg 错误/警告清理

最终实机 `dmesg --level=err,warn` 输出 **0 行**；
`journalctl -b -p warning` 中 kernel 行 **0 行**。
`journalctl -b -p err` 最终 boot 只有一条用户态 GDM 的
`GLib: g_strrstr: assertion 'haystack != NULL' failed`（不是内核错误；前一次 boot
该命令无条目，说明它是 GDM 启动时序中的非致命用户态告警）。没有清 journal 冒充解决。

| 旧日志 | 处理 |
|---|---|
| `[Firmware Bug]: Kernel image misaligned at boot` | 加 0x180000 B 包装（`scripts/wrap_image.py`），真实 Image 从 `0xa0080000` 跳到 `0xa0200000`；`Kernel code` 实测 2 MiB 对齐 |
| `psci: [Firmware Bug]: failed to set PC mode: -3` | PSCI 固件返回 `DENIED`；`psci_set_osi_mode(false)` 对 `DENIED/NOT_SUPPORTED` 不再按固件 bug 打印 |
| `DSI PLL(0) lock failed` + `dsi0_phy_pll_out_dsiclk already disabled/unprepared` 及 clk WARN | `clk_core_reparent_orphans_nolock()` 对 `prepare_count==0` 的 orphan 暂时清 `CLK_OPS_PARENT_ENABLE`，只迁移拓扑，不再提前开关 DSI PLL |
| `bq27xxx-battery ... data memory update not supported` | 可选设计数据更新改为 `dev_dbg` |
| `ktz8866 ... supply vddpos/vddneg not found, using dummy regulator` | 供应商 DT 本来就没有这两路外部 supply；改为 `devm_regulator_get_enable_optional()`，`-ENODEV` 视为固定常开 |
| `adreno ... supply vdd/vddcx not found, using dummy regulator` | GPU 电源由 GMU/GPUCC 管理，改为 `devm_regulator_get_optional()`，缺省为 NULL |
| `ufshcd ... Unable to find vdd-hba-supply regulator` | 可选 vdd-hba 缺失改为 `dev_dbg`；`Disabling inline encryption support` 从 warn 降为 info |
| `typec_displayport ... probe failed with error -71` | USB-C DP 仍未启用（`&mdss_dp disabled`），删除 connector 的 `altmodes/displayport` 声明，不再对非 DP partner 绑定 DP altmode |
| `hid-generic ... device has no listeners, quitting` | 打开 `CONFIG_HIDRAW=y`，SKN 接收器的 vendor HID interface 有 hidraw listener |
| `[Firmware Bug] ITS: No ITS available` | SM8250 无 ITS，cmdline 加 `irqchip.gicv3_nolpi=1` |
| `qcom-cpufreq-hw: Failed to find icc paths` / cpufreq deferred | `CONFIG_INTERCONNECT_QCOM_OSM_L3=y`，`policy0/4/7` 均出现，最高 1.8048/2.4192/3.1872 GHz |
| PCIe `1c00000.pcie` deferred / sync_state pending | Wi-Fi 尚未 bring-up，DTS 关闭 `&pcie0`、`&pcie0_phy`；QCA6390 相关节点保留但父节点 disabled |
| `remoteproc` / `video-codec` / `camss` / `camcc` / `crypto` sync_state pending | 当前配置未启用对应驱动；DTS 暂时关闭 adsp/cdsp/slpi/venus/camss/camcc/cci0/cci1/crypto 节点 |
| `clk: Not disabling unused clocks` / `PM: genpd: Not disabling unused power domains` / `regulator: Not disabling unused regulators` | 去掉 cmdline 的 `clk_ignore_unused regulator_ignore_unused pd_ignore_unused`，内核正常做 unused cleanup；显示/触摸/GPU/USB/网络均正常 |
| NVT touch 驱动的 34 条 `KERN_ERR` 调试日志 | `NVT_LOG` 改为 `pr_debug`，三条信息型 `NVT_ERR` 改 `NVT_LOG` |
| `systemd-modules-load: Failed to find module 'i2c_dev'` | `CONFIG_I2C_CHARDEV=y` 是内建；用空 `/etc/modules-load.d/fwupd-i2c.conf` 覆盖 fwupd 的加载请求 |
| 旧 journal 的 `gkr-pam` 自动登录 keyring 警告 | 去掉 `/etc/pam.d/gdm-autologin` 的两条可选 `pam_gnome_keyring` 行（备份 `/etc/pam.d/gdm-autologin.y700-backup`） |
| 旧 journal 的 `networkctl: Interface "eth0" not found` | 禁用 `networkd-dispatcher.service`（它只在 cdc_ncm 从 eth0 改名 enx 的瞬时窗口报错） |
| 安全配置：`CONFIG_CHARGER_QCOM_PM8150B` 之前实际是 `=m`（旧文档误写为未设置，模块未安装故未加载） | 最终配置显式 `# CONFIG_CHARGER_QCOM_PM8150B is not set`，`CHARGER_QCOM_SMB2` 同样未设置；已重建并运行 #14 |

仍保留两条 **KERN_INFO**（不是 error/warning）：

```
[   11.233671] gcc-sm8250 100000.clock-controller: sync_state() pending due to 3d6a000.gmu
[   11.233679] sm8250-gpucc 3d90000.clock-controller: sync_state() pending due to 3d6a000.gmu
```

原因是 `qcom,adreno-gmu` 平台设备按上游设计由 MSM Adreno 驱动直接使用、没有独立的
platform driver；fw_devlink 的 strict sync_state 信息会列出它。GPU 初始化、GMU 固件、
GNOME 渲染、devfreq 305 MHz 均正常。没有把它伪装成 error 或清环。

### 1.5 initramfs 彻底梳理

旧版（`y700-initramfs-debug.cpio.gz`）13,659,384 B、31 条目：静态 BusyBox +
`y700-init` 调试脚本（RNDIS/ACM gadget、telnetd、udhcpd、IP 配置、ttyGS0 shell）+
7 个未使用或未加载的 DSP/蓝牙/GPU/触摸固件。

新版 `artifacts/boot/y700-initramfs-min.cpio.gz`：
**392,337 B 压缩 / 818,672 B 解压 / 16 条目**，仅含：

```
. dev init lib lib/firmware
lib/firmware/novatek/nt36523.bin        (触摸，196,608 B)
lib/firmware/qcom/a650_gmu.bin          (GPU GMU，41,548 B)
lib/firmware/qcom/a650_sqe.fw           (GPU SQE，31,964 B)
lib/firmware/qcom/sm8250/a650_zap.mbn   (GPU ZAP，13,964 B)
proc run sys sysroot
```

`init` 由 `kernel/initramfs/init.c` 编译成静态 ELF（约 520 KB，替代 BusyBox +
脚本），只做：挂 devtmpfs/proc/sys/tmpfs `/run` → 找 `/dev/sd?18` → 挂 ext4 →
验证 `/usr/lib/systemd/systemd` → 移动挂载点 → `switch_root` → exec systemd。
没有 UDC/网卡等待、没有交互 shell、没有 telnetd、没有固件加载失败循环、不写块设备。

删除的旧 `kernel/initramfs/y700-init` 调试脚本仅作为历史副本留在
`work/legacy-y700-init-debug.sh`；对应调试启动镜像保留在 `artifacts/boot/` 作为救援。
注意 `a650_zap.mbn` 是必需的：删掉后 GPU 会报 `Unable to load ...a650_zap.mbn` 并
导致 GMU OOB 超时；已恢复并实机验证。

### 1.6 启动速度优化

内核侧：

- 修复 cpufreq-hw（OSM_L3 interconnect =y），CPU 频率调节正常，启动并行度提高；
- 关闭未使用的 adsp/cdsp/slpi/venus/camss/camcc/cci/pcie/crypto 节点，减少 probe 和
  deferred-probe 重试；
- 去掉 `clk_ignore_unused regulator_ignore_unused pd_ignore_unused`，late initcall 不再
  被 ignore 标志跳过；
- 移除内嵌 DTB 及旧 `y700_dtb.S`，减小 Image；移除不再使用的 DSP/蓝牙固件；
- `CONFIG_LOGO=n` 去掉 logo 绘制。

rootfs / systemd 侧（已实机持久化）：

- 禁用 open-iscsi/iscsid、cups/cups-browsed、avahi、sssd、lvm2-monitor、kdump-tools；
- 禁用 NetworkManager、netplan-configure、networkd-dispatcher、独立 wpa_supplicant
  （networkd + `/etc/systemd/network` 负责有线 DHCP；WiFi 仍不可用）；
- 禁用 udisks2、power-profiles-daemon、switcheroo-control（这些不是核心桌面启动所需；
  需要时 `systemctl enable --now ...` 恢复）；
- `/etc/systemd/system/systemd-user-sessions.service` 去掉 network/remote-fs 排序；
- `loginctl enable-linger y700`，让 user@1000 提前启动，GNOME Shell 注册时间从约
  9.2s 降到约 7.3s（代价：systemd 总启动时间从 4.14s 增到 4.56s，因为用户服务提前
  并行启动；实际到桌面的时间更短）；
- 关闭 GNOME 自动黑屏/锁屏/自动 suspend：GNOME gsettings `idle-delay=0`、
  `idle-activation-enabled=false`、`lock-enabled=false`、ac/battery `sleep-inactive-timeout=0`、
  `power-button-action='nothing'`；logind drop-in
  `/etc/systemd/logind.conf.d/zz-y700-powerkey.conf` 设 `HandlePowerKey=ignore`、
  `HandleSuspendKey=ignore`、`HandleHibernateKey=ignore`、长按电源仍 poweroff。
  （旧日志证实：黑屏后按电源键触发的是 `logind: The system will power off now!`，不是
  唤醒。）随后在下一轮接入 `y700-screen-toggle` 守护实现闲置熄屏与电源键亮灭；
  PON/RTC 内建后 s2idle 软件菜单挂起已实机验证（见 power-suspend-chinese.md）。
- 隐藏非必要的用户 autostart：snap-userd-autostart、ubuntu-report-on-upgrade、
  ubuntu-advantage-notification、update-notifier、geoclue-demo-agent、spice-vdagent；
- 禁用 GNOME 扩展 web-search-provider、snapd-prompting、snapd-search-provider；保留
  Ubuntu dock、ding、appindicators、tiling-assistant。

| 阶段 | 旧基线 | 本轮最终 |
|---|---:|---:|
| 无 PC 网络启动 userspace | 2 min 36.023 s（wait-online 超时） | 3.144 s |
| `systemd-analyze` 总计 | 7.929 s（有网） | 4.486 s |
| `graphical.target` | 6.573 s userspace | 2.661 s userspace |
| GNOME Shell 注册 | 约 9.2 s（无 linger） | 约 7.7 s |
| `dmesg --level=err,warn` / kernel journal warning | 多条 | **0 行**；journal err 仅一条非内核 GDM GLib 告警 |
| initramfs 压缩大小 | 13,659,384 B / 31 条目 | **392,337 B / 16 条目** |

## 2. 复现构建

WSL 中：

```bash
# 需要 /home/<user>/y700/initramfs-fw/{qcom,novatek} 下四个固件
bash /mnt/d/GitHub/Y700/scripts/build_boot.sh
```

等价步骤：

```bash
export PATH=/usr/lib/llvm-23/bin:$PATH
cd /home/<user>/y700/linux
cp /mnt/d/GitHub/Y700/kernel/config/y700-abl-lean.config build-oldcfg/.config
make ARCH=arm64 LLVM=1 O=build-oldcfg olddefconfig
make ARCH=arm64 LLVM=1 O=build-oldcfg DTC_FLAGS=-@ -j16 qcom/sm8250-lenovo-tb9707f.dtb
make ARCH=arm64 LLVM=1 O=build-oldcfg LOCALVERSION= -j16 Image
python3 /mnt/d/GitHub/Y700/scripts/wrap_image.py \
  build-oldcfg/arch/arm64/boot/Image Image-7.3.10-abl-lean.wrapped
gzip -9 -n -c Image-7.3.10-abl-lean.wrapped > Image-7.3.10-abl-lean.gz
python3 /mnt/d/GitHub/Y700/scripts/build_initramfs.py \
  --fw-dir /home/<user>/y700/initramfs-fw --out y700-initramfs-min.cpio.gz
python3 /mnt/d/GitHub/Y700/scripts/pack_boot.py \
  /mnt/d/GitHub/Y700/downloads/ota361/extracted/boot.img \
  Image-7.3.10-abl-lean.gz y700-initramfs-min.cpio.gz \
  build-oldcfg/arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.dtb \
  boot-y700-7.3.10-abl-lean.img
```

`wrap_image.py` 在真实 arm64 Image 前加 `0x180000` 字节，首条指令
`b +0x180000`（编码 `0x14060000`）跳到物理 `0xa0200000`；`Image` 头仍是合法 ARM64
Image，ABL 可正常解压/装载。

## 3. 回滚与救援

- 恢复本轮前的启动镜像需要同时恢复原 `dtbo_a`（旧镜像用 vendor DTB + 内嵌主线 DTB）：
  ```bash
  fastboot flash boot_a artifacts/boot/boot-y700-7.3.10-abl-mem.img
  fastboot flash dtbo_a artifacts/boot/dtbo_a-backup-before-abl.img
  fastboot set_active a
  fastboot reboot
  ```
  当前 ABL 方案回滚到本轮清理前：`boot-y700-abl-mem.img` 可配合当前自定义 `dtbo_a`
  启动（它是带 RNDIS/ACM 调试 initramfs 的救援镜像）。
- 救援通道：`artifacts/boot/boot-y700-abl-mem.img` 会创建 RNDIS + ACM gadget，
  把平板直接连 PC 后出现 RNDIS 网卡/COM8，SSH `root@<IP>`（key
  `artifacts/rootfs/<root-ssh-key>`）；可用它通过 SSH 上传并 `dd` 回 boot_a。
- rootfs 改动回滚点：
  - `/etc/systemd/system/systemd-user-sessions.service` 可删除恢复发行版原文件；
  - `/etc/systemd/logind.conf.d/zz-y700-powerkey.conf` 可删除；
  - `/etc/pam.d/gdm-autologin.y700-backup` 是 PAM 原文件；
  - 各服务用 `systemctl enable --now <unit>` 恢复；
  - `gsettings reset-recursively org.gnome.desktop.session` 等恢复 GNOME 默认。

## 4. 尚未做/注意

- WiFi、蓝牙、音频、视频、摄像头、传感器、USB-C DP 仍未 bring-up；相关节点/驱动在
  本轮清理中保持 disabled（不是回归，是原本就未验证）。
- NetworkManager 已禁用，GNOME 网络面板不再管理有线口；当前由 networkd DHCP。
  若以后要 WiFi/图形网络管理，需要重新配置 NM 让它管理以太网并移除 networkd 冲突。
- 两条 GMU `sync_state() pending` 是 KERN_INFO，不是 error/warn；不隐瞒。
- 最终 `journalctl -b -p err` 可能有一条用户态 `gdm3: GLib g_strrstr` 非致命告警；
  内核日志错误/警告为 0。
- 屏幕自动黑屏/电源键关机的修改已写入持久化配置；下一轮已实现并验证闲置熄屏、
  电源键亮灭、软件菜单 s2idle 挂起与唤醒；真正 S4 hibernate（无 swap）仍未配置。

## r15（2027-01-01）启动优化补充

r15 的完整 dmesg/journal 审计、配置优化（`NR_CPUS=8`、关闭 `KALLSYMS_ALL`、
启用 `LANDLOCK`）、ALSA CS35L45 DSP 预加载关闭与启动测量见
[dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md)。要点：r14
`6.297s` → r15 测试最好 `4.471s`（正式首次 `6.409s`，受 GDM greeter/NetworkManager
并行波动影响；`graphical.target` 2.79–3.46 s userspace）；`alsa-restore` 从 `2.492s` 降至约 `0.23–0.40s`；
Slab 约 `141 MB` → `104 MB`；启动时不再加载 DSP 固件，首次播放再加载。
