# SM8250 社区修复 — 审核评估矩阵（目标①；2026-12-26）

> 输入：[docs/sm8250-community-fixes.md](sm8250-community-fixes.md) 的候选。
> 口径：**审 = 是否值得吸收、是否合规可 upstream，不盲吸**。状态来自 2026-12-26 元宝/web；标“一手已看”的
> 是本轮我实际打开邮件/commit 的。**能采用的实测验证后再纳入正式版**；未实测不算吸收。
> 当前 build 候选 #134 (nvtclean1) 尚未刷机（设备休眠不可达）。下文“树”指 #134 的 WSL 源码树。

## 1. 显示 / DPU / DSI

| 候选 | 来源核验 | 状态 | 树 / 适用性 | 处置建议 |
|---|---|---|---|---|
| **drm/msm/dpu: fix CTL/LM swap on color management changes** v4/v5 | 已读 v5 3/4 原文（lore）；SM8250+GNOME (Xiaomi Pad6) 复现 | in review 12-19/24，未合 | 树里**没有**（有带 bug 的 `color_mgmt_changed` 分支、无 dspp 修复）；适用 SM8250。但需 color_mgmt 变化/外接/lid，伴 SMMU fault/timeout → **不是我们无日志条纹的候选** | **不吸收（先等 upstream/更多证据）**；跟踪 |
| **drm/msm: fix SMMU fault dumps** v4/v5 | 仅元宝，未读一手 | in review | 未确认在树 | 不吸收，低优先跟踪 |
| **drm/msm/dsi: fix AHB clock staying enabled across suspend** | 已读邮件：Arpit Saini 2026-10，2 文件 **+127/−9** (`dsi_phy.c/.h`)；2026-12-12 已入 **msm-next 5d803e181196** | msm-next（未回 7.3.10） | 树里 hash **不在**（not ancestor）；SM8250 pocknix PR#181 实测 s2idle 功耗改善 | **可吸收候选（高优先但单独）**：标准修复、不碰 B 像素；需要回移植+实测功耗/回归。**本轮未吸收**（设备不可达无法验证） |
| **drm/msm/dpu C-PHY master-only timing engine** v2–v4 | 已读 v4 一手；作者同机 TB-9707F | v4 in review | **已在树 `4e895c4f60`**（#7.3.10 基线）；C-PHY 行为与 v4 相同 | **不吸收/已覆盖**（B 仍发生 → 非缺失修复） |
| **LANE_CFG1 0x84 3-lane C-PHY** | 读问题帖 | 无 patch | 我们树已 `phy->cphy_mode ? 0x04 : 0x84` | **已解决**，不采用 |
| **power up digital top before 7nm PLL** | 仅标题 | in review | 未确认 | 低优先跟踪 |
| DSI AHB iface clock Lorenzo 版 | 已撤回（作者被 5d803… 替代） | withdrawn | 不采用 | 否 |

## 2. Audio / ASoC

| 候选 | 来源核验 | 状态 | 树/适用 | 处置 |
|---|---|---|---|---|
| **q6asm: drop DSP responses for closed data streams** CVE-2026-43204 | 元宝给 mainline hash `8a066a81…`；未读 CVE 页面 | 已 mainline+stable | **hash 不在本地 repo**（non-ancestor）；适用 q6asm 通用 SM8250 | **优先审核吸收候选**：先读 CVE patch、对照源码、确认影响 → 回移植+测试 |
| **wcd-common: skip IRQ status read without regmap** | 仅元宝 | in review 12-12 | 树未确认；仅 wcd938x 路径适用 | 低优先审核 |
| q6asm don't advance dsp_buf on failed write/read | 仅元宝 | in review | 未确认 | 低 |
| qcom sm8250: shut down MI2S/TDM AFE port clocks | 仅搜索标题 | in review | 未确认 | 低（时钟/省电） |
| ASoC qcom fixes/improvements series | 仅搜索 | in review | 未确认 | 跟踪 |

## 3. WiFi ath11k / Bluetooth hci_qca

| 候选 | 来源核验 | 状态 | 树/适用 | 处置 |
|---|---|---|---|---|
| **ath11k: cancel SSR work items during PCI shutdown** CVE-2026-74407 | 元宝给 mainline `8c79aac…`、stable `f82d425…`；未复核 | mainline 7.2-rc1+stable | 两 hash 都**不在本地 repo**；QCA6390 PCI/MHI 适用 | **优先审核吸收候选**：安全/稳定性 CVE；读 patch + 源码确认 |
| **ath11k: fix unbalanced IRQ enable/disable during suspend/resume** | 仅元宝 | ath-current（queued） | 未确认 | 审核候选：与 WiFi resume 相关 |
| ath11k clamp survey noise floor QCA6390 | 仅元宝 | in review | 未确认 | 低 |
| **hci_qca: Fix missing wakeup during SSR memdump handling** | 元宝给 commit `c347ca17…`（无 URL 核） | 称 merged | 未确认 | 审核候选（BT recovery） |
| hci_qca Reprobe QCA6390 after hibernation | 已读邮件摘要（作者明说 s2idle unaffected） | in review | 不适用 s2idle | **不吸收**（不同场景） |

## 4. 电源 / OPP / USB-C / DT / camera / fastrpc

