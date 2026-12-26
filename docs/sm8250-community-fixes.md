# 骁龙870 / SM8250 Linux 社区有价值的修复清单（2026-12-26 调研）

> 目的：给 Y700（TB-9707F，SM8250）后续排查/上游反馈当备选。
> **证据口径**：以下来自 2026-12-26 元宝 expert 调研 + 我们自己的 web 搜索；多数**未逐条打开
> 一手页面核验**，状态以“元宝报告”为准，用前必须复核 URL/主线状态/是否已在 7.3.10 树。
> “我们树里”列：先用 `git log --format=%s` subject 检索 + 少量源码核对（均截至 2026-12-26 的 #133/r17 树）。
> 注意：“git subject 0 命中”不等于没包含（可能以不同标题/已被等价修复）。

## 1. 最高优先（显示 / s2idle）

| 候选 | 状态/日期 | 对 SM8250 (Y700) 的价值 | 我们 7.3.10 树 |
|---|---|---|---|
| **drm/msm: fix CTL/LM swap on color management changes** — Beat Liechti (v4 12-19, v5 12-24) | in review，未见合入 | SM8250 小米 Pad6 的 GNOME 实测（关屏/双屏 SMMU fault）；修 `color_mgmt_changed` 时 DPU 重新分配 CTL/LM 的问题。**需 color_mgmt/lid/外接屏变化，且有 SMMU/timeout 日志**，不是我们无日志色带，但适用 SM8250、值得跟踪 | **不在**（源码仍有 color_mgmt_changed 分支、无 dspp 修复） |
| **drm/msm: fix SMMU fault dumps** — Dmitry Baryshkov (v4/v5, 10 月) | in review（v5 仍在讨论） | 同一 DPU 资源重分配路径的 SMMU fault 修复；Tested-by 是 Lenovo Legion Tab Y700 Gen5/SM8850，不是 SM8250，仅参考 | 未确认（subject 检索0） |
| **drm/msm/dsi: fix AHB clock staying enabled across suspend** — Arpit Saini | 12-12 已 Applied to msm-next，commit **5d803e181196**，非 mainline/stable（未回 7.3.10） | SM8250 `disp_cc_mdss_ahb_clk` s2idle 期间 prepare_count 泄漏 → 钉住 bi_tcxo（**功耗/XO vote**，不是画面颜色）；SM8250 pocknix PR#181 实测 s2idle 正常。值得单独做省电回迁 | **不在** |
| **drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI** — Jiekai He (v2–v4) | v4 最新（12-08）in review；无合入 | 同机 **TB-9707F + NT36523 C-PHY bonded dual-DSI**；症状为半屏模糊/旧帧，作者自述 intermittent corruption 未复现 | **已在 7.3.10：`4e895c4f60`**（早期版本，master-only）。v4 只收窄到 C-PHY，对 C-PHY 行为相同 → **不是缺失修复** |
| **drm/msm/dsi LANE_CFG1 hardcoded 0x84 on 3-lane C-PHY (7nm PHY, SM8250)** — Jiekai He | 11-19 问题报告，uncertain，无 patch | 3-lane C-PHY 主线上硬编码 0x84 黑屏、bootloader 0x04 | **我们树已按 cphy 写 `phy->cphy_mode ? 0x04 : 0x84`**（自己/已有 C-PHY 补丁）→ 已解决 |
| drm/msm/dsi/phy: power up the digital top before starting the 7nm PLL | in review（Fairphone，日期待核） | 7nm PHY PLL 上电时序，通用 DSI 修复，可跟踪 | 未确认 |

## 2. Audio / ASoC

- **ASoC: qcom: q6asm: drop DSP responses for closed data streams** — CVE-2026-43204，2026-05-06 **已合入 mainline+stable**（元宝给 mainline hash `8a066a81…`，未复核）。共用 q6asm 播放/录音路径，SM8250 适用。我们树 subject 0 命中，需查 hash。
- **ASoC: qcom: sm8250: shut down MI2S/TDM AFE port clocks** — 2026-04 的 `ASoC: qcom: fixes and improvements` 系列之一（in review/需核）。SM8250 AFE 时钟相关的省电/挂起正确性。
- **ASoC: codecs: wcd-common: skip IRQ status read without a regmap** — 2026-12-12，in review；影响 WCD937x/WCD938x/WCD939x/PM4125，Y700 若用同 codec 有价值。
- **ASoC: qcom: q6asm don't advance dsp_buf on failed write/read** — 2026-11-28，in review；错误恢复路径。
- 其它 `ASoC: qcom: fixes and improvements` 系列（val@packett.cool, 2026-04/05）可在 lore 搜。

## 3. WiFi (ath11k) / Bluetooth (hci_qca)

- **ath11k: cancel SSR work items during PCI shutdown** — 已合入 mainline 7.2-rc1 + stable，**CVE-2026-74407**（`8c79aac429b5…` / stable `f82d42577ee4…`；元宝未复核）。针对 PCI/MHI 的 QCA6390/WCN6855 recovery；Y700 QCA6390 走 PCIe/MHI，**若树里没有，价值高**。
- **ath11k: fix unbalanced IRQ enable/disable during suspend/resume** — 2026-09-28，queued ath-current；修 resume 后二次 disable 导致 HTC response 收不到、crash recovery 失败——**WiFi resume 候选**，未确认 hash。
- **ath11k: clamp survey noise floor on QCA6390** — 2026-11-24，in review；只影响 survey/ACS，价值低。
- **Bluetooth: hci_qca: Fix missing wakeup during SSR memdump handling** — commit `c347ca17d62a…`（元宝称 merged，URL 未取得）；QCA6390 实测，修 coredump/hw_error 恢复卡住。
- **Bluetooth: hci_qca: Reprobe QCA6390 after hibernation** — 2026-10-17，in review；**作者明确 s2idle unaffected**，不适用于 Y700，仅识别同症边界。
- **ath11k-firmware QCA6390 hw2.0 BDF for Xiaomi Pad 5 Pro 5G** — firmware，Y700 不能直接套。

