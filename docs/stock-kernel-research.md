# 原厂内核研究：范围、证据与 root Android 路线

> 目标不是把 4.19 全量反编译，而是回答会影响本机硬件安全与 bring-up 的具体问题：
> 哪个驱动、什么供电/时钟/复位顺序、请求哪些固件、写哪些寄存器、依赖哪些运行时状态。

## 1. 静态材料清单

| 材料 | 来源 / 版本 | 状态 |
|---|---|---|
| `work/stock-4.19-Image`、`work/stock-4.19.elf`、`.i64` | ZUI 15.0.361 OTA 的 4.19.157 vmlinux | 已有 IDA 数据库，约 204,695 个名字；此前只定位了显示/充电相关函数，尚未系统反编译目标子系统 |
| `work/stock-418-4.19-Image`、`work/stock-418-4.19.elf` | ZUI 15.0.418 QPST `image/boot.img` 的 vmlinux | 2026-12-22 离线提取，`vmlinux-to-elf` 恢复约 123,308 个符号；待建立 IDA 数据库 |
| `work/stock-vendor-modules/` | `.361` `vendor.img` `/lib/modules/` | 已只读抽出 21 个目标 `.ko`，包含 `qca_cld3_qca6390.ko` 与整套音频模块 |
| `downloads/ota418/extracted/` | `.418` QPST | `boot.img`、`dtbo.img`、`vbmeta.img`、`vbmeta_system.img` |

`.361` 与 `.418` 的 vmlinux 不是同一构建。涉及 `.418` 的具体行为时，应以
`stock-418-4.19.elf` 为准；`.361` 只作为同型号的对照。

## 2. 关键发现：只反编 vmlinux 会漏掉 WiFi 和音频

在 `.361` vmlinux 的 IDA 名字表中：

- 能查到 `cnss_*`（WiFi 平台/QMI 层）、`dp_ctrl_*` / `dp_display_*`、
  `dwc3_qcom_*`、`msm_ssphy_qmp_*`、`redriver_i2c_*`、`bluetooth_power`、`bt_power`。
- 查不到 `ath11k`、`qca_cld`、`cs35l45`、`wcd938x`、`q6afe/q6asm/q6adm`、
  `sm8250_snd` 等符号。

原因是厂商把 WiFi 驱动和音频驱动做成了 vendor 分区 `/lib/modules/` 下的可加载模块。
已从 `vendor.img` 只读抽出：

- `qca_cld3_qca6390.ko`（约 11 MB，带符号，有大量 `wlan_hdd_*`、`hdd_*` 等函数）
- `audio_machine_kona.ko`、`audio_cirrus_cs35l45.ko`、`audio_cirrus_wm_adsp.ko`、
  `audio_wcd938x.ko`、`audio_bolero_cdc.ko`、`audio_q6.ko`、`audio_adsp_loader.ko`、
  `audio_apr.ko`、`audio_platform.ko`、`audio_swr*.ko`、`audio_{rx,tx,va}_macro.ko` 等。

`audio_cirrus_cs35l45.ko` 的符号可直接定位到原厂 DSP 生命周期函数，例如
`cs35l45_dsp_loader_ev`、`cs35l45_dsp_boot_ev`、`cs35l45_fast_switch_en_put`、
`cs35l45_fast_switch_file_put`、`cs35l45_gpio_configuration` 等；这些正是
Nioctris `docs/audio.md` 中尚未完全对齐的 CSPL 保护/校准路径。

## 3. 各目标子系统的静态分析重点

### WiFi / 蓝牙

- 静态：`cnss_*`（vmlinux）、`qca_cld3_qca6390.ko`；核对 PCIe 供电、`wlan-enable`/
  `bt-enable` GPIO 有效电平、时钟、复位、固件路径与 `WCNSS_qcom_cfg.ini` / BDF 选择。
- 本机 DTBO 与 Shio DTS 已给出 QCA6390 PMU 的 regulator/GPIO 关系；主线上使用
  `qcom,qca6390-pmu`（`pwrseq-qcom-wcn`）+ `ath11k_pci`，蓝牙为 `uart6` +
  `hci_qca`。不要因为原厂用 `cnss2` + 闭源 `qca_cld3` 就把这些闭源驱动搬进主线。
- 蓝牙运行时地址来自 `persist`，Shio 的 `tb9707f-ids` 通过 `btmgmt public-addr`
  写入；WiFi 地址通过 systemd `.link` 固定。

### 音频（扬声器 + 麦克风）

- 静态：`audio_machine_kona.ko`（DAI links、GPIO/regulator、codec 选择）、
  `audio_cirrus_cs35l45.ko`（DSP preload/boot、保护与校准）、`audio_wcd938x.ko` +
  `audio_bolero_cdc.ko`（耳机/双麦 SoundWire 路径）、`audio_adsp_loader.ko`（ADSP 固件）。
