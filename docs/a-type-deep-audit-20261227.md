# A 型 s2idle 休眠 BUG：2026-12-27 深读与调研方向

> 状态：**根因仍未证明，未修复**。按用户 2026-12-27 要求，本轮不再做刷机/硬件试验；只做已有现场证据复核、原厂/主线源码与固件逐行审计、交叉模块审计和网上调研。
> 本文是调研提纲和假设台账，不是完成报告。最终结论以 `docs/status.md` 末尾和后续更新为准。

## 1. 已有的硬证据（不再重复抓取）

- 当前正式基线：`y700-7.3.10-s2idle-baseline`（#164 / `s2idleb1`，tag `ac16bd316`），B 型条纹已由 0090/h2 修复并经用户 150 轮确认；A 型仍偶发。
- A 型主签名：s2idle resume 后 `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)` 等不到 0xA3，卡在 **0xA1（REK baseline）**，event code **0x66 或 0x62**，等 20 s 不变。另有少数“检查通过后约 1–2 s WDT all-0xFD/0xFE”变体。
- 固件/硬件状态：只读 MMIO **0x3F061 bit2 从 1 掉到 0**；#179 的时间线显示 bit2 掉 0 可比 9F6 置位早约 38 ms。成功周期全程 0x3F061 bit2=1，3F042=00。
- 两种已观察子型：
  - **9F6-positive**：`sub_9F6` 向量进入 → `DE60(1)` → `8632(r0=2)` → `E3AE(r0=2)`；全量 `3F042=C0`，但 `3F040/3F041/3F0DA` 仍 00，`2FEF6` 全程 00、`2FEF0=12` → CPU 卡在 ISR 内等 `[0x2FEF6]==0xEC`；mask 尚未被清。代表：#169/#170/#171/#173/#174b。
  - **9F6-negative**：gp1324=0、DE60 计数=0、**3F042=00**、3F040=00；AC6/8FC 计数在 3F061 bit2 掉 0 同刻停止。无 8632/E3AE、无 mask clear；更像 TDDI/中断源停止。代表：#167/#168/#172/#174a。
- 已否决/降级的候选：加长等待/超时重下；只等 REK 就提前开 IRQ（#75 触发 WDT）；在 panel init 末尾重写 touch-sync 页（#175 32 轮 2 WDT）；NORMAL_RUN 轮询改 50 ms（#178 cycle9 WDT）；缺 HOST_CMD set_charger（固件 class5 只改 0x2C2F0 bit2，未看到与 REK 关联）；90FA→9050→113D0 的 mask-clear 路径（实测 2C4BE=0）；固定超时/定时器解释。
- 不能把 `0x3F061` 的位义、`3F061` 掉 0 的硬件触发、或“为什么有的现场 9F6 跑/不跑”写成已证事实。

## 2. 本轮新发现的 vendor/主线结构差异（均已静态核对，未做新试验）

### 2.1 PM8150L LAB/IBB 驱动不匹配（最高优先级的新线索）

- 本机 board-id `0x2010008` 对应 `work/vendor-dtbo-entries/01.dts`。其中 `qcom,pm8150l@5/qcom,amoled`：
  - `compatible = "qcom,qpnp-amoled-regulator"`、`status = "ok"`；
  - `ab@de00` / `ibb@dc00` 都带 `qcom,swire-control`，**没有** `qcom,aod-pd-control`；
  - display primary 的 `lab-supply`/`ibb-supply` 指向这两个 phandle。
- 原厂 `qpnp-amoled-regulator.c`（`work/stock-4.19.elf` IDA 反编译，和公开 downstream 同族源码一致）：
  - `qpnp_ab_regulator_enable/disable`、`qpnp_ibb_regulator_enable/disable` **只改软件 `enabled` 标志，不写硬件寄存器**；
  - `qpnp_ab_ibb_regulator_set_mode()` 只在 `qcom,aod-pd-control` 存在时写 `IBB_PD_CTL(0xdc47)`/`AB_LDO_PD_CTL(0xde78)`；本机没有该属性；
  - `qcom,swire-control` 只让 set/get_voltage 返回 0，硬件偏置由 SWIRE/PMIC 控制。
- 主线 DTS 却把 `pm8150l/labibb` 绑定为 `qcom,pmi8998-lab-ibb`，用 `drivers/regulator/qcom-labibb-regulator.c`：`enable/disable` 直接写 `0xdc46`/`0xde46` 的 enable bit，`is_enabled` 读该 bit。r3 的 `ibb: Enabled check timed out` / `-110` 与“`/sys/class/regulator/*/state` 显示 disabled 但屏正常”都与这一语义不匹配一致。
- r5/0064 只是不再 disable，仍保留 boot 时对 0xdc46/0xde46 的初始写；尚未证明这些写与 A 型直接相关，但这是**原厂/主线一个明确、未解决的结构性差异**，而且可能是 r3 IBB timeout 的根因，而不是“必须永远保留电源轨”。

