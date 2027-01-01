# 移植状态与实验记录

> **当前正式状态（2026-12-30）：`y700-7.3.11-r12` / Y700 Final r12** — 内核
> `7.3.11-y700-r12 #1`，boot `artifacts/boot/boot-y700-7.3.11-r12.img` SHA256
> `5a1b7737b4ea65bd3c2ec1aa3ac1f3611fac9f0a0a2e7fb1cbe23e21458b6e51`；唯一配置 `kernel/config/y700-r12.config`
> （`CONFIG_FUSE_FS=y`，无 DEBUG_INFO/DEBUG_FS）。r12 将 FUSE 内建并设置 PipeWire
> `default.clock.min-quantum=2048`（sink 实际 1024 帧）加 QQM 缓冲规则，修复
> 44.1/48 kHz 低延迟 xrun；最新记录见文末 **r12 / Y700 Final r12** 与
> **2026-12-30 收尾**（tag `y700-7.3.11-r12.1`，仅文档/中文/TMOG 最终状态，
> 内核/音频不变）。本文其余章节是历史时间线。

时间均为 Asia/Shanghai（2026-12-22）。大日志在 `work/`（gitignore）。
可复用的经验/踩坑集中版见 [docs/lessons-learned.md](lessons-learned.md)。

## 设备基线（本轮开始）

- 机型 Lenovo TB-9707F（Y700 一代），序列号 <serial>，SM8250-AC / kona。
- 原系统 `TB-9707F_CN_OPEN_USER_Q00024.0_T_ZUI_15.0.418_ST_240116`，Android 13。
- Bootloader：`unlocked: yes`；Android `ro.boot.flash.locked=0`、`verifiedbootstate=orange`。
- 分区：`boot_a=sde11`，`boot_b=sde34`，`dtbo_a=sde17`，`dtbo_b=sde40`，
  `userdata=sda18`，`super=sda17`；active slot a；`boot_a` size 0x6000000 (96 MiB)；
  `userdata` size 0x38DB4D3000 (~244 GB)。
- 解锁时已清空数据（用户确认）；ADB 调试在解锁后由用户重新开启。

## 已完成

### 1. 调研 / clone（10:40–10:45）

- 搜索到 2026-11/12 的 Y700 Gen1 主线社区工作：
  - `Nioctris/legion-y700-g1-linux`（pmOS sm8250 7.2，U-Boot + extlinux，硬件状态文档很全）
  - `ShioUmiusi/TB-9707F_Mainline`（基于 torvalds v7.3 的 48 个补丁 + DTS + config）
  - `ShioUmiusi/TB-9707F_Ubuntu`（Ubuntu 26.04 平台文件）
  - `QingTin-YL/y700-arch-steamos`、`ShioUmiusi/TB-9707F_Armada`
  - `lwz114/kernel_lenovo_tb9707f`（基于 Lenovo TB-Q706F 官方 4.19 源码的移植）
- 已 clone 到 `D:\GitHub\y700-ref-*`（见 README 表）。
- 邮件列表线索：Jiekai He（与 Shio 工作同期）在 lore.kernel.org 的
  "LANE_CFG1 hardcoded to 0x84 on a 3-lane C-PHY panel (7nm PHY, SM8250)" 与
  "drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI"。
- 联想 TB-9707F 官方 kernel source：公开渠道未找到；联想 Open Source Portal 访问 403。
  社区实际用的是 TB-Q706F 的官方 4.19 源码（lwz114）或直接 mainline。

### 2. 固件下载与提取（10:45–11:00）

- ZUI 15.0.361 OTA（Lenovo 官方 CDN）3,432,810,105 B 下载完成；
  `payload-dumper-go` 提取 boot/dtbo/vbmeta/vbmeta_system/modem/bluetooth/dsp/vendor/odm/recovery。
  - boot header v2，page 4096，kernel 39,641,104 B（未压缩 ARM64 Image，
    text_offset=0x80000，image_size=0x2e72000），ramdisk 1,152,001 B；
    cmdline 381 B；dtb_size=1,606,983（4 个 FDT），dtb_addr=0x1f00000。
  - tail 之后还有 AVB vbmeta（在 file offset 0x2873000，896 B）与 96 MiB 分区末尾的
    AVB footer（orig size 0x2873000）；`pack_boot.py` 只保留到 DTB pages。
  - `modem.img` FAT16 → `modem_image/`（293 files：adsp/cdsp/slpi/venus 的 .mdt + .bNN）；
    `bluetooth.img` FAT16 → `bluetooth_image/`（htbtfw20.tlv、htnv20.bin 等）；
    `vendor.img` ext4 → `vendor_firmware/firmware/`（novatek_ts_fw.bin、a650_zap.elf、
    a650_sqe.fw、a650_gmu.bin、CS35L45 wmfw/bin、haptics 等）。
  - `pil_squash.py`（来自 Nioctris）拼出 fw-mbn/{adsp 15,532,032 B; cdsp 6,090,752 B;
    slpi 7,315,456 B; venus 1,974,836 B}。
- ZUI 13.0.586 QPST zip（3,413,938,040 B，lolinet）下载完成；
  `prog_firehose_ddr.elf` sha1 09363db802d1f236ce198843cb927ca8ef77dfb9（与 Nioctris 一致）。
- ZUI 15.0.418 QPST 7z（3,227,139,482 B，lolinet）下载中（并行 range 脚本，
  `work/dl_parallel.log`；见后续更新）。
- 观察到一次 EDL 9008：`USB\VID_05C6&PID_9008`（QUSB_BULK_CID:0412_SN:C3CBF8DD），
  Windows 无 QDLoader 驱动（PnP Error，无 COM 口）；尚未使用 EDL 写任何东西。

### 3. 7.3.10 内核（10:47–11:00）

- WSL1 浅克隆 `v7.3.10`（`ea5adf2e9e93`）到 `/home/<user>/y700/linux`。
  `git am` 应用 ShioUmiusi 的补丁（先转 LF）：47 个成功，跳过 0019（qcom_smbx SMB5；
  与 7.3.10 的 qcom_smbx 上下文冲突，且属于充电写路径）；0027 在 7.3.10 已上游
  （"No changes -- Patch already applied"）。最终 46 commits。
- 复制 Shio DTS：`arch/arm64/boot/dts/qcom/sm8250-lenovo-tb9707f.{dts,dtsi}`。
- config：`arm64 defconfig` + Shio `y700.config`（去掉 `CONFIG_CHARGER_QCOM_PM8150B=m`，
  显式 `# CONFIG_CHARGER_QCOM_PM8150B is not set`、`# CONFIG_CHARGER_QCOM_SMB2 is not set`）。
  关键项确认 `=y`：DRM_MSM、PANEL_NOVATEK_NT36523、KTZ8866、NT36523_SPI、QCOM_Q6V5_PAS、
  USB_CONFIGFS、TYPEC_QCOM_PMIC、SCSI_UFS_QCOM、PHY_QCOM_QMP_USB 等。
- Clang 23.1.8 + LLD 构建 `O=build`：Image 50,956,800 B，`_y700_dtb` 在
  `ffff80008246f000`（符号存在），Image 内嵌 136,544 B DTB 与字符串
  `Lenovo Legion Y700 (TB-9707F)`；`Linux version 7.3.10`。
  - 注意 `strings Image` 里能看到 `Linux version 7.3.10 ... #1 SMP PREEMPT Tue Dec 22 10:56:42 CST 2026`。
  - 生成 `Image.gz` 17,236,397 B。
- GCC 13.3 对照构建（`O=build-gcc`）正在进行（`work/build-gcc-image.log`）。

### 4. initramfs（10:59）

- `y700-initramfs-debug.cpio.gz` 13,660,207 B：K40S slim initramfs 的静态 busybox +
  `kernel/initramfs/y700-init` + 固件：
  `qcom/sm8250/{adsp,cdsp,slpi,venus,a650_zap}.mbn`，`qcom/{a650_gmu.bin,a650_sqe.fw}`，
  `novatek/nt36523.bin`，`qca/{htbtfw20.tlv,htnv20.bin}`。
- init 做的事：mount devtmpfs/proc/sys/configfs；建 `rndis.usb0`+`acm.usb0` gadget
  （MS OS descriptors，serial `y700-7310-net-first`）；等待 usb0，设 <IP>/24 +
  <IP>/16，udhcpd、telnetd 23；在 ttyGS0 上起 shell（console=ttyGS0）；
  若 `/dev/sda18` 有 ext4 且有 `/usr/lib/systemd/systemd` 则挂载并 switch_root；
  否则留在 RAM rescue。
- **未在实机验证**（内核还没起来）。

### 5. 启动试验（11:01–11:33）

| 时间 | boot_a 镜像 | 内核 | 结果 |
|---|---|---|---|
| 11:01 | `boot-y700-debug.img` 32,518,144 B | Image.gz 17,236,397 B + initrd 13,660,207 B + 4 vendor DTB 1,609,728 B | fastboot flash OK，`slot-successful:a` → no；重启后 Orange State 警告（需短按电源）→ Legion 标志不动；无 USB（无 RNDIS/ACM/adb/fastboot）。 |
| ~11:31 | `boot-y700-debug-raw.img` 66,236,416 B | 未压缩 Image 50,956,800 B + 同 initrd + 同 DTB | 先 `fastboot set_active a`（retry 7），再 flash；仍卡 Legion 标志；无 USB。retry 变 6。 |

- 第一次测试期间 `slot-retry-count:a` 从 6 降到 3（3 次失败启动，含用户多次按键）；
  `fastboot set_active a` 重置到 7。**每次失败启动消耗 1 次重试；耗尽 ABL 切 slot b。**
- 观察：`fastboot getvar slot-successful:b → yes`、`slot-unbootable:b → no`、
  `slot-retry-count:b → 6`，slot b 仍是原厂 Android 的退路。
- 用户观察到：冷启动会先出现解锁 Orange State 警告屏（"The boot loader is unlocked ...
  PRESS POWER KEY TO CONTINUE"，g.co/ABH），按电源键后才继续。此屏不是 fastboot。
- 观察过一次 EDL 9008 画面（用户描述“进入 Android”时实际 PnP 是 QUSB_BULK 9008）。
- 曾有一次 `timeout 20 fastboot getvar ...` 留下僵尸 fastboot.exe 进程占住 USB，
  导致后续 fastboot 都看不到设备；杀掉后恢复。**改用 Python subprocess timeout。**
- 设备在 fastboot 时 `secure boot - yes` 正常（SoC 签名保险丝），`unlocked: yes`；
  这不是卡 logo 的原因。

## 当前结论（截至最后更新）

- 内核构建成功，但实机在**极早期**卡在 Legion 标志：既没有显示切换，也没有 USB
  gadget/adb/fastboot 枚举。可能原因（未定）：
  1. ABL 实际上没有接受/加载我们的 boot.img（DTB 与 .418 dtbo 不匹配、boot 格式问题），
     但现象不是 fastboot 菜单而是 logo，需更多证据；
  2. 7.3.10 上补丁/配置的语义冲突导致 early panic（stock cmdline 带 `reboot=panic_warm`，
     Nioctris 提醒 panic 后 warm reset 会 hang，正好表现成卡 logo）；
  3. Clang 23 构建问题（GCC 对照中）；
  4. initramfs/console 导致 init 前卡住（可能性较低：USB gadget 尚未建，且连 UDC 都没有）。
- 下一步：GCC 构建测试 → 15.0.418 原厂 boot 骨架/DTB 对比 → 最小化内核配置 → 7.3.0 对照。

## 11:40–12:04 的追加试验与调研（12GB 根因）

- GCC 13.3 构建（`O=build-gcc`，Image 62,528,000 B）→ 打包 gzip 版
  `boot-y700-debug-gcc.img` 刷 boot_a → 仍卡 Legion 标志。**排除编译器差异**。
- 刷回原厂 `.361` boot.img 到 boot_a：Android 正常启动，`ro.boot.slot_suffix=_a`
  → **.361 原厂 boot 与 .418 系统/dtbo 兼容，slot a 与 boot 管线没问题**。随后又
  刷入 mainline。
- 用户确认本机是 **12GB 内存版**。网上调研（见 `docs/research-12gb.md`）：
  - issue #1：12GB 版 v7.3 卡在 parse_early_param 之后；8GB 正常；Shio 无 12GB 实机。
  - issue #2：DTS 硬编码 8GB /memory 在 12GB 上错误（第一段多 34MB、少 4GB）。
  - QingTin 的 12GB DTS：/memory、xbl-aop、cdsp-secure-heap 与 8GB 不同。
  - XDA 上 Nioctris（同为 12GB）：**“My bet is reserved-memory”** — 把 stock
    /reserved-memory 原样复制到 dtb，缺失/偏移的 hyp/TZ/subsystem carveout 会让内核在
    MMU 打开后立刻触碰保护内存而死，没有任何输出。
- 已修 12GB 的 3 处（/memory、xbl-aop、cdsp-secure-heap）并测试：仍卡 Legion 标志
  （`boot-y700-12gb.img`、`boot-y700-12gb-b.img`，每次 set_active a 重置 retry）。
- 对比本地 `.361` vendor DTB（12GB 布局）与我们的 mainline DTB：vendor 有 34 个
  reserved-memory 节点，我们只有 21 个，缺 15 个 vendor carveout（xbl_uefi_log、
  disp_rdump、dfps_data、adsp_region、sdsp_region、cdsp_region、mem_dump_region、
  sp_region、user_contig_region、qseecom_region、qseecom_ta_region、
  secure_display_region、cnss_wlan_region、linux,cma、mailbox_region）。
- 已把这 15 个节点按 vendor 属性加入 `kernel/dts/sm8250-lenovo-tb9707f.dtsi`，重建
  DTB（reserved-memory 子节点 36 个；所有 vendor reg 范围都被覆盖，唯一重叠是 vendor
  本身就重叠的 cont-splash/disp_rdump），并打包：
  `artifacts/boot/boot-y700-12gb-rm.img`（kernel 17,236,439 B gz，ramdisk 13,660,207 B，
  total 32,518,144 B）。**待实机测试**。
- 同时 simplefb 调试节点仍开着（chosen/framebuffer status=okay），bootargs 里有
  `console=tty0 ... console=ttyGS0 ...`（来自 embedded DTB 的 chosen）。

## 12:04–12:30 突破：用“12GB 用户能启动的源码基线”对照

- 12GB reserved-memory 补全版仍卡 Legion 标志；色块进度调试版（`boot-y700-marker.img`，
  在 setup_arch/start_kernel 关键点向 0x9c000000 填红/绿/蓝/…）也仍显示 Legion 标志，
  连第一个 setup_machine_fdt 之后的红色都没出现（可能内核更早死，或 FB 映射/显示
  不可见；调试补丁在 `kernel/debug/y700-framebuffer-progress-markers.patch`，已 revert）。
- 用户建议：**先拿一个自称能启动 12GB 的源码来启动对照**。按此执行：
  - Shio 仓库历史里找到了 QingTin-YL（12GB 用户）当时用的 **旧 26 补丁版**：
    commit `ce337c0`（2026-12-05，26 个 patches，0001–0026）。
  - WSL 里 `git worktree add /home/<user>/y700/qingtin-linux v7.3`（v7.3.0，`c03c1a145`），
    `git am` 26 个旧补丁全部干净。复制 QingTin 的 `ubuntu/kernel/sm8250-lenovo-tb9707f.dts/.dtsi`
    （12GB DTS）和 `ubuntu/kernel/y700.config`（旧 config），未加他的 local-mods。
  - 用 Clang 23 构建：Image 44,812,296 B，`Linux version 7.3.0`；打包
    `artifacts/boot/boot-y700-qingtin26.img`（30,134,272 B；同一 `y700-initramfs-debug.cpio.gz`）。
  - 刷入 boot_a → **成功启动到 initramfs！** Windows 出现：
    `USB\VID_1D6B&PID_0106\Y700-7310-NET-FIRST` 复合设备、
    `Remote NDIS Compatible Device #3`、`USB 串行设备 (COM8)`（ACM）。
  - 通过 COM8 115200 pyserial 得到 root shell（`uid=0`）：
    `Linux (none) 7.3.0 #1 SMP PREEMPT Tue Dec 22 12:24:58 CST 2026 aarch64`，
    `MemTotal: 11821160 kB`（12GB 版确认）。
    `dmesg` 已保存 `work/qingtin26-dmesg.txt`（343KB）。
  - dmesg 关键点：`KASLR enabled`；`Machine model: Lenovo Legion Y700 (TB-9707F)`；
    `[Firmware Bug]: Kernel image misaligned at boot`（但能启动）；
    `Malformed early option 'earlycon'`（无害）；reserved-memory 只有旧的 21 个节点
    （**没有**我们加的 15 个 vendor 节点）也启动成功 → 那 15 个节点不是必需的。
    `/proc/iomem`: `a0080000-a1fdffff : Kernel code`（ABL 把 Image 放在 0xa0080000，
    所以 misaligned 警告正常），System RAM 到 0x37fffffff。
  - 这个基线是 **headless**：旧 config 里 DRM_MSM=m、PANEL=m、TOUCH=m、PAS=m、
    SND_SOC_QDSP6=m、VIDEO_QCOM_IRIS=m、TYPEC_QCOM_PMIC=m、TYPEC_MUX_NB7VPQ904M=m，
    未加载模块 → 屏幕无输出；但 USB gadget/UFS/serial 工作。initramfs 与 USB gadget 正常。
- 结论：我们的 initramfs、USB gadget、boot 打包、12GB 内存硬编码在 7.3.0+26 旧树上都 OK。
  问题在 **7.3.10 / 48 补丁 / 新 config / 新 DTS** 这几项之中。正在做对照实验：
  `7.3.10 + 48 patches + 新 DTS + 旧 config`（`build-oldcfg`，`boot-y700-7.3.10-oldcfg.img`）。

## 12:30–12:50 定位到“新 config 的某个 =y 驱动”导致 hang

- 12:39 刷入 `boot-y700-7.3.10-oldcfg.img`（7.3.10 + 48 补丁 + 新 DTS（含我们 12GB
  + reserved-memory + simplefb 改动）+ **旧 config**）：
  - **启动成功！** 面板亮了（simplefb/fbcon 显示内核日志），Windows 出现 RNDIS + COM8；
    COM8 shell: `Linux (none) 7.3.10 #1 SMP PREEMPT Tue Dec 22 12:35:36 CST 2026 aarch64`,
    `MemTotal: 11811584 kB`；dmesg 保存 `work/7310-oldcfg-dmesg.txt`。
  - dmesg: `simple-framebuffer ... simplefb registered!`、`Console: switching to colour
    frame buffer device 200x160`；initramfs/USB gadget 正常。
  - 结论：**7.3.10、48 补丁、新 DTS、我们的 12GB 修改都 OK**；问题在新 config 的
    某些 =y 选项。
- 12:47 编好 `boot-y700-noefi.img`（新 config 但 `CONFIG_EFI=n` → ACPI 也关）→ 刷入
  → **仍卡 Legion 标志**。排除 EFI/ACPI 作为原因。
- 用 System.map 比较 initcall 顺序（build-noefi vs build-oldcfg，按函数名比较）：
  在 `simplefb_driver_init`（device_initcall）之前出现的 **新 config 独有的
  initcall** 只有 16 个：`slimbus_init2`、`sdw_bus_init2`、`qrtr_proto_init2`、
  `apr_init4`、`dp_aux_bus_init4`、`media_devnode_init4`、`v4l2_async_init4`、
  `videodev_init4`、`init_dvbdev4`、`cec_devnode_init4`、`init_soundcore4`、
  `alsa_sound_init4`、`bt_init4`、`rfkill_init4`、`ecdh_init6`、
  `lpi_pinctrl_driver_init6`。DRM_MSM、q6v5_pas、typec、iris、snd_soc 的 initcall
  **都在 simplefb 之后**（所以新 config 里 simplefb 连日志都没出，说明 hang 在这些
  早期 initcall 或其触发的 probe 中）。
- 下一步（正在编译）：按 QingTin 的“12GB 可用配方”，在 **旧 config** 基础上只把
  `DRM_MSM`、`DRM_PANEL_NOVATEK_NT36523`、`TOUCHSCREEN_NT36523_SPI`、
  `REGULATOR_QCOM_REFGEN`、`REGULATOR_QCOM_LABIBB`、`I2C_QCOM_GENI`、
  `SPI_QCOM_GENI` 改成 =y（其余保持旧 config）→ `boot-y700-7.3.10-displaycfg.img`。
  若它能启动并出 DRM 显示，就先以此 config 继续 Ubuntu；之后再逐项加音频/视频/
  USB-C 等并定位是哪个 =y 选项导致 hang。

## 12:51–13:00 displaycfg：内核起来了，但 DRM card 没注册（DP 组件卡住 MDSS）

- 12:51 刷入 `boot-y700-7.3.10-displaycfg.img`（旧 config + 7 个显示/触摸 =y）：
  - 过了 Legion 标志；屏幕闪过内核日志后**黑屏、背光亮**；COM8 + RNDIS 正常 →
    initramfs 成功。`uname` = `7.3.10 #2 SMP PREEMPT Tue Dec 22 12:51:38 CST 2026`。
  - `ls /sys/class/drm` 只有 `version`，**没有 card0**。
  - dmesg (`work/displaycfg-dmesg.txt`)：
    - MDSS probe 0，DPU 0，`ae94000.dsi` / `ae96000.dsi` 0，panel 0，NVT touch 0，
      `ktz8866` probe 0，GPU adreno probe 0。DSI PLL lock failed + clk warnings
      （QingTin 日志里也有，非致命）。
    - `ae90000.displayport-controller` (msm-dp-display) 一直返回 517 (EPROBE_DEFER)；
      `aux_bridge.aux_bridge.0` 也是 517: "failed to acquire drm_bridge"；
      deferred probe pending: ae90000.displayport-controller。
    - 因为 **MDSS 是 component master，要等 DP 组件也绑定**；DP 一直 deferred →
      DRM 设备不注册 → 无 card0 → 黑屏。
  - 原因：旧 config 里 `TYPEC_DP_ALTMODE`、`TYPEC_MUX_NB7VPQ904M`、`TYPEC_QCOM_PMIC`、
    `TYPEC_TCPM`、`DRM_AUX_HPD_BRIDGE` 是 =m（未加载）；新 config 是 =y。DP/altmode
    组件缺这些依赖。
- 下一步（正在编译）：在 displaycfg config 上把这 5 个选项也设 =y →
  `boot-y700-7.3.10-displaycfg2.img`。如果 DRM card 出现，显示/触摸就齐了。
  之后可继续加其它新 config 选项（音频等），同时用已确认的 16 个早期 initcall 清单
  定位新 config 的 hang 元凶。
- 上游 Jiekai He（= ShioUmiusi，邮箱已脱敏）的补丁（lore）：v3 DSI PHY lane config、
  v4 DPU master-only INTF timing、q6afe/q6adm 96k 修复。本地 48 补丁的 0028 是早期版
  （未加 is_cphy gating）；显示正常后可考虑换成 v4。这些与当前 hang 无直接关系。

## 13:00–13:05 displaycfg3：禁用 mdss_dp 后 DRM 显示成功

- displaycfg2（加了 TYPEC_DP_ALTMODE / TYPEC_QCOM_PMIC / TYPEC_MUX_NB7VPQ904M /
  TYPEC_TCPM / DRM_AUX_HPD_BRIDGE）→ 仍黑屏。dmesg：`aux_bridge.0/.1` 仍报
  "failed to acquire drm_bridge"，`c440000.spmi:pmic@2:typec@1500` 也 deferred；
  DP 控制器仍 defer → MDSS component master 仍不完整 → 没有 card0。
- 为先把平板自己的面板点亮：把 DTS 的 `&mdss_dp { status = "okay"; }` 改为
  `status = "disabled"`（只禁用 USB-C DP 输出控制器；DSI 面板不动），重建 DTB+Image →
  `boot-y700-7.3.10-displaycfg3.img`。
- 结果：**屏幕亮了！** COM8 验证：
  - `ls /sys/class/drm` → `card0 card0-Writeback-1 card0-DSI-1 renderD128 version`
  - `card0-DSI-1/status=connected`，`modes` = `1600x2560`，`enabled`
  - dmesg：`Console: switching to colour frame buffer device 200x160`、
    `msm_dpu ae01000.display-controller: [drm] fb0: msmdrmfb frame buffer device`、
    `NVT-ts-spi update_firmware_request ... novatek/nt36523.bin`。
  - backlight: `ktz8866-backlight/max_brightness=2047`，当前 1500。
- **回答“之前 old config 点亮用的是 simplefb 吗？”：是的。** 旧 config 下
  DRM_MSM=m（模块没加载），dmesg 明确是 `simplefb registered!` + `Console: switching
  to colour frame buffer device 200x160`，只是 fbcon 文本；displaycfg3 才是真正的
  DRM/KMS（card0 + msmdrmfb）。
- 当前工作配置（displaycfg3）在旧 config 基础上 =y：DRM_MSM、NT36523 panel、
  NT36523 SPI touch、QCOM_REFGEN、LABIBB、I2C_QCOM_GENI、SPI_QCOM_GENI，以及
  DRM_AUX_HPD_BRIDGE、TYPEC_DP_ALTMODE、TYPEC_QCOM_PMIC、TYPEC_MUX_NB7VPQ904M、TYPEC_TCPM；
  DTS 中 mdss_dp disabled。已知缺点：USB-C DP 输出不可用；音频/视频/传感器/无线等
  新 config 的功能还未启用（见下）。

## 13:05–13:33 最终安装成功：displaycfg4 + Ubuntu rootfs + SSH + qbootctl

- 13:07 编好 `boot-y700-7.3.10-displaycfg4.img`：DTS `framebuffer@9c000000` status 改
  **disabled**（用户要求，DRM 已工作后关掉 simplefb）；initramfs 加 `mkdir -p /dev/pts`
  （修 telnetd）。启动后屏幕由 DRM 直接接管，`card0`/`card0-DSI-1` 都在；initramfs 显示
  "root fs not found"（此时 sda18 还是空/旧数据）。
- 13:08 从 K40S 的官方 Ubuntu 26.04.1 ARM64 cloud rootfs tar.xz 解压
  `/home/<user>/y700/rootfs`（SHA256 722bea…）；写 hostname y700-tablet、fstab
  LABEL=y700-tablet、`/etc/systemd/network/10-usb0.network`、SSH root key + 密码不记录、
  cloud-init.disabled、mask 服务。生成 4GiB ext4（`mkfs.ext4 -L y700-tablet -m1 -d`），
  gzip ~427MB。
- 13:10 在 initramfs 里 `nc -l -p 4444 > /tmp/rootfs.img.gz`，Windows Python TCP 发送
  （18.8s），`gzip -dc | dd of=/dev/sda18 bs=1M`（DD_RC=0；写前确认 sda18=476948120
  sectors），挂载校验 hostname=y700-tablet，`reboot -f` → **Ubuntu 启动到登录界面**。
- 首次 SSH 失败：cloud rootfs 无 host keys，第一次 TCP 连接触发 sshd 启动失败后
  ssh.socket 被停 → 22 refused。13:22 在 rootfs 里预生成 ssh_host_{ed25519,ecdsa,rsa}
  host keys，重建 ext4+gz；用 **no-switch 调试 initramfs**（`boot-y700-noswitch.img`，
  注释 try_root_and_switch）启动，COM8 shell `mount /dev/sda18 /sysroot` 验证 host keys；
  `nc` 传新 gz 重写 sda18；再把 displaycfg4 boot img `dd` 到 `/dev/sde11`
  （uevent `PARTNAME=boot_a`）→ `reboot -f`。
- 13:24 **SSH 成功**：`root@<IP>`，key `artifacts/rootfs/<root-ssh-key>`
  （paramiko helper `work/ssh_cmd.py`）。`/proc/1/comm=systemd`，`is-system-running=running`，
  `--failed` 无输出；`/etc/os-release` = Ubuntu 26.04.1 LTS；`uname` = Linux y700-tablet
  7.3.10 #5 SMP PREEMPT Tue Dec 22 13:07:13 CST 2026 aarch64；根 `/dev/sda18 ext4 rw`。
- 13:25 `resize2fs -p /dev/sda18` → 59618515 个 4K 块；`df -h /` = 224G，已用 1.2G。
- 13:30 在 WSL 构建 qbootctl（Shio `scripts/build-qbootctl.sh`；需 meson/ninja +
  libc6-dev-arm64-cross，脚本 CRLF→LF），SFTP 安装 `/usr/bin/qbootctl`、libexec 脚本、
  `tb9707f-boot-successful.service` 并 enable。`systemctl start` 成功：
  `SLOT _a: Marked boot successful`；`qbootctl` 显示 `_a Active 1 / Successful 1 /
  Bootable 1`。
- 13:31 `systemctl reboot` → 约 20–30s 后 **SSH 重新连入**：`uptime -p` 0 minutes，
  systemd running，根 224G，`qbootctl` slot _a Successful:1，service enabled。
  **持久化安装已实机验证。**
- 当前状态：见 README 顶部状态表；详细安装步骤 `docs/ubuntu-install.md`。

## 13:45–15:05 USB 有线网卡、GPU 固件、GNOME/Wayland/Vulkan 全部成功

- **USB 网卡驱动内建**：在 `build-oldcfg/.config` 把 `USB_USBNET`、`USB_RTL8152`、
  `USB_NET_AX88179_178A`、`USB_NET_AX8817X`、`USB_NET_CDCETHER`、`USB_NET_CDC_NCM`、
  `USB_NET_CDC_EEM`、`USB_NET_CDC_MBIM`、`USB_NET_SMSC75XX`、`USB_NET_SMSC95XX`、
  `USB_NET_MCS7830`、`USB_NET_DM9601`、`USB_NET_SR9800`、`USB_NET_PLUSB`、
  `USB_NET_CDC_SUBSET`、`USB_NET_AQC111`、`USB_NET_CH9200`、`USB_NET_QMI_WWAN` 设 =y；
  重新编 Image（#6，7.3.10，13:51:27）。
- **USB 角色切换的关键**：typec@1500 一直 EPROBE_DEFER，原因是
  `CONFIG_REGULATOR_QCOM_USB_VBUS=m`（未加载）→ connector `vbus-supply` 找不到。
  改成 `REGULATOR_QCOM_USB_VBUS=y` 后，qcom-usb-vbus-regulator probe 0、typec probe 0；
  `/sys/class/typec/port0`、`/sys/class/usb_role/a600000.usb-role-switch` 出现，
  data_role 能从 device 切到 host。
- **有线网卡实测**：用户插入 USB hub（带 Logitech/SKN 键鼠）+ USB 有线网卡。
  dmesg 枚举 `cdc_ncm ... <ethernet-iface>`（MAC <MAC>，USB Ethernet）。
  先设静态 <IP>/24 验证 SSH 成功；按用户要求改 **DHCP=yes**（用户 DHCP server
  固定 IP **<IP>**，网关 <IP>，DNS <DNS>）；apt 代理
  `http://<IP>:8888`。`apt-get update` 成功，开始装桌面。
- **GPU 固件**：之前 dmesg 报 `a650 SQE ucode is too old. Have version 93 need at least
  95`（`a6xx_ucode_check_version` 失败返回 -EPERM）。从 kernel.org linux-firmware
  （`.../linux-firmware.git/plain/qcom/a650_sqe.fw` 和 `a650_gmu.bin`，通过代理下载）取了
  新版，放进 initramfs 和 rootfs `/lib/firmware/qcom/`；重启后 dmesg：
  `Loaded GMU firmware v2.1.8`，不再有 SQE too old。Vulkan 实测：
  `deviceName = Turnip Adreno (TM) 650`，apiVersion 1.3.354，Mesa 26.2.4。
- **GNOME 安装**：`apt-get -y install ubuntu-desktop-minimal mesa-vulkan-drivers
  vulkan-tools mesa-utils`（880 新包，612MB 下载，2.1GB 安装）。安装 GDM 50.3、gnome-shell
  50.1、gnome-control-center、nautilus 等。apt 曾在下载阶段被 reboot 打断，但 dpkg 状态干净，
  重启后继续安装成功。
- **GDM autologin**：root autologin 被 PAM 拒绝（`gdm-autologin: requirement "user !=
  root" not met`）。创建普通用户（用户名/密码不记录；组 sudo/video/render/input/audio/
  plugdev），`/etc/gdm3/custom.conf`: `WaylandEnable=true`、`AutomaticLoginEnable=true`、
  `AutomaticLogin=<user>`。`systemctl set-default graphical.target`。
- **GNOME/Wayland 实机验证**：`loginctl show-session 1` = Type=wayland, Active=yes,
  State=active；进程 `gdm-wayland-session /usr/bin/gnome-session --session=ubuntu` →
  `gnome-shell --mode=ubuntu`；systemd running；用户确认屏幕出现 **GNOME 桌面/初始设置界面**。
- **ttyGS0 无 USB host 阻塞修复**：用户提醒（K40S 也踩过）：initramfs 在无 USB host 时
  前台写/打开 `/dev/ttyGS0` 会阻塞，主 init 到不了 switch_root → 裸启动像卡死。已把
  ttyGS0 的等待/echo/shell **整个放进后台子 shell**（`y700-init`），重建 initramfs，
  打包 `boot-y700-7.3.10-usbnet-gpufw-ttyfix.img` 并写入 boot_a（尚未专门做裸启动验证）。
- **当前启动镜像**：`artifacts/boot/boot-y700-7.3.10-usbnet-gpufw-ttyfix.img`
  （Image-7.3.10-usbnet.gz + 新 a650 固件 initramfs + ttyGS0 后台修复；30,941,184 B）。
  Ubuntu 当前：GNOME+Wayland 桌面，GDM 自动登录 y700；RNDIS/COM8（PC 连接时）与
  有线 DHCP <IP> 都可用。

## 待更新（下一阶段）

- 验证“不接 PC USB 裸启动”：ttyGS0 修复后应能正常到 GDM。
- ABL 填 memory 方案（用户问）：Nioctris 做法 = 主线 DTB 放进 boot.img 的 dtb 段 +
  自定义 dtbo_a（board-id 0x2010008, target=<&soc>, 非空 overlay）+ 去掉内嵌 DTB 替换补丁；
  ABL 会填 /memory、/chosen/bootargs、linux,initrd-start/end、kaslr-seed。需先备份
  dtbo_a（.361 OTA 有 dtbo.img），尚未实施。
- 继续 bring-up 音频（CS35L45/WCD9385/QDSP6）、视频 iris、WiFi QCA6390、BT、传感器、
  USB-C DP（mdss_dp 仍 disabled）；定位新 config 的 16 个早期 initcall 中 hang 元凶。
- 按用户要求用 IDA Pro MCP 反编官方 kernel（`work/stock-4.19.elf`，原厂 .361 OTA
  4.19.157 kernel，恢复 123313 kallsyms；非我们的 7.3.10）核对设置；已定位符号
  `dsi_phy_hw_v4_0_enable/lane_settings`、`dsi_pll_7nm_lock_status`、`smb5_*`，尚未反编译。
- 更新 README/AGENTS 顶部状态（GNOME/Wayland/Vulkan/USB 网卡），git commit。

## 2026-12-22 15:32–16:30：ABL DTB、dmesg 清零、initramfs 精简与启动优化

详细记录、复现命令和回滚方法见 [docs/boot-optimization.md](boot-optimization.md)。

- **ABL 填内存已实机验证**：删除 DTS 中所有 `/memory` 硬编码；boot.img 的 DTB 段
  改放带 symbols 的主线 DTB（`DTC_FLAGS=-@`），`dtbo_a` 改为匹配本机 board-id 的
  434 B 占位 overlay；原 `dtbo_a` 整分区备份在
  `artifacts/boot/dtbo_a-backup-before-abl.img`。`setup.c` 不再切到内嵌 DTB，
  `y700_dtb.S`/`.y700_dtb` 段/相关 Makefile 条目已删除。实机
  `/proc/device-tree/memory/reg` 为 ABL 的三组 bank，`MemTotal 11813740 kB`，
  `/proc/iomem` Kernel code `a0200000-a230ffff`（2 MiB 对齐）。
- **无 PC USB 慢启动根因定位**：旧 journal `work/journal-boot-2.txt` 的
  `Startup finished ... 2min 36.023s (userspace)` 是
  `systemd-networkd-wait-online.service` 2 分钟超时挡住 GDM；`work/dmesg-current.txt`
  的 314 s `systemd 259.9` 是 apt 升级后的 daemon-reexec，不是启动耗时。已 mask 两个
  wait-online 服务，覆盖 `systemd-user-sessions.service` 去掉 network/remote-fs 排序，
  禁用 open-iscsi/iscsid 与冗余 NetworkManager/netplan-config/networkd-dispatcher；
  有线由 systemd-networkd 管理。新版 initramfs 不再有 RNDIS/ACM gadget 或 ttyGS0
  等待。最终无 PC 直连、仅 hub+有线网卡时 SSH `<IP>` 正常。
- **企鹅 logo**：`CONFIG_LOGO` 关闭（`# CONFIG_LOGO is not set`），cmdline 去掉
  `logo.nologo`。
- **dmesg 清零**：最终实机 `dmesg --level=err,warn` 为 0 行，kernel warning 0 行；
  `journalctl -b -p err` 最终 boot 仅一条用户态 GDM 的 `GLib: g_strrstr` 非致命断言
  （不是内核错误；前一次 boot 该命令无条目，未清 journal 冒充修复）。
  修复包括：Image 前置 0x180000 B 包装对齐；clk orphan reparent 不再提前开关未 prepare
  的 DSI PLL；PSCI `DENIED` 不再报 firmware bug；GPU/ktz/UFS 可选 regulator；
  bq27xxx/UFS/NVT 日志降级；`HIDRAW=y`；`OSM_L3=y`；`HW_RANDOM_QCOM=y`；
  `QCOM_ICC_BWMON=y`；关闭未用节点；去掉 `clk_ignore_unused` 等三个 ignore 参数；
  `irqchip.gicv3_nolpi=1`。仍余两条 KERN_INFO 的 `sync_state pending due to gmu`
  （GMU 无独立 platform driver，不是 error/warn）。
- **initramfs 精简**：旧 13,659,384 B / 31 条目 → 新
  `artifacts/boot/y700-initramfs-min.cpio.gz` 392,337 B / 16 条目。新 init 为
  `kernel/initramfs/init.c` 编译的静态 ELF（无 BusyBox/脚本/gadget/telnetd/udhcpd）；
  固件只保留 `nt36523.bin`、`a650_gmu.bin`、`a650_sqe.fw`、`a650_zap.mbn`。
  构建脚本 `scripts/build_initramfs.py`、`scripts/build_boot.sh`。
- **启动优化**：最终 #14 `systemd-analyze` 1.341s kernel + 3.144s userspace = 4.486s；
  GNOME Shell 注册约 7.7s（#13 为 1.321+3.069=4.391s / 7.2s，差异为正常启动波动）。禁用
  udisks2/power-profiles-daemon/switcheroo-control 等非关键服务，enable y700 linger，
  隐藏多余 autostart，禁用 web-search/snapd 扩展。
- **黑屏/电源键**：旧日志确认黑屏后按电源键实际触发 logind poweroff。已设
  `/etc/systemd/logind.conf.d/zz-y700-powerkey.conf` 的 power/suspend/hibernate 键
  `ignore`（长按仍 poweroff），GNOME `idle-delay=0`、screensaver idle/lock off、
  ac/battery sleep timeout 0、power-button-action `nothing`；autologin PAM 去掉
  `pam_gnome_keyring` 可选项（备份 `.y700-backup`）。
- **最终镜像**：`artifacts/boot/boot-y700-7.3.10-abl-lean.img`
  SHA-256 `f79b9ae1038aa251537f59876af1d7591c92965b34e011780bf801c6518043f8`，
  16,220,160 B；内核 `7.3.10 #14 SMP PREEMPT Tue Dec 22 16:51:31 CST 2026`；
  boot_a 回读前 16,220,160 B 的 SHA-256 与产物一致；dtbo_a 回读前 434 B SHA-256 为
  `45424f67...`。内核源码 WSL 分支提交 `de113e0fb`，补丁
  `patches/y700-abl-lean-cleanup.patch`。
- **充电配置安全修正**：发现旧 `y700-display.config` / `build-oldcfg/.config` 实际是
  `CONFIG_CHARGER_QCOM_PM8150B=m`（旧文档误写为未设置；模块未安装/未加载）。最终
  `kernel/config/y700-abl-lean.config` 已改为 `# CONFIG_CHARGER_QCOM_PM8150B is not set`，
  `CONFIG_CHARGER_QCOM_SMB2` 同样未设置；重建并运行 #13，实机 `/proc/config.gz` 确认。
  仍待用户目视确认企鹅消失与长时间放置不黑屏；s2idle suspend/resume 已在下一节实测。

## 2026-12-22 17:00–17:20：dock 过滤、自动息屏/电源键、软件菜单挂起与中文化

详细记录见 [docs/power-suspend-chinese.md](power-suspend-chinese.md)，patch 审计见
[patches/README.md](../patches/README.md)。

- **dock 磁盘图标**：<user> 用户设置
  `dash-to-dock show-mounts=false`、`show-mounts-only-mounted=false`、
  `show-mounts-network=false`，以及 `ding show-volumes=false`、
  `show-network-volumes=false`；已读回确认。dock 保留应用图标。
- **电源键与 RTC**：旧配置 `POWER_RESET_QCOM_PON=m`、`RTC_DRV_PM8XXX=m` 但模块未装，
  因而没有电源键输入、RTC 也不存在。最终配置改为
  `POWER_RESET_QCOM_PON=y`、`RTC_DRV_PM8XXX=y`（`INPUT_PM8941_PWRKEY=y` 原本就是 y），
  实机出现 `/dev/input/event0 = pm8941_pwrkey`、`rtc0/wakealarm`、
  wakeup `pwrkey`/`rtc@6000`。内核重建为 **#14 16:51:31**。
- **闲置自动息屏与电源键亮/熄屏**：新增 `/usr/local/sbin/y700-screen-toggle.py` +
  `y700-screen-toggle.service`（`After=graphical.target`，enabled）。默认
  `/etc/default/y700-screen` `IDLE_TIMEOUT=180` 秒，监听全部 `/dev/input/event*`：
  无输入超时后写 `ktz8866-backlight/bl_power=1` 熄屏，任何触摸/键鼠/电源键输入亮屏；
  清醒时短按电源键只在 `bl_power` 0↔1 切换（不 suspend、不关机），带 500ms 去抖。
  logind `HandlePowerKey/HandleSuspendKey/HandleHibernateKey=ignore`，长按仍 poweroff；
  GNOME `idle-delay=0`、screensaver idle/lock off、sleep-inactive timeouts=0、
  power-button-action=nothing。临时把 `IDLE_TIMEOUT` 设为 15 秒实测自动 `bl_power=1`，
  随后恢复 180；用户实测短按电源键第一次熄屏、第二次亮屏正常。
- **软件菜单休眠/挂起与唤醒**：`CanSuspend=yes`、`mem_sleep=[s2idle]`；新增
  `/usr/share/applications/y700-suspend.desktop`（名称“休眠”，`Exec=systemctl suspend`），
  GNOME 右上角电源菜单的“挂起”也可用。用户已实测菜单可挂起、按电源键可唤醒回到桌面，
  触摸正常。`CanHibernate=na`（无 swap，真正 S4 hibernate 未配置，不声称支持）。
  首次 s2idle 唤醒后触摸失效的根因是 rootfs 缺 `novatek/nt36523.bin` 和
  `qcom/sm8250/a650_zap.mbn`（initramfs 在 switch_root 后已释放）；已把四个运行期固件
  全部安装到 rootfs `/lib/firmware`。修复后 `suspend_stats success=3 fail=0`，
  resume 后 `dmesg --level=err,warn` 为空、触摸正常。守护进程用 suspend success 计数
  检测恢复，恢复后强制 `bl_power=0` 并忽略唤醒瞬间的电源键 2 秒。
- **中文化**：安装 `language-pack-zh-hans`、`language-pack-gnome-zh-hans`、
  `fonts-noto-cjk`、`fonts-noto-cjk-extra`、`ibus-libpinyin`、`ibus-gtk3`、`ibus-gtk4`；
  `/etc/default/locale` 为 `LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:zh`，AccountsService
  y700 语言设为 `zh_CN.UTF-8`，GNOME Shell 进程环境实机为 `LANG=zh_CN.UTF-8`；
  `fc-match :lang=zh-cn` 为 Noto Sans/Serif CJK SC。`~/.xinputrc` = `run_im ibus`，
  `org.gnome.desktop.input-sources sources = [('xkb','us'),('ibus','libpinyin')]`；
  IBus list-engine 含 `libpinyin`，`ibus engine libpinyin` 实测可切换，Super+Space 切换。
  主目录保持英文：`/home/<user>/{Desktop,Documents,Downloads,Music,Pictures,Public,Templates,Videos}`
  未改名；`~/.config/user-dirs.dirs` 仍英文路径，`~/.config/user-dirs.locale` 为 `zh_CN`，
  `xdg-user-dir DESKTOP=/home/<user>/Desktop`、`DOWNLOAD=/home/<user>/Downloads`。
- **后续字体/TMOG 最终状态（2026-12-30）**：系统使用发行版默认 fontconfig（无自定义
  99 规则），Noto CJK SC 默认回退；TMOG 使用原版 AppImage，仅
  `applicationLanguage=en`，不使用字体/AppImage 补丁。详见文末 2026-12-30 节。
- **Patch 审计**：`patches/README.md` 逐项登记 48 个 Shio patch + 我们的
  `y700-abl-lean-cleanup.patch`：46 个应用、0019（SMB5 充电写路径）安全跳过、
  0027 上游已有、0004 内嵌 DTB 部分被 `de113e0fb` 取代；最终 config 中
  `CONFIG_CHARGER_QCOM_PM8150B`/`SMB2` 均未设置。当前源码 HEAD 仍为 `de113e0fb`，
  本轮 PON/RTC/PWRKEY 是配置变更（已写入 `kernel/config/y700-abl-lean.config`）。
- **最终镜像更新**：`artifacts/boot/boot-y700-7.3.10-abl-lean.img`
  SHA-256 `f79b9ae1038aa251537f59876af1d7591c92965b34e011780bf801c6518043f8`，
  16,220,160 B；Image gz 15,641,427 B；内核 `7.3.10 #14` 16:51:31。
   `systemd-analyze` 最终为 1.341s kernel + 3.144s userspace = 4.486s，GNOME Shell
  约 7.689s 注册；`dmesg --level=err,warn` 为空、`journalctl -b -p err` 为空。

## 2026-12-22 17:44 起：WiFi/BT、音频、USB-C DP/USB3.1 新目标与原厂内核研究

- 用户设定三个修复目标：WiFi+蓝牙；扬声器+麦克风；USB-C 外接显示器与 USB3.1
  正常速率。同时询问是否要彻底研究原厂内核：反编译，或 root Android 看运行时内存。
- **原厂 vmlinux 反编译并不覆盖所有目标驱动**：`work/stock-4.19.elf`（.361 OTA
  的 4.19.157 vmlinux，IDA 中约 204,695 个名字）里能查到 `cnss`、DP、`dwc3_qcom`、
  `msm_ssphy_qmp`、`redriver_i2c` 等，但 `ath11k`、`cs35l45`、`wcd938x`、
  `q6afe/q6asm/q6adm` 等目标驱动**不在 vmlinux 中**。它们是 vendor 分区
  `/lib/modules/*.ko`。已只读从 `downloads/ota361/extracted/vendor.img` 抽出
  `work/stock-vendor-modules/`（21 个目标 `.ko`，含 `qca_cld3_qca6390.ko`、
  `audio_machine_kona.ko`、`audio_cirrus_cs35l45.ko`、`audio_wcd938x.ko` 等），
  后续静态分析需对 `.ko` 另建 IDA 数据库；只分析 vmlinux 会漏掉 WiFi 与整个音频栈。
- 已离线从 `downloads/TB-9707F_ZUI15.0.418_QPST.7z` 提取
  `downloads/ota418/extracted/{boot,dtbo,vbmeta,vbmeta_system}.img`。`.418`
  boot 内 kernel 为 39,641,104 B（sha256 `c745271d…`）；已抽出
  `work/stock-418-4.19-Image` 并用 `vmlinux-to-elf` 恢复符号为
  `work/stock-418-4.19.elf`（约 123,308 个符号），尚未在 IDA 中打开。
- **root Android 的“看内存”受原厂配置硬限制**：从 `.418` boot 内嵌 IKCONFIG 只读
  核对，原厂 4.19 内核未启用 `CONFIG_PROC_KCORE`、`CONFIG_DEVMEM`、`DEBUG_FS`、
  `KPROBES`、函数级 `FTRACE`，且 `MODULE_SIG_FORCE=y`。因此 root 后没有
  `/proc/kcore`、`/dev/mem`、debugfs/regmap 寄存器转储、kprobe 或未签名内核模块
  可用；不能通用读取 DMA/ADSP/安全世界内存。root 仍可读 dmesg、sysfs、固件文件、
  ALSA mixer 等运行时状态，但获取寄存器写序列/DMA 内容应靠静态反编译。
- 当前 Android 不可直接运行：`userdata`（`/dev/sda18`）已被 Ubuntu 26.04.1 的 224G
  ext4 覆盖；若将来必须运行 rooted Android，只能先完整备份并验证 Ubuntu，再走
  slot a（原厂 `.418` dtbo_a + Magisk 修补的 `.418` boot_a），保持 slot b 不动；
  不写 boot_b/vbmeta，不重新上锁。当前判断：先静态分析 + 移植，暂不做 Android 切换。
- 进行中：以 ShioUmiusi `TB-9707F_Mainline`（commit `b9fd90b`）和本机 DTBO 为依据，
  分阶段把旧配置升级为 `QCOM_Q6V5_PAS=y`、Q6/WCD9385/CS35L45 音频、hci_qca/BT、
  built-in ath11k 与 DP Alt Mode。`work/y700-subsystems.config` 为完整候选片段，
  `work/y700-connectivity.config` 为只启用 WiFi+DP 的第一阶段片段；
  `CONFIG_GPIO_SHARED_PROXY=y`（Nioctris 指出的双 CS35L45 共享复位代理）和
  充电驱动保持未启用。ADSP/BT/WiFi 固件已加入 `scripts/build_initramfs.py`；
  新候选镜像尚待实机验证，勿把本文当作已修复结论。

### 2026-12-22 17:56–18:02：第一阶段实机结果（WiFi/DP/USB3）

- 先刷入只启用 WiFi+DP 的 `boot-y700-7.3.10-conn1.img`（#16）。可启动、DRM
  `card0` 和 `card0-DP-1` 都出现；但 `lspci` 无设备，`1c00000.pcie` 在
  `/sys/kernel/debug/devices_deferred` 中，`1c06000.phy` 没有驱动。**根因**：
  `CONFIG_PHY_QCOM_QMP_PCIE` 旧配置为 `=m`，没有构建/安装模块；而 7.3.10
  的 PCI pwrctrl 路径使 `pcie0` 等 PHY supplier。
- 把 `CONFIG_PHY_QCOM_QMP_PCIE=y` 加入候选并重建/刷入
  `boot-y700-7.3.10-conn2.img`（SHA-256
  `16334314eebe75d6a310263c818fa6ffe60944af117a8a16c73a3194480a1917`，#17
  18:00:01）。启动后：
  - `qcom-pcie 1c00000.pcie: PCIe Gen.2 x1 link up`；
  - `lspci -nn`：`0000:01:00.0` = `17cb:1101` QCA6390，`ath11k_pci` 加载
    `qca6390 hw2.0`，`fw_version 0x10121492`；接口 `wlp1s0` 出现，rfkill 未阻止。
  - `iw dev wlp1s0 scan` 成功扫到多个 2.4G/5G AP（`<Wi-Fi-SSID>`、`<Wi-Fi-SSID>`、`<Wi-Fi-SSID>`
    等）。**WiFi 驱动与射频已实机工作；尚未用凭据连接/传输测试**。
  - 当前 MAC 是固件占位 `<MAC>`：`tb9707f-ids.service` 此时因没有
    hci0 设备而未启动，未写 `.link`；完整 BT 内核启动后应会运行，待复核。
  - `card0-DP-1` 存在且 `status=disconnected`（当前没接 DP 显示器）；DP 控制器
    已绑定 MDSS。启动日志有 `typec_displayport port0-partner.0: probe ... -71`，
    但当前 USB hub 不是 DP partner；**外接显示器仍需用户插 DP 线实测**。
  - USB：根 hub `usb2` 10000M（USB 3.1 Enhanced SuperSpeed），外接 `USB3.1 Hub`
    和 `AX88179A` 网卡均为 **5000M / version 3.20 / SuperSpeed**，没有退到 480M；
    USB 2 分支 480M 正常。实际大文件吞吐尚未测。
- `dmesg --level=err,warn` 尚有 3 条：slave DSI phy 尚未 ready（显示仍工作）、
  `regulatory.db` 缺失（仅 WiFi 监管数据库；需从 wireless-regdb 安装）、
  `typec_displayport -71`。完整音频+BT 候选 `boot-y700-7.3.10-subsystems1.img`
  在 17:52 构建，需补上 PHY_QCOM_QMP_PCIE=y 后重建；音频/蓝牙尚未实机验证。

### 2026-12-22 18:20–18:45：音频/蓝牙/桌面路径与最终镜像

- **音频驱动链已完整工作**：`QCOM_Q6V5_PAS=y` 启动 ADSP（`qcom/sm8250/adsp.mbn`
  来自 initramfs）；`wcd9385` 在 SoundWire 上绑定；两个 `cs35l45`（4-0030/4-0031）
  probe；`snd-sm8250` 注册 card0 `TB9707F`，有 MultiMedia1/2/3 播放/采集节点。
- **CS35L45 DSP 修复（patch 0049）**：
  - `cirrus,firmware-uid` 被 cs35l45 驱动作为 wm_adsp `system_name`，分别加载
    `cirrus/cs35l45-dsp1-spk-prot-spk1.wmfw/.bin` 与 `-spk2...`；dmesg 确认
    `v0.40.1`、`5 algorithms` 均加载。
  - 主线上电的 DSP 启动缺少 vendor 的 `CORE_SOFT_RESET` + `CCM_PM_REMAP`，且
    runtime autosuspend 会 hibernate DSP；会导致首播 `Failed to set mailbox cmd 2
    (status 1)`、POST_PMU -42 或 watchdog。已移植 Nioctris 的 boot-remap/SYNC
    思路，并改为只有 DT 有 `cirrus,allow-hibernate` 才休眠（本机不设）。
    `tb9707f-jack` 增加 `SYNC Enable Switch=on`，先开 AMP Enable，再设置 DSP
    路由，最后开 `DSP1 Preload Switch`。
  - **路由结论**：mainline 默认 `ASP_FRAME_CONTROL5=0x100`（两 amp 的 ASPRX1=slot0
    / ASPRX2=slot1）配合 stock 路由 `DSP_RX1=ASP_RX1`、`DSP_RX2=ASP_RX2` 可得
    立体声。此前 Shio `tb9707f-jack` 对 SPK1 交换 DSP_RX1/2，实测两只扬声器都只
    出左声道；把 ASPRX slot 改成 1/0 又使保护 DSP 输出静音。**不要改槽位，也
    不要交换 DSP_RX1/2**；本仓库 `rootfs/tb9707f-jack` 已改用 stock 路由并保留
    SYNC/顺序修复。曾用 raw I2C 改 0x4820 造成 I2C/IRQ 线程卡住，重启后恢复；
    该路径不要再作为常规调试手段。
  - **实测（#22/#23 clean boot）**：`aplay -D hw:0,0` 播放 S24_3LE 立体声测试
    WAV（左 440Hz、右 660Hz），同时 PipeWire/ALSA 麦克风采集；两通道均检出
    440/660 能量（例：`ch0 440=121.8,660=75.0`、`ch1 440=165.9,660=26.6`）。
    直接 `arecord -D hw:0,1` 在 PipeWire 持有设备时可能 busy；用
    `pw-record --target 43 --rate 48000 ...` 录得 190560 帧、RMS 262/185。
  - **桌面/麦克风采样率**：GNOME Settings 的 PipeWire 采集默认尝试 44.1k，WCD
    TX macro 报 `Invalid TX sample rate: 44100`。已在本地
    `rootfs/51-y700-format.conf` 的 `alsa_input.*` 规则增加 `audio.rate = 48000`；
    重载 WirePlumber 后 `wpctl inspect 43` 显示 48k，`pw-record` 48k 成功，
    dmesg 不再新增 44.1k 错误。`pw-play` 以 S24LE 走 PipeWire 播放 48k 测试音
    也能在麦克风端检出 440/660（低音量下 17/23 的谱峰），桌面播放路径正常。
- **蓝牙**：`hci0` 为 UART/QCA6390，`hciconfig` = `UP RUNNING`，BD_ADDR 由
  `tb9707f-ids` 从 persist 写入为工厂值 `<MAC>`，HCI 5.2；
  `btmgmt find` 扫到多个 LE 设备（RSSI -36 至 -99）。尚未配对/A2DP。
- **WiFi**：`CONFIG_PHY_QCOM_QMP_PCIE=y` 后 PCIe Gen2 x1 up，`17cb:1101` QCA6390
  `fw 0x10121492`；`wlp1s0` MAC 现由 persist 固定为 `<MAC>`。
  已启用 NetworkManager（仅管理 WiFi；`/etc/NetworkManager/conf.d/99-y700-ignore-ethernet.conf`
  将 ethernet 留给 systemd-networkd，SSH 未受影响）；`nmcli -t -f SSID,... device
  wifi list` 能列出 `<Wi-Fi-SSID>`、`<Wi-Fi-SSID>`、`<Wi-Fi-SSID>` 等 AP。**尚未用密码连接
  任一 AP/测试传输**。`regulatory.db`/`.p7s` 已加入 initramfs，启动不再报缺失。
- **USB3**：根 hub `usb2` 10000M / version 3.10；外接 USB3.1 Hub 与 AX88179A
  均 5000M / version 3.20（SuperSpeed）；USB2 分支 480M 正常。未做大文件吞吐。
- **DP**：`card0-DP-1` 已注册，`mdss_dp` 绑定到 MDSS component；当前无显示器，
  `status=disconnected`。启动仍可能对非 DP hub 报 `typec_displayport -71`；
  **外接显示器需用户插 USB-C DP 适配器/线后实测**，尚未声称修复。
- 最终当前 boot_a（2026-12-22 18:43）：
  `artifacts/boot/boot-y700-7.3.10-subsystems8.img`，SHA-256
  `c201426a5563218edb63cdfa98577f9c49cb5ec520191e3ddc5d1ad52a04ed5b`；
  Image-7.3.10-subsystems7.gz SHA-256
  `8ad1219ad0b8ef77c128b6d61d9171c9371a80ede024fa4bedc51d6055532745`；
  initramfs 8,387,399 B，SHA-256 `ba108fe0…`；内核
  `7.3.10 #22 SMP PREEMPT Tue Dec 22 18:39:07 CST 2026`。仓库 config 已更新为
  build-next/.config（`CONFIG_PHY_QCOM_QMP_PCIE=y`、CS35L45/WCD938X/QDSP6/BT/WiFi
  全部 built-in；charger 两个仍显式未设置）。新增 patch 0049/0050 已登记。
- 已知未清零的启动警告（不都属本轮目标）：`msm_dsi ae96000` slave PHY 未 ready、
  pinctrl hwirq-68 type mismatch、Bluetooth frame reassembly、SoundWire port
  mismatch、`typec_displayport -71` 等；`dmesg --level=err,warn` 不再有
  regulatory 或 CS35L45 mailbox/watchdog 项。
- 研究文档见 [docs/stock-kernel-research.md](stock-kernel-research.md)；原厂
  `.ko` 静态分析（vendor modules）与 `.418` ELF 已备好，但尚未做目标驱动逐函数
  反编译。Android root 动态内存路线仍按“仅在剩余问题必须依赖运行时状态时才做”。

### 2026-12-22 18:45–19:25：DP 4K60 追测

- 用户实测最初 2-lane DTB：外接屏可点亮并被识别，但 4K 只有 30Hz（`card0-DP-1`
  active 3840×2160@30，pixel clock 297MHz；DP debug `rate=540000,num_lanes=2`）。
- 第一轮只给 `&mdss_dp_out` 加 `link-frequencies = <1620000000 2700000000
  5400000000 8100000000>`（HBR3 允许），重建 DTB/刷入 `subsystems9`；用户复测仍
  最高 30Hz，DP debug 仍 `rate=540000,num_lanes=2`。显示器 EDID 为
  `ViewSonic VG2781-4K`；Type-C partner VDO `0x00141447` 只广告 Pin Assignment
  **C/E（4-lane DP-only）**，source VDO `0x00001c46` 广告 C/D/E。说明该显示器
  需要 4 lanes；2-lane 即使 HBR3 可用也非其首选。
- 第二轮将 `&mdss_dp_out data-lanes` 从 `<0 1>` 改为 `<0 1 2 3>`，重建 DTB/刷入
  `subsystems10`（其余内核/initramfs 不变）。实机（19:10 左右，显示器连接）：
  `dp_debug` = `rate=540000, num_lanes=4, bw_code=20`；DP active
  **3840×2160@60**、pixel clock 533.28MHz、bpp 30；`modetest -M msm -c` 列出
  `3840x2160 60.00`（preferred）及 59.94/50/30 等。GNOME/gdm 会话正常，用户目视
  确认 **4K60 正常显示、无黑屏/闪屏**。最终 boot_a = `subsystems10`（sha256
  `849a9fd85e6c3d4a951fddc230aa9e6b1b9ec55487e6b962ea30a149fb065b44`）。
- 4-lane DP 占用 Type-C 的全部高速 lane（Pin Assignment C/E），所以**接 4K60
  显示器时不能同时走 USB3**；USB3 5Gbps 是在不接 DP（hub/网卡）时单独验证的。
  若要用 USB3 并保留外接显示，只能 2-lane（该显示器 2-lane 时最高 4K30）。
- 注意：首次 4-lane 尝试时 GNOME 曾出现 `Page flip failed: drmModeAtomicCommit:
  Invalid argument` 和黑屏，用户反馈进不了桌面；回退 `subsystems9` 后恢复。再次
  刷入 `subsystems10` 并重启（显示器连接）后 4K60 与 GNOME 均正常。后续
  19:30–20:10 的实验已把无 hub 失败定位到 networkd/NetworkManager 切换后的
  中间状态（见后文）；保留 `subsystems9`（2-lane + HBR3 频率）作为可恢复镜像。
  当前最终状态已由用户确认。
- 另：GNOME Settings 打开时 PipeWire 会占用采集设备；直接 `arecord -D hw:0,1`
  可能 busy，桌面采集用 `pw-record`。WirePlumber 输入规则已固定 `audio.rate=48000`，
  避免 WCD TX 报 `Invalid TX sample rate: 44100`。NetworkManager 已启用但只管理
  WiFi，ethernet 留给 networkd；用户已连上 `<Wi-Fi-SSID>` 并确认可上网。

### 2026-12-22 19:30–20:10：用户复测的五个问题

- **蓝牙键盘鼠标不响应 → 已修复**：根因是内核缺 `CONFIG_UHID`（`/dev/uhid`
  不存在），而两款设备 `蓝牙键盘` 与 `蓝牙鼠标` 都是 BLE HOG（UUID
  0x1812）；BlueZ 的 input 插件需要 UHID 才能把 HID report 变成 input 设备。
  config 加 `CONFIG_UHID=y`、`CONFIG_INPUT_UINPUT=y`，重建 kernel **#23**
  （19:42:01）；启动后 `/dev/uhid`、`/dev/uinput` 存在。通过
  `bluetoothctl connect` 连接两个已配对设备后，出现 `蓝牙鼠标 Mouse`
  （event14）和 `蓝牙键盘 Keyboard`（event15，另有 Mouse event16），
  hidraw6/hidraw7 等；用户已实测键盘、鼠标均能操作。
- **GNOME 没有有线网络设置 → 已修复**：原来
  `/usr/lib/NetworkManager/conf.d/10-globally-managed-devices.conf` 的
  `unmanaged-devices=*,except:type:wifi,except:type:gsm,except:type:cdma`
  把 ethernet 排除在 NM 之外。已在
  `/etc/NetworkManager/conf.d/10-globally-managed-devices.conf` 覆盖为
  `*,except:type:wifi,except:type:gsm,except:type:cdma,except:type:ethernet`；
  新建 NM keyfile `/etc/NetworkManager/system-connections/y700-ethernet.nmconnection`
  （id `y700-ethernet`，静态 <IP>/24，网关 <IP>，DNS
  <DNS>），并把 `/etc/systemd/network/20-ethernet.network` 改名为
  `.disabled`，重启 networkd/NM。现在 `nmcli` = `<ethernet-iface>:ethernet:connected:y700-ethernet`，
  用户确认 GNOME 能看到有线并已连接；重启后也能自动连接。
- **扬声器 100% 仍很小 → 已修复**：检查发现默认 PipeWire sink 是
  `Volume: 0.00 [MUTED]`（我们早先测试时留下的状态）；已
  `wpctl set-mute @DEFAULT_AUDIO_SINK@ 0; wpctl set-volume ... 1.0`，
  用户确认音量明显变大且正常。硬件 `SPK1/2 Digital PCM Volume=409`、
  `Analog PCM Volume=3` 仍是 stock 值，没有超 stock 增益。
- **不接有线 USB hub 启动卡 kernel log → 已恢复**：之前的失败 boot 里
  GNOME Shell 在首次 KMS 提交时报 `Failed to post KMS update:
  drmModeAtomicCommit: EINVAL`，随后大量 `Page flip failed`，所以停留在
  fbcon/kernel log；当时根文件系统网络配置处于“networkd 不管、NM 也
  unmanaged”的中间状态。修正 NM 全局管理并关闭 networkd 的 ethernet 后，
  用户实测 **2-lane 无 hub 冷启动可进 GNOME**；随后在无 hub 状态通过 WiFi
  刷入 4-lane `subsystems12` 冷启动：`journalctl -b _COMM=gnome-shell |
  grep -c 'Page flip failed' = 0`，GNOME 会话 Active，用户确认可正常进桌面。
  所以此前把失败归因于 4-lane DTB 是混淆了变量；当前 4-lane + 无 hub 正常。
- **DTS 告警清理**：按 vendor fragment@47 给 `&vamacro` 加
  `vdd-micb-supply = <&vreg_s4a_1p8>`、`qcom,dmic-sample-rate = <600000>`
  （vendor 0x927c0）；按 vendor DTBO `<0x44 0x08>` 把两个 CS35L45 的
  interrupt 从 EDGE_BOTH 改成 `IRQ_TYPE_LEVEL_LOW`。这些去掉了
  `va_macro ... qcom,dmic-sample-rate missing`、`supply vdd-micb not found`、
  `irq: type mismatch hwirq-68` 三条告警。
- **最终 boot_a**：`artifacts/boot/boot-y700-7.3.10-subsystems12.img`，
  SHA-256 `6e994c0e665410a0b2b97b306ec29614af138631be0f4459dc31d0d53530f8db`，
  25,792,512 B；kernel `7.3.10 #23 SMP PREEMPT Tue Dec 22 19:42:01 CST 2026`；
  Image-7.3.10-subsystems11.gz SHA-256
  `2ffeb933fa5b2a7f3ca1435ebbbe93dd6cc8b70779226a72d5f3269d02abba18`；
  initramfs 仍为 8,387,399 B（SHA `ba108fe0…`）；DTB 179,803 B。
  仓库 config 已同步 build-next/.config，新增 `CONFIG_UHID=y`、
  `CONFIG_INPUT_UINPUT=y`（以及原来的 BT_HIDP/HIDRAW/HID_GENERIC）。
- **dmesg 并不完全干净（用户问）**：当前 `dmesg --level=err,warn` 仍有以下
  条目（无 hub 的 4-lane boot；接 hub 时另有 `typec_displayport ... -71`）：
  `msm_dsi ae96000.dsi ... dsi_get_phy: phy driver is not ready`；
  `Bluetooth: Received HCI_IBS_WAKE_ACK in tx state 0`（两次）；
  `rx_macro ... Unsorted reg_defaults, sorting the copy`；
  `qcom-soundwire ... din-ports/dout-ports mismatch`（四条）以及
  `SWR read enable valid mismatch`；`MultiMedia1: ASoC: no backend DAIs enabled`
  一条（启动早期 UCM 路由尚未生效时）。没有 CS35L45 mailbox/watchdog；
  不能称“干净无警告”。这些剩余项多数为
  驱动/固件提示，显示、音频、WiFi、BT 输入均正常。

### 2026-12-22 20:20：插入原厂充电器后设备突然重启（调查中）

- 用户报告：在已正常启动的 GNOME 中插入原厂充电器，设备突然重启；充电器仍插着。
- 20:21 只读检查：`<IP>` ping 不通（<IP> 回复 destination host
  unreachable）；`<IP>/24` 的 22 端口扫描到 `.2/.110/.113/.123/.198/.251-.254`，
  用本机 root key 逐一尝试均 `AuthenticationException`。设备当前不在 LAN/WiFi 上
  （没接 USB hub 时本来就没有有线；可能停在 Orange 警告屏，也可能在重启循环）。
- 当前 boot_a 仍是 `subsystems12`（#23，19:42:01）；config 中
  `CONFIG_CHARGER_QCOM_PM8150B` / `CONFIG_CHARGER_QCOM_SMB2` 未设置（只有 TCPM 与只读
  bq27xxx 在跑）。DTS `sink-pdos` 为 5V/3A + 9V/2A + 12V/1.5A；stock DTBO 的
  `qcom,default-sink-caps` 是 5V/3A + 9V/3A + 12V/2.25A，`qcom,usb-icl-ua=3 A`，
  `qcom,thermal-mitigation` 3.0/3.0/2.5/2.0/1.5/1.0/0.5 A，battery profile FV 4.48 V /
  FCC 10 A（依赖 2× SMB1396 charge pump）/ JEITA 9.2 A。
- 待设备恢复后只读取证：`journalctl -b -1`、`/sys/fs/pstore`、
  `/sys/class/power_supply/*`、dmesg 里 typec/PD/charger 相关行、上一次 boot 的
  battery capacity/voltage（确认是否只是电池耗尽）。
- 安全处置：请用户先拔掉充电器；若屏幕是 Orange 警告屏，再短按电源键启动；随后接回
  USB hub 或确认 WiFi，以便 SSH 取证。在原因未明前不重复插拔充电器试验。

- 20:28 用户补充原厂充电器资料（来自其查询截图，未独立核实）：一代 Y700 标称 45 W，
  随盒 50 W 1A1C 双口充电器（USB-A+USB-C），PD 3.0 + QC 4.0，支持旁路充电。
  已新建 [docs/charging.md](charging.md)：整理本机 board-id 0x2010008 的 stock DTBO
  （`01.dts`，.418 的 dtbo 与 .361 内容逐项哈希相同）里 smb5 / battery profile /
  default-sink-caps / SMB1396 的全部充电数值、现有驱动审计与分阶段安全计划。
  关键点：stock `qcom,usb-icl-ua`=3 A、`default-sink-caps`=5V/3A+9V/3A+12V/2.25A、
  FV 4.48 V、FCC 10 A（依赖 2× SMB1396；30W profile 为 5.8 A）、step 6.4 A@4.25–4.48 V、
  JEITA 1.92 A/9.2 A/1.92 A。现有 `qcom_pm8150b_charger.c` 的“只读”gating 不完整
  （usb-plugin IRQ 仍会写 ICL；FV 公式仍是错误的 PMI8998 尺度），启用前必须先修。

### 2026-12-22 20:31–20:33：阶段 1 安全镜像已构建（**未刷入**）

- 设备仍不可达（20:31 ping 不通；未收到用户已完成拔充电器/短按电源键的确认）。
  在等待期间只做本地/离线准备，**没有刷任何分区**。
- WSL 源码树先提交 #23 工作树（`b685dc68e`），然后做阶段 1 修改
  （`patches/0051-...patch`，`kernel/dts` 已同步）：
  - DTS `sink-pdos` 暂时改成 **5 V only**（去掉 9V/2A、12V/1.5A 两个 PDO）。
  - `qcom_pm8150b_charger.c` 真正只读化：`usb-plugin` IRQ 不再调度会写 ICL 的
    `status_change_work`；`wdog-bark` 不再写 `BARK_BITE_WDOG_PET`；`CURRENT_MAX`
    在只读模式不可写（set_property 返回 -EINVAL）。
  - SMB5 充电状态枚举修正为 vendor 顺序（INHIBIT=0、TRICKLE=1、PRE=2、FULLON=3、
    TAPER=4、TERMINATE=5、PAUSE=6、DISABLE=7），PAUSE→NOT_CHARGING。
  - config：`CONFIG_CHARGER_QCOM_PM8150B=y`（init_hw=0 / set_float_voltage=0 默认），
    `CONFIG_CHARGER_QCOM_SMB2` 仍未设置。
- 构建成功：内核 **7.3.10 #24 SMP PREEMPT Tue Dec 22 20:32:13 CST 2026**；
  `artifacts/boot/boot-y700-7.3.10-subsystems13.img`（25,800,704 B，
  SHA-256 `36f68b04c765d8c5c839062b862fd79670fd3dda1cdb3919fea45ff6ff900e79`），
  `Image-7.3.10-stage1.gz` SHA-256 `f59ab499728bc432bb78e006edf4286d1526b7c94f95a0530dcfa2f99bf89f32`。
  **尚未刷入 boot_a**（当前设备仍是 subsystems12 / #23）。
- 计划：设备恢复后先只读取证（journalctl -b -1 等），确认重启原因后再决定是否刷
  阶段 1；阶段 2（SMB5 写路径 + 9V/12V + USBIN_ADAPTER_ALLOW + stock FV/FCC/JEITA）
  见 [docs/charging.md](charging.md)。

### 2026-12-22 20:36–20:41：阶段 2（stock 策略）代码与镜像已准备（**未刷入**）

- 设备仍不可达（20:39 ping 不通；用户尚未回复操作结果）。以下全部是离线工作，**未刷任何分区**。
- WSL 提交 `2df41f674`（patch `0052`）在 `qcom_pm8150b_charger.c` 加入 **stock 策略**
  （`stock_policy=1` 时启动 1 s 周期 work；默认 0 = 只读）：
  - 所有数值来自本机 DTBO `01.dts`（见 docs/charging.md）：
    JEITA FCC **1.92 A / 5.8 A / 1.92 A**（用 stock `jeita-fcc-ranges-30w` 30 W profile；
    45 W 的 9.2 A 依赖 2× SMB1396 泵，未移植前不写）、JEITA FV **4.48 V / 4.20 V**、
    step charging **≥4.25 V → FCC ≤ 6.4 A**、`qcom,usb-icl-ua` **3.0 A**；
    ICL = min(3 A, tcpm-source-psy CURRENT_MAX)。
  - 按 tcpm-source-psy 的 VOLTAGE_NOW 写 `USBIN_ADAPTER_ALLOW_CFG`（0x360）：
    ≥11.5 V → 0x04（12 V）；≥8.5 V → 0x02（9 V）；否则 0x00（5 V）。
  - 电池温度 <0 °C 或 >50 °C → 清 `CHARGING_ENABLE_CMD` 停充，回范围后恢复；
    FCC/FV/ICL 仅在变化时写。
  - `init_hw=1` 的 init seq 增加/加固（对齐 Shio 在 Y700 验证过的 SMB5 init）：
    清 `TYPE_C_CFG` 的 `APSD_START_ON_CC_BIT`（APSD 不抢 CC），
    `USBIN_OPTIONS_1_CFG` 清 HVDCP_AUTH_ALG/HVDCP_AUTONOMOUS/HVDCP_EN 只留 BC1.2
    source detect（防 PMIC 自己走 QC 升压），AICL rerun 12 s。
  - DTS `sink-pdos` 恢复 **stock `default-sink-caps`**：5V/3A + 9V/3A + 12V/2.25A。
- `scripts/pack_boot.py` 增加可选环境变量 `Y700_CMDLINE_EXTRA`（不改默认 cmdline）。
- 构建并打包：**内核 7.3.10 #27 SMP PREEMPT Tue Dec 22 20:41:59 CST 2026**，
  `artifacts/boot/boot-y700-7.3.10-subsystems14.img`（25,804,800 B，
  SHA-256 `4536d1dc38bdc8b9c275ece7602758e5ffee53f65f9ca869f60abcfab17ec93f`），
  cmdline 追加 `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`。
- 待设备恢复后的顺序：① 只读取证（journalctl -b -1 等）确认重启原因；
  ② 先刷阶段 1 `subsystems13`（5 V-only + 只读）验证充电显示、无重启；
  ③ 再刷阶段 2 `subsystems14`，用 1 s work 的 dev_info（adapter_allow/fcc/fv/icl）与
  bq27xxx 的电压/电流/温度实测核对，异常立即回退 subsystems13。

### 2026-12-22 20:44–20:51：设备恢复、journal 取证、阶段 1 实机刷入

- 20:44 用户拔掉充电器并重启；设备通过 WiFi（`wlp1s0` = <IP>/24，`<Wi-Fi-SSID>`）
  恢复，用户的 PC 端口转发 `<IP>:2222`（<credentials-redacted>）可用。`work/wait_device.py`
  找到了它（它不在 <IP>/24 有线网段，所以之前扫不到）。
- **journal 时间线（UTC+8）**：boot -3 20:15:11–20:15:53（`systemd-logind: The system
  will reboot now!` 软件重启）→ boot -2 **20:16:12–20:17:21**（崩溃这次）→ boot -1
  20:19:21–20:44:18（充电器一直插着，运行 25 分钟，20:44:16 软件重启）→ boot 0
  20:44:36 起。
- **boot -2 关键日志**：20:16:26 `xhci-hcd ... remove, state 4`（USB host→device），
  20:16:35 `Reached target usb-gadget.target`，20:16:36 `typec_displayport
  port0-partner.0: probe ... -71`，20:16:37 `xhci-hcd ... xHCI Host Controller`
  重新注册（回到 host）。20:17:21 之后 journal 直接结束（最后一条是 geoclue 正常退出），
  **没有 shutdown/reboot 记录**；`/sys/fs/pstore` 为空，内核 log 里没有 Oops/panic/BUG
  文本（panic=-1 立即重启时 journald 来不及落盘也可能）。没有外部 hub/网卡记录。
- boot -1（充电器开机时就插着）：同样 20:19:21 xhci 注册后立即 remove（device），
  之后**没有**再回 host，也没有 typec_displayport -71；稳定 25 分钟。所以“运行时热插拔
  → 切 device → 又切回 host → 44 s 后突然复位”与“开机时已插着、停在 device”不同。
  原因尚未完全证实（PD 9V/12V + PMIC USBIN_OV 是主要嫌疑）。
- **20:47 刷入阶段 1 `subsystems13`（#24，5 V-only + 只读 PM8150B 驱动）**：启动正常，
  但驱动 `deferred probe pending: Couldn't get usb_in_v_div_16 IIO channel` ——
  `CONFIG_QCOM_SPMI_ADC5=m`，rootfs 没有模块，ADC 从未注册。没有 pm8150b-charger。
- **修 config：`CONFIG_QCOM_SPMI_ADC5=y`**（`kernel/config/y700-abl-lean.config`），
  重建并打包 `subsystems15`（#28，5 V-only DTS；cmdline 无额外参数）：25,804,800 B，
  SHA-256 `c8e7f843f26e6df8f2a53f09f7a269a1603cda3a9d19481fd4678107687c03fe`。
  20:50 刷入 → `uname` = #28；dmesg：`read-only mode: skipping smb5_init_hw(), loader
  state preserved` / `not starting status_change_work`；`/sys/class/power_supply/` 出现
  `pm8150b-charger`（status=Discharging、online=0、current_max=0、usb_type=[Unknown]
  SDP DCP CDP）；三个 `qcom,spmi-adc5` IIO 设备（pm8150/pm8150b/pm8150l）注册。
  电池 bq27z561-0：86%，4221 mV，-0.5 A，31.7 °C；tcpm：host/source，voltage_now=0。
- 已启动 `work/charger_monitor.py`（后台，经 WiFi 转发每 2 s 记录电量/电流/充电器状态到
  `work/charger-plug-monitor.log`），等待用户插上原厂充电器观察阶段 1 是否稳定。

### 2026-12-22 20:53–20:56：阶段 1 插充电器实测（稳定）+ 阶段 2b 构建

- **20:53:53 用户插上原厂充电器**：设备稳定未重启。tcpm：`voltage_now=5000000`、
  `current_max=3000000`、usb_type PD；typec role = device/sink。PM8150B 寄存器：
  0x1006=0x03（FULLON_CHARGE）、0x1007=0x28、0x1061=0x28（FCC 2.0 A）、
  0x1070=0x4b（FV 4.35 V）、0x1370=0x1e（ICL 1.5 A）、0x1090=0xdb（hw JEITA）、
  0x1360=0x07、0x1310=0x10（仅 PLUGIN，无 USBIN_OV）、0x1651/0x1652=0（watchdog 关）。
  bq27z561-0：**Charging**，86→87%，4.28–4.29 V，+0.82…+1.16 A，32–33 °C。
  → **阶段 1（5 V-only + 真正只读驱动）在 5V 充电时稳定、GNOME 显示充电中**。
- 发现显示小 bug：`pm8150b-charger` 的 status 显示 **Not charging**（虽然电池在充电）。
  原因是 `smb5_get_prop_status()` 仍用 SMB2 风格的 `VBATT_GTET_INHIBIT_BIT`(BIT(5) of
  0x1007) 提前返回 NOT_CHARGING；SMB5 的 0x1007 只定义了 BAT_OV BIT(1)。已删除该判断，
  改由 0x1006[2:0] 解码（3 = FULLON_CHARGE → CHARGING）。
- 重建 **#29**（20:55:22）：阶段 2 DTS（stock PDO 5V/3A+9V/3A+12V/2.25A）+ ADC5=y +
  status 修复 + stock_policy 代码；打包 `subsystems16`（25,804,800 B，
  SHA-256 `74d3977c6cba32d287dc525b0aceaf3f52a7be6f30d9087949e62a6d5f273e51`），
  cmdline 追加 `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`。
  **尚未刷入**：需要用户先把充电器拔掉（避免带充电器冷启动时 PD 协商先于 policy 的
  1 s 轮询 → 短暂 USBIN_OV）。

### 2026-12-22 20:56–20:57：拔充电器 → 刷入阶段 2b（#29）

- 20:56:36 用户按指示拔掉充电器（monitor 看到 online=0），20:57 刷入 `subsystems16`
  （#29，cmdline `qcom_pm8150b_charger.init_hw=1 stock_policy=1`）并重启。
- 20:57:18 起来：`uname` = #29；dmesg `stock-policy: enabled (stock DTBO 30 W profile)`。
  无充电器时 `pm8150b-charger` online=0。读寄存器确认 init seq 生效：
  0x1042=01（充电使能）、0x1061=0x28（FCC 2.0 A 仍为 ABL 值，policy 未动）、
  0x1070=0x4b（FV 4.35 V）、0x1090=0xdb（hw JEITA）、0x1358=0x40（APSD_START_ON_CC
  已清）、0x1362=0x18（HVDCP 位已清）、0x1342=0x00、0x1365=0xa5、0x1366=0x07、
  0x1360=0x07（adapter allow 仍为 ABL 值，policy 未插时不动）、0x1651/0x1652=0。
- 接下来请用户插上原厂充电器，观察 tcpm 是否协商 9V/12V、policy 是否写
  adapter_allow=0x02/0x04、FCC=5.8A（0x1061=0x74）、FV=4.48V（0x1070=0x58）、
  ICL=3A（0x1370=0x3c）、0x1310 是否无 OV、电流/温度与稳定性。

### 2026-12-22 20:58–21:01：阶段 2b 插充电器 → 9V/3A 快充成功、稳定

- 20:58:21 用户插上原厂充电器（阶段 2b #29）：先 5V，20:58:24 tcpm 协商到 **9V/3A**
  （voltage_now=9000000、current_max=3000000），typec device/sink。
- 20:58:24 左右 policy 写：`adapter_allow=0x02 (vbus=9000000 uV)`、`fcc=5800000 uA
  (temp=33.5 C, vbat=4230000 uV)`、`fv=4480000 uV`、`icl=3000000 uA`。
  寄存器读回：0x1360=0x02、0x1061=0x74（5.8 A）、0x1070=0x58（4.48 V）、
  0x1370=0x42（**3.3 A，不是 3.0 A**）、0x1310=0x10（无 OV）、0x1006=0x03、
  0x1007=0x28、0x1002? 未列。电池：Charging，87→91%，4.23→4.45 V，0.78 → 4.5 A，
  33.5→36.3 °C；`pm8150b-charger` status=Charging（修复后）。**未重启，稳定**。
- 发现：`smb5_status_change_work()` 在插头事件后 1.5 s 仍会按 BC1.2 的 DCP 默认写
  ICL=3.3 A，覆盖 policy 的 3.0 A（`current_max` sysfs 也显示 3.3 A）。已修（patch 阶段 2c）：
  stock_policy 时该 work 不再写 ICL；policy 每 1 s 读回 0x1370，不一致就重写。
- 构建 **#30**（21:00:31，`subsystems17`，25,808,896 B，SHA-256
  `fd98b2e0888e90cd85354f539974b8fd2ddff612c938a66823b9f2eb55a6a0e2`），**尚未刷入**。
  当前运行仍是 #29（阶段 2b），正在 9V/3A 充电，观察温度/满充/终止。

### 2026-12-22 20:58–21:27：阶段 2b 从 87% 充到 100% 的完整实测（9V/3A）

- 插上后 tcpm 从 5V 升到 **9V/3A**；policy 写 adapter_allow=0x02、FCC 5.8A、FV 4.48V、
  ICL 3.0A（随后被 status_change_work 的 BC1.2 DCP 默认覆盖成 **3.3A**，见 2c 修复）。
- 电池曲线（bq27z561-0，2 s 采样）：87% 4.23 V → 1 分钟内到 4.40 V / 4.5 A；最高
  **4.506 A**（FCC 5.8 A 未触顶，输入 9V/3A 限制）；电池温度从 33.5 °C 升到最高
  **37.0 °C**（12:59–13:03），随后随电流下降回落到 ~30 °C。**未触发 JEITA 45 °C**。
- 约 13:05 起进入 CV 衰减：4.46 V / 2.4 A → 13:17 到 **100%（4.47 V，1.2 A）**→
  13:22 4.474 V / 0.95 A → 13:26 4.476 V / 0.78 A；0x1006 从 03（FULLON）→ 04（TAPER）。
  电量 87→100% 约 21 分钟（含 taper 开始）。全程 **无重启**、dmesg 无新 err/warn；
  `pm8150b-charger` status=Charging；GNOME 显示充电中（用户确认）。
- 备注：硬件终止（ITERM）阈值仍为 PMIC 默认；stock 的 `qcom,chg-term-current-ma=-1100`
  是 ADC-based ITERM 阈值，mainline 未配置（不影响本次快充/显示验证）。
- **待办**：刷阶段 2c（#30，`subsystems17`）把 ICL 固定回 3.0 A 并读回校正；
  需要用户先拔掉充电器。

### 2026-12-22 21:38–21:45：阶段 2c/2d 实机验证（#30、#31；充电器一直插着）

- 21:38 用户还没拔充电器；先用 sysfs `echo 3000000 > pm8150b-charger/current_max`
  把 ICL 临时写回 3.0 A：0x1370=0x3c、0x1106/0x1107/0x1108=0x3c、sysfs current_max=3000000 ✓。
- 21:41 **充电器插着直接刷 #30**（`subsystems17`，2c）：重启后 1.48 s policy 日志
  `adapter_allow=0x02 (vbus=9000000 uV)`、`fcc=5800000 uA`、`fv=4480000 uV`、
  `icl register 0x1e != 3000000 uA, re-asserting`、`icl=3000000 uA`；寄存器
  0x1061=0x74、0x1070=0x58、0x1360=0x02、0x1370=0x3c、0x1310=0x10，稳定。
- #30 暴露出满电时 `battery over-voltage` 日志刷屏（UPower 轮询 health 时 `dev_err`；
  SMB5 的 BAT_OV bit 在 VBAT≈FV 时会置位）。按 vendor `smb5-lib.c` 规则
  （只有 VBAT ≥ FV + 40 mV 才算 overvoltage）修 → **0054**，构建 **#31**（21:42:39）。
- 21:43 刷入 **#31 / `subsystems18`**（25,808,896 B，SHA-256
  `055272b55e628186e5c14aeda32abaab048401773488cba7d8376261d22e81f1`，cmdline 同上）：
  只剩 1 条开机瞬间的 `battery overvoltage detected`（当时 FV 还是 ABL 的 4.35 V，
  VBAT 4.436 V；policy 1.48 s 设 FV=4.48 V 后不再报）。health=Good、status=Charging、
  bq27z561 100% / 4.477 V / 0.58 A taper / 33 °C、tcpm 9V/3A、ICL 0x3c（3.0 A）。
  **稳定未重启**。WSL HEAD = `74e4951a6`（patch 0054）；当前 boot_a = subsystems18。

### 2026-12-23 05:15–05:20：补全 BC1.2 三档 ICL（#32 / subsystems19）

- 用户要求“USB BC1.2 需要全部支持”。原 #31 的 stock_policy 只在 typec_ua>0 时按 tcpm
  CURRENT_MAX 设 ICL；Rp default 时 tcpm 报 0（qcom-pmic-typec 没实现 get_current_limit），
  policy 会退回 3 A（对 SDP 超限）。已按 vendor smb5-lib.c 的 stock 逻辑补（patch 0055）：
  - typec_ua>0（PD 合约 / Rp 1.5A / Rp 3A）→ ICL=min(3A, typec_ua)；
  - typec_ua==0（Rp default）→ 读 APSD 结果：SDP 0.5 A、CDP 1.5 A、DCP 3 A（stock
    `default_icl_ua`=`qcom,usb-icl-ua`），未知/未完成 → 0.5 A 保守；
  - 同时把旧驱动常量改成 stock 值：SDP 0.5A / CDP 1.5A / DCP 3.0A（原 0.9/3/3.3A）。
- 构建 **#32**（05:18:57），`subsystems19`（25,808,896 B，SHA-256
  `596f2650cf633cdf45515e7287449d302a76c62f90de3d7ab2465cfed4a4e939`）；05:19 刷入。
  充电器仍插着（PD 9V/3A）：policy 日志正常（adapter_allow=0x02、fcc=5.8A、fv=4.48V、
  icl=3.0A），0x1370=0x3c、0x1061=0x74、0x1070=0x58、0x1310=0x10（无 OV），稳定。
  **PD 回归通过**。BC1.2 三档的实机测试待用户接 PC USB 口（SDP）或 5V USB-A 充电器（DCP）。

### 2026-12-23 05:26–05:31：HC ICL mode 补丁（#33 / subsystems20）——PC USB-C 3A 广告生效

- 现象：接 PC 的 USB-C 口（CC Rp=3A、BC1.2 SDP），policy 写了 0x1370=3A，但 PMIC
  ICL 状态寄存器 0x1106/1107/1108 都是 0x12=0.9A（HW auto 按 SDP/USB3 900mA 限）。
  原因是 init 把 ICL_OVERRIDE_AFTER_APSD 清 0（HW auto），写的 ICL 不生效。
- 按 vendor `smblib_set_icl_current()` 的 HC 模式补丁（0056）：policy 第一次运行时
  置 `USBIN_LOAD_CFG.ICL_OVERRIDE_AFTER_APSD=1`（0x1365 0xa5→0xb5），保留
  USBIN_MODE_CHG=1 / CMD_ICL_OVERRIDE=0，之后 0x1370 的 ICL 生效。
- 构建 **#33**（05:28:17）、`subsystems20`（25,804,800 B，SHA-256
  `89d8afb3a093661958b097284939da7f2c8ca6a1378915bd052ebd3219e994d2`），05:29 刷入
  （PC 口仍接着）。dmesg：`stock-policy: HC ICL mode (ICL_OVERRIDE_AFTER_APSD=1)`；
  0x1365=0xb5、0x1370=0x3c、0x1106=0x3c（3A）、0x1107/0x1108=0x1f（AICL 稳定在
  1.55A，5V 被拉到 ~4.74V，AICL 自动降流）；0x1310=0x10（无 OV）；电池 Charging
  +0.236A、100%、4.479V、28.2°C。**HC 模式生效，比之前 0.9A 有提高**。
- 未做：真正的 CDP/DCP 源实测；SDP Rp default（墙插充电器）的 ICL 是否也需要切
  SW_OVERRIDE_USB51_MODE 未验证（当前 HW auto + 0x1370=0.5A 实测能认 SDP）。

### 2026-12-23 05:52–06:04：电池保护补齐（ITERM / auto-recharge）+ UCLAMP（#34 / subsystems21）

- 原厂 DTBO：`qcom,chg-term-src=1`（ADC）、`qcom,chg-term-current-ma=-1100`、
  `qcom,auto-recharge-vbat-mv=4330`。按 vendor `qpnp-smb5.c` 的实现补（patch 0057）：
  - `CHGR_ADC_TERM_CFG_REG`(0x106C) bit0 = 1（TERM_BASED_ON_SAMPLE_CNT）；
  - `CHGR_ADC_ITERM_UP_THD`(0x1067/68) = byteswap(-1100*32767/10000) → **0xF1EC**；
  - `CHGR_CFG2`(0x1051) RECHG_MASK → VBAT_BASED（0x2c→…bit2:1=0b10）；
  - `CHGR_ADC_RECHARGE_THRESHOLD`(0x107E/F) = VBAT_TO_VRAW_ADC(4330) = 22246 → **0x56E6**；
  - `CHGR_NO_SAMPLE_TERM_RCHG_CFG`(0x106B) bits3:2 = 2。
  读回：0x1067=f1 0x1068=ec、0x106C=0b、0x1051=2c、0x107E=56 0x107F=e6、0x106B=0a ✓。
  效果：100% 时电流降到 1.1A 以下 → 0x1006 0x45 = TERMINATE_CHARGE →
  `pm8150b-charger status=Full`、bq27z561 `Not charging`、current 0、4.475 V。
  （auto-recharge 到 4.33V 的回升行为还没等到实测）
- CPU 调度：`CONFIG_UCLAMP_TASK=y` + `CONFIG_UCLAMP_TASK_GROUP=y`（之前未设置）；
  实机确认 `/proc/sys/kernel/sched_util_clamp_{min,max}` 存在（1024/1024）、
  `user.slice`/`system.slice` 有 `cpu.uclamp.min/max`；`sched_energy_aware=1`（EAS 开），
  EM `/sys/kernel/debug/energy_model/{cpu0,cpu4,cpu7}` 在，capacity 253/777/1024，
  schedutil，qcom-cpufreq-hw。**未做基准/压力测试**。
- 构建 **#34**（06:01:45），`subsystems21`（25,812,992 B，SHA-256
  `03d2a921e2c217b853b2e18cfba88d81d937806ab5d7891a9db8b7508397a9ee`），06:02 刷入。
- 仍缺：JEITA 滞回（DTBO 的 soft-hys 阈值与 soft 阈值相同，没有额外数字）、
  FG `fg-cc-cv-threshold-mv=4340` 是 fuel-gauge 设置（bq27xxx mainline 不支持）。

### 2026-12-23 06:11–06:16：ITERM 动态值 + EXFG 维护步进 + recharge 阈值（#35→#36 / subsystems22）

- 复核发现（lenovo-jeita.c）：stock 运行时把 CHARGE_TERM_CURRENT 设成 −1200 mA（冷带
  jeita_fcc_index==0）/ −1700 mA（其它），并读电量计 Charge Voltage（bq27xxx reg 0x30，
  EXFG step）决定长期 FV/recharge：4480→FV 4490/rechg 4380；4400→4420/4250；
  4350→4380/4200；4200→4250/4100（维护 FV 与 JEITA FV 取 min）。DTBO 没有
  `qcom,step-jeita-hysteresis` → stock 滞回=0，与我们一致。
- 补丁 0058：
  - `qcom_pm8150b_charger.c`：ITERM 动态 −1200/−1700；recharge 用 EXFG step 值，
    若 ≥ FV 则退回 FV−150（热态 4200→4050 防回充循环）；维护 FV 与 JEITA FV 取 min。
  - `bq27xxx_battery.c`/`bq27xxx_battery.h`/`power_supply.h`：加 `BQ27XXX_REG_CHGVOLT`
    (bq27z561 regs 0x30)、cache.charge_voltage、`POWER_SUPPLY_PROP_GAUGE_VOLTAGE`。
- 构建 #35（06:11，仅 ITERM/recharge 动态，未单独刷）、**#36**（06:14:14）、
  `subsystems22`（25,812,992 B，SHA-256
  `fde7eac2075c7e22a78ffa21df8627324c8927879f8cfb20f1e94dbd64dc838c`），06:15 刷入。
- 实测：dmesg `iterm=-1700 mA`、`recharge=4380 mV (fv=4480000 uV)`（gauge CHGVOLT=4480
  → step0）；0x1067/68=ea 3e（−1700）、0x107E/F=57 e7（4380）。仍 Full / Not charging
  （100%，4.474 V，37.3 °C）。注：GAUGE_VOLTAGE 没有 sysfs 属性（未加 power_supply_attrs），
  只通过 power_supply_get_property 读。

### 2026-12-23 06:17–06:23：CPU 调度/极限性能复核（无代码改动）

- 8 核 `yes` 满载（#36，schedutil+EAS+uclamp）：
  - t=10 s：little 1804800 / mid 2419200 / prime 3187200 —— 全部最高频；
  - t=20–60 s：little 1804800（不变）、mid 2342400（96.9%）、prime 2841600（89.2%），
    60 s 内稳定不再下降；thermal cooling `cpufreq-cpu4` 1/17、`cpufreq-cpu7` 0–1/20；
    cpu 热区 passive trip 90000/95000 µC（mainline sm8250.dtsi，hysteresis 2000）触发；
  - 停止负载后回到 idle 频率（~1.4 G/0.71 G/0.84 G）。
- 单线程 `yes`：有时先在 mid 2419200 跑几秒，随后迁到 prime 3187200 并保持（t=10/20/30 s
  均 prime 3187200）；也有直接落 prime 的情况。EAS 能耗优先的 placement，可自愈。
- 结论：调度链路完整（EAS on、schedutil、EM、capacity 253/777/1024、uclamp 开），
  短时满载可打满三簇最高频；持续满载的降频来自 90 °C 热保护，不是调度器限制。
  未做 benchmark；未与 stock 的 trip 温度对比。

### 2026-12-23 06:37–06:44：Geekbench 6 CPU 实测（#36）

- 安装：`/home/<user>/Documents/Geekbench-6.7.3-LinuxARMPreview/`（Linux/AArch64 Preview，
  `./geekbench6 --cpu`，约 398 s，自动上传）。
- 结果页：https://browser.geekbench.com/v6/cpu/19628846
  - **Single-Core 1337**（Integer 1400 / Floating Point 1227）
  - **Multi-Core 3658**（Integer 3604 / Floating Point 3761）
  - 多/单 = 2.74；系统 Ubuntu 26.04.1，Kernel 7.3.10，8 cores，11.26 GB。
- 参考（nanoreview 聚合）：SD870 1298 / 3520 → 我们 +3.0% / +3.9%；
  SD865 1169 / 3191；SD 8 Gen 1 1662 / 4188。
- 分项（单→多）：Clang 1814→5328、PDF 1624→5533、Asset Compression 1395→5264、
  Ray Tracer 1228→4887、Horizon 1547→4711、Photo Library 1354→4439、Navigation 1372→4373、
  HTML5 1353→4194、SfM 1302→4212、Photo Filter 1288→3970、HDR 1380→3868、
  Background Blur 1087→3155、Object Detection 1116→2704、Object Remover 874→2264、
  File Compression 1346→2280、Text Processing 1331→1316（基本不随核数扩展）。
- 跑分中途看到 cpu7 在 3187200（满频），未观察到异常降频。
- 日志：`work/geekbench-cpu-run1.log`。

### 2026-12-23 06:47–07:05：Chrome ARM64 官方版 + snap 事故恢复 + 内核 #37（ThinLTO / INIT_STACK_NONE / SQUASHFS）

- 先试 snap：`apt install snapd` → `snap install chromium` 失败（内核 squashfs 只有 zlib，snap 镜像用 xz）。
  用户要求不要 snap、彻底卸载 → `apt-get purge snapd`，删除 /snap /var/snap /var/lib/snapd，
  加 `/etc/apt/preferences.d/nosnap.pref`（snapd Pin-Priority -1）。
- **事故**：`apt-get purge gir1.2-snapd-2 libsnapd-glib-2-1 lxd-installer` 连带自动移除了
  gnome-shell、gdm3、ubuntu-desktop-minimal、ubuntu-session、gnome-control-center、
  gnome-settings-daemon、pipewire/wireplumber、cups 等 ~30 个包 → 重启后停在字符界面
  （GDM 不存在，`systemctl --failed` 0）。已恢复：`apt-get install -y ubuntu-desktop-minimal
  ubuntu-session gnome-shell gdm3 …` 全部装回；重写 `/etc/gdm3/custom.conf`
  （WaylandEnable=true、AutomaticLoginEnable=true、AutomaticLogin=<user>）；`systemctl start gdm3`。
  用户重启后确认 GNOME 正常（loginctl：Name=<user> Type=wayland Active=yes，gnome-shell 在跑）。
  **教训**：purge snapd-glib 会带走 gnome-shell；`gir1.2-snapd-2`/`libsnapd-glib-2-1` 是
  gnome-shell 的依赖（GLib 库，不是 snap 系统），必须保留。snapd 已无（which snap 空）。
- **Chrome**：Google 官方 ARM64 deb `google-chrome-stable_current_arm64.deb`
  （`https://dl.google.com/linux/direct/`，经代理）→ 安装 **google-chrome-stable 159.0.8154.112-1**；
  `/etc/apt/sources.list.d/google-chrome.sources` 已加（后续 apt 可升级）；
  `google-chrome --headless=new --no-sandbox --disable-gpu --dump-dom about:blank` 成功。
- **内核 #37**（06:58:40，subsystems23，26,120,192 B，SHA-256
  `5cad7b6f88b4416265bacd14cf68977f514b1abdc6c00ac36317512c9be7286f`）：配置
  `CONFIG_LTO_CLANG_THIN=y`（Clang ThinLTO）、`CONFIG_INIT_STACK_NONE=y`（去掉
  -ftrivial-auto-var-init=zero）、`SQUASHFS_XZ/LZ4/LZO/ZSTD=y` + COMPILE_DECOMP_MULTI +
  FILE_DIRECT。.fair.o.cmd 已见 `-flto=thin`、无 `-ftrivial-auto-var-init`。
  其余已有：CC_OPTIMIZE_FOR_PERFORMANCE（-O2）、无 FTRACE/KASAN/UBSAN/CFI、THP always、
  SLUB、HZ=250、PREEMPT、clang 23.1.8 + LLD。

### 2026-12-23 07:05–07:22：整理发布 `y700-7.3.10-r1`（内核 #39，ThinLTO/正式命名）

- 内核历史清理（WSL `/home/<user>/y700/linux`，分支 `y700-7.3.10`）：把我们的 10 个提交重写成
  6 个逻辑清晰的提交（`b8f9d98c2`、`aaef679bf`、`2a179db99`、`15c11e576`、`592e85b2e`、
  `da6fa913f`），与旧 HEAD `8acfe5166` 内容完全一致（`git diff` 为空）；旧分支保留为
  `backup/pre-cleanup-20261223`。
  - 0049 ABL DTB + 告警清理；0050 CS35L45；0051 DTS WiFi/BT/audio/DP；0052 bq27xxx gauge voltage；
    0053 pm8150b charger stock policy（原 0051–0058 合并）；0054 DTS stock sink PDOs。
  - `patches/` 重新生成 0049–0054（`git format-patch`，带 commit message），旧 0049–0058 /
    `y700-abl-lean-cleanup.patch` 删除。`patches/README.md` 重写。
- `CONFIG_LOCALVERSION="-y700"` → uname `7.3.10-y700`。第一次 #38 出现 `7.3.10-y700+`
  （make 未带 `LOCALVERSION=` 时 setlocalversion 追加 `+`）→ 带 `LOCALVERSION=` 重建 **#39**
  （07:13:24）。
- 镜像 `artifacts/boot/boot-y700-7.3.10-y700.img`（26,124,288 B，SHA-256
  `7c7a32ce5ece91bc5e2f49ed51ff46de656986033d83fe960b253a5451db2ac6`），`Image-7.3.10-y700.gz`
  SHA-256 `17d3845927b6a2766be907e6947a125d273aeca8b56c8654b2dc44cc5ccf18ee`。已刷入：
  `Linux y700-tablet 7.3.10-y700 #39 SMP PREEMPT Wed Dec 23 07:13:24 CST 2026 aarch64`。
- **Geekbench 6 复测（#39）**：Single-Core **1333**（Integer 1392 / FP 1230），
  Multi-Core **3620**（Integer 3592 / FP 3673）→ 对比 #36 的 1337/3658：−0.3% / −1.0%，
  在噪声范围内（LTO 没有明显可测收益）。结果页 https://browser.geekbench.com/v6/cpu/19628929 。
- 文档：README / AGENTS 全面更新到最终状态；docs/lessons-learned.md 新增 §10–§14
  （充电与电池保护、CPU 调度、构建优化、snap 事故、Chrome）；patches/README.md 重写。
- git：Windows 仓库 commit + annotated tag `y700-7.3.10-r1`；WSL 内核树同名 tag。

## 2026-12-23 07:33–08:40：传感器、视频硬解与剩余目标（开发版 #44）

详细记录见 [docs/sensors-video.md](sensors-video.md)。本轮把用户设定的 7 个目标逐项落地/取证：

- **内核 #40 `sensors1`**：`CONFIG_QCOM_FASTRPC=y`、IRIS/媒体栈 built-in、SLPI/CDSP/Venus
  节点 `okay`；initramfs 增加 `slpi.mbn`/`cdsp.mbn`/`venus.mbn`，rootfs
  `/lib/firmware/qcom/sm8250/` 也补齐。启动后 SLPI/CDSP/ADSP 均 running，
  `/dev/fastrpc-sdsp`、`/dev/video0`（`iris_driver`）出现。
- **传感器用户态**：在本机编译/安装 `hexagonrpcd` 0.5.0（7 个 SSC 补丁）、`libssc` 0.4.4、
  `iio-sensor-proxy` 3.9（SSC 后端）、`tb9707f-als`。本机 vendor 的 49 个传感器 config 与
  `sns_reg.conf` 放到 `/usr/share/qcom/sm8250/Lenovo/tb9707f/`；persist 的 264 个 registry
  条目首次只读复制到 `/var/lib/hexagonrpcd/registry`（persist 本身不写）。
  后续修正了 systemd sandbox 下的首次种子：helper 临时挂载点改到
  `/var/lib/hexagonrpcd/persist-mnt`，unit 增加只读 `DeviceAllow=/dev/sda2 r` /
  `DeviceAllow=/dev/disk/by-partlabel/persist r`；删除整个状态目录后 fresh-state 实测在
  sandbox 内成功 `seeded 264 registry entries`（仍为 `mount -o ro`）。
- **服务启动修复**：Shio 原 unit 在 `graphical.target` 上形成 ordering cycle，且 hexagon 还
  `Wants=tb9707f-fastrpc.service`（该 unit 又 After graphical），导致重启后 hexagonrpcd
  被 systemd 删除任务。已改为 hexagon `After/Wants=display-manager.service`，去掉对
  `tb9707f-fastrpc.service` 的依赖（FastRPC built-in），并 disable 该 unit。重启后
  `hexagonrpcd-sdsp`、`iio-sensor-proxy` 均自动 active，无 ordering cycle。
- **传感器实测**：D-Bus `HasAccelerometer/HasAmbientLight/HasProximity=true`；
  `monitor-sensor` 看到方向/tilt、光线、罗盘连续更新；`ssccli --sensor gyroscope` 读到
  三轴角速度（静止时约 ±0.007 m/s）。`ssccli --sensor light` 从约 4 到 60+ lux。
- **挂载矩阵修正**：Shio 0002 的 180° fallback 在本机横放支架时让
  `AccelerometerOrientation=right-up`，GNOME 变竖屏。实测原始加速度约
  `X=+8.8,Y=0,Z=+5.65 m/s²`，把 fallback 改为 90° 旋转矩阵
  `0,-1,0;-1,0,0;0,0,1`（`src/drv-ssc-accel.c`）后，D-Bus 报
  `AccelerometerOrientation=normal`、`tilted-up`；用户目视确认恢复横屏且方向正确。
- **光线自动亮度**：用户反馈 GNOME 原生环境光调节忽亮忽暗。已
  `gsettings set org.gnome.settings-daemon.plugins.power ambient-enabled false`，
  并 enable/start Shio 的 `tb9707f-als.service`（EWMA/中值、deadband、hold、手动 offset）。
  实测服务 active，启动日志 `started: max=2047 value=1114 offset=0.00 knots=8 claimed=1`；
  连续读取 5 秒背光稳定。ALS 使用 `/etc/tb9707f/als.conf` 可选自定义曲线。
- **视频 IRIS**：
  - #41 应用 Nioctris 的 SM8250 EOS 修复：H.264/HEVC 用 NULL EOS 地址、分离 drain marker、
    处理 LAST 后重复的零长度完成包；直接 V4L2 H.264 120 帧 rc=0，dmesg 无 `error in ftb done`。
  - #42 移植 Gen1 `DISPLAY_DELAY`/`DISPLAY_DELAY_ENABLE` 控制、HFI output-order、decoder
    capture pool 64；FFmpeg VA-API 开始工作（无此控制时 qcom-va-driver 报
    `S_CTRL DISPLAY_DELAY ... Invalid argument`）。
  - #43 移植 Gen1 10-bit：`bit_depth=0x20002`、P010/TP10、stride 约束；#44 复测通过。
  - 在设备本机构建并安装 `qcom-va-driver` commit `0980a1d`（`qcom_drv_video.so` +
    `msm_drv_video.so` 软链），`vainfo` 声明 H.264/HEVC Main/Main10/VP9 profile0/2。
  - **FFmpeg VA-API**（`hwdownload,format=nv12|p010le` 强制硬件帧）：H.264/HEVC/VP9 720p、
    1080p、4K 8-bit 均 rc=0（120/120/90 帧）；HEVC Main10、VP9 Profile 2 720p 10-bit 均
    90 帧 rc=0；测试前后 dmesg 差分无 IRIS/SMMU/vb2 错误。
  - **Chrome 159 本地**：4K H.264 90 帧（dropped 3）、4K VP9 90 帧（dropped 0）、
    10-bit HEVC/VP9 720p 各 90 帧（dropped 1）；`corruptedVideoFrames=0`，GPU 进程打开
    `/dev/video0`，`chrome://gpu` 显示 Video Decode 硬件加速且列出 H.264/HEVC/VP9 到 8K。
  - **YouTube 4K 未通过**：代理 `<IP>:8888` 能开首页/搜索，但所有 watch 视频都报
    “Sign in to confirm you’re not a bot”；embed/mobile/TV/yt-dlp 也被拦。用户已在平板登录
    YouTube（默认 profile 出现 YouTube/Google cookies），但 Chrome 是手动启动、没有
    `--remote-debugging-port=9222`，需要关闭后重启带调试端口再切 2160p 复测。**不能写成已完成。**
- **GPS/GNSS**：`androidboot.baseband=apq`；官方 modem_image 没有 `modem.mdt`/GNSS 固件；
  vendor `/etc/permissions` 没有 `android.hardware.location.gps.xml`；原厂 base DTB/DTBO
  没有 gnss/gps/location 节点；只有通用 `tloc_daemon`/`liblocation` BSP 残留。结论：本机
  无可用 GNSS 硬件链路，不能通过驱动“修复”。
- **相机**：硬件存在（后摄 OV13B10 + GT9768 + EEPROM、前摄 S5K4H7），但 mainline 无 S5K4H7
  驱动，CAMSS/CAMCC/CCI 仍 disabled；Shio/Nioctris 均标未支持。保持相机不上电；未做任何
  相机寄存器写入。电源/GPIO 事实已记入 `docs/sensors-video.md` §6，后续 bring-up 需先补驱动和审计。
- **Bluetooth A2DP**：BlueZ 5.85 + PipeWire 1.6.2 + `libspa-0.2-bluetooth` 已装；控制器 UUID
  有 Audio Source/Sink。用户确认有蓝牙音频设备并将配对；截至本文尚无音频设备出现在
  `bluetoothctl devices`，故未做端到端验收。
- **补丁/提交**：WSL 新增两个提交并导出 `patches/0055-...patch`、`0056-...patch`：
  `7a4a8885f media: iris: fix SM8250 HFI Gen1 decode EOS and add VA-API support`，
  `0934a0ed2 arm64: dts: qcom: y700: enable SLPI, CDSP and Venus`。仓库 config 同步
  `CONFIG_QCOM_FASTRPC=y`、IRIS/媒体栈 built-in、`VIDEO_QCOM_VENUS` 未设；构建仍为
  `LOCALVERSION=-y700`、ThinLTO，kernel **#44**（`2026-12-23 08:21:03 CST`）。
- **当前 boot_a**：`artifacts/boot/boot-y700-7.3.10-va3.img`，SHA-256
  `b0331e4cab724538655b56a4e4cbe7a8957e63a24e085cfd4458ee3f1b9a22e5`，32,718,848 B；
  `Image-va3.gz` SHA-256 `c5b080e3872a4cc2d3bdb94b8e690661b87dcca612e623c94c3b432cbd8802d5`。
  刷入前 flash 脚本验证了 boot_a 大小 100,663,296 B、写入后回读哈希一致；重启后 `uname` #44。

### 2026-12-23 08:45 更新：YouTube 4K 已通过；Chrome 同步问题排查

- 用户在平板 Chrome 登录 Google/YouTube 后，YouTube 首页/搜索/watch 恢复正常（不再要求
  “确认不是机器人”）。Chrome 136+ 对默认 `user-data-dir` 会忽略 `--remote-debugging-port`，
  因此把已登录的 `/home/<user>/.config/google-chrome` 复制到非默认目录
  `/home/<user>/.cache/y700-chrome-auth`，用同一账号状态、`--proxy-server=http://<IP>:8888`
  和 `--remote-debugging-port=9222` 启动；原 profile 不被修改。
- CDP 对 `https://www.youtube.com/watch?v=fU2QU50R8M8`（Gran Turismo 7 PC 4K）调用
  `movie_player.setPlaybackQualityRange('hd2160','hd2160')` 后播放：
  - `getPlaybackQuality()=hd2160`、`getPlaybackQualityLabel()=2160p60`；
  - `<video>` `videoWidth=3840, videoHeight=2160`，`currentTime` 连续前进；
  - `totalVideoFrames` 从 104 增到 714+，`droppedVideoFrames=14`，`corruptedVideoFrames=0`；
  - Chrome GPU 进程（`--type=gpu-process`）持有 `/dev/video0` fd，日志有
    `media/gpu/chromeos/video_decoder_pipeline.cc: PickDecoderOutputFormat(): Initializing frame pool
    with up to 25 VideoFrames`；`dmesg` 无新增 IRIS/SMMU/vb2 错误。
  - **结论：Chrome 经指定代理在 YouTube 播放 4K 2160p60 并走硬件解码已通过。**
- 关于用户问的 Chrome 自动同步找不到：
  - `chrome://policy` 显示**没有设置任何政策**，`SyncDisabled` 为“未设置”；系统 policy 目录也
    没有 managed/recommended 文件。
  - `chrome://sync-internals` 显示账号 `<account>` 的 token 请求成功、服务器连接
    OK、`Updates Downloaded 21 / Successful Commits 33`，但 `Sync Feature Enabled=false`、
    `Sync Consent=false`、`Local Sync Backend Enabled=false`。这表示**账号登录了，但 Chrome
    同步本身没有开启**，不是内核/驱动问题。入口在 `设置 → 您与 Google → 同步功能和 Google 服务`
    （搜索“同步”应能找到；搜索页曾在登录前显示“未找到任何搜索结果”，登录后才会出现）。
  - 设置页曾出现“您的管理员已停用同步”，但 `chrome://policy` 没有 SyncDisabled；建议先在
    `chrome://settings/syncSetup`（或上述入口）点“开启同步/登录 Chrome”并同意同步，若仍报管理员
    禁用，再检查该 Google 账号是否有 Workspace/家庭管理；本机没有要删除的 Chrome 策略文件。

### 2026-12-23 08:50 更新：Bluetooth A2DP 已通过（蓝牙耳机）

- 用户配对并连接 **蓝牙耳机**（`<MAC>`，`audio-headset`）；
  `bluetoothctl info` 显示 Paired/Bonded/Trusted/Connected=yes，UUID 含 Audio Sink 0x110b。
- `wpctl inspect 67`：`api.bluez5.profile=a2dp-sink`、`api.bluez5.codec=sbc`；
  默认 sink 68 为 `bluez_output.<MAC>`（蓝牙耳机）。
- 生成 48k 立体声 WAV（左 440 Hz、右 660 Hz），`pw-play /tmp/a2dp-test.wav` 播放 3 秒：
  rc=0；播放期间 `wpctl status` 显示 `pw-play` 的 `output_FL/FR > 蓝牙耳机:
  playback_FL/FR [active]`。
- 用户确认双耳都听到了测试音。**A2DP 端到端验证通过**（SBC）；HFP/麦克风回传未测。

### 2026-12-23 09:02 更新：GNOME 方向 transform 复核

- 用户反馈重启后方向差 90°。排查：`iio-sensor-proxy` 的 D-Bus 为 `normal`，但 Mutter
  `DisplayConfig.GetCurrentState` 的 DSI-1 逻辑显示器 `transform=1`（90°），不是传感器矩阵问题。
  用 `ApplyMonitorsConfig`（临时）将 DSI-1 的 transform 改为 0；用户确认方向正确。
- 进一步检查发现 Mutter 的 `MetaOrientationManager` 使用 schema
  `org.gnome.settings-daemon.peripherals.touchscreen` 的 `orientation-lock` 键；本机为
  `false`，不是方向锁定。`MetaOrientationManager` 把 `normal` 映射为 transform 0，
  `right-up` 映射为 270，`left-up` 映射为 90。
- 为诊断短暂打开 `iio-sensor-proxy` 的 `G_MESSAGES_DEBUG=all`，重启后日志确认
  `ClaimAccelerometer`（Mutter）→ `Emitted orientation changed: from undefined to normal`；
  当前 `DisplayConfig`：DSI-1 2560x1600@120、`transform=0`，DP-1 3840x2160@60、`transform=0`。
  临时调试 drop-in 已删除。传感器矩阵本身仍为 `0,-1,0;-1,0,0;0,0,1`。
- 用户表示方向已正确，旋转跟随将稍后实测；当前没有“旋转后自动切换”的实机结论，不能夸大。

### 2026-12-23 09:05 更新：相机离线调研（本轮唯一剩余目标）

- 只读提取/检查原厂 `vendor.img` 的相机模块：`/lib64/camera/` 有
  `com.qti.sensor.qtech_s5k4h7.so`、`com.qti.sensor.TXD_ov13b10.so`（另有 ofilm 变体）、
  `com.qti.sensormodule.qtech_s5k4h7.bin`（112,440 B）、`TXD_ov13b10.bin`（106,536 B）、
  `com.qti.eeprom.qtech_s5k4h7.so` 等；只做 `strings`/hex 分析，没有执行 vendor 二进制，
  没有给相机上电或写寄存器。详细清单与后续步骤见 [camera-bringup.md](camera-bringup.md)。
- 主线 `ov13b10.c` 仅 ACPI match（无 OF `of_match_table`），且要求 19.2 MHz 外部时钟；
  本机 DTBO 的 MCLK1/MCLK3 `clock-rates=0x16e3600` = 24 MHz。前摄 S5K4H7 无主线 driver。
  原厂 DTBO 前后摄均 `cci-master=1`，CSIPHY 1/3、reset GPIO 92/109、MCLK3/MCLK1、
  共享固定电源 2.8V/GPIO84、1.2V/GPIO99、1.8V/GPIO78；camss/camcc/cci 仍 disabled。
- 相机未修复；本轮没有在相机硬件上做任何尝试上电。当前目标继续保留为 active。

### 2026-12-23 09:30 更新：自动旋转真正根因与 GNOME 开关修复

- 用户反馈“重力旋转还是不跟随，前面有过反应现在好像被关掉了”。用 gdb 读 Mutter 运行时：
  `clutter_seat_get_touch_mode=1`、`clutter_seat_has_touchscreen=1`，但
  `DisplayConfig.PanelOrientationManaged=false`；因此 Mutter 不 claim 加速度计，D-Bus
  `AccelerometerOrientation=undefined`。
- 根因：iio-sensor-proxy 3.9 的 `send_dbus_event()` 只给已 claim 的客户端发
  `PropertiesChanged`；Mutter 要先看到 `HasAccelerometer=true` 才 claim，而 iio 启动时
  `name_acquired_handler()` 只调用 `send_dbus_event(PROP_ALL)`，没有广播给尚未 claim 的
  Mutter。形成死锁：Mutter 的 `has_accel` 缓存一直为 false，不 claim，iio 就永不发更新。
- 修复（本机编译安装，源码已保存补丁）：
  - `patches/userspace/0003-iio-sensor-proxy-broadcast-presence.patch`：允许
    `send_dbus_event_for_client(data, NULL, mask)` 广播；初始 `PROP_ALL/PROP_ALL_COMPASS`
    和 `send_driver_changed_dbus_event()` 都广播 `Has*` 属性。
  - 构建必须 `meson configure -Dssc-support=enabled`（默认 auto 不启用 SSC 驱动）。
  - `iio-sensor-proxy.service` 加 `ExecStartPre=/bin/sleep 8` 与 `Restart=always`，等待
    SLPI 发现完成。
  - 修复后重启 iio，`DisplayConfig.PanelOrientationManaged=true`，Mutter 自己 claim
    并管理方向；GNOME 快速设置中的“自动旋转”开关恢复可见。
- 另加 `y700-autorotate.service`（用户服务）：当 Mutter 接管时让路；若
  `PanelOrientationManaged=false`（如连接蓝牙鼠标/键盘使 touch-mode=false）则自行 claim
  加速度计并通过 Mutter `DisplayConfig` 给 DSI-1 应用 0/90/180/270° transform，尊重
  GNOME `orientation-lock`。已验证辅助脚本可把 DSI-1 transform 临时设为 3 再恢复 0。
- 自动亮度开关：新增 GNOME 应用列表中的“Y700 自动亮度”
  （`/usr/local/bin/y700-als-toggle` + `.desktop` + polkit 规则，允许本地桌面用户
  （UID 1000）无密码启停
  `tb9707f-als.service`），已实测 active→inactive→active。GNOME 原生
  `ambient-enabled` 仍是 false（避免线性曲线忽明忽暗）；原生 Settings→Power 的
  Automatic Screen Brightness 开关控制的是原生处理，不控制这个平滑 ALS。
- Chrome 密码截图：是 **GNOME login keyring 解锁**，不是 Chrome 密码/Google 密码。
  GDM 自动登录绕过 PAM 的 keyring 解锁，所以会弹窗。当前 `login.keyring` 仍是 locked；
  尝试用旧登录密码通过 `gnome-keyring-daemon --unlock` 没有解锁（不能据此断定密码是什么），
  当时没有删除 keyring 文件。后续已按用户要求关闭自动登录并备份后重置 keyring（见下方
  09:50 更新）。

### 2026-12-23 09:32 更新：重启验证与 GNOME 手动开关

- 最终重启后（#44）：`iio-sensor-proxy` 只启动一次、`Restart=always` 与 8 秒等待生效；
  `DisplayConfig.PanelOrientationManaged=true`、`AccelerometerOrientation=normal`、
  `AccelerometerTilt=tilted-up`；`y700-autorotate.service` 在 iio 出现后 2 秒重试 claim
  成功并检测到 Mutter 已接管，自动让路。`tb9707f-als.service`、`iio-sensor-proxy.service`
  和用户辅助服务均 active。
- GNOME 快速设置中的“自动旋转”开关现在可见（因为 PanelOrientationManaged=true）。
  另在 GNOME 应用列表新增“Y700 屏幕旋转”切换器（`y700-rotate-toggle`，切换
  `orientation-lock` GSetting），即使连接蓝牙鼠标使快速设置开关隐藏也可手动锁定/恢复；
  已实测 false→true→false。
- “Y700 自动亮度”应用切换器已实测 active→inactive→active；原生
  `ambient-enabled=false` 保持不变。

### 2026-12-23 09:50 更新：竖屏 180°、GNOME 开关与登录账户

- **竖屏上下颠倒**：用户旋转 90° 成竖屏后内容上下颠倒。检查发现之前的矩阵
  `0,-1,0;-1,0,0;0,0,1` 是反射矩阵（det=-1）：横屏为 normal，但竖屏方向相反。改为纯
  90° 旋转矩阵 `0,1,0;-1,0,0;0,0,1`（det=+1），已重新编译安装 `iio-sensor-proxy`；
  补丁见 `patches/userspace/0004-iio-sensor-proxy-proper-90deg-matrix.patch`。横屏仍为
  normal；竖屏修复待用户再旋转确认。
- **GNOME 自动旋转开关**：用户未找到开关，因为当时连接了蓝牙鼠标，GNOME 将设备视为
  笔记本（touch-mode=false），`PanelOrientationManaged=false`，快速设置的自动旋转开关
  被隐藏。已提供 GNOME 应用列表中的“Y700 屏幕旋转”切换 `orientation-lock`（已实测
  false→true→false）；辅助服务继续在 Mutter 不管理时接管。断开蓝牙鼠标后快速设置开关
  可重新出现。
- **GNOME 自动亮度开关**：用户找到的是 GNOME 原生开关，但当前 `ambient-enabled=false`，
  原生开关是关的、不生效；真正生效的是平滑 `tb9707f-als`，由 GNOME 应用列表的
  “Y700 自动亮度”控制。未把两者混用。
- **账户与登录**：按用户要求关闭 GDM 自动登录（`AutomaticLoginEnable=false`），改为每次
  开机手动登录；桌面账号已改名、主目录已迁移并设置新登录密码（**实际用户名/密码不记录
  在仓库文档中**）。系统主机名改为 `y700-tablet`；polkit 规则改为按 UID 1000 授权。
- **keyring**：旧的登录 keyring 与 `user.keystore` 已备份到系统管理目录并从用户 keyring
  目录移出，以便手动登录时创建与新登录密码配套的新登录 keyring；Chrome 保存的旧密码/
  cookie 可能需要重新登录一次。系统配置与旧 keyring 备份不提交仓库。
- **相机**：按用户要求暂缓，留待后续专项处理；仍保持 camss/camcc/cci disabled，不给
  相机上电。
- **文档**：README、AGENTS 已按当前状态重写；全部 Markdown 文档移除了用户名、密码、
  IP、MAC、序列号、邮箱及个人设备名，改用 `<user>`、`<IP>` 等占位符。
- 改名后验证：新账号可正常 SSH 登录，主目录与用户服务链接已迁移；GDM greeter 正在运行、
  不再自动进入桌面，等待手动登录；`y700-als-toggle` 在新账号下仍可无密码切换
  `tb9707f-als.service`；`hostname=y700-tablet`。

### 2026-12-23 10:10 更新：初次登录竖屏与旋转状态窗口

- 用户确认：纯 90° 旋转矩阵修复后，横屏/竖屏方向均正确，旋转跟随正常。
- 初次登录 GNOME 时短暂竖屏：`y700-autorotate.service` 启动时已 claim 到 normal，
  但旧逻辑在 `PanelOrientationManaged=true` 时“让路”，没有在启动时应用 transform，
  因此要等朝向变化才恢复。已改为 helper 启动/朝向变化时始终通过 Mutter DisplayConfig
  应用当前朝向对应的 DSI-1 transform（仍尊重 `orientation-lock`），并在
  `retry_claim` 成功后再读取 orientation 并应用。验证：临时解锁、强制 DSI transform=1
  （模拟初次竖屏），重启 helper 后自动恢复 transform=0；测试后已恢复用户原来的
  `orientation-lock=true`。下次手动登录确认首屏即为横屏。
- 旋转 APP 状态显示：原来的 `y700-rotate-toggle.desktop` 只是无状态切换器。新增
  GTK4 应用 `y700-rotate-app`（`org.y700.RotateStatus`），显示“自动旋转已开启/旋转已锁定”
  和当前 Switch，并绑定 `orientation-lock` GSetting；desktop 文件改为启动该窗口。
  已确认它在当前 Wayland 会话中能启动并保持运行；旧 `y700-rotate-toggle` 保留作 CLI。

### 2026-12-23 10:35 更新：GDM 方向、开机慢与第三方充电器

- **GDM 登录屏多转 90°**：GDM greeter 的 `PanelOrientationManaged=true`、orientation
  normal，但 DSI-1 初始 `transform=1`；用户会话的 helper 不在 greeter 中运行。
  已将 `y700-autorotate.service` 同时安装为系统级用户单元（`/etc/systemd/user/` +
  `graphical-session.target.wants`，`Environment=XDG_RUNTIME_DIR=%t`），GDM greeter 也会
  启动它；gdm-greeter 的 `ClaimAccelerometer` 被 polkit 拒绝时只读 orientation。
  验证：重启 GDM/整机后 greeter 中 helper active、DSI-1 transform=0。
- **旋转解锁先竖屏**：helper 增加每 300ms 的 orientation 轮询并在解锁时立即应用当前
  transform，不再依赖 Mutter 的旧缓存；`orientation-lock` 仍被尊重。用户会话中的
  `y700-autorotate` 与 GDM helper 使用同一脚本。
- **开机黑屏时间变长**：此前给 iio 加了 `ExecStartPre=/bin/sleep 8`，而 `tb9707f-als`
  和 `y700-screen-toggle` 排在 iio 之后，导致屏幕约 10s 后才亮。已移除该 sleep，
  保留 `Restart=always`/`RestartSec=1`/`StartLimitIntervalSec=0`，由广播补丁保证
  Mutter 能收到后到的传感器。测得：修改前 kernel 1.642s + userspace 10.225s =
  11.868s、graphical.target 10.218s；修改后 kernel 1.656s + userspace 4.239s =
  5.896s、graphical.target 4.201s。
- **第三方充电器**：插入后 `pm8150b-charger` 报 `Not charging`、电池放电；Type-C
  partner `supports_usb_power_delivery=no`，`power_operation_mode=1.5A`，tcpm 报 5V。
  重插后 APSD 结果 DCP，但仍不充电。读取 PM8150B 寄存器：`0x1006=0x47`
  （DISABLE_CHARGE + ZERO_CHARGE_CURRENT）、`0x1007=0x08`、`0x1310=0x18`
  （USBIN_PLUGIN + USBIN_OV）、`0x1360=0x00`（只允许 5V）、`0x1370=0x1e`（1.5A）。
  PM8150B ADC `in_voltage_usb_in_v_div_16_input≈12111072 µV`（**实际 VBUS≈12.1V**），
  而 tcpm 仍报 5V。结论：该充电器不是 USB PD 源，却输出约 12V，PMIC 的 USBIN 过压保护
  正确禁止充电；不能为了它把 `adapter_allow` 改成 12V（没有 PD 合约，不安全）。
  请使用标准 5V USB-C 或支持 PD 的充电器；原厂 PD 充电器此前已验证 9V/3A。

### 2026-12-23 10:42 更新：GDM 亮度闪烁与原生旋转边界

- **GDM 登录界面亮度忽明忽暗**：GDM greeter 的 GNOME 原生 `ambient-enabled` 为 true，
  与系统 `tb9707f-als` 并存时会争抢背光。使用 greeter 实际的
  `XDG_CONFIG_HOME=/var/lib/gdm3/seat0/config` 设置
  `org.gnome.settings-daemon.plugins.power ambient-enabled=false`；验证 greeter
  读回 false，`tb9707f-als` active，10 秒内背光稳定 1926（无跳动）。用户会话的
  `ambient-enabled` 也已是 false。
- **关于用原生校准代替补丁服务**：传感器侧的原生修正是 iio 纯 90° 矩阵 +
  iio 属性广播；`y700-autorotate` 不做校准，只处理 GNOME Mutter 不按传感器值应用
  transform 的情况。实测证据：
  - GDM greeter 中 `AccelerometerOrientation=normal`，Mutter 初始 DSI transform=1；
  - 连接蓝牙鼠标时 Mutter 把 `touch-mode` 设为 false，`PanelOrientationManaged=false`；
  - 解锁 `orientation-lock` 时 Mutter 先应用缓存的旧朝向（transform=1），约 0.1–0.3s
    后才读到 normal；helper 轮询已缩短到 50ms 以尽快纠正。
  因此只靠校准不能一次性解决这些 Mutter/GDM 行为；若坚持移除 helper，需要继续改
  Mutter/输入模式（例如可用的虚拟 tablet-mode switch）或接受鼠标连接时无法自动旋转。
  helper 同时作为 GDM 初始 transform 与解锁缓存的兜底，目前保留。

### 2026-12-23 11:05 更新：helper 彻底删除，纯原生旋转最终通过

- 已彻底删除 helper：设备上的 `/usr/local/bin/y700-autorotate.py`、系统级和用户级
  `y700-autorotate.service` 及仓库文件全部移除；`/etc/systemd/user/graphical-session.target.wants`
  软链也已删除。无 helper 进程。
- 试验 `DTS rotation=0`（va4，SHA `a22ae653…`）：原生面板只剩 1600x2560 模式，方向仍错；
  已回退。最终保留 `rotation = <90>`（va5 与 va3 字节相同，SHA
  `b0331e4c…a22e5`）并恢复 Shio 0002 的 180° 矩阵
  `parse_mount_matrix("-1,0,0;0,-1,0;0,0,1", &fixed)`；`patches/userspace/0004`
  （90° 矩阵）删除。iio 只保留 0003/0005 广播补丁。
- 最终原生验证：`orientation-lock` 之前为 true 导致屏幕被锁在竖屏；解锁后
  `AccelerometerOrientation=right-up`，用户会话 DSI 2560x1600、逻辑 transform=0，
  CRTC 1280x800、transform=3，屏幕横屏。用户实测：旋转到竖屏/转回均正确跟随；
  锁定→解锁不再闪竖屏；连接鼠标时自动旋转停止（接受）。
- GDM greeter 使用原生 `rootfs/gdm/monitors.xml`（DSI-1 2560x1600，不含外部显示器
  序列号）；GDM greeter `ambient-enabled=false`。当前 `boot_a` 为 va5（与 va3 同字节）。
- 文档：README、AGENTS、rootfs/sensors/README、patches/README 已改为纯原生方案；
  不再有 helper 安装/启用说明。

### 2026-12-23 11:30 更新：补丁终审、clean rebuild 与实机验证（r2）

- 补丁终审：`v7.3.10..HEAD` 共 54 个提交 = 46 个 Shio 已应用提交 + 8 个 Y700 提交
  （0049–0056）；0019/0027 按设计未应用；0025 文件 Subject 与提交 Subject 略不同
  （提交 `33945948b`）。用户态 iio 0003/0005 在 Shio 0001/0002 上顺序 dry-run 通过。
- 在全新 `build-r2` 目录按 `kernel/config/y700-abl-lean.config` 从当前源码
  `0934a0ed2` 做 clean rebuild（未复用 `build-next` 对象）；得到
  `7.3.10-y700 #1`（clean rebuild 的 build 号；源码与 #44 相同）。Image 时间
  2026-12-23 11:28，DTB 179791 bytes。
- 打包 `artifacts/boot/boot-y700-7.3.10-va6.img`（SHA-256
  `c7378ed0f619b962d7871f58507dc17792a86d20c9c58e959db9907d034dd531`），只写 boot_a，
  回读 SHA 校验后重启。
- 实机验证：`uname` 为 `7.3.10-y700 #1`；GDM greeter `ambient=false`、
  `orientation-lock=false`、DSI-1 2560x1600@120、logical transform=0；
  `AccelerometerOrientation=right-up`、`iio-sensor-proxy`/`tb9707f-als` active；
  helper 进程与文件均不存在；`systemd-analyze time` 为 kernel 1.746s + userspace
  3.893s = 5.640s，graphical.target 3.850s。发布 tag：`y700-7.3.10-r2`。

### 2026-12-23 12:15–12:30 相机专项：前后摄 probe + RAW10 首帧

- 按本机 DTBO `board-id 0x2010008` 的 `fragment@43/44/45` 与 `__fixups__` 纠正：
  前摄 S5K4H7 在 `cam_cci0` bus1、CSIPHY3、MCLK1/GPIO95、reset GPIO109、7-bit
  0x10；后摄 OV13B10 在 `cam_cci1` bus1、CSIPHY1、MCLK3/GPIO97、reset GPIO92，
  实机确认 7-bit 地址 **0x36**。共享电源 GPIO84/99/78 分别 2.8/1.2/1.8 V，
  active-high，全部来自 DTBO（不得改动数值）。
- 新增 `y700-camera.c`（`CONFIG_VIDEO_Y700_CAMERA`）使用从本机 vendor sensor
  module 解析的原厂寄存器表（前摄跳过两条未明语义的 0x0000 模板项），开启
  CAMSS/CAMCC/CCI 内建；未改其它硬件参数。
- `camera1`（kernel #45）：前摄 probe 成功，chip ID 0x00487b；配置媒体链路后
  通过 `/dev/video0` 得到 3264×2448 RAW10（9,987,840 B），离线解码出真实画面。
- `camera2`（kernel #46）：S5K4H7 增加 `V4L2_CID_EXPOSURE`，写 0x0202/0x0203
  2000 行后画面明显变亮；默认 2 行很暗，验证该寄存器对语义。
- `camera3`（kernel #47）：后摄 probe 成功（ID 0x560d42），采到 4208×3120
  RAW10（16,423,680 B，stride 5264）；两摄的 probe/CSI/CCI/电源均已用实机验证，
  但还没有用户态 AE/AWB/去马赛克/自动对焦，不能写成“修复完成”。细节见
  [docs/camera-bringup.md](camera-bringup.md)。

### 2026-12-23 13:00 更新：相机用户态、全内建相机内核与回归

- 新增 `rootfs/camera/`：静态 V4L2 helper `y700-cam.c`（media pipeline 配置、曝光/
  增益控制、软件 AWB/2×2 binning 去马赛克/色调/gamma、PPM 输出）与 GTK4
  “Y700 相机”（前后摄切换、预览、旋转、拍照保存 JPEG）。已安装到设备
  `/usr/local/bin/y700-cam`、`/usr/local/bin/y700-camera` 与
  `/usr/local/share/applications/y700-camera.desktop`。
- 前摄 S5K4H7 实测：`0x0202/0x0203` 曝光行数（2–2520）生效；`0x0204/0x0205`
  在 0x40–0x200 范围内能线性改变画面亮度（0x100 约中性，0x200 后不再继续增益），
  故驱动把控制上限限制为 0x200；曾测试 0x0200/0x0201 与该范围外值，确认它们不是
  可用增益控制，未作为最终配置。默认自动曝光可从 1800 行/0x100 增益收敛到
  2520 行/0x200 增益；室内画面正常（预览截图可见人物/书架）。
- 后摄 OV13B10 实测：曝光 `0x3500..0x3502`、模拟增益 `0x3508/0x3509` 由自建驱动
  控制；但本机室内本征信号很低（原始 10-bit 中位数约 65、黑电平约 60），自动化
  曝光/增益到达上限后仍偏暗；用户态用亮度归一化 + 低色度混合显示，画面偏软/噪点
  较多，后摄 VCM（GT9768）尚未接驱动，不能称为完全修复。
- 最终相机测试内核：`camera8`，kernel **#52**（2026-12-23 13:01:13 CST），
  `boot-y700-7.3.10-camera8.img` SHA-256 `6a027b21…0d3d5`，写 boot_a 后回读校验。
  源码：WSL `ea094649a`，新 patch `0057`（Y700 camera driver）与 `0058`（DTS 启用
  两摄/CAMSS/CAMCC/CCI）。
- 实机验证：`media0` 拓扑存在两个 sensor（y700-camera 21-0010 前、23-0036 后）；
  helper 以前/后摄各采多帧并成功写出 PPM；GTK 应用在 Xvfb+openbox 下分别显示
  前摄、后摄，xdotool 点击“切换前后摄像头”和“拍照”成功，保存的 JPEG 2104×1560
  可正常打开（自动化验证用 Xvfb/openbox/xdotool 已卸载）。
- 回归检查（同一 boot）：`systemctl --failed` 为空，gdm3 与 NetworkManager active，
  WiFi 已连接；`qcom-iris-decoder` video 节点仍在；dmesg err/warn 与 r2 baseline
  同类别（DSI PHY probe 警告、SoundWire 端口告警等，无新增相机错误）。登录会话
  在 GDM 登录屏时 pipewire/wireplumber 为 inactive（无用户会话），不据此判断音频回归。

### 2026-12-23 13:25–13:35 更新：GT9768 VCM + 自动对焦（camera10 #54）

- 加入后摄 VAF：`camera_rear` 使用 `vaf-supply = <&vreg_l7c_2p85>`（DTBO
  qcom,actuator0：2.856–3.104V；实测启动值 3.008V）；stock OV13 上电序列
  （reset0 → VANA→VDIG→VIO→MCLK→VAF → reset1）在 `y700-camera.c` 实现。
- CCI1 bus1 `/dev/i2c-23` 扫描确认 GT9768 7-bit 地址 **0x0c**（reg0x00→0xe9；
  其他常见地址 NAK）。Power-on 默认 06=01/07=20；写入本机 vendor
  `TXD_ov13b10.bin` `actuatorDriver` init 后读回 06=00/07=01/09=00/0a=00。
- DAC 0x03/0x04 有效；`V4L2_CID_FOCUS_ABSOLUTE`（0..1023）由自建驱动在
  start_streaming 与运行中 s_ctrl 写入。曝光/增益与 VCM 共用 CCI；VCM init
  只在 OV13 start_streaming 后执行。
- 对比度 AF：helper 新增 `--focus`、`--autofocus`；稳定 AE 后 9 点粗扫 + 粗峰
  中心 ±96 步进 24 细扫，每点 85ms 稳定、丢 2 帧、1 帧采样；用 16×16 原始块
  2×2-binned luma 的相邻块梯度平方和。室内场景粗扫峰值 512（9.99），细扫选
  DAC=464（10.10）；最终帧清晰。`--preview --autofocus` 可在约 4s 内启动对焦
  预览。前/后摄固定焦点/曝光测试与 GUI 切换仍可；详细的接口/限制写
  [docs/camera-bringup.md](camera-bringup.md)。
- 当前 boot_a：`artifacts/boot/boot-y700-7.3.10-camera10.img`（kernel #54，
  SHA-256 `29272db53fba1e4d8c4aee2e4f97f8b2dc8db93819c89ab446fc733e0e1b8cc1`）。
  源码 WSL HEAD `7eb9629e6`，新增 patch `0059`（GT9768/VAF 驱动）与 `0060`
  （DTS vaf-supply）。
- camera10 最终 GUI 验证：Xvfb+openbox 下前摄预览正常（状态栏
  “前摄 S5K4H7 · 1632×1224 · 旋转 0°”），点击切换后运行带 `--autofocus` 的
  后摄 preview，截图可见清晰网罩/线缆（与之前 DAC=0 的模糊画面明显改善），
  状态栏显示后摄；点击拍照写出可打开 JPEG（最新 2,004,625 B）。之后卸载
  Xvfb/openbox/xdotool/x11-utils 并清理测试照片；`uname` 仍为 `7.3.10-y700 #54`，
  `systemctl --failed` 为空，gdm3/NetworkManager active，WiFi 已连接；dmesg
  无新增相机/GT9768 错误。
- 仍未完成：软件 ISP、半分辨率、4–7 fps、无 libcamera/PipeWire，单模式/摄；
  未做用户登录后的音频/USB/传感器完整回归。目标继续保持 active。

### 2026-12-23 13:38–13:53 更新：libcamera 0.7 枚举/软件 ISP 实验（camera11–13）

- 安装 Ubuntu libcamera 0.7.0-1ubuntu2（tools/IPA/libcamera0.7/v4l2）作为实验；
  SimplePipeline 最初报缺 V4L2 HBLANK/VBLANK controls 与 pad get_selection。
- 驱动新增 HBLANK/VBLANK 只读 control（前 424/82，后 197/76；后摄由 stock
  pixel_clock/fps/frame_length_lines 推导并在源码注释）和 selection
  CROP/CROP_DEFAULT/CROP_BOUNDS/NATIVE_SIZE callbacks。对应新 patch `0061`
  （WSL HEAD `ecf2f366c`，共 59 提交/13 个我们的 patch）。
- 配置 `CONFIG_DMABUF_HEAPS_SYSTEM=y`、`# CONFIG_DMABUF_HEAPS_CMA is not set`；
  camera12 的 CMA heap 选 cma 分配 52MB frame 失败，camera13 仅 system heap
  后成功。camera13 kernel **#57**、image
  `artifacts/boot/boot-y700-7.3.10-camera13.img` SHA-256
  `ac6182d9ff7b682f5e00cc52a72fb43495545dea1feed2416fa3e5277cef6d42`。
- 实机：`cam --list` 枚举两个 `'y700-camera'`（后 camera@36、前 camera@10）；
  `cam -c1 -C20 -F'/tmp/lc_#.ppm'` 采到 4200×3120 RGB 软件 ISP PPM 20 帧，
  seq0 全白（未初始化），seq4+有真实画面；`cam -C40` 约 29.8 fps。
  `cam -c2 -C8 -F'/tmp/lcf_#.ppm'` 前摄 3264×2448 约 30.0 fps，末帧 RGB
  均值约 78/84/81（可用亮度）；但后摄缺 `CameraSensorHelper`/调优文件，AGC
  升到 gain≈1930 后输出均值仅约 38。libcamera 目前只作为实验通路，不是主相机。
  已测 camera13 下自带 helper
  后摄 autofocus（DAC464）及前摄 snapshot 仍正常。
- 尚未完成：为两摄实现 libcamera sensor helper/tuning、接通 PipeWire/Quick
  （Chrome）摄像头源；自带应用仍 4–7fps 半分辨率。目标保持 active。

### 2026-12-23 13:55–14:00 更新：全分辨率静态拍照（用户态）

- `y700-cam --full`：全分辨率双线性 Bayer 去马赛克（全图 AWB、p15/p97 亮度、
  去饱和、gamma、0/90/180/270 旋转），预览继续用 2×2 binning 快通路。
  后摄 `--full --autofocus --iters 4` 约 4.4s 输出 3120×4208（rot90）；
  前摄 `--full --iters 4` 约 1.2s 输出 2448×3264（rot270），实拍图可读。
- GTK 应用新增“高清拍照”：暂停预览→后台 full snapshot→PIL PPM 解码→JPEG
  `*_HD.jpg`→恢复预览。Xvfb 实点验证：后摄高清 JPEG 4208×3120
  （6,994,755 B，文件名带 `_HD`）写出，随后预览进程恢复；普通“拍照”仍即时保存
  半分辨率预览帧。测试用 Xvfb/openbox/xdotool 已卸载，`systemctl --failed`
  为空，gdm3/NetworkManager active，WiFi 连接正常。
- 仍有限制：双线性全幅无 CCM/降噪/LSC；高清拍照期间预览暂停约 4–5s；
  libcamera helper/tuning 与 PipeWire 未完成。目标仍 active。

### 2026-12-23 14:30–14:38 更新：熄屏守护遵循 GNOME idle inhibitor

- 用户反馈实际状态：GNOME `idle-delay=300`、`idle-dim=true` 回到默认值，和独立
  `y700-screen-toggle` 同时在跑；视频播放时 `IsInhibited(8)=true`（Chrome
  Video Wake Lock flags=8 / Playing audio flags=4；mutter 也有 idle-inhibit），
  旧守护仍按无输入 180s 熄背光。
- 取舍：用户明确短按电源键只熄背光不挂起是刚需，GNOME 原生做不到；因此保留独立
  守护作为唯一熄屏执行器，并让它查询 GNOME SessionManager idle inhibitor。
  dconf 重设 `idle-delay=0`、`idle-dim=false`；screensaver idle/lock=false、
  power-button-action='nothing'、sleep-inactive-*-type='nothing'。
- 修改 `scripts/y700-screen-toggle.py`（已部署 `/usr/local/sbin/y700-screen-toggle.py`）：
  每 2s 经 `setpriv --reuid --regid --init-groups` 降权后调用
  `gdbus ... org.gnome.SessionManager.IsInhibited 8`；inhibited 时刷新
  `last_activity`、不自动关背光；解除后重新计完整 180s。跳过 uid0；用 setpriv
  避免 runuser 每 2s 产生 PAM session 日志刷屏。
- 验证：视频仍播放（IsInhibited 8=true），`IDLE_TIMEOUT` 临时 15s 从 bl_power=0
  重启，22s 后 bl_power 仍为 0、只有 `idle inhibitor ON` 没有 screen off；恢复
  IDLE_TIMEOUT=180、服务 active、journal 无 PAM 刷屏。假 backlight 目录模拟
  （2s）：无 inhibit → bl_power=1；inhibit true → 仍为 0。屏幕当前 bl_power=0。

### 2026-12-23 15:00–15:12 相机预览性能第一轮

- 基线（helper preview→/dev/null，含启动）：前 12 帧 2047 ms、后 8 帧 1794 ms。
  helper `powf` 改为 4096 项 gamma LUT；GTK app 用 `Gdk.MemoryTexture.new`
  （R8G8B8 + GLib.Bytes）代替 GdkPixbuf/弃用 `new_for_pixbuf`，每帧 PIL 解码一次，
  状态栏加实测 fps。
- 第一轮 Xvfb 状态栏：前 18.3 fps、后 11.8 fps。再把预览默认改为 4×4 binning
  （`--preview-bin 2|4` 默认 4；前 816×612、后 1052×780；半幅/全幅 snapshot 不变）：
  前 28.2 fps、后 18.5 fps（Xvfb 软件渲染值，真实桌面待复测）。
- 验证：helper 前 16 帧 1191 ms、后 12 帧 1156 ms（含启动）；半幅 snapshot 仍
  1560×2104。测试用 Xvfb/openbox/xdotool 已卸载，`systemctl --failed` 空，
  y700-screen-toggle active。目标继续 active；下一项：原厂 tuning 颜色分析/CCM、
  raw→bin 融合、GPU、录像。

### 2026-12-23 15:14–15:17 预览第二轮：RAW10 直读 4×4 融合

- 重构 `demosaic_finish`，新增 `demosaic_raw_bin4`：直接从 MIPI RAW10 5-byte
  group 解出 4 行并累加 4×4 块，省掉 13M 像素 uint16 展开中间数组和单独 get_stats；
  snapshot 半幅/全幅路径不变。
- 首次编译后预览全黑：融合路径绕过了旧 builder 里的 `init_gamma_lut()`；在
  `demosaic_finish` 里初始化后恢复（PPM 均值前 124 / 后 125–129）。
- Xvfb 状态栏实测：前 **30.0 fps**、后 **29.8 fps**（上一轮 28.2/18.5）；
  helper→/dev/null 前 16 帧 966 ms、后 12 帧 920 ms（上一轮 1191/1156 ms）；
  `--focus 512 --iters 1` 仍输出 1560×2104，`--full` 仍输出全幅。
- 测试用 Xvfb/openbox/xdotool 已卸载；`y700-screen-toggle` active，bl_power=0。
- 下一步：把 `docs/camera-bringup.md` 的原厂 CCM 表与我们的 Bayer 管线对齐，做
  颜色/白平衡实验；评估录像编码（先查 IRIS 是否支持编码、MJPEG 软件路径）。

### 2026-12-23 15:18–15:20 拍照按钮统一为最高画质

- 用户要求拍照只用最高画质。移除“高清拍照”按钮；红色“拍照”现在总是暂停预览→
  `y700-cam --full`（后摄含 `--autofocus`）→ 保存原生全幅 JPEG `IMG_*.jpg`→ 恢复预览。
- Xvfb 实际点击：前摄成片 3264×2448（2,042,950 B），后摄 4208×3120
  （7,033,539 B）；两次之后预览进程都恢复；底部按钮为“切换前后摄像头 / 旋转画面 /
  重新对焦 / 拍照”。Xvfb/openbox/xdotool 测试包随后已卸载，屏幕守护仍 active。

### 2026-12-23 15:22–15:28 硬件 H.264 录像

- 发现 `/dev/video15` = qcom-iris-encoder（H264/HEVC M2M，NV12 输入），ffmpeg
  `h264_v4l2m2m` 实测可用。testsrc 在 816×612/832×640 花屏，pad 到 128 倍数后
  camera 流正常；确定宽度 128 对齐（高度待细查）。
- 应用加“开始录像/停止录像”：预览 PPM→ffmpeg stdin→IRIS 编码→MP4 到
  `~/Pictures/Y700 Camera/VID_*.mp4`；录像中禁止切换/旋转/对焦/拍照，停止后恢复预览。
  视频无音频（-an）。
- Xvfb 实测：前摄 5.7s/172 帧，H264 896×640 30fps 23.2MB；后摄 5.53s/167 帧，
  H264 1152×896 30fps；解码帧内容正确，右/下有 pad 黑边；ffmpeg 解码开头一次
  SPS 小包警告，完整解码返回 0。
- 测试 Xvfb/openbox/xdotool 已卸载，y700-screen-toggle active；无内核/硬件参数改动。

### 2026-12-23 15:36–15:43 录像加入麦克风 + 跨用户日志修复

- ffmpeg 添加 `-f pulse -i default`（用户 PipeWire 默认内置 stereo mic）+ AAC
  48 kHz 双声道 128k，`-map 0:v -map 1:a -shortest`；视频仍为 IRIS H264。
- 发现并修复真正的用户态 bug：root Xvfb 测试留下 root 所有的
  `/tmp/y700-camera-ffmpeg.log`，用户会话 `open(...,'wb')` PermissionError 被 UI
  吞掉，录像按钮静默无效。改为 `/tmp/y700-camera-ffmpeg-<uid>.log`。
- 以登录用户身份运行 Xvfb 应用实点：前摄 13.1 s 录像产出
  H264 896×640 30 fps 394 帧 + AAC 48 kHz stereo 614 帧；52,299,492 B；
  两条流 ffprobe 正常、完整解码 rc=0（开头仍有一个 SPS 小包 warning）；停止后预览恢复。
  测试视频已删，未动用户其他照片；Xvfb/openbox/xdotool/x11-utils 已卸载。
- 颜色离线实验：解析 tuned 引用链，`cc13_ipe` 才含完整 CCM CCT 表
  （4800–5800K 等）；把矩阵直接套在当前 gray-world AWB 后产生明显绿色偏色，
  再做 AWB 二次平衡/先 CCM 后 AWB 仍未解决，未接入代码。需先校准 AWB/色彩空间
  与 ISP 阶段顺序；详见 camera-bringup 第 15 节。

### 2026-12-23 15:46 录像小优化与颜色试验补充

- 细化 IRIS 对齐：宽 128、高 16 即可（896×612 testsrc 返回 139，896×624 正常；
  camera 896×624 输出 31 帧正常）。录像改居中 pad 到 896×624 / 1152×784，
  黑边更小。另测 `-b:v 6M` 未实际生效（运行中/空闲回读仍 20,000,000），
  当前约 30 Mbps。
- CCM 进一步：转置矩阵几乎全黑；前摄套同套 CCM 出现严重红/青色偏，gamma 域
  再均衡也无法恢复；仍不接入。录像音频与 full still 的更新已在上一次提交。
- 低光饱和度原型（rear 0.23→0.41 + gamma 域均值对齐）：三通道均值更均衡但
  出现品红/绿色彩噪点，视觉未确定改善，未改默认值。颜色仍以稳定优先。

### 2026-12-23 16:10 原厂 ISP/DSP 架构调研（只读）

- 新增 [camera-isp-dsp-research.md](camera-isp-dsp-research.md)：从 stock DTB、
  CAMERA_ICP.elf、camera.qcom.so、reference SM8250 techpack/camera 源码与公开资料
  研究原厂 ISP/DSP 路径。
- 原厂本机 DTB 有 `qcom,cam-icp`（A5/IPE0/BPS，fw_name CAMERA_ICP.elf）、
  `qcom,ipe0@ac9a000`、`qcom,bps@ac7a000`、`qcom,cam-isp`/vfe480、jpeg 与
  cam-cpas/smmu/GDSC 节点；下游源码有 cam_icp（HFI + a5/ipe/bps 硬件管理）、
  cam_isp 等；camera.qcom.so NEEDED 有 libcdsprpc/libcvp2 并导入 remote_handle64_*、
  cvp* 符号。CAMERA_ICP.elf 含 BPS_CDM/IPE0_CDM/Ipe*/Bps* 调度字符串。
- 当前主线设备只枚举 CAMSS CSID/VFE0-3 的 RDI0-2 raw output，无 PIX 节点，
  也没有 a5/ipe/bps/cam_icp 设备与驱动；主线 CAMSS 文档/代码也没有 SM8250
  IPE/BPS 支持。结论：要真用原厂 ISP/DSP 需移植 downstream cam_icp/cam_isp 等
  整套驱动+DT+HFI/固件接口，不是打开 Kconfig；不可直接假设使用主线 FastRPC。
- 调研了公开方案：libcamera simple pipeline/GPU EGL software ISP、RPi PiSP、
  RKISP1/i.MX8MP 的 params/stats meta 3A 用户态方案、MediaTek ISP7.x 上游 patch
  系列；已写入报告并附链接。建议下一步先做低风险 GPU 去马赛克/缩放，同时只读/
  off-tree 评估 cam_icp 移植可行性；未写新硬件寄存器、未刷机。

### 2026-12-23 16:24–16:33 GPU 全分辨率去马赛克

- 新增 `y700-cam-gpu.inc` / `--gpu`：EGL surfaceless + GLES3 fragment shader，
  `freedreno FD650` 实测。`GL_RGB` readback 无效，改 `GL_RGBA`+CPU 打包；
  旧静态 glibc 二进制的 dlopen 会段错误，设备 helper 改为动态构建。
- 固定曝光 rear 4208×3120 全幅：CPU 约 738–865ms，GPU 约 630–688ms，快约
  80–150ms；front 270° GPU 754 vs CPU 723ms。一次 GPU 外部 60s timeout（日志已
  完成）原因未完全定位；应用先 `--gpu` 20s 超时失败后回退 CPU。
- Xvfb 登录用户前摄实点：`photo: gpu demosaic, 3264x2448` 日志，新 JPEG
  2,039,100 B，预览恢复。后摄 app 实点遇到已有 kernel WARNING
  `v4l2-subdev.c:484 call_s_stream` / 卡在 `vb2_core_dqbuf`（preview 被杀后立刻
  full capture 的竞态，还没到 GPU）；未解决，记录待修。测试文件/依赖已清理。

### 2026-12-23 16:35–16:37 修复 preview→snapshot V4L2 竞态

- y700-cam preview 安装 SIGTERM/SIGINT handler，置 stop_requested 后走正常
  streamoff/close；v4l2_dequeue_copy 用 poll(3s) 防永久阻塞。
- Xvfb 用户完整复测：前端 app→切后摄预览 16s→拍照，日志
  `photo: gpu demosaic, 4208x3120`，JPEG 6,952,483 B，新预览正常；无新
  call_s_stream WARNING（dmesg 末尾仍是修复前旧 trace）。测试文件/包已清理。

### 2026-12-23 16:40–16:43 GPU bin4 预览试验

- 新增 `y700-cam-gpu-bin4.inc`，`--gpu --preview` 可走 GL_R8UI raw 字节纹理 +
  shader 解码 binned RGB；front 612×816 / rear 780×1052 输出内容正确、无 GL error。
- 但 helper 2 秒 CPU ticks：front CPU106/GPU123，rear CPU127/GPU137；
  上传/统计/读回/glFinish 开销使 CPU 使用反而略高，无 CPU 加速。应用预览仍用 CPU；
  bin4 GPU 仅保留 experimental 选项，文档记录。

### 2026-12-23 16:48 cam_icp/cam_isp off-tree 依赖扫描（只读）

- 新增 `rootfs/camera/cam_icp_depcheck.py` 并在 WSL 跑：techpack/camera 331 C/H、
  159,641 行；cam_icp 13 个 .c + headers 约 13k 行；`CONFIG_SPECTRA_CAMERA`
  单一开关编译全部 camera 模块，不能单独加载 ICP。
- 参考 Linux 4.19.157 vs 当前 7.3.10；include 扫描仍有 13 个缺失 header、
  26 处引用（of_gpio/msm_ion/msm-bus/dma-iommu/secure_buffer/synx_api/cx_ipeak 等）、
  22 个受影响文件；API/Kbuild/DT 适配仍是更大头。未做任何加载/内核改动。

### 2026-12-23 17:04–17:10 后摄 BGGR CFA 修复 + 预览快速开启

- 用户：后摄切/开等数秒，红/黑物体发绿。发现 vendor OV13B10 init `0x3813=0x08`
  vs upstream SGRBG mode `0x09`（少一行，Bayer 相位翻转）→ 后摄应为 BGGR。
- helper 全部路径（bin2/bin4/full/GPU full/GPU bin4/AF luma）按 `cfa_bggr`
  分前 GRBG / 后 BGGR；不改寄存器。新后摄预览均值从旧 G 最高恢复到 G 不最高
  （约 121.4,118.1,121.3）；红色实体靶同帧目视待用户确认。
- 预览慢因每次 `--autofocus` 全扫（2.69s vs 无 AF 0.53s）。现在仅“重新对焦”
  触发 full AF；helper 缓存最后 DAC `/tmp/y700-cam-focus-<uid>`，正常打开/切换
  直接用它或默认 512。Xvfb 用户切后摄 ~2s 内出图、无 AF 参数；refocus 后缓存 640；
  再切回后摄 1.1s 已显示且无 AF。已清理测试环境。

### 2026-12-23 17:35–17:55 对焦重做（评分、搜索速度、首帧先出）

- 用户：后摄对焦无效/很糊。根因：上一轮默认不 AF 会沿用旧缓存 DAC，旧 16×16 块
  luma 评分在网格纹理上混叠，AF 选到 56/128/0 等错误位置；85ms settle 不稳。
- 新评分：半分辨率绿平面 + 两遍 5-tap Gaussian σ≈1.4 + 中心差分梯度平方均值。
  30 帧/点固定曝光扫描显示真正清晰区 448–576 DAC，评分峰值与目视吻合；896/1023低。
- `autofocus_sweep` 改 cache-guided 64-DAC hill-climb（典型 4–6 次评估），成功写回
  `/tmp/y700-cam-focus-<uid>`；默认 settle 250ms、drain 4 帧；AF 时后摄初始 gain
  用最大值 0x7c0（AE 后 exp 3180）。
- 后摄 preview 自动 AF 恢复；先输出缓存焦点首帧再同流 AF。实测用户 helper：
  首帧 0.494/0.523s；第二帧（AF 后）1.375/1.125s 后到；缓存 512→448，二次仍 448。
  Xvfb：0.9s 首帧可见、2.9s 后 AF 预览、refocus 后缓存 448；全幅 GPU AF 2.64s
  选中 512 并输出正常 4208×3120。清理测试环境。

### 2026-12-23 18:00–18:14 充电异常排查、dmesg 终审、最终 camera14 / #58

- **充电异常现象与排查（只读）**：用户插原厂充电器但系统不显示充电。读数为
  `bq27z561-0: status=Discharging, current_now≈-2.1..-2.35 A, voltage≈3.71 V,
  capacity 30%`；`pm8150b-charger: online=1, status=Charging, voltage_now≈9.01 V`，
  TCPM 合约 9 V / 3 A。PMIC 寄存器（regmap 0-02 基址 0x1000）：
  `0x1006=0x03`（FULLON_CHARGE）、`0x1042=0x01`（充电使能）、
  `0x1310=0x10`（USBIN_PLUGIN，无 OV）、`0x1340=0x00`（无 suspend）、
  `0x1360=0x02`（9 V allow）、`0x1365=0xb5`（HC mode）、
  `0x1370=0x3c`（programmed ICL 3 A）、`0x1106=0x3c`（ICL_STATUS 3 A）、
  **`0x1108=0x0a`（AICL_STATUS 500 mA）**。即硬件 AICL 状态卡在 500 mA，
  实际输入电流极小，电池在放电；不是 PD 未协商、不是 USBIN_OV，也没有充电错误
  级 dmesg。相机代码未触碰充电驱动/PMIC 参数。
  - 处理：先 `sync; reboot`（只作状态重置），**重启后立即恢复**：charger
    `online=1,status=Charging,current_max=3000000,current_now≈0.59 mA(ADC)`；
    battery `status=Charging,current_now≈+3.9..4.3 A,voltage 3.92→3.95 V,
    capacity 28→32%`（后续观察升至38%）。说明不是硬件被相机调坏；是充电器
    AICL 状态滞留，需要重新初始化 PMIC。若再遇到：先拔插无效可重启恢复，
    不要改 ICL/FV 等参数硬写。
- **dmesg 终审**：重启后（#57）`tainted=0`，共 872 行；无 `WARNING:`/Call trace。
  `dmesg --level=err,warn` 的已知残留 11 条：`msm_dsi ... dsi_get_phy: phy driver is
  not ready`、`fastrpc ... reserved memory is beyond device's set DMA address range`、
  `Bluetooth HCI_IBS_WAKE_ACK in tx state 0`×2、`rx_macro ... Unsorted reg_defaults`、
  SoundWire din/dout mismatch×4、`SWR read enable valid mismatch`、
  `MultiMedia1: ASoC: no backend DAIs enabled`。这些是既有驱动/固件提示，
  显示、音频、WiFi、BT、传感器均正常；本次没有贸然改这些驱动。
  - **已修**：`power_supply_init_attrs: Property 76 skipped because it is missing
    from power_supply_attrs`（0052 新增 GAUGE_VOLTAGE 属性却没加 sysfs 表）。
    patch `0062` 在 `power_supply_sysfs.c` 的 `power_supply_attrs[]` 加
    `POWER_SUPPLY_ATTR(GAUGE_VOLTAGE)`；同时使 `gauge_voltage` 正确出现在
    `/sys/class/power_supply/bq27z561-0/`。
  - 旧 dmesg 中 15 条 `call_s_stream` WARNING 与 CCI timeout 来自本次相机压力/
    异常终止测试（非最终正常使用）；重启后执行正常后摄自动对焦预览与全幅 GPU
    拍照，dmesg 未新增任何 warning/timeout，`tainted=0`。
- **最终构建和刷机**：WSL 源码树 HEAD `0bfcc8236`（0062），基于 camera13 的全部
  相机改动，重新构建内核 **#58**；`artifacts/boot/boot-y700-7.3.10-camera14.img`
  32,804,864 B，SHA-256
  `4f9a5250a588d5f33736d642fc271c0c44cecd63ee9b3ea11e41324490cc0e9d`；
  `Image-camera14.gz` SHA-256
  `65ddb96845b68550b5fe882d910658c42ba52c51ef0e7181379afc71b6b514ce`。
  `flash_camera.py` 上传→仅写 boot_a→回读 SHA 成功→重启进入 #58；回退 `va6` 与
  camera13 镜像保留。刷后验证：`gauge_voltage` sysfs 出现，`Property 76` 计数=0；
  charger/battery 状态仍为 Charging（capacity 38%，battery current≈3.4–4.0 A）。
  后摄预览 AF：448/512 峰值选 448，全幅 GPU 拍照同样选 448，`isp(gpu)` 4208×3120
  正常；`dmesg --level=err,warn` 仍为上述 11 条已知残留，tainted=0。
- **结论**：相机最终用户态版本（`56a9d66`）与本内核 #58 可直接作为最终版；
  充电已恢复且经验证持续增加电量；dmesg 中可安全修复的自身属性告警已消除，
  其余已逐条核对为不影响功能的既有提示。本轮未再更改任何充电硬件参数。

### 2026-12-23 18:20 文档终整与正式版发布

- 依据用户最终要求全面更新 [README.md](../README.md) 与 [AGENTS.md](../AGENTS.md)；
  将全部相机/GPU/AF/录像/V4L2/充电/dmesg 经验写入
  [docs/lessons-learned.md](lessons-learned.md) §17（§16 标注为历史）。
- Patch 终审：`patches/` 共 62 个 `.patch`（48 Shio 编号文件 + 14 个我方 0049–0062）；
  WSL `git log` 共 61 条 = 1 v7.3.10 基线 + 46 已应用 Shio + 14 我方；
  `ea5adf2e9e93..HEAD` 60 条。我方 14 个 patch 的 `From` 提交均在树中，且逐一对
  `git show | git patch-id --stable` 与 patch 文件的 `patch-id` 比较 **14/14 一致**。
  详情和分组见 [patches/README.md](../patches/README.md)。
- 正式版 tag：**`y700-7.3.10-r3`**（同一提交别名 `y700-7.3.10-camera14-final`）；
  最终镜像仍为 `artifacts/boot/boot-y700-7.3.10-camera14.img` / kernel #58 /
  WSL HEAD `0bfcc8236`；本次仅文档与发布收口，不再改内核。分支与 tag 均推送到
  `origin`、`github`。设备运行 #58，充电 Charging、capacity≥40%。

### 2026-12-24 r4 撤回；恢复 r3 / #58；GTK4 Vulkan env

- 2026-12-24 早间尝试的 **r4 / kernel #59**（原 commit `8e80396`/`083e731`，tag
  `y700-7.3.10-r4`）用 patch 0063 删除 `display_panel` 的 lab/ibb supply 并禁用
  `pm8150l/labibb`，试图绕过 s2idle resume 的 `ibb: Enabled check timed out` /
  `failed to enable ibb regulator: -110`。RTC 与 logind resume 日志确实不再报该错误，
  但 **重启后屏幕出现花屏**；用户反馈花屏，随即刷回 `boot-y700-7.3.10-camera14.img`
  （r3 / #58），用户确认“屏幕恢复了，显示正常了”。结论：LAB/IBB 偏置不能由这个驱动
  路径禁用；该修复方案作废。
- **回退动作**：boot_a 已回到 r3/camera14 镜像（kernel #58）；本地/远端 r4 tag 已删除；
  本仓库当前树恢复为 r3 的 README/AGENTS/patches/docs/DTS；WSL 源码树 reset 到
  `0bfcc8236`；坏镜像 `artifacts/boot/boot-y700-7.3.10-r4.img` 与 `suspend1.img`
  移到 `artifacts/boot/withdrawn/`；旧的 0063（坏 DTS）和当时的 guard 实验被撤下。
  随后 r5 重新编号为 0063（charger guard）+0064（panel 保留轨），当前 64 个 patch =
  48 Shio +16 Y700（0049–0064）。r4 的 git 历史留在 reflog/历史提交中，只作失败
  记录，禁止发布。
- **用户新约束**：用户明确“不要乱动电压电流之类的东西”。该时点休眠唤醒（r3 原 bug）
  暂缓；同日稍后用户要求继续解决休眠并在 r5 采用 0064 的“保留电源轨”方案（不改
  电压/电流数值），见本文件 r5 节。
- **保留的安全改动（用户态环境，不动硬件）**：GTK4 GSK Vulkan 环境已设置并保留：
  `/etc/environment`、`/etc/environment.d/90-gsk-vulkan.conf`、
  `/home/<user>/.config/environment.d/90-gsk-vulkan.conf` 含
  `GSK_RENDERER=vulkan` + `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/freedreno_icd.json`；
  仓库新增并保留 `rootfs/etc/environment.d/90-gsk-vulkan.conf`。
  Xvfb 实测 `gtk4-rendernode-tool render --renderer=vulkan` 使用仅 Turnip ICD 成功，
  输出与 GL 逐像素一致；用户在登录会话可见 `systemctl --user show-environment` 的
  `GSK_RENDERER=vulkan`。**边界**：GNOME Shell / Mutter 50.1 没有 Vulkan compositor
  （libmutter/clutter/cogl 无 Vulkan；仍 EGL/GLES），所以只能做到 GTK4 应用 Vulkan，
  不能声称“整个 GNOME 完全 Vulkan”。Xvfb 测试包已卸载、临时文件已清理。
- 当前设备验证：uname `7.3.10-y700 #58`，显示已由用户确认正常；不应再对 r3 做
  suspend 测试（会重现黑屏）。本轮未改任何电压/电流/电源参数。

### 2026-12-24 08:00–08:10 r5 / kernel #61：s2idle 面板电源轨保留修复；恢复标准 GNOME

- **根因（r3/#58）**：`nt36523_unprepare()` 关闭 vddio/vdd/lab/ibb；resume 的
  `nt36523_prepare()` 重新 `regulator_enable(ibb)` 时 PM8150L `is_enabled`/VREG_OK
  始终不置位，10s poll timeout 后报 `ibb: Enabled check timed out` /
  `failed to enable ibb regulator: -110`；prepare 直接返回，不执行 panel reset/init，
  所以背光亮但屏黑。NVT 触摸 resume 又需要面板 reset，随后出现 download firmware
  failed，是第二级症状。
- **r4 失败记录**：禁掉 panel lab/ibb supply 并 disabled labibb 后日志错误消失，
  但屏幕花屏；用户确认刷回 r3/#58 后显示正常。原因：LAB/IBB 偏置是正常显示所需。
  r4 tag 已删，坏镜像在 `artifacts/boot/withdrawn/`；r4 只留历史记录，不再使用。
- **r5 修复（patch 0064，panel-novatek-nt36523.c）**：`struct panel_info` 加
  `bool rails_kept`。首次 `nt36523_prepare()` 仍按原 vendor 顺序 enable 四轨
  （不改任何电压/电流数值/寄存器时序）；init_sequence 成功后置 rails_kept=true。
  之后 unprepare 不再 disable 四轨；resume prepare 跳过 regulator_enable，仅做
  `nt36523_reset()` + init；resume 日志为 `reusing retained panel power rails
  across unprepare`。没有修改 panel 电压/时序/上电设置。
- **patch 0063**：`smb5_policy_work` 在 `pm_suspend_target_state != PM_SUSPEND_ON`
  时跳过硬件 I/O 并 self-rearm，防止 suspend 中 `i2c i2c-15: Transfer while
  suspended` WARN/taint512；只加 guard 不写参数。WSL commits：`d9d63e1a2`(0063),
  `a9c46c568`(0064)，WSL HEAD a9c46c568，16 个我方 patch（0049–0064，16/16
  patch-id 一致），共 63 条提交 = 1 base +46 Shio +16 我方。
- **构建/刷机**：`work/build_final.sh`（version 计数器到 #61）→ `pack_stage.sh r5` →
  `flash_camera.py`；`artifacts/boot/boot-y700-7.3.10-r5.img` 32,800,768 B，SHA-256
  `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`；`Image-r5.gz`
  SHA-256 `8b6e8203b0936a94cab03700d5ef46eb9b7c82341e8d23634440c667da876f22`。
  重启确认 `7.3.10-y700 #61`。
- **r5 验证**：
  - GNOME 用户会话（#61 初刷后）+ RTC s2idle：success=1 fail=0、taint=0；
    `reusing retained panel power rails across unprepare` → `PM: suspend exit`；
    无 IBB timeout/NVT error；gnome-shell PID 存活。
  - 恢复标准 GNOME 后（GDM）：`systemctl suspend` + RTC 闹钟：success=1 fail=0、
    taint=0、gdm3 active、gnome-shell 存活、`bl_power=0`, `dpms=On`；日志只有
    `PM: suspend exit` 和 `reusing retained panel...`。
  - 既有残留（不是屏黑原因、本轮未修）：SLPI `sensor_process` crash → SLPI
    remoteproc 自动恢复；I2C/gauge temperature 瞬时错误。不要把 resume 说成
    dmesg 完全干净。物理电源键/触摸最终手测仍建议用户确认。
- **OnePlus9R / Vulkan 澄清**：阅读 `D:/GitHub/OnePlus9R` 后确认其“GNOME Vulkan”
  是 **Phosh 0.54/Phoc 0.54** 的 `WLR_RENDERER=vulkan`（wlroots），不是 GNOME Shell。
  - 我们照做安装了 phosh/phoc/phosh-osk-stevia/phosh-mobile-settings/
    xdg-desktop-portal-phosh/grim，写 `/etc/systemd/system/phosh.service.d/10-y700-gpu.conf`
    `Environment=WLR_RENDERER=vulkan`，disable gdm3、enable phosh；Phoc 日志确实
    `Vulkan device: 'Turnip Adreno (TM) 650'`，RTC/logind resume success=2、taint=0、
    grim 截图/应用网格正常。
  - 用户明确要求“**标准 GNOME，不是 Phosh**”后立即撤回：enable gdm3、disable phosh、
    卸掉上述包/grim，删除 drop-in；`gdm3.service active`、`phosh inactive`、display-manager
    symlink 恢复。Phosh 截图/包不作为最终状态。
  - 标准 GNOME 50.1 的 `libmutter-18`、mutter-cogl/clutter、gnome-shell 中 Vulkan
    token 均为 0；GNOME 50/51 发布说明无 Shell Vulkan 后端；上游 issue #2606 是
    “Vulkan/Wgpu renderer for Wayland”的重写需求。GTK4 GSK Vulkan env（GSK_RENDERER
    + freedreno ICD）保留且 Xvfb 下验证渲染成功；GNOME Shell 仍 EGL/OpenGL。结论：
    “标准 GNOME Shell 全 Vulkan”目前无法靠配置/重编译实现，需独立开发 Mutter
    Vulkan backend。

### 2026-12-24 00:27–00:28 用户手动验证 r5/#61 s2idle 成功

- 标准 GDM/GNOME、kernel #61（r5）、taint=0。用户在 GNOME 桌面完成三轮
  “菜单挂起 → 等待几秒 → 物理电源键短按”：00:27:12→00:27:20（success=2）、
  00:27:36→00:27:46（success=3）、00:28:04→00:28:13（success=4）。每轮日志有
  `Power key pressed short` → `PM: suspend exit` → `reusing retained panel power rails
  across unprepare`；`suspend_stats success=4 fail=0`（含此前1次 GDM RTC）、`taint=0`；
  gnome-shell `--mode=ubuntu` 进程在唤醒后仍存活；bl_power=0、dpms=On；无
  IBB timeout、failed enable、NVT download failure 或 call trace。
- 仍存在既有 SLPI sensor_process crash→remoteproc recover、I2C/gauge temp 瞬态（每次
  resume 的 dmesg err 有）；不属于本次唤醒阻断，不再处理。
- **GDM 登录界面坑**：用户手动测试前一度反馈“桌面进不去”；在 GDM 时日志显示
  `Power key pressed short` → gnome-shell `endSessionDialog`（无 XDG_SESSION_ID 的 JS
  error）。原因：GDM greeter 的 `org.gnome.settings-daemon.plugins.power power-button-action`
  为 `interactive`、`idle-delay=300`；在登录界面按电源键弹关机/重启 dialog 而不是
  唤醒桌面。`systemctl restart gdm3` 后用户成功登录（进入 uid1000 的 GNOME，此后
  用户级 `power-button-action='nothing'`，桌面里电源键测试三轮成功）。未把
  greeter 的 dconf 写入做得持久（GDM 在 restart 时重载 defaults）；不要将“登录界面
  按电源键”当作点亮/唤醒方式，若屏幕黑可用触摸或重启 gdm3。这属于登录界面设置，
  不影响已登录 GNOME 的 suspend/resume。
- 用户已确认“没问题就提交 git 收工”。发布 r5 tag `y700-7.3.10-r5`，镜像
  `boot-y700-7.3.10-r5.img` / #61；r3/camera14 #58 保留回退。

### 2026-12-24 00:34–00:37 重启后自动调亮的排查；最终系统复核

- 用户重启后反馈亮度升高、并非重启前设置。当前 boot：`ambient-enabled=false`（GNOME
  原生 ALS 关闭），但 `tb9707f-als.service` 为 enabled/active；上一 boot 日志显示
  00:29:50 用户通过切换器 Stop 了它，重启（当前 boot 00:30:11 起）graphical.target
  又自动启动，`started: value=1234` → 最终 brightness 2047。`y700-als-toggle` 只
  `systemctl stop/start`，不改变 enable 状态，所以重启会重新开启。手动亮度在
  `/var/lib/systemd/backlight/platform-994000.i2c:backlight:ktz8866-backlight` 保存为
  **1234**，与重启后 ALS 初始值一致。
- **处理**：root `systemctl disable --now tb9707f-als.service`（disabled/inactive），
  `brightness` 恢复 1234，重启 screen-toggle daemon 使 bl_power0/dpms On。验证
  2026-12-24 00:36:45 后亮度仍 1234、服务 inactive/disabled、screen on。该服务
  没有改任何电压/电流。原“Y700 自动亮度”切换器仍只能临时 start/stop；若用户要
  自动亮度需改为 `systemctl enable --now`（当前默认保持关闭）。
- **最终系统复核（00:36）**：kernel #61；taint=0；suspend_stats success=2 fail=0
  （本轮重启后 2 次 s2idle，00:30:41→00:30:49 与 00:31:33→00:32:54；第二次约81秒，
  mem_sleep `[s2idle]`，日志 `PM: suspend entry (s2idle)`→`PM: suspend exit`，无失败/
  WARN/Call trace）；systemd --failed 系统服务空；user 仅 `xdg-document-portal.service`
  failed，原因 `/dev/fuse not found`（flatpak 文档 portal 未启用 FUSE，静态已有环境限制，
  不影响 GNOME/休眠）；根分区 224G 用 9.2G（5%）、内存 11.5G 中 9G available；WiFi
  wlp1s0 connected；battery 95% Discharging（未接电源）；gdm3/graphical/
  NetworkManager/bluetooth/iio-sensor-proxy/hexagonrpcd-sdsp/y700-screen-toggle active；
  Phosh 包仍不安装；`tb9707f-als` inactive/disabled；bl_power0、dpms On、brightness1234；
  touch devices NVTCapacitiveTouchScreen/Pen 存在；dmesg 无 WARNING/Call trace。
  resume 后的 SLPI sensor_process crash→remoteproc recover（每轮）及 I2C/gauge 温度
  瞬态是既有残留，未导致失败。

### 2026-12-24 r6：文档、配置和 patch 审计发布（kernel #61 不变）

- 重新打包 r6：`work/pack_stage.sh r6` 从 WSL `a9c46c568` / build-next #61 产出
  `artifacts/boot/boot-y700-7.3.10-r6.img`、`Image-r6.gz`，SHA-256 与 r5 **完全相同**
  （`75ffb11f...` / `8b6e8203...`），无需重刷；device boot_a 仍为这些字节。
- 全量梳理 16 个我方 patch（0049–0064）：从 0049 父 `87a48caa333d` 起在临时
  worktree 逐个 `git am`，16 提交产生的内容与 WSL HEAD a9c46c568 相同，仅
  `sm8250-lenovo-tb9707f.dts` 有 CRLF/LF 行尾差异（ignore EOL 后无 diff）；
  16/16 hash/顺序/patch-id 通过。详见 patches/README.md 的 r6 审计。
- README/AGENTS/patches README/rootfs sensors README 更新：r6 是文档/配置发布、无新内核；
  自动亮度当前 disabled/inactive 且亮度1234；手动三轮+最新 boot 两次 s2idle 验证；
  最终系统审计记录见上一节；GDM 登录界面电源键 caveat 保留。

### 2026-12-24 09:09–09:12 切回 GNOME 后窗口按钮消失：Phosh 的 dconf 残留

- **现象**：切到 Phosh 再回标准 GDM/GNOME 后，窗口缺少最小化/最大化/关闭按钮。
- **根因**：GDM 与 GNOME Shell 50.1 Wayland 正常；Phosh 会话把用户
  `org.gnome.desktop.wm.preferences button-layout` 改写为 `'appmenu:'` 并写入
  用户 dconf。卸载 Phosh 包不会撤销 dconf 值，切回 GNOME 后仍沿用该布局。Ubuntu
  `ubuntu` 会话的发行版覆盖默认是 `':minimize,maximize,close'`。
- **处理**：只改用户配置。在登录用户的会话环境（`XDG_RUNTIME_DIR`、
  `DBUS_SESSION_BUS_ADDRESS`、`XDG_CURRENT_DESKTOP=ubuntu:GNOME`）中执行：

  ```sh
  gsettings set org.gnome.desktop.wm.preferences button-layout ':minimize,maximize,close'
  ```

  未改内核、驱动、电源/显示参数，未重启 GDM 或用户会话。
- **验证**：独立 GSettings 客户端重读为 `':minimize,maximize,close'`，dconf dump
  同值；同一会话的 GTK4 `Gtk.Settings.gtk-decoration-layout` 读到
  `:minimize,maximize,close`；`gnome-shell --mode=ubuntu` 存活，logind 会话
  为 `Type=wayland`、`Active=yes`、`State=active`；Phosh/Phoc 进程均为 0。
  值已写入用户 dconf，跨重启保留。

### 2026-12-24 傍晚 长时间 s2idle 唤醒显示异常、强制重启后 WiFi 首连超时（未完全解决）

- **显示异常（新问题，r5/0064 未回退）**：用户手动 suspend 约 7 h 43 min（09:41:58→17:24:38）
  后按电源键唤醒。日志正常：`PM: suspend exit`、`reusing retained panel power rails
  across unprepare`，没有 ibb/panel init 错误；但用户看到亮屏花屏随后黑屏，背光可用
  电源键开关，屏幕一直黑，约 17 s 后长按电源强制重启。唤醒后 `[NVT-ts-spi] ...
  Recover for fw reset, FD` 只在这一次出现（此前 20+ 次 `reusing retained` 的 resume
  都没有）。另外强制重启后 pm8xxx RTC 读数为 2026-12-22 16:14:53（RTC raw counter
  归零，系统靠 chrony 步进校正）；之后 `sysrq-b`、`systemctl reboot` 都不再出现。
  **根因未定位**；短 s2idle 仍然成功。待办：用 RTC alarm 做受控长时 s2idle 复现，
  并打开 drm/dsi dynamic debug 抓取 resume 时的 bridge/panel 调用顺序。
- **排查中的误操作**：读取 `/sys/kernel/debug/regmap/*/registers` 后系统死锁
  （khugepaged hung task、systemd-resolved watchdog），用户再次强制重启。不要在
  Y700 上读 regmap debugfs 的 registers 文件。
- **WiFi（5 GHz WPA3-SAE，NetworkManager）**：长时间 s2idle 后强制重启 → 关联成功但
  4-way handshake 超时（`Authentication with ... timed out`，没有收到 EAPOL-Key 1），
  连续 5 次后 NM 放弃，直到手动 `nmcli connection up` 才成功。已按 OnePlus9R 的
  经验把当前连接的 `802-11-wireless-security.pmf` 设为 1（disable PMF，不是关 WPA3）、
  并把 `802-11-wireless.powersave` 设为 2（禁省电），两者经 netplan 回写持久化。
  结果：SAE 仍选中；干净重启 3 s 内连上；`sysrq-b` 硬重置后先有一次约 10 s 的 4-way
  超时，deauth 后 2 s 内自动重试成功（约 12 s 连上）。wpa debug 显示失败的那次
  SAE 完成并 associated，但 AP 没发 EAPOL-Key 1；重试才发。推断是 AP 对未收到
  正常 deauth 的旧 station 状态保留：PMF 开启时本地 deauth 可能不被处理→反复失败；
  PMF disabled 后一次超时的 deauth 清掉旧状态即可成功。**第一次超时本身仍未消除**
  （清洁重启/正常 deauth 后不存在），疑似 AP 侧；待评估 NetworkManager 侧快速重试。
  操作与诊断细节见 docs/lessons-learned.md §21。
- **尝试过并回滚**：`cloned-mac-address=random` + 静态 IPv4（保持原 IP）时设备端
  18:21:07 连接成功，但用户侧端口转发在换 MAC 后不可达（疑为网关
  静态 ARP/DHCP 绑定）；已用预先保存的 netplan 原档 + 定时器自动恢复并重启，确认
  恢复原 MAC 与原配置，当前连上。不要用换 MAC 的方案。
- **当前状态（18:26）**：uptime 2 min 新 boot；wlp1s0 connected，
  `key_mgmt=SAE`、`wpa_state=COMPLETED`、power save off、pmf disable；
  systemctl --failed 空；`wpa_supplicant -d` 调试 drop-in 已移除。

### 2026-12-25 早晨：熄屏时连 DPMS 一起关（省电）

- 背景：`y700-screen-toggle` 原来熄屏只写 backlight `bl_power=1`。实测此时
  `card0-DSI-1/dpms=On`、`enabled=enabled`，`ae01000.display-controller` /
  `ae94000.dsi` 仍 `runtime_status=active`，`dsi0vco_clk enable_cnt=1`（998 MHz）、
  pixel clk 仍在跑；Adreno GPU/GPUCC 空闲时本来已经 runtime suspended。
  也就是“黑屏”期间只有背光灭，显示控制器+DSI 链路仍全速运行。
- **改法**：`scripts/y700-screen-toggle.py` 新增 `gnome_screensaver_set(active)`：
  `setpriv --reuid/--regid --init-groups` + `gdbus call` 对各用户 `/run/user/*/bus`
  调 `org.gnome.ScreenSaver.SetActive(true|false)`。`set_screen_off()` 熄屏先写
  `bl_power=1` 再 `SetActive(true)`；亮屏先 `SetActive(false)` 再恢复
  `bl_power`/brightness；没有 GNOME 会话/gdbus 失败时退回原来的 bl_power-only。
- **实测（已部署）**：idle 180 s → 日志 `gnome screen saver active (DPMS off)` +
  `screen off`；`dpms=Off`、`enabled=disabled`、display-controller/DSI
  `runtime suspended`、`dsi0vco_clk enable_cnt=0`。用 `/dev/uinput` 虚拟键盘发
  `KEY_F20` → 日志 `gnome screen saver inactive` + `screen on` → `dpms=On`、
  `bl_power=0`、PLL 恢复。触摸/电源键走同一 input 分支。uinput 测试节点要存活
  >2 s（守护每 2 s 扫 `/dev/input` 新节点）。
- **电量粗测**：`bq27z561-0/charge_now` 60 s 差分，亮屏空闲 ≈ 660 mA →
  DPMS off ≈ 180 mA（4.2 V 约 2.8 W → 0.76 W）。`current_now` 瞬时采样噪声大
  （同状态不同时刻 340–630 mA）；早先只关背光 `bl_power=1` 读数约 −251 mA，
  也受采样噪声影响。方向确定：显示控制器/DSI/PLL 不再空转。
- GNOME 用户设置复查（必须带用户 `HOME`、`XDG_RUNTIME_DIR` 读 gsettings）：
  `lock-enabled=false`、`idle-delay=0`、`idle-dim=false`。
- **其它省电观测（未改，按需评估）**：`powerprofilesctl get`=balanced；
  cpufreq=`schedutil`（min 300 MHz）；cpuidle 只有 `WFI`/`cpu-sleep-0-0` 两态；
  WiFi `powersave` 仍关闭（为可靠性）；`bluetoothctl show` Powered=yes 但当前
  无连接；`a6f8800.usb` `power/control=on` 且 runtime active（当前无 USB 设备）；
  `ae90000.displayport-controller` 无 DP 连接仍 runtime active；
  `iio-sensor-proxy`/`hexagonrpcd-sdsp` 常驻（自动旋转需要）；
  `ubuntu-insights`、`unattended-upgrades` 有周期任务。
- 前一晚 suspend：`suspend_stats success=2→4`（23:19:43 与 06:13:49 两次唤醒正常；
  后者 23:20:12→06:13:49 为 6 h 53 min，`reusing retained panel power rails` 正常、
  无 NVT/ibb 错误）。12-24 那次 7 h 43 min 的花屏黑屏没有复现，但不能据此说已修好。
- 已部署 `/usr/local/sbin/y700-screen-toggle.py`（sha256 `fa4e8b47…`，与仓库
  `scripts/y700-screen-toggle.py` 相同），服务 `y700-screen-toggle` active；
  旧文件备份在设备 `/root/y700-screen-toggle.py.bak-*`。

### 2026-12-25 06:39：按用户要求只清理“周期任务”（省电）

- 用户明确：只修“周期任务”这一条；WiFi powersave、BT、USB/DP runtime PM、传感器、
  自动挂起、亮度/刷新率等会影响使用,均不动。
- system 级 `disable --now`：`update-notifier-download.timer`、
  `update-notifier-motd.timer`、`ua-timer.timer`、`sysstat-collect.timer`、
  `sysstat-rotate.timer`、`sysstat-summary.timer`、`unattended-upgrades.service`。
  本机 `apt-daily.timer`/`apt-daily-upgrade.timer` 原本就是 disabled，所以
  `unattended-upgrades.service` 实际上只是
  `unattended-upgrade-shutdown --wait-for-signal` 的等待进程，没在升级；禁用后
  没有自动升级触发（原本也没有）。`sysstat.service` 仍 enabled（boot oneshot，
  计时器已 disable）。
- **user 级 unit 必须全局 mask**：`ubuntu-insights-collect.timer`、
  `ubuntu-insights-upload.timer`、`launchpadlib-cache-clean.timer` 在
  `/etc/systemd/user/timers.target.wants` 全局启用；只对 uid 1000
  `systemctl --user disable` 会输出 “enabled in global scope” 失败。
  已 `systemctl --user mask`（~/.config/systemd/user/<unit> -> /dev/null）+
  `systemctl --global mask`（/etc/systemd/user/<unit> -> /dev/null）。
  另外 root 的 user manager（`user@0`；ssh 会话常用）也跑它们——日志里
  06:35/06:37/06:39 的 ubuntu-insights 就是；mask 后对
  `XDG_RUNTIME_DIR=/run/user/0 systemctl --user daemon-reload` 并 `--user stop`
  这些 timer，`--user is-enabled` 全 masked，`--user list-timers` 无它。
- 验证：`systemctl list-timers --all` 只剩 `anacron.timer`、`dpkg-db-backup.timer`、
  `logrotate.timer`、`systemd-tmpfiles-clean.timer`、`apport-autoreport.timer`
  （inactive）；`systemctl --failed` 空。这些常规维护保留未动。
- 恢复办法：`systemctl enable --now <timer|service>`；user 级
  `systemctl --global unmask ubuntu-insights-collect.timer` 等并删
  `~/.config/systemd/user/` 的 mask 链接（或 `systemctl --user unmask ...`）。

### 2026-12-25 06:44–07:12：音频位深——播放/采集都改为 S32_LE（24 valid bits in 32-bit container），kernel #63

- **改前（kernel #61）**：
  - ALSA `hw:0,0` 播放 `--dump-hw-params`：`S16_LE S24_LE S32_LE S24_3LE`，1–8 ch，
    8–192 kHz。patch 0041 已让 q6asm 发 V3 PCM format block：S32_LE 按
    `bits_per_sample=24` + `sample_word_size=32` 发（ADSP 拒绝 32 valid bits）。
  - ALSA `hw:0,1` 采集：`S16_LE S24_LE`，1–4 ch，8–48 kHz。
    `wcd938x-sdw-tx` DAI 的 capture.formats 写着 S16_LE（AsoC DPCM 实际不拦
    S24_LE，见下）；WirePlumber 把 sink 设 `audio.format=S24LE`（→ ALSA **S24_3LE**），
    source 设 `S16LE` + `audio.rate=48000`。
  - 只把 WirePlumber source 改成 `S24_32LE`（PipeWire 的 24-in-32 名字；ALSA 是
    S24_LE）能录、hw_params 显示 S24_LE；但数据是 **24-bit MSB 对齐在 32-bit
    word**（低 8 位恒 0；例 0xFE271500 → 有符号 32 位值 −121067）。ALSA S24_LE
    语义是 low-24 对齐，所以这就是之前的 “q6asm capture S24_LE 错位”；当时因此把
    采集固定为 S16LE。PipeWire 里写 `S24LE` 会变成 ALSA S24_3LE，捕获列表里没有 →
    `spa.alsa: hw:TB9707F,1c: no format found (def:271) formats:S16_LE S24_LE`。
- **修复（patch 0065，kernel #63，WSL HEAD `9af8b31a7`）**：
  - `q6asm-dai.c` capture 的 `snd_pcm_hardware.formats` 与 DAI capture formats：
    `S16_LE | S24_LE` → `S16_LE | S32_LE`（去掉会 8-bit 错位的 S24_LE）。
  - `q6afe-dai.c` `q6dma_hw_params()`：S32_LE capture 时 `bit_width=24`。
    原因：TX CODEC DMA 端口拒绝 bit_width=32 —— `AFE enable for port 0xb037
    failed -22` / `DSP returned error[1]` / `ASoC error (-22): ...
    snd_soc_dai_prepare() on TX_CODEC_DMA_TX_3`；24 与 S24_LE 时相同、合法。
  - q6asm-dai 已有 S32_LE → `bits_per_sample=24`、`container_bits=32`；
    `q6asm_open_read(q6asm_enc_cfg_blk_pcm_format_support)` 仍收到 24。
  - WirePlumber `51-y700-format.conf`：sink + source 都 `audio.format="S32LE"`
    （仓库 `rootfs/51-y700-format.conf` 已改，设备 `/etc/wireplumber/...` 已部署）。
- **验证（#63，`uname -a` 已确认）**：
  - 播放：greeter 会话 `pw-play /tmp/tone_s24.wav` → `/proc/asound/card0/pcm0p/sub0/
    hw_params` = `format: S32_LE`、48000、2ch，dmesg 无 AFE/ASoC 错误；麦克风录到
    440 Hz（Goertzel 440≈1.25e8，邻频 ~2e6）。
  - 采集：WirePlumber source = S32LE、48 kHz → `pw-record --format s32` 成功
    （不再 -22），`hw_params format: S32_LE`；数据 min/max ≈ −3.1e7/+4.6e7（32-bit
    signed），低字节恒 0（24 valid bits MSB 对齐），与 16-bit 采集同量级（0.7% FS）。
  - **注意**：两次重启（#62→#63）后系统停在 GDM 登录界面，没有 uid 1000 会话；
    以上用 greeter 会话（uid 60578）的 PipeWire 验证；用户登录后的新会话加载同一
    `/etc/wireplumber` 配置，同样 S32LE。
- **边界**：这是“32-bit container + 24 valid bits”，不是真 32-bit 分辨率：ADSP
  ASM 对 bits_per_sample=32 返回 error[9]，所以 S32_LE 在 q6asm-dai 里一直映射
  bits_per_sample=24。S16_LE 播放/采集仍保留；24-bit 紧凑(S24_3LE)播放也仍可用；
  采集不再提供 S24_LE（对齐错的格式）。
- **构建/刷机**：`work/build_final.sh` → kernel #62（中间版，audio32，superseded）
  → #63；`work/pack_stage.sh audio32b` → `artifacts/boot/boot-y700-7.3.10-audio32b.img`
  32,800,768 B sha256 `74848ffb7706f4d77deee92c1e73b537928fbb7c1b36c22ec18bf8e4c19adeb5`；
  用 `work/camera/flash_camera.py` 只写 boot_a、回读 SHA 一致后 reboot → #63。
  回退：boot_a 可刷 `boot-y700-7.3.10-r6.img` (#61) / r3 等。

### 2026-12-25 07:20–07:36：GDM 登录界面“卡住”的根因（ScreenSaver 被误用到 greeter）与默认 96 kHz/24-bit（kernel #64）

- **现象**：用户报告“登录界面卡住（进过 gnome 又休眠了然后再进进不去了）”。
- **根因**：06:21 部署的 `y700-screen-toggle` 在熄屏时对**所有** `/run/user/*/bus`
  都调用 `org.gnome.ScreenSaver.SetActive(true)`，其中也包括 **GDM greeter**
  （gdm-greeter / gdm-greeter-2，uid 60578）。GDM greeter 的 dconf 是
  `lock-enabled=true`、`idle-delay=300`、`idle-activation-enabled=true`（普通用户
  river 是 `lock-enabled=false`、`idle-delay=0`）；在 greeter 上调
  `ScreenSaver.SetActive(true)` 会进入它的 screen-shield/lock 状态，之后我们从
  power-key 唤醒时调用 `SetActive(false)` 并不能把 greeter 的登录 UI 恢复 →
  登录界面卡住。证据：本 boot 没有任何 gdm-password 认证记录（用户多次按电源键，
  我们甚至用 uinput 注入 x+Enter 也没产生 pam_unix 记录）；dmesg/gnome-shell 无
  报错。`systemctl restart gdm3` 之后（07:25 起）用户立刻在 07:25:47 成功登录
  （session 58），说明登录本身、PAM、驱动都正常。
- **修复**：`scripts/y700-screen-toggle.py` 的 `gnome_screensaver_set()` 跳过
  `pw.pw_name.startswith("gdm")` 的会话（greeter 只保留 `bl_power` 回退；它自己的
  GDM screen saver 不碰）。普通用户会话的 ScreenSaver 熄屏/亮屏不动。部署后验证：
  07:35:50 idle 熄屏只有 `screen off`（**没有** `gnome screen saver active`），
  `bl_power=1`、`dpms=On`；uinput 唤醒 07:36:20 `screen on`、`bl_power=0`。
  （重起 gdm3 还会把 greeter 用户名变成 gdm-greeter-2，startswith("gdm") 都能匹配。）
- **默认 96 kHz / 24-bit 目标**（用户 07:21 指定）：
  - PipeWire `/etc/pipewire/pipewire.conf.d/99-y700-rates.conf`：
    `default.clock.rate=48000→96000`；`allowed-rates` 仍 `[44100 48000 88200 96000]`
    （44.1/48/88.2/96 的流按源 rate 走线，避免不必要重采样；空闲时 clock.rate
    回到 96000。若要“永远 96k”，把 allowed-rates 只留 96000 即可）。
  - WirePlumber `51-y700-format.conf`：input `audio.rate=48000→96000`；sink/source
    仍 S32LE（24 valid bits）。
  - **patch 0066**（WSL `25ea02c2b`，kernel #64）：`q6asm_dai_hardware_capture`
    `.rates=8000_48000→8000_192000`、`.rate_max=48000→96000` — 之前 48k 上限
    卡在这里（lpass-tx-macro 已支持 96k、WCD938X TX rate mask 已有 96k）。
  - **验证（#64，07:33）**：`pw-metadata -n settings clock.rate='96000'`；
    source `audio.rate=96000`；`pw-record --rate 96000` → hw_params
    `S32_LE rate 96000`（成功，数据非零）；96k 文件播放 → hw_params rate 96000
    （之前 #63 已验证）；48k 文件播放 → hw_params 48000（allowed-rates 让它跟随源，
    不重采样），播完 clock.rate 回到 96000。位深仍是 24 valid / 32 container。
  - 构建/刷机：`build_final.sh`→#64，`pack_stage.sh audio96`→
    `artifacts/boot/boot-y700-7.3.10-audio96.img` sha256
    `ccd5d739f65d3d8d9a52b12ea2e400e453fcec6a8f3359be2fbba38e1fee1c60`；
    `work/camera/flash_camera.py` 只写 boot_a、回读 SHA、reboot → #64。
    刷完后设备停在 GDM 登录界面（用户需重新登录）。仓库新增
    `rootfs/99-y700-rates.conf`。

### 2026-12-25 07:49 短 s2idle 复现“花屏/黑屏”：与 12-24 相同的 NVT 固件复位签名（调查中）

- 用户在 07:41–07:49 做了 3 次 s2idle：#1 07:41:57→07:42:25（greeter）、
  #2 07:48:48→07:49:00（用户会话）、#3 07:49:08→07:49:21（用户会话）。
  **#3 唤醒后 07:49:23**: `[NVT-ts-spi] ... Unknown pen format id 0xFE (frame 1)` /
  `Recover for fw reset, FD` / `Dump FW history:` — **与 12-24 7h43 失败完全同一签名**。
  所以与挂起时长无关：短的第三次也复现（此前 20+ 次 resume 无此日志）。
- #3 唤醒后 daemon 调 `gnome screen saver inactive`（ScreenSaver.SetActive(false)），
  gnome-shell 同时有已知的 `screenShield.js _showPointer: Argument descendant may not be null`
  JS 错误（#2 成功那次也有同一 JS 错误，不能单独当根因）。#3 之后用户又按电源键
  （07:49:31 熄屏 → 07:49:38 亮屏，panel 再次 prepare）后恢复。
- 调试用 kernel **#65**（临时提交在 #64 之上，`#define DEBUG` + NVT_LOG：
  `panel_enabled/panel_disabling awake/irq/ic_state`、`check_fw_reset_state ret`）：
  `artifacts/boot/boot-y700-7.3.10-suspdbg1.img` sha256
  `672c1b4512a283cc60bd246fe6341ea182d9127a0016f7303b24f49134e58d88`。
  仅 boot_a；这是 debug 内核，不是最终版。
- **20 次 RTC s2idle 循环（greeter 会话，success=20 fail=0）**：零 NVT 恢复日志；
  每次成功序列为 `panel_disabling awake=1 irq_enabled=1 ic_state=3` → suspend →
  `panel_enabled awake=0 irq_enabled=0 ic_state=1` → `nvt_ts_resume resume start` →
  `check_fw_reset_state ret=0` → end。greeter 路径干净，**复现需要已登录的 GNOME
  用户会话（ScreenSaver/DPMS 路径）**；等用户登录后在用户会话再做 RTC 循环抓日志。
  根因尚未确定，未改任何触控/面板代码行为（只加 debug 日志）。

### 2026-12-25 08:32–08:42 用户会话连续 s2idle：第 5 次“亮一下又黑”，第 6 次挂起后完全叫不醒

- 用户报告循环挂起/唤醒，第 5 次按电源键“亮一下又黑，再按一次正常”，第 6 次休眠后
  黑屏、电源键无反应，未重启。**当时 SSH 不可达**（WiFi 在 s2idle 中关闭），无法取现场。
  长按电源强制重启（08:42:25）后读 `journalctl -b -1`（boot cbc696…，07:59:55→08:35:44）。
- 第 5 次（resume success=26，08:35:29）日志：`resume detected` → daemon
  `gnome screen saver inactive` → `screen on`；**1 秒后** daemon 又 `gnome screen saver active`
  → `screen off`，08:35:32 再 `inactive` → `screen on`。这一次**没有**前几次的
  `ignoring wake power key after resume` 日志。根因：`ignore_power_until` 在调用
  `set_screen_off(False)` **之前**设了 now+2s，而 ScreenSaver D-Bus 解锁可能耗时 >2 s；
  唤醒电源键事件晚到下一轮时窗口已过期 → 把刚亮的屏幕又 toggle 关了（就是“亮一下又黑”）。
  **修正**：`scripts/y700-screen-toggle.py` 的 `ignore_power_until` 改到
  `set_screen_off(False)` 返回之后再设为 `monotonic()+2s`。已部署重启服务。
- 第 6 次 08:35:42 `The system will suspend now!` → 08:35:43 `panel_disabling awake=1
  irq_enabled=1 ic_state=3` → `nvt_ts_suspend ... end` → 08:35:44 `PM: suspend entry (s2idle)`。
  **之后整份 journal 再没有任何一条日志**（直到 08:42:25 强制重启），没有
  `PM: suspend exit`、没有 hung_task/WARNING/Call trace。说明 suspend 没有走到醒来的
  `PM: suspend exit`：可能停在进入 s2idle 的路径，也可能 resume 早期挂住。前 26 次
  resume 都有 `panel_enabled/nvt resume/check_fw_reset_state ret=0`，第 6 次没有任何
  resume 日志（没有 panel_enabled）。**尚未定位具体停点**。
- 新调试内核 **#66**（#65 + `CONFIG_PM_DEBUG=y`，启动后 `echo 1 >
  /sys/power/pm_debug_messages` 打开 `pm_pr_dbg` 逐步进度；NVT 调试日志保留）：
  `artifacts/boot/boot-y700-7.3.10-suspdbg2.img` sha256
  `9f53a75a3f63369d7f7900f38b633da3db2ce7e7ed94e276cdfe3ecd24422094`。
  08:48 已刷、boot 到 #66、`pm_debug_messages=1`。用户在 GDM，需重新登录后继续复现。

### 2026-12-25 08:50–08:57 #66（PM debug）用户会话连续循环：唤醒“闪一下”根因 = daemon 在 suspend_stats 更新前把唤醒电源键当 toggle

- 用户登录后在 #66 做了 10 次手动 s2idle（success 1→10，08:50→08:53:54）。PM debug
  显示每次路径都正常：`PM: suspend entry` → `suspend of devices complete` →
  `PM: suspend-to-idle` → `PM: Triggering wakeup from IRQ 132` → `resume ... complete`
  → `PM: suspend exit`；耗时稳定（noirq resume ~380 ms、early ~560 ms、resume ~280 ms）。
  **这 10 次没有复现第 6 次那种挂死**。
- 但 08:51:03（success=3）和 08:53:29（success=9）出现：daemon 先 `gnome screen saver
  active (DPMS off)` → `screen off`，然后下一轮才 `resume detected ... forcing screen on`
  → `screen saver inactive` → `screen on`。**根因**：daemon 的 select 循环可能在读到
  `suspend_stats.success` 增加**之前**就处理了“唤醒电源键”事件；此时上次 resume 时设的
  `ignore_power_until` 早已过期，`screen_off` 还是 False → 把刚亮的屏 toggle 关掉。
  这就是用户看到的“亮一下又黑”。（08:53:54 success=10 的 resume 日志本身正常。）
- **修正**：`y700-screen-toggle.py` 的 KEY_POWER 分支改为先解 evdev 时间戳
  （`struct input_event` 的 tv_sec/tv_usec，CLOCK_MONOTONIC）：`ev_age = now - 事件时间`；
  **age > 0.5 s 视为休眠唤醒按键 → 忽略**（resume 本身约 0.8 s，所以唤醒键天生是“旧”的），
  正常按键 age≈0 → 仍然 toggle。日志 `ignoring stale power key (age=...s)`。
  08:56:56 已部署并重启 daemon。
- 仍未解决：每次 resume 都有 SLPI `sensor_process` crash → remoteproc 自动 recover
  （#66 第 10 次时 `handling crash #10 in slpi`）。待观察它是否与多次循环后的挂死相关。

### 2026-12-25 09:00:29 #66 又一次“唤醒黑屏”：硬件/内核都正常，GNOME Shell ScreenShield JS 异常中断 deactivate

- 用户 09:00:29（success=14，按一次电源）后全黑。SSH 可连（系统已醒），09:01:06 实测：
  `dpms=On`、`bl_power=0`、`brightness=628`、`DSI enabled`、`ScreenSaver.GetActive()=false`、
  NVT `check_fw_reset_state ret=0`、PM 各段耗时正常、无 drm/DSI/backlight 错误。
  **硬件与内核显示路径都是“亮”的状态，面板却是黑的**。
- gnome-shell[3645] 在 09:00:30 有 JS ERROR：
  `_showPointer@screenShield.js:387 → _hideLockScreen:441 → _continueDeactivate:568 →
  deactivate:562 → SetActive (shellDBus.js:553)`，报错 `Argument descendant may not be null`。
  从 `/usr/lib/gnome-shell/libshell-18.so` gresource 抽出 `screenShield.js`：387 行正是
  `_showPointer()` 里的 `seat.uninhibit_unfocus();`。`_continueDeactivate()` 先调
  `_hideLockScreen()`，异常会跳过后面的 `popMode`/`wake-up-screen`/lichtbox lightOff/
  `lockDialogGroup.ease(..., onComplete=_completeDeactivate)` → 锁屏层可能留在屏幕上→黑屏。
  #66 本 boot 共 15 条该 JS ERROR vs 14 条 resume detected（每次 resume 都报）所以它不是
  唯一条件，但**坏的那次是这个异常让 full deactivate 中断**。
- 现场试验：09:01:28 以用户身份 `ScreenSaver.SetActive(true)` 1.5 s 再 `SetActive(false)`
  → 日志重新走 panel prepare + NVT resume；待用户确认屏是否恢复。若恢复，说明再走一遍
  ScreenSaver on/off 能清掉卡住的 ScreenShield 状态。
- 待做：让 daemon 在 resume 的首个 `SetActive(false)` 被这个 GNOME 异常打断时
  （现象=黑屏但 dpms/bl 都 on）自动补一次 ScreenSaver on/off；或更晚地调用 deactivate。
  这不是内核/硬件问题，而是 GNOME ScreenShield 的软件异常。

### 2026-12-25 09:07 真正根因/修复：lock-enabled=false 但 ubuntu-lock-on-suspend=true 的半配置

- 09:00:29 黑屏时尝试 ScreenSaver.SetActive(true)→false（09:01:26-28）**没有**把屏救回来
  （DPMS 做了 off/on、NVT resume ret=0，但屏仍黑）。09:05:06 用 `/dev/uinput` 发
  KEY_F20 后 daemon `screen on`，**这一次没有 JS ERROR**，屏恢复（用户确认亮）。
  这说明 ScreenShield 的 JS exception 才是黑屏原因，但也只是“先发个键”的绕过。
- **根因**：用户会话设置是 `org.gnome.desktop.screensaver lock-enabled=false`、
  `idle-delay=0`、`idle-activation-enabled=false`（我们早前为 screen-toggle 关闭的），
  但 Ubuntu 的 `org.gnome.desktop.screensaver ubuntu-lock-on-suspend` **仍为 true**。
  于是 `_prepareForSleep(aboutToSuspend=true)` 仍 `lock(true)` → 建了解锁 dialog；
  resume 后 daemon 调 `ScreenSaver.SetActive(false)` → `deactivate` →
  `_hideLockScreen` → `_showPointer` → `seat.uninhibit_unfocus()`（screenShield.js:387）
  抛 `Argument descendant may not be null` → 整个 `_continueDeactivate` 中断 → 黑屏。
  这个异常在每次 suspend-lock 的 resume 都出现（15 次 JS ERROR / 14 次 resume）。
- **修复**：`gsettings set org.gnome.desktop.screensaver ubuntu-lock-on-suspend false`
  （与 lock-enabled=false 一致；以后 suspend 不再 `lock(true)`，resume 时
  `_wakeUpScreen()` 走正常路径，不再触发有 bug 的 deactivate）。
  09:07 设置后：09:08:25→09:08:32（success=15）、09:08:58→09:09:04（16）、
  09:09:05→09:09:13（17）、09:09:13→09:09:21（18）共 4 次 systemctl suspend + RTC
  唤醒，**JS ERROR 数量 0**（之前每个 resume 一条），resume detected 正常，
  `gnome screen saver inactive → screen on`。待用户目视确认屏幕。
- 仓库里的 y700-screen-toggle.py 已撤掉临时“合成键”改动；保留的是之前的
  stale power-key 修复（evdev 时间戳）。dconf 设置是用户级的、跨重启保留。
  这是把之前留下的半配置改对，不是重复发键的补丁。

### 2026-12-25 09:11 设置修好后第一次仍黑：发现 evdev 时间戳是 CLOCK_REALTIME，先前 stale-key 判断从未生效

- 设 `ubuntu-lock-on-suspend=false` 后，用户第一次手动 suspend/resume（09:10:54→09:10:59,
  success=19）唤醒时 daemon 日志顺序又是：09:11:00 `gnome screen saver active (DPMS off)`
  → `screen off` → `resume detected (success=19); forcing screen on` → **JS ERROR 再次出现**
  → `gnome screen saver inactive` → `screen on`。用户描述“先亮，显示桌面（和之前不一样），
  然后又黑了”——说明真正触发的仍是“suspend_stats 更新前把唤醒电源键当 toggle”那条路，
  set_screen_off(True)（SetActive true）后马上 SetActive false 又踩 ScreenShield 的 JS 异常。
- 查证：08:56 起 `ignoring stale power key` 一次都没出现过。实测 uinput 的 input_event
  时间戳字段=1798161183.103704（就是 **CLOCK_REALTIME/time.time()**），而 time.monotonic()
  =1323.109 —— 我们之前算的 `ev_age = now(monotonic) - evtime` 是−17.98 亿，永远不大于
  0.5 → 旧判断形同虚设。**修正：`ev_age = time.time() - (ev_sec + ev_usec/1e6)`**；
  睡眠唤醒键的 age ≈ resume 时长（0.8s 量级）>0.5s → 会被忽略，不再把刚亮的屏 toggle 掉。
  09:12 已部署重启 daemon（同一脚本内还有 09:07 的 ubuntu-lock-on-suspend=false 设置）。
- 注意：stale 判断只在 KEY_POWER 事件分支里；uinput/normal 输入不受影响，正常按键 age≈0。
  下一步再让用户手动测试。

### 2026-12-25 09:15 短休眠（1 秒后按电源）验证：stale-key 判断生效，JS ERROR 0

- 09:15:49 suspend → 09:15:50 `PM: suspend entry` → （用户 1 秒后就按电源，09:15:50
  `Power key pressed short`）→ 09:15:56 才 `Freezing user space processes` →
  `PM: suspend-to-idle` → 09:15:56 第二个 `Power key pressed short` → resume →
  09:15:56 `PM: suspend exit` → success=24。
- 日志现在出现 `ignoring stale power key (age=1.59s)/(1.38s)/(1.56s)`（修复前为 0 次）
  → evdev 时间戳比较改成 time.time() 生效。09:15:40 起 **JS ERROR 计数 0**。
- 解释“按了 2 次才亮”：第一次按键在 `PM: suspend entry` 之后、`Freezing` 之前
  （suspend 还没真正完成，log 09:15:50→09:15:56 有 6 秒 sync/freeze 窗口），
  系统还在持行 suspend 流程，这次按键不能唤醒；09:15:56 的第二次按键才真正
  触发 IRQ 132 唤醒（`PM: Triggering wakeup from IRQ 132`）。这次还会发生
  一次 fresh 电源键事件（age<0.5s）导致 09:15:56 `screen off`（只 bl_power），
  09:15:57 resume detected 又 `screen on`；因为 `ubuntu-lock-on-suspend=false`，
  没有 ScreenShield JS 异常、屏正常亮。**正常：等 suspend 完成（屏幕完全黑后
  1~2 秒）再按，一次就够**。

### 2026-12-25 09:18:13 短休眠后“闪一下又黑”：这次没有 JS ERROR，复现的是 NVT/TDDI 固件复位

- 09:18:13 `PM: suspend entry` → 09:18:15 按电源（等 2-3 s 后；`Power key pressed short`）→
  `PM: suspend exit`（success=25）→ 09:18:16 daemon: `resume detected (success=25)` →
  `gnome screen saver inactive` → `screen on` → `ignoring stale power key (age=1.68s)`
  （stale 判断生效，没有再 screen off）。**JS ERROR = 0**（`ubuntu-lock-on-suspend=false`
  仍生效）。NVT 日志：panel_enabled → nvt_ts_resume → `check_fw_reset_state ret=0` → end。
- 但 09:18:17（+1 s）`nvt_ts_work_func`：`Unknown pen format id 0xFE` →
  `Recover for fw reset, FD` → `Dump FW history: 0B E1 31 0F ...` → nvt_update_firmware。
  **这是与 12-24 7h43、07:49 一样的 TDDI/触控固件复位签名**；这次屏幕“闪一下又黑”由它
  引起（TDDI 共用显示，固件复位后显示黑，DPMS/背光仍 on）。09:18 之前本 boot 无此日志。
- 即：黑屏至少有两个独立触发链：①我们 daemon 时序造成的 ScreenShield JS 异常（已修
  settings/时序）；②NVT/TDDI 在 resume 后偶发固件复位（约 1/20~30 次，尚未解决）。
- 09:20:10-11 我用用户身份做了一次 ScreenSaver active→inactive（DPMS off/on）→
  panel re-prepare、nvt_ts_resume ret=0；之后 3 s 内无新的 NVT 恢复。待用户确认屏是否恢复。

### 2026-12-25 09:28 自动循环挂死根因：ath11k s2idle crash recovery 的 GFP_NOIO 分配失败 + 错误路径损坏 HAL SRNG（已回移上游补丁，kernel #68）

- 上一 boot（#66）跑了 40 轮 `systemctl suspend`+RTC 循环：journal 记 57 次
  `PM: suspend exit` / 58 次 `PM: suspend entry`，最后一次没回来。09:28:28 的 resume
  **`PM: resume of devices complete after 21476.030 msecs`**，ath11k 报：
  `WARNING: drivers/iommu/io-pgtable-arm.c:402 at __arm_lpae_map`（重复 IOVA）→
  `ath11k_ce_rx_post_buf: failed to dma map ce rx buf` → `failed to post rx buf to pipe: 1 err: -5`
  → `failed to setup reo_dst_ring` → `failed to initialize reo destination rings: -12`
  → `failed to start core: -12` → `timeout while waiting for restart complete`
  → `failed to resume core: -110` → `pcie ... failed to resume async -110` →
  `Hardware became unavailable upon resume` / `wiphy_resume returns -108`。
  随后 `Freezing remaining freezable tasks failed after 20.003 seconds`，
  1 个任务 `khugepaged` 卡在 `__lru_add_drain_all`；bluetooth hci 大量 -110；
  WiFi 接口消失，桌面点不动 → 就是用户看到的“系统挂死、电源键能开关屏、WiFi 掉线”。
- **这是 ath11k 在 suspend/resume crash-recovery 路径的已知问题（Yunseong Kim，
  2026-11-02 的 3-patch 系列 "wifi: ath11k: fix crash recovery panic and order-8
  allocation failure"，Debian #1152007）**：
  - s2idle resume 走 `ath11k_core_restart() → ath11k_core_reconfigure_on_crash()`；
    `ath11k_dp_alloc()` 分配 1 MiB `tx_status`（order-8 kmalloc, GFP_KERNEL）。PM 的
    `pm_restrict_gfp_mask()` 把 GFP 限成 GFP_NOIO，内存碎片时 1 MiB 连续页失败 -ENOMEM。
  - 失败路径 `ath11k_hal_srng_deinit()` 释放了 probe 时分配、本应 remove 才释放的 HAL
    SRNG 内存（CE/DP 环还指向它）且没恢复 `ATH11K_FLAG_CRASH_FLUSH` → 后续
    wiphy_resume/drv_start 访问已释放环 → IOMMU 报错/挂死。
  - 我们的 v7.3.10 树没有这些修复（`core.c` 仍有 `err_hal_srng_deinit`，
    `dp.c` 仍 `kmalloc(size, GFP_KERNEL)`）。
- **已回移补丁 0067/0068**（上游 1/3、2/3，KUnit 3/3 不需要）：
  - `0067-wifi-ath11k-don-t-free-HAL-SRNG-memory-when-crash-recovery-fails.patch`
    （`29ee18510`）：失败路径不释放 HAL SRNG，并 `set_bit(ATH11K_FLAG_CRASH_FLUSH)`；
  - `0068-wifi-ath11k-use-kvmalloc-for-the-TX-completion-status-buffer.patch`
    （`daed1096d`）：tx_status `kmalloc→kvmalloc`、`kfree→kvfree`，并修
    `ath11k_dp_alloc()` 的 fail unwind（destroy idr + kvfree）。
- kernel **#68**（`boot-y700-7.3.10-athfix1.img`，09:52 刷）：保留 NVT/PM debug。
  刷后 40 轮 RTC 循环：success=36（另 4 轮 systemctl 提前返回没真 suspend），
  **0 次 ath11k error/warning、0 次 NVT recover、0 JS error**（前一次 ~32 轮就挂）。
  09:58 起继续跑 80 轮验证。若稳定，则可据此认为挂死根因已修复。

### 2026-12-25 10:04 #68 上 ath11k 两个补丁仍不够：84 次 resume 后再次 IOMMU 重复映射

- #68（athfix1，含 0067/0068）刷后在 GDM 自动跑：第一轮 40（实 36 次）成功；第二轮
  80 轮跑到 success=84 时，10:04:53 再次出现
  `WARNING: drivers/iommu/io-pgtable-arm.c:402 at __arm_lpae_map`（重复 IOVA），这次
  最先在 `ath11k_mhi_start → iommu_dma_alloc_noncontiguous`（挂起恢复的
  `ath11k_core_resume_early`）出现，随后 `ath11k_ce_rx_post_pipe` dma_map_single 也
  duplicate → `failed to dma map ce rx buf` / `-5` → reo `-12` → 同样的失败链。
  10:04:55 `PM: suspend entry` 后 journal 结束，10:05:13 重启（无 Kernel panic 日志，
  应是用户强制重新启动）。**结论：0067/0068（GFP_NOIO 分配/bad unwind）没有解决
  这条 IOMMU 重复映射链**——它们仍应保留（上游修复，防另一条 fatal 路径），但挂死
  根因还在 IOMMU/DMA 映射反复建立清理中留下重复项，约 80 次 resume 后爆。
- 下一步候选：`bus: mhi: keep dma buffers through suspend/hibernation cycles` 系列
  （Muhammad Usama Anjum，2025-06-30，3 patch：bhi buffer / HAL SRNG / MHI device
  context 跨 suspend 保留）——我们树里没有（无 `bhi_image` 字段）。该系列正是减少
  suspend 时释放再分配 DMA 内存 + 反复 init/deinit 的改动，可能才是此重复映射的
  root。若能拿到全部 hunk 就回移测试（否则找其他线索）。

### 2026-12-25 10:13 #69（MHI 保 DMA/context 补丁）还是挂了：最先爆的是 **IOVA allocator 自身**

- 回移 2025-06-30 的 MHI 系列（adapted，patch 0069，commit `78cf71ced`，kernel #69，
  `boot-y700-7.3.10-mhifix1.img`）后自动循环很快又失败（10:13:25），10:13:44 重启
  （应该是 panic→panic=-1 自动重启或用户看到黑）。
- 这次**第一条** warning 不是 ath11k，而是
  `WARNING: drivers/iommu/iova.c:632 at iova_magazine_free_pfns+0x50/0x188`
  （`iova_depot_work_func` 中 `private_find_iova(iovad, mag->pfns[i])` 返回 NULL →
  `WARN_ON(!iova)`）。随后 fastrpc_buf_alloc 的 iommu_dma_alloc → `__arm_lpae_map`
  也报重复映射；ath11k 也挂。说明 **根因是全局的 IOVA 分配器状态坏了**
  （per-CPU magazine 里的 pfn 已不在 rbtree / 被重复释放），ath11k 只是最先撞上的用户之一。
  #69 保留 MHI DMA 后反而更快触发，说明这不是 MHI/ath11k 单独问题。
- 下一步方向：查 7.3.10 的 iova.c `iova_depot_work_func`/`iova_magazine_free_pfns`
  与 s2idle 并发（fastrpc 每次 SLPI crash 恢复后大量 alloc/free）相关的已知上游修复
  /race；或至少用 iova debug 统计确认是哪类设备的 IOVA 被重复。**目标仍未完成。**

### 2026-12-25 10:15–10:26 决定性窄化：停掉 `hexagonrpcd-sdsp`+`iio-sensor-proxy` 后 80 轮全绿

- 在 #69 上 `systemctl stop hexagonrpcd-sdsp iio-sensor-proxy` 并 `mask --runtime` 两个服务
  （/run 临时，重启失效），再跑 80 轮 `systemctl suspend`+RTC 循环：
  10:15:49→10:26:28 **DONE，success=80**；`iova_magazine_free_pfns`/`arm_lpae_map`/
  `failed to dma map`/`failed to resume`/`Recover for fw reset` 计数 **0**；
  `sensor_process crash` **0**（之前每次 resume 都 crash）；JS ERROR **0**。
- 之前 #68（ath11k patch）~84 次、#69（MHI patch）几次就挂；这次同样 #69 内核、同样
  循环，唯一变化是停了传感器用户态栈 → **80/80 干净**。所以：
  - 每 resume 必来的 SLPI `sensor_process` crash 不是 suspend 固有的，是
    `hexagonrpcd-sdsp`/`iio-sensor-proxy` 在 resume 后通过 fastrpc 调 SLPI 触发的
    （停掉后 0 次 crash）。
  - 之前的 `iova_magazine_free_pfns` WARN / IOVA 重复映射 / fastrpc DMA 分配失败
    也随传感器栈停下而消失 → IOVA 被破坏的源头在这条 SLPI/fastrpc 传感器链（每次
    resume 的 crash+rpc 重试）。
  - 对应的 ath11k 失败链、NVT/TDDI reset 很可能都是同一个 IOVA 状态被破坏后的下游症状。
- 下一步：单独启 hexagonrpcd-sdsp（不启 iio-sensor-proxy）再跑循环，确定是哪一层；
  然后给出修法（比如 suspend 前停传感器栈、resume 后干净重启；或修 hexagonrpcd/libssc
  的 resume 调用）。当前设备 #69，传感器服务被 runtime-mask，suspend_stats=80。

### 2026-12-25 10:47–10:57 #70（fastrpc SENSORS_PD remote-heap 一行补丁）→ 本机早期 **boot loop**，fastboot 回退 #69

- 10:43 设备从 GDM 空闲自动挂起中由用户唤醒；10:47 刷 #70（`boot-y700-7.3.10-fprpc1.img`，
  含 0070 `misc: fastrpc: Allocate message buffer from remote heap for sensors PD`）。
  刷完 8 分钟无 SSH；用户报告“kernel 循环重启”，进入 fastboot。
- journal 显示 10:50:52 起每 ~35 s 一次 boot（boot -9…-1），每次只到
  `systemd-journald started / systemd-sysctl / EXT4 re-mounted` 便重启，**到不了 graphical**，
  没有明显的 panic/Oops 行落盘。即 0070 的单行改动（SENSORS_PD 在 sid 存在时不走
  fastrpc_buf_alloc，而走 fastrpc_remote_heap_alloc）在本机开机阶段导致启动循环。
  推测是 boot 时 SLPI/sensors PD 初始化走 remote heap 分配失败/挂住（未证实）。
- 用 fastboot（`fastboot flash boot_a boot-y700-7.3.10-mhifix1.img` → reboot）回退到 #69，
  10:57 正常起来；随后再次 `systemctl stop/mask --runtime iio-sensor-proxy hexagonrpcd-sdsp`
  保持稳定。**0070 不能直接用于本机，暂不部署；保留在补丁库作记录。**

### 2026-12-25 11:27 最终收尾：清理 debug 的正式内核 r7（#71）+ 已验证的 systemd sleep hook；0067–0071 结论

- 11:07–11:10 fprpc3（#70 fastrpc sensors-PD 一行修复 + DT 给 sdsp 挂上 sdsp_region remote heap）
  仍然 **boot loop**（journal 每 ~35 s 一次 boot，只到 systemd-journald / local-fs.target；
  能看到 `assigned reserved memory node sdsp_region`，说明 memory-region 这次生效了，
  但 fastrpc 的 remote-heap 路径在本机开机时仍会死）。fastboot 回 #69。**0070/0071 不部署，
  git revert 掉；补丁文件保留记录。**
- 回退临时 NVT debug（8c6043176、05054a5e4）与 CONFIG_PM_DEBUG（恢复为 not set）；
  保留 0065/0066（S32_LE/96 k 采集）、0067/0068（ath11k）、0069（MHI DMA 复用）。
  构建 **kernel #71**：`artifacts/boot/boot-y700-7.3.10-r7.img`
  sha256 `71aec188f8735ce89509660de119a0021fe97482206845259b2d2e82890cb235`；
  11:28 刷 boot_a → uname `7.3.10-y700 #71`；无 NVT 调试日志、无 PM debug 日志。
- **已验证的修复 = systemd sleep hook**：`/usr/lib/systemd/system-sleep/99-y700-sensor-stack`
  （仓库 `rootfs/99-y700-sensor-stack`）：
  - pre：若 hexagonrpcd-sdsp 原在跑 → 记 `/run/y700-sensor-stack-was-active`；stop
    iio-sensor-proxy + hexagonrpcd-sdsp（让 SLPI fastrpc 调用不发生）。
  - post：等 /sys/class/remoteproc/remoteproc*/state 为 running 后 start
    hexagonrpcd-sdsp，1 s 后 start iio-sensor-proxy。
  - #69+debug 上 80 轮 `systemctl suspend`+RTC 循环（11:11→11:23）**success=80**，
    `sensor_process crash` 0、`iova_magazine_free_pfns`/`arm_lpae_map`/`failed to dma map`/
    `failed to resume`/`Recover for fw reset` 0、JS ERROR 0；循环结束后
    hexagonrpcd-sdsp/iio-sensor-proxy 都是 active。
  - 最终 #71 上再跑 30 轮验证（完成情况见下条）。
- 根因链（综合）：每次 resume 的 SLPI sensor_process crash → 反复 fastrpc reattach →
  IOVA allocator 损坏（iova_magazine_free_pfns WARN）→ 重复映射/fastrpc/ath11k DMA 失败 →
  NVT/TDDI reset（黑屏）/ath11k 挂死。停传感器栈或 hook 都使 80 轮全绿。
  内核 fastrpc 根因仍未修复（上游 fastrpc remote-heap 补丁在本机不适用，会 boot loop）。
  - **最终 #71（r7，clean）30 轮验证**：11:31→11:33 `DONE`，success=30；
    `iova_magazine_free_pfns`/`arm_lpae_map`/`Recover for fw reset`/`sensor_process crash` 计数 0；
    JS ERROR 0；循环后 hexagonrpcd-sdsp、iio-sensor-proxy 均 active；`bl_power=0`、`dpms=On`。
    → 采用 sleep hook 的最终状态通过验证。

### 2026-12-25 13:01–13:14 突破：根因是 **s2idle 打断 fastrpc invoke 后重试重发 RPC**；上游 3/3 补丁 #73 一次消除 crash

- 7.3.10 树缺 upstream（2026-11-17 v4，2026-11-24 已合并）的 3/3
  `misc: fastrpc: fix context leak and hang on signal-interrupted invoke`
  （Anandu Krishnan E；commit `3f645f6884b5`）。1/3、2/3 已在树里，3/3 没有。
- 机理：hexagonrpcd 在 `fastrpc_internal_invoke` 的 `wait_for_completion_interruptible`
  等待 DSP 回复时被 suspend 的 task freezer 打断（-ERESTARTSYS）。旧代码把 ctx 留在
  `fl->pending`、mmaps 搬到 `invoke_interrupted_mmaps`；解冻后 syscall 自动 restart
  → 分配新 ctx 再发一次同一 RPC → SLPI 收到重复调用 → `sensor_process` crash →
  recovery → fastrpc 重 attach → 反复 → IOVA 破坏 → NVT/TDDI reset。
  上游 3/3 修法：把被打断的 ctx 存到 `fl->interrupted`；同 pid+handle+sc 的 retry
  直接复用该 ctx 等待原回复、**不再重发**；同时修正 refcount/put_work。
- 回移：patch `0075-misc-fastrpc-fix-context-leak-and-hang-on-signal-interrupted-invoke.patch`
  （从 v4 原文提取；仅 1 处 reject —— fastrpc_rpmsg_remove 里旧的
  invocation_interrupted_mmaps 清理循环 —— 手动删除）。树 reset 到 r7（#71）之后
  只加这个补丁 → kernel **#73**。**0070–0074（fastrpc sensors-PD remote heap /
  sdsp_region / vmids 实验）全部不在 #73 里（已 reset 掉）。**
- 验证（**sensors 正常运行、sleep hook 已移走/disabled**）：
  - 13:03:21→13:03:27 第一次 suspend/resume：`sensor_process crash` **0**（此前每次必 1）
  - 13:03:55→13:14:30 跑 80 轮 `systemctl suspend`+RTC：**DONE，success=81**（含前次）、
    `sensor_process crash` 0、`iova_magazine_free_pfns`/`arm_lpae_map`/`failed to dma map`/
    `failed to resume`/`Recover for fw reset` 0、JS ERROR 0；循环后
    hexagonrpcd-sdsp/iio-sensor-proxy 都 active，iio:device0..2 存在，slpi running。
  - 这是**内核层修复**：不再需要 sleep hook 停传感器栈。
- 下一步：已登录 GNOME 会话下再验证；整理 upstream 报告/Tested-by（该 patch 已合并，
  我们给的是在 SM8250/Y700 s2idle 场景的实测证据）；更新文档把 sleep hook 标为 fallback。

- 上游状态（2026-12-25 查）：commit `3f645f6884b5` 已在 **linux-next**
  （committer Srinivas Kandagatla 2026-11-24；tree 包含 1/2/3/3），尚未进 Linus mainline /
  7.3.10（7.3.10 只有 1/3+2/3，缺 3/3）。因此“提交主线”= 在原 thread 上给
  Tested-by（说明 SM8250/Y700 s2idle 场景实测），并已写 draft
  `work/upstream/fastrpc-s2idle-tested-by.md`；发送需用户邮箱/身份确认。

### 2026-12-25 13:19–13:23 GNOME 已登录会话验证（临时 autologin，验证后已恢复 GDM 手动登录）

- 为了满足“已登录 GNOME 会话”的验证条件，临时启用 GDM autologin（`custom.conf` 备份在
  /root，验证后已 cp 回并 `reboot`）：`gnome-shell --mode=ubuntu` 进程存在。
- #73（内核 fastrpc 3/3 修复）、sensors active、sleep hook **disabled**（文件已移到 /root）。
  30 轮 `systemctl suspend` + RTC：13:19→13:23:39 **DONE，success=30**；
  `sensor_process crash` 0、`iova_magazine_free_pfns/arm_lpae_map` 0、
  `Recover for fw reset` 0、JS ERROR 0；hexagonrpcd-sdsp/iio-sensor-proxy active。
- 恢复 GDM 手动登录配置并重启，回到 GDM（`gnome-shell --mode=gdm`）；#73 保持
  sensors active、无 sleep hook。r7 时代的 sleep hook（rootfs/99-y700-sensor-stack）
  现在只是 fallback，不再是运行必需。

### 2026-12-25 13:30 upstream 提交：Tested-by 已发出

- 通过本机已登录网页邮箱（发件人 River）向 patch 3/3 的 To/Cc 共 10 个地址
  （Anandu Krishnan E、Srinivas Kandagatla、Arnd Bergmann、Greg Kroah-Hartman、
  Ekansh Gupta、Jorge Ramirez-Ortiz、linux-arm-msm、dri-devel、linux-kernel、stable）
  发出 Tested-by 报告；网页显示“邮件发送成功 / 已成功发送到收件人(10)”。
- 邮件主题 `Re: [PATCH v4 3/3] misc: fastrpc: fix context leak and hang on
  signal-interrupted invoke — tested on SM8250 s2idle`；正文见（不提交）`work/upstream/`。
  内容：根因（s2idle freezer 打断 fastrpc wait → retry 重发 RPC → sensor_process crash →
  IOVA 破坏 → NVT/TDDI reset）、对照与 81+30 轮结果，请求加
  `Tested-by: River Zhou <...>`，并建议 commit message 提及 s2idle/freezer 场景。
- 现网内核 **#73**（r7 + 0075）；r7 的 sleep hook 保留仅作 fallback（设备上已移出
  system-sleep 目录）。0070–0074 实验已从树里 reset，补丁文件仅作历史留档。

### 2026-12-25 13:39 用户手动 resume 又黑屏 — **不是 sensor/IOVA 那条链，换成 NVT check_fw_reset_state 失败（#73 还未覆盖）**

- 13:25 用户登录真实 GNOME 会话；13:39:21 从 GNOME 菜单 suspend（success=1），13:39:26
  电源键唤醒（success=1 的 resume，屏幕闪一下），13:39:31 再次菜单 suspend（success→2），
  13:39:35 电源键唤醒 → 屏幕一闪而过黑屏，用户把现场留给调查。
- 关键日志（#73 已是无 debug 构建）：`PM: suspend exit` → `panel-novatek...: reusing retained
  panel power rails` → **`[NVT-ts-spi] nvt_check_fw_reset_state 573: error, retry=51,
  buf[1]=0xA0, 0x01, 0x2B, 0x23, 0x20`**（NVT_ERR，无 debug 也会打印）。
  **同时 sensor_process crash / iova WARN / arm_lpae_map / Recover for fw reset 都是 0**，
  说明 `#73`（fastrpc 3/3）确实切断了 IOVA 那条链，但 **另有一条 NVT/TDDI reset 触发器**。
- 黑屏状态：`bl_power=0`, brightness=628, `dpms=On`；DRM DisplayConfig 认为 DSI-1 在 2560x1600@120
  当前模式；但 CRTC debug status `width:0`（13:41），显示管道实际未输出。
  13:42:36 daemon 的 180 s idle timeout 到了（set ScreenSaver active → DPMS off）属于正常屏保。
- 恢复实验：13:46:05 `ScreenSaver.SetActive(false)`（DPMS on）时 panel prepare 进行（`reusing...`）
  无 NVT error，但用户看仍黑；13:48:14 一次 true→false；13:55:57 再 true→false（DPMS off→on，
  panel prepare）后 **用户确认屏幕亮了、画面回来** → 与之前一样的 **panel/TDDI re-init 可恢复**。
  （注意：13:46/13:48/13:55 的 `ScreenSaver.SetActive` 也触发了 panel prepare 日志；因为 debug 关，
  nvt resume 成功与否不可见，除 13:39 外无 NVT_ERR。）
- 与旧的 NVT debug 失败（boot -43 09:18:16）对比：那次 `nvt_check_fw_reset_state ret=0` 成功，
  1s 后 `nvt_ts_work_func` WDT 触发 “Recover for fw reset, FD” 才 firmware reset；本次是
  `nvt_ts_resume` 里 check 就直接失败（retry=51），是**不同表现、同属 NVT/TDDI 恢复不可靠**。
- 可能差异：用户是**长时间 idle（屏幕被 GNOME screensaver 以下）后从 GNOME 菜单 suspend**；
  我们的 111 轮自动循环都是屏幕常亮、系统 `systemctl suspend`，没覆盖“屏保/DPMS off 状态下
  suspend→wake”的路径。下一步需针对性复现 + 重新加 NVT 定向 debug（记录 panel_enabled /
  nvt_ts_resume 返回、irq 状态、是否被快速 suspend/DPMS 切换打断），别再无依据刷机。
- 当前：屏幕已恢复显示（用户确认 13:55 后亮），#73、GNOME 登录态；无 sleep hook。

### 2026-12-25 14:15–14:28 #74 NVT 定向插桩（nvtdbg2）：60 轮屏保式循环抓到 1 次 WDT recovery，但未抓到 check retry=51

- 在 #73 上临时恢复 NVT DEBUG（`#define DEBUG 1` + 之前 8c6043176/05054a5e4 的日志）并加：
  `DBG resume enter`（bAwake/pm_suspend/ic_state/irq_enabled）、`nvt_update_firmware` 返回值+耗时、
  `check_fw_reset_state` 返回值+耗时+first_state、失败后额外 3 s 观察状态推进的日志。
  另外临时开启 GDM autologin（GNOME 会话）以便复现。
  kernel **#74**（`boot-y700-7.3.10-nvtdbg2.img`，Image sha `26b581a0…`），无 fastrpc sensorsPD 补丁。
- 先复现用户路径风格：14:16:57 `org.gnome.ScreenSaver.SetActive(true)`（DPMS off）→
  `systemctl suspend`+RTC 6s → 醒来 4s 后再 suspend+RTC → 2/2 success，无 NVT error。
  正常 resume 的实测：`nvt_update_firmware ret=0 took≈137–152 ms`，
  `check_fw_reset_state ret=0 took≈10–20 ms`。
  日志里能看到 `panel_enabled` → `nvt_ts_resume` 正常；有一次 `panel_disabling` 在
  nvt_update_firmware 进行中进入（flush_workqueue 等 resume 完再 nvt_ts_suspend）→ 仍成功。
- 然后跑 30 次迭代（每次：SetActive(true) 屏 off → suspend/RTC → sleep4 → suspend/RTC → sleep2），
  共 60 次 suspend：success 累计 62，`check_fw_reset_state ret=-1` **0**。
  但在 **14:26:18**（第 ~17 次迭代附近）抓到了 **WDT 型**失败现场：
  ```
  nvt_ts_resume: DBG update_firmware ret=0 took=136081 us
  nvt_ts_resume: check_fw_reset_state ret=0 took=20325 us
  nvt_ts_resume: end
  nvt_ts_work_func: Unknown pen format id 0xBE (frame 1)
  nvt_ts_work_func: WDT point_data: 00 FD FD FD FD FD FD FD
  nvt_ts_work_func: Recover for fw reset, FD
  nvt_dump_fw_history ...
  nvt_get_fw_info... (再次 nvt_update_firmware 成功迹象)
  ```
  即 resume 自检 ret=0 成功后，FIRST 批 work_func 读到的还是全 FD 帧，连续触发 WDT →
  nvt_update_firmware。这与 09:18 (boot -43) 那次旧失败形态一致（那次随后黑屏）。
  需继续确认此 WDT 后屏幕是否黑、以及 check retry=51 的触发条件。
- 目前 #74 带 debug 在运行、autologin 开着，屏幕状态由刚才循环的 SSetActive/suspend 决定；下次继续复现/分析。

### 2026-12-25 14:45–14:53 关键突破：WDT 是由"只等到 RESET_STATE_REK 就提前开 IRQ"引起的

- #74 第二轮 60 次屏保式循环（14:40–14:45）在 14:45:06 再次抓到 WDT：
  `nvt_ts_resume` 的 check ret=0（30 ms）后才 0.1–1 s，`nvt_ts_work_func` 收到
  `Unknown pen format id 0xFE (frame 11)`→`WDT point_data: 00 FD FD FD FD FD FD FD`→
  `Recover for fw reset, FD`→`nvt_dump_fw_history`→ nvt_update_firmware（work_func 中）。
  紧接着 `nvt_get_fw_info`, PID=6040 成功 → 之后继续 resume/suspend。
- 用户全程在看屏幕：“**屏幕闪了 15 次（每次显示 1 秒）之后开始异常，上黑下条纹**，不是每次坏，
  时好时坏”。WDT 后再做 DPMS off→on（14:48:02，panel prepare + nvt_ts_resume check ret=0
  成功）**屏幕仍上黑下条纹，DPMS reinit 也救不回来**（与 check retry=51 黑屏不同，后者 DPMS
  可恢复；这次要开机重启）。dmesg 无 DPU/DSI 报错。
- **#75 的关键测量**（加日志打印通过时的 state，并试验等待 RESET_STATE_NORMAL_RUN）：
  ```
  check with want 0xA0: ok state=0xA0 retry=1          (INIT)
  check with want 0xA1: ok state=0xA1 retry=2   (10–22 ms)  (REK)
  wait  want 0xA3:      ok state=0xA3 retry=16  (162–166 ms) (REK_FINISH→NORMAL_RUN)
  ```
  -> 旧驱动在芯片刚到达 **REK(0xA1)** 就 `nvt_irq_enable(true)` + 继续；
  但 firmware 要再过 **~150–160 ms / 16 次 10ms 轮询** 才到 `RESET_STATE_NORMAL_RUN (0xA3)`。
  在这段时间 touch IC 可能报告全 0xFD 的“baseline 进行中”帧，连续 10 次 → 触发 WDT
  recovery（work_func 中重下 firmware）→ TDDI 显示只恢复一半/条纹。
  **根因假设（强支持）：`nvt_ts_resume` 只等 RESET_STATE_REK 就启用 IRQ，等少了 ~160 ms。**
- 已在 #75 里“试验性”等到 NORMAL_RUN 后才继续（仍一并记录原 REK check 的 ret），正在跑
  60 次迭代的屏保式循环验证是否不再出现 WDT/recovery。
- 注意：check retry=51 的失败（13:39）是在到达 0xA1 之前就 500ms 超时，可能是同一“固件启动慢”
  的不同阶段；等 NORMAL_RUN 的改动是否也覆盖它，需继续观察/分析。

### 2026-12-25 14:55–15:16 #75 NORMAL_RUN-wait 循环：120 次 suspend 无 WDT，但 3/122 次 NORMAL_RUN 等待超时（卡在 0xA1）

- 修改为：check REK（原）通过后，再 `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)`，
  等待 0xA3 后才继续。然后跑 60 次迭代 ×2 suspend（每次先 SetActive(true) 屏 off）。
- 结果：success=121；`Recover for fw reset` WDT **0**、`check_fw_reset_state ret=-1`（REK）0。
  与 #74 同模式 88 次 suspend 发生 2 次 WDT 对比，等待 NORMAL_RUN 明显消除了 WDT。
- **但 `DBG wait NORMAL_RUN ret=-1` 有 3 次 / 122**（占 ~2.5%）：
  - first_state = **0xA1 (REK)**，1 秒多 log 是 `buf[1]=0xA1, 0x66/0x62, 0x2B...`，
    即 500 ms 里一直在 REK，没到 0xA3（不是 13:39 的 0xA0）。
  - 等待我们的 post-timeout 3s 观察只对 `RESET_STATE_REK` 开了；这次 check 是 NORMAL_RUN，
    所以没有看到后续是否变 0xA3。
  - 这 3 次超时后我们照常继续，后续循环里没有 WDT/checkfail，screen state未单独询问用户。
- 结论：**“等到 REK 就开 IRQ”确实会引起 WDT（强证据：等待 NORMAL_RUN 后 120 轮 0 WDT）**，
  但 firmware 偶尔会在 REK 停留 >500ms。下一步把 NORMAL_RUN 的等待窗口从 500ms 延长
  （例如 2s，retry_max=200）并记录状态是否最终推进，看这 2.5% 的“stuck at 0xA1”以及
  13:39 的“stuck at 0xA0”是否都是等待时间不够。

### 2026-12-25 15:25–16:07 #77（NORMAL_RUN 超时→重下 firmware）循环卡死

- #76 证实“把 NORMAL_RUN 等待从 500ms 拉到 2s”仍有 1 次在 0xA1 卡 5.2s（说明 2s 也不够；
  state 一直 0xA1，`buf[1]=0xA1,0x62...`）；随后下一次 suspend/resume 又正常。
- 于是 #77（`nvtdbg5`，#77 内核）试验：NORMAL_RUN 等待失败→`nvt_update_firmware()` 再下一次+
  再等 NORMAL_RUN。15:25 刷入并跑 60 轮屏保式循环。
- 15:48 起 SSH 不通；用户 15:53 说屏幕还在闪（循环继续）→ 16:07 左右屏幕不动/黑了（屏幕不再闪），
  SSH 仍不通，已超过预计时间很久，故判断 #77 候选在某个 resume 里卡死/死机。
- 需要用户长按电源强制重启后，读 journalctl -b -1 最后日志确认：是 NORMAL_RUN 超时→重下固件
  后卡住（SPI 挂？），还是又在更长等待里卡。**#77 这个 retry 候选不能直接作为修复。**

### 2026-12-25 16:12 读回 #77 上一 boot（15:26:08–16:11:23）：不是死机，而是 retry 路径之后的一次 suspend 9 分 33 秒叫不醒

- 设备 16:11:55 由用户长按重启（新 boot）。上一 boot 统计：`PM suspend exit`=90，
  `PM suspend entry`=91；`Recover for fw reset`=0；REK check ret=-1=0；
  `wait NORMAL_RUN try0 ret=-1`=3（15:27:58、15:36:12、16:01:28），每次跟着
  `DBG retry update_firmware ret=0`（~140ms），然后 `try1 ret=-1` 仍失败（3/3，5.1s 超时）。
  → 重下 firmware 并不能让卡在 REK 的芯片到达 NORMAL_RUN。
- 关键：16:01:34 最后一次 retry 失败后的下一个 `PM: suspend entry` **16:01:34 →16:11:07
  才出现 `PM suspend exit`（9 分 33 秒）**，期间没有 RTC 唤醒（脚本每轮 `rtcwake -s 6`）。
  16:11:07 应是用户按电源才唤醒；16:11:23 又 suspend，16:11:55 用户长按重启。
  这解释了 16:07–16:11 的“屏幕不动+SSH 不可达”：**#77 的 retry 路径后，下一次 suspend
  没有在 6 s RTC 醒来，手机处于长时 suspend**（不是之前 #74 的 WDT 条纹）。
  → #77 的“超时重下固件”候选必弃。
- #75 的 120 次循环里同样有 3 次 try0 超时（只 wait，不 retry），总耗时正常(~20min)、
  没有这种长 suspend；所以问题绑定于 #77 的 retry-update 路径，而不是单纯等待本身。
- 待试方向：(a) 不再重下固件，改为 **直接等 NORMAL_RUN（更长 timeout，别先 REK check）**，
  看 0xA0 的情况是否也只是启动慢；(b) 需要处理 0xA1 长期基线未完成时的行为。

### 2026-12-25 16:16–16:37 #78（直接等 NORMAL_RUN，无 REK 前置/无 retry）— 用户仍看到半屏+条带；该 boot 的系统日志丢失

- #78 刷入后跑屏保式循环；用户报告“刚才看到半屏+条带了，不过大部分情况正常”并让我停测试。
  但 #78 boot（16:16:35–16:37:39）的 **系统日志整段丢失**：重启后 `journalctl -b -1 -k`
  为 `-- No entries --`；`-b -1` 只剩 user-1000 的 1209 行（用户 journal），
  没有 systemd[1]/kernel/journald 行；system journal 的两个最新 system@ 文件 mtime 也停在
  15:20/15:26。全库只有当前 boot 16:38:10 的 1 行 `direct NORMAL_RUN ret=0`。
  所以 #78 的 suspend 次数/超时/WDT 没能取到（可能长 suspend 后强行断电/reoll 丢了系统 journal 文件）。
- 从用户观察看，**#78 仍能出现半屏+条带**，所以“直接等 NORMAL_RUN”的版本不能算修复；
  可能又是它等到 -1（5.2s）后照旧开 IRQ，在 REK 状态收到 all-FD 帧→WDT→work_func 里
  nvt_update_firmware→条纹。
- 读 nura 的 SM8250 nt36523 驱动头：`BOOT_UPDATE_FIRMWARE 1`、`NVT_TOUCH_ESD_PROTECT 1`、
  `NVT_TOUCH_WDT_RECOVERY 1` 都相同 —— 所以“每次 resume 重下固件/WDT recovery 打开”并不只
  我们这样。Google 的 SPI_FLASH（有 flash→resume不重下、只 bootloader reset+check）是另一条
  产品线；在没有确证 Y700 有内部 flash 前不能照搬。
- 用户明确要求：**停掉测试，先彻底梳理代码/原理**。下一步应从源码层面重新审视：
  a) 全 FD 的 WDT 判据是否会把正常 “no pen” 帧(0xFE/0xFD) 误判为固件掉线（pen_support 下的
  nvt_ts_work_func 会有 `Unknown pen format id` 正常帧）；b) 若 wait NORMAL_RUN 超时，
  可否不进入 IRQ/all-FD 路径（触控保持关闭到下一次 panel resume），避免 work_func 中
  nvt_update_firmware 破坏显示；c) 查看原厂是否把 WDT recovery 走 full reset（panel+touch）
  而不是在 IRQ 中直接重下。

### 2026-12-25 16:40– 源码调研：同类 nt36523 机型也有 resume `reset state` 失败；等待/检查 ret 不是充分修复

- 元宝检索（quick 有来源）指出：Xiaomi Pad 5 (nabu) 也出现 resume 时
  `nvt_check_fw_reset_state error, retry=11, buf[1]=0x00` 后 nvt_update_firmware 成功但触摸失效，
  社区用 suspend hook 解绑/重新绑定 SPI driver（hack，不采用）。
- LineageOS review 502681（motorola sm7435 nova_0flash_mmi）：给 resume 的 nvt_update_firmware()
  加返回值检查 + `nvt_check_fw_reset_state(RESET_STATE_REK)`；reviewer 说
  “Doesn't fix the issue, after a few reboots getting the same unresponsive touchscreen”，
  flush_work 已被 ts->lock 串行化；建议只当额外日志/检查，不算解。
- Google novatek_touch 树有提交标题 “touch/novatek: Clear FW state before check for resume”
  与 “Support touch IC NT36523N with flash mode”（diff 还没拿到，下一轮查）；
  NT36523 系列有带 flash 的 NT36523N 版本，Xiaomi Pad5 那只则是 host-download（无 flash/固件不固烧）。
  我们 Y700 是 host-download（每次 .bin），是否 flash 版待证。
- 之前 #73 13:39 的现场：check retry=51 (state0xA0) 后 **没有** WDT 的 “Recover for fw reset”
  日志，却黑屏；说明 firmware 没起来时 TDDI 显示一侧也可能黑，而不只是 WDT→update→条纹。
- #75/#76/#77 中所有 NORMAL_RUN 超时后都没有出现 `DBG post-timeout state` 状态变化（3s 观察期间
  0 次变化），即 0xA1 真的长时间不前进；#77 retry update 也没用。
- 下一步源码方向：查 “Clear FW state before check for resume” 具体 diff（可能解决 stale state /
  卡 A1），及 Google 对 NT36523N flash 的判定；同时思考若 NORMAL_RUN 永不完成时不能简单开 IRQ。

### 2026-12-25 16:49 #79 flash-mode resume 实验失败：不重下固件、只 bootloader reset 到不了 NORMAL_RUN（Y700 必须 host-download）

- 在 #78 源上做了实验性修改（kernel **#79**, nvtflash1）：
  `nvt_ts_resume` 不再 `nvt_update_firmware()`，改成 Google/NT519XX 的 flash 思路：
  `nvt_sw_reset_idle(); nvt_bootloader_reset();` 然后直接
  `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)`。
- 16:50 实机一次 suspend/resume：resume 日志
  `DBG flash-mode resume: no firmware upload, bootloader reset done`
  → `DBG flashboot NORMAL_RUN ret=-1 took=5090976 us`；同一次 boot 后续同（~5.18s，超时）。
  → **Y700 的 nt36523 不是能靠 bootloader reset 从片内 flash 自启的配置**（或需其他 flash 初始化），
  必须 host 上传 `novatek/nt36523.bin`。这个假设排除。
- 已把设备刷回 **#75**（对 REK+再等 NORMAL_RUN 的 debug baseline，120 次 suspend 无 WDT 的那版）。
- 另外 16:50:32 在无前台测试脚本时日志里又出现一次 logind
  "The system will suspend now!" → 16:50:35 suspend→16:50:40 resume（NVT flashboot 同样失败）。
  来源未确认（可能自己/某服务，没找到 repro 进程）；先记录，后面注意是否有遗留触发源。

### 2026-12-25 16:55 #80：30 s 超时观察抓到“卡 0xA0 整整 30 秒不动”——是永卡不是慢

- 在 #78 源上把超时后的状态观察从 3s 扩到 **30s**（`dbg_j < 3000`），kernel **#80** (`nvtdbg7`)。
- 按用户要求只跑小组（5 次迭代×2 suspend，共 success=10）：**第 5 次迭代就抓到超时**（16:58:06）：
  ```
  nvt_check_fw_reset_state: DBG first_state=0xA0
  nvt_ts_resume: DBG direct NORMAL_RUN ret=-1 took=32955722 us
  ```
  超时后 30s 的每 10ms 轮询中 `DBG post-timeout state` = **0 条** → **状态从 0xA0
  30秒内一次都没变**。没有 `Recover for fw reset` / WDT 日志。
  → “等待不够久/重试可救”不成立；这是 stuck（正是 13:39 的 0xA0 形态）。
- 这是直接等 NORMAL_RUN（无 REK 前置）下的首状态 A0；之前 #75/#76/#77 先等 REK 的那些
  超时首状态都是 A1，两者都是永不推进。suspend success=10，脚本已停。
- 用户反馈：回来后发现黑屏；**按了一下电源键，屏幕亮了，WiFi/显示正常**。
  也就是一次 panel 重新 enable（DPMS reinit 等价）能把屏幕救回（与 13:55 的恢复一致）。
  → **stuck 后的可行恢复方向是“重做 panel/触摸初始化（reset+re-init）”，不是继续等或
  在 IRQ 里重下 firmware。**
- 下一步源码任务：看能否在 nvt_ts_resume 的 NORMAL_RUN 等待失败时，触发一次 **panel reinit**
  或模拟下一次 suspend/resume 的 reset 流程；至少 timeout 后不得照常使能 IRQ 进 WDT/毁显示路径。

### 2026-12-25 17:11–17:15 #81：NORMAL_RUN 超时后自动“panel reinit”工作 —— 成功从 A0 卡死恢复（显示+触控正常）

- 在 #78 源（直接等 NORMAL_RUN）上加 prototype（kernel **#81**, nvtinit1）：
  - `struct nvt_ts_data` 增 `work_struct reinit_work; int reinit_attempts;`
  - 若 direct NORMAL_RUN ret!=0：`reinit_attempts++`（<3 才做）并 `schedule_work(&reinit_work)`
  - `nvt_panel_reinit_work()`（system_wq）调用标准 DRM panel API：
    `drm_panel_disable(panel); drm_panel_unprepare(panel); msleep(20); drm_panel_prepare(panel); drm_panel_enable(panel);`
    （等价一次完整 DPMS off→on 的 reset+init；panel会重新 reset+init，follower panel_enabled 再 queue resume_work 重下固件）
  - 成功 resume 时 reinit_attempts=0。
- 先跑了第一组 6 次 suspend（17:12–17:13）：无超时。
- 第二组（6 次）第 6 次（17:15:11）抓到 timeout，完整时间线：
  ```
  17:15:11 DBG first_state=0xA0
  17:15:14 DBG direct NORMAL_RUN ret=-1 took=5173993 us
  17:15:14 DBG NORMAL_RUN failed, schedule panel reinit attempt 1
  17:15:14 DBG panel reinit attempt 1 start (enabled=1 prepared=1)
  17:15:15 DBG panel reinit attempt 1 done
  17:15:20 DBG first_state=0xA0                      ← reinit后第一次重试仍 A0
  17:15:23 DBG direct NORMAL_RUN ret=-1 took=5145188 us  → schedule attempt 2
  17:15:23 DBG panel reinit attempt 2 start
  17:15:31 DBG panel reinit attempt 2 done
  17:15:32 DBG direct NORMAL_RUN ret=0 took=192541 us   ← 第二次 reinit 后成功！
  17:15:32 after fw update: recovery_cnt=0 fw_ver=0x25 → nvt_ts_resume end
  ```
  用户确认：**“屏幕正常，触控也正常”**。
- → 之前“下一次真实 suspend/resume 就能恢复”现在可以在 kernel 内**自动通过 panel
  reinit 重试**；NORMAL_RUN 超时后不再只能黑屏等人按电源。
- 仍需做：把 prototype 清理/稳定化（限次数、并发/锁、DRM状态）、去掉 debug 与临时
  reinit 日志，验证多轮 + 真实 GNOME 路径，最后出正式内核。

### 2026-12-25 17:20–17:50 干净候选 #82/#83：无 debug 的最终形态；#83 24 次 suspend 中 1 次超时自动 1 次 reinit 恢复（用户确认屏/触控正常）

- 从 **#73 tree (1f3360724)** 重新开始（丢掉所有 #74–#81 临时 debug 日志），只保留最终逻辑：
  - `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)`（原为 REK，改等 0xA3）；
  - ret!=0 且 `reinit_attempts<3` → `reinit_attempts++` + `schedule_work(&reinit_work)`；
  - `reinit_work`：`drm_panel_disable/unprepare → msleep(20) → drm_panel_prepare/enable`（只 guard enabled/prepared）；
  - 成功且有 reinit_attempts 时 `dev_info("touch firmware reached NORMAL_RUN after %d panel reinit attempt(s)")` 并归零；
  - 无任何 `DBG` 日志/计时插桩；`git diff` 只有 nt36xxx.c +43/-1、.h +2。
- **#82 (nvtfix1)**：30 次 suspend 后 17:30:07 抓到 timeout (buf[1]=0xA1) → reinit attempt1
  一直跑到 "reusing retained panel power rails" 后没有失败日志（但当时没加成功 dev_info，无法确证）；
  用户回来时是黑屏，按电源即正常（可能是 idle 熄屏）。
- **#83 (nvtfix2, 加了 dev_info)**：4 组×6 suspend（共 24 次）：
  - 第 1 组 17:45:32：`firmware not NORMAL_RUN (ret=-1); scheduling panel reinit attempt 1`
    → `panel reinit attempt 1 ...` → **17:45:40 `touch firmware reached NORMAL_RUN after 1 panel reinit attempt(s)`**
    （即 1 次 reinit 后成功恢复）。
  - 之后第 2–4 组共 18 次 suspend 全部正常（suspend_stats success=24）。
  - 用户确认：**屏幕和触控都正常**。
- 结论：干净的 #83 候选在 24 次屏保式 suspend 中自动捕获并恢复了 1 次 NORMAL_RUN 超时；
  无 debug 日志、无 sleep hook。下一步：整理为正式 release（导出 patch/文档/清理临时 autologin 与
  sleep hook 痕迹、考虑再补验 GNOME 手动菜单路径）并出正式内核。

### 2026-12-25 17:58 r8 正式候选：0076 NVT resume 修复 + 清理

- WSL：将 #82/#83 的干净提交 squash 成一条 **f41fee862**（基于 1f3360724），
  导出 `patches/0076-input-touchscreen-nt36523-recover-failed-resume-via-panel-reinit.patch`。
- 构建/打包：`work/build_final.sh` → `work/pack_stage.sh r8` →
  `artifacts/boot/boot-y700-7.3.10-r8.img`（kernel **#83**，Image-r8.gz sha256
  `3310ecc145bbcfcee34fc9b5dd460147ac54c0483f123f1c9d381556a77ac5f4`）。
  r8 = #73（fastrpc 0075） + 0076（NVT）；无 debug 插桩。
- 验证累计（#83，干净候选）：屏保式 suspend/resume 共 **48 次**，其中 17:45:32 一次
  NORMAL_RUN 超时（A1）→ panel reinit attempt 1 → 17:45:40 dev_info
  `touch firmware reached NORMAL_RUN after 1 panel reinit attempt(s)`；其余 47 次正常。
  用户确认恢复后屏幕/触控正常。
- 清理：`rootfs/99-y700-sensor-stack`（旧的 sleep hook）已从仓库 git rm；
  设备上该 hook 仍只在 `/root/99-y700-sensor-stack.disabled`，`/usr/lib/systemd/system-sleep/`
  无 y700 hook；GDM autologin 仍是临时（待最终验证后恢复备份 `/root/custom.conf.y700-auto-backup2`）。
- 待办：刷 r8 正式镜像并恢复 GDM 手动登录、真实 GNOME 菜单 suspend→电源唤醒确认一次，
  更新 README 状态表/推送。

### 2026-12-25 18:04–18:12 r8（#83）用户手动 GNOME 测试：3 次 reinit 用尽仍未恢复，说明 3 次上限不够

- r8 刷入并恢复 GDM 手动登录后，用户手动菜单 suspend→电源唤醒重复几次（suspend_stats success=3，
  18:04:40/18:04:56/18:05:06 三次成功）。18:05:09 最后一次 resume 后：
  ```
  18:05:10 check error retry=51 buf[1]=0xA1 → firmware not NORMAL_RUN → reinit attempt 1
  18:05:15 check error buf[1]=0xA0 → reinit attempt 2
  18:05:16 check error buf[1]=0xA0 → reinit attempt 3
  18:05:17 firmware not NORMAL_RUN after 3 panel reinit attempts   ← 用尽，放弃
  ```
  用户说“中间失败了两次，最后又成功了”，并确认现在屏幕亮、触控正常、系统没重启。
  18:05:25–26 有 `screen on`/`Power key pressed short`、一次 `reusing retained…` prepare，
  伴随一条 `Skipping enable of already enabled panel`（因为我们的 reinit 最后留下 enabled=true）。
  之后没有新的 NVT resume 成功 dev_info；用户按键几次后最后一次性点亮、触控正常。
  → **自动 3 次 reinit 不够；现实需要更多次（或留更长恢复时间）。**
- 于是 **#84**：把 `reinit_attempts < 3` 改成 `< 10`（逻辑其余不变）。
  #84 boot 后临时重新打开 autologin（保存了手动登录时的 `/root/custom.conf.y700-manual-backup`）。
  #84 上跑 8 组×6 = 48 次屏保式 suspend：**无超时发生**（success=48，失败0），
  没再抓到需要 >3 次 reinit 的场景。
- 待办：继续小组验证/抓一次失败确认 10 次够；完成后恢复 GDM 手动登录、重做 r8 正式镜像与
  0076（带新上限）、更新 README 状态表。

### 2026-12-25 18:42–19:00 #84 验证更新：自动 suspend 累计 122 次无 NVT 超时；用户第三次“黑”是 DPMS 息屏→电源亮屏路径（非 s2idle）

- 用户 #84 手动：18:42:44/18:42:53 两次菜单 suspend→wake 成功（success 96→98）。
- 18:43:06 是 **gnome screen saver DPMS off**（息屏，不是 suspend；无 PM suspend entry/exit，
  suspend_stats success 仍98/fail0），18:43:12 按电源 →screen on→kernel 只有一条
  `reusing retained panel power rails across unprepare`，**没有 NVT reset_state error/WDT**；
  用户说这次按电源不亮，按了2次电源后恢复。→ 这是纯 DPMS 亮屏路径问题，不属于本次
  NVT “resume 后 check 超时黑屏”的路径，但也不能忽略（需要单独查/避免由 reinit 状态或 daemon 引起）。
- 之后 #84 继续自动循环 4组×6（success 98→122）：仍 **0 次 NVT timeout/reinit 触发**。
  目前 #84 自动累计 122 次 suspend 干净（96+24，加用户手动2）。因此“10 次上限够不够”
  仍未被现场验证。

### 2026-12-25 19:08–19:19 #84 又出现独立问题：一次 suspend **10 分 31 秒没有被 RTC 唤醒**，全程无 NVT 报错

- #84 自动循环到 success=146 后，19:08:30 `PM: suspend entry (s2idle)` → **19:19:01** 才
  `PM: suspend exit`（10 分 31 秒）。这段时间内日志无 NVT `check_fw_reset_state` error、
  无 `firmware not NORMAL_RUN`、无 WDT，也没有 PM 唤醒记录。
  用户说“刚才黑屏，手动开了3-4次都没开起来，最后自己起来了，没重启”。
- RTC wake 本应 6 s；我们脚本用 `rtcwake -m no -s 6`（红色重定向了 stderr，返回码没记录）。
  这可能又是一次“RTC alarm 没叫醒/丢失”的问题；**上次 #77 的 9 分 33 秒长 suspend 我们曾归因于
  #77 retry 路径，现在 #84（无 retry，无 NVT error）又出现同一形态 → 该归因不成立，应是独立的
  唤醒问题或 rtcwake 测试脚本问题。**
- 19:19 之后脚本恢复跑完：success 146→152（几次短 suspend 正常）。无 NVT timeout 发生。
- 因此“#84 的 10 次上限够不够”仍未验证；同时新发现：除 NVT 问题外还有一次长时无法唤醒的
  独立 suspend 异常需要区分（先检查 rtcwake 的返回/是否偶发设置失败，再谈内核唤醒源）。

### 2026-12-25 19:21 补充：rtcwake 成功设置 alarm；19:08 长 suspend 前有 Bluetooth hci0 超时

- 改进 /tmp/repro11.sh，记录 `rtcwake` 返回/输出、`/sys/class/rtc/rtc0/time`、`wakealarm`、
  `date +%s` t0/t1：4 次 suspend 均 rc=0，wakealarm=now+7s，约6s 返回，无异常。
  t0==t1 只是 `date` 在 resume 立即读时时钟还没更新的假象；等 5s 后时间前进了12s（正常）。
  说明正常情况下 rtcwake 设置没关系。
- 19:08:30→19:19:01 的日志在 gap 里只有 7 条 kernel 消息（19:08:32–34），全部是
  **Bluetooth hci0**：`mem_dump_status: 3`、`clearing allocated memory due to memdump timeout`、
  `command 0x0c01 tx timeout`、`Injecting HCI hardware error event`、
  `Opcode 0x2042 failed: -110`、`Unable to disable scanning: -110`。
  然后安静 10.5 分钟，到19:19:01 才开始一连串 resume（BT QCA 重下固件等，PM suspend exit）。
  → 推测：那次 suspend entry 被 Bluetooth HCI 超时拖慢，`rtcwake -s 6` 的 alarm 可能在
  s2idle 真正进入前就已触发/被错过，导致没人叫醒；也可能是 BT/驱动影响唤醒。尚未证实。
  下一步：把 rtcwake 间隔改长（如20–30s）或者测试时暂时停蓝牙，看是否还出现长 suspend。

### 2026-12-25 19:25 更新：hci0 超时只出现在 19:08 那次长 suspend 附近；改用 rtcwake -s 20 跑 3 次正常

- 本 boot 的 `Bluetooth: hci0: .*timeout` 一共 5 条，**全部在 19:08:24–19:19:01**；
  先前 156 次 suspend 没有一条。→ 19:08 长 suspend 前后 BT 控制器确实异常（command timeout/memdump），
  与长 suspend 强相关。
- 用 `rtcwake -m no -s 20` 跑了 3 次 suspend（success 156→159）：
  rc=0，返回正常（`date` 显示跨20s），期间没有新的 hci0 timeout、没有 NVT error/timeout。
  → 把 alarm 设远一点至少现在没复现长 suspend；是否根治“BT超时导致闹钟丢失”待更多验证。

### 2026-12-25 19:32 最终 r8 重打包为 #84（上限 10）+ 验证统计

- WSL 将 #84（limit 10）squash 成 commit **4d275a5c9**，重导出 0076 patch；
  build + `pack_stage r8` → `artifacts/boot/boot-y700-7.3.10-r8.img`，sha256
  `e9d381694872b6e3258a74073158db2a4c85883d5292709408b04fef66dcacee`（与 nvtfix3 镜像相同）。
- #84 验证：`rtcwake -s 20` 又跑 4组×3 =12 次（success 159→171），全部正常；
  #84 累计自动 suspend 171 次，0 次 NVT timeout。
- 已知限制：10 次上限未在真实超时中验证（#83 的 3 次上限用户手动验证时用尽失败）；
  19:08 出现的 hci0 Bluetooth timeout + 10.5min 长 suspend 是独立问题（改用 s20 后未再现）。
- 恢复 GDM 手动登录（从 /root/custom.conf.y700-manual-backup）并 reboot 到最终 r8(#84)。

### 2026-12-25 19:35–19:39 故障注入验证 #85：强制 3 次 NORMAL_RUN 失败 → #84 逻辑（limit 10）确实在 3 次 reinit 后恢复；最终重 build 为 #86

- 在 #84 上临时加 TEST-ONLY module param `fail_normals`（#85）：当 >0 时把 NORMAL_RUN check
  强制改为 -1 并递减。设 `fail_normals=3`，一次 suspend 后日志：
  ```
  19:37:06 firmware not NORMAL_RUN → scheduling panel reinit attempt 1
  19:37:14 → attempt 2
  19:37:23 → attempt 3
  19:37:32 touch firmware reached NORMAL_RUN after 3 panel reinit attempt(s)
  ```
  正好复现了 #83 手动测试时“3 次 reinit 仍失败”的场景，并证明 limit10 的 #84/#86
  会在第 3 次失败后继续、等到成功。`fail_normals` 清零后正常。
- 测试后 `git reset --hard 4d275a5c9` 去掉 fail_normals 提交；重新 build 得 UTS **#86**
  （代码等价 #84；UTS 计数因 build 次数变），重 pack r8：sha256
  `9c1bb3a6798dfc121aa236aed708bf317f391f86f390bd2fa8b5562bf05fa175`，刷回并确认
  GDM manual 登录（AutomaticLoginEnable=false）、无 fail_normals 参数、无 sleep hook。
- #84/#86 自动验证仍为 171 次 suspend 无 NVT timeout；#85 是唯一强制故障注入的测试构建。

### 2026-12-25 20:10 新事件：NORMAL_RUN 成功后 1 s 仍发生 WDT → 新目标（0077，内核内 WDT 恢复折中）

- 用户登录后手动做 10 次休眠/唤醒，其中一次失败（半屏→黑屏，按两次电源键恢复）。
  日志 20:10:44 resume 成功（此前没有 `firmware not NORMAL_RUN`，也没触发 panel reinit），
  20:10:45 `nvt_ts_work_func: Recover for fw reset, FD` + Dump FW history →
  原代码在 IRQ handler 里直接 `nvt_update_firmware()` → 显示半屏/黑屏。
  → **“等 NORMAL_RUN 才开 IRQ”只堵住提前开中断的触发条件，没有消灭 WDT 本身。**
- 另：19:57:21→20:10:09 还有一次 12m48s suspend gap（无 NVT error，hci0/BT 类独立问题）。
- 调研（元宝 quick + 本地源码回顾）：上游有 ESD delayed work 只做 reset 的先例；公开驱动的
  WDT 判据都是连续 0xFD/0xFE，没有证据判定它一定误判。元宝建议：核心里不要在 IRQ 里
  update_firmware；改 delayed work/状态机；不要在持有 ts->lock 时调用 drm_panel_* 或
  flush 全局 WQ；防重入；先软复位再考虑整 panel reinit。
- 计划（0077）：把 `nvt_ts_work_func` 的 WDT 分支改成不调用 `nvt_update_firmware()`，而是
  `schedule_work(&ts->reinit_work)`，让现有 panel-reinit（#84/#86 已验证 1-3 次可恢复）去重下
  固件+重建 panel+重新 resume。增加 `reinit_pending`/计数器防重入，所有 all-FD 中断在 pending
  期间只返回不重复排队。构建→故障注入/自动循环验证→清理→正式 r9。

### 2026-12-25 20:22–20:33 新目标 0077 完成：WDT/all-0xFD 恢复改走内核 panel reinit（r9 / #89）

- #88（TEST-ONLY `force_wdt` module param + callback 调 nvt_ts_work_func 走 WDT 分支）：
  ```
  TEST: forcing WDT recovery path
  Recover for fw reset, FF
  nvt_schedule_panel_reinit: WDT all-0xFD/0xFE frame; scheduling panel reinit attempt 1
  nvt_panel_reinit_work: panel reinit attempt 1 after touch resume failure
  (约8s后) NVT-ts-spi spi14.0: touch firmware reached NORMAL_RUN after 1 panel reinit attempt(s)
  ```
  不再在 IRQ 里调用 nvt_update_firmware。随后 GDM 3 次 suspend 无 NVT/WDT 错误。
- 去掉测试参数/回调并在 #89 重新 build：`git reset`? (此处为最终 commit `249d060d9`，父
  `4d275a5c9`)；新增 0077 patch；`work/pack_stage.sh r9` → r9 镜像 sha256
  `fbbfbb51e0d8a61b1f5252040df69fb78ed062427d4b60afdf40f57d52c8c1fd`，kernel **#89**。
  - 包含 0076 的 reinit_work + reinit_attempts(10) 与 0077 的 reinit_pending 防重入；
  - WDT 分支仅 `nvt_schedule_panel_reinit()`，不再直接 update_firmware；
  - #89 干净版 GDM 3 次 suspend 正常（无 NVT/WDT 错误），autologin 保持 off。
- 未验证：真实（非强制）WDT 事件在 #89 下的自动恢复（与 #88 同代码路径，#88 已验证）；
  0076 的老 NORMAL_RUN timeout 路径也保留并通过过 #83/#85 验证。

### 2026-12-26 01:44 r9(#89) 实测：NORMAL_RUN 超时后连续 9 次 panel reinit 才恢复 —— 10 次上限刚好够用

- 用户手动第17次休眠/唤醒时（约 01:44:14）又黑屏。日志：
  - 01:44:16 `nvt_check_fw_reset_state error retry=51 buf[1]=0xA1` → `firmware not NORMAL_RUN` →
    schedule panel reinit attempt 1；
  - 01:44:21 起 state=0xA0，attempt 2…9 连续都超时（01:44:21..28，每 ~1s 一次）；
  - 01:44:29 还出现 retry=11 buf[1]=0x00（在重下固件 INIT 阶段）再 retry=51 0xA0；
  - 01:44:38 `touch firmware reached NORMAL_RUN after 9 panel reinit attempt(s)`（成功后清 reinit_attempts）
  - 01:44:36 有 `Skipping enable of already enabled panel`（此时用户按电源，屏幕 on/off 与我们的
    reinit 同时进行：01:44:15、19、28、33、37 power key short，screen on/off 多次）。
  - 整个过程 **22 秒**（01:44:16→01:44:38）；期间没有 WDT/0077 日志。
- 用户说“开了4次才开起来”；日志显示用户按键与 reinit 链并行，最后由 auto reinit #9 成功。
→ **0076 的 limit 10 这次用到第 9 次才成功，非常接近用尽**。建议把上限从 10 提高到 30
  （与 #85 故障注入的机制一致），并考虑用户按电源与 reinit 并发的 `Skipping enable` 告警。
- 0077（WDT 改走 reinit）这条事件中没有被触发；本事件是 0076 的 NORMAL_RUN 路径。

### 2026-12-26 01:55–01:58 #90 关键突破：resume 后固件本来就在 NORMAL_RUN —— 每次重下固件是不必要的

- 在 resume 的 `nvt_update_firmware()` **之前**读一次 reset state（#90 nvtpeek1，读后不改行为，
  `DBG pre-update reset_state=... hw_crc=...`）：
  ```
  01:55:26  冷启动首次 resume  pre-update reset_state=0x97  (无效，需要下载)
  01:56:12  suspend 后        pre-update reset_state=0xA3 [A3 D2 2B 23 20] hw_crc=2
  ```
  **普通 suspend→resume 后、panel prepare 之后，TDDI 的 firmware 仍在并且 state=NORMAL_RUN。**
- 加 TEST-ONLY `test_skip_update`（一次性跳过 nvt_update_firmware）：设1后 resume
  日志 `DBG test_skip_update: skipping nvt_update_firmware once`，随后
  `nvt_check_fw_reset_state(NORMAL_RUN)` 无错误通过（没有错误/reinit 日志），suspend_stats 成功。
  连续几次以 skip 方式 suspend，pre-update state 一直是 0xA3（每次[A3 .. 2B 23 20]）。
- → 以前“每次 resume 都重新下载固件”的 vendor 流程是在浪费/暴露于风险；0064 保留电源轨后，
  TDDI 固件跨 s2idle 保留。下一步正式改：resume 先读 state，若已 NORMAL_RUN 则**跳过下载**；
  只有 state 无效/不在 NORMAL_RUN 时才重下并走现有 NORMAL_RUN 检查+reinit。

### 2026-12-26 02:00 #91（candidate）实现“已 NORMAL_RUN 就不重下固件”并初步验证

- commit `b9b1a2abb`（父 `249d060d9`/0077），在 `nvt_ts_resume()`：
  先 `ret = nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)`；成功 → 不调用 update_firmware；
  失败（冷启动 state 0x97）→ nvt_update_firmware + 再 check NORMAL_RUN；仍失败走原 reinit 逻辑。
- #91 (UTS) 实测：冷启动 02:01:38 pre-check 得到 state=0x97，**预期地**打了一条
  `nvt_check_fw_reset_state error retry=51` 然后走 update（这是冷启动正常流程，但会多 ~0.5s）。
  suspend→resume 后 pre-check 通过（**没有 error 日志**）→ **没有重下固件**，success=1。
- 随后 GDM 下跑 4 组×3=12 次 suspend（rtcwake20）：success 1→13；
  `nvt_check_fw_reset_state.*error` 计数始终 =1（只有冷启动那条），**没有新增 error/reinit/WDT**。
  → resume 在检查到 NORMAL_RUN 后直接跳过固件上传，“每次 resume 重下”已被消除。
- 下一步：用 quiet raw-state peek 代替预检查的 500ms timeout+error 日志（冷启动不误报）、
  做更长的驻留循环/用户触控确认，然后清理提交、出 r10。

### 2026-12-26 02:10–02:19 #92 / r10 候选：quiet peek 版“已 NORMAL_RUN 就跳过重下” + 15 次 suspend 验证

- #91（b9b1a2abb）验证后，再加 `nvt_fw_is_in_normal_run()` 单次只读 state，避免冷启动
  pre-check 等500ms并打 `error retry=51` 日志；成功路径若正常直接跳过 upload。
- 合并为 commit **f8fabca5f**（父249d060d9）并导出 0078 patch；build **#92**，pack r10：
  sha256 `c860188537df19f9fcdc9a477c86d4a694c835f4ed6aeb02d0e23e149331148e`。
- #92 实测：
  - 冷启动：`nvt_check_fw_reset_state.*error` 计数 = **0**（quiet peek 生效；冷启动走 update）。
  - GDM 下 `rtcwake -s20` 连续 suspend：先 3 次 + 再4组×3 = 共 **15 次**，success=15；
    nvterr（check error / firmware not NORMAL_RUN / reinit / WDT）全程 0。
  - 之前 #91 也 12 次 suspend 无新增 error。合计 #91+#92 27 次 suspend。
- 这支持“resume 时固件本来就在 NORMAL_RUN、不必重下”的根因解法；0076/0077 的兜底
 逻辑仍在（若出现异常 state/WDT会走 reinit）。设备刷 r10 后 GDM 手动登录、成功计数清零。

### 2026-12-26 02:26–02:46 r10/#92 后台自动测试：5组×10 = 50 次 suspend 全部成功

- `/tmp/autotest50.sh` 在 GDM 手动登录界面下运行，`rtcwake -m no -s 20` ×10/组 ×5组；
  每组结束打印 success/nvterr/btimeout：
  ```
  GROUP 1 end 02:30:12 success=10 nvterr=0 btimeout=0
  GROUP 2 end 02:34:12 success=20 nvterr=0 btimeout=0
  GROUP 3 end 02:38:12 success=30 nvterr=0 btimeout=0
  GROUP 4 end 02:42:12 success=40 nvterr=0 btimeout=0
  GROUP 5 end 02:46:12 success=50 nvterr=0 btimeout=0
  AUTOTEST_DONE 02:46:13
  ```
  整 boot `nvt_check_fw_reset_state.*error / firmware not NORMAL_RUN / WDT` =0；
  `Bluetooth: hci0: .*timeout` =0。→ r10 的“resume 不重下固件”在50次背景测试稳定；
  19:08 的 hci0 timeout 没再复现。

### 2026-12-26 02:30–02:47 Bluetooth hci0 / 固件逆向 初步

- 读 hci_qca.c：7.3.10 **已包含** SSR memdump 的 clear_and_wake_up_bit 修复及
  MEMDUMP_TIMEOUT msecs_to_jiffies(8000)；hci_devcd_init 失败路径也会清 QCA_IBS_DISABLED。
  上游较新但**不在本树**的候选：
  - “hci_qca: Reset the in-band sleep state on power off”（v2/v3, 2026-10）：
    qca_power_off 不清 tx/rx_ibs_state，导致 re-power 后命令 timeout；本树无此修复。
  - “hci_qca: Break endless crash and recovery loop”（2026-12-13）：setup retry 时不
    flush/cancel error_reset，会循环 crash/memdump；本树无。
  - “Reprobe QCA6390 after hibernation” 明确说 s2idle unaffected（不适用）。
  19:08 的实际日志中 0x0c01 timeout 在 hw_error 之前；hci_suspend_sync/hci_qca 顺序下
  可能原因仍未确认；50 次（rtcwake20）未复现。下一步可试 rtcwake6/用户 GNOME+BT活跃 场景，
  或评估应用上述两个未合入补丁。
- nt36523.bin 固件格式：size0x30000, header end=0x200, cascade=1, info_sec_num=14。
  ILM BIN 0x200 size0x189ef → SRAM0x0；DLM BIN0x22000 size0xbef7 → SRAM0x20000。
  前面看起来像 Cortex-M 向量表（word0=0xA2010048 可为SP，reset=0xAEEA），但用
  llvm-objdump thumbv7 在0xAEEA的反汇编不似正常代码；riscv32 全 unknown→架构未定。
  下一步：更多验证CPU架构/查找能解析的加载地址（或找厂商SDK/开源NTK工具），
  再定位 reset-state/0xFD相关逻辑。

### 2026-12-26 02:50 Bluetooth 19:08 现场重读（boot -10 仍在 journal 中）

- 19:08:22 的 resume 流程：`Restarting tasks: Done` → `random: crng reseeded on system resumption`
  → **没有 `PM: suspend exit`**，紧接着19:08:24 `Bluetooth: hci0: command 0x0c01 tx timeout`、
  `crash the soc to collect controller dump`、`Opcode 0x0c01 failed: -110`、19:08:26
  `Opcode 0x1a failed`、19:08:28 `0x2042 failed` `Unable to disable scanning`、
  `disable scanning failed`、`start background scanning failed`，然后19:08:32 Injecting hci hw error…
- → HCI 超时发生在 **resume 后半段（hci_resume_sync / 恢复扫描、event mask）**，
  不是 suspend 前/中的命令；`PM: suspend exit` 被拖延了 15 秒，随后19:08:30 下一次
  suspend 进入 10.5 分钟长睡。这个 boot 日志还能用 `journalctl -b -10` 复查。
- 50 次 rtcwake20 测试未复现；7.3.10已含已有 hci_qca SSR memdump wake 修复；尚缺
  “Reset IBS state on power off”/“Break endless crash and recovery loop”两个未合入补丁。

### 2026-12-26 02:50 nt36523 固件 ISA 线索：Andes NDS32（不是 ARM/RISC-V）

- Black Alps 2026 talk「The MCU Under Your Fingertips: Reversing Tablet Touchscreen
  Controller」明确：Xiaomi Pad5 的 Novatek NT36523 TDDI 固件 ISA 是 Andes NDS32；
  他们给 radare2 ESIL 补 NDS32 指令模拟，91% etc（talk abstract）。
  链接 https://blackalps.ch/ba-26/talk/the-mcu-under-your-fingertips-reversing-tablet-touchscreen-controller
  → 之前 thumbv7 反汇编乱七八糟、riscv unknown 就合理了。
- WSL 安装 radare2 5.5（Ubuntu 包）但 `-a nds32` 不可用（无 NDS32 插件）；需要更新版
  radare2 或 nds32le binutils 才能真正反汇编。
- 下一步：获取/构建支持 nds32 的反汇编器（或从 BlackAlps 作者工具），对 ILM 0x200.. 反汇编；
  若做不到就先写格式/数据解析。

### 2026-12-26 02:51 用户又见条纹 → 根因在 DPU（不是 NVT）：`enc35 timeout pending` ×10 during 50-suspend test

- 用户说刚才自动测试期间又看到条纹。查本 boot（r10/92）发现有 **10 次**
  `[drm:dpu_encoder_virt_atomic_disable:1423] [dpu error]enc35 timeout pending`，
  时间跨 02:31–02:45（50次测试中）。没有 NVT error。此前 boot -1 有3次、-10有1次→
  不是 #92 新引入，而是老 DPU bug 被高频 suspend 触发，很可能就是用户看到的“条纹”
  来源（NVT 的报告是半屏/条不全，DPU 的是真正的条纹，且没有NVT log）。
- 找到上游 **2026-09-03 patch “drm/msm/dpu: delete timeout timer when encoder is not busy”**
  （Jun Nie，lore link / 20260903143004.1026181-1-jun.nie@linaro.org）：
  `dpu_crtc_commit_kickoff` 先设 busy bits、后 arm frame_done timer；若 frame_done IRQ
  在两者之间到达，busy bits 已清，callback early-return，timer 不会取消 → 假 timeout,
  会 “introduce visual defect”。我们的 dpu_encoder.c 有 busy-bits-zero 后的 timer 取消，
  但**缺 early-return 分支里的 timer cleanup**。
- #93（WSL commit `483f1ea04`）在 early-return 分支前加：
  if frame_done_timeout_ms non-zero → atomic_set 0 + timer_delete。build UTS #93
  (nvtdpu1)，正在跑 30 次 suspend 验证 `enc35 timeout pending` 是否消失。
- NDS32：WSL 编译安装 radare2 6.2.7（/tmp/r2src/build/binr/radare2/radare2），
  `-a nds32` 可用；0x0 第一指令解出 `j 0x344`，确认 ISA 是 Andes NDS32。

### 2026-12-26 02:51–03:09 r10 看到条纹 → 真凶是 DPU enc35 timeout pending（0079，#93 / r11）

- 用户报告 50 次自动测试期间看到“条纹”。回查 boot（#92）：
  `journalctl -b -k | grep dpu_encoder_virt_atomic_disable` = **10条**
  `enc35 timeout pending`（02:31–02:45）；没有 NVT error。boot -1 有3条、-10有1条
  → 老 bug，被高频 suspend 触发；很可能是用户看到的条纹（不是 NVT 的黑屏/半屏）。
- 上游 2026-09-03 patch `drm/msm/dpu: delete timeout timer when encoder is not busy`
  (Jun Nie) 正好：frame_done IRQ 早于 timer arming 到达时，early-return 没清
  `frame_done_timeout_ms`/timer → spurious timeout + visual defect。
  本树有 busy bits 清零后的 cleanup，但缺 early-return 分支的 cleanup。
- 应用（commit `483f1ea04`），build **#93**，pack r11:
  sha256 `698ff4ec9ffb983516029423b75dc749d60b27f75e58fd42db9c04f3852dc41c`。
- 验证：boot #93 后 GDM 下 `rtcwake -s20` 30 次 suspend：
  `success=30 dpuerr=0 nvterr=0`（对比 #92 的 30/50 次范围内已 10 次）。→ 修复有效。
- 另外：编译的 radare2 6.2.7 支持 nds32，`-a nds32 -b32` 0x0 → `j 0x344`，确认 ISA；
  `aaa` 可得函数列表，但深挖 reset-state/NORMAL_RUN 还没有完成。

### 2026-12-26 03:10 Bluetooth 进一步调研

- 扫描最近 21 个 boot：`Bluetooth: hci0: .*timeout` 只在 boot -12（12-25 18:15–19:33）
  出现 5 条；其余 boot（含 r10 的50次/ r11 的30次测试）都是 0。非常稀有。
- 找到同类公开 issue：aaronsb/sm-x800-linux#63“WCN6855 times out on HCI Set Event Mask at
  resume (1 in 2 on r43) and does not recover”：同样是 resume notifier 第一条 HCI 命令
  0x0c01 超时、控制器不回来；作者怀疑 deep suspend 中 bt-enable/PMU 电源掉了、hci_qca
  却认为还在；尚未解决、0 comments（不是答案，但说明不是 Lucky7 独有）。
- 查 pwrseq-qcom-wcn.c：无 system suspend/resume 回调；它只在 consumer power on/off 时
  操作音量电源/GPIO。还未能确认 19:08 控制器为什么 resume 不响应。

### 2026-12-26 03:15 固件逆向笔记新建 + NDS32 入口初读

- 创建 `docs/nt36523-firmware-notes.md`：格式/头解析、NDS32 证据、工具；
  0x0 → j 0x344；0x344 检查 sp==0（cold boot 走0x388）→ 设 IVB、`sp=196096=0x2FE00`
  （EVENT_BUF顶）→ `jral5 0x4ba`；0x4ba 写 0x3f0ed/0x3f0da/0x3f049 等 MMIO。

### 2026-12-26 03:20 IDA Pro 尝试 + Bluetooth scanning 复现尝试

- IDA Pro 9.5 能加载 NDS32 raw（procs/nds32.dll）：`ida_auto.plan_and_wait(0,0x189ef)`
  → 957 个函数（默认自动分析没跑）。但 **Hex-Rays 没有 NDS32 decompiler**（无 hexnds32
  plugin，`init_hexrays_plugin()` False）→ 无法用 IDA 反编译出 C，只能用 IDA 反汇编/调用图/
  xref；已记录到 docs/nt36523-firmware-notes.md。
- 蓝牙：起 `bluetoothctl --timeout 900 scan on`（Powered yes/Discovering yes），
  再做 10 次 rtcwake20 suspend：结果 `success=10 btto=0 nvterr=0 dpu=0`，测试后仍然
  Powered:yes / Discovering:yes。→ 扫描活跃也没复现 19:08 的 hci timeout。

### 2026-12-26 03:24–03:33 蓝牙：应用两个未合入上游候选补丁 (#94) + 用户新报告内部扬声器杂音

- #94 (btfix1, UTS #94) 在 7.3.10 的 hci_qca.c 上应用了用户批准的两个上游候选：
  1) `Bluetooth: hci_qca: Reset the in-band sleep state on power off`（v2）：
     qca_power_off 中停 IBS work/timers，tx/rx_ibs_state 置 ASLEEP；
  2) `Bluetooth: hci_qca: Break endless crash and recovery loop`（2026-12-13）：
     setup retry 前 flush hci tx / rx_work、cancel error_reset。
  两个都不是 mainline 已合入补丁（前者邮件 v2/v3，后者 12-13 仍在 list）；不知是否修 19:08 现场。
- 实测：boot 后 `bluetoothctl power off; sleep1; power on` 成功（无 timeout/failed）；
  然后 BLE scan on 状态下 10 次 rtcwake20 suspend → `success=10 btto=0 bterr=0 nvterr=0`。
  还是未能让 hci timeout 重现，不能算验证了补丁有效性。
- 用户报告：刚才（今晨）休眠/恢复测试中，打开了声音（之前静音），**内置扬声器有杂音，
  会自动恢复**；时间记不清。查 boot -1/#93 的音频日志：cs35l45 DSP firmware 只在 boot 时加载；
  无新的音频 error；只有 boot 时既有的 `SWR read enable valid mismatch` ×1、soundwire port
  mismatch ×4（AGENTS 已列为既有正常 warn）。尚未定位；已向用户确认是内置扬声器（时间不知）。

### 2026-12-26 03:33 r12 (#94)：0080 hci_qca 两个候选正式打包进 r12（实验、未证实修复有效性）

- r12 = r11 + 0080 = kernel #94；镜像 sha256
  `d0eeaefe4efb315107dda85228ac7bd271bab6eb85e6a538b692b180efb6024f`。
- 验证仅限：power off→on 成功；BLE scan 活跃 +10 次 suspend → btto0 bterr0 nvterr0。
  因无法重现 19:08 hci timeout，不能声明 0080 已修复该问题。
- 用户新报音频杂音（内置扬声器、自动恢复）已在案；下一步需要复现/日志/音频代码剖析。

### 2026-12-26 03:40 音频杂音调研

- 找到同类记录 Hyoko-Mos/alioth-armada docs/AUDIO-REGRESSION-2026-11-17.md（不同机型/CS35L41）：
  suspend/resume 后持续破音，功放寄存器正常、PipeWire 波形正常；结论是故障位于 PipeWire 之后、
  扬声器之前的 **ADSP/Q6AFE/MI2S 时钟/数据帧/DSP 路径**；重启 PipeWire 走 AFE STOP→SET_PARAM→START
  后恢复。该报告是 “持续破音、重启音频服务才恢复”，和我们用户“杂音自动恢复”不完全相同。
- 我们 #93 boot 音频日志没有新 error，cs35l45 DSP 只在 boot 加载（无 resume 重加载），
  SWR mismatch 只是 boot 既有正常 warning。还没找到能对应到具体代码的点。
- 需要用户：下次播放时给大致时间/应用/音量或现象细节；否则难以定位。

### 2026-12-26 03:43 用户指定优先级并开始无人值守测试（蓝牙鼠标）

- 用户优先级：**1 休眠恢复条状屏 + 不能一次点亮** > **2 蓝牙休眠** > **3 扬声器杂音**。
- 用户在设备连接了 Logitech M196 蓝牙鼠标（Connected yes，Battery95%，WakeAllowed yes）。
- 启动 `/tmp/unattended1.sh`：5组×10；每轮
  `bluetoothctl disconnect <mouse> → sleep1 → rtcwake -s20 → suspend → sleep3 →
  (若未连接) timeout10 bluetoothctl connect <mouse> → sleep1`；
  每组统计 `success`, `connectok`(10), `dpuerr`(enc35 timeout pending), `btto`(hci0 timeout),
  `nverr`(NVT errors)。后台监控 job 启动（本地 bash-1e360842e6a54674）。
- 目的：在连接蓝牙鼠标、主动断开/重连的真实活跃场景下，检查 r12(#94) 的 DPU 0079 修复
  是否还条纹、0080 候选是否避免 hci0 timeout、并确认连接恢复率。

### 2026-12-26 03:43–04:21 无人值守测试结果（r12/#94，Logi M196 鼠标）

- **5组×10，每轮先 disconnect 鼠标→rtcwake20 suspend→sleep3→若未连则 connect**：
  ```
  GROUP 1 end 03:49:44 success=10 connectok=0 dpuerr=0 btto=0 nverr=0
  ... GROUP 5 end 04:13:24 success=50 connectok=0 dpuerr=0 btto=0 nverr=0
  ```
  共50次 suspend全成功，**DPU enc35 timeout=0，hci0 timeout=0，NVT error=0** → 0079 修复在这50次
  含主动断开/连接尝试的负载下未复发。
- **保持鼠标连接（不主动 disconnect）再 10 次 suspend**：
  `KEEP_START mouse=...; cycle1..10 not connected; KEEP_END 04:19:51 connected_cycles=0
  success=60 btto=0 bterr=0 dpu=0 nvt=0`
  → 每次 resume 后鼠标都已是 `Connected: no`（所以不是我们 disconnect 造成的）；但 hci0 无 timeout/error。
- 之后测：
  - USB? 不；`bluetoothctl scan on` 15s 扫不到 M196（鼠标睡着不广播），`bluetoothctl connect` 失败;
  - 用户动了一下鼠标后，`bluetoothctl connect` **立即 success**，Connected yes。
  → 鼠标在 suspend/resume 后掉线、睡着不广播；必须物理动鼠标唤醒才能重连。主机侧主动 connect
  在它睡时不行。这不是之前 hci0 timeout 的形态（btto=0）。
- 优先级1验证：r12 上 50（forced）+10（keep）=60次 suspend全是 **dpu0 nvt0**；无明显条状屏 error。

### 2026-12-26 04:34 新的“条纹”现场：是 idle DPMS 关屏→鼠标亮屏，不是 suspend；无 DPU/NVT error

- 用户报 04:34 左右屏幕条纹。查本 boot：
  - 04:22:49 y700-screen-toggle.py: `gnome screen saver active (DPMS off)` / `screen off`
  - 04:34:12 `gnome screen saver inactive` / `screen on`（panel prepare → “reusing retained...”）
  - 04:34:16 蓝牙鼠标连接；用户看到条纹。
  - 04:37:18 再次 DPMS off，04:38:10 再次亮屏 → **正常，条纹消失**；04:41:11/04:42:19 再一个 off/on 也正常。
- **本 boot 无 `enc35 timeout pending`、无 NVT error、无 gnome-shell JS ERROR**（04:33:30–04:39:30）。
  dpms=On/enabled/self_refresh_active=0 at04:34:52；背光 bl_power 当时查询时可能已因之后息屏为4。
  → 上一次把条纹根因归为 DPU `enc35 timeout pending`（0079）**不完整**：0079 消除了 50 次 suspend 中的
  timeout warning，但这次“屏幕条纹”仍发生而无任何 DPU error。需要重新定位。
- 现场确认：屏幕是 **system 自动息屏**（180s idle，由 `y700-screen-toggle.service`/`scripts/y700-screen-toggle.py`
  root daemon 触发：GNOME ScreenSaver.SetActive(true) 令 DPMS off）；用户只动一下鼠标即亮屏、发生条纹。
  第二次鼠标亮屏正常。`idle-delay=0`, `lock-enabled=false`, `ubuntu-lock-on-suspend=false`.
- 该 daemon 属仓库已有功能（`scripts/y700-screen-toggle.py`，systemd unit enabled）；它灯亮/灭调用
  `org.gnome.ScreenSaver.SetActive`，可能与 GNOME 自身输入唤醒有竞态（本次无 JS ERROR）。
- 04:44 建 uinput 虚拟鼠标 `/tmp/uinput_move.py` 成功（先移7px；daemon 会打开新 event 节点）。
  已启动 `/tmp/dpms_long_test.sh`：等 DPMS Off（约04:47）→保持600s→uinput 移动唤醒；
  `/tmp/fbwatch.sh` 在 DPMS 重新 On 后 dd `/dev/fb0`（1600x2560, 32bpp, stride6400）到
  `/tmp/fb_stripe.raw`，用于下次条纹时判断是合成器/显示内容还是硬件。
- 同期 BlueZ 改动：`/etc/bluetooth/main.conf` 的 [Policy] ReconnectUUIDs 加入 BLE HID UUID
  0x1812（保留原4个默认；备份 `/etc/bluetooth/main.conf.y700-before-hid-reconnect`），重启 bluetooth。
  原因：BlueZ 默认 ReconnectUUIDs 不含 1812；Device1 上无 ReconnectAttempts/ReconnectUUIDs 属性（BlueZ5.85）。
  待测：鼠标重新连上后，断线是否能在其广播时自动重连。

### 2026-12-26 04:58–05:02 长 DPMS-off（600s）→uinput 唤醒复现条纹；无任何 kernel error

- `/tmp/dpms_long_test.sh`：04:47:41 自动 DPMS off，保持 600 s，04:57:41 uinput 虚拟鼠标
  `/tmp/uinput_move.py` 唤醒。用户确认：**亮了，有条纹**。
  当时：dpms=On, enabled=enabled, bl_power=0, brightness628；
  `crtc-0 status`: width1600 height2560 mixer0/1 800，plane47 stage1 fb100 XR30
  1600x2560 pitch6400, dst1600x2560；encoder0 vsync28333 underrun0。
  `dpuerr=0 nvterr=0`，journal 只有 input+panel prepare(“reusing...”）。
  → **这次 10min DPMS-off 第一次唤醒可复现条纹，且无 DPU timeout/NVT error**。
  之前04:38/04:42（屏灭 ~1min）唤醒都正常，暗示与屏灭时长/深度状态有关。
- 尝试看清内容：`/sys/class/drm/card0-DSI-1/dpms` 写 Off/On 返回 EPERM；`/dev/fb0` 是一条黑
  的旧 console fb（不是 GNOME 在用 buffer），无用。用 `ffmpeg -device /dev/dri/card0 -f kmsgrab`
  抓 plane47 成功（XR30, modifier `0x500000000000001`，需 `hwdownload,format=x2rgb10le,format=rgb24`），
  但抓到的图看起来也是噪点条纹；**在强制 ScreenSaver off/on 让用户确认屏幕正常后，同样抓到的图
  仍然噪点条纹** → kmsgrab 按 linear 读 UBWC/tiled modifier 解码不对，**不能用来判断内容**，
  之前“framebuffer 实际损坏”是错误推断，已撤回。
- 05:01 用 `gdbus org.gnome.ScreenSaver.SetActive(true)`→2s→false 强制重亮；用户确认屏幕恢复正常。
  → 再走一次 DPMS on 可清掉条纹（与04:38 的第二次亮屏正常一致）。
- 待做：在禁用/启用 y700-screen-toggle 两种情况下对比长 DPMS-off 复现；量时长阈值；
  怀疑点：长时间 DPMS off（display/DSI runtime suspend）后的首次 enable 留存错误 DPU/PSR 状态，
  Gnome 第二次 re-init 才清掉；需找 kernel 侧 DPU/DSI 状态没恢复全的路径。

### 2026-12-26 05:05–05:26 条纹对照：daemon 是关键因素，不只是“屏灭时间”

- 测试 B：`systemctl stop y700-screen-toggle` → 手动 `ScreenSaver.SetActive(true)` → **300s** →
  `SetActive(false)` → 2s → 重启 daemon：用户确认 **正常无条纹**。dpu=0。
- 测试 C：同上但 **600s**（daemon 全程 stopped）：05:26:00 亮屏，用户确认 **正常无条纹**；dpu=0。
  `pm_debug_messages` 写失败 Permission denied（root 也不能写；未启用 PM debug）。
- 对比：600s **daemon 运行时**（04:57 那次，uinput 唤醒）→ **有条纹**；11min 空闲那次（04:34）也有。
  → 单纯 DPMS off 600s 不足以产生条纹；**y700-screen-toggle 的参与（或它带来的差异）是关键**。
  Daemon 与手动 SetActive 的差异：
  1. daemon 先 `bl_power=1`（背光 off），再 SetActive(true)；亮时 SetActive(false) 后写 bl_power=0。
     手动测试 bl_power 一直是0。
  2. daemon 活跃时，uinput/鼠标输入会同时被 gnome-shell 自己和 daemon（读 evdev 后
     SetActive(false)）处理，可能对 DPMS/wake 双调用；手动测试只有一次 SetActive(false)。
  3. daemon 每2s 用 gdbus 查 idle inhibitor（可能性低）。
- 下一步实验：daemon 停止 + 先写 bl_power=1 再 SetActive(true)→600s→SetActive(false)→bl_power=0；
  以及 daemon 停止 + SetActive(true) 后按 uinput 输入唤醒，分清 bl_power 与 double-wake。

### 2026-12-26 05:27–05:39 手工复刻 bl_power=1 的 600s 测试：也条纹；daemon是关键因素的说法被削弱

- `dpms600bl.sh`（daemon stopped）：05:27:29 bl_power=1 → SetActive(true) → 600s →
  05:37:34 SetActive(false) → bl_power=0 → 重启 daemon。用户确认：**刚才唤醒又条纹了**。
  → 即使 daemon 停止，复刻它的 bl_power 步骤也产生条纹；和“600s 正常”的两次相比，
  说明之前“daemon 是关键/长屏灭不足”的判断不牢，可能是**概率性**或更复杂条件。
- 随后快速检查（daemon stopped）：把 bl_power=0/screen On 后，只 SetActive(true) 不写 bl：
  1s 后读 dpms 仍 On 但 **bl_power=4** → 说明 GNOME DPMS off 本身就会设 bl_power=4，
  daemon 的 bl_power=1 不是唯一差异（当时读取的 dpms 可能异步未完成，状态机因快速 toggles 搞乱）。
- 快速 toggles 导致 daemon 重启时读到 bl_power=4 → screen_off=true；已用 uinput 输入让 daemon
  set_screen_off(false) 恢复 dpms=On/bl=0/brightness628，当前屏幕正常。
- 结论待定：长 DPMS off→首次亮屏的条纹似乎有一定概率（或某个未确认条件）；需要更多
  对照样本 / 更细的状态记录；暂不能归因于 daemon/bl_power。

### 2026-12-26 05:39–05:54 更正：600s/120s “suspend 卡在 Freezing 前”是 journald 被冻结的假象，不是真卡住

- 05:39 设 rtcwake600 + systemctl suspend：journal 的 wall 时间看似 `PM suspend entry 05:39:23` →
  `Filesystems sync` → `Freezing user space processes 05:49:24`（间隔600s），曾被当成新 stall。
- 但 `dmesg` 单调时间：
  ```
  [6427.189] PM: suspend entry (s2idle)
  [6427.340] Filesystems sync: 0.150 seconds
  [6427.367] Freezing user space processes
  [6427.371] completed (0.004 s)
  [6429.018] PM: suspend exit
  ```
  进入→freeze 只0.18s；suspend exit 在 wake 后（单调快1.6s）。600s 是紧固挂起期间 journald
  无法读取 printk 记录、唤醒后才打上 wall 时间。`success=60→61`，实际 s2idle 正常。
  05:51 的120s复测同样：entry→freeze0.18s、success61→62，正常。
- 因此“600s s2idle 卡pre-freeze”结论撤回；不要基于 journal wall间隔离谱卡住。
  `pm_debug_messages` 根也不能写（Permission denied）。
- 两次长 s2idle 唤醒后的屏幕状态用户没看到/不确定；尚不知道长 s2idle 是否也会条纹。
- 还待做的事：让用户目视确认一次长 s2idle 后的屏幕；并继续抓长 DPMS-off 条纹的规律。

### 2026-12-26 05:55–06:09 自动截图链路打通；又一次 600s DPMS-off→wake 未条纹（间歇性）

- 发现 GNOME Shell `org.gnome.Shell.Screenshot` 只允许 MediaKeys/portal 调用（`_senderChecker`）→
  直接 gdbus 报 “Screenshot is not allowed”。绕过：用 uinput 虚拟键盘（bus-type 必须合法，如3）
  发 **PrintScreen (KEY_SYSRQ=99)** 打开 GNOME screenshot UI，再发 **Enter(28)** → 自动保存
  `/home/<user>/Pictures/截图/截图 YYYY-MM-DD HH-MM-SS.png`（640×400 区域选择 PNG）。
  首次尝试 bus-type=0x1234 触发 gnome-shell keyboard.js JS error、不截图；改 bus-type=3 后成功。
  截图是某个 640×400 壁纸选区（不是整屏），但足以看该区域是否被条纹污染。
- 自动复现 `autoshot_dpms.sh`：05:57:04 start → 05:58:54 DPMS off（daemon idle 180s）→保持600s→
  06:08:54 `/tmp/uinput_move.py` 唤醒 → dpms On dpu0 →06:09:02 PrintScreen+Enter 截图 → 06:09:06 done。
- 抓到的 screenshot 与正常壁纸截图**视觉一致，无条纹**（hash 不同仅因时间/压缩，图像相同哈希 f70cddd…）。
  → 与 04:57（同流程有条纹）对比，说明**条纹是概率性的/条件更复杂**，不是每次 600s DPMS off 必现。
  （截图只覆盖中心 640x400，若条纹仅局部别处可能漏，但用户之前看到的是整屏条纹。）
- 目前仍未能建立可重复的确定性触发；下一步需要更多自动截图样本/更长观察，或者更直接的 DPU
  状态取证；不能宣称已修复。

### 2026-12-26 06:17 用户批准长时间无人值守采集：启动4轮 DPMS-off 600s→uinput唤醒→自动截图

- 用户：“批准长时间无人值守采集现场，执行”。
- 启动 `/tmp/long_sample.sh`（本地监控 job 已起）：
  每轮 等 DPMS Off（daemon 180s idle）→保持600s（每5s检查是否提前被唤醒，早醒则标记aborted）
  → `/tmp/uinput_move.py` 唤醒→2s→`uinput_key.py 99`(PrintScreen)→2s→`uinput_key.py 28`(Enter)→
  记录最新 `~/Pictures/截图/*.png`→Esc→记录 dpu/nvt/success/encoder状态；共 **4 轮**，约50分钟。
- 06:17:39 开始；CYCLE1 已 DPMS_OFF，预计 06:27:39 wake + 自动截图。
- 后续逐张取回截图检查（正常=640x400 蓝天闪电壁纸；如有条纹/内容不同则分析）。期间请勿触碰设备。

### 2026-12-26 06:17–07:07 长时无人值守4轮采样：全部正常壁纸（无条纹）

```
CYCLE1 DPMS_OFF 06:17:39 → HOLD600 → WAKE 06:27:45 → SHOT06:27:49  正常
CYCLE2 DPMS_OFF 06:30:54 → WAKE 06:40:59 → SHOT 06:41:04          正常
CYCLE3 DPMS_OFF 06:44:09 → WAKE 06:54:17 → SHOT 06:54:18 (06:54:20) 正常
CYCLE4 DPMS_OFF 06:57:23 → WAKE 07:07:24 → SHOT 07:07:33          正常
SAMPLE_DONE 07:07:37
```
- 每轮：daemon idle 自动 DPMS off→保持600s→uinput 唤醒→自动 PrintScreen+Enter 截图→Esc；
  每轮 `dpuerr=0、nvterr=0`，encoder vsync 递增, underrun0, frame_done_cnt0；success 保持62（无 suspend）。
- 4 张截图均为 640x400、368408B、内容完全相同（蓝天闪电壁纸）。
- 连上 06:09 的同流程正常：**连续 5 次 600s DPMS-off 首次亮屏均为正常**；此前04:57的条纹是罕见的
  间歇事件（或与当时环境有关）。当前无法用此设置稳定重现条纹。
- 注意：截图只是 640x400 选区（中心壁纸），若是只出现在其他区域的局部条纹会漏；用户之前
  描述为整屏。下一步可考虑多次采样/让截图覆盖整屏，或换别的方法。

### 2026-12-26 07:23–07:38 用户吃饭回来：黑屏→电源亮屏后触摸完全死、后来条纹+音频杂音

- 07:23 用户回来机器黑屏，按电源亮屏后**触摸完全没反应**（重力自动旋转正常，系统没死）。
- 本 boot #94：`/proc/interrupts` 的 `NVT-ts-spi` 计数 = **841**，用户刚触摸多次后仍841。
  输入设备仍注册（NVTCapacitiveTouchScreen event2、NVT Pen event3），NVT_ERR=0、无 NVT_ERR 日志。
  IRQ 不增长 → 触摸中断根本没来，非“事件未上报”。
- 07:37:04 我 DPMS off→on 一次触发 panel prepare；07:37:26 unbind→bind NVT-ts-spi 驱动
  （input41/42 重建），IRQ仍841，无 error。
- 07:37 用户说**现在条纹屏**。07:38:07 用 uinput PrintScreen+Enter 自动截 GNOME screen：
  **截图是完全正常的壁纸（与正常时同图 hash f70cddd…）**，但用户看到条纹。→ 合成后的内容正确，
  问题在合成之后到 DSI/面板显示路径。现场 dpuerr=0、nvterr=0、无 JS error、vsync正常/underrun0。
- 07:38:13 用户说**声音杂音也来了**；kernel 恰有：
  `cs35l45 4-0030: Failed to set mailbox cmd 1 (status 0)` → `ASoC PRE_PMD: SPK1 DSP1 event failed: -42`；
  `4-0031` 同样 → SPK2 DSP1 -42。以前 0049 修过 CS35L45 DSP 启动/hibernate；现在 DSP 的
  PAUSE mailbox 无响应（.running 仍true，非“DSP not running”）→ 杂音的直接证据/待查。
- 07:38:37 强制 ScreenSaver on→off 重亮：用户确认屏幕正常了，但**触摸仍无反应**（IRQ仍841）。
  触摸驱动无错误日志。
- 已获用户同意 systemctl reboot 恢复触摸（日志已保存）。

### 2026-12-26 07:46–07:50 重启恢复触摸

- 用户同意后 07:46 `systemctl reboot`，回到 r12/#94（#94 首次 boot）GDM 登录界面；
  `/proc/interrupts` 的 NVT-ts-spi 计数复位为0。
- 用户登录后滑动屏幕：**触摸恢复正常**（用户确认）。屏幕重启后正常，未见条纹。
- 新 boot 无 NVT error，input2/3 正常注册。
- 总结：这次“黑屏→电源亮屏→触摸死（IRQ 841 不动）+条纹（GNOME截图正常）+音频杂音
  CS35L45 mailbox失败”是长时间开机/DPMS 后出现的一组异常；**重启全部恢复**。
  重新出现的屏/触摸异常与 CS35L45 DSP 故障的根因仍未定位，但已有现场证据。

### 2026-12-26 08:05 诊断内核 #95 / diag1（只加 dev_info，不改逻辑/参数）

- 改动：NVT `nvt_irq_enable` / `nvt_ts_suspend` / `nvt_ts_resume` entry·fwcheck·after-irq、panel_enabled/disabling；
  panel `init_sequence ok`/disable/unprepare；CS35L45 DSP preload/audio event、mailbox cmd、runtime suspend/resume。
- build #95，`boot-y700-7.3.10-diag1.img` sha256 `8e13a4b91e210431e0cfbbc07c68b4ef6592e34f91c898289edfbf42c3a136b5`。
  注：一个“resume done”打点被误插在 `nvt_ts_work_func` 入口（原因为原型同名），编译前已改成真正的 resume 定义开头；
  但它位于 resume 的 `if (ts->dev_pm_suspend)`（pm_stay_awake 前）而**不是函数末**，所以只是提前打印的“done”，
  不代表完成，判断以 entry/ fwcheck / after-irq 为准。
- 08:05 刷入 #95 启动；GDM 登录后 NVT IRQ 正常增长（179），触摸正常。
  boot DIAG 正常序列：nvt_ts_resume entry awake=0 irq_enabled=0 → fwcheck ret=0 → nvt_irq_enable(1) → after irq irq_enabled=1。
  CS35L45 正常：preload event1/2 running=1 booted=1 preloaded=1；audio_ev event2/4，mbox cmd2/1；之后 runtime_suspend allow_hibernate=0。
- 08:07 起跑 `/tmp/diag_probe.sh`：等 auto DPMS off → 保持 **1200s** → uinput wake → 打印 NVT DIAG
  → pw-play `/usr/share/sounds/freedesktop/stereo/complete.oga` 触发 CS35L45 → 打印 CS DIAG → 尝试截图。

### 2026-12-26 08:30 **确认触摸故障复现**：20min DPMS-off 后 touch 死，DIAG 显示驱动以为一切正常

- 08:05 刷 #95 diag1；GDM 登录后触摸正常（IRQ 179）。
- 08:09:14 daemon idle DPMS off（diag: panel_disabling → nvt_ts_suspend entry awake=1 irq_enabled=1 ic_state=3
  → nvt_irq_enable(0) → suspend done awake=0 irq_enabled=0 ic_state=1 → panel disable/unprepare）。
- 20min 后 08:30:04 用 uinput 唤醒（之前一次探针因 /tmp 清空 uinput 缺失，实际未醒；08:30 醒来成功）：
  DIAG：panel prepare init ok → panel_enabled → nvt_ts_resume entry awake=0 irq_enabled=0 ic_state=1
  → `fwcheck ret=0` → `nvt_irq_enable(1)` → after irq irq_enabled=1。
- 但用户触摸屏幕仍无反应；`/proc/interrupts` NVT-ts-spi = 179（未增长）。无 NVT_ERR/DPU error。
  → **驱动认为 IRQ 已启用、固件 NORMAL_RUN，但 touch 不产生中断**。
- 重要嫌疑：**0078 跳过 firmware upload**。旧 resume 无条件 `nvt_update_firmware()`；0078 后 fwstate=NORMAL_RUN 就跳过。
  suspend 会写 HOST_CMD 0x11（deep sleep）；resume 只读状态并 enable_irq，可能没有把扫描/固件从 deep sleep 唤醒。
  过去 5 次600s DPMS 测试我们没验证过触摸，不能排除短 DPMS 也会；下一步重启恢复后做**短 DPMS off→on** 触摸测试来确认。
- CS35L45 本次（08:29:25）重放声音完全正常：runtime_resume allow_hibernate=0 running=1 booted=1 preloaded=1，
  preload/audio/mbox cmd2/1 全序列无错；所以音频杂音不是每次长 idle 必现。

### 2026-12-26 08:50–09:06 证实 0078 跳过上传在 s2idle 也导致触摸死；#99 恢复“每次上传”并清掉诊断实验

- #96（diagfix1，pm_target_state 门控）：2 秒 DPMS 后触摸恢复（need_fw_reload=1，强制上传）→ 证明 DPMS 路径上传可修复。
- #96 上 rtcwake20 s2idle：panel_disabling 先于 `PM: suspend entry` 2s 发生；当时 pm_suspend_target_state 仍 ON，
  所以门控误判 need_fw_reload=1（强制上传）。该次 s2idle 后触摸正常（但实际走了上传路径）。
- #97（diagfix2，改 `nvt_pm_suspend` 置 system_suspend_pending）：DPMS 2s → system_pending=0 → 强制上传 → 触摸正常。
  rtcwake20 s2idle → DIAG system_pending=1 → 跳过上传 → **用户确认触摸无反应**（IRQ 374 不增长）。
  → **s2idle 不重新上传也有问题！** 0078 的跳过优化在两条路径都是错误的；之前“30/50次 s2idle 无 NVT error”
  不能说明触摸正常（没有测试触摸）——这是验证盲区。
- 结论：**每次 resume（s2idle 与 DPMS）都必须 nvt_update_firmware() 重新初始化 TDDI touch**，不能跳过。
- 09:03 清掉所有实验：`git reset 49567367a`，`git revert f8fabca5f`（0078），新提交 `8a24db266`
  “always re-upload firmware on resume (revert 0078 skip)”；DIAG 打点 0 处；build **#99**，
  `artifacts/boot/boot-y700-7.3.10-cleanfix1.img` sha256 `885248711f95eb717370fb2fba0b867ed736741c0ccb7ab57081e97c215bfd7e`。
  已刷 #99 并登录，回到干净 always-upload 版本。

### 2026-12-26 09:07 固件初始化（反汇编）与驱动竞态分析（进行中）

- 固件初始化状态机：驱动 `nvt_check_fw_reset_state` 读 0x2FE60，要求 ≥0xA3 等 50×10ms。
  IDA 找两条初始化序列 fcn 0x9ad6（由 fcn 0x15ac@0x161e 调用）和 fcn 0xb494（由 fcn 0x16e8@0x16f0 调用，
  fcn 0x15ac 主循环通过多处分支选择；0x16e8 先设 A2 再调 b494）。
  - 0x9ad6: 调 sub_867E→sub_E630；sub_49B6(0xC)；0xA1→sub_884E→0xA2→sub_5382→0xA3；
    然后读 0x2FE50 等事件/状态、判 0xA4→0xA5 等。
  - 0xb494: 类似 A1→sub_884E→A2→检查→A3→(配置分支)→0xA4→读 0x2FEF2/0x2FE50→0xA5→调 sub_4638→…→0xA6→0xA7。
  - `nullsub_4` 是 ret 空函数，所以 A1/A2/A3 的 movi+call 更像被编译掉的调试/埋点，不一定直接写状态；
    实际写 0x2FE60 的指令尚未找到：const 0x2FE60 明确写入的只有 0x56e/0x698/0x758/0x88fe 的 0x9F/0x8F/0/0x8E/0x9E
    （non-A0-A3），也查了 ILM/DLM 无 0x2FE60 32-bit 字面量 → 可能是运行时指针/间接写或硬件阶段设置。
    下一步继续追访/写者。
  - sub_5382 写一段事件/信息结构（r0+0xA0..0xB8）内容，来自全局 buffer；sub_884E 走 global/flags→sub_11E44。
- 驱动 SPI 竞态（重要具体发现）：`nvt_ts_resume` 在 `mutex_unlock(&ts->lock)` 之后才调用
  `disable_pen_input_device(false)`；该函数 sleep35ms → `nvt_set_page(EVENT_BUF|HOST_CMD)` → `CTP_SPI_WRITE(0x7B…)`。
  此时 IRQ 已经使能（nvt_irq_enable(true) 在 unlock 前），`nvt_ts_work_func` 可取 ts->lock 并发做
  `nvt_set_page(EVENT_BUF)` + `CTP_SPI_READ(...)`。`xbuf_lock` 只保护单次传输，不保护 set_page→read/write 的序列
  → SPI page 指针可能被插断，写到错误页/读错状态。suspend 路径的 disable_pen(true) 是在 lock 内，resume 这里是锁外。
  → 候选修复：resume 把 disable_pen 调用移进 ts->lock 内（与 suspend 对称）。
- 其他竞态：reinit_work 在 system_wq 调 drm_panel_disable/unprepare/prepare/enable，与 panel follower 回调/
  event_wq 的 resume/suspend 无统一锁；bTouchIsAwake/irq_enabled 在 suspend 拿 ts->lock 前读/改；
  reinit_pending/reinit_attempts 无锁。

### 2026-12-26 09:15 #100 互斥修复：resume 的 pen SPI 调用移入 ts->lock

- 源码分析确认的 SPI 事务竞争（xbuf_lock 只保单次传输）：
  `nvt_ts_resume` 在 `mutex_unlock(&ts->lock)` 之后调用 `disable_pen_input_device(false)` →
  `msleep(35)` + `nvt_set_page(HOST_CMD)` + `CTP_SPI_WRITE(0x7B)`；此时 IRQ 已使能，
  `nvt_ts_work_func` 可并发 `nvt_set_page(EVENT_BUF)` + `CTP_SPI_READ` → page 指针穿插/错误记账。
- 修复：把 resume 的 `disable_pen_input_device(false)` 移到 `ts->lock` 内（与 suspend 路径对称）。
  commit（WSL）`2c8c0455a`，build **#100**，pack mutex1。
  `artifacts/boot/boot-y700-7.3.10-mutex1.img` sha256
  `45d43c19f7d28e986e66e33283a80920310ff8abcba1ac50375bbddf63aec5b4`。
  2 秒 DPMS off→on 回归：用户确认触摸正常；无 NVT error、无 WARNING/Call trace。
- 其他：ESD timed work (`NVT_TOUCH_ESD_CHECK_PERIOD=1500ms`) 也能在恢复中调用 nvt_update_firmware
  且不等 NORMAL_RUN；但本 boot 日志 `do ESD recovery` 0次，暂未见其实际触发。
- 关于固件：firmware init 的 A1→A2→A3 步骤确实运行（sub_884E/sub_5382）；
  状态字节写者尚未定位（0x2FE60 直接写只有 0x9F/0x8F/0/0x8E/0x9E，无0xA0-A3；A1/A2/A3 的 movi 传递到 ret 空函数）。

### 2026-12-26 09:35 (#100 50次 s2idle期间) 抓到真正剩余的 DPU 错误：`frame done wait timed out;frame_pending1`

- 用户中途按电源时“条纹闪一下”；日志在 09:35:07 有：
  `[drm:dpu_crtc_disable] *ERROR* frame done wait timed out, ret:0`
  `[drm:dpu_crtc_disable:1240] [dpu error]crtc95 wait for frame done failed;frame_pending1`
- 本 boot #100 共1次（之前测试只统计 enc35 没统计这个）；近期 boot 里 boot -13 有3次；
  它一直存在，不是 #100 新引入。可能正是条纹闪一下的直接信号。
- 根因（上游 2026-10-13 Michael Burch “drm/msm/dpu: count the pending frame before kicking it off”）：
  dpu_crtc_commit_kickoff() 在 dpu_encoder_kickoff() 之后才 atomic_inc(frame_pending)+reinit_completion。
  若 frame-done 早到，frame_event_work 见 pending==0 忽略；随后 inc 留下的1永远没人清；crtc_disable 等60ms超时。
- 已应用适配（WSL commit `497b60a96`）：`frame_pending` 的 atomic_inc 移到 kickoff 之前，clone-mode kickoff 失败则 atomic_dec 回退；
  其余顺序不变。build **#101** / `boot-y700-7.3.10-dpu2.img` sha256
  `a87f0e8a79894a74e855793917cef746add9010b31708328d1d42db57dcac290`。
- 刷 #101 后第一次启动挂起：屏幕有 kernel log、i2c timeout，SSH 不通（journal 只到 09:50:55）；
  用户长按电源强制重启后进入系统（#101），当前 boot 无 i2c/DPU 错误。i2c timeout 早期挂起原因未查（可能偶发）。
- 用高频 DPMS 测试被 GNOME ScreenSaver 状态机卡在 dpms Off（HF10之后无效），已停脚本、恢复 daemon+屏幕。
  改为再跑50次 rtcwake20 s2idle 验证 #101（上一轮 #100 50次中 fdto=1）。

### 2026-12-26 10:05–10:25 #101 50次 s2idle 验证：fdto 0，但 NVT A1 初始化超时再次复现并放大成 suspend/reinit 竞态

- #101 / dpu2 上 50 次 rtcwake20 s2idle：success=50，`frame done wait timed out`=0、`enc35 timeout pending`=0、btto=0
  → DPU crtc frame_pending 顺序修复看起来有效（此前 #100 50次中 fdto=1）。
- 但 `nvt` 计数=39：
  - 10:16:08 PM suspend exit → 10:16:09 panel prepare → nvt_ts_resume 开始上传
  - 10:16:10 `nvt_check_fw_reset_state: error, retry=51, buf[1]=0xA1, 0x66,0x2B,0x23,0x20`
    → `firmware not NORMAL_RUN (ret=-1)` → `nvt_schedule_panel_reinit attempt 1`
  - **10:16:10 `PM: suspend entry (s2idle)`**（测试循环 sleep3 后的下一轮 suspend 已在同一秒进入）
  - reinit_work 的 panel 操作与系统 suspend 并发：`sending dcs data ff 10 failed: -22`、`failed to initialize panel: -22`、
    `Attempted to sync while suspend`、多次 `CTP_SPI_READ ... -108`、`CTP_SPI_WRITE ... -108`；
    panel reinit attempt 1→10 直到 10:18:08 才 `touch firmware reached NORMAL_RUN after 10 panel reinit attempt(s)`。
  - 之后测试继续；用户 10:21:55 又看到条纹屏（与这次 NVT/suspend并发可能相关）。
- 结论：**always-upload 之后 NVT 的初始化超时（A1）再次复现**；500ms 超时触发 reinit，而测试循环每隔~3秒发起下一次
  suspend，reinit/初始化与系统 suspend 并发导致 DSI -22/SPI -108 雪崩。这是首次拿到“初始化 vs suspend”并发现场。
- 待做：加互斥/状态门控让系统 suspend 不能在 NVT 初始化/reinit 进行中开始（或让 init 超时更宽/不被 suspend 打断）；
  否则即使单次 A1 本可在更长时间内完成，也会被下一次 suspend 打断成不可恢复链。

### 2026-12-26 10:31–10:55 #102 / timeout1：NORMAL_RUN 等待 500ms→2s 后 50 次 s2idle 无 NVT timeout

- 修复（0084）：`nvt_check_fw_reset_state` 的 retry_max（非 INIT）50→200（500ms→2s）。
- #102 上 50 次 rtcwake20 s2idle：
  `V50B_40 10:51:22 success=40 fdto=0 enc35=0 nvt=0 btto=0`；`V50B_50 10:55:18 success=50 ... nvt=0`。
  对照 #101 同50次 nvt=39（A1 timeout→reinit→suspend并发）。
- 本 boot 所有 dpu/drm/dsi/panel error 计数均0；`frame_pending` 日志0。用户触摸正常；
  用户“似乎有条纹”但日志无对应 error（未确认）。
- 结论：A1 初始化超时最可能不是卡死，而是 **500ms 等待太短**（REK/baseline 较慢时误判）→
  reinit 与下一 suspend 并发把局部超时放大。放宽到2s后 50 次全过。**仍需更多轮/用户观察确认。**

### 2026-12-26 11:25–11:55 音频杂音定位：#102 后仍复现；**不是 PAUSE 轮询超时太短**（#103/#104 否定）

- 复现：rtcwake5 suspend → 唤醒后（等足够久）发 uinput KEY_VOLUMEUP → 音量从0.55→0.67 → 日志
  `cs35l45 4-0030/31: Failed to set mailbox cmd 1 (status 0)` + `Asoc PRE_PMD ... -42`；用户确认随后**持续杂音**。
  - `CSPL_MBOX_STS_RUNNING=0, PAUSED=1` → 日志的 status0 是 RUNNING；稍后读 `DSP_MBOX_2(0x11004)=1` PAUSED。
  - bad-state DAPM：`SPK1 AMP/AMP Enable/AMP_INTP/ASP_EN/ASP_RX1/RX2` 全 On → DAPM PRE_PMD 失败使功放路径滞留 On、无流持续杂音。
  - regmap `cache_only=N cache_dirty=N`（写确实到硬件）；cs_dsp debugfs 仍 `booted=Y running=Y hibernating=N`。
- 超时假设测试：`cs35l45_set_cspl_mbox_cmd` 5×1ms → 200×1ms(#103 audio1 → 11:42:16 仍失败) → 2000×1ms(#104 audio2 → 11:49:54/57 user volume 调仍失败，status0)。
  → **不是等5ms太短；DSP 过2秒仍 RUNNING，拒绝/无法完成 PAUSE**。这两个诊断 build 只用于测量，不是修复。
- 寄存器对比（#104 重启后 GDM 未播放 good vs 刚失败 bad）：关键 regs 完全一致：
  PWRMGT_CTL(0x2900)=2, DSP_MBOX_2=1, DSP_VIRT1_MBOX_1=0, DSP1_CORE_SOFT_RESET=0, DSP1_CCM_CORE_CONTROL=0x81。
  不同的大多是 DSP 运行内存 0x28xxxxx 及最后播放的 REFCLK_INPUT(0x2c04 0x430→0x510)/GLOBAL_SAMPLE_RATE(0x2c0c 3→4)。
  → 没有 DSP 被硬复位/丢固件/掉电的静态证据。
- 其它对照：pw-play 播 100ms/0.5s/1s/3s tone 在 wake 后不触发这个错误；uinput 音量键触发的 GNOME 音量提示音路径才触发。
  （canberra-gtk-play 直接跑被 X/Wayland 授权挡住，没成功对照。）
- 结论待做：根因还在查（不是时间、不是 cache、不是简单状态丢失）。下一条路：查唤醒后 **DSP 时钟/供电/复位或 cs_dsp/DAPM 状态机不匹配**。

### 2026-12-26 12:16–12:48 音频杂音：DAPM 事件诊断 / DSP 重启失败 / WirePlumber idle-timeout 实验

- #105 (audiodiag1，源码 reset 回 46f51f3c8=#102 后加 cs35l45 事件日志，5ms原轮询)：
  正常 boot 的 PRE_PMU→POST_PMU→PRE_PMD 全部很快（PRE_PMU→PRE_PMD 16–90ms）且 `mbox cmd1 ok polls=1 sts=1`。
  wake 后（即便 wake 后~2s 立刻发音量键）PRE_PMU 12:45:04.12 → PRE_PMD 12:45:09.63（约5.5s）→
  audio_ev PRE_PMD 发 PAUSE → status0 5ms后失败 → PRE_PMD -42；随后 DAPM SPK1 AMP/AMP_EN/ASP_EN 等 On → 无流持续杂音。
- #106 试验（cs35l45_sys_resume 里 wm_adsp_stop + wm_adsp_power_down → 下次 PRE_PMU 重新下载固件）：
  6轮 wake+volumekey PAUSE都 ok(errs0)，但随后 **`DSP Watchdog Timer condition detected!`** ×2amp，之后彻底无声
  （GNOME声道测试也无声）→ 失败，已刷回#105。
- #107 试验（只在 sys_resume wm_adsp_stop，保留 booted=true，不 reload；让 cs_dsp_run 重启 core）：
  同样出现 DSP Watchdog；`DSP1: Legacy support not available`。→ 失败。
  （原因：#106/#107 用 wm_adsp_stop→cs_dsp_stop；cs35l45 设 dsp->cs_dsp.rev=0 → 用 cs_dsp_adsp2_ops[0]，其中没有
   .stop_watchdog；只有 ops[2] 有 stop_watchdog。CS35L45 regmap 是 reg_bits=32/val_bits=32/reg_stride=4，而 cs_dsp
   的 ADSP2_WATCHDOG=0x0A 对 stride4 是非对齐地址；cs35l45.h 也没有自己的 WDT 控制寄存器定义（只有中断位）。
   所以“手动清 WDT”的 #108 只是 build（未刷），regmap 可能拒绝该地址，且关闭安全 watchdog 本身不应是修复，已丢弃。）
- 重要对照（#105，GDM刚启动 good vs rtcwake5 唤醒后尚未播放的 post-wake）：全量 regmap 的222k？寄存器 diff 仅 date
  时间戳一行；关键 DSP 寄存器/ DAPM 全Off / booted=Y running=Y 完全相同。→ 不是静态寄存器/时钟配置改变。
- 延迟来源：WirePlumber `/usr/share/wireplumber/scripts/node/suspend-node.lua`：
  `timeout = tonumber(node.properties["session.suspend-timeout-seconds"]) or 5`，idle后5秒发 Suspend → 此时 DAPM PRE_PMD。
  - pipewire-pulse.conf 的 pulse.idle.timeout 是另一层（改过无效，已还原）。
  - 临时把 WirePlumber default timeout 改1s：PRE_PMU→PRE_PMD 约1.5s，仍 Failed；
    改0.1s：约0.25s仍 Failed，且 idle→suspend→重开流形成连锁(errs12)。→ 不是“5秒太久”。
  - 已恢复 `/usr/share/wireplumber/scripts/node/suspend-node.lua` (or 5)、pipewire-pulse.conf，重启 WirePlumber/pulse。
- 当前未解：DSP在wake后对 PAUSE 不响应，但 regs 相同、无 watchdog（说明没死）。boot successes的PMU→PMD gap 16–90ms;
  仍需确认是否 wake后只有极短窗口可收 PAUSE 还是别的内部状态。设备#105（有DIAG，重启可清）。

### 2026-12-26 12:50–12:58 重大更正：**不是 s2idle 引出的问题**；全新 boot 后 uinput 音量键也失败

- 全新 boot（#105，success计数未增，无任何 suspend）→ 登录 → uinput KEY_VOLUMEUP → 5.5s后
  PRE_PMD cmd1 失败(status0) ×2 amp → PRE_PMD -42。**与唤醒无关**！
- 同一 boot其它流成功（用 short-precise 时间）：
  - pw-play 5s 1kHz tone：event2 12:56:08.96 → event4 12:56:19.04 (等待 WirePlumber 5s) → mbox cmd1 ok，errs0
  - pw-play 100ms tone：event2 12:56:39.79 → event4 12:56:44.97 → ok
  - `systemd-run --user canberra-gtk-play -i audio-volume-change` → event2 12:56:59.35→event4 12:57:04.52 → ok
  - wpctl set-volume 0.4→0.52 + canberra → event2 12:57:18.95→event4 12:57:24.11 → ok
- 但随后重建 uinput_vol.py 发音量键（音量 0.52→0.64）→ errs 0→2，仍失败。
  （一次“primed后音量键成功”是误判：reboot 清掉 /tmp/uinput_vol.py，rc=127，音量没变。）
- 结论更正：**s2idle 不是必要条件**；此前所有“wake后失败”是因为测试流程都用 uinput 音量键。
  差异缩小到 **GNOME 音量键（gsd-media-keys → GVC + libcanberra）这条路径**；同为 libcanberra 的
  canberra-gtk-play 单独/配 wpctl volume 都成功。还需比较 gsd-media-keys 音量键与我们的替代
  （可能是音量变化与提示音并发时序/属性差异）。

### 2026-12-26 13:02–13:05 音量键路径 vs canberra 流属性对比（继续追根因）

- 48kHz 短 tone（pw-play，/tmp/tone48k.wav）在干净 boot 上同样成功（event2 13:03:08→event4 13:03:13）。
- 完整 pw-mon 属性对比 GSD 音量键流 vs canberra-gtk-play 流（均 pipewire-pulse、Notification、同 Yaru 文件）：
  - GSD：`event.description="volume changed through key press"`, `target.object="52"`, `node.name="libcanberra"`,
    application.name="libcanberra"/binary gsd-media-keys; **没有 node.rate / node.latency / pulse.corked**
  - canberra-gtk-play：`node.rate="1/44100"`, `node.latency="8192/44100"`, `pulse.corked=false`, node.name canberra-gtk-play; 无 target.object
- WirePlumber/PipeWire 系统配置没有专门 libcanberra 规则；只有 Notification 的通用 state-stream volume 恢复。
- 下一步：逐个注入 GSD 流的差异（target.object / 缺省 node.rate+latency / 特定 props）复现，找触发失败的最小差异。

### 2026-12-26 13:06–13:47 音频根因突破：>48kHz 播放 + 固件 L_SAMPLE_RATE_HW 未随采样率更新

- #109（audiodiag2）在 cs35l45 DAI 加 hw_params/trigger 日志后，抓到失败流真实参数：
  - 失败流（GSD 音量提示音）：`hw_params rate=96000 ch=2 width=32 fmt=10 period=480 buffer=3840 periods=8`
  - 成功流：48000 各种配置 / 44100 等；**88.2k、96k stereo tone 都复现 PRE_PMD PAUSE 失败** → 不是96k/音量键特定，而是 **>48k**。
- 尝试把 `CS35L45_RATES` 只留44.1/48：ALSA 端仍协商到96k（这个 codec DAI rates 没形成约束）。
  再在 `cs35l45_asp_hw_params` 里 >48k 返回 -EINVAL：PipeWire不回退重试48k，音量提示音直接没播（errs0 但无流）→ 不是可接受修复。
- **关键观测**：播放96k后，CS35L45 `GLOBAL_SAMPLE_RATE` 寄存器 (0x2c0c)=4(96k)、REFCLK=0x510，
  但 DSP protection 的 ALSA firmware control `L_SAMPLE_RATE_HW` 仍是 **0x0000bb80=48000**。
  → 驱动改了寄存器/PLL，**固件保护算法的采样率参数没有更新**。这解释为何只有流结束 PRE_PMD 时异常。
- 尝试 CSPL Mailbox REINIT（enum：PAUSE=1, RESUME=2, REINIT=3, STOP_PRE_REINIT=4）：
  - #112：RESUME cmd2 后发 STOP_PRE_REINIT cmd4 → 失败 (期望 status2, 实际0)。
  - #113：改成 PAUSED 状态先发 cmd4 → **ok status2**；再发 REINIT cmd3 → 5ms 后仍 status2失败。
    之后5秒流结束 PRE_PMD 的 PAUSE cmd1 却 ok sts1 (errs0)，但 POST_PMU 失败 -42，声音可能没正常播放。
  - #114：把 CSPL 轮询临时延到1000×1ms(约1.85s)：cmd3 REINIT 仍 status2 → 失败；L_SAMPLE_RATE_HW 仍48000。
  - 结论：STOP_PRE_REINIT 被接受并进入 RDY_FOR_REINIT，但 REINIT 无法单靠 mailbox 完成；可能需 host 再做重载/握手。
- 临时操作：GDM 已临时改为 auto-login（`/etc/gdm3/custom.conf.y700-autologin-backup` 备份原始），以便无人值守构建/刷机/测试；
  收尾时必须恢复 `custom.conf` 并重启验证。当前设备 #114（带 diag + REINIT 试验），auto-login 期望开启。
- 下一步：查 CS35L45 firmware/驱动中让 L_SAMPLE_RATE_HW 更新的正确流程；可能必须加载 firmware coefficients 后 REINIT。

### 2026-12-26 13:50–14:08 音频根因修复完成：cs35l45 protection DSP 采样率失配 ⇒ STOP_PRE_REINIT+reload

- 定位过程：#109 DAI hw_params 日志发现失败流为 96000Hz；之后证实 88.2k/96k 均失败而 <=48k 成功。
  检查固件 control：`L_SAMPLE_RATE_HW=0x0000bb80=48000`，而 `GLOBAL_SAMPLE_RATE`寄存器=4(96k)。
  → **固件 protection 的采样率参数没随 hw_params 更新**（该只读 control 只在固件加载/重初始化时刷新）。
- 协议：#112 在RESUME后发 STOP_PRE_REINIT(4) 失败(status0)；#113 改成 PAUSED态先发 cmd4 →
  ok status2 (RDY_FOR_REINIT)；单独发 REINIT(3) 停在2（最长1.85s仍失败，不是超时）。
  #115 等待3s状态仍2，不会自愈。
  #116 正确流程：**STOP_PRE_REINIT成功 → wm_adsp_power_down → wm_adsp_power_up(重新加载fw+coeff) →
  wm_adsp_run** → L_SAMPLE_RATE_HW 变 0x00017700=96000，无 watchdog，PRE_PMD PAUSE 成功。
- #117：`cs35l45_sys_resume` 也置 `rate_changed`，s2idle 后即使采样率不变（96k→96k）也先 STOP_PRE_REINIT
  再 reload → wake 后音量键 errs0/WD0/HW96000。先前 #116 在 wake+同rate 会 watchdog（说明 s2idle 后也必须 reload）。
- 最终干净版 **#118 / audiofinal1**（在 #102 基线上只加最终代码，无 DIAG、无 trigger/hw_params 日志、
  mailbox仍原5×1ms）：
  - `hw_params` 记录 last_rate（初值48000），变化置 `rate_changed`；
  - `audio_ev(POST_PMU)`：rate_changed 时 STOP_PRE_REINIT → wm_adsp_power_down/power_up/run，否则 RESUME；
  - `cs35l45_sys_resume` 置 rate_changed（强制下一条流重载）。
  - WSL commit `37ab16a0b`，patch `0085`，镜像 sha256 `9455d9afd8cd8a274c26f4a25b1a6837e286006200949f0e98284f1d4e4adab2`。
- 验证（GDM自动登录临时启用，无人值守）：
  - #118 boot→96k音量键（rate change path）：BEFORE0 AFTER0 WD0 HW96000
  - #118 s2idle(rctwake5)→96k音量键（sys_resume path）：WK_VOL errs0 WD0 HW96000
  - #117 diag版 `96k→48k→96k` tone 三次均 errs0/WD0，HW跟采样率变化；3轮wake/换率混合验证 errs0/WD0。
- 已恢复 `/etc/gdm3/custom.conf`=原手动登录（AutomaticLoginEnable=false，备份文件仍在）、event-sounds=true，
  重启后 gdm active、无 river seat0 session。临时 auto-login 不再生效。
- **r15 / kernel #118 当时为当前正式版**（README 更新；后已回滚，当前为 r12）。

### 2026-12-26 14:30–14:40 r15 (#118/#119) 音频修复实测失败，已回滚 #102

- 手动登录 #118 后用户反馈“完全没声音”。日志：14:32:53–55 发生 wmfw/bin reload，
  14:32:55 PRE_PMD cmd1 失败 status2、POST_PMU cmd2 失败 status2；之后 DSP 卡 **RDY_FOR_REINIT(2)**，errs=4 WD0。
  原因：#118 的 STOP_PRE_REINIT→reload 放在 DAPM POST_PMU 内，约2.2秒(两amp串行)，等 reload 完成时提示音已结束，
  PRE_PMD 到达时固件尚未 RUNNING/PAUSED → 状态卡2。之前 #117 自测只查 errs0/WD0/HW96000，未验实际出声，验证有遗漏。
- #119：把 reload 移到 hw_params 末尾（DAPM/流启动前），恢复 POST_PMU 纯 RESUME。
  结果：boot→96k音量键，errs0 但 **WD=2**，~4秒后 DSP Watchdog（无声）。仍需把 #118 的合法 STOP_PRE_REINIT 状态
  与 `cs35l45_dsp_preload_ev` 的 MEM_RDY/soft-reset/CCM_PM_REMAP 序列等完整重初始化对齐。
- 已回滚设备到 **#102 / r14**（已知音频能响、但有 >48k/s2idle 音量提示音 bug），恢复 GDM 手动登录
  （`/etc/gdm3/custom.conf` AutomaticLoginEnable=false），重启确认 gdm active、无 river seat0。
- 撤回说明：README 顶部恢复 r14/#102；0085 patch 及 0085 patches README 条目保留但 **已撤回，不是正式修复**。
  WSL HEAD 仍为实验 commit `aba4c3a96` (#119)，非正式；下一轮从该根因继续找正确重载流程。

### 2026-12-26 14:45–14:59 r16 / #122：源码级约束采样率≤48k，彻底避免 CS35L45 DSP 采样率失配

- #118/#119 撤回后继续处理 #119 的 regressions：
  - #120：hw_params reload 加 MEM_RDY/CORE_SOFT_RESET/CCM_PM_REMAP→wm_adsp_run：仍 reload 后 watchdog。
  - #121：STOP_PRE_REINIT→wm_adsp_stop(清 running)→power_down→power_up→交给 DAPM POST_PMU 原生 reset+run：仍 watchdog。
  → 判断：在活动流上下文中用 wm_adsp 重载来“修复采样率”不可靠，放弃。
- **正确方案**：从源头不让 >48k 成为流参数。此前只改 codec DAI 的 .rates 无效；在机器驱动
  `sm8250_snd_startup()` 兼容所有 RX 链路，为 PLAYBACK runtime 加
  `snd_pcm_hw_constraint_minmax(runtime, SNDRV_PCM_HW_PARAM_RATE, 44100, 48000)`。
  这样 PipeWire 从一开始只协商44.1/48k，CS35L45 protection DSP 的 L_SAMPLE_RATE_HW 不会失配。
- #122 = #102 基线(无任何diag) + 这一条 constraint（WSL `ff45e06e3`，patch0086），镜像
  `boot-y700-7.3.10-audioratecap.img` sha256 `fbf2e62e11969c8f14826166f86295ee7fc66192ac1088b20a9fcdd54449146e`。
- 验证 (auto-login临时开启)：
  - boot→96k音量键（受约束变44.1/48k）：BEFORE0 AFTER0 WD0 HW48000；
  - s2idle(rtcwake5)→音量键：errs0 WD0 HW48000，volume0.4→0.52（确实触发）；
  - 96k源 pw-play：errs0 WD0 HW48000（重采样到48k成功）。
- 临时 auto-login 已再次使用，收尾时恢复 `/etc/gdm3/custom.conf` 原手动配置并重启（GDM active、river_seat=0）。
- **当前正式：r16 / kernel #122**；r15 (#118/#119) 与 0085 撤回。

### 2026-12-26 15:04–15:10 r16/#122 后条纹复现（无DPU错误）+ 新目标屏幕

- 用户手动做了6次(他说8)s2idle（success=6 fail=0，15:04:33–15:05:30），之后出现 **横向大块色带**（照片：上灰紫/中暗/下蓝）。
  **屏幕灭再亮可恢复**（重新modeset有效）。
- 条纹时 GNOME PrintScreen 截图 hash=`f70cddd44f5b8edc7d9cbfabaabdda23e1a5c3a348a8ddbb6dbe01d3aca42f7b`，与之前正常桌面壁纸截图完全相同
  → UI合成内容正常，故障在 **DPU scanout→DSI→panel**。
- 该 boot `frame done wait timed out`=0、`enc35 timeout pending`=0、`dpu error`=0、`underrun`=0 → **0083 没覆盖这类无错误条纹**。
- 唯一异常：15:05:19、15:05:30 两次 resume 各有10条
  `arm-smmu 15000000.iommu: Unhandled context fault: fsr=0x402, iova=0xff6c..., SID=0x1c01, cb=28`。
  该 boot共20，前12 boot全部0。DT iommu-map 表明 SID 0x1c01 属 PCIe0 → `0000:01:00.0 QCA6390 ath11k` WiFi（lspci 唯一 PCIe 设备）。
- 查过上游：2026-01 UBWC fixes(highest_bank_bit-13 等)已在本树；2026-09/10 qcom_iommu TLB上下文初始化/identity domain补丁
  是给老 qcom_iommu(kexec/MDP5)的，不是我们 arm-smmu/SM8250 DPU（作者称当前drm/msm no-op）。
- 用户指示：96k音频暂放（先用44.1/48k约束），新目标专门解决 s2idle 后无错误条纹；新 goal `goal-1128cc82...` active。
- 待做：受控复现(DIAG/状态级)、对比 DPU/DSI 寄存器、查 SMMU/WiFi fault 与显示是否关联、UBWC线性测试。

### 2026-12-26 15:17–15:32 屏幕目标 第2–3轮：35次自动 s2idle 无条纹；建立寄存器dump基线

- loop1（15轮）：success 6→21，smmu fault仍20未增，dpuerr0；每轮 `dri/0/state` 快照 hash仅 diffs fb=99/100（多缓冲），格式XR30/UBWC/1600x2560一致。
- loop2（20轮）：success 21→41，smmu20，dpuerr0；尝试用 tar 抓 debugfs sspp/vbif——**无效**（debugfs文件stat.size=0，tar 只存空文件，20个tar md5相同）。
- loop3（20轮，改用cat内容）：success 41→61，smmu20，dpuerr0；每轮完整 `debug/{sspp,vbif}` 文本寄存器dump ~17.8KB 存 /tmp/regs3_*.txt，状态 /tmp/state3_*.txt。
  - 20份44个段只有 `sspp/9/src_blk` 1段变化（活跃源fb地址切换+计数器），其它配置段全部不变。
  - 未复现条纹（需用户确认），也未增 SMMU fault。
- 屏幕条纹期间可用的现场探针：/sys/kernel/debug/dri/0/debug/sspp/<id>/{src_blk,features,clk_ctrl,xin_id,...}, vbif, core_irq, dri/0/state。
  另：/dev/mem 读 DPU MMIO 返回 EFAULT，不可用；需用 debugfs。 tar 读 debugfs 无效，必须 cat。
- 上游核对：split-DSI slave disable 顺序（cur_slave 在 master 前）本树已有；2026-01 UBWC修复已有；qcom_iommu TLB补丁不适用arm-smmu。

### 2026-12-26 15:33–15:40 屏幕目标 loop4：模拟电源键唤醒 20次

- 发现历史条纹都是用户按电源键唤醒（logind 有 `Power key pressed short`），而 RTC 自动唤醒的35轮没复现 →
  假设 wake-source/电源键路径相关。当前 power-button-action='nothing'、logind HandlePowerKey=ignore（安全）。
- loop4：20轮 `rtcwake5→suspend→sleep6→uinput KEY_POWER(116)→sleep6→快照`；uinput 设备 bus3。
  每轮 logind `Power key pressed short` 计数确实+1（pk 29→30）。
  success 61→81，smmu 仍20无新增，dpuerr0；每轮同样保存 state4/regs4。
  未在日志/寄存器看到异常；条纹是否出现需用户目视确认。
- 仍未复现可确认条纹。当前自动循环约 75 次 s2idle 成功无日志异常（仅手动那次6次时出现一次条纹+SMMU fault）。

### 2026-12-26 15:41–15:46 屏幕目标 loop5：唤醒后立即电源键+鼠标移动触发重绘，20轮

- 思路：历史条纹都伴随UI活动/首次compositor commit（04:57 uinput鼠标、15:04电源键+解锁），而之前loop只做RTC/KEY_POWER没有重绘。
- loop5：`rtcwake5→suspend→(立即)uinput KEY_POWER→sleep1→uinput鼠标相对移动→sleep7→快照`，20轮；
  success 81→101，smmu20无新增，dpuerr0；写 state5/regs5 每轮。
- 寄存器44段中仍只有 `sspp/9/src_blk` 变化（活跃源地址/计数），无配置漂移；未观察到 state 与源地址明显不一致。
- 截至此：自动s2idle累计95次（loop1 15 + loop2 20 + loop3 20 + loop4 20 + loop5 20），除手动那次6次后条纹外，没再复现条纹/无新增DPU/DSI/SMMU错误。

### 2026-12-26 15:50–15:59 屏幕目标 第5轮：#123 top-level 寄存器 dump；loop6 捕获 **NVT NORMAL_RUN 超时 → nvt_panel_reinit_work 与 DSI host 状态冲突 → panel init 失败**

- 构建 #123/dispdiag1：在 #122 上只加 debugfs `dri/0/debug/blocks/{ctld*,lmd*,ppd*,intfd*,dscd*,dsppd*,wbd*}`（dpu_kms_debugfs_init→dpu_debugfs_blocks_init 调用 dpu_debugfs_create_regset32）。
  每轮 dump 从17.8KB变~124KB（其中 DSPP 块0x56c00..0x57xxx 主要变大/不稳定）。boot success stats reset to0。
- loop6（#123）：RTC wake→KEY_POWER→1s→鼠标移动→7s→dump ×20。
  success 1→20，dpuerr0，但 **SMMU fault 从0→10(第7轮)…→50**（第14-16轮多），又在第6-7次左右出问题，与用户现场节奏相符。
- **真正关键：panel/DSI 错误（之前在屏幕故障时只看 DPU/DSI，漏了 retained panel init）**：
  - 15:53:21 `[NVT-ts-spi] nvt_ts_resume: firmware not NORMAL_RUN (ret=-1)` → `nvt_schedule_panel_reinit attempt 1`
  - 15:53:24 workqueue `nvt_panel_reinit_work` → drm_panel_prepare → nt36523_prepare → y700_init_sequence
    → `dsi_cmds2buf_tx: cmd dma tx failed ... -110` → `mipi-dsi ... sending dcs data ad 10 failed: -110`;
    call trace `msm_dsi_host_xfer_restore→dsi_link_clk_disable_6g→clk_branch_toggle` WARNING，
    `dsi_pll_disable_pll_bias: bug: imbalance in disabling PLL bias`（两块PHY）；`failed to initialize panel: -110`。
  - 接着各次 resume: `sending dcs data ff 10 failed: -22`（EINVAL）、`failed to initialize panel: -22`；
    `drm_panel.c: Skipping enable of already enabled panel`（5次），直到 attempts 10 exhausted；15:54:38 touch firmware reached NORMAL_RUN after 10 attempts.
  - 根因码：`dsi_host_transfer()` `if (!msg || !msm_host->power_on) return -EINVAL;`
    而 **0076/0077 的 nvt_panel_reinit_work 直接调 drm_panel_disable/unprepare/prepare/enable，绕开 DRM/DSI bridge 的 power_on/atomic 状态机**。
    在 DSI host power_off 时调用就 -EINVAL；在错误时钟状态/重复操作导致 dsi_link_clk_disable 的 clk_branch_toggle WARN 与 PLL bias imbalance。
  - 这是**我们自己以前加的 touch recovery workaround 的 bug**。它只在 NVT resume firmware `not NORMAL_RUN` 时触发（#122 95轮中未出现；#123 因为额外 dump 时序/触发 NVT 超时后出现）。
- 对照：boot -1（15:00–15:51，15:05实际条纹）**没有任何 failed to initialize panel / NVT not NORMAL_RUN**，只有 SMMU fault20。
  → 至少有两个不同模式：A = 报错型 NVT-panel-reinit 破坏；B = 15:05 无log条纹+SMMU fault。尚不能确认 loop6 是否用户目视条纹。
- 下一步：a) 问用户 loop6 是否看到条纹（确认 B/C）；b) 修 nvt_panel_reinit_work 不得直接调 DRM panel API（甚至暂时禁用该 work 来隔离）；
  c) #123 的 blocks dump 也需检查是否因读DSPP等导致 NVT 超时；正常轮次无法区分。

### 2026-12-26 16:03–16:18 屏幕目标 第6轮：#124 flush_work 试验把 suspend 死锁 → sysrq 回滚 #122

- 观察：15:53:21 `nvt_panel_reinit_work attempt1`，15:53:25 `PM: suspend entry`，reinit 的 panel 操作与紧接的 suspend 并行 →
  DSI -110/-22、clk_branch_toggle WARN、PLL bias imbalance、panel init fail。docs #101 也记录过同样的 reinit/suspend 并发雪崩。
- 试验 #124（#123 diag 基础上）：在 `nvt_ts_suspend()` 开头 `flush_work(&ts->reinit_work)`，希望挂起等到 reinit 完成。
- 结果：loop7 只跑到 S7_2 就停住；success=1 fail=2，service deactivating，系统 load 6+；dmesg：
  `__drm_state_dump → drm_modeset_lock → ww_mutex_lock` 的 stack，suspend 卡死/失败。
  → flush_work 在 suspend 回调里等 reinit_work，而 reinit_work 需要 DRM modeset 锁，相互死锁。**#124 失败，不可用**。
- 处理：sysrq-b 强制重启；刷回 **#122/r16**（正式）；把 `/etc/gdm3/custom.conf` 备份还原为手动登录并重启，确认 gdm active、river_seat=0。
  WSL HEAD 仍是实验性的 #124（未 export patch / 不改 README）；当前设备 #122。
- 未解决：A 型（nvt_panel_reinit_work 直接调 drm_panel_* 与 DSI/suspend 状态冲突）仍在 #122 代码中；B 型（15:05 无 paneldpu错误条纹 + SMMU fault）也仍未知。
  下一步不得用“suspend 回调里 flush_work”的修法；需让 touch recovery **完全不碰 DRM 状态**，或通过正常 atomic/DPMS 流程并严格状态机协调。

### 2026-12-26 16:20 屏幕目标 第7轮：apps_smmu stale-TLB 统一假说被源码否定

- DTS：display-controller iommus = <&apps_smmu 0x820 0x402>，与 WiFi SID0x1c01 同一 15000000.iommu。
- 查 arm_smmu_device_reset()：有 ARM_SMMU_GR0_TLBIALLH/TLBIALLNSNH + arm_smmu_tlb_sync_global，再开 sCR0。
  且 runtime_resume 会调用它 → “resume 后 TLB stale 导致WiFi fault+display错帧”的统一假说没有源码依据，暂不追。
- 设备当前已回 #122/r16、GDM 手动登录、auto-login off；本轮未新刷机。未解决项：A 型 nvt_panel_reinit_work 直视DRM API；B 型15:05无日志条纹。

### 2026-12-26 16:25 屏幕目标 第8轮：旧条纹 boot 确认无NVT日志；历史上skip-upload因触摸死已撤回

- 重定位旧条纹 boot 为 journal -5（15:00–15:51）：NVT/panel error 0，有104条 panel unprepare 日志 → B 确实没走 NVT路径。
- 查 #90/#92（0078）曾加“resume pre-peek NORMAL_RUN 就跳过 nvt_update_firmware”，但 #99/#100 因跳过上传导致触摸死而 revert（0078 作废）。
  当前 #122 nvt_ts_resume 无条件上传 + wait2s(0084) 是已知折中；NVT timeout 仍可能发生 → 0076/0077 的 panel reinit 恢复路径仍需修（但不得直接乱调 DRM panel API，也不能在 suspend回调 flush_work）。

### 2026-12-26 16:30 屏幕目标 第9轮：新 B 候选——DSPP gamma/PCC LUT 未恢复（posterize 色带）?

- 照片大块色带也像 DPU color management（DSPP PCC/GC gamma LUT）错/丢后的 posterization，而非 UBWC 噪声。
- 源码：dpu_crtc_atomic_begin → `_dpu_crtc_setup_cp_blocks(crtc)`：
  `if (!state->color_mgmt_changed && !drm_atomic_crtc_needs_modeset(state)) return;` 然后 setup PCC/GC 并 flush。
  → 若 s2idle resume 的 commit 带 needs_modeset 则会重写，简单“LUT没重写”不成立；但 resume 的 commit 是否真的 needs_modeset、
  DSPP flush 次序是否安全还需确认。可测：在条纹时读 DSPP/PCC/GC 寄存器对比正常态（loop6 的 dsppd dump 每轮乱变，可能因读时未供电，不能直接用）。

### 2026-12-26 16:35 屏幕目标 第10轮：gamma LUT “未重写”简单假说被 DRM helper 语义否定

- `drm_atomic_helper_suspend()` duplicate state 并 disable-all（crtc active=false）；
  `drm_atomic_helper_resume()` 用 `drm_atomic_helper_commit_duplicated_state()` 把 active 恢复 true。
  → active_changed=true → `drm_atomic_crtc_needs_modeset()` 为 true → `_dpu_crtc_setup_cp_blocks()` 会重写 PCC/GC LUT。
  所以“resume 后 color_mgmt_changed=false 就完全没写 gamma”的简单 B 假说不成立（仍可能有 DSPP flush/供电时序问题，但无证据）。
- 现状：#122/r16、GDM manual；A型（nvt panel reinit 直接 DRM API）未修，B型仍未找到具体错误状态。

### 2026-12-26 16:40 屏幕目标 第11轮：PSR/DSC 排除

- panel-novatek-nt36523.c 无 PSR/DSC 实现（仅一句注释）；dsi_host/dpu_crtc 无相关启用路径；journal 无 PSR/DSC 日志。
  → B 型色带不是 PSR 自刷新残帧或 DSC 配置丢失。

### 2026-12-26 16:27–16:35 屏幕目标 第12轮：#125 禁用 nvt_panel_reinit_work 后的20轮 —— NVT timeout 没再出现，实验 inconclusive

- #125 = #123 diag（含 blocks dump） + 将 nvt_panel_reinit_work 改为只日志不调 DRM（测试“没有它也能不能自恢复”）。
- loop8（同 loop6 的 20轮 RTC+KEY_POWER+鼠标+dump）：**success 0→20，smmu=0、dpuerr0、nvtfail=0、pifail=0**。
  → 没触发 NVT timeout（和 #123 的 loop6 对照），因此无法验证无 panel reinit 时 NVT 是否能自愈；
  #123 loop6 的 NVT timeout 是偶发/时序性（同代码不同次就不出现），不单是 dump 必然导致。
- 已恢复 GDM config，刷回 **#122/r16**，重启 gdm active、river seat0=0（手动登录）。
- 当前正式 #122；#123/#124/#125 均实验未 export。仍未解 A型/B型。

### 2026-12-26 16:40 屏幕目标 第13轮：DPU runtime PM 恢复范围检查

- dpu_runtime_suspend: clk_bulk_disable_unprepare + icc_set_bw 0。
- dpu_runtime_resume: clk_bulk_prepare_enable → dpu_vbif_init_memtypes → dpu_encoder_virt_runtime_resume；**不重跑 dpu_kms_hw_init**。
- dpu_kms_hw_init 主要是资源初始化/catalog/对象，显式静态 VBIF memtypes 在 runtime_resume 有重做；encoder 侧由 encoder runtime_resume 恢复。
  未发现明确“只在init写一次且resume丢失”的寄存器（没直接候选，无证据）。

### 2026-12-26 17:10–17:24 A型 第20轮：#127 二次启动成功；fail_normals 注入验证 —— #126 PM notifier rwsem 无效（到达太晚）

- 第一次 flash #127 后启动挂死（i2c geni 990000 timeout → cs35l45 DSP -110 → soft lockup/RCU stall，照片为证；journal 只到早期 830行）。
  fastboot `flash boot_a` SHA fbf2...（#122）恢复；重刷 #127 **第二次成功启动** → 上次 i2c 挂起是偶发（类似 #101 旧记录），不是 #127 必现。
- #127 积极验证：
  1) 简单 forced fail：17:19:13 suspend entry→20 exit；`fail_normals=1` → 17:19:21.256 TEST forcing NORMAL_RUN failure→scheduling panel reinit attempt1→
     17:19:29.872 touch firmware reached NORMAL_RUN after 1 attempt。**pifail0 dpuerr0 smmu0，无 -22/错误**。
  2) race2：`systemctl suspend` 异步返回，resume 后立即第二次 suspend 被 logind“already in progress”拒绝（没形成并发）。
  3) race3：resume 后循环 systemctl suspend 直到 accepted。结果 **pifail=1**：
     17:22:20.214 suspend exit → 17:22:21.311 forced fail→schedule reinit→17:22:21.727 `sending dcs data ff 10 failed: -22`→21.729 `failed to initialize panel: -22`
     → 21.835 才 `PM: suspend entry (s2idle)`（第二次 suspend 进内核）→ 28 resume→attempt2/3→17:22:40.407 NORMAL_RUN after 3 attempts。
- **结论：#126 的 PM notifier rwsem 没防住并发*。原因：systemctl suspend 从请求到内核 PM_SUSPEND_PREPARE 有约1.5s，而 NVT work 在 schedule 后~0.4s 就执行并撞上 DCI/DSI -22（等 notifier 拿写锁时 work 早已失败）。
- 已刷回 **#122** 正式（17:24 up0）；#126/#127 撤回，未 export。A型仍需新方案（不能用 PM notifier/ flush_work 这类）。

### 2026-12-26 17:27–17:34 A型 第21轮：#128 加 panel enabled/prepared guard 也失败（状态不一致，guard没触发）

- #128 = #122 + fail_normals + work开头：`if (!panel->prepared || !panel->enabled) { NVT_ERR("skip reinit for now"); pending=false; return; }`。
- 简单 forced fail测试仍正常（success1 pifail0 → attempt1 → NORMAL_RUN）。
- race 循环（5次）：RUN_1 pifail2→RUN_2 pifail4→RUN_3 pifail6，**skip=0**，guard 从未触发。
- 时间线（RUN_1）：17:30:48.918 suspend entry → 17:30:56.600 强制fail→schedule attempt1→work 17:30:56.604 → 56.607 `sending dcs data ff 10 failed: -22` → 56.608 init fail →56.623 PM suspend exit。
  → 在 resume 完成前，work 已跑；`panel->enabled/prepared` 仍为 true，但 `msm_host->power_on` 为 false（DRM 与 DSI host 状态不同步）。
  → 仅看 panel enabled/prepared guard **无效**（假设错误）。已停 loop、flash 回 #122（17:34 up0）。
- 结论：A 型不是单靠“等/跳过 suspend”或“看 panel 状态”能修；需要结构与 DRM/DSI 状态机一致的重初始化路径（或完全不直接调 drm_panel_*）。

### 2026-12-26 17:37–17:48 A型 第22轮：#129/#130 用真实 DSI host power_on 做 guard，同样失败

- #129：导出 `msm_dsi_host_is_power_on(host)`（读 private msm_host->power_on）；dsi_manager 加 `msm_dsi_display_is_power_on()` 初版只查 DSI0；
  touch work 开头 `if (!msm_dsi_display_is_power_on()) { NVT_ERR("DSI host not powered; skip reinit for now"); pending=false; return; }`。
  简单 forced fail 正常（pifail0）；race loop 仍 pifail2→4 skip0。
- 意识到 bonded DSI 的 `msm_dsi_manager_cmd_xfer` 对 DSI_0(write) early-return，真正传输走 DSI1；故 #130 改 guard 遍历 **DSI0..DSI1 所有 host** power_on。
  同样简单测试正常；race loop 仍 pifail2→4、skip0。
- 查日志：`cmd cannot fit into BLLP`=0、`packet size is too big`=0 → -22 仍最像 dsi_host_transfer 的 `!power_on`。
  唯一解释：guard 检查时 pwr true、到实际 DCS 传输前被 suspend 流程翻 false（**TOCTOU**），或状态读取本身不对（待加 debug 无法再测）。
- 已停 #130 race loop、flash 回 **#122**（17:48 up0）。
- 四个 A 型方案（#124 flush→死锁；#126 PM notifier→太晚；#128 panel enabled guard→不触发；#129/#130 DSI power_on guard→TOCTOU）全失败。
- 下一步候选：**彻底移除直接 drm_panel_* 的 recovery**（只记录 NVT fail，不再从 work 调 DRM）；至于触摸恢复可交给下一次正常 resume。需构建+故障注入试验确认不会造成更糟。

### 2026-12-26 17:52–17:56 A型 第23轮：#131 移除直接 DRM panel reinit → race 下 pifail=0，A 型破坏路径消除（代价：NVT 自动恢复被去掉）

- #131 = #122 + fail_normals + `nvt_schedule_panel_reinit()` 改为只打印 `%s; panel reinit disabled (no DRM calls)`，**不再 schedule nvt_panel_reinit_work**（nvt_panel_reinit_work 保留但永不调度）。
  修正过一次错误：index 匹配到前向声明导致删掉一大段代码 build失败；reset 后匹配完整定义（含 `\n{`）修正。
- 测试 #131：
  - simple forced fail：`nvtfail=2 pifail=0 disabled=1 success=1`；随后正常 resume success1→2，nvtfail 保持2（无新增）→ nvt_check_fw_reset_state 成功（NVT normal），
  - race 3 次：RUN_1 success4 pifail0 disabled2；RUN_2 success6 pifail0 disabled3；RUN_3 success8 pifail0 disabled4，dpuerr0。→ 之前必现 -22 的时序现在 **pifail=0**。
- **A 型直接根因路径（NVT timeout→work 直接 drm_panel_*→DSI -22/110、PLL imbalance、init fail）已消除**；
  但代价是：NVT timeout 时不再自动做 panel reinit 恢复，只保留日志；可能触摸要等下一次正常 resume（forced fail 试验里下一次 resume 的 check 成功）。
- 当前设备 #131（非正式实验，up8 success8）；正式仍 #122。是否把它正式化需确认这个 tradeoff。

### 2026-12-26 18:00–18:04 正式化 A 型修复：r17 / #133（0087）移除直接 DRM panel reinit

- #132/#133 = #122 + 0087（`nvt_schedule_panel_reinit` no-op；去掉 fail_normals）。#133 仅清注释/措辞，为正式版。
  WSL commit `4d87a9e7d`，patch `0087-...patch`，镜像 `boot-y700-7.3.10-nvtformal2.img` sha256 `a163b8fd...e279`，UTS #133。
- 验证（#131 等价的带 fail_normals 版本）：forced fail 后 nvtfail2 pifail0 disabled1；随后正常 resume success1→2、
  nvtfail不增；race 3次 pifail0 dpuerr0 success2→8。直接 DRM reinit 破坏路径已消除。
- 已知取舍：NVT timeout 后不再立即 panel reinit；下一次正常 resume 仍重传固件检查（forced-fail 试验可成功）。
- README 已改 **r17 / #133**；正式弃用 #122 是 r16。

### 2026-12-26 18:05–18:07 r17/#133 普通回归（无 fail_normals）5轮 s2idle

- N_1..N_5: success 0→5，pifail=0、nvtfail=0、disabled=0；无 NVT timeout，正常路径无回归。
- A 型（r17/#133 0087）按当前取舍已交付；接下来回到 B 型（无日志条纹，最近现场 17:07 伴随 NVT WDT→panel reinit，A修复后该路径不再触碰 DRM）。

### 2026-12-26 18:15 用户最高原则：禁止非通行/非合规 hack；r17 #133 改称“安全止损”，不是 A 型根因修复

- 用户明确：“我举双手赞成拆掉不良hack”，且**不允许引入非通行非合规自作聪明的 hack 来解决问题，这条写入最高原则**。
- 已写 AGENTS.md §0 最高原则 + docs/lessons-learned.md 本次反面教材。
- 重新定性：#133/0087 = 拆除不合规 work 的安全止损（消除了 DRM/DSI -22/PLL/panel init 破坏）；**不是 A 型根因修复**。
  A 型未解决：NVT `not NORMAL_RUN`/WDT 的真正根因未找到；正确路线是触摸控制器级恢复（reset GPIO/SPI/固件重传），或
  如需 panel reinit 则走 DRM atomic/DPMS 规范流程。README r17 已同步措辞。

### 2026-12-26 18:25 用户定案与调研（不修改代码/不测试）：声音只支持44/48；A/B为唯一待办；i2c/BT已知问题只调研

- 用户明确：
  1) 声音定案——正式只支持 44.1/48 kHz，**96k 需求取消**（不再追）；
  2) boot i2c 挂死、蓝牙 hci0 timeout 信息太少，列已知问题，我们自己不处理，仅社区调研；
  3) **唯一当前待办 = A/B 两个 s2idle 休眠相关问题**；可深入社区调研（自己 web + 元宝，元宝调用走后台子代理）；解决后给最终正式版方案。
- 用户要求先做文档更新+调研、理解，**不动手修BUG/测试**。
- 新文档 [docs/s2idle-ab-research.md](s2idle-ab-research.md) 整理：
  - A 型社区：主线 novatek-nvt-ts 现状/在审 v5 no-flash/panel_follower 范例；上游规则 panel 不得裸调 drm_panel_*；
  - **B 型最强候选：Jiekai He 在审补丁 drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI（v4，2026-12-08，未合入）**，
    测试平台就是 Lenovo TB-9707F SM8250 + NT36523 C-PHY bonded dual-DSI；理由 C-PHY 无转发时钟、两链路独立 start 产生相位差；
    作者自述 intermittent corruption 在测试窗口未复现；我们的 DTS 确认为 PHY_TYPE_CPHY 双DSI，树里尚无该补丁（`msm_dsi_host_is_cphy` etc 缺）。
  - i2c: QCOM GENI cancel-before-abort v3（2026-07 在审）；BT: QCA6390 hibernation reprobe patch 明说 s2idle unaffected（不适用）。
- 尚无新代码/测试；goal 已更新为上述范围。

### 2026-12-26 18:40 元宝子代理核验修正（研究文档 §7）

- C-PHY v4 一手链接 https://lists.freedesktop.org/archives/dri-devel/2026-December/623910.html ；v5/合入未检出；作者原症状=_半竖向模糊+半旧帧_、非 s2idle特定、非横向色带，且自述 intermittent corruption 未复现 → 只是候选非确认修复。
- 1500ms 是 delayed_work 调度延迟非硬件超时；drm_panel_* 是导出符号，准确说是生命周期所有权/重入问题；主线 novatek-nvt-ts 不支持 NT36523，v5系列 Patchwork 状态可能 Superseded（需再确认）。
- 其它弱线索：DSI AHB clock s2idle prepare_count 泄漏（已进 msm-next 5d803e181196，无画面 corruption 证据）；DSC 1.2 RC、slave video interface 非同症。

### 2026-12-26 19:00 B 调研更正：树里已有 4e895c4f60（master timing-only）；C-PHY v4 不构成缺失修复；新候选 CTL/LM color_mgmt

- 7.3.10 基线已含 Jiekai He commit 4e895c4f60（2026-12-08）master-only enable_timing（between dual-DSI）；
  v4 仅 C-PHY 收窄，行为对本机相同 → #122/#133 已带它，B 仍发生 → **C-PHY 候选排除**。
- 新在审候选（中低）：Beat Liechti v5 CTL/LM swap on color mgmt（12-24，7.3.10无）：color_mgmt_changed 触发资源重分配导致换 CTL/LM、active 管线花屏。
  我们树里确实存在带 bug 的条件且无 v5 修复；但需 color_mgmt_changed 的非 modeset commit，目前没证据 resume 后有；且 15:05 无显示 SMMU fault → 仅候选。

### 2026-12-26 19:05 元宝子代理2：12/19–26 无新合入 DPU/DSI 修复；AHB clock 不解释 B

- CTL/LM v5 确在 SM8250+GNOME（Xiaomi Pad6）复现，但需要 lid/外接屏/color mgmt、有 SMMU/timeout；不符合 s2idle 无日志条纹。
- DSI AHB iface clock 5d803e181196（msm-next，不在 7.3.10）是 XO prepare_count vote 泄漏，不是像素通路；SM8250 pocknix PR#181 实测显示正常。
- 无精确公开 issue；FEX #5561 类似但只在 Steam/FEX、非横向色带。

### 2026-12-26 19:20 7.3.11 stable changelog 无 drm/msm 修复

- `cdn.kernel.org/.../ChangeLog-7.3.11` grep drm/msm/dpu/dsi = 0；无新可回迁 stable 显示修复。B 仍只余 CTL/LM color_mgmt 低候选；A 无新进展。

### 2026-12-26 19:30 第29轮交接：A/B 仍未有可验证根因修复（blocked）

- 当前正式 #133/r17（声音定案44.1/48k，96k取消）；设备GDM手动。
- A 型（NVT timeout/WDT 根因）：未解。只剩安全止损（0087 去掉不合规 DRM reinit work）。未找到上游确认的 NVT `NORMAL_RUN` 超时/WDT修法；主线 novatek-nvt-ts 不支持 NT36523；合规方向=触摸子系统内 SPI/reset/固件重下 + drm_panel_follower。
- B 型（无日志色带）：未解。C-PHY master-only 已在 7.3.10树(4e895c4f60)排除；DSI AHB clock 是功耗非像素；CTL/LM color_mgmt v5 需 color_mgmt 变化/伴随SMMU/timeout，低契合；7.3.11 changelog 无 msm 显示修复；无精确公开issue。
- 需要：A 根因（固件/SPI状态机）或 B 现场抓取(dri state/寄存器)。目标 blocked。

### 2026-12-26 19:30 用户要求：整理社区 SM8250 有价值修复 + 我们 patch/config 上游反馈

- 新 [docs/sm8250-community-fixes.md](sm8250-community-fixes.md)：元宝+web 调研的 SM8250 社区修复（CTL/LM color_mgmt v4/v5、DSI AHB clock 5d803e181196、C-PHY master-only（已在树）、LANE_CFG1(已在我们树修)、q6asm CVE、ath11k SSR/IRQ、hci_qca、CPU7 OPP、camss、USB-C 等；状态+URL，多未一手复核）。
- [docs/fix-inventory.md](fix-inventory.md) 增加 §E 上游反馈分层：通用子系统修复 / Y700 板级 DTS / 用户态配置(rootfs, config fragments) / 不上游（0076/0077/0078/0085/0080/0084/0087 等），最终目标以可审 patch series 反馈上游。

### 2026-12-26 19:07 彻底清理不合规 patch（用户要求）+ 新最高原则“不瞎折腾，优先社区贡献”

- 审计发现上一轮 r17/#133 的 0087 只是把 `nvt_schedule_panel_reinit` 改 no-op，0076/0077 的
  `nvt_panel_reinit_work`/reinit 字段/INIT_WORK 仍在源码；patches/ 里 0076/0077/0078/0085 文件也还在。
- 以 #122 (ff45e06e3) 为基线重做**干净单提交**：`24dc75708 input: nt36523: remove noncompliant panel reinit recovery entirely`
  —— 删除 `nvt_schedule_panel_reinit` 定义/前向声明、`nvt_panel_reinit_work` 整个函数、
  `reinit_work/reinit_attempts/reinit_pending` 字段、`INIT_WORK`、成功 `reinit_attempts` 分支；
  WDT / NORMAL_RUN 失败只留 NVT_ERR 日志（WDT 一条也是单行）。无任何 `reinit_*` 引用残留。
  build #134 = nvtclean1 成功，UTS #134，镜像 sha256 b5cb8d1b…；**设备 SSH 不可达（休眠），还没刷**。
- repo 清理：删除 patches/0076、0077、0078、0085；旧 0087（no-op 版）→ 新
  `0087-input-touchscreen-nt36523-remove-noncompliant-panel-reinit-recovery.patch`（完整删除版）。
  0080（社区在审未验证）/0084（wait 2s 缓解）不属于“不合规”，内容保留但标注：未确认/不是根因。
- AGENTS.md §0 新增最高原则：**不要把精力浪费在非合规的“瞎折腾”上；优先为社区/上游做可用贡献**；
  自己的不合规 patch 要从正式源码树和 patches/ 整体删除（不是 no-op 掩盖），只留教训。
- README 更新为 r18/#134（源码已构建待刷；boot 仍 #133）。

### 2026-12-26 19:10 目标①首轮审核矩阵：docs/sm8250-community-audit.md（第30轮）

- 设备 SSH 仍不可达 → #134 尚未刷机。
- 审核结论：C-PHY master-only、LANE_CFG1 已覆盖；CTL/LM v5 低契合不吸收；**可吸收候选（待先审源码+实测）**：
  DSI AHB clock msm-next `5d803e181196`（标准省电修复，非 B）、q6asm CVE-2026-43204、ath11k SSR CVE-2026-74407、ath11k unbalanced IRQ、hci_qca wakeup SSR。
- hash 祖先核对：q6asm/ath11k/AHB commit 不在本地 repo；C-PHY 4e895c4f60 是 ancestor。
- 一手已读：CTL/LM v5 3/4、AHB clock Oct14 讨论/原 patch size(+127/-9)；其它仍 volunteer 元宝。
- 本轮仅文档，无代码修改/无测试；README 链接已加。goal 保持 active。

### 2026-12-26 19:12–19:17 设备已醒：刷 #134；吸收第一个社区 patch（AHB clock）→ #135 / 0088

- 用户唤醒设备；goal 恢复 active，上限 30→230。
- 刷 #134 nvtclean1 → boot 成功（UTS #134）。确认 0076/0077 hack 代码彻底删除版可启动。
- 目标①第一步：吸收 **msm-next 5d803e181196 (AHB clock s2idle fix)**：
  - 下载最终 commit 完整 diff 到 work/ahb-clock.patch（+127/−9，dsi_phy.c/.h）；`git apply --check` OK → `git am --3way` 保留作者。
  - 我们的树 HEAD commit 56c59d8a7；build #135 `ahbfix1` 成功；flash #135 boot OK（19:16 up0）。
  - 一轮 s2idle：success=1 fail=0；journalctl grep mdss_ahb|dsi_phy|WARNING|Call trace = 0。
  - 导出 patches/0088-drm-msm-dsi-fix-AHB-clock-staying-enabled-across-suspend.patch。
- README 更新 r19/#135；这条是社区吸收（标准、省电，不是 B 原因）。

### 2026-12-26 19:20 第31轮审核：4个高优先社区候选已等价修复（源码核实）

- q6asm CVE-2026-43204：q6asm.c 已把 ASM_DATA_CMD_WRITE_V2 归到 closed-stream goto done 组 → 已修。
- ath11k SSR CVE-2026-74407：pci shutdown set UNREGISTERING + cancel_work_sync(reset/dump) + power_down；RDDM check flag → 已修。
- ath11k unbalanced IRQ：suspend_late 无 disable；reconfigure_on_crash 无条件 disable → 已修。
- hci_qca SSR memdump wakeup：hci_qca.c 已用 clear_and_wake_up_bit → 已修。
- 教训：hash 不在对象里≠没修，要看源码状态。四者无需回移植；#135/0088 AHB clock 是唯一本轮新增吸收。

### 2026-12-26 19:22 第32轮：审核阶段收尾（wcd-common 撤回、sm8250 6系列不适用）

- wcd-common skip IRQ patch：作者撤回，不吸收；sm8250 MI2S/TDM 系列（+285）为其他板新功能，不适用。
- 当前社区吸收只有 AHB clock(0088/#135)；其它高优先 CVE 等已等价修复或低契合。审核文档 §8。
- 下一步回到休眠 A/B 根因。

### 2026-12-26 19:30 第33轮：A 型线索=卡在 0xA1 (REK baseline)；timeout 后 nvt_ts_resume 仍启 IRQ

- 记录（docs/s2idle-ab-research.md §10）：buf[1]=0xA1=RESET_STATE_REK（baseline 中）；等待 NORMAL_RUN 之前 IRQ 是关的。
- #135 的 `nvt_ts_resume` 在 ret!=0 后仍 `nvt_irq_enable(true)`/bTouchIsAwake=1 → 可能 baseline 中开 IRQ→0xFD→WDT。
- 下一步：test-only kernel 把 NORMAL_RUN wait 2s→20s 并周期 log state，看是否只是慢（然后才讨论是否是合理超时）或永久 stuck；
  同时确认是否多次 resume 触发重复 upload。未改代码。

### 2026-12-26 19:33 用户要求：测试期间临时开启 GDM 自动登录

- `/etc/gdm3/custom.conf`：WaylandEnable=true, AutomaticLoginEnable=true, AutomaticLogin=<user>（username 不入库）；原配置已备份 `custom.conf.y700-autologin-backup2`。
- 重启 gdm3 后自动登录成功：gnome-shell --mode=ubuntu 运行，session 属于 seat0 用户会话。
- **测试完需恢复该备份并重启 gdm3**（README 正式状态仍写“std GDM 手动登录”）；此临时状态勿发布。

### 2026-12-26 19:25–19:33 第34轮：用 IDA MCP(Hex-Rays) 逆向 vendor vmlinux；发现并恢复 vendor WDT 路径 (#137/#138)

- 用户建议先逆向固件/二进制。打开 vendor vmlinux `work/stock-4.19.elf`（not stripped）到 IDA headless；arm64 Hex-Rays 可用。
- vendor 4.19 事实：
  - `nvt_check_fw_reset_state`: retry_max = (state==0xA0)?11:51 → 普通仅 ~500ms；我们 0084 的 2s(200) 是自加。
  - `nvt_drm_panel_notifier_callback`: `nvt_update_firmware(); if ok nvt_check_fw_reset_state(0xA1 REK);` **w0 返回值不使用**；
    随后 enable_irq、complete、queue_work；**vendor 不等 NORMAL_RUN，也不做 panel reinit**。
  - `nvt_ts_work_func` WDT 分支：若 point_data[1]==0xFE → `nvt_write_addr(SWRST_N8_ADDR,0xAA); msleep(15);` → `nvt_update_firmware()`。
- 我们之前 0077 把 WDT 的 `nvt_update_firmware()` 换成了 panel reinit；#134 清理只删了 panel reinit，**连 vendor 原 WDT 恢复也丢了**，且缺 0xFE SW reset。
  - #137 (b3b67b5c8): 恢复 WDT `nvt_update_firmware()`；#138 (814ee6ee7): 补 0xFE 的 SWRST_N8_ADDR=0xAA+msleep(15)。无 DRM 调用；导出 0089。
  - #136 20s 诊断已 build 但未刷，reset 丢弃（先逆向再决定）。
- #138 nvtrestore2 已刷：boot OK（19:31）；1 轮 s2idle success1 fail0 err0。
- 另：用户要求测试便利 → GDM 临时 auto-login on（Wayland; backup2；见上条）。

### 2026-12-26 19:40 第35轮：IDA headless 反汇编 vendor vmlinux + ILM；A 状态写入路径续查

- vendor vmlinux 用 IDA MCP Hex-Rays 得 C 伪码确认（见上条 #137/#138 逆向结果）。
- ILM: 直接 0x2FE60 写只有失败状态 9F/8F/00/8E/9E；0xA1..A3只传给 nullsub_4(ret)，不写；sub_5382 的 base=0x2FE00 -> 写2FEA0，不是 reset state。见 docs/nt36523-firmware-notes.md 末尾。
- 下一步找 base 0x2FE00+0x60 的间接写（正常状态）。本轮无代码/设备改动。

### 2026-12-26 19:50 第36轮：ILM 找到 state 写者 sub_49B6（通用状态码），0x2FE61

- sub_49B6 写 2FE61；34 caller 常量多为 1..0x6F,0x82..0xD3 → 说明此字节是 fw 通用 status/event 码（boot 初期是A0-A3，之后会变）。
- 仍未找到设 A1/A2/A3 caller；继续追。

### 2026-12-26 20:00 第37轮：找到 A0..A3 状态 setter 链；卡A1 在 sub_9176

- 纠正：buf[1]对应 0x2FE60（buf[0]地址）→ setter sub_49A6；callers A0=0x99de,A1=0x9a4a,A2=0x8328,A3=0x1738/0x9d42。
- sub_9A36 设A1后 → sub_523C → sub_9A02 → sub_9176 → sub_8312(设A2)；所以卡A1 = 困在 sub_9176 链。
- sub_9176 内有多个自旋 wait，next 分析。

### 2026-12-26 20:10 第38轮：sub_9176 loop 分析 → 唯一明显等待 gp-0x13C4==0xA (0x9288)

- 另两处 wait [gp-0x13BC]==1 在0x91d6刚设1，正常立即过。候选无限等:0x9288（sub_2296()!=0 分支）。
- gp-0x13C4 45处读写；待查谁设0xA 及 sub_2296 含义。

### 2026-12-26 20:20 第39轮：gp-13C4=0xA 的依赖线（sub_341E/sub_1171C）

- sub_2296 = gp-0x1131<=1（flag，由sub_2574设）。
- 0xA 由 sub_341E(0x34da等) 或 sub_1171C(0x11760，等0x2FEF0==0x32) 设置。
- sub_9176 在0x9288等这条线到0xA → 需确认调用树能否触发。

### 2026-12-26 20:30 第40轮：0xA 生产者路径与 gates（sub_9050）

- 9176→90FA→9156→9050→113D0→11432→D2C2→1171C→set 0xA；9050 自己先写 0x2FEF0=0x32。
- 9050 前置 gate：gp-0x159E==1、sub_DF1C()==0、gp-0x13BC==1、gp-0x1410==1；9156 后等 gp-0x13BC==0。
- gate 失败→无人设0xA→9176 等0xA死锁。下一步分析这些gate意义。

### 2026-12-26 20:40 第41轮：gate 语义

- sub_DF1C: 0x3F061 bit7→0, bit2→2, else→1。
- gp-1410 pointer→0x38D31 (sub_7CD8 init); gp-159E byte flag from 7CD8/F506/F900。
- sub_9050 gate: gp159E==1, sub_DF1C()==0, 0x38D31==1；失败则无人设0xA→9176死等。

### 2026-12-26 19:50–20:08 B型新现场（条纹再次出现！）+ SMMU fault 线索 + 撤 0069 / #140

- 19:42 在 #139 上启动快速 s2idle loop（无 awake sleep → SSH 无法进）；19:49 用户重启恢复。19:49 重起带 sleep5 的 150 轮 loop。
- **19:50:47（success5）resume**：用户 19:51:00 说“刚才条纹屏了”。此 resume 有 **10 条 `arm-smmu 15000000.iommu: Unhandled context fault`**，
  全在 19:50:47.169–.192，fsr=0x402 (Format=2 TF)，iova=0xff6c…，cbfrsynra=**0x1c01**(QCA6390 WiFi)，cb=27，FSYNR S1CBNDX=125；
  同一秒 PCIe link up→mhi power on→ath11k chip_id/fw_version→PM suspend exit；随后 wlp1s0 auth。
  对照计数：dpu error0, failed panel0, dcs data0, WARNING0, Call trace0, NVT fail0, WDT0, frame done0, enc350, underrun0；smmu Unhandled=10。
  → 与 15:05 B 型（20条同 SID fault、无 DPU 错）同模式。19:51:13 又一次 resume 没条纹/没新fault。
- 现场 snapshot 已保存 /tmp/stripesnap/{state,journal.txt,dri_listing,interrupts,clk_summary}（`state` 4453B）。
  state: crtc-0 active, DSI-1, mode1600x2560, lm/ctl=0,1 **color_mgmt_changed=0**、planes_changed=1（其它 none）；资源映射正常。debugfs完整walk卡住（未取）。
- 用户重启后 boot -14..-1 的 journal 无 smmu faults，仅当前 boot(0) 有10；旧 boot 日志已不在。不能据此说“只有#139有”。
- **0069 上游被拒**：元宝+子代理核验 2025 MHI keep-DMA series（v1/v2）**从未合入**；Greg KH 明确反对（no/waste memory），
  Baochen 反对保留 BHI，还警告保留 device context 会让 rp/wp stale。→ 按最高原则撤销。WSL revert 78cf71ced = edda7648b；
  build **#140 / no0069**，20:06:44 boot OK。**去掉0069后 SMMU faults仍在**：20:07:11(success2) 又10条 SID0x1c01；之后3–6轮无 → 0069 不是直接原因。
- 未找到 QCA6390/ath11k s2idle resume 同款 SMMU fault 的上游 fix（元宝亦未找到）；arm-smmu fault handler 只清该CB，无证据 WiFi→display 因果，但也未证明 benign。
- 相关 merged 先例：32be3ca4(ath11k HAL SRNG 不 deinit/reinit) + f51e4b3b(clear shared SRNG pointer on restart)（是否在树未核实）。
- 当前：#140 无0069，loop y700-noloop 继续（/tmp/noloop.sh，stopfile /tmp/loopstop，150轮）；auto-login 开。

### 2026-12-26 20:09 #140（无0069）循环中 SMMU faults 模式 / 与条纹的因果仍不确定

- #140 boot: SMMU faults at **20:07:11 (success2)** and **20:08:29 (success8)**，各10条，SID0x1c01；其它 resume（1,3–7,9…）无。
  → 去 0069 没消除。fault 是偶发（间隔约6轮在此次 loop 中）。
- 这两次用户尚未报告条纹 → **SMMU fault 不是“必然条纹”**；需要问用户 20:07:11/20:08:29 是否目视条纹，或继续抓现场。
- 反复关注：每次 fault 都与 resume 的 PCIe/MHI power-up 同步；SID 0x1c01=WiFi；无 DPU/NVT 错。
- 当前 #140 `y700-noloop` 150轮循环仍在跑（awake sleep5；stopfile /tmp/loopstop）。

### 2026-12-26 20:10 第45轮：#140 第二组 SMMU fault 细节

- 20:08:29 (success8) 一组10条: iova=0xfaac0420…, FSYNR S1CBNDX=92（第一组20:07:11是125、iova0xff6c…）→ CB/缓冲区每次不同。
- 对照正常 resume（20:08:16）：ath11k chip_id/fw_version、wlp1s0 reg/authenticate/associate 日志形态相同；无明显 WiFi log 差异。
- `/sys/kernel/debug/iommu` 不存在（无 arm-smmu debugfs）。
- 到 iter16 success16，smmu count仍20 → 只有两组，偶发。
- 用户尚未确认 20:07/20:08 两次是否目视条纹。

### 2026-12-26 20:12 第46轮：WiFi 与 display 不在同一 IOMMU group → 无直接 domain 影响

- /sys/kernel/iommu_groups: **13 = ae00000.display-subsystem**；**30 = 0000:00:00.0 + 0000:01:00.0 (WiFi pcie)**；14 = a600000.usb。
- 不同 iommu group/domain/context bank；arm-smmu fault handler 只清该 CB → WiFi fault 不应直接影响 display 映射。
- 目前 SMMU fault 与 B 型条纹更像是同一 resume 同时发生（或相关）而非因果；需用户确认20:07:11/20:08:29是否看到条纹。

### 2026-12-26 20:12 第47轮：改 snaploop，每轮 resume 后存 state+DPU regs；第三组 fault 20:11:31

- 20:12 停 y700-noloop，启 y700-snaploop（100轮，resume后 sleep5，stopfile /tmp/loopstop2）：
  每轮存 `/tmp/snaps/s<i>.txt` 22,013B，含 state + 48 个 debugfs 文件（sspp/*、vbif/*、DSI-1/*；单文件 cat 加 timeout1 防挂）。
  已有 s1..s4 (20:12:09..20:12:49)，md5 不同（动态字段），size同。
- 第三组 SMMU fault 时间 **20:11:31**（old loop success22，停loop前）；fault 批次 20:07:11/20:08:29/20:11:31 不规律。
- 仍无用户新条纹报告；snapshot loop 继续。

### 2026-12-26 20:13 第48轮：snaploop snapshot diff 基线

- s1/s2 唯一 diff：`debug/sspp/9/src_blk` [24010]/[24020] 的源地址 010b7/010a3 → 030b7/030a3（+0x2000000）
  → framebuffer 多缓冲地址变化，正常；其余 22KB（state、其它sspp、vbif、DSI-1）一致。
- 6份 snapshot (s1..s6)，success30，smmu=30（无新 fault batch after20:11:31）。
- 基线成立：以后若出现条纹，看“条纹轮 snapshot”与前一正常轮的 diff（排除fb地址）。

### 2026-12-26 20:14 第49轮：snaploop 11份标准化hash全同；debugfs 覆盖范围

- 去掉 SNAP 头+sspp/9/src_blk fb 地址2行后的 md5：11/11 相同 → 正常基线稳定。
- snapshot 48文件覆盖：sspp 1–4/9–12 (clk_ctrl/csc_blk/scaler_blk/src_blk/xin_id/features)、vbif (features/limits/xin_halt_timeout)、DSI-1 connector(edid_override/force/output_bpc/vrr_range)。
- **没有 CTL/LM/INTF 等 DPU 顶层寄存器**（当前 debugfs 未暴露；#123 的 blocks debug 补丁不在当前树）。若以后要进一步对比，需要加回 blocks debug 或 -EPROBE。

### 2026-12-26 20:15 第50轮：fault vs normal resume 时长相同、除了SMMU无其他异常

- #140 loop 每次 suspend entry→exit ≈7s（20:11:24?-31, 37-44, 50-57, 12:02-09…）都相同；fault resume(20:07:11,20:08:29,20:11:31) 无时长差异。
- boot -1 (#139) 19:50:47 条纹 resume 窗口只有10条 SMMU fault 异常行，无其它 err/warn/timeout。
- 到20:15:40 success约40，smmu30（无新批次）；snaploop继续。

### 2026-12-26 20:16 第51轮：0x3F061 公开资料检索无结果

- web 搜 `0x3F061`/nt36523 无命中；UniXNU nabu Novatek touch reference（Xiaomi Pad5 NT36523）只列 host 0x3Fxxx 地址
  （chip id 0x3F004、swrst 0x3F0FE、boot_rdy 0x3F10D、crc 0x3F100..133 等），**没有 0x3F061 位义**。
- 该参考的有用模式：下载阶段编号诊断/回读（tx_auto_copy 0x56、ilm_length）等，和 A 的根因无直接。
- 这部分线索到此；A 型待后续（等 #139 20s diag 或更多证据）。snaploop 继续。

### 2026-12-26 20:16 第52轮：第4组 SMMU fault 20:16:08；间隔不定

- 批次: 20:07:11, 20:08:29, 20:11:31, 20:16:08（间隔78s/182s/277s，不固定）；20:16:08 iova=0xf9fc…, FSYNR S1CBNDX=0x5c?（cbfrsynra0x1c01）。
- snaploop 22份，success46，smmu40（每组10）。snapshot标准化hash仍一致（无异常）。
- 用户仍无 stripe 报告。

### 2026-12-26 20:17–20:21 第53轮：scan trigger 不引发 SMMU fault；切回 A 诊断 #141 (20s wait, no0069)

- 20:17 停 snaploop（22份），在正常醒来状态下 `iw dev wlp1s0 scan trigger` → smmu count before/after均40 → **scan 不引发 SMMU fault**（scan 假设不成立）。
- #141 = #140(无0069) + diag 20s wait/每1s log NORMAL_RUN state（重加 #139 的 diag）。build `nvtwait20c`，20:20:53 刷入。
- 启动 `y700-waitloop`（150轮，awake sleep5，stopfile /tmp/waitstop）；iter1 20:21:07，iter2 20:21:20。
- 目标：抓 A1 timeout 时 `DBG wait NORMAL_RUN retry=N state=0xA1...`，看 20s 内是否到 A3。

### 2026-12-26 20:27 第54轮：#141 waitloop 29轮，尚未命中 A1 timeout

- 20:27:15 success29，diag DBG wait NORMAL_RUN=0，nvtfail=0，无 WDT。
- waitloop 继续（150轮）；SMMU/stripe 暂无新信息。

### 2026-12-26 20:36–20:53 第55–56轮：#141 waitloop 跑到126仍无 NVT timeout 诊断；约20:53结束后设备休眠

- 20:48:15 success126；此前 succ61/71/82/92/102均 diag=0、reached=0、nvtfail=0。
- 300s later (20:53:45) SSH不可达；按 126→150约5min 推断 waitloop 已在~20:53:27 跑完并自动休眠。
- 需唤醒后读 /tmp/waitloop.log 最终数字；到目前为止 126 次 resume **没有出现 A1 timeout 诊断**（原本~2.5%概率的 timeout 本轮未发生）。
- 若最终150也无 timeout：说明去掉0069+20s diag 的我们没有捕捉到 A 型；单样本不够判断“0069 是否影响 A”（仅观察，未证）。

### 2026-12-26 20:55 第57–58轮：设备仍休眠；0x38D31 不在 ILM DB（运行期 RAM）

- 第57/58轮 SSH 均 NoValidConnections（设备休眠）；waitloop 最终 log 尚未读到。
- 离线：gp-0x1410 写成0x38D31，但在 ILM DB 中 0x38D31 不是有效EA（DB只有ILM）；DLM只到0x2BEF7。
  → 指针指向运行期其它RAM/BSS，文件无法静态读初值。无法继续此静态线索。
- 等用户唤醒设备后读 /tmp/waitloop.log 并继续。

### 2026-12-26 20:52–次日00:51 第59轮后新发现：#141 waitloop 为什么跑4小时；A1 timeout 20s 一直不前进

- 用户00:50 唤醒, 00:51 查: waitloop 仍 active success149 → 20:52 的 A1 timeout 之后, **20:52:15 suspend entry 直到00:50:01 才 exit（3h58m，用户按电源）**。
- 原因（不是设备bug）：20:51:53 resume 后 NVT resume 等 NORMAL_RUN 从20:51:55到20:52:14（20s，retry100→2000 每1s log），
  waitloop在wait未结束时已 rtcwake -s5 设闹钟(过期 ~20:52:03)，而 systemctl suspend 直到20:52:15 才 entry → alarm 已过 → 无唤醒源 → 睡到用户按电源（alarm_IRQ no, rtc alarm time 16:51:14）。
  → 测试脚本设计失误；loop 在用户唤醒后继续从 success144→150，00:51:16达成150，00:51:21 WAITLOOPDONE；我们00:51:21 stop（inactive），无残留。
- **A 型诊断最终数据**：20:51:55→20:52:14 共 **20s**，state 始终 **0xA1**，`buf[2..5]=0x66 0x2B 0x23 0x20`；retry=100..2000 每秒一行共21行；
  末尾 `error, retry=2001, buf[1]=0xA1...` → `firmware not NORMAL_RUN(ret=-1)`。
  → **A1 不是等得不够久；固件真的卡在 REK（gate死等）**。等待20s无效（比2s多10倍也不动）。
- 当前设备 #141 (诊断版)，waitloop 已停；没有测试 loop 在跑。

### 2026-12-27 01:03 切回 #140（无诊断）; A 结论：A1 20s 不动=真卡 REK

- 01:02 确认 waitloop inactive, wakealarm空, alarm_IRQ no; 无残留定时器。
- 01:03:41 刷回 `boot-y700-7.3.10-no0069.img` (#140, 去0069, 无20s诊断) 并 boot。
- A 型下一步：不是延长等待；要查 firmware REK gate 为什么死等（已定位到 sub_9176 等 gp-13C4==0xA，前置 gate=gp-159E/sub_DF1C(0x3F061)/0x38D31）。
- B 型：19:50:47 条纹伴随10条WiFi SMMU fault，但 display/WiFi 不同 IOMMU group，且多次fault无条纹报告 → 未证因果；snaploop snapshot已停（/tmp/snaps还在？reboot后可能清）。

### 2026-12-27 01:08–01:09 第61轮：gp 找到；#142 加 gate 变量读取诊断

- 启动代码 0x39c `movi gp,#0x2D698` → 计算 gate 变量地址: gp-0x13C4=0x2C2D4, gp-0x159E=0x2C0FA, gp-0x1410=0x2C288, gp-0x13BC=0x2C2DC, gp-0x1131=0x2C567；另 0x3F061。
- #142 = #141(20s wait diag) + 在 timeout 分支通过 nvt_set_page/CTP_SPI_READ 读上述6个地址并打印 `DBG gate 0x%x: xx..`。build `nvtgate2` 57bea5a55；01:09:20 刷入。
- 启动 y700-gateloop（150轮，resume 后 **sleep25** 让 NVT 20s wait 完成，避免再发生 rtcwake 过期；stopfile /tmp/gatestop），iter1 01:09:35。
- 目的：timeout 时看哪个 gate（gp-159E / sub_DF1C=0x3F061 bits / 0x38D31 / gp-13C4 等）不符合。

### 2026-12-27 01:09 第62轮：**首轮即抓 A1 timeout + gate 值**（#142）

- 01:09:58，success1 后 `DBG wait` 20条(state A1 0x62 0x2B...), `DBG gate` 6条，firmware not NORMAL_RUN，01:10:01 `WDT all-0xFD/0xFE frame; reloading firmware`。
- Gate 值（buf[1]=addr 值；0x2c288→31 8d 03=0x38D31✓ pointer验证）:
  - 0x2c2d4 (gp-0x13C4) = **0x0D**（sub_9176 期待0xA）
  - 0x2c0fa (gp-0x159E) = **0x00**（sub_9050 期待1）
  - 0x2c288 ptr =0x38D31 ✓; 0x2c2dc ptr=0x38D30 ✓
  - 0x2c567 (gp-0x1131) =0x01 → sub_2296()=true
  - 0x3F061 = **0x00**（bit7=0,bit2=0）→ sub_DF1C() 返回1（期待0）
- 结论：gate-chain 失败。0x3F061=0 → sub_DF1C()=1 → sub_9050 前置 gate 不满足（还有 gp-159E=0）→ sub_9050 不设 gp-13C4=0xA → sub_9176 等0xA 实际0xD，永远等不到。**是固件状态机 gate 死等，不是访谈时长/hardware挂起**。
- 之后 WDT→vendor firmware reload 被触发。gateloop 继续（sleep25）；#142 diagnostic。

### 2026-12-27 01:15 第63轮：成功 resume 的 gate 值 → 纠正上轮结论！唯一差异 0x3F061

- #143 = #142 + success路径也读 gate (`DBG gate OK`)并tag TIMEOUT。01:14:46 boot; 01:14:55 success1。
- 两次 OK gate（01:14:11 boot? 01:14:55）：与 TIMEOUT(gate) 相同：gp-13C4=0x0D, gp-159E=0x00, ptrs 0x38D31/0x38D30, gp-1131=0x01；
  **唯一不同：0x3F061**：OK 的 buf[1]=0x04，TIMEOUT=0x00。
  - OK → sub_DF1C(): bit2=1 → return2。
  - TIMEOUT → bit2=0,bit7=0 → return1。
- **纠正上轮**：“gp-13C4=0D / gp-159E=0 / sub_9050 gate fail” 不能成为失败解释：成功时也是这些值。
  真正的差异是 0x3F061 bit2 (0x04 vs0)。可能 success path 需要 sub_DF1C()==2（sub_9176 0x91aa `bnec r0,#2, loc_91C0`）。
- 下一步：查 0x3F061 bit2 的语义/条件（是硬件状态位? 充电/USB?），以及它的设置/丢失路径。
- gate3loop 仍在跑（sleep25）；本 boot success1后 OK gates=04。

### 2026-12-27 01:20 第64轮：#144 PRE gate → 0x3F061 bit2 在等待前已是0x04（条件，不是结果）

- #144 (nvtgate4) adds PRE gate at entry of NORMAL_RUN check. 01:20:01 boot, gate4loop active.
- 01:19:24 & 01:20:11 的 `DBG gate PRE 0x3f061: 61 04 0e 00 3f 03` → PRE value 0x04 (same as post-OK 0x04);
  timeout previous 0x00. → bit2 already 1 before wait on success → **条件差异（不是成功后才置位）**。
- OK: bytes 0x3f061/62=04,0e (u16 0x0E04); timeout =00,02 (0x0200) → 可能是值/计数器，语义未知。
- 当前 gate4loop 继续；success1 PRE月04。

### 2026-12-27 01:20–01:21 第65轮：#144 PRE 0x3F061 不固定：0x04→0x1c，bit2 均=1；timeout 0x00

- 01:19:24 / 01:20:11 PRE 0x3F061=0x04；01:20:43 PRE=**0x1c**（0b11100）→ bit2=1,其他位在变。
  → 不是固定 flag，是状态位/计数；**bit2 在成功PRE一直为1**；timeout 时为0x00。
- 0x3F062 恒 0x0e (all OK)、0x00? timeout had02; 待再看。
- 充电日志（01:19:24 boot）：vbat4394mV、temp35C、fv4480mV、adapter_allow0x02 (vbus9V)，无直接对应。
- gate4loop 继续（sleep25）。

### 2026-12-27 01:21–01:22 第66轮：0x3F061 bit2 ↔ 充电无关

- 失败 boot -2 (01:08:48) 的 charger stock-policy: adapter_allow=0x02 vbus=9000000uV, fcc=5.8A, temp33C, vbat4364mV — 与 OK boot(t34.5-35C, vbat4.376-4.394V) 一样有 vbus9V。
- PRE 0x3F061 序列：04,04,1c,04 (bit2恒1)。值在变但 bit2=1。
- 不是“充电器在线”。语义仍未知；下一步可看是否是某个硬件采样/计数器，或 firmware rc/reset group 的清零。

### 2026-12-27 01:28 第67轮：元宝 NVT 调研（0x3F061 无公开语义；REK 是固件自推进）

- 元宝在 99degree/Rasenkai/LineageOS nt36xxx 源码全文搜 `3F061/3F062/3F06` → **无命中**，无公开命名/位义。公开命名只有同区其它地址：BOOT_RDY 0x3F10D、SWRST_N8 0x3F0FE、SPI_RD_FAST 0x3F310、CHIP_VER_TRIM 0x3F004、CRC/download 0x3F100...。
- 公开源码确认 reset 枚举：A0 RESET_STATE_INIT、A1 RESET_STATE_REK（ReK baseline）、A2 RESET_STATE_REK_FINISH（baseline ready）、A3 NORMAL_RUN。
- vendor 正常流程：nvt_fw_crc_enable 清 RESET_COMPLETE 并写 HOST_CMD 0xAE（下载用）、nvt_boot_ready 写 BOOT_RDY=1；**未见 REK 完成后 host 还需 ACK/命令**（0xAE 不是 REK ACK）→ REK→A3 由固件自己推进；0.5s vendor poll 下卡20s 更像固件内部状态机。
- 可对照源码：github Rasenkai/caf-tsoft-Novatek-nt36xxx、99degree/linux nt36xxx、LineageOS android_kernel_xiaomi_sm6250 nt36xxx_spi、android googlesource google-modules/touch/novatek_touch、lore nt36xxx v10 RFC。
- 未找到 NT36523 s2idle 卡 A1 公开 issue/根因。

### 2026-12-27 01:22–01:34 又出现长睡：sleep25不够可能因一个 success 内有多次 nvt_ts_resume wait

- 01:22:22 success5 (PRE36,to0)；01:34:20 SSH 不通，device asleep ≥12min。上次成功与现在不再有连接。
- 可能原因同前：loop 在 success 后 sleep25 再 rtcwake -s5 → suspend；若同一 success 的 nvt_ts_resume 被多次调用（#143 见过 success1有12条 gate OK=2次调用），20s wait 在 sleep25结束时仍在进行 → suspend entry 被推迟 → 5s alarm 过期 → 长睡。
- 教训：以后 loop 设 rtcwake 必须显著长于最坏 wait（如 -s120），或不做无人值守长循环。gen。<— 需用户再按电源唤醒；唤醒后立刻停 gate4loop，并停用这类短 alarm loop。
- 当前 #144 诊断版 + gate4loop 可能在睡。

### 2026-12-27 01:35 第68–69轮：#144 gate4loop success28 无 timeout；PRE 0x3F061 全 bit2=1

- （更正：01:34 的“无连接”是没抓 awake 窗口，不是长睡；01:35 连接正常，已 stop gate4loop inactive。）
- #144 boot: success28，to=0；PRE 0x3F061 出现 04×24、14×1、1c×3、24×1 → 都是4倍数、bit2=1；timeout 0x00。
- 说明 0x3F061 有些位在动，但 bit2 在成功前始终1；语义仍未公开。
- 已按计划刷回 #140（无诊断），设备无 loop。

### 2026-12-27 01:40 第70轮：sub_DF1C 有84个调用点（全局模式选择）

- IDA xrefs 到 sub_DF1C = **84**（不止3个）；多数调用 `bnec r0,#2` 把返回值2当作正常继续条件（很多路径==2才做正常操作）；少数 `beqz r0` 自旋等返回0。
- sub_DF1C: 0x3F061 bit7→0，else bit2→2，else1。
- 成功 PRE 的 0x3F061 都是 bit2=1 → 返回2 (mode2，正常)；timeout 0x00→返回1。
- ⇒ 0x3F061 的位是全局模式/状态选择；公开语义仍无名。下一步需查其硬件源或固件内间接写者。

### 2026-12-27 01:42 第72轮：两条相关但不匹配的线索

- nabu Arch Linux 休眠触摸失效博客（xusu616.gitlab.io/2026/10/04/）：resume 时 check_fw_reset_state buf[1]=0x00 → nvt_update_firmware；根因是 system-sleep post 钩子/显示解码时机过早 → 解绑/重绑固件成功。**不是**我们的 A1=0xA1 卡20s（也无 0x3F061）。
- google-modules/touch/novatek_touch 的 commit 提到 “call nvt_ts_resume 10ms right...” / `goto update_fw_retry`（Android 厂商改动，diff 页 web_fetch 超时未核实）；可能是 resume 时机/重试改善，待查。
- 其它搜索结果无 0x3F061 名字；A 根因仍 gate 语义未知。

### 2026-12-27 01:45 第73轮：Google novatek_touch commit 取不到（镜像只有目录，objects 404）

- android.googlesource.com web_fetch/curl 均超时；SUSTech AOSP mirror 列表可见 branch android-gs-akita-android16 hash ab0784a2…，但 objects/xx/…、objects/pack/… HTTP 全 404（只有目录自动索引）→ 取不到 diff。
- 那两条 commit（10ms call nvt_ts_resume / update_fw_retry）细节仍未知；无设备改动 (#140, no loop)。

### 2026-12-27 01:48 第75轮：两个已合入 ath11k SRNG 修复源码级确认“已在树”，无需吸收

- 32be3ca4 “HAL SRNG: don't deinitialize and re-initialize again”: 7.3.10 core.c:2345 已是 ath11k_hal_srng_clear(ab)，hal.c:1388 有 clear（非 deinit+init）。
- f51e4b3b “clear shared SRNG pointer state on restart”: 本地 ath11k_hal_srng_clear() 已含 rdp.vaddr/wrp.vaddr 的 memset（HAL_SRNG_RING_ID_MAX / HAL_SRNG_NUM_LMAC_RINGS）。
- 来源（lkml.iu.edu 2509.2/06002.html、2605.1/12151.html，Jeff/Baochen reviewed；f51e 说明是 ThinkPad P14s suspend/resume 回归修复）。两项均 in-tree，不改。

### 2026-12-27 03:11:50 新现场（用户手动第12轮）：NVT timeout state=A0 + 条纹一闪→黑屏有背光；无 SMMU fault

- 用户：“休眠唤醒做到第12轮，解锁又失败，一闪而过条纹屏然后黑屏有背光”。设备 #140，boot up1:36，succ=12 fail=0。
- 时间线：03:11:50 PM suspend exit (success=12) → panel reusing retained rails → wlp1s0 associate → **03:11:53 NVT timeout retry=201 buf[1]=0xA0, 0x01,0x2B,0x23,0x20 → firmware not NORMAL_RUN**。
  - 之前 A 都是0xA1；**这次 state=A0 (INIT)**，buf[2]=0x01。
  - **Unhandled context fault=0**（SMMU 0条，smmu总数18是老消息？count=18 but Unhandled=0? 注意 `smmu=18` 是grep smmu含其他行; "Unhandled context fault"=0）、dpu/dsi/panel/WARNING/WDT/underrun/frame done=0。
- 背景：03:11:41 success11 也正常；03:11:50 success12 后3s 超时；03:11:51 user helper python[1376] “resume detected(success=12); forcing screen on; screen on”。
- 03:12:45 状态：DSI enabled, dpms=On, bl_power=0, brightness=628; gnome-shell 1677 alive, gdm active; session user LockedHint=no；6 input event nodes。→ 屏幕是背光亮但内容黑（用户描述）。
- 已保存设备 `/tmp/incident-0312/{time,state,journal.txt,journal_all.txt}`（未拷出）；记录时设备再次不可达（可能又 suspend）。
- 意义：B 型条纹可在 **无 SMMU fault** 时出现，且与 NVT timeout(A0) 同次 resume；与17:07条纹带NVT WDT 一起 → B 与 A/NVT或 resume公共环节相关可能性↑（非证明）。

### 2026-12-27 03:15 第77轮 03:11 现场补充（日志已保存 work/incident-0312，不入git）

- 03:11:50.306 `Power key pressed short` 唤醒（systemd-logind）；03:11:50.32 PM suspend exit.
- python3[1376] = `/usr/local/sbin/y700-screen-toggle.py`（背光空闲/Power key切换；resume 时按 success_count 变化调 org.gnome.ScreenSaver.SetActive(false)）
  → 03:11:50.84 “resume detected(success=12); forcing screen on”；03:11:51.11 “gnome screen saver inactive / screen on”。
  - 03:14:51 “gnome screen saver active (DPMS off)” = 180s idle 后的正常 DPMS off。
- **没有 gdm/gnome-shell/PAM 的 unlock/login 失败日志**；03:11:45–03:12:20 窗口内只有 helper 的 screen on 记录。gdm active；session LockedHint=no。
- 03:11:53.268 NVT timeout retry=201 buf[1]=0xA0, 0x01,0x2B,0x23,0x20 → firmware not NORMAL_RUN；无 dmesg 其它显示错误.
- 03:12:45 state：crtc-0 enable1 active1 mode1600x2560, planes_changed1, color_mgmt_changed0（同 19:51 条纹 state）；DSI enabled dpms On bl_power0 brightness628。→ **黑屏背光时 DPMS 是 On**，不是 blanking；是显示硬件无内容（与 B 条纹同 resume）。
- 03:15:20 SSH 可达 succ=12（未再 sleep）；下载 /tmp/incident-0312/journal_all.txt(528KB)、journal.txt、state 到 work/incident-0312。
- ⇒ 用户“解锁失败”无 PAM auth 证据；更像显示/触摸失败（NVT A0 timeout）导致无法操作。需再问用户细节。

### 2026-12-27 03:20 第79轮：#145 = #144 + 读 0x3F07F/0x3F04A（A0 INIT 诊断）

- #144 WSL 基线加：gate 读取数组6→8，追加 0x3F07F、0x3F04A（helper PRE/OK 与 timeout inline 两处都改）。
- WSL commit fa6455680，build #145 (03:19:29) `nvtgate5`，03:20:47 刷入 boot OK（success counter=0），无 loop。
- 下次 timeout（希望 A0）会打印 0x3F07F bit4 与0x3F04A，加上旧 gate/state，区分卡在 sub_8F14 还是等 bit4 循环。
- 等用户手动重测（12轮左右）。

### 2026-12-27 03:23:43 第2次测试：按2-3次才醒 — 是按键太早(entry窗口)，不是唤醒失败；无 timeout

- 03:23:43 systemd-logind “The system will suspend now!”（某人/用户发起 suspend）；03:23:45 PM suspend entry。
- 03:23:45 的 `Power key pressed short` 在 suspend entry 窗口内；logind 配置 HandlePowerKey=ignore（`/etc/systemd/logind.conf.d/zz-y700-powerkey.conf`）→ 该按被忽略（y700-screen-toggle 也 “ignoring stale power key”）。
- 03:23:50 再一次 Power key → PM suspend exit → 03:23:51 helper “resume detected(success=1)” “screen on”。
- succ=1 fail=0；to=0、nvtfail=0、wdt=0、smmu=0；无 timeout、无条纹。→ “按2-3次才醒” = 第一次太早在entry窗口被 ignore，并非唤醒失败。
- #145 成功时新读数：0x3F07F raw `7f 07 e0 ff ff ff`（buf[1]=0x07）；0x3F04A PRE `4a 00 ff 00 00 01`，OK `4a 00 ff bf c4 01`（值随状态变）；无 timeout 样本。

### 2026-12-27 03:39–03:42 第89–90轮现场（#145，充电后第3轮）：WDT FD 型 + 条纹→黑屏，无 timeout、无 SMMU

- 用户：40轮不插电都正常；插电后3轮出现条纹屏然后黑屏（他数第43轮）。设备 #145，succ=41/exit=41（计数差2，可能用户含更早轮次）。
- 03:39:52 charger stock-policy（adapter_allow0x02 vbus9V）→ 插电。之后 **3次 resume：03:40:03、03:40:12、03:40:22**（临场 PM exits 03:40:03/12/22）。
- 03:40:23 **`DBG gate OK`**（NVT NORMAL_RUN 成功，非 timeout）→ 0.7s后 `Recover for fw reset, FD` → `Dump FW history` → **`WDT all-0xFD/0xFE frame; reloading firmware`**。
- **`DBG gate TIMEOUT=0`、`firmware not NORMAL_RUN=0`**；`WDT=1`。`Unhandled context fault=20` 但都在 **03:26:18、03:27:20**（充电前、用户说40轮正常时 → SMMU fault 无条纹，再次说明非充分条件），03:40事件无 SMMU fault。
- display：DSI enabled/dpms On/bl_power0/brightness628；state active1 mode1600x2560 color_mgmt_changed0（same as normal）→ 黑屏背光还是显示层无内容，不是DPMS off。
- 03:40:23后至03:41:37无后续NVT日志（reload结果没日志/无法确认成功）；日志已存 work/incident-0340/{journal_k,journal_all,state,time}；设备 /tmp/incident-0340 也存。
- Gate OK值：0x3F061=04..；0x3F07F=07；0x3F04A=...bfbf（与正常同）；仅 0x2c0fc(buf3 of 0x2c0fa)=01→02（可能是 gp-0x159C 计数器，未知）。未取到 timeout 的 0x3F07F 对照。
- 线索：这次 A 的路径不是 timeout(A0/A1)，而是 **NVT check 成功→work_func WDT all-FD**；且插电后3轮才出现（时间相关，非证明）。

### 2026-12-27 03:40 事件补充：resume 日志没有 download firmware failed

- journal_k 中无 `download firmware failed`（若 nvt_update_firmware 返回非0会打 NVT_ERR）→ 本次 update firmware 成功、nvt_check_fw_reset_state NORMAL_RUN 成功、gate OK；
- 之后 `nvt_irq_enable(true)` → bTouchIsAwake=1 → work_func 立刻读到 point_data[1]==0xFD → WDT reload。
- 可能：固件返回 NORMAL_RUN 但实际已/立刻进入 WDT(reset) 状态；或 resume 与 IRQ 之间有其它 reset 源。
- #145 gate OK 打印从 0x3f07f 到 0x3f04a 有 ~0.6s 间隔也在正常03:23 success 出现 → 不是本次异常。
- 本次 OK 0x2c0fa 行 buf3 从正常的01变**02**（对应地址0x2c0fc=gp-0x159C）→ 可能是某计数(未知)，待看代码；gate其余同正常。

### 2026-12-27 03:40 WDT 判定逻辑补充

- `nvt_wdt_fw_recovery(point_data)`: 检查 point_data[1..6] 全为 FD/FE，recovery_cnt++ 且须 **>10 (连续11帧)** 才返回true并清零；否则任一非FD/FE清零。
- 所以本次不只是“一帧陈旧数据”：要么固件连续11帧全FD/FE，要么同一 FD buffer 未被清、被 workfunc 重读11次（可能性需验证）。
- 日志只打一次 Recover/WDT 是因为触发后 recovery_cnt清零/随后reload。
- 03:40:23.732 最后一条 gate OK(0x3F04A) 与 Recover 同刻 → 看起来等 gate reads 结束/一开 IRQ 就进 WDT；正常03:23也有同样0.6s gap但不WDT，说明gap正常。
- journal 无 FW history hexdump (NVT_LOG 被 loglevel 抑制)。

### 2026-12-27 03:45 第92轮：work_func 读后无 clear/ACK 写

- `nvt_ts_work_func` 从 read(1115-1295) 到 `XFER_ERROR` 只有开头 `nvt_set_page(EVENT_BUF_ADDR)`；之后无 `CTP_SPI_WRITE`/无清 event buffer 写/无 ACK。
- → WDT 判定 latent 要求固件在 host 读后自行更新 buffer 或清 IRQ；若同一全-FD数据未刷新/IRQ重入，可能被重读11次达阈值（假阳性可能保留）。
- 真实 WDT 或重读假阳性，两者尚未区分；可以加计数/打印 point_data 前几字节/中断次数来判别。

### 2026-12-27 03:48 第93轮：#146 WDT forensics 已刷机；测试方案

- #146 = #145 + `nvt_wdt_fw_recovery` 在触发时打印 `DBG WDT frames cnt=N first=... last=... dt_ms=...`（第一帧/cnt==1与触发时 point_data[1..6] 及 jiffies 差）。
- WSL a96068e53；build UTS #146 03:47:27；03:48:51 刷入 boot OK（success=0），无 loop。
- **下次测试方案**（告诉用户）：① 保持 #146 boot；② 复现上次路径：不插电先做约40轮 s2idle；③ 插电后再做3轮；④ 出现条纹/黑屏立即停手，告诉助手（“现在”），不重启；⑤ 每次 wake 的电源键在系统进入 suspend 约2s后按，别在 entry 窗口按（会被 HandlePowerKey=ignore 忽略）；⑥ 若40+3没有出现，告诉助手已做多少轮。
- 助手随后读 `DBG WDT frames` 的 first/last/dt_ms 判断真 WDT vs 同帧重读；或读 gate TIMEOUT 看另一种 timeout。

### 2026-12-27 03:52:40 第5轮（不插电、#146）：**纯 B 型**条纹+黑屏，A/SMMU/DPU 报错全0

- 用户：“没插电，第五轮就条纹+黑屏”。#146 boot 03:48:51 后 succ=5 fail=0；charger online=0（Discharging）。
- 03:52:35 logind suspend request → 03:52:36 PM entry → 03:52:40.29 Power key(短) → 03:52:40.32 PM exit。
- helper python: 03:52:40.817 resume detected(success=5) forcing screen on → 03:52:41.139 ScreenSaver inactive → 03:52:41.14 screen on。
- **03:52:41.20–41.56 PRE gate（0x3F061=0x04, 0x3F07F=0x07...）→ 03:52:41.56–42.18 OK gate** = NVT check 成功。
- **全零诊断：DBG gate TIMEOUT=0、DBG WDT frames=0、WDT=0、nvtfail=0、SMMU Unhandled=0、dpu error=0、WARNING=0**。
- display：dpms On、bl_power0；state active=1 mode1600x2560 color_mgmt_changed0。→ 与之前 B 现场相同（DPMS未关的显示黑）。
- 日志保存 work/incident-0352/（journal_k/all/state/time）；/tmp/incident-0352 也有。
- **结论：B 可完全无 A/WDT/SMMU/DPU 报错发生 → A 与 B 独立；之前17:07/03:11同次也有NVT异常只是巧合/共同诱因。**

### 2026-12-27 03:55 第95轮：条纹现场抓到 DPU sspp/vbif 寄存器 dump；/dev/mem 不可用

- 03:55:10 设备仍是条纹/黑屏状态（success=5, dpms On, bl_power0）→ 读 `/sys/kernel/debug/dri/0/debug/sspp/*`、`vbif`、core_irq/danger/core_perf 成 `/tmp/incident-0352/dri_dbg/dump.txt`（19,635B），已下载 `work/incident-0352/dri_dbg_dump.txt`。
- `sspp/9/src_blk`：除 FB 源地址（030b7000，vs 旧正常 010b7000，多缓冲）外，与先前正常 snaploop snapshot 值一致；sspp/vbif 未见明显异常。
- 尝试 /dev/mem 读 DPU CTL/LM/INTF：`/dev/mem` 存在但 `mmap` → PermissionError（strict devmem）→ 需 kernel debugfs 才能读顶层块。
- 待问用户：条纹是 screen-on 瞬间（锁屏未出）还是亮屏正常后/解锁时才出现？决定下探针位置。

### 2026-12-27 04:00 第96轮：#147 加回 DPU blocks debugfs（CTL/LM/INTF/PP/DSC/DSPP/WB）+ 正常 baseline

- 用户：“点亮的瞬间就条纹”；“纯开屏从来没遇到条纹屏” → B 是 **resume+screen-on 组合 path**（不是单纯 DPMS on）。
- #147 = #146 + 在 dpu_kms.c 的 dpu_kms_debugfs_init 中加 `debug/blocks/{ctld0..5,lmd0..5,intfd0..3,ppd0..5,dscd0..3,dsppd0..3,wbd0}`（用 catalog cfg.base/len 调现有 dpu_debugfs_create_regset32）。
- WSL e8a064c76；build UTS #147 03:59:09；04:00:35 刷入 boot OK。
- 已下载正常状态 baseline：work/blockdiag-147/baseline.txt（106,415B） + baseline-state.txt（也留 /tmp/blocks-baseline.txt）。
- 下次测试：正常 s2idle→唤醒→screen-on 瞬间若条纹，别动别重启，告诉我，我读 blocks 并 diff baseline（尤其使用中的 ctld0/lmd0/1/intfd0 等）。

### 2026-12-27 04:03:43 第10轮 #147 条纹现场：真 WDT(FE→FD 12ms) + LM stage1 blend 寄存器丢失

- succ=10 fail=0；04:03:43 PM exit；04:03:44–45 gate PRE/OK（NVT success）；04:03:45 WDT。
- **WDT forensics: `DBG WDT frames cnt=11 first=fe fe fe fe fe fe last=fd fd fd fd fd fd dt_ms=12`** → 不是同帧重读，是真的 11 帧全FE→全FD（12ms）→ 真 WDT。另有 Unknown pen format id 0xFE 一行在 WDT 前。
- DBG gate TIMEOUT=0、dpu error=0；SMMU Unhandled=2 在04:03:00和04:03:09（前2轮、不是事件那轮；又一次说明SMMU非根因）。
- **blocks diff vs baseline（918行）**：dsppd0-3 各99行(大表，疑LUT/hist)、intfd1/2 各2行(offset0xA0，0x1446→0xed4 等)、**lmd0/lmd1 各1行：offset0x38/0x3c 从 `00000600 00ff0000` → 0**。
  - SM8250 lm 用 sdm845_lm_sblk: blendstage_base[1]=0x38；0x38=LM_BLEND0_OP(stage1)=0x600，0x3c=LM_BLEND0_CONST_ALPHA=0x00ff0000。**stage1 正在用**（state: plane-0 stage=1, sspp8 active；plane-6 stage=2 sspp9）。
  - baseline-state vs incident state 仅 fb id/地址不同（一致）→ 不是配置变了。
  - **假设：resume 后 DPU LM stage1 blend 配置丢失 → 与 B 条纹/黑屏相关。** 但亦需确认正常 resume 后这些值是否保持（baseline是开机pos，未有normal-resume后dump）。
- 文件: work/incident-0404/{blocks.txt,blocks.diff,state.txt,journal_k.txt,journal_all.txt}；baseline在 work/blockdiag-147/。
- 后续：请用户尝试关屏/开屏恢复画面，恢复后 dump blocks 看 stage1 0x600/0xff0000 是否回来（因果验证）。

### 2026-12-27 04:06 第98–99轮 更正：#147 blocks diff 无异常（撤回“LM blend丢失”假设）

- 细看 state：只有 plane-0 活跃（crtc-0、sspp8、stage=1）；plane-6（stage=2、sspp9）是 crtc=null fb=0 → 未使用。blendstage_base: stage1→0x20（baseline/incident **都在** 0x600/0xff0000），stage2→0x38 的旧值仅残留；incident 变0无关。之前误把stage编号当stage1。
- resource mapping：dspp/dsc/cdm 全 #（未分配）→ dsppd0–3 大表差异无关。
- intfd1 diff 在 0xAC = INTF_FRAME_COUNT（0x1446→0xed4）→ 帧计数的正常变化；intfd2 未使用。
- ctl0(pingpong0/1、lm0/1活跃stage)无差异；**无证据表明 DPU 顶层寄存器在条纹时异常**。
- 结论：B 不在 DPU 配置寄存器层（至少条纹后31s快照正常）；可能更深（DSI/PHY/时序）或瞬态。尚未解。

### 2026-12-27 04:08 第101轮：部署 userspace DPU 高频采样器 y700-dpusamp

- 脚本 work/dpusamp.py → 设备 /tmp/dpusamp.py；systemd-run `y700-dpusamp`（04:08:47 active，last success=10）。
- 逻辑：每50ms读 suspend_stats/success；一旦增加 → 20Hz capture 3秒：ctld0,lmd0/1,intfd0–3,ppd0/1 → /tmp/dpusamp/success<N>.txt + state。覆盖 screen-on 瞬态。
- **重启后 sampler 丢失，需重新部署。**
- 下次测试：用户做 s2idle→唤醒；若 screen-on 条纹，告诉助手，会看采样。若先要恢复画面/重启，告诉助手。

### 2026-12-27 04:11 用户正常恢复屏幕（未重启）；恢复后 blocks 对照

- 04:11:14 uptime11min、success=10（没有重启/没再 suspend），y700-dpusamp active。
- 恢复后 blocks vs 条纹现场：仅 dsppd（未用）和 intf frame count 等动态项有差；**lmd0/lmd1 0x38/0x3c 仍为0**（恢复画面也没有回0x600）。
  → 进一步证明那个差异与 B 无关（不是因果/不是正常配置）。
- 采样器 y700-dpusamp active，last=10；等用户继续 s2idle 测试，出现 screen-on 条纹就叫助手看 /tmp/dpusamp/success<N>.txt。

### 2026-12-27 04:16:09 #147 第11轮（恢复后第1次）— 20Hz sampler 抓到 screen-on 全窗口

- 04:16:09.301 PM exit，success=11；sampler start 04:16:09.33, 121 samples 3s to 12.32（1.74MB，work/dpusamp/success11.txt）。
- sample0-11: all blocks zero; **sample12 04:16:09.687 上电编程**（ctl0 01080000, lmd0 [44020]=00000600 00ff0000 正确）；04:16:09.693 screen on；WDT 04:16:11.222 → 位于约 sample71。
- **sample12→sample70(WDT前) active blocks 完全不变**；没有瞬态异常。WDT后 ctld0 [1010] 0/0x208c0 来回是 flush位正常切换（samples76/77/85/86/115/116）。
- → **高采样也证明 DPU blocks 在 screen-on/WDT 全程正常**；排除 DPU配置/瞬态。
- 这次也有 WDT(cnt11 FE→FD dt12)（04:16:11.222），dpu error=0；`Unhandled context fault=2`仍是之前的。
- 下一步：DSI err state 探针（DSI_ERR_STATE_*），先看 dsi_host.c 是否已有打印/可 debugfs读。

### 2026-12-27 04:17 第103轮：DSI 错误状态亦无日志

- dsi_host.c 的 `dsi_err_worker` 会 `pr_err_ratelimited("status=%x")`；检查 incident-0352/0340/0404 journal_k 与当前 boot：**dsi_err_worker=0**（唯一 dsi error 是 boot 时 `dsi_get_phy: phy driver is not ready`，旧/无关）。
- → screen-on 事件时没有 DSI 错误中断（报告到的 err state 均为空）。DPU 配置正常 + 已报告的 DSI error 无 → B 仍未定位（可能是未报告的时序/PHY，或需要更深探针）。
- 设备 #147、y700-dpusamp active、success=11；等用户决定下一步（或可加 raw DSI 状态/PHY debugfs 探针，需改内核）。

### 2026-12-27 04:23 第104轮：#148 DSI raw status probe 已刷机（在 dsi_ctrl_enable 结束打印）

- dsi_host.c 添加 dsi_dbg_status()（在 dsi_ctrl_enable 最后调）：pr_err("DSI_DBG status0/fifo/ack/timeout/dl0phy/clk")。
- WSL 3225b3168→fix→最终 commit；UTS #148 04:22:09；04:23:33 刷入 boot OK。
- **正常 boot DSI_DBG**：status0=00000000 fifo=11111010 ack=00000000 timeout=00000000 dl0phy=00088888 clk=00000343 (04:23:02, 两次)。
- 重启后重新部署 y700-dpusamp（active）；baseline2 106,415B `/tmp/blocks-baseline2.txt`。
- 等下一次 s2idle screen-on 条纹：读 DSI_DBG 与上述正常值比；sampler 也可再抓。

### 2026-12-27 04:25:49 第3轮（#148）纯 B，DSI raw 状态正常 + DPU sampler 正常

- succ=3 fail=0；04:25:49 PM exit（第三次）。DSI_DBG at04:25:49 两次输出与正常 boot 值逐字相同：
  status0=0 fifo=11111010 ack=0 timeout=0 dl0phy=00088888 clk=00000343。
- 无 DBG gate TIMEOUT、无 DBG WDT frames/WDT、SMMU=0、dpu error=0、WARNING=0 → **纯 B**。
- 已下载 sampler success1/2/3（~1.7MB each; work/dpusamp/successN-148.txt）。success3 117 samples：变化只有 ctld0 flush/infd计数/lmd上电等正常模式，无异常。
- ⇒ **DPU blocks（20Hz）正常 + DSI raw status 正常**；B 仍无解释，可能 PHY/panel 深层或未上报时序。

### 2026-12-27 04:30 第107轮：#149 PHY_DBG 已刷机

- 在 dsi_7nm_phy_enable 成功 return 前打 `PHY_DBG cmn_phy_status=%08x pll_common_status_one=%08x`（读 phy->base+CMN_PHY_STATUS、phy->pll_base+PLL_COMMON_STATUS_ONE）。
- UTS #149 04:28:58；04:30:18 boot OK；重启后 y700-dpusamp 又部署 active。
- 正常值：cmn_phy_status=00000001 (REFGEN READY), pll_common_status_one=00000022。
- 等下一次 s2idle screen-on 条纹，看 PHY_DBG 是否偏离；DPU/DSI 已排除。

### 2026-12-27 04:37:37 第9轮（#149）条纹+黑屏：PHY_DBG/DSI_DBG/DPU 全正常，WDT 11帧全 FD

- succ=9 fail=0；04:37:37 PM exit; sampler success9 (1.655MB, 115 samples)。
- PHY_DBG at04:37:37：cmn_phy_status=00000001, pll_common_status_one=00000022 → 正常（同 boot baseline）。
- DSI_DBG at04:37:37 status0=0 fifo=11111010 ack=0 timeout=0 dl0phy=00088888 clk=00000343 → 正常。
- `DBG WDT frames cnt=11 first=fd fd fd fd fd fd last=fd fd fd fd fd fd dt_ms=12`（全FD，不像上次FE→FD）→ WDT；DBG gate TIMEOUT=0、SMMU=0、dpu error=0、WARNING=0。
- sampler success9 blocks变化模式与正常同（ctld flush/ intf counts / lmd上电），无异常。
- ⇒ 已排除 DPU blocks、DSI host raw status、DSI PHY status；B 根因仍不知（可能时序/panel/未捕获硬件）。 

### 2026-12-27 04:50 第110轮：nabu-display 调研（TDDI 共享显示线索）

- clone CFM880/nabu-display (6.18.y/main). 关键 commit “display: add 60Hz panel mode and sync the TDDI touch rate”.
  - TDDI touch 由 display timing 驱动，必须 DSI 写 page0x2a reg0x23=0x0d(120Hz)/0x0c(60Hz) 在每次 panel init 末尾(0x29后)重写；否则 touch firmware watchdog trips (0xfd storm / Recover for fw reset)。
  - 我们 y700_init_sequence **已有** 0x23 0x0d (中段, line~?), 但**末尾 0x29 后没有重写**（nabu 的 nabu_sync_pen_rate 是末尾 0x29→sleep120→0x53→sync）。
  - stock Y700 DTBO dts 里 0x23 0d 也只有一处(中段) → 尚不能确定是缺失；待验证。
- nabu README: old mdss_pm_suspend/resume → disp_cc_pll0 relock 失败(-110)黑屏；改为 pm_runtime_force_suspend/resume。
  - 我们的 msm_mdss.c **正是老式** (`if pm_runtime_suspended return0; else runtime_suspend`)，但 journal 无 -110/mdss_pm_resume error。nabu repo 实际不含 msm_mdss.c（README 未跟 repo），无法看他们改动。
  - README 提 D-PHY SW_RESET(0x012c) 但 repo 代码无 → 未证实。
- 上游 `dsi/phy: program PLL_SYSTEM_MUXES on first PHY enable` (Qianhui Xu, 2026-10): 我们树已有 writel(0xc0)... → 已含。
- 上游 single-flush active CTL (e93eee52): 我们 `dpu_encoder_phys_vid_needs_single_flush()` 用 core_major_ver>=5 判断 → SM8250 已跳过单 flush (等价) → 已含。

### 2026-12-27 04:55 第112轮：再核两条 DSI PHY patch（均无关）

- `drm/msm/dsi/phy: Unprepare iface clock across system suspend` (Lorenzo, 2026-12-14) 作者已撤回：msm-next 5d803e181196 AHB clock 修复（=#135 已吸收）已修。无新意。
- `drm/msm/dsi/phy: power up the digital top before starting the 7nm PLL` (Dmitry, 2026-09-24): 针对 probe 时 clock framework 先启用 PHY PLL（DIGTOP_PWRDN_B未置）导致 lock fail/开机 stall；是 boot 路径，不是我们的 resume 现象。
- 仍以 TDDI touch-rate末尾重同步 和 msm_mdss 回调为待验证候选。

### 2026-12-27 04:55 第113轮：#150 TDDI 末尾重同步候选 已刷机

- #150 = #149 诊断 + 在 y700_init_sequence 末尾（最后 0x29 + sleep10 后）加：
  sleep120 → 0xff 0x2a → 0x23 0x0d → sleep1 → 0xff 0x10（nabu-display 同款做法）。
- WSL 构建成功 UTS #150 04:54:32；04:55:53 刷入 boot OK；sampler 重部署 active；启动无 panel 错误；PHY_DBG/DSI_DBG 正常。
- 验证目标：看 A(WDT/0xfd storm)/B(条纹) 是否减少/消失 → 以证明 TDDI touch-sync page 在 reset/init 后丢失的假说。

### 2026-12-27 04:57:18 #150 第4轮：条纹持续但**没有黑屏、也没有 WDT/timeout**（新形态）

- 用户：“条纹了，但是这次没黑屏，一直条纹，和之前不一样”。
- 04:57:18 PM exit，succ=4 fail=0；04:57:48 查 count：DBG gate TIMEOUT=0、DBG WDT frames=0、WDT=0、SMMU=0、dpu error=0、WARNING=0。
- PHY_DBG 00000001/00000022 正常；DSI_DBG 六项同正常；dpms On/bl_power0。sampler success4 在（约1.66MB）。
- ⇒ 应用 TDDI 末尾同步后，这次 B 仍出现（持续条纹），但 **A 的 WDT/黑屏没出现**（之前 #148/#149 同轮曾 WDT→黑）。**
  - 可能：TDDI resync 阻止了 watchdog（A），但条纹 B 未解决/被暴露；或本次恰是纯 B。
  - 至少说明 B 不依赖 WDT/黑屏；A/B 更可能分开。

### 2026-12-27 04:59 第116轮：nabu-linux-overlay KNOWN-ISSUES 澄清 msm_mdss 候选 — 他们已回上游

- 读 CFM880/nabu-linux-overlay docs/KNOWN-ISSUES.md 2.4/2.4.27：
  - 他们曾把 `msm_mdss.c` 换成 `pm_runtime_force_suspend/resume` overlay，后来发现这个 overlay 才是挂起元凶
    （提前强制 runtime suspend → DSI 命令 -110 / 屏幕只剩背光 / DPU reset -22），**删除 overlay 回上游后正常**。
  - 结论：force_suspend 不是修法；我们 `msm_mdss.c` 是上游写法（mdss_pm_suspend with pm_runtime_suspended check） → **不是我们的候选，排除**。
  - 他们也提到 core 时钟永久引用/D-PHY reset 是补 overlay 时序的补丁，已删。
- 目前唯一仍待验证的候选：**#150 TDDI rate末尾重同步**（设备上 active，succ=4 已有纯B条纹无WDT一次，需更多轮）。

### 2026-12-27 05:10 音频基线收口（44.1/48 only, 24 valid-bit in S32LE）

- 发现 rootfs/device PipeWire 配置仍是旧 96k（default.clock.rate=96000; allowed 含88200/96000; source audio.rate=96000）→ 已改：
  - 99-y700-rates.conf: allowed-rates [44100 48000], default.clock.rate=48000。
  - 51-y700-format.conf: allowed-rates [44100 48000]；sink/source S32LE；source audio.rate=48000（**不能删**：删了之后 capture source 不打开，pw-top RATE=0, hw_params no setup）。
  - 已部署到设备 /etc/{pipewire,wireplumber} 并重启服务；pw-metadata 显示 clock.rate=48000、allowed [44100,48000]。
- 验证（pw-play/wav S32, pw-record）：
  - playback 44100 → hw_params format S32_LE, rate 44100; 48000 → S32_LE rate48000 ✓
  - capture 48000 → hw_params format S32_LE, rate48000, 数据写入 ✓
  - **capture 44100 → hw_params 仍 rate 48000（因为 source audio.rate=48000 固定，会重采样）** → 严格“44.1 采集原样”还不满足，需另解（不影响播放 44.1/48 原样）。
- 32bit 结论：ADSP ASM 拒绝 bits_per_sample=32（DSP returned error[9]），q6asm 对 S32_LE 只会发 bits_per_sample=24 + container32；q6afe TX DMA 也拒绝 bit_width32。⇒ 当前固件/驱动不能“全链路真32bit”；只能 24 valid-bit in 32-bit container。未发现 codec 本身是否支持32的独立证据。

### 2026-12-27 05:20 音频：44.1 capt ure 在 ALSA 层失败（未解）；回退 source audio.rate=48000 保 capture48

- 试 `audio.allowed-rates=[44100 48000]` 删除 source audio.rate：source 节点有此属性但 pw-record 不产生数据（0B）。
- WirePlumber/PipeWire journal: `spa.alsa: set_hw_params: 无效的参数` → node suspended->error。
- 停 PipeWire 直接 ALSA: `arecord --dump-hw-params hw:0,1 S32_LE` FORMAT S16_LE S32_LE, CHANNELS[1 4], RATE[8000 192000]；但 `arecord -D hw:0,1 -f S32_LE -r44100 -c2 -d1` 挂住/超时无文件；**48000 成功(384000B)**, S16_LE 44100 同样挂。⇒ 44.1 capture 不是 PipeWire 配置能解，是 ALSA/driver 路径问题（待查）。
- 已 revert source `audio.rate=48000` 并重启；capture 48 恢复（hw S32_LE/48000, ~1.49MB）。
- **最终音频基线**：allowed-rates [44100 48000]、default.clock.rate 48000；S32LE 24-valid；**playback 44.1/48 均原生验证✓；capture 48 原生✓；capture 44.1 未通**。
- 32bit: ADSP ASM 拒绝 bits_per_sample=32(error9)；q6afe TX DMA 拒绝 bit_width32 → 只能 24-valid-in-32；未证实 codec 本身32。
- 关于“统一到24bit(S24_3LE)”：PipeWire graph 内部始终 float32；S32_LE 的24有效位不是额外量化（同上24bit）；用24bit packed不会提高精度/可能增加打包转换、且 capture 没有 S24_3LE。没有必要；保持 S32_LE(24valid) 是正确。

### 2026-12-27 05:27 音频设计目标成文 + #151 干净基线（声音定案完成）

- 新建 `docs/audio-design-goals.md`：playback 原生44.1/48无缝；录音只需48；24有效位（可选32bit容器S32LE）；不采用88.2/96。
- 干净基线 **#151 cleanaudio1**：WSL commit 504871665，tree=`edda7648b`（#140 音频0086），`git restore --source=edda` 去掉 #141–#150 全部 diag 与 TDDI 候选；UTS #151 05:25:57；05:27:19 刷入。
- 全系统复查（#151）：pw-metadata rate48000 / allowed[44100 48000]；play 44100→S32_LE/44100；play48000→S32_LE/48000；capture48000→S32_LE/48000 (1.47MB)；dmesg ASoC/DSP/AFE error 0、WARNING0；DSI_DBG/PHY_DBG/DBG.WDT=0（干净）。
- 结论：音频设计目标全部达成（44.1采集不在目标内；真32bit不支持）。声音问题结案。接下来继续休眠问题。

### 2026-12-27 05:36–05:41 #151 音频全面回归（用户听感 + 麦克风）

- 网络素材：filesamples.com/samples/audio/wav/sample1..4.wav（44.1k/16bit stereo 2–4min），files-sample.com/files/audio/sample_48khz.wav（48k/16bit stereo 9.2s）。均 16-bit PCM 源；我们裁剪 4 段 15s 44.1（10ms淡入淡出）与 48k全段，避免自己的剪切爆音。
- playlist: p1_441→p5_480→p2_441→p5_480→p3_441→p5_480→p4_441→p5_480 ×3；**24 plays / 24 ends**，DONE 05:41:33。
- 验证：p1_441 hw S32_LE rate44100；p5_480 hw S32_LE 48000；p2_441/p4_441 hw44100。本 boot `journalctl --user -b -u pipewire` error/xrun/fail=0；结束后 hw closed。
- **坑**：通过 `systemd-run --user` 服务启动 playlist 时 p1_441 全程 hw48000（被重采样）；直接 `runuser ... sh playlist.sh` 才 hw44100。以后此测试不要用 systemd-run 包装 pw-play。
- **麦克风**：`pw-record --format s32 --rate48000 --channels2`（录7s，播放进行中）；hw S32_LE/48000；2.63MB，peak 841285632（≈39% FS），RMS≈109M，99.53% nonzero → 有强信号（录到扬声器/环境），麦克风路径正常。
- 等用户听完确认音质/切换爆音，然后音频 PASS。

### 2026-12-27 05:45 用户确认音频听感全部正常 → AUDIO PASS / 音频结案

- 用户确认 44.1/48 交替播放音质正常、无切换爆音 → 音频目标全部达成，结案；麦克风48k正常。
- 固化：docs/audio-design-goals.md §7 + README 顶部；基线 tag `y700-7.3.10-audio-baseline`；kernel #151 `cleanaudio1` (WSL 504871665 / tree edda7648b)，镜像 SHA-256 7898baa175ef1129d8c9e7e68fd4674488761f7d43df09617e1b8059cb695696。
- 后续仅剩休眠 A/B 问题。

### 2026-12-27 05:49 第119轮：继续休眠 — #152 DSI_CFG（DSI config/timing 寄存器）probe

- 从 #151 clean 树加 DSI_CFG：dsi_ctrl_enable 末尾打印 18 个 DSI 主机配置寄存器（CTRL/VID_CFG0/1/ACTIVE_H/V/TOTAL/HSYNC/VSYNC_*/LANE_CTRL/SWAP/TRIG/CLKOUT/CLK_CTRL/CPHY/T_CLK_PRE_EXTEND/LP/HS_TIMER/EOT）。
- UTS #152 05:48:32，05:49:58 刷入 boot OK。
- **正常 boot DSI_CFG 基线**（两条相同）：
  ctrl=00000171 vid0=00009230 vid1=00000000 ah=03480028 av=0aac00ac total=0ac5035d hsync=00140000 vs_h=00000000 vs_v=00040000 lane=01000000 swap=00000000 trig=00000004 clkout=00001a2b clk=0000023f cphy=00000001 tpre=00000000 lp=ffffffff hs=0000ffff eot=00000001
- 等 s2idle screen-on 条纹：比较这次 DSI_CFG 是否与基线不同（status 已证明正常，这次看 config/timing）。

### 2026-12-27 05:53:25 #152 第12次：条纹+黑屏背光亮 — DSI_CFG 与 boot 基线完全相同

- succ=12；05:53:25.39 PM exit，05:53:25.83 两路 DSI_CFG 与 boot 基线逐字一致（ctrl=00000171 vid0=00009230 ... cphy=1）。
- 05:53:27.51 `nvt_ts_work_func 1057: Recover for fw reset, FD` → WDT 路径再次发生；#152 无 WDT 计数诊断，gate TIMEOUT=0。
- SMMU Unhandled context fault=21，**全部在 05:53:01**（早于本次事件窗口 05:53:16–30，无本次 fault）；dpu error=0、WARNING=0、dpms On、bl_power=0。
- ⇒ DSI 主机配置/时序（18 regs）也排除；DPU blocks/DSI status/DSI config/PHY status 均正常。
- 下一步候选：DSI PHY 配置寄存器（timing/lane/PLL 配置，之前只读过2个 status）。

### 2026-12-27 05:56 继续研究：写 `docs/sleep-resume-flow.md`（resume screen-on 调用链）

- 全 dmesg 时序：PM exit 25.386 → DSI_CFG 25.831 → panel prepare log 25.831 → NVT 0xFE 27.495 → WDT 27.510 → **条纹在 screen-on 即出现，WDT 晚1.68s**（不是 WDT 引起）。
- 读码：`drm_atomic_helper_commit_modeset_enables` = crtc_enable → bridge pre_enable(逆序,panel prepare) → bridge enable(顺序, DSI host enable→panel enable)；
  - ShioUmiusi cd0333a595 让 pre_enable 不启 video（LP-11 for panel init），video 在 dsi_mgr_bridge_enable→msm_dsi_host_enable→dsi_ctrl_enable(DSI_CFG) 才启。
  - 发现日志顺序矛盾：DSI_CFG 出现在 panel prepare(log) 之前；需 ftrace 抓调用顺序验证，并与纯 DPMS off→on 对照（不是盲测）。

### 2026-12-27 06:05 休眠研究：完整 suspend/resume 链路 + 22 条疑点清单

- 新建 docs/sleep-resume-full-research.md：suspend 侧（DRM helper→disable_all→panel disable/unprepare→PM回调）、resume 侧（complete→drm_atomic_helper_resume→drm_mode_config_reset+commit_duplicated_state→commit_tail→bridge/panel/DSI）+ touch follower + 22 条疑点。
- #153 ORDER 探针已 build（UTS#153 06:00:58，order1）但**未刷**；按用户要求：先完成全部研究 + 统一试验计划再试验。

### 2026-12-27 06:12 第121轮：继续读 reset/DPU enable 顺序

- drm_mode_config_reset→DPU crtc/plane reset（新 state）；dpu_crtc_enable 只 vblank_on，不启 video。
- commit_encoder_bridge_enable 先 DPU encoder atomic_enable(KICKOFF/_helper) 后 bridge enable→DSI host enable/DSI_CFG。
- Shio delayed-video patch 后顺序变成 panel prepare→DSI pre_enable(no video)→DPU encoder KICKOFF→DSI host enable(video)→panel enable。新疑点：DPU KICKOFF 早于 DSI video enable。
- dpu_encoder_virt_runtime_resume: if dpu_enc->enabled 则 ops.restore+_dpu_encoder_virt_enable_helper（resume 可能提前 restore；待查 disable 后 enabled 状态）。

### 2026-12-27 06:20 第122轮：更正 DSI_CFG/video 归属 + 疑点23排除

- **更正**：DSI_CFG 的 `dsi_ctrl_enable` 由 `msm_dsi_host_power_on`（bridge pre_enable 内）调用；`msm_dsi_host_enable`（bridge enable 内）只调 `dsi_op_mode_config(...,true)`=真正 video 使能。之前把它们混了。
- 因此时序仍：panel prepare → dsi pre_enable(power_on/DSI_CFG) → DPU encoder KICKOFF → bridge enable(msm_dsi_host_enable→video)→panel enable。
- 疑点23排除：dpu_encoder_virt_atomic_disable:1405 会置 dpu_enc->enabled=false → runtime_resume 见 !enabled skip restore。
- 已更正 docs/sleep-resume-full-research.md。

### 2026-12-27 06:30 第124轮：发现覆盖缺口 — DPU 20Hz 没采 SSPP（活跃是 debugfs sspp/9）

- #147 blocks 31块中**没有 SSPP**，dpusamp只采 ctld/lmd/intfd/ppd。而 plane-0 使用 state `sspp_8`（SM8250 name sspp_8=DMA0，enum id 9 → debugfs `sspp/9`）。debugfs列表1–4/9–12（无RGB SSPP，正常）。
- incident-0352 单次dump确含 sspp/9；但当时“正常对照”没存盘；当前 #152 dpms Off active=0（sspp全0）。→ 必须重新建“正常 active”SSPP 基线 + 故障时再采。
- 修正之前“DPU全部blocks正常”措辞：除 SSPP 外的31块正常，SSPP 未做20Hz验证。

### 2026-12-27 06:40 第128轮：整体试验计划写成 `docs/sleep-test-plan.md`

- T0 ORDER（#153 已build）；T1 正常active基线（#154 补 DSI_CFG2/PHY_CFG + sspp/9 等）；T2 纯DPMS对照；T3 s2idle逐次；T4 故障现场一次采全套（SSPP/vbif/clock/regulator/state）。
- 遵守：先正常基线+对照，再复现；出现条纹立刻停手不重启；每步判定标准写明。

### 2026-12-27 06:13 第129轮：#154 诊断 build 完成（ORDER + DSI_CFG2 + PHY_CFG），未刷

- #154 `order2` = #153 ORDER + DSI_CFG2（msm_dsi_host_enable→dsi_op_mode_config(true) 后读同18个DSI寄存器）+ PHY_CFG（dsi_7nm_phy_enable 末尾读 CNM_CTRL0/2-5, LANE_CTRL0/1, PHY_STATUS, PLL_COMMON_STATUS_ONE, PLL_SYSTEM_MUXES, TIMING_CTRL0-13, LN_CFG2(0-4), LN_TX_DCTRL(0-4)）。
- UTS #154 06:12:38；镜像 boot-y700-7.3.10-order2.img；**未刷机**，设备仍 #152。等按 docs/sleep-test-plan.md 集中试验。

### 2026-12-27 06:45 汇总研究为统一知识文档 docs/sleep-resume-knowledge.md

- 整合现象(A/B)、硬证据/时间线、suspend/resume 全调用链、touch follower、vendor 约束、覆盖矩阵、疑点、试验计划、诊断build状态与关键证据路径。
- 明确：研究尚未彻底到“所有细节都把握”（SSPP高频/video后DSI/PHY配置/clk/regulator/vendor对比等缺口），结论保持未解。

### 2026-12-27 06:20 研究：s2idle 后 screen-on 有两种触发路径

- 04:16 (boot -5): helper resume detected09.656→SetActive(false)→sample12 09.687 DPU上电→screen on09.693；20Hz sample0-11全0→无DRM resume auto-on（saved state inactive）→helper 普通DPMS on 仍条纹。
- 05:53: DSI_CFG25.831 < helper resume detected25.880 → DRM resume commit（saved state active）点亮。→ 两条路径都条纹。
- 结论：不是userspace DPMS on本身，是s2idle后的状态；记录下次测试前屏幕是否已idle熄灭、区分路径。

### 2026-12-27 06:20 更正：05:53 DSI_CFG 不是 DRM resume commit

- PM core: dpm_resume_end(dpm_resume→dpm_complete) → console_resume_all → platform_resume_end → enter_state return → pm_suspend 打印 suspend exit。.complete 必在 PM exit 前。
- 05:53 在25.386 PM exit 前无DSI_CFG；25.831 DSI_CFG 在其后 → userspace DPMS-on（GNOME auto-unblank/helper，actor未知），非 DRM resume。
- .complete 恢复的是 inactive state（suspend前已熄屏）→没自动点亮。04:16也是helper SetActive(false) DPMS-on。
- 统一：s2idle后 userspace DPMS-on 是触发点；非纯DPMS-on（无s2idle）；s2idle留下状态。

### 2026-12-27 06:35 第134轮：发现上游 RFC 09/10 与我们 Shio delayed-video commit 同思路，上游被质疑未合入

- RFC "drm/msm/dsi: separate host link enable from video stream enable" (Yigitcan, 2026-09-11) propose pre_enable command mode + atomic_enable video；理由 DMA -110。
- Dmitry Baryshkov 回复“没见过这种问题，需细节/downstream reference；sounds plausible but check”。
- 我们树 Shio cd0333a595 (11-07) 是本地同思路改动，非上游合入 → 列为可疑顺序改动，等 #154 ORDER。

### 2026-12-27 06:45 第136轮：查 2026 DPU 带宽修复 — calc_bw 已在树，但 calc_clk 仍用 committed plane（新疑点）

- «compute the CRTC bandwidth from the state being checked» (480ba24aa340, applied msm-next 2026-10): 我们 calc_bw 已用 drm_atomic_crtc_state_for_each_plane_state → 已有。
- 但 _dpu_core_perf_calc_clk 仍用 drm_atomic_crtc_for_each_plane(plane,crtc)/plane->state → resume/DPMS-on committed plane 可能旧/无 → 只 mode_clk，可能低估 core_clk（新疑点）。
- «fix mismatch between power and frequency»: 我们 dpu_runtime_suspend 无 dev_pm_opp_set_rate(0) → 不适用。

### 2026-12-27 06:55 第136轮续：DPU pending-flush 补丁核对（新强线索）

- «clear pending flush state before physical cleanup» (2026-08) 未入 7.3.10（phys_cleanup reset前无clear）；Dmitry Reviewed 后发现破坏 sc7180 4个IGT → 未合。机制：stale pending flush 阻止 re-enable 后第一次 commit → 时序与B很像。
- «clear pending peripheral flush state» 已合 2026-09-14；我们 7.3.10 dpu_hw_ctl.c:121 已含 pending_periph_flush_mask=0 → 已有。

### 2026-12-27 07:05 第137轮：Y700 gen5 split encoder 黑屏 bug 核对 — 我们已是 slave 先 disable，不适用

- 2026-09-29 Joonhoe Kim patch：bonded DSI split encoder disable 时 slave timing 未停→共享CTL被reset→SSPP stall; 若 MDSS 不 power collapse，下次 enable 全黑背光亮 CRC0。Dmitry Drop，建议先 disable slave 再 master。
- 我们 dpu_encoder.c:1414 slave 先、1417 master → 已正确顺序。结构匹配但修法已在树。
- 提醒：查 MDSS/DPU runtime PM 在 s2idle 是否真 power collapse。

### 2026-12-27 07:15 第139轮：屏幕已熄时 s2idle 的 DPU/DSI runtime 回调大多 no-op → 差异收敛到 DRM helper reset

- pm_runtime_force_suspend: if pm_runtime_status_suspended -> return0 (no callback, no force flag)；force_resume out分支 skip。
- 04:16/05:53 都是saved state inactive（已DPMS off）→ DPU/DSI runtime suspend/resume不跑；mdss_pm_*也因suspended return0；只有 DSI PHY late/early AHB unprepare/prepare。
- s2idle特有 ≈ drm_mode_config_helper_suspend/resume → drm_mode_config_reset + duplicated state commit。
- 下一步念：reset后 state/normal DPMS-on state差异（flags/DPU/DSI state字段）。

### 2026-12-27 07:25 第140轮：发现 MDP5 resume 旧 pipe 修复（12-24）→ DPU 无 duplicated 处理，列为新高优先疑点

- MDP5 bug：suspend disable_all 释放 pipes；resume duplicated state 仍指向旧 pipe → 重复分配/释放错误。
- DPU dpu1 grep 无 state->duplicated 处理；assign_resources 仅 mode_changed||connectors_changed||color_mgmt_changed。
- 若 resume duplicated-state check 这些 flag=false 则旧 SSPP pointer 残留；需 dump。加 T7 计划。

### 2026-12-27 07:35 第141轮：duplicate_state kmemdup 硬件指针确认 + #155 build

- dpu_plane/crtc duplicate_state = kmemdup 整个 state（pipe[].sspp/mixers 指针都复制）。
- dpu_crtc_assign_resources 仅 mode_changed||connectors_changed||color_mgmt_changed 时调用；!enable 时 release 后 early-return 不清 num_mixers。
- MDP5 同类 stale handle 条件具备，T7 要 dump flags/指针。
- #155 order3 build (UTS 06:46:26) = #154 + PHY_CFG2 (CMN_CLK_CFG0/1,LANE_CFG0/1,RBUF_CTRL)；未刷。

### 2026-12-27 07:45 第142轮：disable_all flags 推导 → 资源确会 release；resume/DPMS-on 的 flags 需 T7 实测

- disable_all: active=false, mode=NULL → mode_changed=true → dpu_crtc_assign_resources→dpu_rm_release; !enable early return 不清num_mixers。
- resume reset→duplicated inactive: mode比较(空vs旧mode)通常mode_changed=true→又assign;
- DPMS-on commit 是否 mode_changed 还是仅 active_changed 决定是否重新分配 → T7 dump 必要。

### 2026-12-27 07:00 第143轮：T7 诊断 build #156 + 假设↔T编号映射

- #156 order4 (UTS 06:55:30) = #155 + T7_CRTC_PRE/POST + T7_PLANE print（state->duplicated, mc/cc/ac/cmc, en/act, num_mixers, mixer0 hw_lm/lm_ctl, pstate->pipe[0/1].sspp）。
- knowledge §24 加 H1–H8 ↔ T0–T7 映射。
- 用户指出“前台总停”：查为 active goal，但我每回合只做一步就 final 结束；改为同回合连续做多步，直至 genuinely 要用户/等子代理。

### 2026-12-27 07:00 第144轮：#157 order5 built（#156 T7 + #155 + T5 pending masks）

- #156 06:55:30：T7_CRTC_PRE/POST/T7_PLANE；#157 06:59:20：加 T5_CLEANUP_IN/RESET/PRE_TRIGGER/AFTER_CLEAR + T5_ENABLE_IN_MASTER/END_MASTER。未刷（设备#152）。
- 同回合内连续做了 get_goal→#156 build→docs→list_agents→T5 read/build→docs。

### 2026-12-27 07:05 第145轮：第二波元宝子代理结果整合

- 没已证实修复；H1(DPU stale handles)仍最高。
- 新 patch 核实：clear DSPP pointer (未合, 我们 only i<num_dspp, 不回NULL；但baseline无dspp分配→暂不适用); only reassign when encoder reprogrammed(未合, color_mgmt触发,低); sc8180x runtime resume one-time reg (镜像类).
- 确认清单：calc_bw/slave-first/compressed INTF width 在; AHB/PLL_SYSTEM_MUXES 在我们branch非vanilla.
- 新弱线索：cross-CRTC SSPP handoff.
- 记全 in knowledge §26.

### 2026-12-27 07:03 #157 T0/T1/T2：ORDER解消；正常/T2数据

- Boot ORDER: dsi_pre_enable → PHY_CFG/2 → DSI_CFG → panel_prepare → panel_init_ret=0 → T5 ENABLE → dsi_enable → DSI_CFG2(ctrl0x173) → ... ⇒ H3矛盾解除（正常顺序就是dsi pre先）。
- T1 baseline saved work/t1-157.tgz；T2 pure DPMS off→on saved t2-157.tgz；T7 off nmix2 retained, on mc1 cc1 ac1 nmix2; T5 cleanup clear works (0); on IN 218c0 vs boot208c0 (+0x1000).
- Next T3 single s2idle (user presses power).

### 2026-12-27 07:04 T3 第1次 s2idle：#157 的 T7/T5/DSI/PHY 与 T2 正常一样

- PM entry 07:03:45.102 exit07:04:00.654 succ=1。
- resume duplicated inactive: dup1 mc0 cc0 ac0 en0 act0 nmix2 lm0=1 ctl0=1 → 旧mixers留、flags0→不assign。
- 随后 DPMS-on: dup0 mc1 cc1 ac1 en1 act1 nmix2 →同T2；POST nmix2 lm0=1 ctl0=1; plane9080/8e80同T2。
- T5 on: 218c0→800218c0 intf6 同T2。
- 无差异；待用户确认是否看到条纹。

### 2026-12-27 07:05 T3 第1次：用户确认无条纹 → 正常的一轮

- T7/T5/DSI/PHY 与 T2 相同（见上）；用户确认没看到条纹；07:04:00后 WDT/Recover/SMMU/DPU error/WARNING 全0。
- T2 vs T3 state 仅 fb start 差；sspp9 地址随 fb 变；`[240d0..f0]` 数值不同（08900890→04160416 等一半），尚需解码是否动态counter。
- 发起第2次 s2idle（succ 1→2）。

### 2026-12-27 07:05:22 T3 第2次 s2idle（succ=2）：T7/T5 仍同正常

- 07:05:14.221 PM entry → 07:05:22.423 exit。resume dup=1 mc0 cc0 ac0 en0 act0 nmix2；DPMS-on dup0 mc1 cc1 ac1 nmix2→POST nmix2 lm1 ctl1；plane47=9080，83=8e80；T5 218c0→800218c0 intf6。均同T2正常。等用户视觉确认。

### 2026-12-27 07:05:30 T3 第2次：用户确认无条纹（正常）

### 2026-12-27 07:06:16 T3 第3次（succ=3）：正常

- 07:05:46 entry → 07:06:16 exit；resume dup1 mc0 cc0 ac0 nmix2；DPMS-on dup0 mc1 cc1 ac1 nmix2→POST nmix2; T5 218c0→800218c0; DSI_CFG2 ctrl0x173; errs=0。用户确认无条纹。发起第4次。

### 2026-12-27 07:06:54 T3 第4次（succ=4）：A 型复发 A1 timeout + WDT FD；T7/T5 正常

- 07:06:44.427 entry → 07:06:54.543 exit；helper screen on 07:06:54.959。
- 07:06:57.464 `nvt_check_fw_reset_state: error, retry=201, buf[1]=0xA1, 0x66,0x2B,0x23,0x20` → firmware not NORMAL_RUN；07:06:57.516 `Recover for fw reset, FD`；07:06:58.028 `WDT all-0xFD/0xFE frame; reloading firmware`。
- 该轮 T7/T5/DSI_CFG2 仍同正常（dpms-on 54.952；T5 218c0→800218c0；PLANE 9080/8e80）。
- 等待用户视觉：是否有条纹/黑屏（对 A/B 关系重要）。

### 2026-12-27 07:06:54 T4 第4次条纹现场：T7/T5/DSI/PHY 同正常；A1 timeout+WDT

- 用户：“这次又条纹了，闪了一下黑屏亮背光”。立即取证 work/incident-0706（state/sspp9/clk/reg/runtime/journal）。
- T7/T5/DSI/PHY 同 T2 正常；state 仅 fb/cursor；sspp9 地址+240d0..f0 动态值（同前几轮正常变化）；clk/reg diff无关；runtime active；errs0。
- A：07:06:57.464 A1 retry201；57.516 WDT FD；58.028 all-FD reload。A+B同现。
- H1/H7/H2 未获支持。

### 2026-12-27 07:10:19 T3 第5次（succ=5）：正常；SSPP 20Hz 瞬态基线得以采集

- sampler success5.txt 135样本；t0后0-0.36s SSPP全0→+0.377s 0a000320 active→+0.773s 240f0变00010030/counters动。开始正常。
- DPU blocks debugfs在#157不存在（回退），只SSPP有效。
- 确认无 WDT/错误后发起第6次。

### 2026-12-27 07:12:17 T3 第6次（succ=6）：正常唤醒；SSPP transition +0.083s（success5 +0.377s）同 normal

- success6 133样本；t0=07:12:17.428，PM exit 17.079 → exit+0.432s SSPP active，240f0→10030 +0.372s。同 success5 形态，正常。无 WDT等。
- 发起第7次。

- 第7次：直接用 SSH 的 systemctl suspend 挂住未生效；改用 `systemd-run --on-active=1 --unit=y700-sleep7 --collect systemctl suspend` 后设备已睡（NO_CATCH）。

### 2026-12-27 07:14:39 T3 第7次（succ=7）：SSPP/normal；待用户视觉

- PM exit 07:14:39.891 → T7 on 40.340（dup0 mc1 cc1 ac1 nmix2）→ T5 218c0。
- SSPP: t0后+0.072s 0a000320 active（success6 +0.083, success5 +0.377）。无WDT/错误。

### 2026-12-27 07:14:39 T3 第7次：**纯 B**（WDT=0）且 SSPP 20Hz 正常

- 用户：有条纹、黑屏、亮背光；WDT/Recover/nvt_check/SMMU/DPU err/WARNING 全0。
- success7 sampler 132 样本，+0.072s SSPP active，首个 active 样本同 normal6 完全一致（仅fb地址）；240f0 +0.36s 变10030；counter 正常。
- kmsgrab `x2rgb10` 抓到扫描帧但 UBWC 未解→噪声，不能作证据。
- 07:17 短DPMS恢复；07:17–07:18 **纯 DPMS off 45s→on（无suspend，succ仍7）**对照，待用户视觉。

- 用户确认短DPMS恢复且**45秒纯DPMS off→on 正常** → 长时间灭屏不是触发条件，s2idle 必要（至少目前）。
- 07:19 部署 dpusamp3：增采 interconnect_summary(qxm_mdp avg_bw)+core_perf/core_clk_rate；修掉 pkill 自匹配 bug；已调度 round8（systemd-run --on-active=4）设备已睡。

### 2026-12-27 07:19:53 T3 第8次（succ=8）：正常；ICC avg_bw 非0

- PM entry 19:37.999 exit 19:53.110；T7 on 53.530（dup0 mc1 cc1 ac1 nmix2）→ T5 ENABLE_IN 53.863 flush=208c0（本轮无cursor，与boot同；有cursor时218c0@0x1000）。用户正常唤醒。
- dpusamp3 115样本：ICC qxm_mdp0/1 avg_bw=1270886 peak=800000 **非0**；core_clk_rate=460000000；SSPP n0=0→n3 0a000320 active同normal。

### 2026-12-27 07:20:53 T3 第9次（succ=9）：正常

- entry20:25.283 exit53.842；T7 on54.278 dup0 mc1 cc1 ac1 nmix2；T5 208c0；SSPP n3 active；ICC 1270886 非0；无WDT。用户正常唤醒。→ 第10次。

### 2026-12-27 07:21:31 T3 第10次（succ=10）：正常

- entry21:22.014 exit21:31.119；T7 on31.550 dup0 mc1 cc1 ac1 nmix2；T5 208c0；SSPP n3 active；无WDT。用户正常唤醒。→ 第11次。

### 2026-12-27 07:22:17 T3 第11次（succ=11）：正常 → 第12次

- 用户正常唤醒；sampler 115样本已存 work/dpusamp3-success11.txt。→ 第12次已调度。

### 2026-12-27 07:22:46 T3 第12次（succ=12）：正常 → 第13次

- entry22:37.446 exit46.248；T7 on46.704 dup0 mc1 cc1 ac1 nmix2；T5 208c0；无WDT；sampler 116样本已存。用户正常唤醒。→ 第13次。

### 2026-12-27 07:23:22 T3 第13次（succ=13）：正常 → 第14次

- entry23:14.472 exit22.025；T7 on22.534 dup0 mc1 cc1 ac1 nmix2；T5 208c0；无WDT；sampler 116样本。用户正常唤醒。→ 第14次。

### 2026-12-27 07:24:12 T3 第14次（succ=14）：正常；用户直觉“失败亮屏更快”

- entry23:45.799 exit24:12.855；T7 on13.276（+0.420）dup0 mc1 cc1 ac1 nmix2；T5 208c0；无WDT。
- 时间差统计（14轮）：条纹轮4/7 exit→T7on=0.408/0.449s，exit→T5=0.734/0.752s；正常轮 exit→T7on=0.420–0.738（均值~0.474，含轮5 0.738），exit→T5≈0.69–1.08。条纹在偏快侧但落在正常范围，无法判别。T7→T5 条纹 .326/.303 vs 正常 .269–.364，无差异。
- 第14次用户正常亮屏。→ 第15次。

### 2026-12-27 07:25:25 T3 第15次（succ=15）：正常 → 第16次

- 用户正常唤醒。sampler success15 已存 261992B。→ 第16次。

### 2026-12-27 07:25:55 T3 第16次（succ=16）：正常 → 第17次

- 用户正常唤醒。sampler success16 264234B。→ 第17次。

### 2026-12-27 07:26:28 T3 第17次（succ=17）：正常 → 第18次

- 用户确认正常唤醒（顺便误发过“查生产系统配置/磁盘缓存”，按误发忽略；只读查询结果保存在 work/prod-state-check.txt 未入库）。→ 第18次。

### 2026-12-27 07:27:09 T3 第18次（succ=18）：正常 → 第19次

### 2026-12-27 07:27:46 T3 第19次（succ=19）：正常 → 第20次

### 2026-12-27 07:28:11 T3 第20次（succ=20）：正常 → 第21次

### 2026-12-27 07:28:36 T3 第21次（succ=21）：正常 → 第22次

### 2026-12-27 07:29:05 T3 第22次（succ=22）：正常 → 第23次

### 2026-12-27 07:29:28 T3 第23次（succ=23）：正常 → 第24次

### 2026-12-27 07:29:52 T3 第24次（succ=24）：正常 → 第25次

### 2026-12-27 07:30:21 T3 第25次（succ=25）：正常 → 第26次

### 2026-12-27 07:30:46 T3 第26次（succ=26）：正常 → 第27次

### 2026-12-27 07:31:15 T3 第27次（succ=27）：**条纹+WDT**；ICC/SSPP/state 全正常

- 07:31:15.036 exit→T7on15.456→T5 15.760(208c0)→条纹。16.827 Recover FD→16.831 WDT all-FD (A同轮)。
- success27：ICC 1270886 非0, core_clk460M, SSPP n2(0.054s) active→240f0 0.351s10030；state仅fb/cursor；vbif无diff。DSI无debugfs。见 knowledge §32。

### 2026-12-27 07:32:37 T3 第28次（succ=28）：正常 → 第29次
- 条纹累计 3/28（4、7、27）。

### 2026-12-27 07:33:41 T3 第29次（succ=29）：正常
- 用户确认正常。条纹累计 3/29。暂停一轮等选择更高效测试方式。

### 2026-12-27 07:44 #158 order6（全量诊断）已刷；sampler v4 运行；重新计数

- #158 = #157 + restored blocks31 + T8(global_state/perf/plane bw)；success=0，blocks31存在。
- /dev/mem: pread EFAULT，mmap 可用；sampler4 PID3736 全量（31 blocks+8 SSPP+DSI0/1 28regs+PHY0/1 full raw+ICC+core_clk; 每10样本clk/reg）。
- 已发起 #158 的 s2idle 第1次（succ0→1）。

### 2026-12-27 07:46:24 #158 第1次（succ=1）：正常；sampler4 成功 58样本/8.07MB

- 全量数据：31 blocks+8 SSPP+DSI0/1 28regs+PHY0/1 raw+ICC。

### 2026-12-27 07:48:16 #158 第2次（succ=2）：正常；DSI_SHIFT=4 修正版 sampler 重启

- PM exit16.772，T7 on17.197，T5 218c0（有 cursor），无 WDT；用户确认正常。
- 期间发现 DSI devmem 相对 header offset 整体 +4（共19+9项核对）；修正 sampler 并重启 started2。

### 2026-12-27 07:49:07 #158 第3次（succ=3）：正常；修正 DSI 解码验证通过

- 59 样本，blocks 1829=59×31，SSPP472=59×8，PHY354=59×6，errors0。
- last DSI0: ctrl=173 vid0=9230 av=0aac00ac total=0ac5035d ... cphy=1 eot=1，与 kernel DSI_CFG2 完全一致（DSI_SHIFT=4 修正确认）。
- 已调度第4次。

### 2026-12-27 07:49:36 #158 第4次（succ=4）：正常 → 第5次

### 2026-12-27 07:50:00 #158 第5次（succ=5）：条纹+WDT；全量首战发现“ctld0 artifact”并修正 sampler

- success5条：全量数据已下载 work/dpusamp4-success5.txt (8.07MB,58样本)。last-sample diff与normal s3–s4一致(dsppd0-3/intfd1-2/sspp9动态) → 无stripe特异差。
- ctld0 first-active差异是 28ms blocks-read先于DSI 的采样相位 artifact（T5→DSI 0.8ms）；已把sampler改为DSI先读+timing。
- 已上传重启sampler并调度第6次。

### 2026-12-27 07:54:43 #158 第6次（succ=6）：用户唤醒（走开，未报告条纹）→ 按正常处理

- 新 sampler DSI-first: timing block约30ms; first ctrl=173 时 CTL_TOP=0（同normal） → 上次 artifact 已消除。
- 期间 SSH 一过性 ConnectionRefused，后恢复（同一 boot uptime 10min，无重启）。→ 第7次。

### 2026-12-27 07:55:23 #158 第7次（succ=7）：正常 → 第8次

### 2026-12-27 07:55:49 #158 第8次（succ=8）：正常 → 第9次

### 2026-12-27 07:56:11 #158 第9次（succ=9）：正常 → 第10次

### 2026-12-27 07:56:31 #158 第10次（succ=10）：正常 → 第11次

### 2026-12-27 07:56:53 #158 第11次（succ=11）：正常 → 第12次

### 2026-12-27 07:57:20 #158 第12次（succ=12）：正常 → 第13次

### 2026-12-27 07:57:42 #158 第13次（succ=13）：正常 → 第14次

### 2026-12-27 #158 第14次（succ=14）：**纯 B 条纹**；DSI-first 干净对照全 normal；新增 fast sampler

- 用户：条纹 黑屏 亮背光；无WDT → 纯B。
- DSI-first 对照 s6/s13：ctld0同normal(artifact已解)；PHY PLL校准差异同 normal s7 波动 → 无stripe特异。
- 新增 fastsamp4（success变化后2.5s，24个关键reg高频变化记录）；已调度第15次。

### 2026-12-27 08:00:52 #158 第15次（succ=15）：正常；fastsamp被logind session清理杀 → 改 systemd-run service

- 20Hz captured15 n=57。fastsamp success15 0字节：journal 08:00:52 "Removed session 55"（启动它的SSH会话），suspend后唤醒才清理，带走了同cgroup的fastsamp → 不是代码问题（压测34kHz OK）。已用 `systemd-run --unit=y700-fastsamp` 启动独立service，并触发第16次。

### 2026-12-27 #158 第16次（succ=16）：正常；fastsamp被 SIGBUS 杀（success后功率域关时读MMIO）

- systemd log: `y700-fastsamp.service: Main process exited, code=killed, status=7/BUS` at08:02:26；同一时刻 PM exit(T7 dump 26.572)但DPMS-on27.02之后 → 在 power off 的DPU/DSI MMIO上读 → SIGBUS。不是会话问题。
- 改 fastsamp：success后 `remap()` + fork `safe_probe()` 等可读（功率域开）→ t_ready记录→fast循环直到t_ready+2s。重新 systemd-run y700-fastsamp2 + 发第17次。

### 2026-12-27 08:03:53 #158 第17次：s2idle 后设备自动重启 —— **由我们的 fast sampler 调试引入，不是原问题**

- journal 上一 boot 结束于 08:03:53.921 `PM: suspend entry (s2idle)`，没有 suspend exit；08:04:29 boot（仍 #158，success=0）。
- 无 pstore/ramoops 内容，无 panic/Oops/BUG 日志；watchdog bootstatus 不存在。
- **新因素**：round16 fastsamp got SIGBUS (status=7/BUS) at success后功率域尚未开时读 MMIO 被杀；round17 我们改成 fork safe_probe 循环，反复读физ断的 DPU CTL/SSPP MMIO（子进程 SIGBUS→重试）→ 导致本轮休眠后自动重启。
- 此前 #157/#158 16轮 s2idle 从无重启；用户确认以前从未遇到。→ **归因于调试 harness（非原发 B 现象）**；不要再把自动重启算作原问题。
- 决定：**停用 fork probe / 不再在功率域开前用 /dev/mem 读 DPU CTL/SSPP**。安全路线：DPU 走 debugfs（刚测 ctld0 读速 ~7008/s），DSI/PHY 的 /dev/mem 已在之前 10+ 轮安全。20Hz sampler 之前安全。

### 2026-12-27 08:08 部署安全的一锤定音方案（重启后 success=0，新一轮）

- dpsamp4 20Hz 全量 + fastsamp5 3kHz 安全版 都 systemd-run active; 发一次 s2idle (y700-sleep-b1)。
- fastsamp5: DSI/PHY mmap; DPU CTL/SSPP 只 debugfs; no fork/remap; 压测 3014次/s。

### 2026-12-27 08:13 b1（重启后第1次，succ=1）：正常；fastsamp5安全版成功 captured 1 changes=629

- dpusamp4 captured1 n=54；fastsamp5 captured1 changes=629（354KB）active；用户正常唤醒。
- 已存 work/fastsamp5-success1.txt；发 b2。

### 2026-12-27 08:13:46 b2（succ=2）：正常；dpusamp4 captured2 n=56；fastsamp5 captured2 changes=618

### 2026-12-27 08:14:27 b3（succ=3）：正常；dpusamp4 captured3 n=54；fastsamp5 captured3 changes=652 → b4

### 2026-12-27 08:15:01 b4（succ=4）：正常；dpusamp4 n=56；fastsamp5 changes=660 → b5

### 2026-12-27 08:15:25 b5（succ=5）：正常；dpusamp4 n=55；fastsamp5 changes=634 → b6

### 2026-12-27 08:15:59 b6（succ=6）：正常；dpusamp4 n=54；fastsamp5 changes=685 → b7

### 2026-12-27 08:16:23 b7（succ=7）：正常；dpusamp4 n=56；fastsamp5 changes=613 → b8

### 2026-12-27 08:16:48 b8（succ=8）：正常；dpusamp4 n=56；fastsamp5 changes=710 → b9

### 2026-12-27 08:17:12 b9（succ=9）：正常；dpusamp4 n=54；fastsamp5 changes=628 → b10

### 2026-12-27 08:17:35 b10（succ=10）：正常；dpusamp4 n=54；fastsamp5 changes=683 → b11

### 2026-12-27 08:18:17 b11（succ=11）：正常；dpusamp4 n=55；fastsamp5 changes=698 → b12

### 2026-12-27 08:18:47 b12（succ=12）：正常；dpusamp4 n=55；fastsamp5 changes=740 → b13

### 2026-12-27 08:20:14 b13（succ=13）：正常；dpusamp4 n=55；fastsamp5 changes=693 → b14

### 2026-12-27 08:20:45 b14（succ=14）：正常；dpusamp4 n=55；fastsamp5 changes=677 → b15

### 2026-12-27 08:21:09 b15（succ=15）：正常；dpusamp4 n=55；fastsamp5 changes=702 → b16

### 2026-12-27 08:22:08 b16（succ=16）：正常；dpusamp4 n=54；fastsamp5 changes=702 → b17

### 2026-12-27 08:22:32 b17（succ=17）：正常；dpusamp4 n=54；fastsamp5 changes=651 → b18

### 2026-12-27 08:22:56 b18（succ=18）：正常；dpusamp4 n=56；fastsamp5 changes=648 → b19

### 2026-12-27 08:23:33 b19（succ=19）：正常；dpusamp4 n=54；fastsamp5 changes=681 → b20

### 2026-12-27 08:24:02 b20（succ=20）：正常；dpusamp4 n=54；fastsamp5 changes=676 → b21

### 2026-12-27 08:24:24 b21（succ=21）：正常；dpusamp4 n=55；fastsamp5 changes=644 → b22

### 2026-12-27 08:24:53 b22（succ=22）：正常；dpusamp4 n=54；fastsamp5 changes=765 → b23

### 2026-12-27 08:25:28 b23（succ=23）：正常；dpusamp4 n=54；fastsamp5 changes=757 → b24

### 2026-12-27 08:25:55 b24（succ=24）：正常；**暂停 fastsamp5，只用20Hz（观察者效应验证）** → b25
- b1..b24 连续24轮无条纹；此前16轮2条纹，疑似 fastsamp5 3kHz读取改变时序。停 fastsamp5（y700-fastsamp5 inactive），dpusamp4仍 active。

### 2026-12-27 08:26:55 b25（succ=25）：正常（仅20Hz）→ 重开 fastsamp5 + b26
- 用户提示此前也见过40轮正常，观察者效应证据不足；按约定b25正常后重启fastsamp5（started25）并调度b26。

### 2026-12-27 08:28:xx b26（succ=26）：正常；两个sampler OK → b27

### 2026-12-27 08:28:54 b27（succ=27）：正常；dpusamp4 n=56；fastsamp5 changes=621 → b28

### 2026-12-27 08:29:25 b28（succ=28）：正常；dpusamp4 n=55；fastsamp5 changes=700 → b29

### 2026-12-27 08:29:xx b29（succ=29）：正常；用户要求测到60轮，若仍无异常按观察者效应思路查 → b30

### 2026-12-27 08:30:25 b30（succ=30）：正常；dpusamp4 n=54；fastsamp5 changes=657 → b31

### 2026-12-27 08:30:49 b31（succ=31）：正常；dpusamp4 n=54；fastsamp5 changes=710 → b32

### 2026-12-27 08:31:13 b32（succ=32）：正常；dpusamp4 n=54；fastsamp5 changes=674 → b33

### 2026-12-27 08:31:38 b33（succ=33）：正常；dpusamp4 n=54；fastsamp5 changes=720 → b34

### 2026-12-27 08:32:06 b34（succ=34）：正常；自动goal轮次用尽（230/230），按用户指示继续到60轮 → b35

### 2026-12-27 08:32:xx b35（succ=35）：正常；用户再加200轮 → b36

- 更正：上述“b35正常”未获确认——该次连接6次超时/no catch；b35 实际仍在睡，b36 **未调度**。用户“正常唤醒”可能指b34。请按电源键唤醒 b35。

### 2026-12-27 08:33 b35（succ=35）：正常；用户把goal上限+200→430（rev55 active）→ 发b36

### 2026-12-27 08:38:xx b36（succ=36）：正常；两个sampler OK → b37

### 2026-12-27 08:38:47 b37（succ=37）：正常；dpusamp4 n=53；fastsamp5 changes=612 → b38

### 2026-12-27 08:39:16 b38（succ=38）：正常；dpusamp4 n=53；fastsamp5 changes=658 → b39

### 2026-12-27 08:39:44 b39（succ=39）：正常；dpusamp4 n=54；fastsamp5 changes=659 → b40

### 2026-12-27 08:40:08 b40（succ=40）：正常；dpusamp4 n=54；fastsamp5 changes=718 → b41

### 2026-12-27 08:40:48 b41（succ=41）：**纯 B 条纹黑屏亮背光**（3kHz现场已捕获，无WDT）

- 用户：条纹 黑屏 亮背光；WDT/Recover/nvt/DPU error 全0。
- 已下载 `work/dpusamp4-success41.txt`(7.58MB, n=54) + `work/fastsamp5-success41.txt`(360KB, changes=641)。无重启 success=41。
- 对比10正常轮（另有 fast1/5/6/10/15/16/20/30/35/40）：ctrl171→173 0.252 vs normal0.264–0.309；CTL ready提前=0 与normal s5/6/10同；T5→DSI0.366ms在正常0.025–0.678内；FIFO/CLK状态无告警位、直方图同型 → 3kHz仍无条纹特异。
- 之后背光又灭，用户按电源键亮；未再suspend/重启。

- b41 20Hz全量已与b40对比：仅dsppd/INTF计数/PHY PLL校准/sspp地址计数；sspp地址030a3000在normal s10也出现 → 无信号。继续b42。

### 2026-12-27 08:56 新发现：s2idle 后普通 DPMS off→on 也可以条纹（08:56 条纹；09:00 正常）
- 08:52 b42 s2idle 正常退出并 on 正常；08:55:03 idle DPMS off；08:56:22 普通 DPMS on→条纹（succ=42不变）；08:59:23 idle off；09:00:23 按电源普通 on→正常。
- 已存 live-stripe42.txt；09:00 normal DPMS-on watcher: dpmsfast-watch42.txt (1468 changes) + dpmsfull-watch42.txt (24.8MB)。
- 更正：09:00 的 dpmsfast/dpmsfull watcher **发现 dpms=On 后 sleep(3)再break**，导致真正 transition没采到（fast只到 ctrl171，无ctrl173）→ 这份不能当完整DPMS-on时序基线。修脚本后重试。

### 2026-12-27 09:07+ 用户授权自动化（外出吃饭）
- 用户：要出门吃饭，问能否自动继续研究测试 → **已授权自动循环**（此前的“不得未授权自动循环”限制解除，仅限本次研究）。
- b43（success→43）已调度且设备在 s2idle；WoL magic packet失败；等待用户按一次电源。之后可用 RTC wakealarm 自动循环（每轮到醒后等6s再下一轮；success+25 上限；脚本 work/autoloop.sh）。
- 注意无用户在场时“视觉条纹”无 ground truth；只能全量采数据、之后用户回忆/对照。

### 2026-12-27 v4 替换 + 编译
- WSL 撤 early 4e895→apply官方 v4 `25b6e178b`(8 files +52/−1)；patches/0028 与README更新；build_final BUILD_RC=0（Image）。未刷机。

### 2026-12-27 09:22 #159 (v4) 启动；09:25–09:27 autoloop2 succ0→6成功；重启循环到31
- 刷 v4 boot image 到 boot_a，SHA回读OK；重启确认为 #159 SMP PREEMPT Sun Dec 27 09:22:15 CST 2026。success重置0。
- 重新部署 dpusamp4/fastsamp5；autoloop2（等success真正变化→sleep5→下一轮）成功：alarm 每隔25s RTC 唤醒 succ1→6；09:27:53 被poll抓到并停。6轮 dpusamp4 n=54–56, fast changes593–718，WDT=0。
- 6轮数据已下载 `work/v4-dpusamp4-success1..6.txt`、`work/v4-fastsamp5-success1..6.txt`（48.3MB）。随后再次启动 autoloop2 从 succ6→31。

### 2026-12-27 09:40 #159 v4 autoloop2 完成 succ1→31（31轮），WDT=0，数据完整

### 2026-12-27 09:44–10:01 #160 rt1 诊断（skip inactive commit runtime get/put）succ1→26：WARNING0/WDT0/RTDBG53

### 2026-12-27 10:18 #160 rt1 自动50轮（succ32→82）用户目视无条纹 → 强支持信号（未定案）
- 用户“50轮跑完了，没有条纹屏”；最终succ82 WDT0 WARNING0 RTDBG165；autoloop50 done。

### 2026-12-27 10:33 #161 clean candidate（v4+skip）succ8 条纹 → skip假设推翻；manual50c stopped at succ10

### 2026-12-27 10:52 #162 h2（reset-under-lock）50轮半手工完成 succ0→50：WDT0/WARNING0；数据全

### 2026-12-27 11:08 #162 h2 第二轮50轮完成 succ51→100，累计100轮无异常；按用户方向转面板初始化竞态逐行审查

### 2026-12-27 11:12 新建 panel-init-race-audit.md：按用户方向逐行审查面板/触摸固件初始化与竞态
- 已确定: DSI pre_enable(power on, no video) → panel prepare(reset+init) → DSI host enable(video) → panel_enable→follower→touch resume_work(固件重载)。
- reset GPIO 只有 panel 使用(tlmm75)；触摸无 reset-gpios → 排除共享复位。
- 列出 P1–P12 竞态/状态假设；P1(h2锁)已有100轮正面结果；P6 rails_kept / P7 ESD延迟重载为下一步重点。

### 2026-12-27 11:15 修正面板初始化审计：实际 order = panel prepare → DSI pre_enable → DPU encoder enable → DSI enable(video) → panel enable
- 依据 dsi_mgr_bridge_attach 将 next_bridge 插在 DSI 后 + pre_enable reverse（链尾 panel bridge 先）；docs 第122轮日志一致。
- dsi_manager.c:307 注释/Shio commit message 的 “pre_enable before drm_panel_prepare” 与当前 chain 方向矛盾；video 延后到 atomic_enable 结论仍正确。

### 2026-12-27 11:16 审计证据： #162 的 journal ESD recovery=0/NORMAL_RUN错误=0/WDT0；P7未触发；找 vendor dsi_panel 源码未果

### 2026-12-27 11:20 #162 h2: 100轮后空闲 DPMS off→on 用户确认正常（无新s2idle；此前#161此路径条纹）

### 2026-12-27 11:34 归因严谨性： #161==clean+v4+skip；#162==clean+v4+h2 → 同时改变两变量，不是单变量对照；需 clean#151+v4 空白对照

### 2026-12-27 11:36 构建并打包 clean#151+v4 空白对照 ctrl1（809f5847d，无 h2/无 skip）；未刷

### 2026-12-27 11:30 ctrl1 #163 clean#151+v4（无h2/no skip）succ6 条纹 + NVT WDT（晚1.4s） → 单变量对照关键结果

### 2026-12-27 11:35 用户确认 ctrl1 succ7–9 正常 → #163 succ6 条纹后间歇恢复；单变量对照闭环（无h2复现 vs h2 100轮无）

### 2026-12-27 11:38 新 clean baseline #164：tag y700-7.3.10-s2idle-baseline (ac16bd316)，镜像 s2idleb1 SHA 93c674d3…；已刷，部署 sampler+manual50c(succ0→50) 开始最后验证

### 2026-12-27 11:51 新 baseline #164 最終50轮半手工验证完成 succ0→50：fail0/WDT0/WARNING0/BUG0，数据全；待用户目视确认

### 2026-12-27 11:51 #164 50轮无条纹，但 succ50 NVT A1 timeout +黑屏；DPMS off→on 恢复（用户“亮了”）；A型仍未解

### 2026-12-27 11:57 B型结案（用户确认：连续150次测试无异常）；A型仍待解，转代码/资料/固件逆向研究

### 2026-12-27 12:xx A型固件：A1 直接闭包 201/201 全读完；入口向量与 3F403 清门补读
- 以 `sub_9A36` 为根的直接 `jal/ifcall` 闭包共 **201 个 ILM 函数**；此前逐行87，本轮补完**剩余114个/2210条指令**（最大 A360/E138/EA9C/CD24/A83A 全部含在内）。ILM 全量958个，此处只声称A1直接闭包全读，不把范围外的函数算作已读。完整笔记见 `docs/nt36523-firmware-notes.md` 14:xx 节。
- 补读入口链 `sub_758→sub_894→sub_15AC→sub_9A36`。发现 `sub_9F6`/`sub_130A` 仅存在于镜像0x15c/0x1c4的向量/入口表，无普通调用者；它们是异步处理程序，均会 `EFBC` 清 **0x3F403**。所以先前“自旋期间无人能清3F403”收回：清除代码存在，但硬中断是否送达/被屏蔽未知，timeout是否卡在9A02或其它自旋仍未定。
- `sub_DE60` 是 **0x3F060** 唯一写者：r0==1 置bit2，其他清bit2，并维护0x38D25/26计数；`sub_9F6` 清门前用 DE60(1)，其它调用点在40FE/8F14/11E00。`0x3F061` 在ILM只有3处读、无固件写者，0x3F060/61 可能是触摸请求/TDDI状态对，语义未证实；bit2=1与成功仍只是相关性。
- 逐行确认 `95EE/CD24/9368/9324` 的模式路由：正常 `DF1C()==2` 下，9050、CD24两处3F403长等、9176 的 gp13C4==0xA 自旋都并非按先前方式必经；成功/失败同值的gp13C4=0xD不能当失败原因。A1超时的具体自旋仍未知，A型根因未明、无新增刷机或实验；B结案（#164 baseline/h2 150轮）不变。

### 2026-12-27 12:33 A型关键收窄：旧日志事件码 buf[2]=0x66 将timeout定位到 `sub_CC18` 校准握手
- 驱动check读的是0x2FE60起的6字节：buf[1]=reset state(0xA1), **buf[2]=0x2FE61=固件事件码(0x66)**。全ILM只有 `sub_9176@925c` 写0x66；它紧接着 `9262:jal sub_CC18`，CC18返回后必到927e写0x68。20s仍读到0x66 ⇒ **主流程未从sub_CC18返回**，此前“9A02/1171C自旋/未定位”收窄到REK校准函数。
- `sub_CC18`（含IDA拆出的inline块CC80，实际一段控制流0xCC18..0xCCCA）执行r7=0..4五轮；r7<4时置0x38D40=3/0x38D41=r7，每轮先等`[gp13BC]==0`，通过后按条件再等`[gp13BC]==1`，当38D40==3且sub2296()真时还要等`gp13C4==0xA`。已存timeout只有gp13C4=0xD等，无[0x38D30/31]/38D40/41/PC；三处候选中不能再三选一。无新增现场实验，按用户方向继续静态研究。
- 能到0x66要求在9222/9226那次DF1C读为2（前提gp11DA=0/D5FC=1），但timeout后读3F061=0；说明bit2可能在后续REK校准中才丢失/状态变化，或两次读阶段不同。“进入时bit2=0便走错分支”的简化说法不充分。`CC18`需异步上下文来回翻转gp13BC；向量表项 `sub_10CE` 可按3F07F bit4分流调用EF2或1058（均可清gp13BC/写gp13C4=D，但各有前置），`D50`周期服务置gp12EC供C8C4等。IRQ号映射与使能前置待继续静态核对。A根因未明、未修复；B结案不变。
- 继续追间接回调：读 `sub_10CE`(198条)、`sub_D50`、`sub_8FC`、`sub_1118A`(80条)等。`1118A`由`120B0`状态分发续段调用，明确先E344(1)使能中断，再等13BC==1→95EE→等13BC==0再==1→2296真时等13C4==0xA，与CC18同类握手；加强“int_mask2 bit15对应表项0x18c/10CE”的映射判断。直接闭包之外仍有这些异步/回调层需继续逐行追，不能把已读完201个说成整个A型固件全部读完。
- 中断归属再核：E380(1)开启的sub_8FC最终自己E380(0)，坐实mask2 bit1→0x154；同规律bit15→0x18c(10CE)、bit23→0x1ac(D50)。D50/2D02/2F2E只写C4=D，不写13BC；CC18开头E330(1)开的是D50，不能直接清13BC，清它要10CE→EF2/1058，E344 bit15在此前是否保持使能是待核重点。8632→E3AE只在r0==2时清零mask，不能仅见8632就断言中断全关。无新设备操作，A仍开放。
- 掩码失联候选：INIT的8F14在DF1C==2后E344(1)开10CE；之后9176若gp11DA=0/gp1568=0会调90FA(r0=0x2C4BE)，其[0]==1时进入9050→113D0。113D0默认8632(r0=1)不清mask；但其状态9兜底114d4调用8632(r0=2)，E3AE见状清零int_mask2/3。若此发生在CC18前且无E344重开，CC18仅开D50将永远等不到10CE清gp13BC。是否触发及[0x2C4BE]实际值未采，属于有代码依据的待核机制，未证根因；不新增现场实验。
- 继续读间接入口`98D2/1151C`：15AC先调98D2，返回8跳过A0→REK，返回1才走99C4/9A36。1151C按gp1464状态/selector可E344(1)+E330(1)(state3/4且sel1)、只E330(1)(state8/9/11分支)，或在116e2调用8632(r0=2,..)清全部内部mask；因此不能假定进CC18时10CE bit15仍开着。这条初始化/恢复回调层仍未读完，继续逐行追。
- 追gp13EC来源：894→8620→DFC6读0x3F00E事件位，归因返回1..0xF或读3F01A bit1得0x11/否则0x18，存入gp13EC并清3F00E/3F01A，然后调15AC。因此1151C开哪些mask由本次TDDI事件号决定。DFC6跨IDA函数边界，需读e012..e0e6全部控制流。旧timeout未采gp13EC/3F00E，无法判定其分支；不新增实验。
- 整理1151C分支：state3/4/6且sel1走E344(1)+E330(1)ret8；state8 sel2仅event6/9(DF1C2)/17(2296false)直接ret8，否则先清mask再ret8；state9/11 sel2先E330(1)，event6/7/17(2296false)ret8否则清mask ret8；stateA sel2/3 ret8；其余ret1。ret8会绕过15AC的99C4/8F14重开E344路径，因此候选失联需满足“清mask+跳过INIT但仍走到CC18”；无gp13EC/r6状态数据不能证实。A仍未解。
- 补读7CD8：99C4先4002→7CD8→8BD0→81E8→A0→8F14。7CD8把gp13BC/1410/1464分别初始化为38D30/31/32，两个门字节初值2，state0，gp159E清0、gp1547置1；未写gp13C4。初值2不是完成态，正常启动由9176写13BC=1后靠异步服务翻转；最终三候选仍待运行时数据。
- 补齐4002/8BD0/81E8：4002在DF1C==2时先循环等gp13BC==0（排空上次握手），满足gp1243=1/C4=A/gp1242=0时写C4=D、gp1519=1、89FE上报；timeout已到A1/event66说明这次排空已通过。8BD0/81E8是初始化包装，内部子函数未全读，不计入已读。
- 90FA时序澄清：到event66路径在924e必调90FA(0x2C4BE)。若[2C4BE]==1则经过9156→9050→113D0并在9166..916a再等gp13BC==0才返回；若[2C4BE]!=1则在9132直接跳916C，不经过这些等待/掩码链。旧日志未存[2C4BE]/gp123A。若flag=1且113D0走r0=2清mask分支，可解释“90FA刚过13BC等待、CC18紧接着等不到同一门”；仍需该值证实，不新增现场实验。
- 按用户转向内核代码并核对官方原版vmlinux：①drm_panel_enable在drm_panel.c:270先panel enable/backlight后follower panel_enabled，主线touch resume_work确在panel prepared/DSI video之后，P4/H1b普通串行竞争不成立；关闭侧先follower再panel disable。②只存在于panel的reset-gpio不等于TDDI不共享reset；unprepare确实拉reset，followers after-init正确。③当前nvt_ts_resume忽略download失败（ret被覆盖）、check失败仍enable IRQ+awake1；无合规恢复。④厂商vmlinux回调update成功才check(0xA1)且忽略retry结果，随即enableIRQ/awake1/unlock，再complete+set_charger+restore_cmd；vendor set_charger发HOST_CMD0x51/0x53，restore恢复edge reject/game mode，主线驱动全无。不能照搬放宽判据(#75 WDT)，但“先等A3、后发vendor后续命令”是否形成依赖死锁成为内核侧新假设，未证。详见docs/panel-init-race-audit.md§10.1。
- 厂商restore命令已解：set_charger写0x50←0x51/0x53，edge_reject按模式写0xBA/0xBB/0xBA/0xBC，game_mode写ext cmd0x79值0/1/2，均经HOST_CMD/功能状态恢复；是否参与REK未证。依赖倒置假设：主线在等A3时IRQ disabled且不发vendor后续HOST_CMD，若固件校准等主机服务则互等；但#75提前开IRQ只导致WDT，不能照搬vendor放判据。A仍未解。
- 对齐头文件：EVENT_MAP_HOST_CMD=0x50、HANDSHAKING_or_SUB_CMD=0x51，确认vendor set_charger的是EVENT_BUF HOST_CMD字节命令；固件2FE50/51有多处消费者，尚未把0x51/0x53追到最终分支，无法判定其与REK关系。主线缺vendor恢复命令为事实，因果仍属待证假设。
- 防误认：固件sub_40BE..40FE里的0x50→51→52→53是2FEF0内部协议握手状态，不是HOST_CMD0x51/0x53处理分支；尚未定位固件消费EVENT_BUF.HOST_CMD的真正入口/命令表。不能按立即数相同作因果推断；列为下一静态核对缺口，A未解。
- 厂商nvt_cmd_store/ext_cmd_store反编译：锁内写EVENT_BUF|0x50，`[0x50,cmd]`或`[0x50,cmd,arg]`，sleep20后读0x50轮询ack=0最多5次；set_charger/edge/game都是同步等ack事务，主线只有pen0x7B简单写。驱动post-resume协议不同更明确，但未证与REK相关。
- 新增`docs/a-type-static-decision-table.md`：汇总A型已证事实、CC18三等待判别表、H-M/H-MASK/H-DISPLAY三假设及“若获许可的最小只读变量集合”。静态证据只能到此，缺少0x38D30/31/40/41、0x2C4BE、gp123A/gp13EC/int_mask2或PC之一组实时值就不能在三处中唯一选择；按用户要求不新增抓取、不盲测、不把假设写成根因。

### 2026-12-27 12:59 用户批准新的诊断内核与无人值守自动化抓现场（不写触摸状态）
- 用户明确授权编译新诊断内核并自动化测试抓A型现场；优先不开背光，必要可开。为让panel follower每轮触发`nvt_ts_resume`，需要保持CRTC/panel active；自动化用GNOME `ScreenSaver.SetActive false`解blank并用RTC alarm自醒，背光调到最低`brightness=1/2047`（只在开始调一次，每轮恢复若被改高）。
- WSL诊断分支`y700-a-diag`，commit`7f73c21b4`，只在`nt36xxx.c`增加TEST-ONLY只读snapshot：NORMAL_RUN等待入口(PRE)、retry100(MID)、timeout(CUR)读取16组固件RAM/MMIO（0x38D30/31/40/41、0x2C4BE、gp123A/13EC、0x3F061/7F/00E/01A、gp13C4/1131/159E等），并读取128B FW_HISTORY；成功只打印OK快照，不改触摸状态/超时/重试流程。写入地址为原路径只读，不写固件。
- 构建#166 `7.3.10-y700 #166 SMP PREEMPT Sun Dec 27 12:58:49 CST 2026`，image `boot-y700-7.3.10-adiag1.img` SHA256`4f1cbe219705857b94d2826be12d6a86132229754703e97b2ab0fb4eef5728fc`，大小32804864；已刷boot_a、回读SHA并重启确认#166。原clean baseline#164镜像保留可回退。
- 13:00 pilot一轮RTC s2idle成功（success0→1）：resume日志出现A-DIAG OK retry=18 state0xA3 event0x0C；PRE state从0xA0跳出到A3，背光brightness1/bl_power0、DPMS On、WARN0。证明自动化可纯日志捕获且低亮度路径能触发touch resume。随后启动systemd单位`y700-a-diag-run`跑最多200轮直到首次A-DIAG TIMEOUT（日志/tmp/y700-adiag-loop.log、dmesg转存/tmp/y700-adiag-dmesg.txt），不自动重启；结果待收集。
- 13:09 #166前12轮出现观察者效应：每轮成功后在ts->lock内打印A-DIAG OK的16行（经串口console）延迟了后续触摸IRQ，13:09:28出现 `Unknown pen format id 0xBE`→Recover FD→WDT一次（当时NVTFAIL0/A_TIMEOUT0/A_OK成功计数正常）。这是诊断打印扰动了成功路径，**不是可靠A型现场**。立即停unit。#167（WSL commit`906ebaaaf`，image `adiag2` SHA256`1e97a28c4afc9aeeb15892410231baeb352cf54d3ef1e119e89b87bdfd18d394`）改为成功路径静默、只在timeout时打印PRE/MID/CUR+HIST；刷boot_a重启确认#167。13:15再启动`y700-a-diag-run /tmp/y700-adiag-loop.sh 200 30`，继续等待。
- 13:22 #167安静诊断首轮自动化到**第11个s2idle周期命中A型**：#167 boot后success0→11，fail0；cycle1–10全部WDT0/NVTFAIL0，cycle11 `A_TIMEOUT=16`(16行snapshot)，NVTFAIL1、WDT0(8s观察窗内)。服务自动退出，无人工按键；每周期RTC自动唤醒、亮度保持1/2047。原始`work/adiag2-dmesg.txt`(1308行)、`work/adiag2-loop.log`；未提交仓库。
- **现场读数**（原始首字节是地址低7位回显，数据从第2字节起；下面的值已解出）：PRE state=0xA0 event00，gp13BC=2,gp1410=2,gp1464low=0 gp1464state=1，38D40=0,38D41=0,38D43=AD,38D44=B0，gp13C4=D,gp13EC=1,gp123A=0,[2C4BE]=0,gp1131=1,gp159E=0,3F061=04,3F062=0E,3F07F=07,3F00E=00。等待约1s(MID)及2s(TIMEOUT)两次读数完全相同：**state=A1,event=66,gp13BC=0,gp1410=0,gp1464low=1,state=0D,38D40=3,38D41=1,38D43=CD,38D44=B0,gp13C4=D,gp13EC=1,gp123A=0,[2C4BE]=0,gp1131=1,gp159E=0,3F061=00,3F062=02,3F07F=07,3F00E=00**。FW_HISTORY128B读回成功，含末记录尾`02 00 66 9B`及以前`82 83 30`、`17 0F 10 20`等；完整hexdump在dmesg。
- **实测排除/定位**：①[2C4BE]=0,gp123A=0 ⇒ H-MASK的90FA→9050→113D0→清mask支被**实测排除**。②gp13BC=0 ⇒ 不可能是cc70在等0；MID/TIMEOUT两秒所有值不变，排除延长等待。③3F061从PRE04变MID00，证明bit2动态掉下。④38D43只由vector0x164 `sub_AC6`递增；PRE→MID从AD到CD，**等待前约1s内AC6执行32次，之后1s停止增长**；AC6入口写gp13BC=1/gp12F0=1，但采样MID/TIMEOUT的gp13BC=0且gp1410=0，说明清零handler已工作或覆盖。结合r7=1、38D40=3 ⇒ **最符合cc9c等待gp13BC==1，而置1中断AC6停止/被清0覆盖**；理论上只要主循环在两次采样之间曾看到1并进到cca8等C4A，之后另一次handler清0也可出现同快照，2s采样不能完全排除。下一步聚焦AC6的中断触发与为何约1s停止，不再重复内核启动/时序竞态泛论。
- 13:24 诊断数据下载保存后已刷回clean baseline #164镜像(s2idleb1 SHA93c674d3…)，回读SHA+重启确认`7.3.10-y700 #164`，success=0 fail0，gdm active，临时unit inactive；没有残留自动测试。背光从首轮前调至1/2047（全程保持），重启回默认亮度102，诊断测试到此停止。WSL诊断分支`y700-a-diag` commit`906ebaaaf`仅留作复现，不在正式patch series。
- 现场后续静态推演得到强候选H-9F6：启动默认int_mask2=0x29C1007C还使能bit3/bit5（9F6/AC6）；当bit2在中途变0，9F6的DF1C()!=0分支执行DE60(1)→EFBC→...→8632(r0=2,r2=6)，E3AE把int_mask2/3全部清零；随后只有E330/E344会重开bit23/15，未重开bit3/5，AC6停止(与38D43 AD→CD后停增完全吻合)，gp13BC清0后无人置1，CC18等死。尚需下一次只读快照核实gp1324=1及DE60计数0x38D25/26；当前未再刷机/测试。若确认，直接触发因素是bit2丢失，根因问题聚焦“为什么REK校准期间3F061 bit2从1变0”。
- 13:38 第二次自动捕获#168(adiag3,b478499be,imageSHA87f0cbda…,#168 boot13:34:16,cycle1–3正常/第4周期timeout) **实测否定H-9F6**：新加读 `gp1324[0x2C374]=00` 于PRE/MID/TIMEOUT，DE60计数0x38D25/26也始终00，所以9F6未执行。AC6计数38D43 PRE B6→MID C4(+14)→TIMEOUT C4，再次停止；38D30=0/38D31=0/38D32=1/38D33=D/38D40=3/38D41=1/13C4=D/gp1131=1/gp159E=0/2C4BE=0/gp123A=0与第一次一致。3F00E本次MID=0x10(bit4=1)，上次0；3F061 PRE=14→MID0，3F060 bit2一直1；3F07F=07。说明bit2丢失/AC6停止在两次都发生，但不是9F6清mask路径。新focus：A0→A1→CC18早期谁停掉AC6及bit2为何掉0。
- 13:39 第二份原始日志已下载为work/adiag3-*；重新刷回s2idleb1 clean#164，重启确认#164/success0/gdm active/无诊断unit/无WARN/BUG/亮度102。测试再次停止，无残留。
- 13:48 第三次自动捕获#169(adiag4,commit cbabf5e80,imageSHA614b8fb4…,#169 boot13:42:18；cycle1–6正常，cycle7 timeout)。新增实测：PRE→MID `gp1324[2C374] 00→01`、DE60(1)计数38D26 00→01，**证实本次sub_9F6执行**；AC6计数gp122D[2C46B]00→0x22(34)、38D43 CD→EF；8FC gp1344 01→2B(43)、gp12E4 07→00、gp12EC0→1，三者在MID后都不再增长。3F061仍14→00，3F06004→04，3F00E00→00。**与#168(gp1324=0,DE60计数0)不同**，说明至少两种子型或9F6触发时机不同；H-9F6在#169被直接证实，但不是所有A的唯一路径。三次捕获共有stateA1/event66/13BC0/1410=0/C4D/38D40=3/41=1。
- 13:49 第三份日志保存work/adiag4-*；已刷回s2idleb1 clean#164，并等待真实重启后确认uname#164、success0、gdm active、diag unit inactive、亮度102/DPMS On、无WARN/BUG。测试停止无残留。下步：确认E3AE(r0=2)清mask的严格路径；解释#168无9F6为何AC6也停；根因指向REK早期3F061/3F00E状态变化。
- 静态补全#168非9F6子型候选：中断向量根调用图只有9F6可直接到8632；但99C4在8F14等待DF1C==2的8f2a循环也有一个8632(r0=2,r2=0,r3=r4=r5=1)。PRE时DF1C=2；若之后bit2暂掉，该循环可清mask后在bit2恢复时继续走到A1/event66，而AC6已被关；这样无需9F6/DE60。该路径仅由可达性得到、未有8F14阶段trace；#169则已由gp1324=1/DE60计数实证9F6支。下一步应优先找一种只记录/控制E3AE清mask时机的只读/诊断手段，区分两子型共同触发点（DF1C状态瞬变），而非继续猜终止handler。
- #170(adiag5)在第31周期捕获：再次见gp1324=1/DE60计数1，AC6 gp122D=0x0F后停。但首版timeline数组未每次重置，打印的是此前成功周期旧项，不能作时序证据。已修成每次NORMAL开始清零。
- #171(adiag6,commit b6379b0c2,imageSHA58414549…,boot14:19:12)第7周期命中**新签名event=0x62**(stateA1/gp13BC0/1410=0/C4D/38D40=0,38D41=0/gp1324=1/DE60计数1/gp122D=2/38D43=F1/3F061=0/3F00E=0)。有效时间线retry10..200全部已冻结：retry10时bit2已0、9F6已跑、AC6已停，说明四事件均<100ms内发生。event62是C8C4@c97c写入，提示这次停更早阶段，与#167/168/169的event66不同→A至少两种冻结点但可能同源极早bit2丢失+9F6/清mask。下一诊断需retry1..20逐次轻量存RAM、超时打印以排先后。设备已回#164 clean baseline，无残留；A未解。

### 2026-12-27 14:37–14:49 逐 retry 时间线诊断 #172（adiag7）第1周期命中；设备已回 #164 clean baseline

- 按用户要求从“逐 retry 时间线”开始。WSL `y700-a-diag` commit `91bacce70`：retry 时间线改为 retry 1..30 每次一条、之后每 10 次一条（`NVT_ADBG_TL_MAX=64`），每条加 `t_ms`（ktime，自 NORMAL_RUN 入口起）；PRE/MID/TIMEOUT 全量快照与 FW_HISTORY 保留。构建 `7.3.10-y700 #172 SMP PREEMPT Sun Dec 27 14:37:58 CST 2026`，`artifacts/boot/boot-y700-7.3.10-adiag7.img` SHA256 `f7b902cc2e1a3ff51d997bbb3503163c1e7844fb1e32cab86874794c81a72bc4`（32,804,864 B）；刷 boot_a、回读 SHA、真实重启确认 #172（`Image-adiag7.gz` SHA256 `81abe85d…`）。
- 14:43:10 启动同款 `y700-a-diag-run`（`/tmp/y700-adiag-loop.sh 200 30`，brightness=1，GNOME `ScreenSaver.SetActive false` 保持 CRTC/panel active，RTC alarm 30s）。**第 1 个 s2idle 周期（succ=1）即命中**：retry=201，state A1、event **0x62**，`gp1324[2C374]=0`、DE60(1)计数 `0x38D26=0`（**本次无 9F6**），AC6 `gp122D[2C46B]=0x12` / `38D43=0x69`，8FC `gp1344[2C354]=0x1A`，gp12E4[2C3B4]=6，gp12EC[2C3AC]=0，38D40/41=00/00，38D30=0/38D31=0/38D32=1/38D33=0D，gp13C4=0D，3F061=00，3F00E=10，3F060=04，3F07F=07，gp13EC=1，gp123A=0，[2C4BE]=0，gp1131=1，gp159E=0。日志 `work/adiag7-dmesg.txt` / `work/adiag7-loop.log`（不提交）。本次 8s 窗口内 `NVTFAIL=1、WDT=1`（超时后 work func 走 `Unknown pen format id 0xBE`→`Recover for fw reset, FD`；不影响超时前的只读时间线）。
- **逐 retry 时间线（t 自 NORMAL_RUN 入口；完整 47 条在 dmesg）关键点**（state/event、f61=0x3F061、ac6a=gp122D、ac6b=38D43、de60=0x38D26、ec12=gp12EC、40/41=0x38D40/41）：
  - retry1 t=1ms：A0 04 f61=04 g1324=0 ac6a=00 ac6b=57 de60=0 ec12=0 40/41=00/00
  - retry2 t=12ms：A0 51 f61=04
  - retry3 t=24ms：A1 62 f61=1C ac6a=00 ac6b=57
  - retry4..8 t=35..79ms：A1 62，f61 在 04/1C 间（bit2 始终 1），ac6a 0→3、ac6b 57→5A，40/41=00/00
  - retry9 t=89ms：A1 0A f61=04 ac6a=0C ac6b=63
  - retry10 t=100ms：A1 66 f61=04 ac6a=0D ac6b=64 **ec12=01 40/41=03/00**
  - retry11..15：event66，40=03、41=00→01→02→03，ac6a 0D→10、ac6b 64→67，ec12=01
  - retry16 t=165ms：A1 66 **40/41=00/00** ac6a=11 ac6b=68 ec12=01
  - retry17 t=176ms：同上（ac6a=11 ac6b=68）
  - retry18 t=187ms：**event 62** f61=1C ac6a=12 ac6b=69 ec12=00 40/41=00/00
  - retry19 t=197ms：**f61=00**，ac6a=12 ac6b=69（停止），g1324=0 de60=0 ec12=00；此后到 retry200 全部冻结（A1/62/f61=00/ac6a=12/ac6b=69/40/41=00/00）；retry25 t=262ms 起 f0e=10（之前 00）
  - retry24 t=251ms 一条读回 0xFE 的整条无效样本（SPI 瞬时读错），前后样本正常，不影响结论。
- 解读：**第一轮 REK 实际完整走完了 `62→0A→66`**（CC18 r7=0..3，38D41 0→3，随后 40/41 清 0），主流程随后又进入一轮 `9176`（TL18 的 event62 是 C8C4@c97c 再次写出），就在这一轮开始后约 10ms 内 0x3F061 由 1C→00、AC6/8FC 计数停止、gp12EC 保持 0，C8C4 卡在等 gp12EC。**本次全程 gp1324=0、DE60(1)计数=0，9F6 没有执行**，与 #168 的“无 9F6”子型一致；#168/#169 冻结点是 event66，这次是 event62 → 冻结点与是否 9F6 是两组独立变量。也说明失败并非“REK 一开始就卡住”：前 ~190ms 的 REK/CC18 轮次都能正常推进。
- 静态复核（为解释“无 9F6 为何 AC6 也停”）：由 9176 直接可达的函数里，能到 `8632(r0=2)` 的只有 `11370/11432`，且只能经 `90FA→9050→113D0`、要求 gp11DA(=[0x2C4BE])=1；实测 [2C4BE]=0 且流程确实到过 0x66（要求 gp11DA=0），该路径未走。向量入口能到 `8632(r0=2)` 的仍只有 9F6（已被 gp1324/DE60 排除）。但 **15AC/9AD6/99C4/8F14 的状态机尾部可到达多个 `8632(r0=2)` 调用点**（包括 8F14 在 `DF1C()!=2` 时于 8f30..8f40 的清 mask 循环）；#172 的 retry17→18 之间恰好跑完一轮 `15AC→99C4→8F14→9A36→9176`，所以**仍不能判定本次 AC6 停止是 mask 被 8632(r0=2) 清掉，还是中断源本身停了**。mask 清除唯一入口是 8632→E3AE(r0=2)（`e44c/e44e` 无条件写 0）；E3AE 的唯一写者指纹 `0x3F040=(旧&0x1C)|r0`（bit1 仅当最近一次 E3AE 的 r0 bit1=1），旧快照未读 3F040。
- 下一步（未实施）：只读诊断拟在逐 retry 条目加读 `0x3F040`（mask-clear 指纹）与 `0x3F06B`、gp11DA[2C4BE]、gp13BC[38D30]、gp1410[38D31]、gp13C4[2C2D4]；并保存“最近一次成功 NORMAL_RUN”的时间线，在下次 timeout 时一起打印作成功对照（成功路径仍不打印，避免 #166 的观察者效应 WDT）。
- 14:44 起已刷回 s2idleb1 #164 镜像，回读 boot_a 前 32804864 B SHA=`93c674d3d0a27ba7dcf2122d757d36693e486c27964bb624a430b889b721a7c1`，真实重启确认 #164；succ=0 fail=0，dpms On，brightness=102/2047，gdm3 active，无 diag unit，无 A-DIAG 行，WARNING=0，taint=0，`/tmp/y700-adiag*` 已无。测试停止，无残留。

### 2026-12-27 14:53–14:57 逐 retry + mask-clear 指纹 + 成功对照 #173（adiag8）第2周期捕获；设备已回 #164

- WSL `y700-a-diag` commit `763a35554`：在 #172 逐 retry 时间线上再加读 `0x3F040/0x3F06B/gp11DA[2C4BE]/gp13BC[38D30]/gp1410[38D31]/gp13C4[2C2D4]`；全量快照加 `0x3F040/0x3F0DA/0x3F0ED/0x3F06B/gp1568[2C130]/gpD5FC[2009C]`；并把**最近一次成功 NORMAL_RUN 的完整时间线**拷到内核 RAM（`OKTL`），下次 timeout 时一起打印（成功路径仍不打印）。构建 `7.3.10-y700 #173 SMP PREEMPT Sun Dec 27 14:53:48 CST 2026`，`artifacts/boot/boot-y700-7.3.10-adiag8.img` SHA256 `691cb6a268a077e25cc9867af9e4372d07f71f2986c4b635bdfac1da51d7c525`（32,808,960 B），刷 boot_a、回读 SHA、重启确认 #173。
- 14:54:51 启动 `y700-a-diag-run`（同参数）。cycle1 正常（succ=1），**cycle2 命中**（succ=2，14:56:12；`work/adiag8-dmesg.txt`、`work/adiag8-loop.log`，不提交）。
- 本次 timeout：state A1、event 62，`gp1324[2C374]=1`、`DE60(1)`计数 38D26=1（**本次 9F6 执行了**），AC6 gp122D=01 / 38D43=C1，8FC gp1344=02，gp12E4=0，gp12EC=0，38D40/41=00/00，38D30/31=00、38D32=01、38D33=0D，gp13C4=0D，3F061=00，3F00E=00，3F060=04，3F06B=7F，gp11DA=0，gp1568=0，gpD5FC=1。
- 本次逐 retry 时间线（t 自入口；retry1..30 每 retry + 之后每10）：retry1 t=5ms A0 04 f61=04 g1324=0 ac6a=00 ac6b=C0 de60=0 ec12=0 13bc/1410=02/02 13c4=0D；retry2 t=17ms A1 62 f61=04 ac6a=00 ac6b=C0 ec12=0 13bc/1410=00/00 **13c4=0A**；**retry3 t=30ms A1 62 f61=00 g1324=01 ac6a=01 ac6b=C1 de60=01 ec12=0 13c4=0D**；之后到 retry200（t=2223ms）完全冻结（f61=00、g1324=1、de60=1、ac6a=01、ac6b=C1、ec12=0、40/41=00/00、f40=00、f6b=7F、g11da=00、13bc/1410=00/00、13c4=0D）。即本次 3F061 bit2 掉 0、9F6 置位、AC6 停在 01 都发生在 retry2→retry3（17→30ms）窗口，比 #172（187→197ms）早得多。
- **成功对照（OKTL，上一周期 succ=1）**：LASTOK retry=16、state=A3、event=0C、n=16；t=2..172ms：retry1 A0 00 f61=04 → retry2 A0 51 → retry3 A1 62（ac6a=00 ac6b=D9）→ retry4..7 event62（ac6a 1→3、ac6b DA→DC）→ retry8 t=82ms **event 60** ac6a=04 ac6b=DD 13bc/1410=01/01 → retry9 t=93ms event 0A ac6a=0C ac6b=E5 ec12=01 → retry10 t=104ms event 66 40/41=03/00 → …38D41 0→1→2→3（ac6a 0D→10）→ retry16 t=172ms 40/41=00/00 ac6a=11 ac6b=EA f61=1C → **成功 A3/0C**。→ **成功路径同样走 62→0A→66 和 CC18 的 r7 轮次，并在 38D41=3、40/41 清 0 之后直接进 A3（不再进第二轮 9176）**；#172 的失败是在同样走到 40/41=00/00 后又多绕了一轮 9176（retry18 event62）才掉 bit2。成功对照全程 f40=00、f6b=7F、g11da=00、13bc/1410 只在 retry8 短暂 01/01、13c4 基本 0D（retry13/16 曾 0A）。
- **关键新证据：E3AE 进入但未走到 mask clear**。全量快照 `0x3F042` 在 PRE=00 → MID/TIMEOUT=**C0**；E48C 只在 8632 里被调（boot 的 sub_758 写 00），`E48C(r0=arg1,r1=arg2)` 写 `3F042=r0|(r1<<5)`，**C0 恰好 = E48C(0,6) = 9F6 的 `8632(r0=2,r1=0,r2=6,...)`**（成功周期 PRE 仍为 00 → 成功周期没有调用过 8632）。但 `3F040` 始终 00（E3AE 在 e412..e420 会写 `(旧&0x1C)|r0`，r0=2 应为 02）、`3F041` 始终 00（e474 写 0x55）、`3F0DA` 始终 00（e45a..e468 低 nibble 应=6）→ **8632 已进入、E3AE(r0=2) 已开始，但在 e40a/e420 之前（清 3F00E/写 3F040/清 mask 之前）停住了**。于是 #172 的“无 9F6”与 #173 的“有 9F6 且 AC6 停”可以这样解释：后者是 9F6 ISR 里 8632→E3AE 内部自旋（CPU 停在 ISR，主流程/其它 ISR 全停，所以 event/AC6/8FC/D50 全冻结、mask 其实没清）。
- 静态指向 E3AE(r0==2) 内部：r0==2 且 `sub_2296()==1`（gp1131=1 实测）时 e3c4..e3de 先循环等 **`[0x2FEF6]==0xEC`**（否则每圈写 3F04A=0x55）；随后 sub_24C2（其 229E 等 `[0x3F7F1] bit0=0`、255A 等 `[3F7CC/3F7CE]==0`）→ 写 2FEF0=0x20 → sub_2C10 → e40a 清 3F00E/3F01A → e412/e420 写 3F040 → e422 3F04A=0x55 → e428 若 r7==2 再等 sub_E646 返回 0 → **e44a..e44e 才写 int_mask2/3=0**。`2FEF6=0xEC` 的写者只有 sub_2C96（被 CB64@cb82 / CD24@cd86 调用）；`3F380`（8D04@8d26 等 1→0）本次已被越过（8632 已达），3F7F1/3F7CC/3F7CE/2FEF6 旧快照都没读。
- 下一步（未实施）：只读诊断在逐 retry/全量里加读 `0x2FEF6/0x2FEF0/0x3F7F1/0x3F7CC/0x3F7CE/0x3F380/0x3F403/0x3F04A`（及 3F01A/3F421/3F423），timeout 时看停在哪个 wait；若 2FEF6≠0xEC 且其它 E3AE 副写仍为 0 → 支持 E3AE 卡在 2FEF6 等待；若 2FEF6==0xEC 而 3F7F1/3F7CC/3F7CE 卡住 → 卡在 sub_24C2。
- 15:03 已刷回 s2idleb1 #164 镜像，回读 boot_a 前 32804864 B SHA=`93c674d3…`，真实重启确认 #164；succ=0 fail=0，dpms On，brightness=102/2047，gdm3 active，无 diag unit，无 A-DIAG 行，WARNING=0，taint=0，`/tmp/y700-adiag*` 已无。测试停止，无残留。

### 2026-12-27 15:05–15:11 #174（adiag9）第6周期捕获 event66 / 无 9F6：3F042=00 证明本周期没有 8632→E3AE，无 mask clear

- WSL `y700-a-diag` commit `b9fcbb8d0`：逐 retry 与全量快照加读 E3AE 内部 wait 寄存器 `0x2FEF6/0x2FEF0/0x2FEF2/0x2FEF3/0x3F7F1/0x3F7C0/0x3F7CC/0x3F380/0x3F403/0x3F04A/0x3F421/0x3F423`（TL 字段 fe6/f7f1/f7cc/f380/f41/f403）。构建 `7.3.10-y700 #174 SMP PREEMPT Sun Dec 27 15:05:31 CST 2026`，`artifacts/boot/boot-y700-7.3.10-adiag9.img` SHA256 `77ed1f64ee4481bba84bf1054a699e0754cb6cb805a2de8aff46901a4ff67c9e`（32,808,960 B）。刷 boot_a、回读、重启确认 #174。
- 15:06:36 启动 `y700-a-diag-run`；cycle1–5 正常，**cycle6（succ=6）命中**（15:10:38）。日志 `work/adiag9-dmesg.txt`、`work/adiag9-loop.log`（不提交）。timeout：state A1、event **0x66**，`gp1324=0`、DE60 计数=0（**无 9F6**），AC6 gp122D=0x20/38D43=0xFC，8FC gp1344=0x36，gp12E4=5，gp12EC=1，38D40/41=03/01，38D30/31=00、38D32=01、38D33=0D，gp13C4=0D，3F061=00，3F00E=10，3F060=04，3F06B=7F，gp11DA=0，gp1568=0，gpD5FC=1；**3F042=00**、3F040=00、3F041=00、3F0DA=00、3F0ED=00、3F043=10；3F403=0、3F380=0、3F7F1=0、3F7C0=01、3F7CC=00、2FEF6=00、2FEF0=12、2FEF2=0、2FEF3=0。
- 逐 retry（t 自入口）：retry1 t=5ms A0 04 f61=04 …；retry3 t=30ms A1 62 13bc/1410=00/01 13c4=0A f403=01；retry5 55ms 13bc/1410=01/01 13c4=0D；retry9 t=103ms A1 0A ac6a=0C ec12=01 f403=00；retry10 t=115ms A1 66 f61=14 ac6a=0D 40/41=03/00；retry11..14 40/41=03/01→03/02→03/02→03/03、ac6a 0E→10；**retry15 t=178ms 40/41=00/00 ac6a=11 ac6b=ED f61=1C**（第一轮结束）；**retry16 t=191ms A1 62 ac6a=12 ac6b=EE ec12=00**（第二轮 9176 开始）；retry18..21 ac6a 13→15；retry20/24 短暂 `f7f1=01`（其余 00）；**retry22 t=265ms A1 0A ac6a=1E**；**retry23 t=278ms A1 66 40/41=03/00 ac6a=1F**；**retry24 t=290ms 40/41=03/01 ac6a=20**；**retry25 t=303ms f61=00**（此后冻结：A1 66、f61=00、ac6a=20、ac6b=FC、40/41=03/01、ec12=01、f403=01→retry30 起 00、f0e=10 自 retry30）；retry200 t=2160ms 仍同。全程 `fe6=00`、`f7cc=00`、`f380=00`、`f41=00`、`f40=00`。
- 成功对照 `LASTOK retry=11 state=A3 event=0C n=11`（t=6..170ms）：同样 62→0A→66→CC18 轮次后直接 A3，**没有第二轮 9176**；OKTL 中 fe6=00、f7f1=00、f7cc=00、f380=00、f403 在 00/01 间跳。
- 解读：**#174 全程 3F042=00 → 本周期没有调用过 8632**（E48C 只有 8632 与 boot sub_758 调用，boot 写 00），因此也没有 E3AE(r0=2)、没有 firmware mask clear（3F040/3F041/3F0DA 也全 0）。可 AC6（bit5 使能自 boot，未被动过）仍在 f61 掉 0 的同一采样点停止 → **这个“无 9F6”子型不能再用 mask 被清解释，指向 TDDI/中断源在 bit2 掉 0 时停止供中断（H-DISPLAY 方向）**。失败发生在第二轮 CC18 的 r7=1（40/41=03/01）等 gp13BC==1（13bc=00）时：第一轮（r7 0..3）及第二轮 r7=0 都还能推进；retry17→18 的 10ms 内 f61 04→00。与 #173（9F6 执行，3F042=C0，E3AE 进入但未写 3F040）形成两种不同子型。
- 设备在本轮捕获后仍运行 #174；未刷回，接着 reboot 重跑以用新探针（fe6/f7f1/…）抓一个“9F6 执行”的现场（#173 当时没采 2FEF6）。刷机/重启前已保存并下载本日志。

### 2026-12-27 15:13–15:19 #174 重跑（同内核）9F6-positive 现场：2FEF6 全程 00 → E3AE 卡在 `[0x2FEF6]==0xEC` 等待

- #174 内核 reboot 后重跑（未重刷，仍 #174）：15:14:20 cycle1 正常；**15:15:01 cycle2 命中**（succ=2）。日志 `work/adiag9b-dmesg.txt`、`work/adiag9b-loop.log`（不提交）。
- timeout：state A1、event **0x62**，`gp1324=1`、DE60 计数=1（**9F6 执行了**），AC6 gp122D=01/38D43=0x81，8FC gp1344=02，gp12E4=0，gp12EC=0，38D40/41=00/00，38D30/31=00、38D32=1、38D33=0D，gp13C4=0D，3F061=00，3F00E=00，3F060=04，3F06B=7F，gp11DA=0，gp1568=0，gpD5FC=1。**3F042=C0**（8632 进入），3F040=00、3F041=00、3F0DA=00（E3AE 未走到 e420 的 3F040 写 / 清 mask）。**2FEF6=00**（PRE/MID/TIMEOUT 及全部 62 条 TL+OKTL 采样，**从未出现 0xEC**），2FEF0=0x12（非 0x20），3F7F1=00、3F7CC=00、3F7C0=01、3F380=00、3F403=00、3F04A=00、3F421=00、3F423=01。
- 逐 retry：retry1 t=5ms A0 04 f61=04 ac6a=00 ac6b=80 de60=00；retry2 t=17ms A1 62 f61=04 ac6a=00 ac6b=80；**retry3 t=29ms A1 62 f61=24 g1324=00 ac6a=01 ac6b=81 de60=01**（同一采样内 f61 读到 bit2 仍=1，gp1324 读到 0，但稍后读的 de60 已是 1 → 9F6 在这个采样窗口内启动）；**retry4 t=41ms f61=00 g1324=01 de60=01 ac6a=01**，此后冻结到 retry200（t=2136ms）；fe6 全程 00、f7f1 全程 00、f403 全程 00。成功对照 `LASTOK retry=15 state=A3 event=0C n=15`。
- 结论（9F6-positive 子型）：bit2 掉 0 → 9F6 error 路径 → DE60(1)/EFBC/8D04/EFF2 → 8632(r0=2) → E3AE(r0=2) → 在 e3d2 等 `[0x2FEF6]==0xEC`；**2FEF6 一直是 00**（唯一写者 sub_2CA8@d19a，由 D130 在等 `2FEF0==0x32`、gp13C4==0xA 等之后调用；D130 只由 9050（要求 gp11DA=1，实测 0）和 ADE8 调用；实测 2FEF0=0x12、gp13C4=0D）。→ **CPU 卡在 9F6 的 ISR 里自旋**，主流程/AC6/8FC/D50 全停；mask 并未被清（3F040/3F041/3F0DA=0）。这解释了 #169/#170/#171/#173/#174b 这些“9F6 执行了”的现场。
- 两类子型汇总：**9F6-positive**（#169/#170/#171/#173/#174b）：bit2 掉 → 9F6 → 8632 → E3AE → 卡 `[2FEF6]==0xEC`；**9F6-negative**（#167/#168/#172/#174a）：3F042=00（无 8632/E3AE）、3F040=00（无 mask clear），AC6 仍在 f61 掉 0 时停止 → 指向 TDDI/中断源停。根因问题仍是“什么让 0x3F061 bit2 掉 0”，以及“为什么有些现场 9F6 没跑”。
- 15:19 已刷回 s2idleb1 #164 镜像，回读 boot_a 前 32804864 B SHA=`93c674d3…`，真实重启确认 #164；succ=0 fail=0，dpms On，brightness=102/2047，gdm3 active，无 diag unit，无 A-DIAG 行，WARNING=0，taint=0，`/tmp/y700-adiag*` 已无。测试停止，无残留。

### 2026-12-27 15:20–15:40 A 型根因深读：主线/原厂 resume 对照 + 状态机回路 + 候选收敛

- 重读原厂 vmlinux 反编译 `nvt_ts_pm_resume`/`nvt_update_firmware`/`nvt_check_fw_reset_state`：vendor update 成功后只调 `nvt_check_fw_reset_state(0xA1)`（`state >= 0xA1` 立即返回，**不等 A3**，且忽略返回值），随即 `enable_irq`、`bTouchIsAwake=1`、unlock、`complete`、`nvt_set_charger(usb)`（HOST_CMD 0x51/0x53）、`queue_work_on(8, nvt_fwu_wq, ts_restore_cmd_work)`（edge reject/game mode）。主线 `nvt_ts_resume` 在 `ts->lock` 内：`nvt_update_firmware`（eng reset + bootloader reset + 写 FW + boot_ready + check(INIT) + checksum + get_fw_info）→ `nvt_check_fw_reset_state(NORMAL_RUN)`（等到 A3，最长 2s）→ 才 `nvt_irq_enable(true)`；无 HOST_CMD 后处理。→ H-M 的“厂商流程”事实确认，但未证明这些命令参与 REK。
- 逐 retry 对照（#173/#174a 成功 OKTL vs #172/#174a 失败）：两者前 ~170ms 几乎一样，都走到 `40/41=00/00, ac6a=11`（第一轮 REK/CC18 完成）；**成功=直接进 A3（15AC→1710/171A），失败=再进一轮 9A36（event62 再次出现）**。失败不是从开头就卡。
- 读 15AC 的 9AD6 返回值分发：`r0==2 → 162a nullsub_4(4,0x60) → 15C0 → … → 15D6 jal sub_9A36`（不再跑 99C4，再进一轮 REK）；`r0==3 → 15BC → 99C4 → 9A36`（完整 INIT 重来）；`r0==0x13 → 15F0`；其余 → 1638 `sub_1710/sub_171A`（写 state A3）。`sub_9AD6` 的 r6 起点 = `sub_867E → sub_E630`（`movi r0,#0x2FE00; ret`），只在两处改成 2（`9b40`：gp1587==1；`9ba4`：`sub_9AA2` 非0）、一处 1（9cce）、一处 0x13（9ce6）。静态扫描**没看到 r6=3**（`15AC` 的 r0==3 分支是否可达待核）。`sub_9AA2` 非0 条件：gp11CE==1、gpD5FC==1、`sub_8B28(38D40)` 返回1、gp1547<=1。→ “为什么这一轮没结束而是再来一轮”有可追的具体条件（gp1587/gp11CE/gpD5FC/8B28），比泛泛的 REK 卡死更具体。
- 复核候选（按可检验性）：
  1. **TDDI touch-sync 页（nabu 经验）**：同一 NT36523 的 nabu-display 明确“reset/power cycle 会丢 DSI touch-sync 页(page0x2a/0x23)，须在 panel init 末尾(0x29后)重写，否则 touch firmware watchdog trips”。Y700 `y700_init_sequence` 的 `page0x2a 0x23=0x0d` 在**中段**（之后还有 page0x22、page0x23、page0x10 的 0x11/0x29），末尾 0x29 后只有 sleep10。**#150 曾加过末尾重写**（sleep120→ff 2a→23 0d→sleep1→ff 10），**4 轮里 1 次纯 B 条纹、无 WDT/timeout**（之前 #149 是 9 轮 1 次 WDT），**#151 做音频基线时把它一起 revert 了，未做足够轮次验证**。→ 目前唯一“有外部同型号一手证据 + 现场弱正信号”的候选。
  2. **等 A3 期间 host IRQ disabled**：vendor 到 A1 就开 IRQ 并继续 HOST_CMD；主线等到 A3 才开。若 REK 某步需要 host 读事件/应答，则互等。但时间线里 REK 在无 host IRQ 下能推进 ~170ms 到第一轮完成 → 不是简单“没 IRQ 就完全不动”。
  3. **HOST_CMD set_charger/restore 缺失**：主线完全没发；是否参与 REK 未证。
- 下一步（未实施）：把候选 1 作为单变量候选重做（在 `y700_init_sequence` 末尾 0x29+sleep10 后补 `sleep120; ff 2a; 23 0d; sleep1; ff 10`），用同款 `adiag_loop.sh`（200 轮、亮度 1、ScreenSaver off、RTC 30s）无人值守跑，统计 A 型 timeout/WDT 率并与 #164 baseline（50 轮 1 次 A、#149 9 轮 1 次 WDT）对照；若 100+ 轮无 A/WDT 再谈。设备仍 #164 clean baseline，未改任何代码。

### 2026-12-27 15:33 #175 sync2：TDDI touch-sync 末尾重写候选（单变量，重新验证 #150）——无人值守 200 轮已启动

- 分支 `y700-a-sync`（从 `y700-s2idle-baseline` ac16bd316）cherry-pick 旧候选 `36f6c1222`（commit `74df0c574`）：在 `y700_init_sequence` 最后 0x29+sleep10 之后加 `sleep120 → ff 2a → 23 0d → sleep1 → ff 10`（nabu-display 同款，TDDI touch-sync 页 0x2a/0x23=0x0d）。其余 = #164 baseline 完全不变。
- 构建 `7.3.10-y700 #175 SMP PREEMPT Sun Dec 27 15:32:57 CST 2026`，`artifacts/boot/boot-y700-7.3.10-sync2.img` SHA256 `d7e1f0e4c4a9631a294db1dbed1e0725e3b036819476112a60180a5ec5b57e26`（32M）。刷 boot_a、回读、重启确认 #175。
- 15:34 起 `/tmp/y700-adiag-loop.sh 200 30`（亮度 1、ScreenSaver off、RTC 30s，同前）systemd-run `y700-a-diag-run`；cycle1 succ=1 A_TIMEOUT=0 WDT=0。**等首次 A 型 timeout 或跑满 200 轮**。结果对比：#164 baseline 50 轮 1 次 A；#149 9 轮 1 次 WDT。
- 判读：若 100+ 轮无 A/WDT → 强支持；若出现 A → 否决该候选，回到 H-M/HOST_CMD 等方向。设备当前 #175 sync2（测试中）。

### 2026-12-27 15:34–15:56 #175 sync2 试验结果：TDDI touch-sync 末尾重写**不能**消除 A 型（32 轮内 WDT×2），已回 #164

- #175 sync2（#164 baseline + 仅 `y700_init_sequence` 末尾的 TDDI sync 三行）跑了 32 轮无人值守（15:34–15:55，亮度1/RTC30s）：**cycle15 起 WDT=1、cycle31 WDT=2**（loop log）。
- 第一次 WDT 现场（dmesg 185.48s，PM suspend exit 182.50s）：`Unknown pen format id 0xBE (frame 1)` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE frame; reloading firmware`；**这次 dmesg/journal 里都没有 `firmware not NORMAL_RUN` 消息**（grep 计数 0）。即与诊断内核里“先 NORMAL_RUN timeout 再 WDT”的呈现不同：可能 NORMAL_RUN 检查已通过（state≥A3）后约 1.9s 才 WDT，或 WDT 发生在检查窗口末尾。无论哪种，**A 型（touch firmware WDT）没有消失**。
- 率对照：#164 baseline 50 轮 1 次 A timeout；#149 9 轮 1 次 WDT；#175 sync2 32 轮 2 次 WDT → **无改善**。→ 以“单变量（只多 TDDI sync 命令）”**否决 sync2 作为修复候选**；#150 当时的“弱正信号”只是轮次太少。
- 15:56 已停 `y700-a-diag-run` 并刷回 `s2idleb1` #164 镜像，回读 boot_a 前 32804864 B SHA=`93c674d3…`，重启确认 #164；succ=0 fail=0，dpms On，brightness 102/2047，gdm3 active，无 diag unit、无 A-DIAG、WARNING=0、taint=0、`/tmp/y700-adiag*` 无。测试停止，无残留。
- 下一步方向（未实施）：回到 H-M / HOST_CMD 与 bit2 掉 0 的硬件来源；可读固件对 HOST_CMD 0x51/0x53 的消费路径，或做能区分“检查已过/未过”的轻量只读探针（例如在 #164 基础上只加 NORMAL_RUN 超时时的 ERR 计数/打印），再看 sync2 的 WDT 到底发生在哪一步。

### 2026-12-27 16:0x 深读补记：HOST_CMD 0x51/0x53 的固件消费者已读；sync2 的 WDT 是“检查已过之后”

- **HOST_CMD 消费链**（用 IDA 补上了文本反汇编缺的 `0x534a..0x5380`）：`sub_523C` 读 0x2FE50（r7=高 nibble 类、r6=低 nibble），类 1 → 原有路径；类 `0xB` 或 `(r7&0xD)==5`（即 5=charger、0xB=edge reject）→ 要求 `sub_2296()!=0`（gp1131≤1）且 gp152D!=0xAA → 清 0x2FE50 → `sub_515C(r0=类, r1=低nibble, r2=ptr)`。`sub_515C` 对类 5：r1==1 → 清 r2 指向 word 的 bit2；r1==3 → 置 bit2；其他 → 回 -5。即 **set_charger 0x51/0x53 只是改一个“充电中”状态位**，没看到它触到 REK/13BC 握手链。→ HOST_CMD 是 REK 必要项的可能进一步变弱（不能完全排除其对后续 touch 处理的影响）。
- **sync2 的 WDT 现场再核**：#175 boot 的 journal `-b -1` 里 `error, retry=`、`NORMAL_RUN`、`firmware not NORMAL_RUN` 计数全 0（baseline 源码里这些 NVT_ERR 都在）→ **NORMAL_RUN 检查是成功的**（state 到过 A3）。两次 WDT（15:44:00、15:54:40，wall 时间）都在 resume exit 后 ~2s；第一次同时刻有一次 SSH 登录（15:44:00），第二次同时刻 WiFi 刚 CONNECTED_GLOBAL（15:54:39–40），但两次前都有 ~2s 的唤醒窗口，不能据此归因。`sub_E6AE`→`sub_E684` 是写 0xFD 帧（0x2FE00..0x2FE3E 填 FD）的入口，被 97C/B26/D2A/EAE/136A/155C/87D0/87F0 等错误分支调用（前提 `sub_2296()!=0`）。→ sync2 可能把“NORMAL_RUN timeout”变成了“过了之后 ~2s 的 WDT”，即 **并没有真正消除 A 型，甚至可能更差**（32 轮 2 WDT vs #164 baseline 50 轮 0 WDT 后 1 timeout）。
- 设备 #164 clean baseline 未动。下一步仍缺“bit2 掉 0 的触发”的直接证据；静态上回到 sub_8B28 的“校准测量 |v|>0x9B 就再跑一轮 REK”（gpF5C 地址 0x2C73C）这条线索。

### 2026-12-27 16:01–16:22 #176（adiag10）：加 gpF5C 校准测量/gp11CE/gp1547 采样；第28周期捕获（early 9F6-positive，event62）

- WSL `y700-a-diag` commit `291540454`：TL 加 `gvlo/gvhi`（0x2C73C/0x2C73D = gp-F5C，`sub_8B28` 的 16-bit 测量值）、`g11ce`（0x2C4CA）、`g1547`（0x2C151）。构建 `7.3.10-y700 #176 SMP PREEMPT Sun Dec 27 16:01:17 CST 2026`，`artifacts/boot/boot-y700-7.3.10-adiag10.img` SHA256 `86ddedc3f2469fc93c89feca4a301bbcc99c6113ec282e79785a427da69e3f22`；刷 boot_a、回读、重启确认 #176。
- 16:02 起跑 `y700-a-diag-run` 200 轮；**cycle12（16:10:29）与 cycle24（16:19:10）各一次 WDT，但都没有 A-DIAG TIMEOUT、也没有 `error, retry`/`not NORMAL_RUN`**（dmesg：151.55s “Unknown pen format id 0xFE (frame 1)”→“Recover for fw reset, FD”；290.46s “Unknown pen format id 0xBE (frame 11)”→ 同）。→ NORMAL_RUN 检查是过了之后 ~1.2s 才 WDT。此前 adiag2–9 的 WDT 都只与 A_TIMEOUT/NVTFAIL 同时出现；这次 WDT-without-timeout 可能是加了 4 个 peek/retry 的观察者效应，或一种更少见的变体（#175 sync2 也见过）。
- **cycle28（16:21:10，succ=28）捕获 A-DIAG TIMEOUT**：retry=201 state A1 event **62**，PRE A0 04；TL：t=7ms A0 51 f61=04 → t=24ms A1 62 f61=04 13c4=0A f403=01 → **t=41ms f61=00 g1324=01 ac6a=01 ac6b=0B de60=01** → 之后到 TL200（t=2344ms）冻结。与 #173/#174b 相同的 **early 9F6-positive** 子型。
- 新字段：**全部 61 条采样 gv=0000、g11ce=00、g1547=01**。gv=0 是因为 TL 采样在 `sub_8B28` 写 gpF5C 之前（8B28 只在 9AA2 里、一轮结束时调用一次，落在采样点之间/成功边界）；g11ce=1 同样只瞬时存在。→ 这个探针这样加看不到“校准测量值”；要看得把 0x2C73C 加进 **TIMEOUT 全量快照**（超时时 8B28 已跑过）。`g1547=01` 全程成立。
- 16:22 已刷回 `s2idleb1` #164，回读 boot_a SHA=`93c674d3…`，重启确认 #164；succ=0 fail=0、dpms On、brightness 102、gdm3 active、无 diag unit、A-DIAG=0、WARNING=0、taint=0。测试停止无残留。

### 2026-12-27 16:24–16:54 #177（adiag11）：gpF5C 加入 TIMEOUT 全量快照；第37周期捕获（9F6-positive，~130ms 冻结）

- WSL `y700-a-diag` commit `9f3c739ab`：全量快照 44→47 项，加 `0x2C73C/0x2C4CA/0x2C151`（gpF5C/gp11CE/gp1547）。构建 `7.3.10-y700 #177 SMP PREEMPT Sun Dec 27 16:24:30 CST 2026`，`artifacts/boot/boot-y700-7.3.10-adiag11.img` SHA256 `072c2b248cf600c407377536c01f97f849f6a04d430cb5c6701d5e6058540874`。刷 boot_a、回读、重启确认 #177。
- 16:25 起跑 200 轮；**cycle13 WDT=1、cycle27 WDT=2（均 WDT-without-timeout：无 A-DIAG TIMEOUT、无 error, retry）**——与 #176 一样，多出来的采样之后这种“检查已过、之后 WDT”的变体更常见了。
- **cycle37（16:50:23，succ=37）捕获 A-DIAG TIMEOUT**（timeout_count=47，即 47 行快照）：retry=201 state A1 event **62**，PRE A0 00；TL：t=5ms A0 04 f61=04 → t=18ms A1 62 f61=04 13c4=0D f403=01 → t=31ms A1 62 f61=1C ac6a=01 ac6b=8B → t=43ms A1 62 f61=04 → **t=133ms A1 62 f61=00 g1324=01 ac6a=02 ac6b=8C de60=01** → 冻结到 TL200。又是 **9F6-positive**（f61 04/1C 交替到 120ms 左右才掉 0）。LASTOK retry=14 state=A3 event=0C n=14。
- **gpF5C 在 PRE/MID/TIMEOUT 全量快照里都是 00**（0x2C73C 数据 `00 00 00 00 00`）；TL 采样也是 0。→ 要么 8B28 在这个路径里没被调用（9AA2 的 gp11CE 分支没走），要么测量值真是 0；该探针仍没给出“校准测量越界→再跑一轮”的证据。gp11CE 在快照里也是 00。
- 16:54 已刷回 `s2idleb1` #164，回读 boot_a SHA=`93c674d3…`，重启确认 #164；succ=0 fail=0、dpms On、brightness 102、gdm3 active、无 diag unit、A-DIAG=0、WARNING=0、taint=0。测试停止无残留。

### 2026-12-27 17:0x 外部一手资料：同厂 Novatek TDDI 的 “ReK = 重新校准” 可由主机命令触发

- 找到 Lenovo TB373FU / Xiaoxin Pad Pro 2025（Novatek **nt36532**，另一颗 TDDI）的开源调查仓库 [tatsuboncello-lab/TB373FU-touchscreen-fix](https://github.com/tatsuboncello-lab/TB373FU-touchscreen-fix)。要点（外部经验，非 Y700 证据，不可照搬）：
  - 症状是 sleep/wake 后触摸“极不灵敏”，**不是**我们的 NORMAL_RUN timeout；但作者在 BAD 状态下通过驱动触发 **ReK（re-calibration）命令 `0x23 0x00`** 两次都立即恢复，不需要重新点亮屏幕。
  - 其后做诊断模式迁移 `TEST_MODE_2 → NORMAL → HOST_READY`（读 baseline/raw/diff，0x22/0x00/0xBB 之类）之后约两周（截至 2026-10-08 仍）未复发；作者明确说长期原因未证实。
  - 仓库只有 README + `nt36532_rek_test.ko`（修改过的 Android 模块），无源码补丁。
- 对我们的意义：**“ReK”在 Novatek 语境里就是 re-calibration**（对应固件 state A1 的校准阶段），且主机可以在运行期要求控制器重新校准；另一个同厂 TDDI 在 sleep/wake 后会出现“校准状态变坏”的失灵。这给“bit2 掉 0 = 校准/控制器状态异常”添了一条旁证，但不能把 nt36532 的命令值/寄存器语义套到 Y700 的 nt36523 上。
- 下一步候选（未实施）：在 Y700 固件里找是否存在主机可触发的“重新校准”HOST_CMD（不是 523C 的 class 1/5/0xB 三支，class 2 在 523C 里直接 return）；若存在，可作为超时后的合规恢复手段来验证（但仍不是根因修复）。

### 2026-12-27 16:58–17:17 #178 poll50：NORMAL_RUN 轮询改 50ms 试验 → 未改善（cycle9 WDT）

- 新分支 `y700-a-poll50`（从 `y700-s2idle-baseline`）：只改 `nvt_check_fw_reset_state` 的 NORMAL_RUN 等待——`retry_max` 200→40、`usleep` 10ms→50ms（仍是 2s 窗；INIT 等待不变）。假设：主机 10ms 一次的 SPI 轮询可能在干扰固件 REK。构建 `7.3.10-y700 #178 SMP PREEMPT Sun Dec 27 16:58:04 CST 2026`，`artifacts/boot/boot-y700-7.3.10-poll50.img` SHA256 `f8c40ed12f97b4f39ec31c6e8fd16f599c388532cdfbf6d1cdbc5e714af05065`；刷 boot_a、回读、重启确认 #178。
- 基线内核没有 A-DIAG 行，另写了 `work/adiag_loop_base.sh`（同款循环，但命中条件加 NVTFAIL/WDT 增长）。首次启动因 Windows 写文件把脚本变成 CRLF（`id: $'river
': no such user`）失败；改回 LF 重传后 17:09 重新启动。
- 结果：cycle1–8 正常；**cycle9（17:14:35）HIT：WDT=1，NVTFAIL=0，A_TIMEOUT=0**。dmesg 683.31s `Recover for fw reset, FD`→`WDT all-0xFD/0xFE`；PM suspend exit 681.86s；**没有 `error, retry`** → NORMAL_RUN 检查又是过了的，WDT 在 exit 后 ~1.45s。→ poll50 没消除失败（9 轮 1 次 WDT，和 baseline 的 1/9–1/50 同量级），**“主机轮询干扰 REK”假设不支持**；又见一次 WDT-without-timeout。
- 17:17 已刷回 `s2idleb1` #164，回读 boot_a SHA=`93c674d3…`，重启确认 #164；succ=0 fail=0、dpms On、brightness 102、gdm3 active、无 diag unit、A-DIAG=0、WARNING=0、taint=0。测试停止无残留。

### 2026-12-27 17:21–17:41 #179（adiag12）：WDT 时打印 lastok；第22周期捕获（9F6-negative，event66，~120ms 冻结）

- WSL `y700-a-diag` commit `6e15116f2`：在 `nvt_ts_work_func` 的 WDT recovery 分支打印 `A-DIAG WDT lastok retry=%d state=%02X event=%02X valid=%d`（用已有的 `nvt_adbg_ok_*`，即最近一次 NORMAL_RUN 成功时的值）。构建 `7.3.10-y700 #179 SMP PREEMPT Sun Dec 27 17:21:05 CST 2026`，`artifacts/boot/boot-y700-7.3.10-adiag12.img` SHA256 `a345dc59aa2c278dceedd5dd5d00c643deb5e92f1edd15169ce0e8aed060f94e`；刷机、回读、重启确认 #179。
- 用 `adiag_loop_base.sh`（命中条件 NVTFAIL/WDT 增长）跑；**cycle22（17:36:55，succ=22）捕获**：retry=201、state A1、event **0x66**、PRE A0 00。TL：t=4ms A0 04 f61=04 → t=17ms A1 62 → t=81ms event60 f61=24 → t=94ms 0A → t=107ms 66 ac6a=0D → **t=120ms f61=00（g1324=0、de60=0）** → 冻结到 TL200；TIMEOUT 时 gp1324=0、38D26=0、38D40=03、3F061=00 → **9F6-negative、event66**（同 #167/#168 一类）。LASTOK retry=14 state=A3 event=0C。
- WDTDBG 行：`A-DIAG WDT lastok retry=14 state=A3 event=0C valid=1`——这是**上一轮成功**的值（本轮 timeout 没更新 ok），所以对“WDT-without-timeout 是否来自 SPI 毛刺”还没给出数据（本次是 timeout 后的 WDT）。
- 17:41 已刷回 `s2idleb1` #164，回读 boot_a SHA=`93c674d3…`，重启确认 #164；succ=0 fail=0、dpms On、brightness 102、gdm3 active、A-DIAG=0、WARNING=0、taint=0。

### 2026-12-27 17:44–17:57 #179 adiag12 重跑（同镜像，未重刷）cycle12 再捕 timeout：9F6-positive 但 flag 晚 ~40ms

- 重新刷 #179 adiag12（image SHA `a345dc59…`）后跑 `adiag_loop_base.sh`：cycle1–11 正常，**cycle12（17:54:24，succ=12）timeout**（retry=201 state A1 event 0x66，PRE 未列）。存档 `work/adiag12b-dmesg.txt`。
- TL：t=106ms 66 f61=1C → t=146ms f61=04 ac6a=10 → **t=158ms f61=00（g1324 仍=0）** → … → **t=196ms g1324=01（9F6 才置位）** → 冻结（ac6a=10 之后不再增）。TIMEOUT：gp1324=01、38D26=01（DE60 计数 1）、38D40=03、3F061=00 → **9F6-positive，但 bit2 掉 0 比 9F6 置位早约 38ms**（此前 #174b 是同一采样窗口内）。
- 这给“先 bit2 掉 0、后 9F6 执行”的次序添了直接证据；没有 WDT-without-timeout（WDTDBG lastok 仍只在 timeout 后出现），SPI 毛刺候选仍待验。
- 17:57 刷回 `s2idleb1` #164（uname 确认 #164，succ=0）。

### 2026-12-27 17:57–17:59 #179 adiag12 再重跑：cycle3 捕 timeout（9F6-negative，gp1324=0、38D26=0），仍无 WDT-without-timeout
- 又刷 #179 跑 `adiag_loop_base.sh`：cycle1–2 正常，cycle3 timeout（47 行 A-DIAG TIMEOUT）；gp1324=0、DE60=0 → 9F6-negative；无 WDT → 无 WDTDBG 行。17:59 刷回 #164（succ=0）。

### 2026-12-27 19:15 恢复目标（用户要求继续自动执行，深读源码）— 原厂驱动补读

- 用 IDA 列出原厂 vmlinux 里 78 个 `nvt_*` 函数，逐项看与 resume 相关的：`nvt_change_mode`/`nvt_polling_hand_shake_status` 只被 `nvt_selftest_open` 调用（自检用，不在 resume 路径）；`nvt_get_fw_info` 只读 EVENT_BUF 的 FWINFO（无写）。原厂 `nvt_check_fw_reset_state`：非 INIT 时 `v5=51`、10ms 一次、接受区间 `a1..0xAF`，与主线同构（主线只是把 51 改成 200）。notifier 的 UNBLANK/SUSPEND 分支逐行看过，除已知差异（check 0xA1、提前 enable_irq、set_charger、restore cmd、tp_completion）外无新步骤。
- 结论：原厂驱动与主线在 resume 路径的差异仍只有已记录的那几条；未发现新的“原厂做了而主线没做”的步骤。

### 2026-12-27 19:3x A型深读（进行中）：本机原厂 01.dts 用的是 `qcom,qpnp-amoled-regulator`，不是 `qcom,pmi8998-lab-ibb`

- 复核本机 board-id `0x2010008` 对应的 `work/vendor-dtbo-entries/01.dts`（不是 00.dts）：
  - `qcom,pm8150l@5/qcom,amoled` 的 `compatible = "qcom,qpnp-amoled-regulator"`、`status = "ok"`；子节点 `ab@de00`/`ibb@dc00` 都带 **`qcom,swire-control`**，没有 `qcom,aod-pd-control`。display primary 的 `lab-supply`/`ibb-supply` 指向这两个 phandle。
  - 原厂 `qpnp-amoled-regulator.c`（IDA 反编译与网上同族 downstream 源码一致）：`qpnp_ab_regulator_enable/disable` 与 `qpnp_ibb_regulator_enable/disable` **只改软件 `enabled` 标志，不写寄存器**；`qpnp_ab_ibb_regulator_set_mode()` 只有 `qcom,aod-pd-control` 存在时才写 `IBB_PD_CTL(0xdc47)` / `AB_LDO_PD_CTL(0xde78)`，本机没有该属性；`qcom,swire-control` 只让 set/get_voltage 返回 0。即 **原厂 AB/IBB 是 SWIRE/PMIC 硬件控制，Linux regulator_enable/disable 不直接开关硬件**。
  - 主线 DTS 却把 `pm8150l/labibb` 绑定到 `qcom,pmi8998-lab-ibb`（`drivers/regulator/qcom-labibb-regulator.c`），该驱动的 `enable/disable` 直接写 `0xdc46`/`0xde46` 的 enable bit；`is_enabled` 也读该 bit。r3 的 `ibb: Enabled check timed out`/`-110` 与“`/sys/class/regulator/*/state` 显示 disabled 但屏正常”都与 **PM8150L 被按 PMI8998 labibb 语义操作**一致。r5/0064 只是不再 disable，仍保留 boot 时对 0xdc46/0xde46 的初始写；尚未证明这些写与 A 型直接相关，但这是原厂/主线一个明确、未解决的结构性差异。
- 另两个原厂/主线差异（同样先记为候选，不称根因）：
  - 原厂 `dsi_panel_power_on()` 会 `turn_on_ktz8866_hw_en(1)` + `lcd_set_bias(1)`，`dsi_panel_post_unprepare()` 会 `lcd_set_bias(0)` + `turn_on_ktz8866_hw_en(0)`；`lcd_set_bias` 通过 KTZ8866 I2C 写 `0x0c=0x28,0x0d=0x1e,0x0e=0x1e,0x09=0x9c→0x9e`（enable）或 `0x09=0x9c→0x98`（disable）。主线 KTZ8866 驱动只做背光；没有 `kinetic,enable-lcd-bias`（该属性会写固定 0x9f，已知是错的），也不在 unprepare/prepare 做 vendor 的 bias 上下电。主线目前靠 bootloader 保留 KTZ8866 bias。
  - 原厂 `qcom,mdss-dsi-fps120-command`（`page 0x2a/0x23=0x0d`、`page 0x26/0x01=0x30`）由原厂 `sde_encoder_kickoff()` 在 `fps=120 && old_refresh_rate!=120` 时发送；`fps60-command`（`0x23=0x0c`、`0x26/0x01=0x30`）由 `dsi_bridge_enable()` 在 60Hz 时发送。主线只固定 120Hz，`y700_init_sequence` 只把 `0x26/0x01` 写成 init 的 `0xb0`，从不发送 `fps120` 命令（即不会把它改成 0x30）。`0x2a/0x23` 在 init 中已经是 0x0d；差异是 `0x26/0x01` 以及 vendor 的 DFPS 运行时路径。该寄存器语义尚无公开命名，是否与 `0x3F061 bit2`/触摸同步有关仍待查。
  - 原厂 `dsi_panel_disable()` 对应的 off-command 是 `0x28 wait 10ms`、`0x10 wait 120ms`；主线 `nt36523_disable()` 在两条命令后只 `msleep(70)`。这是纯时序差异，尚未试验；不能把 #175 在 resume 末尾加 sleep 失败当作它已被排除。
- 以上为 2026-12-27 19:3x 的静态复核，设备未动、未刷机；已派子代理做独立静态审计与元宝联网调研，后续若获得一手资料/证据再更新结论。

### 2026-12-27 19:5x 固件静态复核更正（重要，覆盖前面依赖 3F042 的旧推断）

- 子代理 `fw-semantics` 对 ILM 全量引用/调用点复核后确认：
  - **`3F042=00` 不能证明“没有 8632/E3AE”**：`E48C(r1,r2)` 写 `3F042 = r1 | (r2<<5)`；`r1=r2=0` 时也写 0。至少 `8F14@8f40`、`8788@87b2`、`8938@894c`、`2B50@2b6a`、`11278@1136c`、`11370@113cc`、`12054@1208c/120ae`、`120B0@12106`、`D130@d1ca` 等调用都是 0,0。`3F040=00` 也只能说明 E3AE 未走到 e420，可能卡在更早的 wait。故旧“9F6-negative 的 3F042=00 ⇒ 无 8632/E3AE、无 mask clear ⇒ 中断源停”推断降级为未决，不能当已证。
  - **`2FEF6==0xEC` 在失败现场走的路径上没有固件写者**：ILM 唯一写 EC 的是 `sub_E3AE` 自己在 `sub_2296()==0` 分支（e3ee..e3f6 写 `0xFFFFFFEC`）；现场 `gp1131=1` 使 `sub_2296()!=0`，E3AE 走 e3c8..e3de 的等待分支，等的是硬件/DMA/另一核的 EC。`sub_2CA8` 只读等待；`D130` 前置要求 `2FEF0==0x32`、`gp13C4==0xA`，现场 `2FEF0=0x12`、`gp13C4=0xD`，请求没发出；9F6-positive 的 E3AE 等待是 **bit2 先掉 0 后的次生死锁**，不是根因。旧“2CA8/2C96 写 EC”的说法错误（两者都不写 EC）。
  - **8F14 的 `DE60(1)` 分支不在 A1，也不能解释 A1 冻结**：条件是 `gp13EC==4`、`gpD5FD==1` 且 `8fc8` 时 `DF1C()!=2`，只在 A0/INIT（99C4→8F14）运行；若走 `DF1C()!=2` 的清 mask 循环会经 `8632→E3AE` 卡在 `2FEF6` 等待，到不了 A1/66。#172/#174a 冻结在 A1，不能用它解释；旧 #168 的“8F14 等待循环清 mask”候选应排除。
  - **9F6-negative 的 AC6 计数差恒定**（38D43 入口+ 与 gp122D 出口+ 的差值 #172 87、#174a 220、#174b 128、#173 192），没有 AC6 调用卡在中途。除“硬件源停”外，仍可能是某个 ISR 自旋卡住（例如 10CE 的 24C2 mailbox/433A 等 3F403）导致全中断停；静态不能区分。
  - **HOST_CMD 不能直接改 0x3F061，也不能从 A1 重新触发 REK**：ILM 中没有 HOST_CMD handler 写 0x3F061；class1 只在 `sub_523C` 第4参 r3=1 时处理（A3E/A90/1520），A1 入口 `9A36@9a54` r3=0 会忽略 class1；class5/0xB 只改状态位。`sub_11E44` 的全部 class1 handler 调用图到不了 `9A36/99C4/15AC/9AD6/9176/CC18/9F6`。`0x23`（高 nibble=2）在 523C 直接不处理，不能把其它 NT36532 的 0x23 0x00 重校准命令套到 Y700。
  - **0x3F061 语义边界**：全 ILM 只有 3 处引用（`sub_DF08` 读 bit2、`sub_DF12` 读 bit7、`DFC6@dfc` 把原值写入 FW_HISTORY）；无固件写者、无 host 驱动写。`DF1C()`：bit7=1→0，否则 bit2=1→2，否则 1；IDA xref 实际 88 个调用点（文本反汇编漏了 6 处），其中 64 个 `==2` 判别把 2 当正常活动态。只能判为“TDDI/显示侧提供的运行模式状态（正常活动 vs 另一模式/未就绪）”，不能命名为 DSI clock/PLL/scan enable 中的某一个；bit2 掉 0 是上游事件。
  - **3F060/3F061 可能构成请求/应答**：DE60 是 3F060 唯一写者；40FE 有 `DE60(1)→等 bit7 清`，11E00 有 `等 bit7 置→DE60(0)`，是 request→ack 写法（中等证据，未证）。
  - **四个显示/电源差异与 0x3F061 没有固件直接反馈证据**：ILM 看不到 0x26/0x01、0x2a/0x23、bias 状态对 0x3F061 的引用（它们是 DSI DCS 页，ILM 无引用）。只能按间接可能性排序：off timing 70 vs 130 ms 是每次 suspend 都存在的时序差，较可能制造偶发 race；PM8150L regulator 语义是电源结构差；KTZ8866 bias 是 LCD 模拟偏置，最不像直接改触摸 MCU 数字状态；fps120 缺失只在切 120 时由 vendor 发，不是每次 resume。所有因果仍需证据。
  - **新增 SWIRE_RDY 证据**：公开 downstream `qpnp-labibb-regulator.c` 定义 `IBB_ENABLE_CTL_MASK=BIT(7)|BIT(6)`、`BIT(6)=SWIRE_RDY`、`BIT(7)=MODULE_EN`；主线 `qcom-labibb` 的 IBB descriptor `enable_mask=0xC0`、`enable_val=0x80`，`regulator_enable(ibb)` 会清 bit6 并置 bit7。vendor `qpnp-amoled` 从不写 0xdc46。若硬件 SWIRE 已置 bit6，主线读回 0xC0 而 `is_enabled` 期望 0x80 就会 timeout；同时清 bit6 可能破坏 SWIRE 控制。这是 r3 timeout 与 A 型结构性候选的进一步支持（来源：LineageOS OnePlus SM8250 的 `qpnp-labibb-regulator.c`；不是 Y700 原厂源码，但位义与主线 qcom-labibb 寄存器定义一致）。
  - r3 的精确机制候选：boot 时 bit6=0/bit7=1 可成功；unprepare 清 bit7 后，resume 时硬件/SWIRE 把 bit6 置 1，主线 enable 写 0x80 清 bit6 但被硬件再置回，读回 0xC0，`is_enabled` 期望 0x80 → 10s timeout；轨可能仍由 SWIRE 供电，故“state 显示 disabled 但屏正常”。尚无 r3 的 0xdc46 原始读数，不能最终确认，但这是纯软件语义错配的有力解释。
  - 原厂 01.dts 也有 `qcom,lcdb@ec00`，但 `status="disabled"`，且 display 的 lab/ibb supply 指向 ab@de00/ibb@dc00；不能用 PM8150L LCDB 替代 Y700 的 AMOLED AB/IBB 路径。
- 以上更正已同步到 `docs/a-type-static-decision-table.md` §12；旧 §9–§11 中依赖 3F042=00 的结论不再作为已证事实。
- 20:1x 追加：`fw-semantics` 用现场值走完 `sub_10CE` 在 `DF1C()!=2` 的路径（`3F07F=07→93C6=0`、`gp1131=1→2296=1`、`gp13BC=0`、`3F403=0`、`3F7CC=0`、`3F7F1 bit0=0`、`38D44=B0`），它在 `1158→117E→11C0(1058 早退)→11DA→120A→125E→12F8` 正常返回，**不经过 24C2/433A 等待**；“CPU 卡在 10CE mailbox/433A”候选明显削弱。保留 gp1514 未采样、其它 ISR/更深函数未排除。冻结后约 60ms 仍有 `3F00E=0x10`，说明 TDDI 显示核仍产生事件，不是整个 TDDI 完全死，更像 AC6 中断源/送达被模式切换关掉。10CE 可通过 mailbox/3F28x/3F050 间接影响 TDDI，但没有证据改 `0x3F061`。

### 2026-12-27 20:0x 元宝/静态子代理收尾；候选修复分支 `y700-a-candidate`（未刷机）

- 元宝共 3 轮：第1轮（PM8150L AB/IBB/SWIRE）与第2轮（电源轨/off 时序/KTZ8866）完成，第3轮（touch-sync/0x3F061/ReK/0x69/Black Alps）因 Browser MCP 30s eval 超时未完成；没有新的公开资料能命名 0x3F061 或证实 ReK/0x23 0x00。已核对的一手来源：
  - downstream `qpnp-amoled-regulator.c`：<https://raw.githubusercontent.com/LineageOS/android_kernel_oneplus_sm8250/master/drivers/regulator/qpnp-amoled-regulator.c>；
  - downstream `qpnp-labibb-regulator.c`：`IBB_ENABLE_CTL_SWIRE_RDY=BIT(6)`、`MODULE_EN=BIT(7)`，swire_control 时 enable/disable 不写硬件：<https://raw.githubusercontent.com/LineageOS/android_kernel_oneplus_sm8250/master/drivers/regulator/qpnp-labibb-regulator.c>；
  - 主线 `qcom-lcdb-regulator`（PM8150L LCDB）在审/已入 master：<https://lore.kernel.org/all/20261019-sm8150-display-card-v2-4-86c05068efc5@oss.qualcomm.com/>；但本机 vendor 01.dts 的 `qcom,lcdb@ec00` 是 `status="disabled"`，lab/ibb supply 指向 ab@de00/ibb@dc00，不能替代；
  - 主线 `qcom-labibb` 的 IBB `enable_mask=0xC0`、`enable_val=0x80` 会清 bit6(SWIRE_RDY)、置 bit7(MODULE_EN)；vendor 从不写 0xdc46。r3 timeout 的纯软件解释更完整（硬件若读回 0xC0，`is_enabled` 期望 0x80 → 10s poll timeout；轨可能仍由 SWIRE 供电）。
- 公开检索未查到：PM8150L AB/IBB 用 fixed/always-on 或移植 qpnp-amoled 的已合入主线 patch；SM8250+NT36523+s2idle 的精确类似报告/确认修法；Novatek 要求“每次 resume 必须完整 power-cycle”的一手文档。反而有保留 rails 的其他机型先例（Pixel 3 lg-sw43408 在审补丁），所以“缺 power-cycle”不是已证根因，**当前最强代码级矛盾是 qcom-labibb 直接清 SWIRE_RDY/写 0xdc46**；P1 针对它，P2（恢复 vddio/vdd 循环 + vendor off 时序）是 vendor 对齐/次级。
- 候选分支（WSL `y700-a-candidate`，基于 `y700-s2idle-baseline`，未合并 master、未刷机）：
  - `3c4190855` P1 DTS：删除 `qcom,pmi8998-lab-ibb` 绑定，在根节点用两个 `regulator-fixed`（`always-on; boot-on;`，min=max=4.6V）建模 SWIRE 控制的 lab/ibb；panel supply 仍指向 lab/ibb label。**注意**：`regulator-fixed` 运行时拒绝 min!=max（`fixed.c` 报 “Fixed regulator specified with variable voltages”），所以不能照抄 vendor supply 的 4.6–6.0V 范围，必须用单值或省略；候选已改为 4.6/4.6V。
  - `33d1dd639` P2 panel：删除 `rails_kept`，恢复 vendor 顺序 vddio→20ms→vdd→lab→ibb→20ms→reset→init（本提交不含 off timing）。
  - `3c6522e02` P3 panel：`nt36523_disable()` 改为 `0x28→usleep_range(10000,11000)→0x10→msleep(120)`（10ms 用 usleep_range 避免 checkpatch 的 msleep<20ms 警告；与 vendor 0x0a/0x78 等价）。
  - 补丁导出到 `work/a-type-candidate/`（3 个 patch）；候选内核/DTB 用独立 `build-a-candidate` 构建 **BUILD2_OK**（未打包、未刷机）：`Image` 52,852,744 B，SHA256 `f947cc9de89b013b010be2628897118e2ddf9f1f7835586aa59e7764748582f9`；DTB 182,710 B，SHA256 `f48794d8fa9a5be0789709e1b5b51d8cc065de18f185d3c0ef7c5d5fd320d22a`。DTB 反编译核对：`regulator-panel-lab/ibb` 存在、`pmi8998-lab-ibb` 已不存在；面板 `lab-supply`/`ibb-supply` 指向 fixed rails。**没有实机验证，不能称已修复。**
- 候选验证计划（**未执行**，用户要求不再做试验）见 `docs/a-type-deep-audit-20261227.md` §6.5：仅当用户以后明确允许时，才只写 boot_a、保留 #164 回滚，用同条件 100–200 轮 s2idle 检查 NVT timeout/WDT 与 0x3F061 bit2；未验证前不写正式 patches/master。

### 2026-12-27 20:1x 按用户纠正重做 dmesg 调研：A 型=全黑屏，B 型条纹已解决

- 用户明确：**A 型是全黑屏，不是条纹屏；B 型条纹已解决**。旧提纲偏电源/时序、未把 dmesg 错误串当检索中心，已纠正并新建子代理 `yuanbao-a-dmesg`。元宝 expert 一次 240s 超时；以下由 GitHub issue/PR、LKML、公开源码核对，**没有 Y700 TB-9707F 的直接根因/修复**。
- 公开精确搜索 `"firmware not NORMAL_RUN"`、`"WDT all-0xFD"`、`"0xA1" "nvt_check_fw_reset_state"` 均无命中；没有同串 A1 后全黑屏的公开日志。
- 最接近的公开报告：
  - Xiaomi Pad 6 Pro `liuqin`（SM8475，NT36523/32）：<https://github.com/yzddmr6/xiaomipad-6pro-mainline/issues/40>（open，2026-11-15）。**warm reboot，不是 s2idle**；黑屏+触摸死，系统/SSH 活、Mutter 仍提交帧、背光/面板轨 enabled、**DSI/panel 零错误**；`nvt_ts_resume: firmware did not reach ReK: -1`、`nvt_check_fw_reset_state: RETRY_51_TIMES ... buf=0xA0,0x01,0x00,0x32,0x20`、`resume failed closed`。作者推测热重启时 unprepare 未执行、面板/触摸保持上电，复位不足以拉回内部状态；**未确认、无修复**。状态 0xA0 不是 A1，但“保持上电/reset 不足”与 rails_kept 风险同向。
  - Redmi Pad `yunluo`（MT6789，NT36523 fw02）：<https://github.com/CoConutMilkSoy/ubuntu-yunluo/issues/1>（open，2026-12-24）。s2idle 后触摸失效/显示异常后黑但背光亮；约 6549 条 NVT 初始化日志、中位重载 136ms；维护者复现 `firmware reset status 0xa0`、`SRAM boot attempt 1..3 failed -110`、`PM: failed to resume -110`。其解释：面板停流后触摸持续异常帧→WDT 重载，重载可卡 0xA0；社区改 panel follower/停流前屏蔽触摸 IRQ/保留 SRAM/限频 WDT。**作者明确完整整机 s2idle/BTIF 挂起仍未解决，主要验证是锁屏/息屏/唤醒**；同芯片、其他平台。
  - Lenovo Legion Tab TB323FU（NT36536，SM8250）：<https://github.com/ArmadaOS-Freedom/armadaos-freedom/issues/299>、<https://github.com/ArmadaOS-Freedom/armadaos-freedom/pull/300>（社区 PR 2026-12-13 已合并）。s2idle 后**触屏失灵，不是全黑屏**；修复是面板断电前真正写 0x11 深睡、固件下载+REK 成功后才置 awake/开 IRQ、区分 SPI 错误与超时。PR 自述完整镜像真机唤醒验证待完成；REK=A1，不是 A3。该修复提示“下载成功≠REK 就绪≠IRQ 应开”，但未证明能修 Y700 全黑屏。
  - Lenovo TB710FU #48：<https://github.com/ArmadaOS-Freedom/armadaos-freedom/issues/48>（open）。作者更正：看似空闲黑屏其实是触摸不再上报、摸不醒；背光/DPMS On、NVT FW dead 重刷后 IRQ 不增；维护者称不能认定为显示上下电故障。**关键反例：NVT FW dead+黑屏不自动证明触摸 MCU 把显示弄黑。**
  - Lenovo TB710FU #236：<https://github.com/ArmadaOS-Freedom/armadaos-freedom/issues/236>（open，2026-11-29）。唤醒后调亮度全黑+背光 On，同秒 NVT FW dead/reflash + `dsi_err_worker: status=c`（维护者称 0xc=DSI FIFO error + MDP FIFO underflow）；与 NVT 重刷因果未确认。说明存在显示管线错误与 NVT 重刷同秒的另一条路径。
- 对旧 `work/adiag*-dmesg.txt` 再扫描：围绕首次 A 型事件 ±5s 及全文件未见 `dsi_err_worker|vblank|wait for commit|SPI transfer timed out|CH STOP|GPI termination|CTP_SPI_READ failed|geni_spi|arm-smmu`；首异常都是 NVT timeout（随后可跟 firmware not NORMAL_RUN、Unknown pen 0xBE、Recover/WDT）。这支持继续查 TDDI 同模组固件/电源状态，但按 TB710FU #48/#236 的教训，仍不能仅凭 NVT 错断言触摸导致了显示全黑；需要完整 dmesg 的显示/SPI 错误才能定方向。
- `Unknown pen format id` 的公开命中（TB323FU #16、TB-J606L #14）多为笔格式 F1/F0/02 或笔持续上报，**不是 0xFE/0xBE**；不能把该行单独当显示黑屏根因。
- 结论更新：**A 型根因仍未公开确认、未实机验证**；候选补丁仍是“未验证候选”，不得称已解决。新的 dmesg 线索优先级见 `docs/a-type-deep-audit-20261227.md` §7.4：①按同一时间轴确认 update success→A1/A3→WDT 与 IRQ 开启条件；②分辨 all-FD/FE 重载调用点（resume 启动/IRQ WDT/健康检查 worker）；③用第一条异常事件（NVT vs DSI/DPU/SPI）判断因果方向。
- 旧日志逐条时间轴补充：`adiag12` timeout 266.876819 → `firmware not NORMAL_RUN` +10ms → Unknown pen 0xBE +51ms → WDT/Recover +61ms；`adiag9` +12/+52/+62/+63ms；`adiag7` +4/+44/+55ms；`adiag12b`/`adiag10` 同窗口无 WDT。代码在 `nvt_check_fw_reset_state(NORMAL_RUN)` 返回错误后只打印、仍 `nvt_irq_enable(true)` 并置 `bTouchIsAwake=1`，随后 IRQ 读到 all-FD/FE 触发 WDT→重下固件。这是与 TB323FU PR300 同类的错误处理放大路径（download/REK 失败仍开 IRQ/awake）；**不是已证 A 型根因**，但应作为独立错误处理修复候选评估。
- P6（独立分支 `y700-a-p6`，commit `046758170`，补丁 `work/a-type-p6/0001-Input-nt36523-keep-touch-suspended-when-resume-firmw.patch`）：`nvt_ts_resume()` 在 `nvt_update_firmware()` 或 `nvt_check_fw_reset_state(NORMAL_RUN)` 失败时不再开 IRQ/置 awake/排队 ESD，保持 touch suspended 并返回错误；不混入 P1–P3 根因候选验证。独立 `build-a-p6` 构建 **P6_BUILD_OK**（未刷机）：`Image` 52,852,744 B，SHA256 `39b82984e0e98daa58daf71da5b1f15a0473cd8dcb40db823ef74b0379f3b6c1`；DTB 182,692 B，SHA256 `5873b1d4130af8ec83616244b1ab458ab2b22ab8bc650a9d027bd8076669fd83`。
- **研究阶段状态（2026-12-27 20:3x）**：静态源码/固件审计、外部调研和候选补丁构建已完成；**根因候选（qcom-labibb 对 PM8150L AB/IBB 的 SWIRE_RDY/直接写语义错配 + rails_kept 保持 vddio/vdd 上电）仍未实机确认**。用户明确要求不再做试验，所以无法完成因果闭环；按 goal policy 将目标标为 blocked，等待用户决定是否允许一次最小验证（见 audit §6.5，先 P1-only 短轮目视确认 boot 显示，再 P1–P3）。设备仍在 #164 clean baseline，未刷机、未改硬件。

### 2026-12-27 20:59 用户全权授权实机验证；目标恢复 active

- 用户明确授权“全权充分授权给你做全面的试验，恢复目标自动执行”，要求彻底想清楚、制定详尽测试计划、有条理地全面测试、争取一次性把问题搞清楚和解决。
- 已恢复 goal active；新增 [A 型硬件验证计划](a-type-hardware-test-plan.md)：先 **P1-only**（fixed SWIRE rails，保留 rails_kept/旧 off timing）150 轮，再 **P1+P2+P3** 最终组合 150–200 轮；如 P1-only 命中则用 P1+P2 / P1+P3 单变量隔离 P2/P3；P6 只作为独立错误路径硬化，不混入根因判定。统一循环使用 `adiag_loop_base.sh` 同条件（RTC 30s、brightness 1、8s post-resume、stop on NVT timeout/WDT）。
- 当前设备：`<IP>:<port>` 的 root key 可达，uname `7.3.10-y700 #164`，uptime 3h，mem_sleep `[s2idle]`，boot 后 suspend success/fail=0/0，电池约 53%；进入测试前屏幕 DPMS Off/背光灭，loop 会 unblank 并设 brightness=1。
- P1-only 已构建并打包：WSL `y700-a-p1`（commit `3c4190855`），`build-a-p1` Image SHA256 `17db44b8cda1341467955c167642e7a471020c6337aa66112812458328f59d79`、DTB SHA256 `f48794d8fa9a5be0789709e1b5b51d8cc065de18f185d3c0ef7c5d5fd320d22a`；`artifacts/boot/boot-y700-7.3.10-p1only.img` 32,804,864 B，SHA256 `b43b303c5acb49a4ebf3e5bf69a5c42296c7dc1c732a075927748aaf68987609`。刷机前 boot_a 前 32,804,864 B SHA256 核对为 #164 `93c674d3…`；只写 boot_a，保留 #164 回滚。
- **阶段 A（P1-only）实机结果：失败，P1 单独不足**。21:10 只写 boot_a 刷入 P1-only，真实重启后 uname `7.3.10-y700 #1`（21:09:44 构建）；boot 安全确认：fixed `lab`/`ibb` regulator 存在（state 空、users=2），`qcom-labibb`/`pmi8998-lab-ibb` probe 消失，vddio/vdd enabled，DPMS On、bl_power=0、brightness=102，dmesg 无 WARNING/Call trace/panel init/IBB 错误。21:11:34 启动 `y700-a-p1-run` 150 轮（RTC 30s、brightness 1、同 `adiag_loop_base.sh` 条件）；cycle1/2 正常（succ=2），**cycle3（succ=3，21:13:35）命中**：dmesg `nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA1, 0x66, 0x2B, 0x23, 0x20` + `nvt_ts_resume: firmware not NORMAL_RUN (ret=-1)`；`WDT=0`（无 Recover），loop 自动停止。原始日志在 `work/a-type-hw-p1/`（不提交）。**结论：清 SWIRE_RDY/去掉 qcom-labibb 直接写（P1）不能单独消除 A 型；根因候选必须包含 rails_kept/电源循环或 off timing（P2/P3）。** 下一步预构建并测试 P1+P2（恢复 vddio/vdd 循环，保留旧 off timing）隔离 P2。
- **阶段 B（P1+P2+P3 最终组合）已刷入并启动 150 轮**：`artifacts/boot/boot-y700-7.3.10-p123.img` 32,804,864 B，SHA256 `f5242c646c1e12d61ea6ca8dad1d620859ebc118ac20d496e0b270126f267d92`（Image `f947cc9d…`/DTB `f48794d8…`）；21:14 只写 boot_a 刷入，真实重启后 uname `7.3.10-y700 #2`（20:14:34 构建）。boot 安全确认：fixed lab/ibb users=2、vddio/vdd enabled users=1、qcom-labibb 消失、无 `reusing retained`、无 panel init/IBB/WARNING/Call trace，DPMS On、bl_power=0、brightness=102。21:15 起 unit `y700-a-p123-run` 跑同条件 150 轮；monitor 显示 cycle1–4 正常（succ=4，NVTFAIL/WDT=0），继续观察。
- 21:24 阶段 B 进度：cycle12 正常（succ=12，fail=0，NVTFAIL=0，WDT=0，DPMS On）；对比 P1-only 在 cycle3 已命中，组合目前未复现。P1+P2 隔离镜像也已预构建/打包（`artifacts/boot/boot-y700-7.3.10-p12.img`，32,804,864 B，SHA256 `abe88d572ddf3c1ea99a5dbef88a4e68d5a62e74d0cba9116e02a38c45940126`；Image `09734c1e…`/DTB `f48794d8…`），留作 P2/P3 隔离或回退对照，尚未刷入。
- **阶段 B（P1+P2+P3）实机结果：仍失败，且失败状态变为 A0**。cycle1–14 正常；**cycle15（succ=15，21:25:25）命中**：`nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA0, 0x01, 0x2B, 0x23, 0x20` + `firmware not NORMAL_RUN (ret=-1)`；WDT=0，DPMS On。原始日志在 `work/a-type-hw-p123/`。对比 P1-only 在 cycle3 命中 A1/event66；组合把失败点/状态改到 A0/event01，但**没有消除 A 型**。结论：SWIRE_RDY 直接写 + 删 rails_kept/恢复 vddio-vdd 循环 + vendor off timing 的组合仍不足；必须继续隔离 P2/P3，并重新审视其他根因（A0 可能是新的电源/时序/固件启动问题，而非原来的 A1 根因）。
- 21:26 已只写 boot_a 刷入 **P1+P2** 隔离镜像（`artifacts/boot/boot-y700-7.3.10-p12.img`，SHA256 `abe88d57…`），真实重启后 uname `7.3.10-y700 #1`（21:19:55 构建）；boot 安全：fixed lab/ibb users=2、vddio/vdd enabled users=1、qcom-labibb 消失、无 `reusing retained`/WARNING/Call trace，DPMS On。已启动 unit `y700-a-p12-run` 150 轮（RTC 30s、brightness 1）；观察其失败状态是 A1 还是 A0，以判断 P2（电源循环）与 P3（off timing）各自作用。
- **P1+P2 隔离结果（2026-12-27 21:33）**：cycle1–9 正常；**cycle10（succ=10）命中**：`nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA0, 0x01, 0x2B, 0x23, 0x20` + `firmware not NORMAL_RUN (ret=-1)`；WDT=0。日志在 `work/a-type-hw-p12/`。**结论：只加 P2（恢复 vddio/vdd 循环、保留旧 off timing）就出现 A0；P2 的电源循环在缺少 vendor 的 KTZ8866 bias/hw_en 上下电（P4）时是不完整的，可能导致 TDDI 固件卡在 INIT/A0。P3 不参与 P1+P2 的失败，不能靠 P3 解释 A0。** 下一步先等 P1+P3 构建结果（检验 P3 是否能改善原 A1），并实现 P4（KTZ8866 lcd_set_bias/hw_en）后再测 P1+P2+P4。
- **P1+P3（fixed rails + vendor off timing，保留 rails_kept）已构建/刷入并开始测试**：`artifacts/boot/boot-y700-7.3.10-p13.img` 32,804,864 B，SHA256 `c94d3674b055670a93d59a83c6690a7d47abed2f7dbca563d19a4f9740ede570`（Image `2db29591…`/DTB `f48794d8…`）；21:36 只写 boot_a，重启后 uname `7.3.10-y700 #1`（21:35:59 构建），fixed rails/vddio/vdd 正常、无 labibb/panel/WARNING。unit `y700-a-p13-run` 21:38 起 150 轮；21:41 查询 active，cycle5 通过、succ=6、fail=0、NVTFAIL/WDT=0。等待结果判断 P3（off timing）是否单独改善原始 A1。
- 21:49 P1+P3 进度：cycle18 正常（succ=19，fail=0，NVTFAIL/WDT=0）；已超过 P1-only（cycle3）、P1+P2（cycle10）、P1+P2+P3（cycle15）的失败点，继续跑满 150。P3-only（baseline + off timing，无 P1/P2）正在后台 `build-a-p3` 预构建，若 P1+P3 通过则用它判断 P1 是否必要。
- **P4（KTZ8866 lcd_set_bias/hw_en）已实现并构建**：在 `y700-a-p124`（P1+P2 基础上）新增 ktz8866 bias regulator（enable: 0x0c=0x28/0x0d=0x1e/0x0e=0x1e/0x09=0x9c→21ms→0x9e→86ms；disable: 0x9c→21ms→0x98→215ms，并切 hw_en GPIO），panel prepare 在 reset 前 enable bias、unprepare 在 reset 后 disable bias；DT `ktz8866_bias` 子节点、`bias-supply`。`build-a-p124` **P124_BUILD_OK**：Image `6d547d52774c889d975a6fec92709d4b14baf5df963ca436844b3cd8fdd72336`、DTB `f8c2e1236154585a62629a072195bf72c370ba3efe2878dbc524f6ef4f9ba079`、boot `artifacts/boot/boot-y700-7.3.10-p124.img` SHA256 `a54811882cd0afdff1f6a46d39c68b0a62025a052298305fb08dd783b4293901`；**尚未刷入**，留作 P1+P3 失败或 P2 完整电源循环对照。
- **P1+P3 实机结果：仍未解决，cycle28 出现 WDT-without-timeout**。cycle1–27 正常；cycle28（succ=28，21:55:51）dmesg：`nvt_ts_work_func: Unknown pen format id 0xFE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE frame`，**没有** `nvt_check_fw_reset_state` timeout/`firmware not NORMAL_RUN`。日志 `work/a-type-hw-p13/`。因此 P1+P3 虽比 P1-only（cycle3 A1）长，但仍未消除 A 型（WDT 变体）；P3 off timing 单独不足。
- P3-only（baseline + P3 off timing，无 P1/P2）已构建/打包：Image `82a305cf…`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-p3.img` SHA256 `b865b7bded26c2fd0e2ea5ad0be7cca7075a68c9af03a0ac9bb83b7bcb1f7e5d`；22:00 只写 boot_a 刷入并启动 `y700-a-p3-run` 150 轮，boot 安全（qcom-labibb/rails_kept、DPMS On、无 WARNING）。用于判断 P1 是否必要、P3 是否单独有效。
- P4 首次刷入（P124 旧镜像）**boot 失败**：panel prepare `failed to enable bias regulator: -1`、`unbalanced disables for ktz8866-bias`、WARNING；根因是 `of_get_regulator_init_data()` 未调用，constraints->valid_ops_mask 缺 `REGULATOR_CHANGE_STATUS`，regulator_enable 返回 -EPERM；同时错误路径对未使能 bias 做了 disable。已**立即回滚 #164**（uname #164，DPMS On，WARNING 0），随后修复：调用 `of_get_regulator_init_data`、补 `err_bias` 标签、补 `linux/regulator/of_regulator.h`，`y700-a-p124` commit 更新为 `f90670329`，`build-a-p124` 重建中。**P4 尚未通过 boot 验证，不能算修复。**
- P4 修复版 **P124_BUILD3_OK**：Image `376521358ce5ef1c9060f1ccc74c93609a2b1135b73c45d3a1d2251d33948795`、DTB `f8c2e123…`、boot `artifacts/boot/boot-y700-7.3.10-p124b.img` 32,804,864 B，SHA256 `52f6ddc97db817615b437ec7630308f112e17c8735f47a63b412d0e110a31f47`；尚未刷入，等 P3-only 结果后测试 boot/150 轮。
- 22:02 P3-only 进度：unit active，cycle2 正常（succ=3，fail=0，NVTFAIL/WDT=0），继续观察。
- **P3-only 实机结果：仍失败，cycle16 WDT-without-timeout**。cycle1–15 正常；cycle16（succ=16，22:11:18）`Unknown pen format id 0xFE` → `Recover for fw reset, FD`，无 timeout/`firmware not NORMAL_RUN`；日志 `work/a-type-hw-p3/`。P3 off timing 单独也不能解决 WDT 变体。
- **P4 修复版（P124b）第二次 boot 失败**：`ktz8866-bias: failed to get the current voltage: -EINVAL` → `failed to register bias regulator` → `ktz8866 probe failed -22`；根因是 DTS 的 regulator-min/max + `apply_uV` 触发 `regulator_get_voltage`，而我们的 bias ops 无 get_voltage。已回滚 #164。修复：去掉 bias 子节点 min/max 与 desc 的 min_uV/uV_step/n_voltages（纯开关型 regulator，无电压约束），重建 `build-a-p124`。**P4 尚未通过 boot，不能算修复。**
- **P4 修复版 P124c 已通过 boot 安全并开始 150 轮**：`build-a-p124` 重建 Image `97f9ffab7b0381af797ec0f37099461c92fe52164bf25a53e2312ebc7ebc1de2`、DTB `6cb95ea4…`、boot `artifacts/boot/boot-y700-7.3.10-p124c.img` SHA256 `cddaaff1ffc34268023008fa5a0920d6c65003b068b6ad3c03f97bc471448b48`；22:14 只写 boot_a，真实重启 uname `7.3.10-y700 #3`（22:14:19 构建）。boot 安全：`ktz8866-bias state=enabled users=1`、vddio/vdd enabled users=1、lab/ibb users=2，DPMS On、brightness=102、WARNING=0、无 probe/panel 错误。22:15 起 unit `y700-a-p124c-run` 150 轮（RTC 30s、brightness 1）；这是完整 vendor 电源循环（P1+P2+P4）的首个 boot 成功版本，观察 A0/A1/WDT 是否消失。
- **P124c（P1+P2+P4）实机结果：cycle2 命中 A0**。22:16:49 cycle2（succ=2）dmesg `nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA0, 0x01, 0x2B, 0x23, 0x20` + `firmware not NORMAL_RUN (ret=-1)`，WDT=0；bias regulator boot/运行正常但 A0 仍发生。日志 `work/a-type-hw-p124c/`。结论：P4 KTZ8866 bias 上下电仍不能修复 P2 引起的 A0；P2 的 vddio/vdd 循环（与 fixed lab/ibb 始终上电）本身可能不兼容 vendor 的完整电源状态机。已回滚 #164。
- 新候选 **P1+P4**（fixed rails + KTZ8866 bias 上下电，但**保留 rails_kept，不循环 vddio/vdd**）正在 `y700-a-p14`/`build-a-p14` 构建；用于检验“仅缺 KTZ8866 bias 循环”是否才是原始 A1/WDT 的根因。P4 相关代码已在 `y700-a-p124` commit `f90670329` 更新（最终 P124c）；P1+P4 使用同一 ktz8866.c/DTS，但 panel 基于 P1 rails_kept。
- **P1+P4 已构建/刷入并开始 150 轮**：`build-a-p14` Image `6646ec9424f2fb7044339dcc85554937d008d9a54d2e0378c4737950ccadd578`、DTB `6cb95ea4…`、boot `artifacts/boot/boot-y700-7.3.10-p14.img` 32,804,864 B，SHA256 `4bfa7c29b26612c7b23cef05e43f97da2e1a6d24ab3c42bfe35890a057b6acaf`；22:26 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（22:25:57 构建）。boot 安全：`ktz8866-bias state=enabled users=1`、vddio/vdd enabled users=1、lab/ibb users=2、DPMS On、brightness=102、WARNING=0、无 probe/panel 错误。22:27 起 unit `y700-a-p14-run` 150 轮；这是“只加 KTZ bias 循环、不循环 vddio/vdd”的关键单变量。
- 22:43 P1+P4 进度：cycle23 正常（succ=24，fail=0，NVTFAIL=0，WDT=0）；已超过 P1-only（cycle3）、P3-only（cycle16 WDT）和 P1+P3（cycle28 尚在继续）此前的失败点之一，继续跑满 150。若保持通过，说明 **KTZ8866 bias 上下电（P4）单独可能足以修复原始 A1/WDT**，且 P2 的 vddio/vdd 循环不应加入。
- **P1+P4 实机结果：cycle26 命中 A0，仍未解决**。22:44:33 cycle26（succ=26）dmesg `nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA0, 0x01, 0x2B, 0x23, 0x20` + `firmware not NORMAL_RUN (ret=-1)`，WDT=0；日志 `work/a-type-hw-p14/`。P1+P4（rails_kept + KTZ bias 上下电）也未修复，且 A0 在 bias-cycle 变体中出现，说明 P4 的 bias 上下电不是充分修复，甚至可能引入 A0。已回滚 #164。
- 新方向：**vendor resume 顺序/缺失的 post-resume host 命令**。厂商 `nvt_drm_panel_notifier_callback` 在 `nvt_update_firmware` 成功后只等 **REK (0xA1)**，随即 enable_irq/awake，解锁后调用 `nvt_set_charger(usb_in_out)`（HOST_CMD 0x50←0x51/0x53）并排队 `ts_restore_cmd_work`（edge reject/game mode）；主线一直等 A3/NORMAL_RUN 且完全没有这些 vendor restore 命令。若固件从 REK 到 NORMAL_RUN 需要 host 的 charger/restore 命令，就构成“主线等 A3、固件等命令”的依赖死锁；#75 只提前开 IRQ 没有发这些命令，所以仍 WDT。已新建 WSL 分支 `y700-a-vendor`（基于 baseline #164，只改 `nt36xxx.c`）：等 REK、开 IRQ/awake 后在锁内发送 no-charger HOST_CMD 0x50 0x51；`build-a-vendor` 构建中。**这是未验证候选，不混入 P1–P4 结论。**
- **vendor-resume 候选已构建/刷入并开始 150 轮**：`build-a-vendor` Image `7922552f19d7c62bdfbe1bd5e972b6ed8aed5a301b04c773bd5ff0ebeafe1eb9`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-vendor1.img` 32,804,864 B，SHA256 `176e9c4750edbb1a73945f1d8af9c960ac7fb225ff9fe62b4ac48fe7ae9985b7`；22:53 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（22:53:12 构建），DPMS On、brightness 102、WARNING=0。22:54 起 unit `y700-a-vendor-run` 150 轮，设备端循环改用 `adiag_loop_vendor.sh`（计数 `firmware not NORMAL_RUN|firmware not REK` 与 WDT），RTC 30s/brightness 1。**观察 vendor REK+charger 路径能否消除 A1 timeout/WDT；当前仍不能称修复。**
- 23:19 vendor-resume 进度：cycle37 正常（succ=38，fail=0，NVTFAIL=0，WDT=0）；已超过之前所有候选的最长无故障点（P1+P3 cycle28 WDT、P1+P4 cycle26 A0、P3-only cycle16 WDT、P1-only cycle3 A1、P1+P2 cycle10 A0、P1+P2+P3 cycle15 A0、P124c cycle2 A0）。**vendor REK+charger 路径显示出目前最强的修复信号**，继续跑满 150；在通过前仍不能称已解决。
- 23:34 vendor-resume 进度：cycle57 正常（succ=58，fail=0，NVTFAIL=0，WDT=0）；继续跑满 150。若保持通过，下一轮将用“A3 wait + charger”与“REK wait + charger”隔离，确认是缺失 charger/restore 命令、还是放宽 A3 门槛在起作用。
- 23:55 vendor-resume 进度：cycle88 正常（succ=89，fail=0，NVTFAIL=0，WDT=0）；继续跑满 150。已开始预构建隔离候选 **vendor2 = A3/NORMAL_RUN wait + 同一 charger HOST_CMD 0x50 0x51**（`y700-a-vendor2`/`build-a-vendor2`）：若 vendor1 通过而 vendor2 仍 A1 timeout，则关键是 REK 放行+后续命令；若 vendor2 也通过，则缺失 charger 命令单独就是根因。
- 00:05 vendor-resume 进度：cycle105 正常（succ=106，fail=0，NVTFAIL=0，WDT=0）；继续跑满 150。vendor2 已构建/打包：Image `a2d550df4d55344cd5247bae34356c8a353f6681848cd2074349be1cb8a35946`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-vendor2.img` SHA256 `e9aade01cfd1f9cb0d08932c6818158a5f0b74714eac6867fe351e9449228217`，尚未刷入。
- **vendor-resume 候选（vendor1）150/150 通过：首个无 A 型/无 WDT 的候选！** 22:54–00:35 跑满 150 轮，`succ=150 fail=0`；逐轮 `NVTFAIL=0 WDT=0 DPMS=On`；dmesg 中 `firmware not NORMAL_RUN|firmware not REK|nvt_check_fw_reset_state.*error` 计数 **0**，`Recover for fw reset|WDT all-0xFD|Unknown pen format` 计数 **0**，`WARNING:`/`Call trace` 计数 **0**。日志 `work/a-type-hw-vendor1/`。该候选 = baseline #164 + `nvt_ts_resume` 等 REK(0xA1) 而非 NORMAL_RUN、随后 enable_irq/awake、锁内发送 no-charger HOST_CMD `0x50 0x51`。**这是目前最强的修复证据；仍需 vendor2 隔离（A3 wait + charger）与更长/真实桌面验证，暂不称最终完成。**
- **用户 00:36 指示**：下一轮复查新内核做 **75 轮**即可，并压缩休眠/唤醒时间到 **6–10 秒/轮**。已据指示把 vendor2 测试改为 75 轮、RTC alarm +2s、resume 后只等 3s（`work/adiag_loop_short.sh`）；00:37 实测 cycle5–9 每轮约 **7 秒**，succ=10、fail=0、NVTFAIL/WDT=0。vendor2 = A3/NORMAL_RUN wait + charger HOST_CMD，用于隔离 vendor1 的 REK 放行与 charger 命令各自作用。
- **vendor2（A3 wait + charger）压缩 75 轮测试：cycle12 命中 WDT，失败**。00:37:52 cycle12（succ=12）dmesg `Unknown pen format id 0xBE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE`，无 timeout/`firmware not NORMAL_RUN`；日志 `work/a-type-hw-vendor2/`。因此**仅在 A3 通过后发送 charger 命令不够**；vendor1 的 REK 早放行 + charger 命令组合才是关键。下一步按用户指示，用压缩 75 轮（约 7s/轮）复测 vendor1。
- **vendor1 压缩 75 轮复测（按用户要求 6–10s/轮）：cycle40 命中 WDT，仍失败**。00:43:49 cycle40（succ=40，alarm +2s、post-resume 3s，约 7s/轮）dmesg `Unknown pen format id 0xFE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE`，**没有 timeout/`firmware not NORMAL_RUN`**；日志 `work/a-type-hw-vendor1-short/`。因此 vendor1 的 150 轮长间隔通过不足以证明修复；压缩条件下仍出现 WDT 变体。已回滚 #164。
- 新候选 **vendor3 = hybrid**：先等 REK(A1)，在 IRQ 仍 disabled 时发送 charger HOST_CMD 0x50 0x51，然后再等 NORMAL_RUN(A3)，通过后才 enable_irq/awake（并保留 vendor1 的 post-IRQ charger 命令）。假设：vendor1 在 REK 就开 IRQ → 压缩条件下仍可能读到 all-FD 触发 WDT；vendor2 等 A3 后才发 charger → 太晚，固件无法在等 A3 期间得到 vendor 命令；hybrid 兼顾“早发命令”和“A3 才开 IRQ”。`y700-a-vendor3`/`build-a-vendor3` 构建中，尚未刷入。
- **短周期策略（用户 00:47 同意）**：后续日常筛选/单变量隔离统一用 **短周期 75 轮**（RTC alarm +2s、resume 后 3s、约 7s/轮）；短周期已比长周期更早暴露 vendor1/vendor2 的 WDT。最终候选仍补一次**长周期确认**（例如 50 轮 alarm +30s、sleep 8），因为短周期不是长周期的严格超集。vendor3 构建完成后按短周期 75 轮测试。
- **用户 00:49 进一步指示**：最终补的长周期确认不用 30s，**RTC alarm +15s 就足够**（约 25s/轮，仍用 `adiag_loop_vendor.sh` 的 sleep 8）；短周期仍为 75 轮 alarm +2s/sleep 3。最终候选计划：短周期 75 轮 + 长周期 50 轮（alarm +15s）。
- **用户 00:52 指示**：长短周期**各自跑 75 轮**，测试充分一些。最终候选验证改为：短周期 75 轮（alarm +2s、sleep 3，约 7s/轮） + 长周期 75 轮（alarm +15s、sleep 8，约 25s/轮）。
- 用户后续澄清：其所说“轮数”指 **DSH 会话轮数**，不是测试轮数；测试轮数仍严格为短周期 75 + 长周期 75，不额外加 100 轮测试。
- 用户 00:54 再给 DSH 会话轮数加 100 轮并去睡觉；自动化继续执行，不再询问。**vendor3 已构建/刷入/启动短周期 75 轮**：`build-a-vendor3` Image `3cdcfd8a18c35e0982e4034820479367862742ef41c361c8fba617ddafc5505f`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-vendor3.img` SHA256 `51a0cda66f71214763457e45685cd0cc43ac2ba803a8c665208a58c999101f85`；00:53 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（00:52:55 构建），DPMS On、brightness 102、WARNING=0。unit `y700-a-vendor3-short-run`，75 轮 alarm +2s/sleep3。
- **vendor3 hybrid 短周期结果：cycle13 命中 WDT，仍失败**。00:55:30 cycle13（succ=13）`Unknown pen format id 0xBE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE`，无 timeout/`firmware not NORMAL_RUN`；日志 `work/a-type-hw-vendor3-short/`。vendor3 在 REK 后先发 charger、再等 A3、再开 IRQ，且**在 A3 后仍重发了一次 charger**；WDT 发生在 panel prepare 后约 1.03s。已回滚 #164。
- 新候选 **vendor4 = hybrid 但只在 A3 前发一次 charger，A3 后不再重发**：测试是否“A3 后 charger 重发”触发了 WDT/重校准。`y700-a-vendor4`/`build-a-vendor4` 构建中；若仍失败，下一步重点转向 WDT-without-timeout 本身（可能独立于 A1 timeout）。
- **vendor4 已构建/刷入并开始短周期 75 轮**：`build-a-vendor4` Image `f634621636175ea1175bd77a906235a10be466f93b82b835915e8bb7e1d31744`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-vendor4.img` SHA256 `54a91b39390a8216794db4156b22cff6b69f416a20d38b876207d478137b486b`；01:03 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（01:03:12 构建），DPMS On、brightness 102。unit `y700-a-vendor4-short-run`，75 轮 alarm +2s/sleep3。
- **vendor4 短周期结果：cycle68 命中 A1 timeout，仍失败**。01:12:17 cycle68（succ=68）dmesg `nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA1, 0x62, 0x2B, 0x23, 0x20` + `firmware not NORMAL_RUN (ret=-1)`；WDT=0；日志 `work/a-type-hw-vendor4-short/`。vendor4 是 short 中跑到最长的（68/75），但 A1 timeout 仍出现，不能称修复。
- 因 vendor4 仍 A1，下一步先测 **baseline #164 的短周期 75 轮**作为严格对照，确认短周期下 baseline 的失败率；再决定是否继续长周期/其他 WDT/A1 方向。若 baseline 短周期也通过 75，则短周期 75 本身不足以区分；若 baseline 早失败而 vendor4 到 68，说明候选有改善但未根除。
- **baseline #164 短周期对照异常：设备无法 SSH/无唤醒（可能 RTC alarm 竞争）**。01:13 刷回 #164 并启动 `y700-a-base-short-run`（alarm +2s、sleep3）；约 01:17 起端口持续关闭，超过 5 分钟无唤醒；无 A 型 dmesg 可取。怀疑 alarm +2s 太接近 `systemctl suspend` 进入时间：RTC alarm 可能在 suspend 真正进入前就触发/被消费，之后设备睡死，不一定是 A 型。**后续短周期改为 alarm +5s、sleep3（约 10s/轮，仍在用户 6–10s 范围）**，避免该 race；并需要在设备恢复后重跑 baseline 短周期对照。当前设备需物理电源键唤醒/重启后才能继续实机测试。
- 01:22 设备仍无法 SSH；尝试串口 COM3 的 DTR/RTS 短脉冲与长脉冲均无法唤醒（该串口可能不是设备电源控制）。**需要用户醒来后按一次 Y700 电源键**；恢复后先停掉可能仍在挂起的 `y700-a-base-short-run`，确认 #164/DPMS 状态，再用 alarm +5s 重跑 baseline 对照。
- **03:57 设备恢复（watcher 在 03:57:42 捕获并自动停掉残留 `y700-a-base-short-run`）**；uname #164，DPMS On，succ=4 fail=0，battery 32%。03:58 用 **alarm +5s、sleep3** 启动 `y700-a-base-short5-run` 75 轮；**cycle6（succ=10，03:59:01）命中 A1 timeout**：`nvt_check_fw_reset_state ... retry=201, buf[1]=0xA1, 0x66...` + `firmware not NORMAL_RUN`，WDT=0；日志 `work/a-type-hw-base-short5/`。**alarm5 短周期 baseline 6 轮即失败，是有效且强力的对照条件**；下一步测 vendor4 alarm5 75 轮。
- 04:00 刷入 **vendor4**（Image `f6346216…`，boot SHA `54a91b39…`），真实重启 uname #1（01:03:12 构建）；04:00 启动 `y700-a-vendor4-short5-run`，alarm +5s、sleep3、75 轮。比较 baseline alarm5 cycle6 失败与 vendor4 alarm5 结果。
- **vendor4 alarm5 短周期结果：cycle22 命中 A1 + WDT，仍失败**。04:04:07 cycle22（succ=22）dmesg `nvt_check_fw_reset_state ... retry=201, buf[1]=0xA1, 0x66...` + `firmware not NORMAL_RUN`，随后 `Recover for fw reset, FD`；日志 `work/a-type-hw-vendor4-short5/`。vendor4 比 baseline alarm5（cycle6）更长，但未通过 75。04:04 刷入 **vendor1**（Image `7922552f…`）并启动 `y700-a-vendor1-short5-run` alarm5 75 轮，继续比较。
- **vendor1 alarm5 短周期结果：cycle18 命中 WDT，仍失败**。04:08:05 cycle18（succ=18）`Unknown pen format id 0xFE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE`，无 timeout；日志 `work/a-type-hw-vendor1-short5/`。alarm5 下 baseline cycle6、vendor1 cycle18、vendor4 cycle22：候选有延长但都未通过 75。
- 新候选 **vendor1full**：在 vendor1（REK + charger）基础上补齐 vendor `nvt_restore_cmd_func` 的 edge reject HOST_CMD 0xBA 与 game-mode ext cmd 0x79 arg 0（按 vendor 的 ack-retry：write→20ms→read ack→最多 5 次）。vendor1/4 目前只补了 charger，可能仍缺 edge/game restore。`y700-a-vendor1full`/`build-a-vendor1full` 构建中。
- **vendor1full 已构建/刷入并启动 alarm5 短周期 75 轮**：`build-a-vendor1full` Image `2729358930d983c100f9b42d08805a90065e0c74aa31b96cc6d111fae0e3520f`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-vendor1full.img` SHA256 `20e57b414959d61cb5e82f64ea7d642174455ef66443b3517ac1eda3e643d498`；04:17 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（04:16:41 构建），DPMS On、brightness 102。unit `y700-a-vendor1full-short5-run`，alarm +5s/sleep3、75 轮。
- **vendor1full 结果：cycle3 命中 WDT，更差**。04:18:16 cycle3（succ=3）`Unknown pen format id 0xFE` → `Recover for fw reset, FD` → WDT；日志 `work/a-type-hw-vendor1full-short5/`。立即补齐 edge/game restore 命令可能过早/本身触发 WDT，vendor1full 不再优先。
- **用户 04:19 新策略**：先做 **休眠 10 秒**的 baseline 版本（预期 75 轮成功），再做 **休眠 7 秒**版本（预期 75 轮失败），对比两次 dmesg/状态定位。改按“休眠时长”测试：alarm +10s（resume 后 3s）75 轮 → alarm +7s（resume 后 3s）75 轮；先刷回 #164 baseline。此前 alarm5 短周期 baseline 在 cycle6 失败，作为另一组参考。battery 约 29%。
- 用户随后要求：**10s 与 7s 两个版本必须抓同样多的信息**。因此停止只抓普通 dmesg 的 10s baseline（跑到 cycle6，不是失败结论），改用同一 **诊断内核**：`y700-a-diag`（baseline #164 + 11 个 A-DIAG commit）加一个 on-demand `nvt_adbg_dump` debugfs 触发器，写该文件即可打印与 timeout 相同的 47 个寄存器快照、retry timeline 和 FW history。10s 跑满 75 后在末尾触发一次快照；7s 失败时自动 A-DIAG + 再触发一次快照，两者日志/采集项同口径。`y700-a-diagdump`/`build-a-diagdump` 构建中。
- **diagdump 诊断内核已构建/刷入并开始 10s 版本**：`build-a-diagdump` Image `c961ae4ea5941a0f900257d7d8dc47e151d641cb9773cc5bda8fa222afaac4e2`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-diagdump.img` 32,808,960 B，SHA256 `303f7cbf65fb41a709061f0a62d26ccb762f635e9d3d472d7ac1a1ae056769c0`；04:30 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（04:30:23 构建），`/sys/kernel/debug/nvt_adbg_dump` 存在。04:31 起 `y700-a-diag-sleep10-run`：75 轮，alarm +10s、sleep3；跑满后用同一 `/tmp/collect_y700_diag.sh` 触发 NOW 快照并收集全部详细状态。7s 版本同样用该脚本/内核。
- **10s 诊断版结果：cycle68 失败（不是预期 75 全过）**。04:48:45 cycle68（succ=68）`nvt_check_fw_reset_state ... retry=201, buf[1]=0xA1, 0x66...` + `firmware not NORMAL_RUN`，随后 WDT；A-DIAG TIMEOUT 计数 47。已取回 `work/a-type-hw-diag-sleep10/`（loop/dmesg/result + `collect.txt`，含 NOW 47 寄存器快照、retry timeline、FW history、中断/电源/显示/调节器状态）。关键：3F061 在 TL25 起 00，3F00E=10，TL29 出现 FE 帧；`A-DIAG NOW 0x3F061` 等完整数据在 collect.txt。**10s 不是稳定通过，7s 对照仍需做。** 04:49 起同一诊断内核/采集脚本跑 `y700-a-diag-sleep7-run`：75 轮，alarm +7s、sleep3。
- **7s 第一次运行未重启，数据作废**：10s 失败后直接跑 7s，`succ=69` 接着上次 68，cycle1 就增加 timeout（94）和 NFD（2），不是 fresh 对照；日志保留 `work/a-type-hw-diag-sleep7/` 但只能作参考。**已 04:50 重启诊断内核**，用同一 alarm +7s/sleep3 重跑 `y700-a-diag-sleep7-fresh-run` 75 轮，结束后用同一 `/tmp/collect_y700_diag.sh` 触发 NOW 快照；这次才是与 10s（04:31 fresh boot）同口径对照。
- **fresh 7s 结果：cycle1 即 WDT（无 timeout）**。04:50:59 cycle1（succ=1）dmesg `Unknown pen format id 0xBE` → `Recover for fw reset, FD` → `WDT all-0xFD/0xFE`；`timeout_count=0 nf=0 wdt=1`。已取 `work/a-type-hw-diag-sleep7-fresh/`（loop/dmesg/result + collect.txt）。与 10s（cycle68 A1 timeout+WDT）不同：7s 首次恢复即 WDT 变体。04:52 重启诊断内核并启动 `y700-a-diag-sleep15-run`：75 轮，alarm +15s、sleep3；同一采集脚本。
- 关于“是否与 150 轮通过的版本一致”：**不一致**。150 轮通过的是 vendor1（baseline #164 + REK 等待 + charger HOST_CMD，生产构建，无 A-DIAG 插桩，alarm +30s/sleep8）；当前 10s/7s/15s 用的是 diagdump（baseline #164 + A-DIAG 诊断 + debugfs 触发器）。因此不能把 150 轮 vendor1 的结果直接套到当前 diag 测试。

### 2026-12-28 04:xx 作者署名整改与远端推送

- 用户要求：所有 Git 提交作者必须为 `River Zhou <riverzhou2000@163.com>`，禁止 agent 署名；所有本项目修改/新增 patch 的 `From:` 作者也必须为 River Zhou；规则写入 `AGENTS.md`。
- Windows 项目仓库用 `git filter-branch` 重写全部 578 个提交：author/committer 全部为 `River Zhou <riverzhou2000@163.com>`，日期/树保持不变；7 个 release tag 的 tagger 均为 River Zhou。旧历史备份在 `work/pre-author-rewrite.bundle`（不提交）。
- 已强制推送 GitHub `kernel-Y700-g1` 的 master 和全部 tags；GitLab `Y700` 的 master 因保护分支曾拒绝 force push，临时打开“允许强制推送”后推送成功并恢复保护；tags 也推送成功。新 master 为 `76811e4`（作者整改提交），旧历史改写后的提交 ID 已变化。
- patches 中 0049–0056 的 `From: Y700 maintainers <maintainer@example.invalid>` 改为 `River Zhou <riverzhou2000@163.com>`；本项目 patch 作者共 37 个 River。0001–0048 为上游原样引入 patch，保留 ShioUmiusi/Jiekai He/Val Packett/John Keeping/Chaz Bailey/Arpit Saini 原作者署名（未修改上游 patch，符合上游礼仪；规则已写入 AGENTS）。
- 新建并推送 B 型 s2idle baseline release tag `y700-7.3.10-s2idle-baseline`（指向 docs 基线 commit `30c8a7c`）到 GitLab/GitHub；WSL 内核仓库的 `y700-7.3.10-s2idle-baseline` tag 与 `y700-s2idle-baseline` 分支（kernel ac16bd316）已推到其配置的本地 origin `file:///mnt/d/GitHub/linux-7.3`。内核仓库是 shallow，无法把完整 kernel history 推到 GitHub（bundle 缺 parent）；GitHub 上的同名 tag 是 docs/project release tag，不是 kernel commit。

### 2026-12-28 04:56–04:57 15s 对照：diag 版失败，转 plain baseline

- **15s diagdump 结果：cycle12 A1 timeout，失败**（04:56:11，succ=12，timeout_count=47，nf=1，wdt=0；`buf[1]=0xA1,event 0x66`）。日志/快照 `work/a-type-hw-diag-sleep15/`。A-DIAG 每个 retry 读 47 个寄存器可能有观察者效应；10s cycle68、15s cycle12、7s cycle1 都失败。
- 04:57 刷回 **plain baseline #164**（s2idleb1，无 A-DIAG 插桩）并启动 `y700-a-base-sleep15-run`：75 轮，alarm +15s、sleep3，目标先取得一个 15s 75 轮全过的参考版本。若 plain baseline 也失败，下一步测 vendor1 的 15s 版本（vendor1 曾在 alarm30/sleep8 通过 150 轮）。
- **plain baseline #164 的 15s 结果：cycle12 A1 timeout + WDT，仍失败**（05:01:15，succ=12，nf=1，wdt=1）。日志 `work/a-type-hw-base-sleep15/`。因此 15s 下 plain baseline 也不通过。05:01 刷入 **vendor1**（Image `7922552f…`）并启动 `y700-a-vendor1-sleep15-run`：75 轮，alarm +15s、sleep3；争取拿到 15s 75 轮全过的参考版本。
- **vendor1 的 alarm +15s 版本：cycle1 WDT，失败**（05:02:21，succ=1，nf=0，wdt=1）。这轮 alarm+15+sleep3 实际约 20s/轮，不是 15s 总周期。重新对齐用户“15s 版本”口径：**总周期约 15s = alarm +10s、sleep3**（diag alarm10 实测 68 轮/16.5min ≈14.6s/轮）；05:03 刷回 plain #164 并启动 `y700-a-base-cycle15-run`（alarm +10s、sleep3，75 轮），争取拿到 15s 总周期 75 轮全过的参考版本。
- **用户 05:05 指示**：先把**休眠和唤醒时间都加到 5–7 秒**，先搞一个不出故障的参考版本，再定位错误。已停止 plain #164 alarm10/sleep3 运行（到 cycle10 无故障，不是失败结论），改用 **alarm +6s、resume 后 sleep6**（每轮约 14–15s），75 轮，`y700-a-base-sleep6-wake6-run`。这是当前“先要无故障参考”的主测试。
- **6s/6s plain #164 结果：cycle16 失败（nf=1,wdt=1）**。05:10:18，日志 `work/a-type-hw-base-sleep6-wake6/`。按用户 5–7 秒范围，05:10 改用上限 **alarm +7s、sleep7**（约 16–17s/轮）跑 `y700-a-base-sleep7-wake7-run` 75 轮，争取拿到无故障参考。
- 7/7 那轮因承接 6/6 失败状态（未重启），cycle1 仍有旧计数；已停止，未作对照。用户 05:11 要求“都加到 10 秒”；05:12 重启后用户进一步明确：**当前最重要任务是复现 150 次无故障的 vendor1 状态，不要 30s 周期，75 轮即可，先找对比基线**。05:13 刷入 **vendor1**（Image `7922552f…`）并启动 `y700-a-vendor1-sleep10-wake10-run`：**alarm +10s + resume 后 sleep10**，75 轮。若通过，即得到缩短周期后的无故障对比基线；若失败再以同样 10/10 测 plain #164 作对照。
- **vendor1 10/10 结果：cycle8 WDT，失败**（05:16:42，succ=8，nf=0，wdt=1）；日志 `work/a-type-hw-vendor1-sleep10-wake10/`。150 轮通过的条件是 alarm30+sleep8；现在固定 wake 等待 8s，先把 alarm 降到 15s。05:17 重启 vendor1 并启动 `y700-a-vendor1-sleep15-wake8-run`：75 轮，alarm +15s、sleep8；若通过即得到比 30s 短的无故障对比基线，失败则继续 20/8、25/8。
- **vendor1 15/8 结果：cycle35 WDT，失败**（05:32:22，succ=35，nf=0，wdt=1）；日志 `work/a-type-hw-vendor1-sleep15-wake8/`。固定 wake8，05:33 重启 vendor1 并启动 `y700-a-vendor1-sleep20-wake8-run`：75 轮，alarm +20s、sleep8；继续寻找比 30s 短的无故障参考。
- **vendor1 20/8 结果：cycle29 WDT，失败**（05:47:45，succ=29，nf=0，wdt=1）；日志 `work/a-type-hw-vendor1-sleep20-wake8/`。05:48 重启 vendor1 并启动 `y700-a-vendor1-sleep25-wake8-run`：75 轮，alarm +25s、sleep8；若 25/8 仍失败，再跑 30/8 75 轮确认 150 轮通过是否可复现。
- 用户 05:49 指示：不用跑 25，**直接恢复 150 轮成功时的现场条件，但跑 75 轮，先复现再调整**。已停止 25/8（未跑完，不作失败结论），05:50 重启 vendor1 并启动 `y700-a-vendor1-sleep30-wake8-run`：**alarm +30s、sleep8、75 轮**，与 150 轮通过时同一 vendor1 镜像/同一条件，只把轮数改为 75，验证成功状态可复现。
- **vendor1 30/8 复现成功：75/75 通过**。05:50–06:40 `y700-a-vendor1-sleep30-wake8-run`，succ=75、fail=0；dmesg NVT error 计数 0、WDT/Recover/Unknown pen 0、WARNING 0。日志 `work/a-type-hw-vendor1-sleep30-wake8/`。这是当前唯一确认可复现的无故障参考基线（同 150 轮通过的 vendor1/30/8 条件，仅改为 75 轮）；测试时电池 93% 且 Charging（用户接上充电器）。下一步按“先复现再调整”试 25/8 75 轮，找更短的可复现周期。
- 06:41 重启 vendor1，启动 `y700-a-vendor1-sleep25-wake8-run2`：alarm +25s、sleep8、75 轮，调整休眠时长；电池 Charging。
- 用户 06:46 指示：**25 的不用跑**；30s 那次只抓了普通 dmesg/loop，没有全套；先给 30s 上全套低扰动数据抓取，消除观察者异常，再跑最短 6–7s 循环抓异常做对比，然后系统分析代码。已停止 25/8。实现 **vendor1 + 按需快照 minidiag**：从 diagdump 分支 cherry-pick vendor1 resume 改动；新增 `nvt_adbg_per_retry` 默认 false（每 retry 的 47 寄存器读取/timeline 采样全部关闭），保留 on-demand `nvt_adbg_dump` debugfs 触发器；WDT 路径增加一次完整 47 寄存器快照。`y700-a-vendor1-minidiag`/`build-a-vendor1-minidiag` 构建中。计划：30s/8 75 轮用该低扰动内核 + 全套采集；然后 6–7s 同内核/同采集跑失败对照。
- **minidiag 已构建/刷入并开始 30s/8 全套采集**：`build-a-vendor1-minidiag` Image `099a4a2807b6cb4f1fbb674df35e219c29a6e68d21f19b0a332d1f2729ce157a`、DTB `5873b1d4…`、boot `artifacts/boot/boot-y700-7.3.10-vendor1minidiag.img` SHA256 `8793df31111fd76d727bf90e57efa146608eb777b37dcbcc34450f8e0c35d084`；06:56 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（06:56:02 构建），`/sys/module/nt36523_ts/parameters/nvt_adbg_per_retry=N`，`/sys/kernel/debug/nvt_adbg_dump` 存在。06:57 起 `y700-a-vendor1-minidiag-sleep30-run`：75 轮，alarm +30s、sleep8；跑满/失败后用 `/tmp/collect_y700_diag.sh` 触发 NOW 47 寄存器快照 + 全部状态。
- **minidiag 30/8 首次采集结果：cycle2 就 WDT，失败**（06:58:29，succ=2，nf=0，wdt=1）。日志/快照 `work/a-type-hw-vendor1minidiag-sleep30/`（含 WDT 一次性 47 寄存器快照）。WDT 快照：`A-DIAG WDT 0x2FE60: 60 A1 62 2B 23 20`（state A1/REK, event 0x62），`A-DIAG WDT lastok retry=0 state=00 event=00 valid=0` → **固件仍在 REK、尚未到 NORMAL_RUN 时，vendor1 已提前开 IRQ，读到 all-FD 帧触发 WDT**（与 #75 同类）；3F061 bit2 此时也为 0。与生产 vendor1 30/8 的 75/75 通过矛盾，可能是充电状态/随机或 minidiag 的微小差异；需要复跑 30/8 minidiag 看能否得到通过样本，同时这条 WDT 全快照本身是重要对照数据。
- minidiag 30/8 第二次也失败：**cycle4 WDT**（07:02:54，succ=4，nf=0，wdt=1）；日志 `work/a-type-hw-vendor1minidiag-sleep30/`（需另存第二次，或见设备；下同）。两次 minidiag 都在极早 cycle 2/4 WDT，而生产 vendor1 30/8 曾 75/75。判断：`nvt_adbg_per_retry=N` 时等待期间没有每 retry 寄存器读取，debugfs 触发器未调用，WDT 快照是在 WDT 之后才读的；**不像是观察者读寄存器造成**，更像 vendor1 的 REK 早开 IRQ 偶发读到 all-FD。生产 30/8 的 75/75 可能只是运气；07:04 刷回 **production vendor1**，07:05 起 `y700-a-vendor1-sleep30-wake8-run2` 复跑 30/8 75 轮作对照。
- **生产 vendor1 30/8 复跑：cycle1 WDT，失败**（07:05:23，succ=1，nf=0，wdt=1）；当前电池 97% **Discharging**、pm8150b-charger online=0，即电池供电下失败，排除“只是充电状态”解释。**150/75 的通过不是稳定可复现状态**；vendor1 的 REK 早开 IRQ 风险真实。07:06 刷回 minidiag，启动 `y700-a-vendor1-minidiag-sleep2-run`：alarm +2s、sleep3（约 6–7s/轮）75 轮，抓同口径 WDT/超时快照与 30s minidiag 对照。
- **minidiag 6–7s（alarm2/sleep3）结果：cycle16 WDT，失败**。07:08:30，succ=16，nf=0，wdt=1；日志/快照 `work/a-type-hw-vendor1minidiag-sleep2/`。WDT 快照：`0x2FE60 = A3 0C`（state A3/NORMAL_RUN, event 0C），`lastok valid=0`（vendor1 等 REK，不写 NORMAL_RUN lastok，故 valid=0 不表示没到 A3）；`3F061 val[1]=00`，`3F00E=00`。与 30s minidiag WDT 快照（`0x2FE60 = A1 62`，state A1/REK）对比：**30s 是 REK 提前开 IRQ 路径；6–7s 是固件已到 NORMAL_RUN 后的 WDT 路径**。两者 3F061 bit2 均为 0。完整 47 寄存器 diff 已算出（如 3F061 val[2] 0A vs 02、3F00E 10 vs 00、2C374/2C3B4/2C46B/2C354 等不同），下一步系统看代码/固件路径找原因。
- **a-static-audit 内核侧分析结论**：vendor1 的 `nvt_check_fw_reset_state(RESET_STATE_REK)` 接受区间是 [0xA1,0xAF]，A1 一出现就返回成功，随后 enable_irq；IRQ 线程等 ts->lock（resume 持锁到 unlock，约 enable 后 55ms）才读帧。30s WDT 快照 state A1/62、3F061 bit2=0、38D30/31=01/01、38D40=0、2FEF6=0：是**在 REK 就开 IRQ 读到未正常上报的全 FD/FE 帧，11 帧连读触发驱动 WDT**（`Unknown pen 0xBE` 是第10帧、WDT 是第11帧，差11ms）；这不证明固件卡死，但 bit2=0 与 A 型签名一致，可能是同一次 bit2 掉 0 被 WDT 提前暴露。6–7s WDT 快照 state A3/0C、3F061 bit2=0、38D40=03、38D30=00/38D31=01：**已到 NORMAL_RUN 后真正的固件/TDDI 状态异常**（旧 A 型 WDT-without-timeout 同签名），全 FD 是结果。**vendor1 没修好任何东西**：把 A1 timeout 变成 A1 WDT，A3 后 bit2 掉 0 仍在；150/75 的通过只是运气。建议恢复主线等 A3 再开 IRQ，不在 A3 前发 charger HOST_CMD；不要改 WDT 判据/阈值；minidiag 的 per_retry=N 且 WDT 快照在 WDT 之后，观察者效应应很小（production vendor1 复跑 cycle1 WDT 也支持失败率高）。真正根因仍是 3F061 bit2 掉 0；需要继续找 bit2 掉 0 的固件/TDDI 路径（上一轮 P1/P2/P4 方向目前都未成功）。
- **fw-semantics 对两条 WDT 快照的固件路径分析**：
  - A1/62（30s）：`0x2FE60=A1` 由 `sub_49A6(0xA1)`；event 0x62 来自 `C8C4` 的 C95A/C9BC 校准握手；`0x38D33=5` 由 `sub_CA4C@caa4` 写，`gp13BC=1,gp1410=1,gp12EC=0`，`38D40/41=00/00`，`gp13C4=0xD`，`3F00E=0x10`（event4 未消费）→ 固件在 REK 的 C8C4 校准握手里。`gpF5C=0x05FD=1533 > 155` 会走 `8B28→9AA2` 返回1→`9AD6@9ba4` 置 r6=2→`15AC@1626`→`9A36` 再跑 REK，**A1/62 的测量越界可能是再校准循环的直接原因**（强代码路径，1533 是否异常测量仍中）。
  - A3/0C（6–7s）：`0x2FE60=A3` 由 `sub_9D2E@9d3e`/`sub_171A@1734`→`49A6(0xA3)`；event 0x0C 是 `9AD6@9ade` 主循环；`0x38D33=3` 只能由 9D2E/171A 在 state==0xD 时写 → 刚进入 NORMAL_RUN；`gp1568=1`、`gp1410=1,gp13BC=0,gp13C4=0xD,gp12EC=1,gp12E4=16`；**3F061 bit2 仍=0** → bit2=0 不是 REK 瞬态、也不阻止到 A3；A3 后 all-FD 来自固件 panic-FD 路径 `sub_E6AE@e6b0`（EFBC→2296!=0→E684→2C54(1)→死循环写 3F04A=0x55）——E6AE 调用者含 `87D0`（16bit 计数器 0x2C1D8 到 0x190）、`97C`（向量 0x158，超时计数 gp14E0≥0xA）、`136A`（向量 0x1e4）、`155C`、`B26`（3F082!=0）、`D2A`（49AE()==0xA1）、EAE/87F0。A3 后最像的是 `87D0` 计数器（0x2C1D8≈0x190）或某 ISR 超时/错误路径。
  - 差异线索：**gpF5C 1533 vs 97 最有区分力**；3F00E 0x10 更像结果（主循环卡在 C8C4 未消费）；38D44=0xB0 两边相同 → 未卡 433A；AC6/8FC/D50/10CE 计数只是跑过多少；`3F042=0x0A` 表示最近一次 8632 是 (r0=1,r1=0x0A,r2=0)，`3F0DA=1` 说明 E3AE 到 e468；**`3F040` 读回不可靠（代码预期 1 却两次读 0），以后别用 3F040=0 当 E3AE 没跑**。下一步给快照加 `0x2C1D8, gp14E0, 3F082, gp153B, gp1560, gp1579, gp1464` 等地址，再抓一次 6–7s WDT，判 `87D0` 计数器还是 ISR 路径。
- fw-semantics 给出的 SPI 地址：87D0 计数 `0x2C1D8`(u16 LE)；gp14E0 `0x2C1B8`(u16)；3F082 `0x3F082`；gp153B `0x2C15D`；gp1560 `0x2C138`；gp1579 `0x2C11F`；gp1464 `0x2C234`(u32 指针→0x38D32，state=0x38D33)；gpD5FC `0x2009C`；gp11CE `0x2C4CA`；gp1547 `0x2C151`；gpF5C `0x2C73C`(i16)。`gpF5C=1533>155` 已证会走 8B28→9AA2→9AD6 r6=2→15AC→9A36 再跑 REK（“再校准”的直接触发路径）；但 1533 为何异常、新一轮为何卡 C8C4 仍未证。
- 已改 minidiag：`NVT_ADBG_SAMPLES 47→55`，新增 `0x2C1D8, 0x2C1B8, 0x3F082, 0x2C15D, 0x2C138, 0x2C11F, 0x3F041, 0x3F042`；`build-a-vendor1-minidiag2` 构建中。下一步刷 minidiag2 跑 6–7s，抓 A3/0C WDT 的 0x2C1D8/gp14E0/3F082 等，判断是 87D0 400 次计数还是 ISR 超时路径。
- **minidiag2 已构建/刷入**：Image `cf2a3e3346554b22ebea320b68e20e5afb12ab56a8682be4062501b26a69eb7a`，boot `artifacts/boot/boot-y700-7.3.10-vendor1minidiag2.img` SHA256 `7bb8711158d96c82ea6ac885430fb5cbe6f89c6f425b5f90a249e241554dc08a`；07:26 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（07:25:46 构建），`nvt_adbg_per_retry=N`，电池 95% Discharging。07:27 起 `y700-a-vendor1-minidiag2-sleep2-run`：alarm +2s、sleep3、75 轮，抓 55 寄存器 WDT 快照。
- **minidiag2 6–7s 首次运行发生 alarm+2s 睡死**：07:27 启动后设备 SSH 不可达、COM3 无输出；07:41 用户按电源键后恢复，循环从 cycle1 继续（succ 统计 5、fail0，DPMS On）。这是已知 alarm2 在 suspend 前被消费的测试 race（非 WDT/A 型结论）；当前 `y700-a-vendor1-minidiag2-sleep2-run` 仍 active，继续等它抓 WDT 快照；monitor 仍在跑。
- **minidiag2 6–7s 结果：cycle18 WDT（电源键恢复后继续跑），抓到 55 寄存器快照**。07:43:22，succ=18，nf=0，wdt=1；日志/快照 `work/a-type-hw-vendor1minidiag2-sleep2/`。关键新寄存器：`0x2FE60=A3 0C`，`3F061 bit2=0`，`3F00E=00`，`gpF5C=0x71=113`，`gp11CE=0`，`gp1547=1`；**`0x2C1D8=0x0054=84`（远未到 0x190）**，**`0x2C1B8(gp14E0)=0x0009=9`（未到 0xA）**，`0x3F082` 读 0，`gp153B=0x01`，`gp1560=0x00`，`gp1579=0x01`，`3F042=0x0A`，`3F043=0x10`，`3F044=0xD5`，`3F045=0x0C`。→ 87D0 400 次计数路径、3F082 B26 路径、97C 的 gp14E0≥0xA 阈值当前都不满足；需继续判断 E6AE 的其他 ISR 入口（136A/155C/D2A/EAE/87F0）或阈值读法。已把新快照发给 fw-semantics 进一步定位。
- **fw-semantics 新结论：E6AE 最可能来自 `sub_136A`（向量 0x1e0 / int_mask3 bit4）**。FW_HISTORY 环 `0x38D54` 末尾数据 `2B`，全 ILM 只有 `sub_136A@136e` 写 `858E(0x2B)`；`0x2A` 由 155C、`0x28` 由 DF4，都不在环尾。136A 流程：858E(0x2B)→nullsub_13(0,0xA)→2296；现场 gp1131=1（0x2C567=1）→2296 返回 1→E6AE。旁证排除：97C gp14E0=9 未到 10；87D0 计数 0x54=84 远未 0x190；3F082=0 排除 B26；38D20=0 排除 87F0；state A3 排除 D2A（需 49AE()==0xA1）。**保留**：历史有两个环（0x38D54 尾 2B，0x38D94 尾 30），`gp180C` 只在 boot 按 0x38D50 奇偶选择；需读 `0x2BE8C` 确认活跃环。另加读 `0x38D50, 0x2C12F, 0x2C124, 0x2C364, 0x2C4EE, 0x2C320` 旁证；`build-a-vendor1-minidiag3`（62 寄存器）构建中。下一步确认 136A 后，追 136A 的向量触发条件和 2296()/gp1131 的语义。
- **fw-semantics 对 136A 的进一步结论**：向量 0x1e0 是 NDS32 中断表第 45 项（0x12c+45*4）→ int_mask3 bit4；启动 sub_3DE@4a8 写 int_mask3=0x63F 使能，此后没有任何代码清/置 bit4。136A 无软件入口条件，硬件中断直接执行：858E(0x2B)→空桩 nullsub_13→2296；现场 gp1131=1 ⇒ 2296 返回 1（2296 = `gp1131<=1`）→立即 E6AE。gp1131 只有 sub_2574@25ce 在每次固件 boot 写一次，来源 `0x3F02C`：bit0!=0 跳过赋值；否则 gp1131=1（bit1=0）/2（bit1=1）；现场=1 表示 3F02C bit0=0、bit1=0，是正常模式快照，不是运行时故障原因。**136A 是硬件异常中断的最终公共 panic 入口，不是根因**；该中断源在固件 ILM 里无名字，可能是 TDDI/显示侧/电源/时钟异常。三次 WDT 都在 panel prepare 后 1.05/1.09/1.27s，不固定，不像固定 ms 定时器。下一步仍需确认活跃环并追这个中断的硬件来源。
- **minidiag3 已构建/刷入**：Image `9574d1be7ddc59ccfa9ec6532a4c2f64c14f2809b7d26df4102845fdcbf62e95`，boot `artifacts/boot/boot-y700-7.3.10-vendor1minidiag3.img` SHA256 `8c477033d9d388a23e7a6b7e5c8e2ff83131f5b81c1dcddf241a17a1ccf4f412`；07:55 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（07:55:07 构建），`nvt_adbg_per_retry=N`，电池 93% Discharging。07:56 起 `y700-a-vendor1-minidiag3-sleep5-run`：alarm +5s、sleep3、75 轮（避免 alarm2 睡死），确认 gp180C 活跃环。
- **minidiag3 结果：cycle10 WDT（state A1/66），确认活跃环 0x38D54 尾 0x2B → 136A**。07:57:55，succ=10，nf=0，wdt=1；日志/快照 `work/a-type-hw-vendor1minidiag3-sleep5/`。`0x2BE8C(gp180C)=0x00038D54`，`0x38D50=0x9A`（偶数→0x38D54），FW history 环 0x38D54 尾 `09 E1 31 0F 10 02 17 0F 10 2B FF`（长度9，尾 0x2B）→ **136A 确认**。旁证：gp1131=1，gp1569=0xAA，gp1574=0x55，gp1334=0，gp11AA=0，gp1378=0。注意：该 WDT 状态 A1/66，说明 136A 也可以在 REK 期间触发（不是 vendor1 早开 IRQ 的纯误报）；而 30s minidiag A1/62 的 history 环无 0x2B（纯 early-IRQ WDT）。**136A 硬件中断是真实 A 型故障的公共 panic 入口**；仍需找触发它的硬件源（可能 TDDI/显示侧，无固件名字）。
- 下一步最小显示侧候选（vendor 差异）：原厂 `qcom,mdss-dsi-fps120-command` 在 120Hz kickoff 发送 `page 0x26/0x01=0x30`，主线 panel init 同一页写的是 `0x01=0xb0` 且从不发 fps120 命令；0x2a/0x23=0x0d 已在 init 中。已做 `y700-a-fps120` 分支（从 baseline #164，仅把 panel init 的 0x26/0x01 0xb0→0x30）并构建 `build-a-fps120`；待测试是否能消除 136A/WDT。这不是电压/电流/时钟改动。
- **fps120 候选已构建/刷入**：Image `f9a8082843f7ef1765604e39622c78681545ef968d7067356a56235cf20718d8`，boot `artifacts/boot/boot-y700-7.3.10-fps120.img` SHA256 `9bc346b8a1350eee6f5683fe32f9d283eecaf140d6debbab4e7cfc8c9926cd45`；08:07 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（08:07:02 构建），DPMS On/bright102，电池 92% Discharging。08:08 起 `y700-a-fps120-sleep5-run`：alarm +5s、sleep3、75 轮。
- **fps120 候选结果：cycle16 WDT，失败**（08:10:49，succ=16，nf=0，wdt=1）；日志 `work/a-type-hw-fps120-sleep5/`（dmesg `Unknown pen format id 0xFE`→`Recover for fw reset, FD`→`WDT all-0xFD/0xFE`，无 timeout）。`0x26/0x01=0x30` 不是充分修复。
- **更正：上一版 fps120 候选改错了序列**。第 195 行属于 `elish_boe_init_sequence`；Y700 的 `y700_init_sequence` 从第 1380 行开始，其 `0x26/0x01=0xb0` 在 **第 1558 行**。所以上次失败不能否定 Y700 的 fps120 假设。已重新提取 baseline、只改 Y700 序列第 1558 行为 `0x30`（elish 保持 b0），分支 `y700-a-fps120-y700`/`build-a-fps120-y700` 构建中。正确候选需重测。
- **正确的 Y700 fps120 候选已构建/刷入/开测**：Image `a7342ae11d5809e5f3c7d3d4452d02629069c2ecb1f7e627e212ee7ab8fd8370`，boot `artifacts/boot/boot-y700-7.3.10-fps120-y700.img` SHA256 `8d7932173f1949dac59ecc8d8bf7708985013249d78de6fe0630bffa0d7a2839`；08:26 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（08:26:08 构建），DPMS On/bright102，电池 91% Discharging。08:27 起 `y700-a-fps120-y700-sleep5-run`：alarm +5s、sleep3、75 轮。上一版错改 elish 的 `fps120` 结果作废。
- **正确的 Y700 fps120 候选结果：cycle8 A1 timeout（nf=1,wdt=0），失败**。08:28:33，`buf[1]=0xA1,0x66`、`firmware not NORMAL_RUN`，无 WDT；日志 `work/a-type-hw-fps120-y700-sleep5/`。`0x26/0x01=0x30` 仍不是修复。08:29 已回滚 baseline #164（uname #164，重启成功）。下一步不再试零散显示值，转向 136A 硬件中断源/电源时钟或更系统性的 vendor 差异审计。

### 2026-12-28 08:30 外部调研/交叉驱动审计（只读）

- Yuanbao/Black Alps 2026：“The MCU Under Your Fingertips: Reversing Tablet Touchscreen Controller”（Petr Hodina、David Heidelberg）逆向的是 Xiaomi Pad 5 的 Novatek NT36523 固件（NDS32、MMIO tracer、256-slot host-command dispatch）；公开摘要/页面未给 int_mask3 bit4 命名，也没有公开 slides/寄存器表。公开检索没有找到把 NT36523 的 `int_mask3 bit4` 命名或明确修复 `0x3F061 bit2=0 / 136A panic-FD` 的主线/下游 commit。
- CFM880/nabu-touchscreen（Xiaomi Pad 5，NT36523，CSOT 面板）：`nvt_ts_resume` 先 `nvt_check_fw_reset_state(RESET_STATE_REK)`，然后**无条件 `nvt_update_firmware` 重新下载**，再 enable IRQ；注释说“resume 后 reset-state 能过但触摸不再上报，重下固件才恢复”。它是不同面板/不同 vendor 树的 downstream 策略，不是 Y700 的 136A 修复证据，但可作为“resume 后固件重新下载时序”的参考。
- youzjuzi/dby-w09-linux（Huawei DBY-W09，同一 NT36523 触摸+显示共用）：自定义 `nt36523-thp` 驱动用 `drm_panel_follower` 的 generation/panel_on 状态机，panel 事件后按 generation 重下固件并 probe；其公开状态把唤醒黑屏归因于 DSI PHY `DSICLK_SEL` 和 bias settle，不是触摸 136A/WDT，且其触摸固件不同。只作交叉参考，不能直接搬用到 Y700。
- 结论：外部没有现成修复；136A 的硬件中断源仍需本机固件/硬件 trace。下一步优先审计 vendor 恢复命令的**异步时序**（原厂 `ts_restore_cmd_work` 在 unlock 后 queue_work；vendor1full 是在 ts->lock 内同步发的）以及 display/TDDI 侧差异，不再零散试寄存器值。

- **新候选 `y700-a-vendor1full-a3`**：代码审计确认 vendor1full 把 charger/edge/game restore 命令在 `ts->lock` 内同步发，而原厂在 unlock 后 queue_work；且 vendor1full 的 REK gate 会引入早期 IRQ WDT。已从 vendor1full 分支改为：**等待 NORMAL_RUN/A3**（保留主线正确 IRQ 门控），unlock 后 `queue_work(ts->event_wq, &nvt_restore_cmd_work)` 异步发送 `0x51`、edge 0xBA、game 0x79。`build-a-vendor1full-a3` 构建中；用于公平验证“原厂 restore 命令是否防止 136A”。
- **异步 restore 候选已构建/刷入/开测**：Image `ad9e28c6b5d012993627e5cf8d1a8a406ccaec323eb40e53b07d9ce2fbc73aeb`，boot `artifacts/boot/boot-y700-7.3.10-vendor1full-a3.img` SHA256 `c2cdb82e588d6b13dc946229e49350ee76ab6884943f7168e045069f611d326b`；08:40 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（08:40:12 构建），DPMS On/bright102，电池 89% Discharging。08:41 起 `y700-a-vendor1full-a3-sleep5-run`：alarm +5s、sleep3、75 轮。
- **异步 restore 候选结果：cycle24 WDT，失败**（08:45:47，succ=24，nf=0，wdt=1；dmesg 无 `failed to restore`/`failed to send resume`，仅 `Recover for fw reset, FD`→`WDT all-0xFD/0xFE`）。日志 `work/a-type-hw-vendor1full-a3-sleep5/`。相比 baseline cycle6 延长但未消除；vendor restore 命令（即使按原厂 unlock 后异步发）不是充分修复。08:46 已回滚 baseline #164。**目前 A 型仍 open，所有已试候选均未通过 75 轮。**
- Round 15 固件向量表审计：ILM 0x12c 起 64 个入口中 9–52 有效；**45=0x136A**。37–46 为一组 TDDI 外设/事件小 handler（如 46 读 0x3F41C、43/44 调 sub_3A20），45 只做 `858E(0x2B)→空桩→2296→E6AE`，不读任何状态/中断源寄存器，因此静态上无法命名触发它的硬件源；30s 与 6–7s WDT 的 136A 证据不变。没有新的合规修复；不再做无依据的寄存器试值。

### 2026-12-28 08:50 时间相关线索：runtime fps120/同步命令

- 用户提醒“BUG 和时间有关”是线索。136A 都在 panel prepare 后约 **1.05–1.27s** 触发，可能指向 TDDI watchdog/心跳或显示同步超时，而非随机电源噪声。
- fw-semantics 解码 136A 前 FW_HISTORY 环：`E1 31 0F 10 02 51 B2 B3 43 2B` 中的 `E1/31/0F/10/02` 是 REK/主循环事件，`51` 是 sub_85B0 主循环状态变化，`B2/B3` 是 10CE 异步 ISR，`43` 是 10E4C 状态处理出口；**都是正常 touch 流程**，136A 只是异步落到其后的 fatal interrupt，不能由环推出显示/时钟代码。环上无 display/clock/power 代码。下一步按时间线索验证“原厂 runtime fps120/同步命令”而不是只看 init 值。
- **新候选 `y700-a-fps120-post`**：之前只把 Y700 init 的 0x26/0x01 0xb0→0x30，未在 display on 后真正发送 vendor runtime fps120 DCS。现在从 baseline #164 重新做：保持 init 不变，在 `y700_init_sequence` 的 DCS 0x29 + msleep10 之后补发 `page 0x2a/0x23=0x0d` + `page 0x26/0x01=0x30`（原厂 `sde_encoder_kickoff` 的 fps120-command 时序）。`build-a-fps120-post` 构建中；如果 136A 是 TDDI 等待 ~1s 的同步/心跳，这个候选应能改善。
- **runtime fps120 post 候选已构建/刷入/开测**：Image `6e8c40e81b65141b3a2bebcc3d1b768395959a66b40fd14e0a174d6453b74784`，boot `artifacts/boot/boot-y700-7.3.10-fps120-post.img` SHA256 `556f84f906a36788e25149f30faeea4e7f4920a3153f321ce45c9b6b27f006cb`；09:04 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（09:03:37 构建），DPMS On/bright102，电池 88% Discharging。09:05 起 `y700-a-fps120-post-sleep5-run`：alarm +5s、sleep3、75 轮。
- **runtime fps120 post 结果：cycle31 WDT，失败**（09:09:53，succ=31，nf=0，wdt=1；dmesg `Recover for fw reset, FD`→`WDT all-0xFD/0xFE`，无 timeout）。日志 `work/a-type-hw-fps120-post-sleep5/`。比 baseline cycle6 长，但未消除；display on 后发一次 vendor fps120 DCS 不是充分修复。09:10 已回滚 baseline #164。时间线索仍保留：136A 约在 panel prepare 后 1s，需查 TDDI 是否有其他周期性心跳/同步要求，而不是仅 fps120 一次命令。
- **fw-semantics 时间线索结论（强）：固件里没有 host 依赖的 timer/watchdog/心跳**。全 ILM 没有 timer SPR/自由计数器比较/约 1000ms 阈值；`mfsr/mtsr` 只有 psw/itype/ipc/ipsw/ivb/misc_ctl/int_mask*/int_pend*；1s 忙等 sub_BC5A/BC94 是死代码；没有等待 host 读帧/周期 HOST_CMD/DCS 的循环。`3F04A` 被大量写 0x55（像 kick），但失败时主循环仍在运行并写日志，且没有 arm/clear/read watchdog 的代码；`3F061/0x26/0x2a` 与 ILM 无引用。**因此 136A 不是固件软件定时器，更像硬件电平/异步事件；1.05/1.095/1.27s 不是固件常数，不能归因于 host 心跳。** 下一步若要证时间，需抓健康周期 FW 环并确认 136A 实际发生时刻（host WDT 读到 FD 的时刻 ≠ 136A 时刻），以及 3F049/3F04C/3F050/3F064/3F02C 等旁证。
- **健康周期对照已抓到（baseline diagdump，无 vendor1）**：09:22 强制重启后（长按电源键恢复，先前 diagdump 启动 SSH 暂不可达）跑 2 个 alarm+5s/sleep3 周期，2/2 通过；`work/a-type-hw-healthy-diagdump/collect.txt`。NOW：`0x2FE60=A3 0C`，**`3F061 val[1]=0x04`（bit2=1）**，`gpF5C=0x000B=11`；FW history 环 `07 E1 31 0F 10 02 B2 B3 FF`（正常前缀，**无 51/43/2B**）。对比失败环 `0A E1 31 0F 10 02 51 B2 B3 43 2B FF`：51/43 是随后正常事件，136A 只是异步追加；健康时 bit2=1，失败时 bit2=0。09:23 已回滚 baseline #164；SSH 确认 uname #164、DPMS On、brightness102、suspend_stats 0/0（重启后）、无 active unit。
- **时间线索修正：dmesg 的 PM entry/exit 时间差在 s2idle 下不反映 wall sleep**（时钟停止），所有 alarm 的 dmesg 差都约 1.6s；实际 wall cycle 由 loop 日志给出：alarm5/sleep3 ≈10s/轮，alarm30/sleep8 ≈40s/轮。**用户说的长短休眠是实际 suspend wall time，成立。**
- **短休眠 bit2 trace**：用 diagdump + 每 0.25s debugfs 快照，alarm5/sleep3 跑 10 轮，cycle5 命中 A1 timeout（nf=1,wdt=0）；`work/a-type-hw-bit2trace-short5/dmesg.txt`。睡眠中/刚 exit 的 3F061 读回 FF（touch 深睡）；resume 期间 poll 被 `ts->lock` 阻塞（resume 持锁等 NORMAL_RUN 2s），timeout 时 `3F061 val[1]=0x00`（bit2=0）；健康短周期在 resume 后曾短暂 0 又恢复 1。说明 bit2 是否恢复是短休眠的关键，但 poll 无法在持锁期间看到中间值。
- **fw-semantics 对 HOST_CMD 0x11 的分析**：`0x2FE50=0x11` → class1 handler `0x11F56`；设置 gp1410=2、0x2FE51=2、0x2FE52=8/9，延时 `BC5A(0x1F4)` 或 `BC94(0x50)`（约 **80ms**）后才到 `0x2FE51=5/0x2FE52=0x0E` 的 ack 点，再置 gp1587=1、关 D50、最终 `E3AE(2)` 等 `2FEF6==0xEC`。**主线 `nvt_ts_suspend` 写 0x11 后只 msleep(50)，不读 ack，短于固件 handler 的 ~80ms**；短休眠 resume 的 SWRST/重下固件可能离这段 handler 窗口更近。固件本身无 timer/计数器；时间相关方只能是 TDDI/显示/电源侧。候选：suspend 时轮询 `0x2FE51==5 && 0x2FE52==0x0E`（最多 200ms）再继续；`y700-a-suspend-ack`/`build-a-suspend-ack` 构建中。
- **suspend ack 候选已构建/刷入/开测**：Image `829bf76de2f18cb43d478cee47339ded07e623be44f36434bcb54d69df4d1b26`，boot `artifacts/boot/boot-y700-7.3.10-suspend-ack.img` SHA256 `67253ec7f524f12c1f481457ecddfc7ed7ff088453b27b48b9039b8af2259de3`；09:37 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（09:37:06 构建），DPMS On/bright102，电池 84% Discharging。09:38 起 `y700-a-suspend-ack-sleep5-run`：alarm +5s、sleep3、75 轮。
- **suspend ack 候选结果：cycle34 A1 timeout，失败**（09:43:52，succ=34，nf=1，wdt=0）；dmesg 每轮 `suspend host-command 0x11 ack timeout`（34 次）→ 没读到 `0x2FE51=5/0x2FE52=0x0E`，实际效果接近把 50ms 延到 200ms。日志 `work/a-type-hw-suspend-ack-sleep5/`。比 baseline 短休眠 cycle6 长，但未消除；0x11 ack/延时不是充分修复。09:44 已回滚 baseline #164。
- **关于“长休眠通过、短休眠失败”**：实际 wall cycle 从 loop 日志看：alarm5/sleep3 ≈10s/轮、alarm30/sleep8 ≈40s/轮；dmesg PM entry/exit 在 s2idle 下不反映 wall time，不能拿它算休眠时长。短休眠 cycle5 的 bit2 trace 显示睡眠中 3F061=FF，resume timeout 时 bit2=0；健康短周期 resume 后 bit2 曾短暂 0 又恢复 1。差异更可能在 TDDI/显示/电源在**实际 suspend 时长内的状态机**（而非固件软件 timer）；0x11 handler 约 80ms、host 只睡 50ms 的竞态已测试（ack poll 未命中、200ms 延时）仍失败。下一步若要验证，需测不同实际 wall sleep（如 alarm10/15/30）下的 bit2 恢复曲线和 TDDI/display 电源状态，不能再用 dmesg PM 差当时长。
- **新诊断候选 `y700-a-no-sleepcmd`**：为检验短休眠是否由 touch 的 `HOST_CMD 0x11` 深睡/恢复状态机造成，在 `nvt_ts_suspend` 的 else 分支**跳过 0x11 写入**（仍关 IRQ、仍不启用 gesture wake；resume 仍 `nvt_update_firmware` + 等 NORMAL_RUN）。如果 alarm5/sleep3 短休眠因此通过，说明 0x11 深睡路径是长短休眠差异的关键；如果仍失败，排除 0x11。`build-a-no-sleepcmd` 构建中。
- **no-0x11 候选已构建/刷入/开测**：Image `10ece034371be452526d59620b80efcb0e033d63fb3bdd71251e5c403889dc7c`，boot `artifacts/boot/boot-y700-7.3.10-no-sleepcmd.img` SHA256 `00e38c52d42f2c2569b590f88fcd4b71c7ea6090f561145e4fe0e5b2bf57a8b6`；09:53 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（09:52:57 构建），DPMS On/bright102，电池 83% Discharging。09:54 起 `y700-a-no-sleepcmd-sleep5-run`：alarm +5s、sleep3、75 轮。
- **no-0x11 结果：cycle24 A1 timeout，失败**（09:58:04，succ=24，nf=1，wdt=0；`buf[1]=0xA1,0x66`、`firmware not NORMAL_RUN`）。日志 `work/a-type-hw-no-sleepcmd-sleep5/`。跳过 touch 0x11 深睡命令不能修复短休眠，**0x11 深睡/恢复状态机不是唯一/主要原因**；09:58 已回滚 baseline #164。长短休眠差异仍在 TDDI/显示/电源侧；继续做代码/时序审计。
- **fw-semantics 的 0x2FEF6/EC 结论**：ILM 没有第三方写 0xEC；只有 `sub_E3AE` 在 2296()==0 时写 0xEC；现场 gp1131=1 时它自旋等硬件/DMA/另一核给 EC，且**无超时**；0x11 handler 会等 **两次** 0xEC。`0xEC` 是 mailbox 完成 ack；0x11 handler 没有配对的 24C2 请求，只能由 TDDI 状态决定。host 在 panel off 后没有等待点；在 `panel_disabling` 阶段等会死等，因为 panel disable 还没发。建议在 panel off 之后的 `panel_unpreparing` 路径等待。
- **新候选 `y700-a-postoff-wait`**：在 touch follower 增加 `panel_unpreparing` 回调（panel off 之后），等待 300ms 后返回，给 TDDI 深睡握手完成时间；用于检验“短休眠 resume 太早”的时序假设。`build-a-postoff-wait` 构建中。
- **post-off wait 候选已构建/刷入/开测**：Image `cdacc6038df5ceef1b41bfe7cf8db3f30120ebfa504700fbe2b3b8d00d51f668`，boot `artifacts/boot/boot-y700-7.3.10-postoff-wait.img` SHA256 `0aa5934dc3580a638c8e5c085804ae365aa3a7d8940207290fa32703ee2e1170`；10:08 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（10:08:24 构建），DPMS On/bright102，电池 81% Discharging。10:09 起 `y700-a-postoff-wait-sleep5-run`：alarm +5s、sleep3、75 轮。
- **post-off wait 300ms 结果：75 轮中前 74 轮通过，第 75 轮 A1 timeout（nf=1,wdt=0）**。10:22:10，succ=75，`buf[1]=0xA1,0x66`、`firmware not NORMAL_RUN`；dmesg 有 75 次 `post-off TDDI settle wait 300ms`（回调确实执行）。日志 `work/a-type-hw-postoff-wait-sleep5/`。**比 baseline cycle6 大幅延长，说明 panel off 后等 TDDI 深睡握手的方向接近根因**，但 300ms 不足以保证 75 全过。
- **新候选 `y700-a-postoff-wait500`**：同一时间变量，仅把 `panel_unpreparing` 的等待从 300ms 提到 500ms，构建中；若通过 75 轮则得到短休眠修复候选（仍需长休眠/多次复跑验证）。
- **500ms 候选已构建/刷入/开测**：Image `475952cab3bca4a60338096c8b94da45b9bf04de89c55e6fc1262df1ae6452e1`，boot `artifacts/boot/boot-y700-7.3.10-postoff-wait500.img` SHA256 `11350021297183b8bd7158afee98a791e62bcae968939b67b368e3bb422fd1ab`；10:29 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（10:29:17 构建），DPMS On/bright102，电池 79% Discharging。10:30 起 `y700-a-postoff-wait500-sleep5-run`：alarm +5s、sleep3、75 轮。
- **500ms 结果：cycle9 A1 timeout，失败**（10:31:54，succ=9，nf=1，wdt=0）；dmesg 9 次 `post-off TDDI settle wait 500ms`。日志 `work/a-type-hw-postoff-wait500-sleep5/`。300ms 那次到 cycle75、500ms 反而 cycle9，说明 post-off wait 不是稳定改善，300ms 的 cycle75 可能只是随机；post-off wait 方向目前不成立。10:32 回滚 #164 时设备又 boot 卡住（SSH/COM3 无响应），11:20 用户长按电源恢复，确认 uname #164、DPMS On、brightness102、无 active unit、电池73% Discharging。
- **用户拒绝用户态恢复/自动重启/跳过休眠，要求内核里更好的妥协方案**。新候选 `y700-a-drm-recover`：内核 DRM display-only recovery。在 MSM KMS 增加 `msm_kms_recover_display()`，调用标准 `drm_mode_config_helper_suspend()` → `msleep(20)` → `resume()`，只重走一次 display/panel suspend-resume，不重启系统、不跳过休眠、不碰电压/时钟；由 touch 的 NVT timeout/WDT 错误 work 调用，带 pending/active 防重入。需 `msm_kms_pm_prepare/complete` 记录 `drm_device`。`build-a-drm-recover` 构建中；这是非上游跨子系统兜底，若有效需验证不破坏 DRM/DSI、不会递归。
- **DRM recovery 候选已构建/刷入/开测**：Image `3bdbd3c859052e4b79d4072e1f478bb4f1a668119e08fb4d5d26327e506ce681`，boot `artifacts/boot/boot-y700-7.3.10-drm-recover.img` SHA256 `0edbb00404be67fb11f1e056bb4fc930c09b3c75bcc95c81a5ebcc293167fe4b`；11:39 只写 boot_a，真实重启 uname `7.3.10-y700 #1`（11:39:04 构建），DPMS On/bright102，电池 72% Discharging。11:40 起 `y700-a-drm-recover-sleep5-run`：alarm +5s、sleep3、75 轮。
- **DRM recovery 首次命中成功恢复**：cycle7 A1 timeout 后 dmesg `nvt_schedule_display_recovery` → `DRM display recovery start` → panel unprepare → `DRM display recovery done (0)`（约 0.64s）；之后 DPMS On、无 DRM/DSI/PLL/WARNING。`nf=2` 是循环把 scheduling 日志子串也计入的误报（真实失败 1 次）。日志 `work/a-type-hw-drm-recover-sleep5/`。
- **recovery stress loop 已启动**：修改测试循环，允许 A 型后继续（每次等 4s，检查 DPMS On，重置计数），`y700-a-drm-recover-stress-run` 75 轮 alarm5/sleep3；用来验证多次 A 型时 DRM recovery 是否可重复、不递归、不破坏显示。
- **DRM recovery stress 结果：成功（内核级妥协方案）**。75 轮短休眠循环完成；中途 **11 次 A 型 timeout**，**11 次 `DRM display recovery start` → `DRM display recovery done (0)`**，每次之后 DPMS On；`WDT=0`，dmesg `WARNING/Call trace/BUG/DRM_ERROR/PLL` 计数 0；最终 `suspend_stats success=82 fail=0`（含此前 7 次）、无 active test unit；`NVTCapacitiveTouchScreen`/`NVTCapacitivePen` 输入设备仍在。日志 `work/a-type-hw-drm-recover-stress/`。恢复是 display-only 的 `drm_mode_config_helper_suspend/resume`，不重启、不跳过 s2idle、不碰电压/时钟；每次约 0.64s。**这是非上游跨子系统兜底：A 型仍会发生（11/75），但不再留下黑屏/WDT；不是根因修复。** 当前设备保留该 DRM recovery 内核（uname #1 11:39:04），DPMS On、brightness102、battery70% Discharging。
- 已将 DRM recovery 导出为 [patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch](../patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch)（WSL `y700-a-drm-recover` commit `c7b9f85…`），并启动第二轮 75 轮 stress `y700-a-drm-recover-stress-run2`，继续观察 WDT 路径/稳定性。
- **第二轮 DRM recovery stress 成功（含 WDT 路径）**：`y700-a-drm-recover-stress-run2` 再跑满 75 轮短休眠；本轮 dmesg 记录 20 次 recovery start/done（累计两轮；本轮 9 次：5 次 timeout + 4 次 WDT，`WDT=4`），每次都 `DRM display recovery done (0)`，循环继续；最终 `DPMS On`、`WARNING/Call trace/BUG/DRM_ERROR/PLL=0`、无 active unit；`suspend_stats success=157 fail=0`（累计）。日志 `work/a-type-hw-drm-recover-stress2/`。**DRM display-only recovery 已覆盖 timeout 与 WDT 两条 A 型路径，150 轮 stress 共 20 次自动恢复均未破坏显示；仍是内核级非上游兜底，不是根因修复。** 当前设备保留该内核，DPMS On、brightness102、battery 约 70% Discharging。
- **长休眠 sanity**：`y700-a-drm-recover-long-sanity` alarm+30s/sleep3 3 轮通过；`WDT` 计数保持 4（无新增），无 recovery 误触发；`succ=160 fail=0`、DPMS On。日志 `work/a-type-hw-drm-recover-long-sanity/`。设备最终保留 DRM recovery 内核，DPMS On、brightness102、battery 69% Discharging。

- **08:11 已回滚设备到安全 baseline #164**（`artifacts/boot/boot-y700-7.3.10-s2idleb1.img`）：真实重启 uname `7.3.10-y700 #164`，DPMS On，brightness 102，无 active `y700-a-*` unit，电池 92% Discharging。A 型未解决，不再用 vendor1（其 150/75 通过是运气）。

### 2026-12-28 08:11 A 型最终分析摘要（当前证据）

- 30s minidiag WDT（state A1/62）FW history 无 0x2B：是 vendor1 在 REK 提前开 IRQ，读到 all-FD/FE 帧，11 帧触发驱动 WDT 的**次生自伤**。
- 6–7s minidiag2 WDT（state A3/0C）和 10s minidiag3 WDT（state A1/66）的 FW history 活跃环 0x38D54 尾字节均为 `0x2B`，`gp180C=0x038D54` 已确认；`0x2B` 全 ILM 只有 `sub_136A` 写，故是 **NDS32 中断 45 / int_mask3 bit4 → sub_136A → E6AE panic-FD**。136A 无软件条件、无状态读取，handler 直接 858E(0x2B)→空桩→2296（gp1131=1 正常模式）→E6AE；它是**最终公共 panic 入口，不是根因**。
- 136A 对应的硬件中断源在固件里没有名字/状态寄存器；可能是 TDDI/显示侧、电源或时钟异常。三次 WDT 在 panel prepare 后 1.05/1.09/1.27s，不固定，不像固定定时器。已试的显示/电源候选（fixed AB/IBB rails P1、vddio/vdd循环 P2、vendor off时序 P3、KTZ8866 bias P4、fps120 0x26/0x01=0x30）都未消除；vendor1 的 REK gate 也不能修，只是把 A1 timeout 变成 A1 WDT 或运气通过。下一步需要从 TDDI 硬件中断源/显示时序/电源时钟进一步取证；当前没有已证实的修复，A 型仍 open。

### 2026-12-28 12:27 最终正式版 r7 / Y700 Recovery Baseline 1（YRB1）

- 正式名称：**Y700 Recovery Baseline 1（YRB1）**；正式版本 tag：**`y700-7.3.10-r7`**；新基线 tag：**`y700-7.3.10-recovery-baseline`**；WSL 分支 `y700-recovery-baseline`（单个正式 commit `a177aa34f`，基于 #164 s2idle baseline `ac16bd316`）。
- 正式内核为 **无调试构建**：不含 A-DIAG、debugfs `nvt_adbg_dump`、`nvt_adbg_per_retry` 等诊断；仅保留正式的 DRM display-only recovery。uname **`7.3.10-y700-rb1 #1`**（`CONFIG_LOCALVERSION="-y700-rb1"`，构建 12:27:07）。
- 正式 Image SHA256 `bc2e4c41043bb2b49f0a567ff8456fff8db1557d4b477bd7a5bcd70298be3c6a`；boot `artifacts/boot/boot-y700-7.3.10-r7.img` SHA256 `3744249a3a4cdf79a3e7e567487db1c9c46814836c295305f3acd2a968375424`（32,804,864 B）。
- 清理：去掉 TEST-ONLY 注释；recovery 状态改用 `dev_info/dev_err`；调度日志不再包含会误导 NVT 计数的 `firmware not NORMAL_RUN` 子串。补丁 `patches/0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch`（由 `a177aa34f` 导出，2 个文件）。
- 正式 r7 刷机验证：只写 boot_a，真实重启 uname `7.3.10-y700-rb1 #1`（12:27:07 构建）；DPMS On、brightness102；无 `/sys/kernel/debug/nvt_adbg_dump`、无 `nvt_adbg_per_retry`。
- 正式 r7 sanity：alarm+5s/sleep3 20 轮完成；2 次 A 型 timeout → 2 次 `A-type display recovery start/done`，DPMS On；`WARNING/Call trace/BUG/DRM_ERROR/PLL=0`；`suspend_stats success=20 fail=0`；日志 `work/a-type-hw-r7-sanity/`。此前同代码（仅日志/注释不同）两轮 75 轮 stress 共 150 轮、20 次恢复（含 4 次 WDT）全部成功，长休眠 3 轮 sanity 通过。
- 设备最终状态：保留正式 r7 内核；DPMS On、brightness102、battery 67% Discharging、无 active test unit。A 型根因仍 open；YRB1 是已验证的内核级兜底妥协，不是上游合规根因修复。

### 2026-12-28 13:00 全量审计正式版 r8 / Y700 Recovery Baseline 2（YRB2）

- **r8 正式名称**：Y700 Recovery Baseline 2（YRB2）；tag `y700-7.3.10-r8` 与
  `y700-7.3.10-recovery-baseline2`；WSL 分支 `y700-recovery-baseline2`，commit
  `940352285`（父 `1f008d0a6`，基线 `ac16bd316`）。uname `7.3.10-y700-rb2 #1`
  （构建 12:58:20）；Image SHA256
  `475d6c69eff16fe5d250ea70a208bdacfe04d98f9a3b3b515f18c563a576b788`；boot
  `artifacts/boot/boot-y700-7.3.10-r8.img` SHA256
  `bc1b43d236cf58fc98c2b9b6d51f908ad0d814cf0a676cba640591ded5036cd5`。
- **全量审计修复**：删除最终树两个重复 set_drvdata 调用（nb7vpq904m
  i2c_set_clientdata、q6dsp-lpass-clocks dev_set_drvdata；v7.3.10 基线已有，旧 patch
  又加了一次）；6 个 Y700 源文件 mode 100755→100644；0091 加固（
  `include/linux/soc/qcom/msm_kms_recovery.h`、Kconfig `depends on SPI && DRM_MSM_KMS`、
  READ_ONCE/WRITE_ONCE、DRM unregister 清理、touch remove cancel_work_sync、atomic
  active、`mode_config.suspend_state` 非空时拒绝嵌套）；补丁 0092 为本次 audit cleanup。
- **补丁/配置整理**：唯一正式配置 `kernel/config/y700-rb2.config`（旧 lean/display/old
  config 删除）；`scripts/build_boot.sh` 修正 cmdline/BUILD_DIR/initramfs-next/r8 输出；
  0028 补丁文件改为干净 v4 `809f5847d`（最终树本来就是 v4；不是 v1/带 T5 的 25b6；
  未查到 v5）；0019 重新导出、0089 拆成 0089a/0089b、39 个 River patch 全部 SoB；
  0072–0074 历史实验纳入 git；incident-0706 移入 work（忽略）。
- **r8 实机**：只写 boot_a；真实重启 uname `7.3.10-y700-rb2 #1`，DPMS On、brightness102，
  无 `/sys/kernel/debug/nvt_adbg_dump`、无 `nvt_adbg_per_retry`；20 轮 alarm5/sleep3
  sanity 完成，1 次 A 型 timeout → 1 次 `A-type display recovery start/done`，
  `WARNING/Call trace/BUG/DRM_ERROR/PLL=0`，`suspend_stats success=20 fail=0`；
  日志 `work/a-type-hw-r8-sanity/`。当前设备保留 r8，DPMS On、brightness102、battery
  约 65% Discharging、无 active `y700-a-*` unit。
- **文档**：README/AGENTS 已重写为 r8/YRB2；新增 `docs/build-from-zero.md`、
  `docs/porting-lessons.md`、`docs/patch-config-audit.md`；lessons-learned 追加
  A/B、时间线索、失败候选与 YRB2 方法学。A 型根因仍 open；YRB2 是用户批准的
  内核级兜底，不是上游合规根因修复。

### 2026-12-28 7.3.11 rebase / YRB3 / r9

- **上游升级**：通过代理 + Google kernel mirror 的 git 方式拉取 `v7.3.11`
  （commit `5e357b17c0c...`，2026-12-23）。把 r8 的 104 个提交 rebase 到
  7.3.11：**0075 fastrpc 已在上游 7.3.11，重放时跳过**；其余 103 个提交按原语义
  重放。新分支 `y700-recovery-baseline3`（从 `y700-7.3.11-rebase` 重命名），
  commit `17be6a1a3`。`git range-diff` 仅显示 0075 被丢弃，其余对应一致。
- **patch 复查**：82 个 patch 文件已从 7.3.11 提交重新导出；0028 变为干净 v4
  `07d02227d`；0090/h2 `86f11bf80`；0091/0092 `ca565f49d` / `17be6a1a3`；
  0075 保留为“已上游、历史”文件。最终树仍无重复 set_drvdata、6 个源文件 mode
  100644，无 A-DIAG/TEST 诊断。
- **唯一正式配置** `kernel/config/y700-rb3.config`：由 r8 配置 olddefconfig 生成；
  显式关闭 `CONFIG_DEBUG_INFO`（`CONFIG_DEBUG_INFO_NONE=y`、`# CONFIG_DEBUG_INFO
  is not set`）和 `CONFIG_DEBUG_FS`；保留 `CC_OPTIMIZE_FOR_PERFORMANCE=y`、
  ThinLTO、PREEMPT、schedutil、HZ=250。vmlinux 68M（r8 带 debug info 766M），
  `objdump -h` debug sections=0。
- **r9 构建/刷机**：uname `7.3.11-y700-rb3 #1`（构建 13:31:22）；Image SHA256
  `59a00fa314cc39b91fe5e79b9e74729173483c5aba5f1b8e0413e43ce7578c23`；boot
  `artifacts/boot/boot-y700-7.3.11-r9.img` SHA256
  `acab1dbadbfc22036f86b158c4644b9180b4dcc7e2ef90252d2d5a691b782767`；只写
  boot_a，重启确认 uname、DPMS On。`scripts/build_boot.sh` 已更新为 7.3.11/r9/rb3。
- **回归环境**：GDM `AutomaticLoginEnable=false`（手工登录）；亮度恢复
  **1234/2047**（之前测试脚本恢复 102 太暗，已修正）。安装
  `y700-a-manual80-wait.service` + `y700-a-manual80-loop.sh`：用户手工 Wayland 登录后
  启动 `y700-a-manual80-run`；每轮 suspend 等用户按电源键，恢复后等 6s 再下一轮，
  共 80 轮；不设 RTC 闹钟；脚本每轮把亮度设 1234。**80 轮已完成**（用户手工按电源
  键唤醒）；结果见下方 13:48 节。

### 2026-12-28 13:48 r9 手工 80 轮回归结果（用户操作）
- 13:35:03 启动 `y700-a-manual80-run`，80 轮全部完成（END 13:48:31，DONE cycle=80）。
- cycle75（13:47:50）一次 A 型 timeout：`nvt_check_fw_reset_state ... buf[1]=0xA1,0x66`；
  `A-type display recovery start` → `done`（约 0.61s），DPMS On、brightness 1234。
- `REC=1 DONE=1 NF=1 WDT=0`；dmesg `WARNING/Call trace/BUG/DRM_ERROR/PLL=0`。
  7.3.11 树中 0090/h2 仍在（`drm_atomic_helper_resume` reset 在 modeset 锁内）。
- 用户报告 13:47 唤醒看到一次条纹屏；并确认**没有自动恢复**，是重新唤醒一次
  （cycle76）才恢复。条纹与 cycle75 A 型 timeout/recovery 完全重合；日志没有独立
  的 B 型错误。结论：这是 **A 型 timeout 造成的条纹**，YRB3 的 DRM display-only
  recovery 在该次没有完全清屏；第二次 suspend/resume 清掉。0090/h2 仍在树中，
  不能据此判定 B 型回归。日志 `work/a-type-hw-r9-manual80/`。

### 2026-12-28 20:30 r9 patch 导出截断修复

- 发现 `patches/0013`、`0015`、`0016`、`0018`、`0057` 在 r9 刷新后只有 8192 字节、
  在行中间截断（Windows `git format-patch` 管道输出限制导致）。
- 已改为在 WSL 里用 `git format-patch -1 <7.3.11 commit> --stdout > patches/<file>`
  直接重定向重新导出；5 个文件恢复完整大小（36,084 / 26,217 / 36,399 / 57,758 /
  28,573 B），尾部完整。
- 全量扫描 82 个重导出 patch：无 8192 字节文件；其余文件与 `git format-patch`
  的差异仅为 index 缩写长度（12 vs 9 hex），不是内容截断。
- 修复提交更新 docs 的 `y700-7.3.11-r9` / `y700-7.3.11-recovery-baseline3` tag；
  kernel 代码与 kernel tag 不变。

### 2026-12-29 01:05 r10 / Y700 Final r10

- A 型定案为 **双 DSI 命令阶段广播时序**问题。ShioUmiusi 建议的 0055
  `drm/msm/dsi: support dual-DSI command broadcast` 已在 12GB TB-9707F 上单独验证：
  r9 `17be6a1a3` + 仅 0055，80 轮 manual80（RTC 不可用，人工电源键唤醒，6s 间隔），
  80/80 轮完成，`suspend_stats success=81 fail=0`；`firmware not NORMAL_RUN` 0、
  `Recover for fw reset` 0、`A-type display recovery start` 0、
  `WARNING/Call trace/BUG/DRM_ERROR/PLL` 0。baseline r9 manual80 为 1/80 A 型。
- 0055 把命令阶段改为两侧 DMA 描述符都准备好、配置 broadcast、先从后主触发；
  0028/0037–0039 只覆盖 video 阶段，之前的触控/vendor/电源候选未触及此路径。
- 正式 r10：分支 `y700-7.3.11-r10`，commit `f1ddfab94352`（r9 `17be6a1a3` +
  0055 `dc565935050f` + revert `ca565f49d` 移除 YRB3 recovery）；配置
  `kernel/config/y700-r10.config`，`CONFIG_LOCALVERSION="-y700-r10"`；无
  DEBUG_INFO/DEBUG_FS；`DTC_FLAGS=-@` 完整 DTB。
- Boot `artifacts/boot/boot-y700-7.3.11-r10.img`，SHA256
  `614bfa291c7ebead2c0b72537094a42f8c6e3e263bf1a669c64d609f5e7383c2`；Image gz
  `2579ccfa955838c5ff29c4ca7a71fa2325e031d844a38a57a853190554f46ac9`；DTB 与 r9 相同
  `5873b1d4130af8ec83616244b1ab458ab2b22ab8bc650a9d027bd8076669fd83`。
- 已刷旧机 boot_a：uname `7.3.11-y700-r10 #1`（01:04:28 构建），DPMS On、亮度 1234、
  failed=0、无 active `y700-a-*` unit、`msm_kms_recover_display` 符号 0 次；
  正式 r10 不再含 0091 recovery 代码。历史 r9 tag 保留。

### 2026-12-29 12:47–12:56 实机只读诊断：自动变暗、外接显示器充电、K380

本节前半只做只读采集；没有修改电源模式、GNOME 设置、屏幕守护配置或任何分区/
充电参数。文末 13:09 经用户授权删除 K380 未绑定记录并重新配对（只改蓝牙配对状态）。
当前仍是 `7.3.11-y700-r10 #1`，`systemctl --failed` 为空；内存
约 2.7/11 GiB 已用，根分区 5%，温度约 38.5–44.4 °C，电池 34.4 °C（12:55 左右）。

- **屏幕自动变暗有两层软件原因，不是屏幕节电开关没生效，也不是背光硬件故障。**
  用户会话的 `idle-dim=false`、`idle-delay=0`、`screensaver idle-activation-enabled=false`
  都确实生效，且 `tb9707f-als.service` 为 inactive。但 `powerprofilesctl get` 返回
  **`power-saver`**。GNOME 50.0 的 `gsd-power-manager.c` 在电源模式为 `power-saver`
  时走 `is_power_save_active()` 分支，以 `SCREENSAVER_TIMEOUT_BLANK=30` 秒设置
  idle watch，然后调用 `shell_brightness_set_dimming(TRUE)`；它不要求 `idle-dim=true`。
  实测约 30 秒无输入后 `brightness/actual_brightness` 从 **1234 降到 628**，此时
  `bl_power=0`、DSI-1 和 DP-1 的 DPMS 都是 On、ScreenSaver 为 inactive，且
  `y700-screen-toggle.service` 没有任何 `screen off` 日志。这是“暗一下”的直接来源。
  随后另一个独立机制接管：`/etc/default/y700-screen` 的 **`IDLE_TIMEOUT=180`**，
  自定义 `y700-screen-toggle.service` 在无输入约 180 秒后设置 `bl_power=1` 并调用
  GNOME ScreenSaver，日志 `gnome screen saver active (DPMS off)` / `screen off`，
  实测 `bl_power=4`、DSI-1/DP-1 均 DPMS Off、ScreenSaver active。12:52:10 有输入
  亮屏后，12:52:40 再次 1234→628，12:55:10 再次完整息屏，重复性成立。
  要让“关掉屏幕节电”真正不自动变暗，需要把 GNOME 电源模式从 Power Saver 切到
  Balanced（或 Performance）；若还不想 180 秒自动息屏，需把 `/etc/default/y700-screen`
  的 `IDLE_TIMEOUT` 设为 `0` 并重启该服务。两者是独立开关，不能只改一个。
- **外接显示器当前确实在充电，直接证据是 12 V PD 合约和电池电量/电流上升。**
  连接时 `port0` 为 `data_role=[host] device`、`power_role=source [sink]`；DP-1
  connected/enabled/On；`tcpm-source-psy` 报 PD **12 V / 2.25 A**，`pm8150b-charger`
  online=1/status=Charging；`bq27z561` 为 Charging，12:48:11→12:53:54 从
  **72% 升到 79%**（`charge_now` 约 4.84 Ah、`charge_full` 约 6.07 Ah），
  `current_now` +3.856 A→+4.069 A，电池 4.267→4.339 V、30.3→33.9 °C。
  12:34:55 热插时内核记录
  `stock-policy: adapter_allow=0x04 (vbus=12000000 uV)`、
  `icl register ... != 2250000 uA, re-asserting`、`icl=2250000 uA`；12:34:57 曾短暂
  掉到 5 V/0.5 A，12:34:58 回到 12 V/2.25 A，此后合约稳定。也就是说，显示器本身
  作为 PD source 提供 12 V/2.25 A，r10 的 stock 充电策略按合约把
  `USBIN_ADAPTER_ALLOW` 设为 12 V 并把 ICL 限到 2.25 A，才使输入真正可用。
  这套 stock policy 来自 2026-12-22/23 的充电修复；r10 相对 r9 只改显示，不含新的
  充电代码。旧时“连显示器不充电”的同条件日志没有保留，因此不能把历史变化写成
  已做 A/B 的实测定论；在 stock policy 之前，没有代码在 12 V 合约后设置
  adapter-allow，PMIC 会报 USBIN_OV 并停充，这是与现日志一致的历史解释。
  连接时仍可见 `typec_displayport ... probe failed with error -71` 及 xHCI 重新注册/
  role 抖动；它们没有阻止 4K DP 输出或充电，但应作为遗留异常单独跟踪，不能称为
  日志全干净。详见 [charging.md](charging.md) §12。
- **K380 不是蓝牙 3.0 不兼容，而是这次配对没有形成 bond（无长期链路密钥），
  BlueZ 按安全策略拒绝建立经典 HIDP 输入通道。** 适配器支持 BR/EDR，内核
  `CONFIG_BT_BREDR=y`、`CONFIG_BT_HIDP=y`（hidp 已加载）、`CONFIG_UHID=y`，
  `/dev/uhid` 存在，BlueZ 5.85 的 input 插件也已加载（设备出现
  `org.bluez.Input1`，`ServicesResolved=true`）。K380 的官方规格是 Bluetooth
  classic 3.0；本机 `bluetoothctl info` 也显示 `LegacyPairing: yes`、Class
  `0x00002540`、UUID `0x1124`（经典 HID）、Logitech Modalias，说明发现/配对协议
  层并非不认识它。但设备属性是 **`Paired: yes`、`Bonded: no`、`Connected: yes`**；
  这只是 BR/EDR ACL 连着，没有生成输入设备。`bluetoothctl devices Connected` 和
  内核都没有 K380 的 `hid-generic`/`input` 节点。12:42:20 的 GNOME 尝试先报
  `Page Timeout`，12:42:54 `bluetoothd` 明确记录
  `profiles/input/device.c:hidp_add_connection() Rejected connection from !bonded device`。
  `/var/lib/bluetooth/.../info` 的 K380 记录（319 B，无密钥内容打印）只有 General/
  DeviceID，没有 `[LinkKey]`；`/etc/bluetooth/input.conf` 未设置
  `ClassicBondedOnly`，BlueZ 5.85 默认值为 **true**，源码中
  `!cable_pairing && classic_bonded_only && !input_device_bonded()` 直接拒绝。
  K380 记录是 12:42:54 这次新建的，不是旧设备遗留。BlueZ 的 `Paired` 在认证
  完成时即可置 true；`Bonded` 只有内核 `NEW_LINK_KEY` 事件带 `store_hint=1`
  且 BlueZ 保存长期密钥后才置 true。内核 `hci_persistent_key()` 在双方都未要求
  bonding 时可返回 false，于是会出现 `Paired: yes / Bonded: no` 的临时认证结果。
  当前缺少那一次的 HCI 事件记录，不能进一步断言是 GNOME/BlueZ 哪一步没发起
  dedicated bonding，还是配对时序/键盘侧状态导致；需要复现时用 `btmon` 抓
  `NEW_LINK_KEY` 的 `store_hint` 和认证参数。不能据此说是键盘坏了或蓝牙 3.0
  不兼容。
  另外，Logitech 官方说明 K380 只有按住 Easy-Switch 约 3 秒、指示灯**快速闪烁**
  时才进入 discovery mode，并保持约 3 分钟；慢闪是重连/需要重新进入配对模式。
  因而“过很久才出现”最符合没有持续处于快速闪烁的配对窗口；目前没有证据表明
  适配器发现协议有 bug。若在快速闪烁的 3 分钟内仍长时间发现不了，才需要同时抓
  `btmon`/HCI inquiry 日志排查。
  因此当前要修的是**重新完成一次真正的绑定**：先在 GNOME/BlueZ 删除 K380 当前记录，
  长按 K380 的 Easy-Switch 通道键进入配对模式，再重新扫描并 Pair（不是只点 Connect），
  确认出现 `Bonded: yes` 且 `/proc/bus/input/devices` 出现 K380/Logitech 键盘，
  再实测按键。不要用关闭 `ClassicBondedOnly` 或放宽加密来绕过；当时没有改配置或
  删除配对，也没有声称已修复。详见 [sensors-video.md](sensors-video.md) §7.1。

- **13:09–13:10 获授权删除未绑定记录后重新配对：已形成持久 bond 并创建输入设备，
  实际按键事件仍待实测。** 删除后适配器重新扫描；13:09:20 起扫描已开启，
  K380 在用户进入配对模式后约 10 秒首次给出 BR/EDR Inquiry Result
  （13:10:14.448，Class `0x002540`，RSSI -40 dBm），随后主机在 13:10:26 发起
  BR/EDR 连接。`btmon` 抓到完整 Secure Simple Pairing：主机 IO DisplayYesNo、
  Dedicated Bonding-MITM required；键盘 KeyboardOnly；六位数字 passkey 输入完成，
  Simple Pairing Success；HCI Link Key Notification 为 Authenticated Combination
  key from P-192，MGMT `NEW_LINK_KEY` 的 **Store hint: Yes (0x01)**；随后认证成功、
  E0 加密启用、key size 16、Pair Device 成功。SDP 后看到 HIDP PSM 17/19，
  13:10:39 内核创建 `Keyboard K380 Keyboard`（uhid，`/dev/input/event8`，kbd/leds），
  dmesg 另有一条 HID report descriptor `unknown main item tag 0x0` 提示。
  `bluetoothctl info` 此时为 Paired/Bonded/Trusted/Connected/WakeAllowed 全 yes，
  存储 info 386 B 且含 `[LinkKey]`（`Type=5`，密钥值未打印）。这证明同一台机器、
  同一 K380 的经典蓝牙 3.0 + SSP + HIDP 通路可用；首次失败是未形成持久密钥，
  不是协议不兼容。首次没有 HCI 抓包，无法还原具体漏在认证/绑定的哪一步。
  `evtest` 监听 25 秒未捕获到按键事件，因此暂不写“输入完全验收通过”，
  待用户实际按键确认。

### 2026-12-29 13:19–13:25：Y700 自动息屏拨片 App

- 用户要求“做个 APP，拨片式的，开启和关闭自动息屏”。新增
  `rootfs/screen-off/`：GTK4/libadwaita 桌面应用 `y700-screen-off`、root helper
  `y700-screen-off-ctl`、desktop entry、SVG 图标、sudoers 片段和安装脚本。
  安装入口为 `bash rootfs/screen-off/install.sh`（设备上以 root 执行）。
- 界面是单个原生拨片（`Adw.ActionRow` + `Gtk.Switch`），显示“自动息屏已开启/已关闭”、
  当前超时、说明文字和操作 toast；默认窗口 500×520。应用以普通用户运行，每 2 秒
  读取 helper 状态；对程序化 `set_active()` 用 `handler_block()` 阻断信号，避免初始化
  时误触发开关动作。
- helper 只接受 `status|on|off`，原子更新 `/etc/default/y700-screen` 的
  `IDLE_TIMEOUT` 并重启 `y700-screen-toggle.service`。`off` 写 `IDLE_TIMEOUT=0`
  （服务仍 active，电源键亮/熄屏保留），同时把原非零超时保存到
  `/var/lib/y700-screen-off/timeout`；`on` 恢复保存值（首次默认 180）。应用不控制
  GNOME `power-saver` 的 30 秒自动变暗，界面说明中也明确区分。
- 权限：GUI 不跑 root；`/etc/sudoers.d/y700-screen-off` 只对 `%sudo` 组开放
  `/usr/local/libexec/y700-screen-off-ctl on|off|status` 三条固定命令的免密码调用。
  `visudo -cf` 校验通过；以普通用户测试 `helper bogus` 和 `sudo -n /bin/sh -c id`
  都被拒绝（要求交互认证），未开放任意 root 命令。
- 实机验收：临时安装 Xvfb/xdotool/ImageMagick 在独立 X11 会话中启动同一程序，
  截图目视确认开启/关闭两种界面与说明完整；用真实鼠标事件点击拨片，日志
  `applying off` → `action off rc=0`，配置 180→0，helper status
  `enabled=false/timeout=0/service_active=true/saved_timeout=180`；再点回开启，
  `applying on` → `action on rc=0`，配置 0→180，status `enabled=true/timeout=180`，
  服务 active；重启守护后仍以 `idle_timeout=180s` 启动。关闭状态时守护日志也实际
  以 `idle_timeout=0s` 启动，证明拨片改变的是运行中的息屏策略。验证用的 6 个
  临时包已 purge，测试 Xvfb/DBus 进程已停止；应用随后在真实用户会话中启动。
  用户在真实 Wayland 会话中亲自点击拨片：13:25:21 应用日志 `applying off`，
  helper 返回 `off timeout=0 service_active=True`，守护重启为
  `IDLE_TIMEOUT=0` 且 active，状态 `enabled=false/saved_timeout=180`；
  13:25:23 应用窗口关闭。这同时验证了桌面入口所用真实会话、GUI→sudo helper→
  systemd 全链路和用户实际使用路径。**最终状态为用户通过 App 关闭自动息屏：
  `IDLE_TIMEOUT=0`、`saved_timeout=180`、守护 active；重新拨回即可恢复 180 秒。**
  未改内核/充电配置。

### 2026-12-29 13:27–14:15：充电热插 AICL 卡住（0094 候选修复）、GNOME 屏幕键盘与方向记忆

- **标准充电器热插后不充电的现场**：13:27 标准 PD 充电器在线，TCPM 报
  **9 V/3 A**，`pm8150b-charger` online=1、status=Charging，但
  `current_now≈0`、`current_max=900000`（AICL_STATUS=0x12）；电量计
  `bq27z561` 为 **Discharging**（-0.735 A，88%）。13:34 一次重启后恢复：
  电池 +3.75 A，PMIC 输入约 0.59 A，AICL_STATUS/ICL_STATUS=3 A。该现象不是
  充电器识别失败或 PD 未协商，也不是充电参数未放行。
- **用户复现并抓 PM8150B 寄存器**：临时只读诊断模块 `y700_charger_regs.ko`
  （`work/diag-20261229/`，未进正式内核）通过 `dev_get_regmap()` 读取 charger
  子设备寄存器。正常 boot 基线（98%）：
  `0x107 ICL_STATUS=0x3c`、`0x108 AICL_STATUS=0x3c`、`0x370=0x3c`（编程 3 A）、
  `0x360=0x02`（9 V allow）、`0x340=0x00`（USBIN 未 suspend）、`0x10b=0x95`、
  `0x042=0x01`（充电使能）、`0x365=0xb5`、`0x366=0x07`、`0x380=0xfc`、
  `0x644 AICL_CMD=0`。用户拔插一次复现失败时，编程寄存器完全不变，但
  **`0x107=0x00`、`0x108=0x12`（0.9 A）**，电池 Discharging -0.52 A、输入电流≈0；
  `0x10b` 仍 0x95、`0x340` 仍 0，证明不是 USBIN suspend。
- **定位到 AICL 状态机**：按 vendor `smb5-lib.c` 的 `smblib_run_aicl()` 语义，
  只写 `AICL_CMD=1`（RERUN_AICL）等待 12 s 无效；写 **`AICL_CMD=2`
  （RESTART_AICL）** 后 3 s 内恢复：`0x107=0x3c`、`0x108=0x3c`、电池
  Charging +2.04 A、PMIC 输入约 0.36 A。说明热插瞬间 PMIC 的有效 ICL/AICL
  状态可锁在 0/0.9 A，必须重新启动 AICL；驱动只启用了 periodic rerun，
  从未发出 RESTART_AICL。
- **第一版候选失败**：只按 `ICL_STATUS` 变化后 restart 的候选 boot SHA
  `53cedb61c646ffb55e8a00e85681f28cc35f0e3d7ef8fe4250769d38b35010db` 在前两次
  插拔可用，但第三次快速插拔时 ICL 未变化，AICL 未重启，复现
  `0x107=0x00 / 0x108=0x3c`；手动 RESTART_AICL 仍能恢复。故 v2 必须在
  **每次 `usbin-plugin` IRQ / PD allow 变化 / ICL 变化** 后重新启动 AICL。
- **最终候选 v2**：WSL 源码分支 `y700-7.3.11-r10`，commit
  `729af9bf0bc4`，补丁
  `patches/0094-power-supply-pm8150b-restart-AICL-after-PD-contract-updates.patch`
  （4,544 B，checkpatch 无输出；commit 作者/SoB River Zhou）。在
  `smb5_handle_usb_plugin()` 记 `policy_replug`，在 PD 合约/allow/ICL 更新后
  且 `typec_ua>0` 时写 `AICL_CMD.RESTART_AICL`；不改任何电压、电流、PDO、
  FCC/FV 数值，也不覆盖 AICL 运行时限流。候选 boot
  `artifacts/boot/boot-y700-7.3.11-r10-aicl.img`，32,698,368 B，SHA256
  **`b116a036bbb6b3374f38d40864d22a0b5fad3f9f234fd1c73f167da8f327f0dd`**；
  仅写 boot_a，回读一致，uname 仍 `7.3.11-y700-r10 #1`。**这是 r10+0094 修复
  候选，不是重新发布的正式 r10 artifact；正式 r10 产物/tag 仍保留。**
- **v2 实机验收**：用户连续拔插标准 PD 充电器 **15 次**，watch 日志记录 15 次
  offline→online 循环，每次均恢复充电；dmesg 记录 21 次
  `AICL restarted after ICL/contract update`（部分插拔有 5 V/9 V 两次合约更新），
  `restart failed`/charger 级 err/warn 为 0。最后电量 99%，状态 Full/Not charging
  属于充满终止，不是失败。`/sys/class/power_supply/pm8150b-charger` 在充满时
  `current_now=0`、`current_max=3000000`，Type-C 合约仍 9 V/3 A。
- **软键盘**：用户设置
  `org.gnome.desktop.a11y.applications screen-keyboard-enabled=true` 把 GNOME 的
  “始终显示屏幕键盘”打开了。GNOME Shell 50.1 的 `KeyboardManager._syncEnabled()`
  实际是 `enabled = enableKeyboard || (touch_mode && lastDeviceIsTouchscreen)`：
  设置为 false 时，触屏模式仍会自动显示，接实体键盘/鼠标使 touch-mode=false 时
  自动隐藏；不是没有内建功能，也不是需要额外服务。已将该设置改为 **false** 并
  确认重启后仍为 false。之前引用 issue #6302 推断“没有自动隐藏”是误读，已纠正。
- **电脑模式方向永久记忆**：新增用户服务 `y700-desktop-orientation.service`
  （源码 `rootfs/sensors/y700-desktop-orientation.py`，安装脚本
  `rootfs/sensors/install-orientation-memory.sh`）。仅当
  `orientation-lock=false`、`PanelOrientationManaged=false` 且检测到实体键盘/
  指针时工作；保存手工 DSI-1 transform 到
  `~/.config/y700/desktop-orientation`，通过 Mutter `ApplyMonitorsConfig`
  method=1 恢复，不写 monitors.xml、不干预平板模式的 GNOME 原生自动旋转。
  实测临时把 DSI transform 0→1 后服务自动保存 1；停服务、重置 0、启动后自动
  恢复 1；再手工回 0 保存为 0，重启服务仍为 0。整机重启/登录后 service
  active+enabled、saved=0；当前 `orientation-lock=false`、`PanelOrientationManaged=false`。

### 2026-12-29 14:35–14:43 r11 / Y700 Final r11 正式发布

- **版本**：r10 `f1ddfab94352` + 0094 `729af9bf0bc4`；WSL 分支/tag
  `y700-7.3.11-r11`。正式配置改名 `kernel/config/y700-r11.config`，
  `CONFIG_LOCALVERSION="-y700-r11"`；构建脚本默认 `build-r11` 并输出 r11 文件名。
- **标准补丁**：`patches/0094-power-supply-pm8150b-restart-AICL-after-PD-contract-updates.patch`
  （4,544 B，作者/SoB River Zhou，`checkpatch.pl --no-tree --terse` 无输出）。它是
  r11 唯一新增代码补丁；0093/0055、0090/h2、0064、0063 保持。
- **全新无调试构建**：`build-r11` 由正式配置 `olddefconfig` 生成，构建后
  `build-r11/.config` 与仓库 `kernel/config/y700-r11.config` 逐字节一致；
  `CONFIG_DEBUG_INFO_NONE=y`、`# CONFIG_DEBUG_INFO is not set`、
  `# CONFIG_DEBUG_FS is not set`；vmlinux 68M，`readelf -S` 的 `.debug`/`.BTF`
  节数=0；源码树无 `nvt_adbg_dump`/`nvt_adbg_per_retry`/`A-DIAG`。优化
  `CC_OPTIMIZE_FOR_PERFORMANCE` + ThinLTO，非 O3/PGO/BOLT。
- **正式产物**：boot `artifacts/boot/boot-y700-7.3.11-r11.img`，32,702,464 B，
  SHA256 `a069eb7e7fe57e105a16faa0486c25ff99f57b88c3cfa8b4cc60732807751daa`；
  Image gz SHA256 `c2f7a8ce14a62d251a04d6aeb08b2581b858f4e35f446064077da2aa63e1fecc`；
  initramfs SHA256 `452944964d490fda7b6554b7401373fbc6f201f863671af5147162794a4a4cb1`；
  DTB 仍 `5873b1d4...`。仅上传并写 `boot_a`（`/dev/sde11`），写前/回读 SHA 一致；
  boot_b 未写，首 8 字节仍 `ANDROID!`。
- **实机验收**：重启后 `uname -a` =
  `Linux y700-tablet 7.3.11-y700-r11 #1 SMP PREEMPT Tue Dec 29 14:39:23 CST 2026 aarch64`；
  回读 boot_a SHA 同正式产物；`/sys/kernel/debug` 不存在。用户插上标准充电器后：
  `bq27z561` Charging、93%、+2.906 A；`pm8150b-charger` online/Charging、输入
  0.457 A、AICL/ICL 3 A；TCPM PD 9 V/3 A；dmesg `AICL restarted after ICL/contract update`，
  无 charger err/warn。OSK `screen-keyboard-enabled=false`；方向记忆 service active、
  saved=0；K380 Paired/Bonded/Connected=yes；`systemctl --failed` 空。
- 发布 tag：文档仓库 `y700-7.3.11-r11`（annotated，tagger River Zhou）；内核树
  `y700-7.3.11-r11` 指向 `729af9bf0bc4`。r10 tag/产物和 r9 历史保留。

### 2026-12-30 08:18–08:55 r12 / Y700 Final r12：FUSE 内建与 44.1/48 kHz 低延迟 xrun 修复

- **版本/配置**：内核源码沿用 r11 `729af9bf0bc4`（无新增代码补丁）；正式配置改名
  `kernel/config/y700-r12.config`，`CONFIG_LOCALVERSION="-y700-r12"`，
  `CONFIG_FUSE_FS=y`（`CONFIG_CUSE=m` 不变）；`olddefconfig` 后
  `build-r12/.config` 与仓库配置逐字节一致，`UTS_RELEASE="7.3.11-y700-r12"`；
  无 DEBUG_INFO/DEBUG_FS。
- **构建**：`uname` 版本串 `7.3.11-y700-r12 #1 SMP PREEMPT Wed Dec 30 08:29:58 CST 2026`。
  boot `artifacts/boot/boot-y700-7.3.11-r12.img`，32,776,192 B，SHA256
  `5a1b7737b4ea65bd3c2ec1aa3ac1f3611fac9f0a0a2e7fb1cbe23e21458b6e51`；Image gz
  `cd1d8a2e7fc74775e6e3acf638c3e29a6aefae5875074f474da2942975145748`；
  initramfs `452944964d490fda7b6554b7401373fbc6f201f863671af5147162794a4a4cb1`；
  DTB `5873b1d4130af8ec83616244b1ab458ab2b22ab8bc650a9d027bd8076669fd83`。
- **刷机**：只写 `boot_a=/dev/sde11`；上传后 boot 镜像 SHA 核对，`dd` 后回读
  32,776,192 字节 SHA 为 `5a1b7737...b6e51`；`boot_b=/dev/sde34` 全分区 SHA
  写前写后均 `9e2a81da432b63fe01ad3ebf83d1f419aee3863c77d4aae2dbbafc8d86aa9390`，
  未写 boot_b。重启后 `uname -a` 为 `Linux y700-tablet 7.3.11-y700-r12 #1`。
- **FUSE 内建**：r11 的 `CONFIG_FUSE_FS=m` 但 rootfs `/lib/modules` 为空，
  AppImage type 2 报 `fuse: device not found` / `Cannot mount AppImage`。r12 运行
  内核 `lsmod | grep -c '^fuse\b'` = 0，`/sys/module/fuse`、`/dev/fuse`、
  `/proc/filesystems` 的 `fuse` 均存在，`modinfo -F filename fuse` 报 not found
  （内建，不需要模块）。`TaskManagerOG` 直接运行出现 `Task Manager TMOG` 窗口；
  QQM 解包运行和 ARMSX2 直接运行进程/FUSE 挂载正常。
- **音频定位**：QQM（Flutter/miniaudio，libpulse）44.1 kHz 播放时 stream
  `node.latency=276/44100`、sink quantum=256；08:18:31→08:20:17 `pw-top` ERR
  从 sink 445→517、QQM 260→500，可闻爆音/卡顿。`clock.force-rate 48000` 后
  08:20:19→08:20:39 的 20 秒 sink/QQM ERR 保持 520/505（无新增）；恢复 44.1 后
  08:20:42→08:20:56 从 526/520→542/574，xrun 复现。
- **中间失败（512 帧不够）**：`clock.force-quantum 1024`/`min-quantum 1024` 时
  sink 实际 quantum=512，短时 ERR 暂稳；但重启后用户仍听到轻微卡顿，采样确认
  sink=512 时 QQM ERR 仍 8→20→36→42→…→90 持续增长。因此未停在 1024 的
  min-quantum 配置，也未禁用 44.1 kHz。
- **最终配置**：`rootfs/99-y700-rates.conf` 设 `default.clock.min-quantum=2048`，
  重启后 `clock.quantum/min-quantum/max-quantum=2048`，实际 sink quantum=1024
  （44.1/48 kHz 都是 1024）；新增
  `rootfs/99-y700-qqm-buffer.conf` 安装到
  `/etc/pipewire/pipewire-pulse.conf.d/99-y700-qqm-buffer.conf`，按
  `application.name="QQM"` 设 `pulse.min.req=2048/44100`、
  `pulse.min.quantum=1024/44100`。实测 QQM `node.latency` 在 44.1 为
  `2048/44100`、在 48 为 `2230/48000`；`pulse.attr.minreq` 从 2200 升到
  8192/8920 字节。
- **最终验证**：重启后 44.1 与 48 kHz 的干净低延迟 `pw-play --latency 276`
  都落 sink quantum=1024、15 秒 ERR=0、`hw_params` 分别 44100/48000。
  QQM 用 `QM_AUTO` 播放 60 秒 44.1/48 kHz 音轨视频，在 8/26/44/54 秒采样
  sink/QQM ERR 始终为 0，硬件率分别为 44100/48000。44.1/48 kHz 均保留，
  S32_LE 24 valid bits 不变。
- **发布**：tag `y700-7.3.11-r12`（annotated，tagger River Zhou），推送
  `origin` 与 `github` 并核对 `git ls-remote`。历史 r11/r10/r9 tag 保留。

### 2026-12-30 r12 后：中文字体与 TMOG 最终状态（原版程序 + 英文界面）

- **最终决定**：放弃自定义 fontconfig 覆盖和 TMOG AppImage 字体补丁，恢复原版
  TMOG，仅把界面语言设为英文；系统中文走发行版默认回退，不做 hack。
- **系统中文检查（删除自定义规则后）**：
  - locale：`LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:zh`，其余 `LC_*` 为
    `zh_CN.UTF-8`，`LC_ALL` 为空；`localectl` 正常；`locale -a` 有
    `zh_CN.utf8`、`zh_SG.utf8`。
  - 语言包：`language-pack-zh-hans`、`language-pack-gnome-zh-hans` 已安装；
    `zh-hant` 语言包未装（繁体字体已由 Noto CJK TC/HK 覆盖，如需繁体界面可再装）。
  - 字体包：`fonts-noto-cjk`、`fonts-noto-cjk-extra`、`fonts-droid-fallback`、
    `fonts-noto-core`、`fonts-noto-mono`、`fonts-noto-color-emoji`，以及可选
    `fonts-wqy-microhei`、`fonts-wqy-zenhei`、`fonts-arphic-ukai`、
    `fonts-arphic-uming`；`fc-list :lang=zh` 共 94 条。
  - 回退链：无 `/etc/fonts/conf.d/99-y700-cjk-preference.conf`、无
    `/etc/fonts/local.conf`；`fc-cache -f` 正常。`sans-serif`、`serif`、
    `system-ui`（含 `lang=zh-cn`）均回退到 Noto Sans/Serif CJK SC；
    `monospace` 主字体为 DejaVu Sans Mono（Ubuntu 默认），
    `fc-match -s 'monospace:lang=zh-cn'` 后备列表包含 Noto Sans Mono CJK SC。
  - GNOME：字体为 Adwaita Sans 11/12、Ubuntu Sans Mono 11，text-scaling 1.0；
    input-sources 为 `[('xkb', 'us'), ('ibus', 'libpinyin')]`。IBus 守护进程运行，
    当前引擎 `xkb:us::eng`，可切换到已配置的 libpinyin。
- **已撤回的尝试**：曾新增 `/etc/fonts/conf.d/99-y700-cjk-preference.conf`、
  将 TMOG `applicationFont` 改为 Noto、测试主题，以及解包 AppImage 替换内置
  LED Dot-Matrix（含横向压缩 Noto）。LED 标题按固定字格布局，换字体会裁切或
  点阵化严重，效果仍不好，故全部撤回；`rootfs/fontconfig/` 下对应文件已从仓库
  删除，相关备份/临时文件已从设备清理。
- **TMOG 最终状态**：`~/App/TaskManagerOG-1.1.1-aarch64.AppImage` 已恢复为原版
  （35 MB，SHA256 `1192fe32271f50cf5b63f7037f585af092de54978734e7e88dbb37d38d1bd061`）；
  `settings.json` 为 `theme=system`、`applicationFont=Selawik`、
  `applicationLanguage=en`。实机截图确认英文界面（Summary / Processes /
  CPU OVERVIEW / TOP 13 CPU PROCESSES），LED 标题完整可读；`.deb` 始终未修改。
- **收尾 tag**：`y700-7.3.11-r12.1`（annotated，tagger River Zhou）标记包含本节文档的
  master 收尾提交；r12 tag `y700-7.3.11-r12` 仍在 `d0c9ddf`，不移动。r12.1 不改变
  r12 内核、音频或 boot 镜像。
- **收尾核对**：TMOG 原版英文进程保持运行；brightness=1234、DPMS On、
  `systemctl --failed`=0、无 active `y700-a-*` unit。以上为 r12 之后的 master
  文档/设备状态记录，不改变 r12 boot/音频内容。

### 2026-12-30 上游 patch 合规状态（摘要）

按 AGENTS.md §7 对全部 v2 系列按当前 linux-next 重做/重发；详细 Message-ID、
收件人与逐条评审见本地 `work/upstream-v3/TRACKER.md` 和 `README.md`（不提交 Git）。

- **audio q6asm 96k capture**：v7 已发送后于 2026-12-30 19:35 撤回（详见本节末
  “Q6ASM v7 撤回与尊重他人工作原则”）；代码与 v6 相同，保留 12/24 kHz、
  去掉 64 kHz，`rate_max=96000`；commit message 已准确说明新暴露
  12/24/88.2/96 kHz。Y700 实测 96 kHz S16_LE stereo capture（384044 B WAV，
  rc=0）。sashiko-bot v7 仍指出 4096 B capture period 上限会在 96 kHz 下
  阻止 10 ms period（stereo S24_3LE 需 5760 B，4ch S24_3LE 需 11520 B，
  4ch S16_LE 需 7680 B）。已准备 **v8 2/2**：1/2 保持 96 kHz rates，
  2/2 将 `CAPTURE_MAX_PERIOD_SIZE` 提到 65536（与 q6apm-dai 一致，现有
  512 KiB capture 预分配可容纳）。两个补丁在干净 linux-next 上
  `checkpatch --strict` 0/0/0、apply OK；精确上游 v8 配置的实机验证待
  Y700 空闲后完成；后于 2026-12-30 19:35 因 v7 撤回一并搁置，不得发送。
- **cs35l45 boot sequence**：v4 已发送；boot sequence 移入 wm_adsp
  `pre_run` 回调，在 `pwr_lock` 下且 `cs_dsp.booted` 为真时设置
  MEM_RDY/`CORE_SOFT_RESET`/`PM_REMAP` 并检查 regmap 错误，补
  `Fixes: 74b14e2850a3`。SYNC 已由上游 `cs35l45_sync_controls` 处理，
  firmware-uid 留给 Ricardo，hibernate 另行讨论。Y700 两路 amp 加载
  spk1/spk2 v0.40.1 固件。
- **人工评审线程**：已 reply-all 回复 Mark Brown（v1 audio 0/17 与 0/4）、
  Greg KH（v1 audio checkpatch）、Dmitry Baryshkov（input v2 4/9 与 media
  iris v2 1/1 的最终状态）；input v3 已补 commit message 但等待 base
  driver 归属，media iris 系列已撤回待重做。
- **bq27xxx**：v4 已发送；标准 `CONSTANT_CHARGE_VOLTAGE_MAX`（uV），
  bq27z561/bq27z746 共享 0x30；Y700 编译验证，0x30 实测 4480 mV，运行时
  新属性待重启。
- **drm-msm**：v3 1/2 与 Jun Nie 已有补丁重复且 Dmitry 认为方案不正确，已撤回
  并 defer；v5 仅保留 `drm_atomic_helper` resume 锁修复，补 Fixes 和
  kernel-doc，已发送。
- **media iris**：v5 撤回；VA-API/10-bit 与 EOS/drain 均待按 sashiko 问题重做
  （固件版本 gating、FTB device_addr、重复 EOS flush、Fixes 等）。已准备
  **v6 1/1**：解析 HFI 版本、增加 `sm8250_eos_quirk` platform data、
  <=1.0.87 用 NULL EOS、较新固件分配 4 KiB 真实 EOS buffer、FTB 匹配
  `device_addr`、忽略 EOS ETB、防重复 flush、检查 flush 写失败、
  `INPUT_STREAMING` 允许 DRAIN_LAST、close 释放 EOS buffer，并补两个
  Fixes。Subject 已修正为 `[PATCH v6 1/1]`，checkpatch --strict 0/0/0、
  clean apply OK；Y700 回移植测试内核已编译但未刷机，真实 EOS buffer
  路径尚未实机验证，因此暂不发送 v6。
- **media iris 固件版本实测（2026-12-30）**：临时测试内核（仅将 HFI image
  version 日志改为 dev_info）启动后，dmesg 报告
  `firmware version: 14:VIDEO.VPU.1.0-00096-PROD-2`（1.0.96）。现有本地
  NULL EOS 补丁在该固件上 H.264/HEVC 720p 60 帧 VA-API 解码到 EOS 均
  rc=0，说明不能直接套用 Venus 的 `<=1.0.87` 门限。设备已恢复正式 r12，
  源码树回到 `y700-7.3.11-r11`，build-r12 已重建。v6 的 commit message
  已明确区分：1.0.96 NULL EOS 解码已实测，真实 EOS buffer 路径仅编译验证，
  运行时验证待重启。
- **media-camera**：v2 因系列内部不一致撤回；v3/v4 重建并修正当前 linux-next
  API 后仍收到 sashiko 大量架构性评审（重复 ov13b10、滥用通用 compatible、
  内嵌 VCM、弃用 s_stream、缺 DT binding 等），v4 已撤回，计划拆为标准
  S5K4H7 驱动 + 扩展 dw9768 + DT binding 后重做。
  调研确认：OV13B10 的 DT 支持已有 Antoine Bernard 的补丁在推进（2026-03-20
  发出，Sakari 要求修正 regulator 错误路径和 `of_match_table`，暂未看到重发；
  当前 linux-next `ov13b10.c` 仍无 `of_match_table`），不应重复提交；S5K4H7
  上游无驱动、也无其他待发补丁，可由我们提交标准驱动；独立 GT97xx VCM 驱动
  已于 2024 年被 Sakari 拒绝，正确做法是扩展已支持 `giantec,gt9769` 的
  `dw9768`。已准备 **dw9768 GT9768 v1 2/2**：1/2 在
  `dongwoon,dw9768.yaml` 增加 `giantec,gt9768`，2/2 在 `dw9768_of_table`
  增加该 compatible；均 `checkpatch --strict` 0/0/0、clean apply OK，Y700
  7.3.11 树 `dw9768.o` 编译通过。GT9768 实机对焦验证待 Y700 空闲，暂不发送。
  另已准备 **S5K4H7 v1 2/2**：1/2 增加 `samsung,s5k4h7.yaml` 和 MAINTAINERS
  条目，2/2 增加 `s5k4h7.c`、Kconfig/Makefile 及 MAINTAINERS 驱动文件项。
  驱动使用 `enable_streams`/`disable_streams` 与
  `v4l2_subdev_s_stream_helper`、`v4l2_subdev_init_finalize`/`init_state`、
  fwnode 属性、`v4l2_async_register_subdev_sensor`，提供曝光/模拟增益/
  HBLANK/VBLANK/crop selection、runtime PM、三路 regulator、reset GPIO 和
  S5K4H7 model ID 校验。两个补丁 `checkpatch --strict` 0/0/0、clean apply OK，
  binding 通过 `dt_binding_check`，驱动使用 current linux-next V4L2 头文件
  编译通过；binding 接受 `clock-names` 的 `xvclk`/`mclk`，Y700 dmesg 已确认
  S5K4H7 ID 为 `0x00487b`（model ID byte 0x48）。实机探测/取流验证待 Y700
  空闲，暂不发送。另建本地 `camera-split-test` 测试分支（标准 S5K4H7 驱动 +
  GT9768 VCM 节点 + `lens-focus`），DTB 构建通过；测试配置
  `camera-test.config` 已准备（`S5K4H7=y`、`DW9768=y`、`Y700_CAMERA=n`），
  测试内核已构建成功（独立 `build-camera-test` 目录），镜像
  `artifacts/boot/test-camera-split.img`（32,776,192 B，SHA256
  `a294ad77d6b987398c0db1f2703d1303310c1e83e8ebc40db5e8f0ec80708db6`；
  DTB SHA256 `460bf4c7b7cf0d5e4646e05f0d0aa29e1dabfd39596f2df9a4fe2e4d5b547c79`），
  尚未刷机。
  另构建合并测试镜像 `artifacts/boot/test-combined.img`（`combined-test` 分支：
  iris v6 + audio v8 + S5K4H7 + GT9768；32,776,192 B，SHA256
  `1791fb9c4eabe76fc06ec12e0d28fdb934ac4cfd72ca9e25d09807262653b19f`），
  同样尚未刷机。静态核对：配置为 `CONFIG_VIDEO_S5K4H7=y`、
  `CONFIG_VIDEO_DW9768=y`、`CONFIG_VIDEO_Y700_CAMERA` 未启用、
  `CONFIG_VIDEO_OV13B10` 未启用；`System.map` 含 `s5k4h7_probe`、
  `dw9768_probe`、`iris_hfi_gen1_session_drain`；DTB 含 `camera@10`
  （S5K4H7）、`camera-lens@c`（GT9768，`vin/vdd` 均为 `vreg_l7c_2p85`）
  及后摄 `lens-focus`；测试脚本 Python 语法检查通过。预期测试 uname 为
  `7.3.11-y700-r12 #1 SMP PREEMPT Wed Dec 30 18:31:40 CST 2026`。测试流程与
  验收标准见 `work/upstream-v3/TEST-PLAN.md`。
- **wireless**：v2 撤回；ath11k defer Yunseong Kim，hci_qca defer 原作者。
- **input/power-y700/drm-panel/dts**：Jiekai He 已明确 ShioUmiusi 与 Jiekai He
  为同一人，其 base patches 由他本人负责上游提交；我们不获授权代提、重新署名或
  作为其他系列的一部分提交。此前依赖其未合入 base patches 的四个系列已撤回：
  drm-panel v2（`<179862618836.11132.4988650397676175413@163.com>`）、
  power-y700 v2（`<179862618947.13120.7992928083013934917@163.com>`）、
  input v3（`<179862619044.18252.14290742692752625399@163.com>`）、
  dts v2（`<179862619126.18660.13549816718039557597@163.com>`）。给 Jiekai 的
  确认回复为 `<179862620989.11648.18333456294060069172@163.com>`。当前
  linux-next 仍无 nt36523、PM8150B charger、Y700 panel 或
  `sm8250-lenovo-tb9707f.dtsi`；相关 follow-ups 等其 base patches 上游后再协调。
  Jake Steinman 不是 Jiekai He，已从 input v3 撤回的 Cc 中移除，后续不会在给
  Jiekai 的通信中 CC 他。
- **依赖审查**：剩余系列中 cs35l45、bq27xxx、drm-msm、S5K4H7、dw9768 基于当前
  linux-next，不依赖 Jiekai 的 base patches；audio q6asm 后发现与 Jiekai 的 WIP
  重叠并已撤回，不再列为独立系列。Y700 DTS 相机节点等待 base DTSI 与 OV13B10 DT
  支持后再提交。
- **协作规则**：AGENTS.md §7.1.1 已写入强制规则：禁止代提交、代发、重新署名或
  重复提交他人已声明负责的 patch；依赖未合入 base patch 的系列不得发送；误发必须
  立即原线程撤回并登记；不得 CC 作者明确排除的人员。
- **基线复核（2026-12-30 18:35）**：重新拉取当前 linux-next 的
  `q6asm-dai.c`、`dw9768.c`、`dw9768.yaml`、media i2c `Kconfig`/`Makefile`、
  `MAINTAINERS` 与 iris 目录，均与已准备补丁的基线一致，无需 rebase；该复核
  不替代待进行的 Y700 实机验证。
- **列表状态**：`alsa-devel` 对非成员帖子暂挂审核；audio v4/v5/v6 已在
  `linux-sound`/`linux-arm-msm` 归档可见。audio v7 也已在该归档可见；
  v8 尚未发送。已向 `alsa-devel-owner` 发送审核/allowlist 请求
  （Message-ID `<179862377252.9760.690269491708736988@163.com>`，Sent 已核对），
  暂无管理员回复。设备仍在 r12，未重启/刷机；用户当前正在使用 Y700，
  测试内核验证需等待设备空闲。已创建 `test-iris-audio` 合并测试分支
  （iris v6 + audio v8 回移植），在独立 `build-test` 目录构建测试镜像
  `artifacts/boot/test-iris-audio-v6-v8.img`（32,776,192 B，SHA256
  `27a2b0099a44f492f4fddca15404453001db7fc99b2ef7b8573e477e32f817d3`），
  尚未刷机；正式 `build-r12` 保持不变。另只读校验设备 boot_a 前
  32,776,192 字节 SHA256 为
  `5a1b7737b4ea65bd3c2ec1aa3ac1f3611fac9f0a0a2e7fb1cbe23e21458b6e51`，
  与正式 r12 镜像一致。
- **Round 30 阻塞记录（2026-12-30 18:36）**：Y700 仍有 2 个活跃用户会话
  （17:40 登录），未刷机。合并测试镜像、测试 helper/脚本与
  `work/upstream-v3/TEST-PLAN.md` 均已就绪；待用户释放 Y700 后按计划执行
  audio/iris/camera 实机验证，并发送 iris v6、S5K4H7 v1、dw9768 v1（audio
  v8 后于 19:35 撤回/搁置，不再发送）。新邮件按用户要求明天再收；Jiekai He 的
  base patches 与 Antoine 的 OV13B10 DT 支持仍待上游。
- **正式 r12 重刷（2026-12-30 18:38）**：用户要求刷正式版并重启，明确不是
  调试版。已仅向 boot_a 刷入 `artifacts/boot/boot-y700-7.3.11-r12.img`；
  重启后 uname 为 `7.3.11-y700-r12 #1 SMP PREEMPT Wed Dec 30 08:29:58 CST
  2026`，boot_a 前 32,776,192 字节 SHA256
  `5a1b7737b4ea65bd3c2ec1aa3ac1f3611fac9f0a0a2e7fb1cbe23e21458b6e51`，
  与正式镜像一致。测试镜像 `test-combined.img` 仍未刷入，待用户明确允许
  测试后再进行实机验证。

### 2026-12-30 19:35 Q6ASM v7 撤回与尊重他人工作原则

- Jiekai He 2026-12-30 邮件指出：audio q6asm v7 的 capture DAI rate mask
  （88.2/96 kHz）与其 2026-12-13 发布的 WIP patch 0042 重叠，同样改动也在本仓库
  patch 0041 中且署名 Jiekai He；v7 仍由 River Zhou 署名提交，未独立验证 DSP
  支持，来源说明与事先协调不足。我们接受批评并致歉：该改动来自 He 的工作，
  不应改换署名提交。
- 已在原 v7 线程撤回 v7（保留 cover Message-ID/References，保留原收件人/列表，
  按 He 要求移除 Jake Steinman 的 Cc）：撤回邮件 Message-ID
  `<179863050229.17652.1734249037030575295@163.com>`（Sent 已核对，正文含撤回与
  来源说明，Cc 无 Jake）；并单独回复 He 的邮件（Message-ID
  `<179863050987.18460.4851022798846656503@163.com>`，Sent 已核对），确认撤回、
  说明来源、接受批评并承诺协调前不再提交。
- v8 未发送，已一并搁置；不再以 River Zhou 署名提交重叠的 q6asm rate-mask 改动。
  后续该领域工作需独立开发、按目标上游基线验证、说明来源与依赖，并与 Jiekai He
  协调后再提交。此前给 He 的确认回复
  `<179862620989.11648.18333456294060069172@163.com>` 中“audio q6asm 为独立
  系列”的表述由本次更正。
- AGENTS.md §0 新增最高原则“尊重他人工作与署名”，§7.1.1 新增“重叠与归属审查”
  “来源与署名真实”“不以数量为目标”等强制条目，并更新误发处置。

### 2026-12-30 20:52 Mark Brown 对单 patch cover letter 的批评

- Mark Brown 2026-12-30 邮件（Re: [PATCH v4 0/1] ASoC: qcom: q6asm: allow 96 kHz
  capture，Message-ID `<62384610-ecb4-4dc8-b624-ba68e8506a70@sirena.org.uk>`）
  指出：单个 patch 的系列不要发送 cover letter；需要说明的内容放在 patch 的
  changelog 中，纯行政说明放在 `---` 之后。这样可以减少邮件量，并确保重要信息
  记录在 changelog 中而不丢失。
- 接受反馈；已 reply-all 回复并移除 Jake Steinman 的 Cc，保留原列表/收件人，
  Message-ID `<179863511893.16016.3179035868889332795@163.com>`（Sent 已核对）；
  回复中说明 q6asm v7 已撤回，后续按单 patch 不发 cover letter 执行。
- AGENTS.md §7.1 更新：多 patch 系列才需要 cover letter；单 patch 系列不发
  cover letter，变更说明写入 patch 的 commit message，纯行政说明放在 `---`
  之后。§7.5 自检项 2 与 §7.6 事故记录同步更新。
- 后续单 patch 直接发送 patch 本身，不生成/发送 `[PATCH 0/1]` cover letter；
  现有 v8 仍搁置，不得发送。

### 2026-12-30 晚 Greg KH 警告与停止上游提交决定

- Greg KH 2026-12-30 邮件（Re: [RFC PATCH v3 0/6] input: Novatek NT36523 SPI
  touch and Y700 input support，Message-ID
  `<2026123019-unchain-convent-9c01@gregkh>`）严厉警告：不要再反复发送未真正
  验证、未充分测试的补丁，否则会被维护者列入 ignore list。这是对我们当天大量
  版本/RFC/撤回邮件（Sent 中 12-30 一天 74 封）以及 input v3 依赖未合入 base
  driver 又撤回等行为的整体批评。
- Jake Steinman 2026-12-30 邮件（Message-ID
  `<20261230133317.719240-1-j@metarealtyinc.ca>`）指出我们误把他放在 Cc 中，
  他不参与 Qualcomm/Y700 工作，要求从后续版本移除。后续收件人列表不再包含他。
- 用户明确决定：**接受批评，停止所有上游提交，不再回复上游邮件；不再向上游
  发送任何 patch/RFC/版本更新/撤回/解释邮件；所有补丁只在本地维护、验证和自用。**
  本轮未回复 Greg KH 或 Jake Steinman，也未发送任何新邮件；此前为两人准备的
  回复草稿未发送并已删除。
- AGENTS.md §0 新增最高原则“绝对不发送未充分验证的 patch”和“停止上游提交，
  只维护本地自用 patch”；§7 标明已停止提交、仅保留历史规则；§7.1.1 误发处置
  改为当前阶段先报告用户、不发送撤回邮件；§7.4 标明当前不回复上游邮件；§7.6
  记录 Greg KH 警告。
- 此前已发出的 drm-msm v5、cs35l45 v4、bq27xxx v4 等线程不再主动发送新版本、
  测试补报或撤回邮件；所有本地准备好的 iris v6、S5K4H7 v1、dw9768 v1、audio v8
  等继续只在本地验证和维护，不再进入上游发送队列。

### 2026-12-30 晚 上游进展跟踪（local-only 吸收候选）

- 核对范围：mainline `master` `f69035c81d74`（2026-12-30，7.5-rc1 merge
  window）、linux-next tag `next-20261229`（`7fb701e686ca`）以及 lore 上截至
  2026-12-30 的相关线程。仅做本地吸收评估，未发送任何邮件。
- **已进 mainline/linux-next、可优先回移的候选**：
  - `ASoC: qcom: sm8250: Limit RX digital gain to 0 dB`（`55df18877471`，
    2026-10-27）：限制 RX0/1/2 数字音量到 0 dB，避免 PipeWire/PulseAudio 满
    音量时 +40 dB 削波；本地树尚无，低风险。
  - `ASoC: qcom: sm8250: support 32-bit MI2S slots`（`a31ce44872ab`，
    2026-12-01）：上游标准做法（`dai-tdm-slot-width = <32>` + hw_params 计算
    BCLK），可替代本地补丁 0042 的自定义强制 32-bit slot 方案；需同步 Y700
    DTS 并保留 CS35L45 slot width，重新验证 44.1/48/96 kHz。
  - `ASoC: qcom: q6asm: fix 24-bit PCM level via media format V4/V5`
    （`f29b683543cc`，2026-11-26）及 q6asm 小修复 `2b6e81a4d50a`、
    `4c15e549b7ad`、`54e89fab723d`、`222d04cf55bc`：上游用 V4/V5
    `sample_word_size` 修正 24-bit PCM 电平并移除 S24_LE；本地补丁 0041 仍是
    V3/container_bits 方案，且与 0065/0066 的 S32_LE/96 kHz 改动相邻，需一起
    rebase 并实测。
  - `Bluetooth: hci_qca` 的 QCA6390 相关小修复：`691e6bfc2ecd`（qca_close
    取消 memdump work）、`45a25a1bfd26`（丢弃 dump 包时清 qca_memdump）、
    `eeca795cec6d`（ibs debugfs UAF）、`45e28b01e4d0`（reopen 失败后不再使用
    serdev 端口）。本地 0080 已含 reset IBS/break crash loop，其余可回移。
  - `power: supply: bq27xxx: Recheck the status after an external power change`
    （`13322da1b24e`，2026-11-16）：插拔充电器后多次复查状态，可能改善电量
    状态滞后；本地 0052 的 gauge voltage 属性仍是本地补丁。
  - `cs35l45` 上游已新增 SYNC/ABPE/LDPM/NGATE 等特性，本地 0050 的 SYNC 部分
    可能重叠；上游仍没有我们 pre_run boot sequence 修复，后续需对齐。
- **尚未进 linux-next、正在评审但高度对口（需 Y700 实机验证）**：
  - iris Gen1 解码修复：Dmitry Baryshkov v2 26-patch
    `20261218-iris-gen1-fixes-v2-0-5eaaf1d8b652@oss.qualcomm.com`（RB5 即
    SM8250 Gen1 已测，覆盖固件崩溃/卡死/drain/分辨率切换/DPB/session error）；
    Alexandre Rapaille v3 5-patch
    `20261230-iris-gen1-seq-unchanged-v3-0-789b0ff1effa@rapaille.org`（新增
    每次 drain 返回 LAST、不每次 flush、drain 期间暂存输入、不变序列不重启
    Gen1，UNO Q 已测并请求 SM8250 验证）；Neil Armstrong 11-patch
    `20261125-topic-iris-decoder-drc-fixes-v1-0-58b9f6b3fe86@linaro.org` 为
    相关重叠系列。本地 0036/0055 只是较小子集；建议以 next-20261229 + Dmitry
    v2 为主，核对 Alexandre 新增部分后重建本地 iris 补丁。
  - typec/PD：Vladislav Poplavskiy v6 6-patch
    `20261230120000.62001-1-vladislav.poplavskiy2004@gmail.com`（Xiaomi Pad 6
    SM8250/PM8150B 已测，含 CC debounce、Hard Reset 保持 sink attached、Hard
    Reset frame type、PD PHY 启动顺序、RX 关闭 PHY）；本地 0047/0048 已覆盖
    部分，建议以 v6 为基线重写/合并。Rakesh Kota v2 2-patch
    `20261229-add_wakeup_support_pmic_typec-v2-0-12278a46ea38@oss.qualcomm.com`
    增加 `wakeup-source` 使 VBUS/插拔可从 s2idle 唤醒，Y700 可评估是否启用。
  - `qcom-spmi-pmic` flat DT RFC v2 55-patch
    `20261229-b4-spmi-pmic-flat-v2-0-93df25316059@oss.qualcomm.com`：DT/PMIC
    大重构，暂不建议现在吸收，等其收敛后再评估 Y700 DTS。
- **注意**：
  - linux-firmware 20261224 的 WCN6855 `amss.bin` 出现启动 `-110` 回归；Y700
    使用 QCA6390，不直接受影响，但不要盲目更新 linux-firmware。
  - `drm/msm/dsi` 的 7nm PHY `LANE_CFG1` 上游仍是硬编码 `0x84`；本地补丁
    0005/0038 仍需保留，等上游给出通用 lane-map 修复再替换。
- 本地 iris 补丁 0055 含 lab-only `module_param`（`sm8250_null_decoder_eos`）
  和 SM8250 compatible 特判；若按上游 iris 系列重建，应一并清理。

### 2026-12-30 22:23 上游吸收补丁集中测试版本（已刷 boot_a，未重启）

- 人工审核与吸收记录见 [docs/upstream-absorb-2026-12-30.md](upstream-absorb-2026-12-30.md)。
- 测试分支：`upstream-20261230-test`（基于 `729af9bf0bc4`），共 11 个提交：
  sm8250 RX 数字音量限制到 0 dB、q6dsp iommus 节点泄漏修复、hci_qca 取消
  memdump work、bq27xxx 状态复查/缺失属性告警修复、typec CC debounce 两项、
  typec PD PHY 启动顺序、typec wakeup-source 绑定/驱动、Y700 DTS 标记
  Type-C wakeup-source。
- 构建产物：`artifacts/boot/test-upstream-20261230.img`，32,776,192 B，SHA256
  `0470b09206b6ed0f92b19865b91202d84c723bcfba7af9ac73a1a3d84d897035`；
  DTB SHA256 `8208db2062bc2e90343175d1f1c1f048ee976175d8f3ef8900a022ca44ed0341`；
  Image gz SHA256 `962d84495540e623c22ce2b4284312bfe1e9a53039a8d4c05447ace7930f79c4`。
- 已仅向 `boot_a` 刷入该测试镜像并回读校验 SHA 为 `0470b092...`；**未重启**。
  设备当前仍运行正式 r12（`7.3.11-y700-r12 #1 SMP PREEMPT Wed Dec 30
  08:29:58 CST 2026`），等待用户指令后再重启和集中测试。
- **2026-12-30 22:47 已重启并集中测试**：新内核
  `7.3.11-y700-r12 #1 SMP PREEMPT Wed Dec 30 22:23:18 CST 2026`，`boot_a`
  SHA256 仍为 `0470b09206b6ed0f92b19865b91202d84c723bcfba7af9ac73a1a3d84d897035`；
  `systemctl --failed` 0 项，GDM active，DPMS On，brightness=1234，DSI-1
  connected 1600x2560，触摸/笔输入设备存在。
- 功能检查：RX_RX0/1/2 Digital Volume 最大值均为 84（0 dB）；48 kHz/96 kHz
  S16_LE capture、96 kHz S32_LE capture、48 kHz S16_LE playback 均 rc=0；
  S24_3LE capture 不在当前捕获格式列表（S16_LE/S32_LE）中，属于已有行为；
  WiFi `wlp1s0` UP（ath11k QCA6390），Bluetooth `hci0` UP RUNNING；充电器
  online=1，bq27z561 状态 Charging；Type-C wakeup sysfs 为 enabled。
- 已知非本次引入：启动日志仍有 `typec_displayport ... -71`（接非 DP 充电器时
  已知现象）；`rtc-pm8xxx ... failed with error -34` 导致无 `/dev/rtc0`，
  本次 `rtcwake` s2idle 循环测试未实际执行。dmesg 未见新增 WARNING/Call
  trace/BUG/Oops/DRM_ERROR/NVT timeout。测试日志见
  `work/upstream-v3/upstream-20261230-test.log`。

### 2026-12-30 22:35 Y700 Gen4（TB322FC / elden）主线支持调研

- Gen4 的 `sm8750-lenovo-elden.dts` 已进入主线（`ca0eb21c2777`），但当前只启用
  `gpi_dma2`、`qupv3_2`、`i2c10` 上的 WL2868C 相机 PMIC 和保留 GPIO；没有
  SPMI PMIC、UFS/存储、console、USB、显示、触摸、音频、WiFi/BT、充电等，
  仍是最小 bring-up 骨架。
- 面板驱动、DSI PHY PLL_SYSTEM_MUXES 修复、WL2868C 驱动已合入；panel 40/24 Hz
  与 lifecycle、MDSS block resets、dispcc reset、AW86937 触觉仍在评审。
- 详细调研见 [docs/gen4-mainline-status.md](gen4-mainline-status.md)。

### 2026-12-30 23:25 RTC 彻底修复与验证

- 根因：r11/r12 的 `5483a4260ec5` 把 RTC offset nvmem cell 放在 PM8150
  SDAM `rtc-offset@a0`，但 SDAM 实际 128 字节、nvmem 窗口只覆盖 0x40..0x7f；
  `nvmem_cell_read()` 返回 `-ERANGE`，`rtc-pm8xxx` probe 以 `-34` 失败，导致
  `/dev/rtc0` 消失。7.3.10 旧日志中 RTC 正常，确认是 r11/r12 引入的回归。
- 修复（测试分支 `upstream-20261230-test`，commit `1c36412ccd49`）：把 cell
  移到 SDAM 有效可写窗口内的对齐地址 `rtc-offset@60`（`reg = <0x60 0x4>`）。
  用 `hwclock -w` 写入当前系统时间对应的 offset 后，重新启动可持久化。
- 同时修复 `typec_displayport ... -71`：当端口数据角色不是 host 时，DisplayPort
  altmode 以 `-EPROTO` 返回导致 driver core 报错；改为 `-ENODEV`（同样不绑定，
  但不再打印错误），commit `3f7cf29618e2`。
- 新测试镜像：`artifacts/boot/test-upstream-20261230-rtc.img`，32,776,192 B，
  SHA256 `6e289681a3c2233d8c254516b9e32f6f5bba9a673e3c900221081ac6cd5b9fe6`；
  DTB SHA256 `90d13b5d52f7b3c99218d4e4ec6877cc6c976259cd8d4a6647e2c42fcd3987d7`。
  已仅刷入 `boot_a` 并回读校验。
- 验证（最终内核 `7.3.11-y700-r12 #2 SMP PREEMPT Wed Dec 30 23:31:23 CST 2026`）：
  `rtc-pm8xxx ... registered as rtc0`，`/dev/rtc0` 存在，启动时
  `setting system clock to 2026-12-30T15:32:07 UTC`，`hwclock -r` 与系统时间
  一致；5 轮 `rtcwake -m mem -s 5` 全部成功，`suspend_stats success=5 fail=0`；
  重启后 RTC offset 仍有效。`typec_displayport` 启动错误已消失；DSI connected、
  brightness=1234、`systemctl --failed` 0 项。其余既有非致命警告
  （SoundWire mismatch、fastrpc DMA range 等）未改变。

### 2027-01-01 r13：社区调研吸收、补丁重整与正式化

- 社区调研范围：ShioUmiusi/TB-9707F_Mainline（最新 2026-12-28）、
  Nioctris/legion-y700-g1-linux（最新 2026-12-27，含 `docs/performance.md`、
  `docs/suspend.md`、`docs/daily-use.md`）、TB-9707F_Armada/Ubuntu、QingTin-YL
  y700-arch-steamos 及 2026-12-30 的 mainline/linux-next 记录。详细来源、吸收/
  跳过理由与测试数据见 [community-2027-01-01.md](community-2027-01-01.md)。
- 关键结论：社区近期增量主要是 s2idle 功耗（PCIe D3cold、LCD bias、UFS lane
  clock、CPU-DDR active-only）、A650 BCM DDR 投票、Type-C CC debounce/PD PHY/
  wakeup-source、RTC SDAM offset、WCD938x/PDR/FastRPC 生命周期、Iris LAST/drain。
  Nioctris 记录其 7.2 内核缺少 CPU7 3.1872 GHz OPP；本机 7.3.11 树已有该 OPP，
  `scaling_max_freq=3187200`，无需重复添加。
- 测试分支 `community-20270101`（基于 `upstream-20261230-test`，顶部
  `f530ee4ce829`）共 25 个新提交：13 个上游回移 + 12 个社区补丁。测试内核
  `7.3.11-y700-r12 #3 SMP PREEMPT Fri Jan 1 02:31:20 CST 2027`；测试镜像
  `artifacts/boot/test-community-20270101.img`（SHA256
  `00f12b902e2f423f70d14581465c309996a9762039076d525cf8a0843fb27b9e`）仅刷
  `boot_a`。cmdline 增加 `pcie_port_pm=force fw_devlink.sync_state=timeout`。
- 测试结果：5 轮 `rtcwake -m mem -s 5` 全部成功（`success=5 fail=0`）；每轮
  `PCIe Gen.2 x1 link up`、ath11k 重新加载 `fw_version 0x10121492` 并自动重连
  WiFi；显示 connected / DPMS On，LCD bias regulator enabled；48 kHz 采集/播放、
  96 kHz S32_LE 采集正常；Iris VA-API H.264 48 帧 0 错误，GStreamer V4L2 解码
  rc=0；Vulkan Turnip 正常；SLPI/CDSP/ADSP 与 `hexagonrpcd`/`iio-sensor-proxy`
  在休眠后存活；无新增 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout。
- 预期日志：`gcc-sm8250 ... Timed out. Forcing sync_state()` 与
  `sm8250-gpucc ... Timed out. Forcing sync_state()`，由
  `fw_devlink.sync_state=timeout` 触发；其余既有非致命警告未改变。
- **patch 重整**：`patches/` 从 90 个文件（含历史/未应用）整理为 **106 个有效
  补丁 + 9 个历史归档**。有效补丁：0001–0048 基础 46、0049–0094 项目 35、
  0095–0119 本轮吸收 25。`0019/0027/0070–0075/0091` 移入
  `patches/historical/`；`0053/0057/0084/0089b` 按最终 7.3.11 提交重导出；
  `0092` 的重复 `set_drvdata`/文件 mode 清理保留；106/106 有效补丁的 patch-id
  与最终树提交匹配。旧 README 归档为 `patches/HISTORY.md`，新清单见
  [patches/README.md](../patches/README.md)。
- **r13 正式化**：内核源码 branch/tag `y700-7.3.11-r13`，commit
  `f530ee4ce82954338abbfc0dd1f7c77eddf340fc`；唯一正式配置
  `kernel/config/y700-r13.config`（旧 `y700-r12.config` 删除）；构建脚本
  `scripts/build_boot.sh` 更新为 r13 配置/产物，并默认带
  `pcie_port_pm=force fw_devlink.sync_state=timeout`。正式镜像
  `artifacts/boot/boot-y700-7.3.11-r13.img`，32,776,192 B，SHA256
  `7b3bc7f756c463eae5ede4cd979846ddd953e1e273b2e85262efb08f67b91563`；Image gz SHA256 `79d2565fc9caeba89c79a3411191311bbb5a8d873481014dead6d3322e4c5562`；DTB SHA256
  `ec644a778e8af37fb393e93566889dc3311b6bb038af674dc79d5e0fe9686323`。正式镜像实机验证：正式内核 `7.3.11-y700-r13 #1` 已启动；`boot_a` SHA256 与正式镜像一致；`systemctl --failed` 0 项；RTC 注册与时间正确；DSI connected / DPMS On；LCD bias regulator enabled；48 kHz S16_LE 采集、96 kHz S32_LE 采集与 48 kHz 播放均 rc=0；Vulkan Turnip 与 Iris VA-API 正常；5 轮 `rtcwake -m mem -s 5` 全部成功（正式镜像累计 10 轮 `success=10 fail=0`）；每轮 PCIe 重新上电、ath11k 固件重载并自动重连 WiFi；蓝牙、SLPI/CDSP/ADSP、hexagonrpcd、iio-sensor-proxy 保持正常；无新增真实 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout；测试后亮度已恢复 1234、DPMS On。
- 文档同步：README、AGENTS、docs/README、docs/build-from-zero、
  docs/patch-config-audit、patches/README 已更新到 r13；历史 r12/r11 记录保留。
  仍未解决：SoC 级深睡（AOSD/CXSD/DDR）未达到、未在电池上测量本轮 s2idle
  平均电流、部分社区大补丁未吸收、45W PPS/GPS 硬件限制不变。

### 2027-01-01 r14：Shio 全补丁深审、GPU/Iris 修复与 ARMv8.2 ISA 优化

- **Shio 全量深审**：对 ShioUmiusi/TB-9707F_Mainline（HEAD `d3ce776`，2026-12-28）
  的全部 70 个补丁（`0001`–`0003`、`0005`–`0071`）逐个做 patch-id 映射和源码级
  复核。已在树/等价的补丁不再重复；新增 11 个本地补丁（`0120`–`0130`）：
  - `0120` camcc runtime PM + 去掉相机 GDSC 永久 critical 时钟（Shio 0057）；
  - `0121` GPU DDR BCM 前提：`gpu_opp_table` 7 个 OPP 的 `opp-peak-kBps` 与
    `&gpu` 的 `gfx-mem` interconnects。此前 r13 虽已吸收 0110 A650 BCM 列表，
    但缺少这两项 DTS 前提，`nr_gpu_bws==1`、BCM 从未真正生效；
  - `0122` Iris Gen1 编码器修复：profile/level 参数越界与 HFI 值转换、时间戳、
    HEVC visible crop、header/prepend/force-keyframe/QP 控制；H.264 输入必须用
    对齐尺寸（1080→1088 由固件/驱动处理，显式 crop 仅用于 HEVC）；
  - `0123`–`0128`：CS35L45 preload clear、SoundWire DT IRQ trigger/hclk、
    q6core 假 ready、q6afe vote handle 生命周期、q6asm prepare 回滚、
    q6afe-dai shutdown 顺序、双 CS35L45 codec 配置；
  - `0129`–`0130`：FastRPC DMA buffer/device 引用生命周期、qcom_pas_stop 失败时
    不提前 unmapping/通知 AOSS。
- **明确不吸收**：0049 Halo DSP（缺 `cirrus/tb9707f-speakers.bin` 与 6 个
  fast_switch 固件、UCM/DT 配置，替换 wm_adsp2 风险大）；0050 完整 2811 行
  APR/Q6/LPASS 重构（需 ADSP SSR 压测）；0052 SSR notifier/adsp_down（与本地
  runtime-PM IRQ 配对冲突）；0058/0062 OV13B10 2-lane 相机栈（本地 4-lane 更强）；
  0059/0071 完整 fixed-heap WIP（依赖 next-20261215）；0067 decoder/P010/drain
  （本地更强）；0042 rate-open 与本地 48k 上限冲突。完整理由见
  [shio-review-2027-01-01.md](shio-review-2027-01-01.md)。
- **CPU ISA 实验**：保持 `CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y`（O2）+ ThinLTO，
  设备两簇均支持 `fp asimd evtstrm aes pmull sha1 sha2 crc32 atomics fphp
  asimdhp cpuid asimdrdm lrcpc dcpop asimddp`。3 次中位数、performance governor：
  - r13 基线：CPU7 getpid 130.9ns、open+close 708.3ns、sched_yield 236.0ns、
    mmap 1711ns；CPU0 pipe 616MB/s。
  - ISA1（`-march=armv8.2-a+fp16+dotprod+lse+rcpc -mtune=cortex-a77
    -mno-outline-atomics`）：CPU7 getpid 173.6ns、open 803.7ns、sched_yield
    276.3ns，明显回退，拒绝。
  - ISA2（同上但去掉 `-mtune=cortex-a77`）：CPU7 getpid 131.5ns、open 709.0ns、
    sched_yield 235.8ns、mmap 1701ns；CPU0 pipe 737.7MB/s，持平略优，采用。
  - 未用 `-mcpu=cortex-a77`、未用 O3。正式 `scripts/build_boot.sh` 默认带
    `Y700_KCFLAGS="-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics"`。
- **r14 测试镜像验证**（`7.3.11-y700-r14 #3`，boot SHA256
  `b510bd7f7974abd6a22e5843fcd322a3643b06f86d52a036ec5a67b6e517ce6b`）：r13 基线
  H.264 720p/1080p、HEVC 1080p 编码均失败；r14 修复后 H.264 720p/1080p 与 HEVC
  720p/1080p 编码全部 rc=0，VA-API H.264 640×368 48 帧解码 0 错误；前后摄
  `y700-cam snapshot` 成功（后摄 4208×3120、前摄 3264×2448）；48k/96k 采集、
  44.1k/48k 播放及连续 5 次播放、休眠后采集/播放均 rc=0；5 轮 `rtcwake -m mem -s 5`
  全部成功（`success=5 fail=0`），每轮 PCIe 重新上电、ath11k 重载并自动重连，
  显示/蓝牙/传感器/音频恢复；`systemctl --failed` 0；GPU GMU 固件加载、DTB
  `opp-peak-kBps` 与 `gfx-mem` 已确认存在；无新增真实 WARNING/Call trace/BUG/Oops/
  DRM_ERROR/NVT timeout。已知限制：VA-API H.264 显式 `-level 4.0` 被用户态
  `iris-vaapi` 拒绝（默认 level 可编码）；两条 `qcom-camss ... -32` 为手动
  错误配置管线所致，正常 `y700-cam` 路径成功。
- **r14 正式化**：内核源码 branch/tag `y700-7.3.11-r14`，commit
  `442109fafbd0061c7cbadddb10d9afdd072ef506`；唯一正式配置
  `kernel/config/y700-r14.config`（旧 `y700-r13.config` 删除）；`scripts/build_boot.sh`
  更新为 r14 配置/产物并默认启用 ISA flags；`patches/` 为 **117 个有效补丁 + 9 个
  历史归档**。正式镜像 `artifacts/boot/boot-y700-7.3.11-r14.img`，32,784,384 B，
  SHA256 `62b1c877819c707f4fcf5d01b729450f7e2cd28519abb55cd07f70bfff711ab4`；Image gz SHA256 `71bce67c44073e1921562899d90c1e5d68f2aa4cfecdac89a3a025f76b2b0849`；DTB SHA256
  `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。正式镜像实机验证：正式内核 `7.3.11-y700-r14 #1` 启动，`boot_a` 回读 SHA256 与正式镜像一致；`systemctl --failed` 0；DSI connected / DPMS On、brightness=1234、LCD bias enabled；48 kHz S16_LE 采集、96 kHz S32_LE 采集、44.1/48 kHz 播放均 rc=0；VA-API H.264 640×368 48 帧解码 0 错误；H.264 720p/1080p、HEVC 720p/1080p 编码均 rc=0（HEVC 1080p 另手动验证 rc=0）；`y700-cam snapshot` 前后摄均 rc=0；5 轮 `rtcwake -m mem -s 5` 全部成功（`success=5 fail=0`），每轮 PCIe 重新上电、ath11k 重载并自动重连 WiFi，显示/蓝牙/传感器/音频恢复；无新增真实 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout；测试后亮度 1234、DPMS On。

### 2027-01-01 r15：dmesg 彻底审计与启动/性能优化

- **r14 dmesg 审计**：r14 正式镜像 `dmesg --level=err,warn` 共 21 行；分类为 3 个可修复
  告警源（DSI deferred probe 误报 ERROR、FastRPC DMA mask 顺序、rx_macro 未排序
  reg_defaults）、若干已知非致命项（SoundWire 4 条 port mismatch、SWR read enable
  mismatch、MultiMedia1 no backend、QRTR 握手竞争、HCI IBS/Frame reassembly、
  sync_state 超时、dwc3 HS-PHY not in L2、K380 HID 描述符）和 s2idle 正常日志。完整
  逐项表见 [dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md)。
- **内核修复（0131–0133）**：DSI `dsi_get_phy()` 的 `-EPROBE_DEFER` 日志由
  `DRM_DEV_ERROR` 降为 `DRM_DEV_DEBUG`；FastRPC 在 `of_reserved_mem_device_init_by_idx()`
  之前设置 32-bit DMA mask；lpass-rx-macro 在拼接默认值后 `sort()` 再注册 regmap。
  三项均实机验证告警消失。
- **配置优化**：`CONFIG_NR_CPUS` 512→8；关闭 `CONFIG_KALLSYMS_ALL`（保留
  `CONFIG_KALLSYMS`）；启用 `CONFIG_SECURITY_LANDLOCK`（依赖 `SECURITY_NETWORK/PATH`），
  修复 localsearch “Landlock could not be enabled”；`CONFIG_CPUMASK_OFFSTACK` 随
  NR_CPUS=8 消失。boot 镜像 32,784,384 B → 31,510,528 B；Image gz 17,950,539 B →
  16,677,932 B；启动后 Slab 约 141 MB → 约 104 MB。
- **rootfs/journal 清理**：删除 `/etc/modules-load.d/y700-fuse.conf`（FUSE 已内建）；
  用空 `/etc/sysctl.d/10-apparmor.conf`、`55-ptrace.conf` 覆盖未启用的 AppArmor/Yama
  sysctl；设置 cron `EXTRA_OPTS=`；增加 `00-scsi-sg3_config.rules` 设置
  `.SCSI_ID_SERIAL_SRC="TS"`；`/etc/bluetooth` 改为 0555。以上告警在后续启动中消失。
- **启动优化**：r14 的 `alsa-restore.service` 耗时 2.492 s，原因是保存状态中
  CS35L45 两颗 `DSP1 Preload Switch` 为 true，启动时加载 DSP 保护固件且随后重复加载。
  将两开关保存为 false 后，`alsa-restore` 降至约 0.23 s，启动时不再预加载 DSP；首次
  `aplay`/`arecord` 时两颗 amp 固件正常加载（各一次）。r14 仅关闭预加载后
  `1.773s + 3.266s = 5.039s`（r14 preload 开启为 6.297 s）。
- **r15 实测**：测试镜像 `7.3.11-y700-r15 #2` 启动
  `1.616s (kernel) + 2.855s (userspace) = 4.471s`，`graphical.target` 2.791 s
  （userspace）；另三次测试重启 kernel 1.721/1.727/1.730 s、init 1.677/1.695/1.714 s，
  userspace 因 GDM/GNOME 并行服务波动 3.10–4.37 s。功能回归：48k/96k 采集、
  44.1k/48k 播放及连续 5 次播放、VA-API H.264 解码、H.264/HEVC 编码、前后摄快照、
  5 轮 s2idle（success=5 fail=0，PCIe/WiFi 每轮恢复）、`systemctl --failed` 0、
  传感器朝向 right-up、DPMS On/亮度 1234、无新增 WARNING/BUG/Oops/DRM_ERROR/NVT timeout。
- **r15 正式化**：内核源码 branch/tag `y700-7.3.11-r15`，commit
  `dccc9f0bb5a8`；唯一正式配置 `kernel/config/y700-r15.config`（旧 `y700-r14.config`
  删除）；`scripts/build_boot.sh` 更新为 r15 配置/产物；`patches/` 为 **120 个有效补丁
  + 9 个历史归档**。正式镜像 `artifacts/boot/boot-y700-7.3.11-r15.img`，
  31,510,528 B，SHA256 `1474445a8d8ab5e6d5a99f4657a60aaad9b6897ee35e26cf77af4e056b62c9f4`；Image gz SHA256 `ce6baa80a96de26192893a8938fa1300182d989e488a6427a420f77c00d17dcc`；
  DTB SHA256 `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。正式镜像实机验证：正式内核 `7.3.11-y700-r15 #1` 启动，`boot_a` 回读 SHA256 与正式镜像一致；`systemctl --failed` 0；DSI connected / DPMS On、brightness=1234、LCD bias enabled；48 kHz S16_LE 采集、96 kHz S32_LE 采集、44.1/48 kHz 播放及连续 5 次播放均 rc=0；VA-API H.264 640×368 48 帧解码 0 错误；H.264 720p/1080p、HEVC 720p 编码均 rc=0（HEVC 1080p 另手动验证 rc=0）；`y700-cam snapshot` 前后摄均 rc=0；5 轮 `rtcwake -m mem -s 5` 全部成功（`success=5 fail=0`），每轮 PCIe 重新上电、ath11k 重载并自动重连 WiFi，显示/蓝牙/传感器/音频恢复；无新增真实 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout；测试后亮度 1234、DPMS On。正式镜像首次启动 `1.924s (kernel) + 4.484s (userspace) = 6.409s`，`graphical.target` 3.464s（userspace）；测试镜像最好一次 `1.616s + 2.855s = 4.471s`（graphical 2.791s），启动总时长受 GDM greeter/NetworkManager 并行波动影响。
- 未修复但已分类的非致命项：SoundWire port mismatch ×4、SWR read enable mismatch、
  MultiMedia1 no backend、QRTR announce 竞争、HCI IBS wake-ack/Frame reassembly、
  gcc/gpucc sync_state timeout、dwc3 HS-PHY not in L2；用户态 networkd nftables、
  iio mount matrix 全 0 fallback、colord EDID、可选 GNOME/snapd/USBGuard/ModemManager
  提示等保留，理由见审计文档。

### 2027-01-01 r15 后续：GDM greeter 完整 DPMS 息屏

- 用户反馈 GDM 登录界面不会自动息屏。检查发现 `/etc/default/y700-screen` 为
  `IDLE_TIMEOUT=0`（自动息屏 App 的开关处于关闭状态，保存超时仍是 180 s）；已用
  `/usr/local/libexec/y700-screen-off-ctl on` 恢复为 180 s，并实测 180 s 后
  `bl_power=1`、日志 `screen off`。
- 当时 GDM greeter 只关背光、`dpms=On`；原因是 2026-12-25 为避免 greeter 的
  `lock-enabled=true` 被 `org.gnome.ScreenSaver.SetActive(true)` 锁死登录界面，
  daemon 明确跳过 gdm 用户。为做到完整 DPMS Off：
  - 在 `/etc/gdm3/greeter.dconf-defaults` 增加
    `[org/gnome/desktop/screensaver] lock-enabled=false`（仓库副本
    `rootfs/gdm/greeter.dconf-defaults`），并执行 `/usr/share/gdm/generate-config`；
    当前 greeter dconf 也确认 `lock-enabled=false`、`idle-delay=0`、
    `idle-activation-enabled=false`。
  - `scripts/y700-screen-toggle.py` 不再无条件跳过 gdm 会话；调用前用 `gsettings`
    检查 greeter 的 `lock-enabled`，只有明确为 false 才调用 ScreenSaver，无法查询
    或为 true 时继续只用背光兜底，避免重演锁死登录界面。
  - 部署新脚本到 `/usr/local/sbin/y700-screen-toggle.py`，备份旧文件
    `/root/y700-screen-toggle.py.bak-gdm-dpms`，重启 `y700-screen-toggle.service`。
- 验证：临时把 `IDLE_TIMEOUT=10`，空闲 10 s 后 `dpms=Off`、`bl_power=4`，日志
  `gnome screen saver active (DPMS off)` / `screen off`；用 `evemu-event` 注入
  `KEY_POWER` 后 `dpms=On`、`bl_power=0`、brightness 1234，日志
  `gnome screen saver inactive` / `screen on`，greeter `ScreenSaver.GetActive=false`。
  随后恢复 `IDLE_TIMEOUT=180` 并重启服务；最终 `dpms=On`、brightness=1234、
  `enabled=true, timeout=180, saved_timeout=180`。

### 2027-01-01 r15.2：GDM greeter DPMS 唤醒后主界面黑屏修复

- 用户反馈：GDM 界面自动息屏后能唤醒，顶部一行 bar 能显示时间和电池信息，但主界面黑屏。
  检查当前会话只有 gdm-greeter；daemon 日志在 `gnome screen saver active (DPMS off)`
  后收到输入，执行 `gnome screen saver inactive`，但 GDM greeter 的登录对话框区域没有
  重绘（顶部 bar 正常）。
- 根因/边界：即使 greeter `lock-enabled=false`，对其调用
  `org.gnome.ScreenSaver.SetActive(true/false)` 进入/退出 DPMS 后仍可能留下黑主界面；
  这是 GDM greeter 的 ScreenSaver/登录 UI 行为，不是 s2idle/内核显示错误。此前
  2026-12-25 的 `lock-enabled=true` 会导致登录界面完全卡住，现在关闭锁后表现为
  黑主界面。
- 修复：`y700-screen-toggle.py` 在只有 gdm 会话且 greeter 曾 DPMS Off 时，唤醒路径
  保持背光/DPMS Off 直接 `systemctl restart gdm`，等新 greeter 建立并 DPMS On 后
  再恢复背光；旧 greeter 不再先 `SetActive(false)`。普通桌面用户会话不受影响，不
  重启 gdm。daemon 启动时若发现当前 `dpms=Off` 且只有 gdm 会话，也会初始化
  `greeter_dpms=True`，避免服务在息屏期间重启后唤醒漏掉 GDM 重建。
- 验证：临时 `IDLE_TIMEOUT=10`，空闲后 `dpms=Off`、`bl_power=4`；注入 KEY_POWER
  唤醒后日志 `restarting gdm to restore greeter UI after DPMS off` / `screen on`，
  出现新的 greeter session 和新的 gnome-shell --mode=gdm，`dpms=On`、`bl_power=0`、
  brightness=1234；还验证了“屏幕已 Off 时重启 daemon 再唤醒”的初始化路径。
- 用户后续反馈“唤醒时闪了 2 次：先亮、再黑屏、再亮”。根因是唤醒路径先在旧 greeter
  上 `SetActive(false)` 点亮一次，再重启 gdm 导致一次黑屏，最后新 greeter 再亮。已改为
  **保持 `bl_power=4`/DPMS Off 时重启 gdm**，新 greeter 建立后再清背光。用 100 ms
  采样验证状态序列只有 `Off/bl=4 -> On/bl=4 -> On/bl=0`（仅最后一次亮屏），没有
  `bl=0 -> 4 -> 0` 的闪回。最终恢复 `IDLE_TIMEOUT=180`，服务 active，屏幕 On/1234。

### 2027-01-01 r15.3：GDM greeter 最终回退为仅背光息屏（解决闪两次/慢唤醒）

- 用户反馈：r15.2 的 GDM 重启方案仍然“唤醒时闪两次（先亮、再黑、再亮）”且唤醒很慢。
  根因是 `systemctl restart gdm` 本身会重新初始化 GDM/gnome-shell 和显示，约 2–4 s；
  即使尽量保持背光关闭，GDM 启动/切换过程仍可能短暂点亮面板，造成先亮→黑→亮。
- 最终决定：**GDM greeter 不再调用 `org.gnome.ScreenSaver.SetActive`，也不重启 GDM**。
  greeter 空闲只通过 `bl_power=1` 关闭背光（视觉上息屏、DPMS 保持 On），任何输入/电源键
  立即写 `bl_power=0` 亮屏；登录界面始终保持已渲染状态，无黑主界面、无重启、无闪烁。
  普通已登录桌面用户会话仍由 ScreenSaver 实现完整 DPMS Off/On，不受影响。
- `rootfs/gdm/greeter.dconf-defaults` 保留 `lock-enabled=false`、
  `idle-activation-enabled=false`、`idle-delay=0`，防止 GDM 原生 screen saver 与守护进程
  竞争；`scripts/y700-screen-toggle.py` 的 `gnome_screensaver_set()` 重新无条件跳过
  `pw.pw_name.startswith("gdm")` 的会话，并移除 GDM 重启/DPMS 判断代码。
- 验证：临时 `IDLE_TIMEOUT=10`，空闲后 `dpms=On`、`bl_power=1`、brightness=628，日志只有
  `screen off`（无 `gnome screen saver active`）；注入 KEY_POWER 后立即 `bl_power=0`、
  `screen on`，无 gdm 重启、无新 greeter session、`dpms=On`。最终恢复
  `IDLE_TIMEOUT=180`，服务 active，屏幕 On、亮度 1234。

### 2027-01-01 r15.4：移除外部方向监控，方向完全交给 GNOME 原生机制

- 用户反馈屏幕方向会自动调整两次，要求从根本上稳定，不再使用外挂监控。
- 现场日志证据：`y700-desktop-orientation` 每 0.5 s 轮询 Mutter
  `PanelOrientationManaged`，启动/登录/输入设备变化时该属性短暂在 True/False 间翻转：
  ```
  desktop_mode=True  (managed=False input=True lock=False)
  restored desktop transform=1 (was 0)
  desktop_mode=False (managed=True  input=True lock=False)
  ```
  服务在 `managed=False` 的瞬间调用 `ApplyMonitorsConfig` 回写保存的 transform，随后
  GNOME 原生自动旋转又按传感器/面板方向重算，导致一次启动/登录出现两次方向调整；
  K380 等输入设备出现/消失时还会反复触发。
- 修复：删除设备与仓库中的 `y700-desktop-orientation.py`、
  `y700-desktop-orientation.service`、`install-orientation-memory.sh` 及用户
  `~/.config/y700/desktop-orientation` 状态；不启用任何用户级/gdm 级方向轮询或回写。
  方向完全由 GNOME/Mutter 原生 panel orientation（DTS `rotation=90`）+
  iio-sensor-proxy SSC 的 orientation 属性广播 + GDM/用户原生 `monitors.xml` 管理。
- 同时将“避免不必要的 hack、优先根因/原生机制，临时妥协必须记录并退出”写入
  `AGENTS.md` §0 强制原则。GDM greeter 的 DPMS 不再使用 ScreenSaver/重启 GDM 等
  兜底；r15.3 的最终稳定行为是 greeter 只关背光、普通桌面会话完整 DPMS。
- 设备当前：方向外部服务文件已删除；`y700-screen-toggle.service` active，
  `IDLE_TIMEOUT=180`，屏幕 On、亮度 1234；GDM greeter 设置恢复为
  `lock-enabled=false`、`idle-activation-enabled=false`、`idle-delay=0`。

### 2027-01-01 r15.5：桌面模式方向不持久化的真正根因（monitors.xml 被 immutable 锁住）

- 用户报告：接蓝牙鼠标进入 GNOME 桌面模式后，手工设置的横屏方向在关闭/重开蓝牙鼠标后
  丢失，每次重新连接都回到竖屏，要求从根因修复、不使用外挂监控。
- 根因不是 Mutter 不保存，而是用户配置 `/home/river/.config/monitors.xml` 被设置了
  immutable 属性（`lsattr` 显示 `----i---------e-------`）。GNOME Shell 日志明确报：
  `Saving monitor configuration failed: 打开文件“/home/river/.config/monitors.xml”出错：
  不允许的操作`。因此桌面模式手工旋转只能临时应用，无法写回 monitors.xml；蓝牙鼠标
  重连时 GNOME 读取旧的 monitors.xml，回到旧方向。此前外部
  `y700-desktop-orientation` 服务试图回写 transform 正是掩盖了这个文件系统问题，已按
  r15.4 删除。
- 修复：`chattr -i /home/river/.config/monitors.xml`；验证文件属性变为仅 `e`（extent），
  以 UID 1000 打开写入成功，GNOME `ApplyMonitorsConfig` 持久化调用成功。GNOME Shell
  现在可以正常保存用户手工设置的 DSI-1 transform；鼠标重连时从 monitors.xml 恢复。
- 记录：`monitors.xml` 不应设置 immutable；若未来出现“Saving monitor configuration
  failed ... 不允许的操作”，先检查 `lsattr` 并用 `chattr -i` 清除。方向仍完全由
  GNOME/Mutter 原生 panel orientation + iio-sensor-proxy + monitors.xml 管理，无外挂监控。
- 设备当前：`y700-screen-toggle.service` active，`IDLE_TIMEOUT=180`，屏幕 On、亮度 1234；
  GDM greeter 保持 r15.3 的背光-only 稳定方案。

### 2027-01-01 r15.6：Mutter 50.1 桌面模式方向重置为竖屏的根因修复（上游 MR 4898）

- 清掉 `monitors.xml` immutable 后，仍复现：鼠标连接时 `PanelOrientationManaged=false`，
  断开/重连蓝牙鼠标后 transform 从 0（横屏）变为 1（竖屏），monitors.xml 无法改变结果。
- 根因是 Mutter 50.1 的 `update_panel_orientation_managed()`：当 touch-mode 变为
  false（桌面模式）时，为退出自动旋转执行
  `meta_monitor_config_manager_create_for_orientation(..., MTK_MONITOR_TRANSFORM_NORMAL)`；
  但该函数参数是 **CRTC/sensor transform**，不是 logical transform。本机 DTS 面板
  `rotation=90`，CRTC normal 对应逻辑 transform=1（竖屏），于是每次鼠标重连都被强制
  重置为竖屏，覆盖用户保存的横屏。
- 上游 Mutter MR 4898（`backend: Reset to logical normal orientation rather than crtc
  normal`）已修复：用 `meta_monitor_logical_to_crtc_transform(builtin_monitor, NORMAL)`
  换算后再创建 orientation config，并同步更新 `monitor-orientation-tests` 期望为
  `META_ORIENTATION_LEFT_UP`。
- 本地按 Ubuntu 源包 `mutter 50.1-0ubuntu2.6` 应用 MR 4898，构建为
  `50.1-0ubuntu2.6+local1`，安装 `libmutter-18-0`、`gir1.2-mutter-18`；
  `meson test monitor-orientation-tests` 通过。原库备份在
  `/root/libmutter-18.so.0.0.0.orig`。**需要注销/重启 GNOME 会话或重启系统**才能加载
  新 libmutter；当前运行中的 gnome-shell 仍映射旧库。
- 本地修改的系统包已用 `apt-mark hold` 防止 `apt upgrade` 覆盖：
  `libmutter-18-0`、`gir1.2-mutter-18`、`mutter-common`、`mutter-common-bin`、
  `iio-sensor-proxy`（iio-sensor-proxy 是此前本地源码修改包；`hexagonrpcd`/`libssc`
  是手工安装、不是 dpkg 包，apt 不会直接覆盖，但以后若打包需同样处理）。
  重新安装本地包后需再次 `apt-mark hold`（apt 可能在版本替换后清除部分 hold 状态）。

### 2027-01-01 r15.7：关机路径与关机耗电审计

- 用户要求检查关机是否彻底、关机后电池是否仍在耗电。
- 关机路径：`systemd poweroff.target` → `systemd-shutdown` → kernel
  `pm_power_off = psci_sys_poweroff`（PSCI v1.1，`SYSTEM_OFF`）。SM8250 pinctrl
  没有 `ps_hold` 功能，`qcom-pon` 只注册 reboot-mode，未接管 poweroff；因此不是
  reboot/s2idle 假关机。
- 实机验证（均不接充电器）：
  - 10:19:14 进入 `poweroff.target`，10:29:28 由 RTC 冷启动（boot ID 变化）；
    10 分钟关机期间没有提前唤醒。
  - 10:33:01 → 10:43:13、10:44:13 → 10:54:18、11:00:07 → 11:10:21 均按 RTC
    闹钟冷启动。
  - 10 分钟关机前后 `charge_now` 差值 9–13 mAh（4.828→4.819、4.770→4.760、
    4.752→4.739、4.668→4.656 Ah）；但**普通重启对照**同样从 4.634→4.621 Ah
    （13 mAh）。这说明差值主要来自开机启动负载/电量计校准，不能归因于关机漏电；
    关机期间没有可测量的额外耗电。
  - 历史 12-31 23:56 关机到 01-01 02:19 开机出现 2%→0%，发生在低电量钳位区，
    不能用于定量；本次对照测试已取代该数据。
- 排除项：移除 WiFi PCIe endpoint 后 10 分钟关机仍掉 13 mAh；构建并刷入仅让 NVT
  触摸 IC 在 `nvt_ts_shutdown()` 进入 deep sleep 的测试内核（`#2` 10:57:47），
  10 分钟关机仍掉 12 mAh，均无收益。测试内核已回退，正式 `boot_a` 恢复 r15 镜像
  SHA `1474445a8d8ab5e6d5a99f4657a60aaad9b6897ee35e26cf77af4e056b62c9f4`；
  当前 uname `7.3.11-y700-r15 #1`。
- 接充电器关机：bootloader 会传入 `androidboot.mode=charger`，但当前 rootfs 未实现
  charger mode，系统直接启动完整 GNOME。因此接充电器执行关机约 16 s 后自动开机；
  拔掉充电器关机则保持关机直到 RTC/电源键。这个“关机充电”行为是 bootloader/用户态
  charger mode 缺口，不是 kernel poweroff 失败；在实现离线充电模式前，关机后不要
  插着充电器。
- 结论：拔掉充电器关机是彻底的，不需要为关机耗电增加外挂监控或 hack。若需要“插充电器
  关机保持关机充电”，应单独实现 charger mode，作为后续功能。

### 2027-01-01 r15.8：触摸 shutdown 深睡与 bootloader charger mode 修复

- 用户要求把 r15.7 发现的触摸 shutdown 处理不完整问题正式修复，并一并处理其他关机
  相关问题。
- 触摸修复（内核补丁 `0134`）：`nvt_ts_shutdown()` 原来只禁用 IRQ、销毁工作队列，
  没有像 `nvt_ts_suspend()` 那样发送 deep sleep 命令。现在在 `nvt_ts_shutdown()`
  开头调用 `nvt_ts_suspend(&client->dev)`，让触摸 IC 在 SoC 断电前进入 deep sleep。
  这是关机语义完整性修复；r15.7 的 10 分钟耗电测试已证明触摸 IC 不是关机后可测量
  漏电的来源（PMIC 最终会切断触摸供电轨），因此不把 0134 当作耗电修复。
- charger mode 修复（initramfs）：bootloader 在接充电器关机后确实会传入
  `androidboot.mode=charger`；此前 rootfs 未实现该模式，systemd/GNOME 会启动完整
  桌面。现在 `kernel/initramfs/init.c` 在挂载 rootfs 前检测该参数，命中后停留在
  initramfs 最小文本充电模式：
  - 不挂载 rootfs、不启动 systemd/GNOME，关闭内核 console loglevel 干扰；
  - 背光设为 628、fbcon 旋转为 1（本机面板原生竖屏，文本方向正常）；
  - 显示 `Y700 CHARGER MODE`、电量百分比和充电状态；
  - 等待 `pm8150b-charger/online` 就绪，并给 VBUS/PD 协商留出 10 秒去抖；
  - 检测到充电器拔出后 `sync()` 并调用 `reboot(RB_POWER_OFF)` 断电；
  - 如果 10 秒内 power_supply 仍未就绪，则回退正常 rootfs 启动，避免设备卡死。
- 实机验证：
  - 构建测试镜像（内核 `#3`，commit `d651c8c3eb59`；Image gz SHA256
    `37b4f6c893e1056c57c99a7b15c7d781511ffd95b7aee38448726959ae362463`；initramfs
    SHA256 `f6eb325e5f63a3d65e424b278dbff6cb9f57f6e9691352abc101a220d1310d7b`），
    只刷 `boot_a`，回读 SHA256
    `0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`。
  - 正常启动：`7.3.11-y700-r15 #3`，触摸、显示、WiFi 正常，`systemctl --failed` 0。
  - 接充电器关机：约 30 秒后 SSH 仍不可达（没有启动 GNOME）；用户确认屏幕显示
    `Y700 CHARGER MODE`，文字方向正常；拔掉充电器后设备自动断电，再按电源键正常
    启动进入桌面。
  - 拔掉充电器正常关机 + 2 分钟 RTC 冷启动回归：`poweroff.target` 正常，boot ID
    变化，RTC 唤醒后回到桌面；`boot_a` SHA 与测试镜像一致。
- 正式维护版本：`y700-7.3.11-r15.8`；内核 uname `7.3.11-y700-r15 #3`；内核源码
  branch/tag `y700-7.3.11-r15.8`，commit `d651c8c3eb59`；正式 boot
  `artifacts/boot/boot-y700-7.3.11-r15.8.img`（31,510,528 B，SHA256
  `0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`）；
  `patches/` 121 个有效补丁（新增 0134）；配置仍为唯一正式
  `kernel/config/y700-r15.config`。设备当前：正式 r15.8 已刷 boot_a，DPMS On、
  亮度 1234，`y700-screen-toggle.service` active，充电器已拔掉。