- 本机原厂 DTBO 与 Nioctris `docs/audio.md` 记录了 CS35L45 共享 reset GPIO131、
  I2C4 `0x30/0x31`、PRIMARY_MI2S、DSP firmware 与校准来源。主线 CS35L45 驱动与
  原厂驱动不同，不能假设原厂 mixer 写入顺序在主线自动成立。
- 主线用户态使用 Shio 的 UCM + `tb9707f-jack`（扬声器/耳机互斥路由、CS35L45
  Protection 固件与 DSP_TX1 路径）；此方案仍需在本机实机验证，尤其是麦克风输入。

### USB-C DP Alt Mode / USB3

- 静态：vmlinux 中 `dp_ctrl_*`、`dp_display_*`、`dwc3_qcom_*`、`msm_ssphy_qmp_*`、
  `redriver_i2c_*`；对照本机 DTBO 的 combo PHY、NB7VPQ904M 均衡/增益、Type-C
  端口角色与 PM8150B PD 配置。
- 主线方案来自 Shio 补丁 0020–0026、0046–0048：NB7VPQ904M typec-mux/均衡/挂起、
  PM8150B TCPM `set_cc`/PR_SWAP/Hard Reset、connector `altmodes` 直接子节点、
  `mdss_dp` 2-lane HBR2。必须确认 `altmodes` 与 `mdss_dp` 同时启用，不能只开一半。

## 4. 原厂 root Android 到底能不能“看内存”

对 `.418` boot 内嵌 IKCONFIG 的只读核对（`.361` 与 `.418` 该 gzip 配置 SHA-256
相同）显示原厂内核：

```text
# CONFIG_PROC_KCORE is not set
# CONFIG_DEVMEM is not set
# CONFIG_DEBUG_FS is not set
# CONFIG_KPROBES is not set
# CONFIG_FUNCTION_TRACER is not set
CONFIG_MODULE_SIG=y
CONFIG_MODULE_SIG_FORCE=y
```

因此即使拿到 root：

- **不能**通过 `/proc/kcore`、`/dev/mem`、`/dev/kmem` 通用读取物理内存/DMA；
- **不能**挂 debugfs 看 regmap/ASoC/clk/regulator 转储；
- **不能**用 kprobe、函数级 ftrace 或未签名内核模块读取任意内核内存；
- secure world、ADSP/CDSP 内部内存与多数 DMA 缓冲区没有通用用户态入口。

root 仍然有用的部分是：`dmesg`（固件请求、probe 顺序、错误）、`sysfs`/`/proc`
（子系统、设备、固件状态）、ALSA mixer、`/vendor` 固件文件、`/proc/kallsyms`
（若地址未被 kptr_restrict 隐藏）。这些是**运行时行为**，不是通用内存转储。

如果仅为了看寄存器写序列/DMA 内容，root 不是合适工具；应继续静态反编译 `.ko`，
必要时在自建 mainline 内核上做受控插桩，而不是在原厂内核上找不存在的接口。

## 5. 当前 Android 状态与可逆路线（只作预案）

- `/dev/sda18`（userdata）现在是 Ubuntu 26.04.1 ext4 根，Android 无法直接使用。
- slot b 的原厂分区未动，但 `docs/safety.md` 明确禁止写 slot b；若要 root Android，
  最低风险路线是**先完整备份并验证 Ubuntu 根**，再走 slot a：
  恢复 `.418` 原厂 `dtbo_a`（`artifacts/boot/dtbo_a-backup-before-abl.img`）+
  Magisk 修补的 `.418` `boot.img` 写入 `boot_a`，格式化 userdata 供 Android 使用；
  实验后从备份恢复 Ubuntu 根、原 mainline `boot_a` 与 ABL 占位 `dtbo_a`。
- 该路线需要真实用户数据备份（当前 `artifacts/rootfs/y700-ubuntu.img.gz` 只是初始
  4 GiB 安装镜像，不是当前 6 GiB 根）。不要在没有验证备份前启动 Android。
- 现在先不执行；只有在静态分析 + 主线实机验证仍留下必须依赖原厂运行时状态的问题时
  才考虑。

## 6. 下一步

1. 对 `stock-418-4.19.elf` 建立 IDA 数据库（或复用当前 IDA 服务打开第二个数据库）。
2. 先打开 vendor `.ko`（尤其 `audio_cirrus_cs35l45.ko`、`audio_machine_kona.ko`、
   `qca_cld3_qca6390.ko`），把原厂关键函数与主线补丁逐项对照；保存结论到本文/status。
3. 主线实机验证分阶段进行：先 WiFi + DP/USB3，再音频 + 蓝牙；每一步都记录
   `uname`、dmesg、sysfs、实际外设测试与回滚镜像 SHA-256。