### 2.2 原厂 KTZ8866 LCD bias 上下电，主线只做背光

- 原厂 `dsi_panel_power_on()` 会 `turn_on_ktz8866_hw_en(1)` + `lcd_set_bias(1)`；`dsi_panel_post_unprepare()` 会 `lcd_set_bias(0)` + `turn_on_ktz8866_hw_en(0)`。
- 原厂 `lcd_set_bias()` 通过 KTZ8866 I2C 写：
  - enable：`0x0c=0x28, 0x0d=0x1e, 0x0e=0x1e, 0x09=0x9c`，延时后 `0x09=0x9e`；
  - disable：`0x09=0x9c`，延时后 `0x09=0x98`，再等待。
- 主线 KTZ8866 驱动只控制背光；没有 `kinetic,enable-lcd-bias`（该属性写固定 0x9f，已知是错的），也不在 panel prepare/unprepare 做 vendor 的 LCD bias 上下电。主线目前依赖 bootloader 保留的 KTZ8866 bias。
- 是否与 TDDI touch AFE 复位有关未知；不能把 KTZ8866 仅凭“背光”名字就排除出 TDDI 电源链。

### 2.3 原厂 off-command 时序比主线长

- 原厂 `qcom,mdss-dsi-off-command`：`0x28 wait 10 ms` → `0x10 wait 120 ms`。
- 主线 `nt36523_disable()`：`0x28`、`0x10` 后只 `msleep(70)`；既没有 0x28 后的 10 ms，也没有 0x10 后的 120 ms。
- 这是纯时序差异；尚未试验，不能拿 #175 在 resume 末尾加 sleep 失败当作它已被排除。

### 2.4 原厂有 DFPS 的 fps60/fps120 命令，主线只固定 120 Hz

- 原厂 `fps120-command`：page 0x2a/0x23=0x0d、page 0x26/0x01=0x30；`fps60-command`：0x23=0x0c、0x26/0x01=0x30。
- 原厂 `sde_encoder_kickoff()` 在 `fps=120 && old_refresh_rate != 120` 时发 fps120；`dsi_bridge_enable()` 在 60 Hz 时发 fps60。主线只固定 120 Hz，`y700_init_sequence` 只把 `0x26/0x01` 写成 init 的 `0xb0`，从不发 `fps120` 命令。
- 该寄存器语义无公开命名。注意 vendor `old_refresh_rate` 在首次切到 120 后保持 120，故不能仅凭“vendor 也不每次 resume 重发”就断定它与 A 型无关；需要更多固件/资料证据。

### 2.5 已确认相同、不要重复怀疑的部分

- 原厂与主线 `y700_init_sequence` 的 **471 条 DCS payload 逐条完全相同**（本轮重新用脚本比对；此前“456 条”是统计口径问题）。包括 page 0x2a/0x23=0x0d、page 0x26/0x01=0xb0、末尾 0x11+100 ms、0x29+10 ms。
- 触摸 SPI：15 MHz、mode 0、gpio40-43 qup14、drive-strength 6、bias-disable、irq gpio39，与 vendor 一致；`swrst-n8-addr=0x3f0fe`、`spi-rd-fast-addr=0x3f310` 一致。
- 原厂 `nvt_update_firmware()` 同样在每次 resume 下载固件；HW CRC/BOOT_READY/INIT 检查流程与主线基本同构，未发现缺失的初始化步骤。
- 原厂 touch resume 不等 A3，只 check A1 后 enable_irq 并发送 HOST_CMD/restore_cmd；这是确定差异，但 HOST_CMD class5/0xB 的固件消费者目前看只改状态位，尚不能解释 REK 内部 stall。
- B 型已解决：0090/h2 把 `drm_mode_config_reset()` 放进 modeset 锁；A 型不能回退该修复，也不应把 B 的结论当成 A 的根因。

## 3. 当前假设与判别方向（按可检验性排序）