## 4. Power / OPP / USB-C / DT / camera / fastrpc

- **arm64: dts: qcom: sm8250: Add missing CPU7 3.09GHz OPP**（Xilin Wu, 2025-03；另一条 “Fix CPU7 opp table” 1.7088→1.7472GHz）— upstream+stable，可查树；SM8250 专属，可能已在 7.3.10（subject 0 命中需源码确认）。
- **arm64: dts: qcom: pm8150b: move vdd-vbus-supply to connector nodes** — Dmitry, 2026-05 in review；Type-C/VBUS 语义修正，需改 Y700 DTS。
- **arm64: dts: qcom: sm8250-lg-timelm: enable USB Type-C** — in review（v5 11-18）；PM8150B Type-C sink + PDO_VAR 9V/3A 的 DTS 参考，不能套。
- **media: qcom: camss: Fix CSID-to-VFE all-to-all link crossbar on sm8250** — 2026-09 in review；上游 CAMSS 的 media graph/RAW 修复（Y700 目前相机是自研驱动/未用 upstream CAMSS）。
- **media: qcom: camss sm8250: set camera NoC AXI rate from the VFE** — 2026-10 v4 in review；同上，仅上游 CAMSS 路线参考。
- **arm64: dts: qcom: add Xiaomi Mi Pad 5 Pro 5G** — 2026-12-07 in review；同代 870 平板 + NT36523 兼容参考（fallback elish），不可套 Y700 面板时序。
- **fastrpc remote heap no-map**（SM8250）— 在审/ChromeOS FROMLIST，未取得一手URL；Q706F 压力后 PS_HOLD reset 复现——可能与我们 fastrpc 系列相关。
- **arm64: dts: qcom: fix power domain handling on SM8250** v7、**Fix swapped USB QMP PHY vdda-phy/vdda-pll supplies** — 未核，可补查。

## 5. 已排除（不要当 B 型修复）

- **C-PHY master-only (Jiekai He)**：已在 7.3.10（4e895c4f60）；我们条纹发生时已在树。
- **LANE_CFG1 0x84**：我们已用自己的 C-PHY 条件写解决。
- **DSI AHB clock**：功耗/XO，不是像素数据通路；无 corruption 证据。
- **QCA6390 hibernation reprobe**：作者明说 s2idle unaffected。
- **CTL/LM color_mgmt**：SM8250 适用，但条件（color_mgmt 变化/外接/lid、SMMU timeout）不符合我们无日志横向色带。
- **FEX #5561**：SM8250 wake glitch，但只在 Steam/FEX，不是横向色带（低证据）。

## 6. 最值得跟踪的几条（按优先级）

1. **B 型**：CTL/LM color_mgmt v4/v5 仍只是唯一适用 SM8250 的在审候选（低契合）；或等条纹再现抓现场。
2. **A 型**：nvt-ts v5/no-flash + panel follower 标准做法可参考；无上游 NT36523 触摸支持。
3. **省电**：DSI AHB clock msm-next 5d803e181196（SM8250 pocknix 已实测 s2idle 更好）——虽然不解释 B，可作为独立改进。
4. **WiFi**：ath11k SSR cancel (CVE) / unbalanced IRQ；**BT** hci_qca wakeup SSR。
5. **音频**：q6asm CVE / MI2S/TDM AFE clocks / wcd-common。
6. 其余为板级参考。

## 7. 来源（元宝给的主要 URL；未逐条核实）

- CTL/LM v4: https://lkml.iu.edu/2612.2/10341.html
- SMMU fault dumps v4: https://lore.kernel.org/linux-arm-msm/20261003-fd-kms-fix-smmu-v4-0-2a44d4d8ac77@oss.qualcomm.com/
- AHB clock 5d803e181196: https://gitlab.freedesktop.org/lumag/msm/-/commit/5d803e181196
- C-PHY master-only: https://lkml.iu.edu/2612.1/00072.html
- LANE_CFG1: https://lkml.iu.edu/2611.2/12498.html
- q6asm CVE-2026-43204: https://lore.kernel.org/linux-cve-announce/2026050647-CVE-2026-43204-f1b7@gregkh
- wcd-common IRQ: https://lists.openwall.net/linux-kernel/2026/12/12/283
- ath11k SSR: https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/commit/?id=f82d42577ee4a191b0ad0f0a3b49fc1935dff845
- ath11k IRQ: https://lists.infradead.org/pipermail/ath11k/2026-September/009198.html
- ath11k noise: https://lore-kernel.gnuweeb.org/linux-wireless/20261124142438.106847-1-joerg@schenkerlabs.com
- hci_qca hibernation: https://lore.kernel.org/linux-arm-msm/20261017174310.22484-1-nbryskin@gmail.com
- CPU7 OPP: https://lore.kernel.org/linux-devicetree/177488647787.633011.1811372743907758191.b4-ty@kernel.org/t.atom
- camss crossbar: https://lkml.iu.edu/hypermail/linux/kernel/2609.1/09605.html
- Mi Pad 5 Pro DTS: https://lkml.iu.edu/2612.0/18667.html
- gsm (SM8250) 相关搜索: https://lore.kernel.org/linux-arm-msm/