| 候选 | 来源核验 | 状态 | 树/适用 | 处置 |
|---|---|---|---|---|
| **sm8250: Add missing CPU7 3.09GHz OPP / Fix CPU7 opp table** | 仅搜索/元宝 | upstream+stable（旧，可能已在 7.3.10） | `git log subject` 0 命中，**需查 DTS 实际** | 审核（低；确认是否已含） |
| pm8150b: move vdd-vbus-supply to connector nodes | 仅元宝 | in review | 需改 Y700 DTS | 低（仅参考） |
| sm8250-lg-timelm USB Type-C DTS | 仅元宝 | in review | 他板参考 | 不吸收（仅参考） |
| camss SM8250 CSID→VFE crossbar / camera NoC AXI | 仅搜索 | in review | 我们用自研 camera 驱动；未启用上游 CAMSS | 低（不直接适用） |
| Xiaomi Mi Pad 5 Pro 5G DTS | 仅元宝 | in review | 同代 870+NT36523 参考 | 只参考 |
| fastrpc remote heap no-map | 元宝，未取得 URL | 在审/ChromeOS FROMLIST | 未知 | 低压线索（我们已有 fastrpc 系列） |
| SM8250 power domain handling v7 / swapped USB QMP vdda | 仅搜索 | 未核 | 未知 | 后续补查 |

## 5. 本轮审核结论（吸收优先级）

1. **可以/值得吸收（先审核源码再测试）**：
   - `drm/msm/dsi AHB clock` msm-next `5d803e181196`（标准、SM8250 实测省电；**非 B 根因**）。
   - `q6asm CVE-2026-43204`、`ath11k SSR CVE-2026-74407`（通用稳定性/安全；hash 不在树）。
   - `ath11k unbalanced IRQ`、`hci_qca wakeup SSR`（需先一手核）。
2. **暂不吸收/已覆盖**：CTL/LM color_mgmt（低契合）、C-PHY master-only（已在树）、LANE_CFG1（已解决）、QCA6390 hibernation（不适用 s2idle）、SMMU fault dumps（证据弱）。
3. **与 A/B 休眠问题的关系**：上面这些社区 patch **没有一个能解释/修复 B 无日志色带**；A 也没有（NVT 无上游支持）。
4. **待办**：设备醒后 → 先刷 #134 验证（重要：删除 0076/0077 后 build 还没上机）；然后按上述优先序逐个“读 patch → 回移植 → build → 实测”。

## 6. 审核时用到的一手/主要链接

- CTL/LM v5 3/4：https://lore.kernel.org/dri-devel/20261224-dpu-no-resource-swap-v3-v5-3-986dfb46f037@softbase.tech/
- AHB clock 原 patch 讨论：https://lists.freedesktop.org/archives/dri-devel/2026-October/604842.html
  （5d803e181196 已入 msm-next，https://gitlab.freedesktop.org/lumag/msm/-/commit/5d803e181196）
- C-PHY v4：https://lkml.iu.edu/2612.1/00165.html（树内 commit 4e895c4f60）
- 社区清单正文：docs/sm8250-community-fixes.md

## 7. 2026-12-26 19:20 第31轮审核：4 个高优先候选已是树内等价修复

判断依据用**源码状态**（并非只看 commit hash!）：
- **q6asm CVE-2026-43204**：我们 `sound/soc/qcom/qdsp6/q6asm.c` 中 `ASM_DATA_CMD_WRITE_V2` 不在 normal response 组，
  而在 `ASM_DATA_CMD_EOS`/`READ_V2` 组下统一 `goto done`（约658–661行）→ 正是 patch 后状态。**已修，无需回移植**。
- **ath11k SSR CVE-2026-74407**：`ath11k_pci_shutdown()` 已 set `ATH11K_FLAG_UNREGISTERING`，`cancel_work_sync(&ab->reset_work)`、
  `cancel_work_sync(&ab->dump_work)` 后再 power_down；`mhi.c` RDDM 回调在锁内 `test_bit(ATH11K_FLAG_UNREGISTERING)` 才 queue_work。
  → **已修**。
- **ath11k unbalanced IRQ during suspend/resume**：`ath11k_core_suspend_late()` 已无 `ath11k_hif_irq_disable/ce_irq_disable`；
  `ath11k_core_reconfigure_on_crash()` 无条件 disable（无 `if (!ab->is_reset)` 的旧代码）→ **已修**。
  （`ath11k_core_suspend_wow()` 里的 disable 是 patch 未动的其它函数。）
- **hci_qca SSR memdump wakeup**：`hci_qca.c` 多处 `QCA_MEMDUMP_COLLECTION` 清除已是
  `clear_and_wake_up_bit(...)`（1097/1118/1197）而非 `clear_bit` → **已修**。

结论：这些“hash 不在本地 repo/未观 ancestor” 的候选其实已由 7.3.10 基线中的等价改动作过；
**hash object 缺失 ≠ 未修**。本轮没有为此新增任何 patch。唯一真正需要并已吸收的是上一节 #135/0088 AHB clock。

## 8. 2026-12-26 19:22 第32轮：低优先候选结论 / 本轮审核收尾

- **wcd-common: skip IRQ status read without a regmap**：作者 Yan Junzhe 已明确 **撤回**（无法复现/测试；
  patch 还跳过了 RX 状态重查 loop），Xin Liu 愿意接手 v2 → **不吸收，跟踪**。
- **ASoC: qcom: sm8250: shut down MI2S/TDM AFE port clocks**：属于 Val Packett 6 补丁系列
  （+285/−20，包含新增 Senary MI2S RX、TDM RX support、q6routing 等），为其他 SM8250 设备的功能/拓扑；
  Y700 不依赖，单取 clock shutdown 又依赖前后补丁 → **不吸收**。
- 其它更弱候选（CPU7 OPP/camss/USB-C/其它 DTS）影响低或需另行核对，暂不占当前工作。

**当前审核小结**：真正缺失且确认可吸收的只有 **AHB clock（已回移植 0088 → #135）**；
q6asm CVE / ath11k SSR / ath11k IRQ / hci_qca wakeup 已在树等价修复；
CTL/LM color_mgmt 低契合不吸收；wcd-common 已撤回；其余不适用/低。
接下来回到唯一待办 ②：A/B 休眠问题根因。