| # | 假设 | 支持 | 反证/未决 | 证据强度 |
|---|---|---|---|---|
| H1 | 原厂/主线 **PM8150L AMOLED regulator 语义不匹配**（mainline 用 PMI8998 labibb 直接写 enable bit；原厂 AB/IBB 是 SWIRE/软件 only）使偏置状态与 vendor 不一致，进而影响 TDDI 触摸/显示同步或 resume 状态 | 01.dts/原厂驱动/主线 DTS 逐项可证；r3 IBB timeout 与 state 读数异常吻合 | 尚未直接测到 0x3F061 bit2 与 bias 寄存器因果；r5 已不 disable，但初始 enable 写仍在 | 中–强（结构差异强，因果未证） |
| H2 | 主线 **没有做 vendor 的 KTZ8866 LCD bias 上下电**（以及/或 vddio/vdd/lab/ibb 永远保留）导致 TDDI 触摸 AFE 没有完整 power cycle | vendor `lcd_set_bias`/hw_en 路径明确；r5 `rails_kept` 是主线特有 | 主线屏正常；DPMS off→on 可恢复，提示数字 reset 已足够；TDDI 内部 AFE 供电未知 | 中 |
| H3 | 主线 off-command 等待 **70 ms** 短于 vendor `10+120 ms`，suspend 时 TDDI 未完成 sleep-in 就被 reset | vendor DTBO 明确写 10/120；主线代码明确 70 | 尚未试验；A 型只在 r5 后暴露可能只是之前 IBB 失败掩盖 | 中 |
| H4 | 主线等 A3 且 IRQ disabled，vendor 只等 A1 并提前 enable IRQ/发 HOST_CMD；存在 host↔firmware 依赖倒置 | vendor 流程明确；HOST_CMD class5/0xB 只改状态位，未找到 REK 依赖 | #75 只提前开 IRQ 触发 WDT；HOST_CMD 消费者未见 REK 路径；9F6-negative 的硬件状态丢失不像 host 命令 | 低–中 |
| H5 | 原厂 `fps120` 命令缺失（0x26/0x01 0xb0 vs 0x30）或 DFPS/刷新率相关状态影响 touch sync | vendor 有明确 fps60/fps120 命令；0x2a/0x23 是 touch sync 页 | vendor 不每次 resume 重发 fps120；0x26/0x01 语义未知；其他固定 120Hz panel 也写 0xb0 | 低–中 |
| H6 | 固件内部 bug/竞争导致 `0x3F061` bit2 掉 0（非显示/电源侧） | bit2 是固件只读；9F6-positive 卡在 E3AE wait | 9F6-negative 无 8632/E3AE、AC6/8FC 同刻停，更像外部硬件状态；需先解释 bit2 来源 | 低–中 |
| H7 | 其他交叉模块（DSI PHY 时序、HSA/porch、clock flags、runtime PM、SPI 干扰、PMIC 电源噪声） | 原厂 panel-phy-timings/clockrate 与主线 generic 计算可能不同；跨模块因素多 | 目前无直接日志证据；SPI pinctrl/init sequence 已逐项对齐 | 待审 |

## 4. 下一步（静态/调研，不做硬件试验）

1. **等/收子代理报告**：
   - `yuanbao-a-research`：元宝联网调研 PM8150L AMOLED regulator、SWIRE、KTZ8866 bias、NT36523 touch-sync/0x3F061、同型设备 s2idle、vendor resume 时序。
   - `a-static-audit`：独立重读 vendor/主线 panel/touch/regulator/DRM，给出候选排序和可上游化补丁设计。
   - `fw-semantics`：从 ILM 全量读 0x3F061/DE60/8F14/9F6/E3AE/CC18/0x2FEF6 路径，判断 bit2 语义与主机/显示侧可达性。
2. 继续深读 `qcom-labibb-regulator.c`、原厂 `qpnp-amoled-regulator.c`、KTZ8866 驱动与 `dsi_panel` 电源/模式路径，建立“哪些寄存器/状态是 SWIRE 硬件控制、哪些是 Linux 可写”的准确边界；避免再写错 PM8150L 的 enable bit。
3. 复核主线 DSI PHY timing/clockrate 与 vendor `panel-clockrate`/`panel-phy-timings` 是否一致；如不一致，列为交叉模块候选，不要先改参数。
4. 若外部资料/静态审计收敛到某一根因，才设计 **最小、标准 API、上游可提交** 的补丁（优先：匹配 vendor 的 panel off 时序；PM8150L AMOLED regulator 语义；KTZ8866 bias 上下电；最后才考虑 touch resume 判据/IRQ 顺序）。每个补丁都要明确“未实机验证”，不得写成已解决。
5. 在获得用户明确许可前，不刷机、不改硬件参数、不新增现场诊断试验；不把 `docs/status.md` 中的旧推测升级成结论。

## 5. 明确不做

- 不再重复 s2idle 抓取、改超时、改轮询间隔、重下固件、sync 页重写等已经证明无效或非合规的试验。
- 不从其它机型照搬电压/电流/时序/GPIO；不恢复 r4 的删 LAB/IBB；不修改电压/电流/时钟/电源轨数值。
- 不把“屏能亮/没有 dmesg error/50 轮通过”当作 A 型根因修复；必须解释 `0x3F061` bit2 与 REK 卡点，或提供标准 API 的合规恢复设计并保留未验证标注。
