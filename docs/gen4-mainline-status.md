# Lenovo Legion Y700 Gen4（TB322FC / elden）主线支持情况

调研时间：2026-12-30（Asia/Shanghai）。

## 结论

- **Gen4 的板级 DTS 已经进入主线**：`arch/arm64/boot/dts/qcom/sm8750-lenovo-elden.dts`，
  commit `ca0eb21c2777`（Qianhui Xu，2026-11-17）。
- 但当前主线只合入了**最小 DTS 骨架 + 相机 PMIC WL2868C 描述**，并不是可用系统：
  - 只启用了 `gpi_dma2`、`qupv3_2`、`i2c10`（WL2868C 相机 PMIC）和 TLMM 保留 GPIO。
  - 没有启用 SPMI PMIC、UFS/存储、UART/控制台、USB、显示、触摸、音频、WiFi/BT、
    充电/电池、传感器或相机 sensor 节点。
  - 初始提交说明明确写了：SPMI PMIC、console 和 storage 尚未在硬件上验证，留给
    后续单独的 board series。
- 因此：**主线对 Gen4 的支持处于非常早期的 bring-up 阶段，不能日常使用。**
  SoC 级驱动（SM8750）比板级支持完整得多，主要缺口在 board DTS 和若干外设驱动。

## 主线已具备的部分

- SM8750 SoC 基础：CPU、GCC/RPMh、TLMM、QUPv3、UFS/USB/PCIe、显示控制器、
  ADSP/CDSP 等 SoC 节点和驱动在 `sm8750.dtsi`/`sm8750-pmics.dtsi` 及 QRD/MTP
  板中已有支持。
- 显示：
  - `panel-novatek-nt36536.c` 面板驱动已合入，支持 CSOT PP8807HB1-1 的
    90/120/144/165/60/30 Hz 模式；
  - `drm/msm/dsi/phy: program PLL_SYSTEM_MUXES on the first PHY enable`
    （`ad98aa1f1119`，2026-11-26）已合入，修复 bonded dual-DSI 首次点亮；
  - 但 Gen4 board DTS 还没有启用 mdss/dsi/panel 节点。
- 相机 PMIC：`willsemi,wl2868c` binding 和 `wl2868c-regulator.c` 已合入
  （`602f57223457`，2026-11-17），Gen4 DTS 已描述该 PMIC 的 6 路 LDO。
- 音频：`aw88461.c` codec 驱动和 `qcom,sm8750-sndcard` compatible 已在主线存在，
  但 Gen4 board DTS 没有 audio 节点，也没有 AudioReach topology/UCM。
- 触控：主线只有通用的 I2C `novatek-nvt-ts.c`；Gen4 实际使用 SPI 的
  `novatek,nt36536-ts`，当前主线没有该驱动/绑定。
- 无线：Gen4 使用 WCN7861（Peach，PCI ID `17cb:110e`）。当前 linux-next 的
  `ath12k` 只有 WCN7850 相关支持，未找到 WCN7861/Peach 的 PCI ID 或固件支持；
  board DTS 也没有 PCIe/WiFi 节点。
- 触觉：`aw86927` 驱动存在，但 AW86937 支持仍是待评审系列（v3，2026-11-24），
  Gen4 board DTS 也未启用。
- 充电/电池：`sm8750-pmics.dtsi` 存在，但 Gen4 board DTS 未 include 它；
  充电/电量上报没有上游 board 支持。

## 正在评审/尚未合入的 Gen4 相关补丁（Qianhui Xu）

- `drm/panel: novatek-nt36536: add 40/24 Hz modes, fix lifecycle`（v3，2026-12-02）：
  尚未进入 `next-20261229`；主线当前面板模式没有 40/24 Hz。
- `drm/msm/mdss: reset all block resets described in DT`（v6，2026-12-02）：
  尚未进入 `next-20261229`；主线 `sm8750.dtsi` 目前只有一个 MDSS block reset。
- `clk: qcom: dispcc-sm8750: reset the MDSS blocks at probe when the bootloader
  left them running`（RFC，2026-10-22）：尚未合入。
- `Input: aw86927 - add AW86937 support ...`（v3，2026-11-24）：尚未合入。
- 另有两类显示问题报告：SM8750 bonded dual-DSI + NT36536 的 dark panel 报告，
  以及 cambistmclkcc + camcc 导致 display blank 时 SoC hard-reset 的 regression；
  说明显示路径还在调试。

## 社区/下游参考（非主线）

- `Xran66/y700-gen4-build` 和 `ArmadaOS-Freedom/armadaos-freedom` 的 TB322FC
  页面显示，Gen4 在 7.2.x 下游内核上已有较多外设可用（UFS、显示、触摸、GPU、
  WiFi/ath12k、扬声器、触觉、传感器、部分相机），但依赖大量 out-of-tree
  DTS/驱动补丁；这不能视为主线支持。
- 主线若要支持 Gen4，仍需补：SPMI PMIC/充电、UFS/USB/控制台、显示板级节点、
  NT36536 SPI 触摸驱动、WCN7861/ath12k 支持、音频 topology/UCM、传感器/相机
  等，工作量明显大于当前已合入的初始 DTS。
