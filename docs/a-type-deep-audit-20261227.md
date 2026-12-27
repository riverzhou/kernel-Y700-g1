# A 型 s2idle 休眠 BUG：2026-12-27 深读与调研方向

> 状态：**根因仍未证明，未修复**。按用户 2026-12-27 要求，本轮不再做刷机/硬件试验；只做已有现场证据复核、原厂/主线源码与固件逐行审计、交叉模块审计和网上调研。
> 本文是调研提纲和假设台账，不是完成报告。最终结论以 `docs/status.md` 末尾和后续更新为准。

## 0. 症状定义（用户 2026-12-27 明确纠正，最高优先）

- **A 型 BUG = s2idle resume 后全黑屏，不是条纹屏。** 可能背光/DPMS 仍显示 On；软件 DPMS off→on 有时可恢复。核心 dmesg 错误是 `nvt_check_fw_reset_state` 等不到 NORMAL_RUN（停在 A1/REK）、`nvt_ts_resume: firmware not NORMAL_RUN (ret=-1)`，或 `Unknown pen format id 0xFE/0xBE` → `WDT` all-0xFD/0xFE → `Recover for fw reset, FD` → `nvt_update_firmware`。
- **B 型 BUG = 横向色带/条纹，已由 0090/h2 修复并经用户 150 轮确认。** B 型不属于 A 型；调研 A 型时不得再把条纹、色带或 `h2` 修复当作 A 型现象/根因。旧日志中 A、B 同时出现的个案（如 #163）只能说明两者可能叠加，不能把条纹归入 A 型定义。
- 本轮元宝/静态调研以 **A 型全黑屏的 dmesg 错误信息**为中心；电源/时序假设只是解释这些错误的候选，不是症状定义。
- 现场 dmesg 错误串（原样摘录，检索主关键词）：
  - `[NVT-ts-spi] nvt_check_fw_reset_state ... error, retry=201, buf[1]=0xA1, 0x66, 0x2B, 0x23, 0x20`
  - `[NVT-ts-spi] nvt_ts_resume ... firmware not NORMAL_RUN (ret=-1)`
  - `[NVT-ts-spi] nvt_ts_work_func ... Unknown pen format id 0xFE (frame 1)` / `0xBE` / `0xBF`
  - `[NVT-ts-spi] nvt_ts_work_func ... Recover for fw reset, FD`
  - `[NVT-ts-spi] nvt_ts_work_func ... WDT all-0xFD/0xFE frame; reloading firmware`

## 1. 已有的硬证据（不再重复抓取）

- 当前正式基线：`y700-7.3.10-s2idle-baseline`（#164 / `s2idleb1`，tag `ac16bd316`），B 型条纹已由 0090/h2 修复并经用户 150 轮确认；A 型仍偶发。
- A 型主签名：s2idle resume 后 `nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)` 等不到 0xA3，卡在 **0xA1（REK baseline）**，event code **0x66 或 0x62**，等 20 s 不变。另有少数“检查通过后约 1–2 s WDT all-0xFD/0xFE”变体。
- 固件/硬件状态：只读 MMIO **0x3F061 bit2 从 1 掉到 0**；#179 的时间线显示 bit2 掉 0 可比 9F6 置位早约 38 ms。成功周期全程 0x3F061 bit2=1，3F042=00。
- 两种已观察子型：
  - **9F6-positive**：`sub_9F6` 向量进入 → `DE60(1)` → `8632(r0=2)` → `E3AE(r0=2)`；全量 `3F042=C0`，但 `3F040/3F041/3F0DA` 仍 00，`2FEF6` 全程 00、`2FEF0=12` → CPU 卡在 ISR 内等 `[0x2FEF6]==0xEC`；mask 尚未被清。代表：#169/#170/#171/#173/#174b。
  - **9F6-negative**：gp1324=0、DE60 计数=0、**3F042=00**、3F040=00；AC6/8FC 计数在 3F061 bit2 掉 0 同刻停止。**注意：`3F042=00` 不能证明没有 8632/E3AE**（`E48C(0,0)` 也写 0）；`3F040=00` 只能证明 E3AE 未走到 e420。因此“无 8632/E3AE、无 mask clear”的旧结论降级；只剩“未观察到 9F6（gp1324/DE60=0）”。代表：#167/#168/#172/#174a。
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
- **`IBB_ENABLE_CTL` 位义**：公开 downstream `qpnp-labibb-regulator.c` 定义 `IBB_ENABLE_CTL_MASK = BIT(7)|BIT(6)`、`IBB_ENABLE_CTL_SWIRE_RDY = BIT(6)`、`IBB_ENABLE_CTL_MODULE_EN = BIT(7)`。主线 `qcom-labibb` 的 IBB descriptor 是 `enable_mask = 0xC0`、`enable_val = 0x80`，所以 `regulator_enable(ibb)` 会 **清掉 bit6（SWIRE_RDY）并置 bit7**；vendor 的 `qpnp-amoled` 从不写这个寄存器。只要硬件把 bit6 置 1（SWIRE 控制就绪），主线读回 `0xC0` 而 `is_enabled` 期望 `0x80`，就会报 `Enabled check timed out`；同时清 bit6 本身可能破坏 SWIRE 控制。来源：<https://raw.githubusercontent.com/LineageOS/android_kernel_oneplus_sm8250/master/drivers/regulator/qpnp-labibb-regulator.c>（`REG_IBB_ENABLE_CTL` 定义与 `qpnp_ibb_regulator_*`/`qpnp_labibb_regulator_probe`）。
- 对 r3 的更精确解释：第一次 boot 时若 `0xdc46` 的 bit6=0、bit7=1（或硬件不立即置回），`regulator_enable` 写 0x80 后读回 0x80 可以成功；`unprepare` 写 0（清 bit7），resume 时硬件/SWIRE 若把 bit6 置 1，则 `regulator_enable` 写 0x80 会清 bit6、但硬件再置回，读回 0xC0，`is_enabled` 期望 0x80 → 10s timeout；此时轨可能仍由 SWIRE 供电（与“state 显示 disabled 但屏正常”一致）。这是纯软件语义错配，不一定是硬件没起来；尚无 r3 的 0xdc46 原始读数可最终确认。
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
| H6 | 固件内部 bug/竞争导致 `0x3F061` bit2 掉 0（非显示/电源侧） | bit2 是固件只读；9F6-positive 卡在 E3AE wait 是 bit2 掉 0 后的次生 | 3F042=00 不能证明无 8632/E3AE；bit2 无固件写者；需先解释硬件状态来源 | 低 |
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

## 6. 阶段性收敛（2026-12-27 20:0x，尚未实机验证）

### 6.1 目前最强的结构性根因假设

- vendor `01.dts` 的 panel supply entries 是 `dsi_panel_pwr_supply`（`vddio/vdd/lab/ibb` 四路都上/下电），不是不含 vdd 的 `dsi_panel_pwr_supply_lab_ibb`。
- vendor `qpnp-amoled-regulator` 对 AB/IBB 的 enable/disable 只是软件标志；硬件由 SWIRE/PBS 控制。真正被 vendor 每次 unprepare/prepare 上下电的是 **vddio/vdd（RPMH LDO）**，另有 **KTZ8866 LCD bias/hw_en**。vendor 从不写 0xdc46/0xde46/0xdc47/0xde78。
- 主线把 PM8150L 绑到 `qcom,pmi8998-lab-ibb`，该驱动直接写 0xdc46/0xde46 enable bit，并在 resume 时 poll `is_enabled`。downstream `qpnp-labibb` 定义 bit6=`SWIRE_RDY`、bit7=`MODULE_EN`；主线 `enable_mask=0xC0`/`enable_val=0x80` 会清 bit6。r3 的 `ibb: Enabled check timed out`/`-110` 与“state 显示 disabled 但屏正常”都说明它不匹配 PM8150L 的 SWIRE 语义。
- **目前最直接的代码级矛盾**：`qcom-labibb` 的 IBB `enable_mask=0xC0`、`enable_val=0x80` 会在 `regulator_enable(ibb)` 时**清掉 bit6（SWIRE_RDY）并置 bit7（MODULE_EN）**；downstream `qpnp-labibb` 明确把 bit6 命名为 `SWIRE_RDY`，vendor `qpnp-amoled` 从不写 0xdc46。若硬件/ bootloader 已把 bit6 置 1，主线既会读回 `0xC0` 导致 `is_enabled` 超时，也可能破坏 SWIRE 控制。这是比“没 power-cycle”更直接的语义冲突；P1（去掉 qcom-labibb 对 AB/IBB 的直接写）正是针对它。
- r5/0064 为绕过 timeout 又让 **四路电源全部跨 suspend 保留**，vendor 每次 suspend 的 vddio/vdd（以及 KTZ8866 bias）power cycle 在主线消失；TDDI 只剩 panel reset + SPI 0x69 软复位。**这可能是第二个促成因素**，但公开检索发现“保留 rails 跨 suspend”有其它机型的 vendor/上游先例（例如 Pixel 3 lg-sw43408 在审补丁），且没有 Novatek 一手文档要求每次 resume 必须完整 power cycle。因此不能把“缺 power-cycle”单独当已证根因；P2 是恢复 vendor 语义/降低风险，优先级低于 P1。
- 证据强度：SWIRE_RDY/bit6 语义冲突是强代码证据；`0x3F061 bit2` 掉 0 与它的因果仍是中–强推断，缺一次受控实机验证。不能把此结论写成已证。9F6-positive 的 E3AE/2FEF6 死等是次生。
- 外部类比（不是 Y700 证据）：Xiaomi Pad 6 Pro `liuqin` #40 是 NT36523/32 同模组 **全黑屏+触摸死、DSI/panel 零错误、NVT 卡 0xA0**，触发是 warm reboot（非 s2idle），作者推测热重启时 unprepare 未执行、面板/触摸保持上电，复位不足以恢复内部状态。它不能证明 Y700 根因，但与我们“rails_kept 保持上电/reset 不足以复位 TDDI”的候选方向一致（见 §7.2）。

### 6.2 已准备的候选补丁（WSL 分支 `y700-a-candidate`，基于 `y700-s2idle-baseline`，未刷机、未合并 master）

- **P1 DTS**：删掉 `&pm8150l { labibb { compatible="qcom,pmi8998-lab-ibb"; ... } }`；在根节点建 `lab`/`ibb` 两个 `regulator-fixed`（`regulator-always-on; regulator-boot-on;`，无 GPIO、无电压写），panel 的 `lab-supply`/`ibb-supply` 仍指向这两个 label。理由：与 vendor 的“AB/IBB 软件 only、硬件 SWIRE”语义一致，Linux 不再写 0xdc46/0xde46；`always-on/boot-on` 防止 fixed regulator 注册后无人使用而被 regulator late cleanup 关掉。注意：r4 同时禁用了 labibb 节点，不能简单用 late cleanup 解释 r4 花屏；这里只是防止新方案自身踩 late cleanup。
- **P2 panel driver**：删除 `rails_kept` 字段和 keep_rails 分支；`prepare` 恢复 vendor 顺序 vddio→20ms→vdd→lab→ibb→20ms→reset→init，`unprepare` 恢复逆序 disable。`lab/ibb` 是 fixed always-on，disable 为 core no-op；`vddio/vdd` 是真实 RPMH LDO，会重新 power-cycle。
- **P3 panel off timing（已做，独立提交）**：`nt36523_disable()` 改为 `0x28→usleep_range(10000,11000)→0x10→msleep(120)`，与 vendor `qcom,mdss-dsi-off-command` 的 10ms/120ms 对齐（原主线为两条命令后只 msleep(70)）。10ms 用 usleep_range 以避免 checkpatch 的 msleep<20ms 警告；review 确认 `nt36523_disable` 时 DSI 链路仍 enabled（bridge disable 先调 panel，DSI bridge 只有 post_disable），0x28/0x10 会发出。
- **P4（未做，建议单列）**：按 vendor 的 KTZ8866 `lcd_set_bias` 序列建模/恢复 LCD bias 上下电（0x0c=0x28、0x0d=0x1e、0x0e=0x1e、0x09=0x9c→21.5ms→0x9e；关 0x9c→21.5ms→0x98→215ms；hw_en gpio 62 随面板开关）。不要与 P1/P2/P3 混为一次验证。
- **P5（未做，低优先）**：在 panel init/首帧后补 vendor `fps120` 命令（`0x2a/0x23=0x0d`、`0x26/0x01=0x30`、回 0x10）。vendor 只在切 120 时发，不是每次 resume；不太像 A 根因。
- 构建验证：WSL `y700-a-candidate` 用独立 `build-a-candidate` 得到 `BUILD_OK`/`BUILD2_OK`（未打包/未刷机）；最终 `Image` SHA256 `f947cc9de89b013b010be2628897118e2ddf9f1f7835586aa59e7764748582f9`，DTB SHA256 `f48794d8fa9a5be0789709e1b5b51d8cc065de18f185d3c0ef7c5d5fd320d22a`。DTB 反编译确认 fixed lab/ibb 存在、pmi8998-lab-ibb 消失。**review 发现并修正**：`regulator-fixed` 运行时要求 min==max（`drivers/regulator/fixed.c` 会以 “Fixed regulator specified with variable voltages” 拒绝 4.6–6.0V 范围），故 fixed lab/ibb 改为 min=max=4.6V；不能照抄 vendor supply 的 variable range。随后把 off timing 拆成独立 commit，10ms 等待改 usleep_range(10000,11000)，补 commit message body/Signed-off-by。

### 6.3 风险与边界

- 去 `qcom-labibb` 会丢掉该驱动的 SC/OCP IRQ recovery；但本机 DTS 没有 over-current-protection 约束，panel 也没有调用 `regulator_set_over_current_protection`；vendor 同样没有软件 OCP，PMIC PBS 硬件短路保护仍在。DTS 的 SC/OCP interrupts 是从 pmi8998 镜像来的，PM8150L 上是否有效未验证。
- 主线 RPMH vddio/vdd 在 probe 时 voltage_selector=-ENOTRECOVERABLE、enabled=-EINVAL；首次 enable 只发 enable vote，不重设电压；panel 也没人调用 set_voltage，所以 disable/enable 只切 enable vote，不改电压（已读 `qcom-rpmh-regulator.c` 确认）。这使恢复 vddio/vdd 循环相对安全，但仍需实机确认。
- fixed lab/ibb 必须 `always-on`（或 boot-on）；否则 fixed regulator 注册后无人使用会被 regulator late cleanup 关掉。不要只删 supply。r4 花屏原因不能简单归于此（r4 同时禁用了 labibb 节点）。
- 当前构建状态见 status；在用户明确同意前不刷机、不把候选补丁写进正式 `patches/` 或 master。

### 6.4 外部调研（元宝第 1 轮，已核对的一手来源）

- downstream `qpnp-amoled-regulator.c`（LineageOS OnePlus SM8250 镜像）与 IDA 反编译一致：AB/IBB enable/disable 只写软件 `enabled`，`set_voltage/get_voltage` 恒 0，`set_mode` 只有 `qcom,aod-pd-control` 才写硬件；`qcom,swire-control` 只被 parse。来源：<https://raw.githubusercontent.com/LineageOS/android_kernel_oneplus_sm8250/master/drivers/regulator/qpnp-amoled-regulator.c>。
- downstream `qpnp-labibb-regulator.c` 明确 `IBB_ENABLE_CTL_SWIRE_RDY=BIT(6)`、`IBB_ENABLE_CTL_MODULE_EN=BIT(7)`，且 swire_control 时 enable/disable 不再写硬件；主线 `qcom-labibb` 的 `enable_mask=0xC0/enable_val=0x80` 会清 bit6，与 PM8150L 不匹配。来源：<https://raw.githubusercontent.com/LineageOS/android_kernel_oneplus_sm8250/master/drivers/regulator/qpnp-labibb-regulator.c>。
- 主线 2026-10 已有 `qcom,pm8150l-lcdb` 的 `qcom-lcdb-regulator` 讨论/补丁（LCDB LDO/NCP/BST）；但本机 vendor 01.dts 的 `qcom,lcdb@ec00` 是 `status="disabled"`，display 的 lab/ibb supply 指向 AMOLED ab/ibb，不能用 LCDB 替代本机路径。补丁：<https://lore.kernel.org/all/20261019-sm8150-display-card-v2-4-86c05068efc5@oss.qualcomm.com/>。
- 未查到：有人把 PM8150L AB/IBB 建模为 regulator-fixed/always-on 并合入主线；把 qpnp-amoled-regulator 移植到主线的公开 patch；直接写 0xdc46/0xde46 在 PM8150L 上被证实错误的独立报告（目前证据是与 vendor SWIRE 语义不一致）。
- 2026-11 LKML 有 Y700 Gen1 NT36523 3-lane C-PHY 的主线 bring-up 线程（dsi_phy_7nm LANE_CFG1 0x84→0x04），未涉及 touch/s2idle：<https://lkml.iu.edu/hypermail/linux/kernel/2611.2/12498.html>。
- 元宝第 2 轮（已核对来源）：vendor 正常路径确实会关四轨；off-command `0x28 wait10ms/0x10 wait120ms` 是通行值（主线 nt36672a 等也用 120ms）；`#175` 在 resume init 后加 sleep 失败不能否定 off 侧时序。主线 KTZ8866 只在 probe 时可选写一次 0x09=0x9F（bit0 EXT_EN），vendor 是运行时 0x9c→0x9e/0x98 上下电；KTZ8866 datasheet 位义见 <https://www.kinet-ic.com/uploads/KTZ8866-04b.pdf>。
- 元宝第 3 轮（touch-sync/0x3F061/ReK/0x69/Black Alps）因 Browser MCP 30s eval 超时未完成；本轮**没有新的公开一手资料**能命名 0x3F061 或证实 ReK=recalibration/0x23 0x00；既有本地固件静态结论仍是唯一依据。
- 未查到 SM8250+NT36523+s2idle 的精确类似报告或确认修复；也未查到 `drm_panel_follower` vs notifier 导致 TDDI resume 失败的公开报告。不要引用未合入的在审补丁当已修复。

### 6.5 候选验证计划（**只写计划，未执行；用户要求不再做试验**）

- 预测：若根因是主线 `qcom-labibb` 清 SWIRE_RDY/直接写 0xdc46，P1 就应使 `0x3F061 bit2` 不再偶发掉 0；若还涉及缺 vddio/vdd power-cycle，则需 P1+P2 才能消除 A 型；off timing 差异是否必要由 P3 单独评估。三者都基于 vendor 一手语义，但都未实机验证。
- 最小验证（仅在用户以后明确允许时）：只写 boot_a 刷候选 boot（保留 #164/s2idleb1 回滚），先确认 `uname` 为新构建、dmesg 无 `qmi8998-lab-ibb`/`qcom-lab-ibb` probe、出现 fixed lab/ibb；用与 #164 相同的 100–200 轮 s2idle loop（RTC、屏幕保持 active、低亮度）记录 `nvt_check_fw_reset_state` timeout/WDT 计数、`0x3F061 bit2` 采样、display/DPMS 恢复、suspend_stats。若 100+ 轮 NVT timeout/WDT=0 且 0x3F061 bit2 不再掉 0，才可进入更大样本确认；否则按 P1-only / P1+P2 / P3 off timing / P4 KTZ8866 bias / P5 fps120 逐项定位，不要一次堆改动。
- review（a-static-audit）确认 fixed min=max 后代码/DT/顺序无功能错误；已补 commit message body、Signed-off-by，把 P2/P3 拆开，10ms 改 usleep_range。唯一未决实机风险：r4 曾出现“无 lab/ibb supply 后重启花屏”，若其实是没有 qcom-labibb 的 0x46 enable 就没偏置，fixed 不写硬件可能重演；因此验证应先 P1-only 短轮并目视确认 boot 显示，再 P1+P2，保留 #164 回退。

> **2026-12-27 20:3x 状态**：静态源码/固件审计、外部调研、候选补丁（P1–P3、P6）及构建均已完成；但 A 型根因候选仍缺实机因果闭环。用户明确“不再做试验”，因此本目标按 goal policy 标记 blocked，等待用户授权一次最小验证后再继续；不把候选写成已解决。
- 对照：需要保留 #164 同条件失败率作为基线；不要改亮度/测试频率/唤醒方式，否则失去可比性。
- 安全：不改电压/电流/时钟数值；不刷 slot b、dtbo、vbmeta；不恢复 r4；候选只从 `y700-a-candidate` 构建，未验证前不写正式 `patches/` 或 master。

## 7. 以 dmesg 错误串为中心的公开调研（2026-12-27 20:1x）

> 用户纠正：**A 型 = resume 后全黑屏，不是条纹；B 型条纹已解决，不属于本轮。** 下面只列 A 型/dmesg 线索；元宝 expert 本轮 240s 超时，以下多为 web_fetch/GitHub API 直接核对的 issue/PR/源码。

### 7.1 没有 Y700 TB-9707F 的直接命中

- GitHub 精确搜 `"firmware not NORMAL_RUN"`、`"WDT all-0xFD"`、`"0xA1" "nvt_check_fw_reset_state"`、`"TB-9707F" s2idle/NT36523/suspend/NVT` 均未查到 A 型全黑屏报告或确认修复。
- 没有查到公开的同串 A1 卡死日志（`buf[1]=0xA1` 后全黑屏）。

### 7.2 最接近的公开报告（都不是 Y700 直接修复）

- **Xiaomi Pad 6 Pro `liuqin`（SM8475，NT36523/32 同模组）**：<https://github.com/yzddmr6/xiaomipad-6pro-mainline/issues/40>（open，2026-11-15）。**warm reboot，不是 s2idle**，约 50–70% 黑屏+触摸死；系统/SSH 活、Mutter 仍提交帧、背光/面板轨 enabled、**DSI/panel 日志零错误**；日志 `nvt_ts_resume: firmware did not reach ReK: -1`、`nvt_check_fw_reset_state: RETRY_51_TIMES ... buf=0xA0,0x01,0x00,0x32,0x20`、`resume failed closed`。作者后续更正：差别可能是热重启时 unprepare 未执行、面板/触摸保持上电，复位不足以把同模组内部状态拉回；**未确认、无修复**。状态是 **0xA0**、不是 A1，但“保持上电+reset 不足以恢复”与我们的 rails_kept 风险同方向，属同系列/其他机型中证据。
- **Redmi Pad `yunluo`（MT6789，NT36523 fw02）**：<https://github.com/CoConutMilkSoy/ubuntu-yunluo/issues/1>（open，2026-12-24）。s2idle 后触摸失效/显示异常/后变黑但背光亮；约 6549 条 NT36523 初始化日志，中位重载 136ms，首次 s2idle 后 128ms 即快速重载；维护者在 L83 36 fw01 复现 `firmware reset status 0xa0`、`SRAM boot attempt 1..3 failed -110`、`PM: failed to resume -110`。其解释：面板进睡眠、DSI 视频流停止后，触摸控制器可能持续产生异常帧触发 WDT；显示链路恢复后重新初始化触摸可恢复。社区改动：DRM panel follower、停流前屏蔽触摸中断、普通息屏保留 SRAM、系统恢复等面板启用后再恢复触摸、WDT 恢复限频 5s。**作者明确完整整机 s2idle 恢复/BTIF 挂起仍未解决，主要验证是锁屏/息屏/唤醒**；同芯片、不同平台，非 Y700 直接证据。
- **Lenovo Legion Tab TB323FU（NT36536，SM8250）**：<https://github.com/ArmadaOS-Freedom/armadaos-freedom/issues/299>、<https://github.com/ArmadaOS-Freedom/armadaos-freedom/pull/300>（社区 PR 2026-12-13 已合并，issue 关闭）。症状是 **s2idle 后触屏失灵，不是全黑屏**。PR 原文：面板断电前通过 SPI 发送深睡命令；固件下载成功并达到 REK 就绪状态后才标记触屏 awake/开中断；区分 SPI 传输错误与控制器超时。旧代码漏发 0x11、download/REK 失败仍置 awake/开 IRQ。**PR 自述完整镜像真机唤醒验证待完成**；REK=A1，不是 A3。它是同厂系、s2idle、触摸 resume 流程的直接社区修复，但不是 Y700，也不证明能修全黑屏。
- **Xiaomi Pad 6S Pro `sheng`**：<https://github.com/awsl1414/sm8550-mainline/issues/9>（closed，0 评论）。日志同时有 `Recover for fw reset, FD` 和 `nvt_check_fw_reset_state ... buf[1]=0xA0,...`；只是开机 dmesg 分类审查，无黑屏/确认修复。
- **Lenovo TB710FU（NT36532 TDDI）**：<https://github.com/ArmadaOS-Freedom/armadaos-freedom/issues/48>（open）。作者最初猜显示先挂，实时抓取后更正：Steam 空闲黑屏正常，摸屏可恢复；真正问题是触摸不再上报、摸不醒；背光/DPMS On、NVT IRQ 很少、健康检查到 FW dead 后重刷仍不增加；维护者明确“不能认定为显示上下电故障”。**关键反例：NVT FW dead + 背光/DPMS On + 黑屏，不自动证明触摸 MCU 把显示弄黑。**
- **Lenovo TB710FU #236**：<https://github.com/ArmadaOS-Freedom/armadaos-freedom/issues/236>（open，2026-11-29）。唤醒后调亮度全黑+背光 On，同秒有 `[NVT-ts] fw health: touch FW dead, re-flashing`、`Update firmware success!`、`kwin_wayland: Failed to find a working output layer configuration: Invalid argument`、`dsi_err_worker: status=c`；维护者解释 0xc 是 DSI FIFO error + MDP FIFO underflow，并明确说与 NVT 每 6 秒重刷“是否有关还没确认”。说明存在显示管线错误与 NVT 重刷同秒的另一条路径。
- **Samsung M12/Xcover5（NT36525）**：<https://github.com/phhusson/treble_experimentations/issues/2205>（open）。`Recover for fw reset, FE`、all-FE、每次唤醒触摸失效；最后 DTBO 去掉 `novatek,enable_sysinput_enabled` 的 workaround，非确认根因、非黑屏。
- **SPI controller 卡死**：<https://github.com/slwyts/Project-SunUEFI/issues/63>（Xiaomi Pad 8 Pro/SM8750/NT36532E）。`SPI transfer timed out` → `CH STOP completion timeout` → 持锁阻塞触摸/suspend/panel unprepare，CH_RESET 修复。Y700 A 型日志没有这些串，当前证据弱；若完整 dmesg 出现应优先排除。

### 7.3 对现有 Y700 日志的再扫描（只读旧日志，无新试验）

- 对 `work/adiag*-dmesg.txt` 围绕首次 A 型事件 ±5s 及全文件检索 `dsi_err_worker|vblank|wait for commit|SPI transfer timed out|CH STOP|GPI termination|CTP_SPI_READ failed|geni_spi|arm-smmu`：**未发现这些显示/SPI 错误串**；A 型首异常都是 NVT `nvt_check_fw_reset_state` timeout（随后可跟 `firmware not NORMAL_RUN`、Unknown pen 0xBE、Recover/WDT）。
- 因此现有 Y700 A 型日志与 liuqin #40 类似：**只有 NVT 先错、DSI/DPU/SPI 干净**。这支持继续查 TDDI 同模组固件/电源状态，但按 TB710FU #48/#236 的教训，**仍不能仅凭 NVT 错就断言触摸 MCU 导致了显示全黑**；需要完整 dmesg（含 DSI/DPU/SPI/KWin/Mutter）才能确定方向。
- 公开源码语义：旧式 vendor 派生 NT36523 驱动在 resume 只等 **A1/REK 且忽略返回值**，仍开 IRQ/置 awake；Novatek 2023 年 NT519XX 提交等 **A3/NORMAL_RUN** 但同样不检查返回。没有查到“vendor 为什么只等 A1”的注释，也没有查到 A1 超时→全黑屏的公开证明。
- `Unknown pen format id` 的公开命中（TB323FU #16、TB-J606L #14）多为笔格式 F1/F0/02 或笔持续上报，**不是 0xFE/0xBE**；不能把该行单独当作显示黑屏根因或固件死亡证据。

### 7.4 由公开证据得到的三条 dmesg 优先线索

1. 先把 `nvt_update_firmware: Update firmware success!`、`nvt_check_fw_reset_state` 的 A1/A3、`Recover for fw reset`/WDT、`resume firmware did not reach REK` 按同一单调时间排序，确认“下载成功”是否真的到 REK/正常，以及 IRQ 是否在状态成功后才开。公开 TB323FU PR300 正是修这个状态门槛；我们的驱动在 NORMAL_RUN timeout 后仍会 enable_irq/置 awake，是一个应单独评估的错误处理缺陷（不是已证 A 根因）。
2. 分辨 all-FD/FE 重载调用点：resume 的固件启动、IRQ 的 WDT 恢复、还是健康检查 worker。yunluo #1 维护者明确说仅靠现有日志分不清调用点；我们的日志有 `nvt_ts_work_func` WDT 路径和 `nvt_check_fw_reset_state` 路径，但还需要看是否所有重载都由 WDT 触发。
3. 用第一条异常事件判断因果方向：同窗检索 `dsi_err_worker`、`vblank timeout`、`wait for commit done returned -110`、KWin/Mutter EINVAL、`SPI transfer timed out`、`CH STOP completion timeout`。Y700 现有 A 型日志没有这些显示/SPI 错误；若以后现场出现，需转向显示管线。

### 7.5 现有日志时间轴：NORMAL_RUN timeout 后驱动仍开 IRQ，WDT 是次生放大路径

逐条旧日志显示（只读）：

- `adiag12`：`nvt_check_fw_reset_state` timeout（266.876819）→ `firmware not NORMAL_RUN`（266.886638，+10ms）→ `Unknown pen format id 0xBE`（266.927622，+51ms）→ `WDT lastok`/`Recover for fw reset`（266.937783，+61ms）。
- `adiag9`：timeout 83.171757 → `firmware not NORMAL_RUN` 83.184089（+12ms）→ Unknown pen 0xBE 83.223322（+52ms）→ Recover 83.234094（+62ms）→ `WDT all-0xFD/0xFE` 83.234327（+63ms）。
- `adiag7`：timeout 260.695408 → error 260.699705（+4ms）→ Unknown pen 260.739733（+44ms）→ Recover 260.750037（+55ms）。
- `adiag12b`、`adiag10`：同窗口只有 timeout/`firmware not NORMAL_RUN`，没有 WDT；说明 WDT 不是每次 timeout 必然发生。

代码事实：`nvt_ts_resume()` 在 `nvt_check_fw_reset_state(NORMAL_RUN)` 返回错误后只打印 `firmware not NORMAL_RUN`，仍继续 `nvt_irq_enable(true)`、置 `bTouchIsAwake=1`。随后 IRQ 读到 all-FD/FE 帧，`nvt_ts_work_func` 走 WDT→`nvt_update_firmware`。这正对应 TB323FU PR300 描述的错误处理缺陷（“固件下载/REK 未成功仍标 awake 并开 IRQ”）；PR300 的做法是 download+REK 失败就不置 awake/不开 IRQ。**这是一个应单独修的错误处理/放大路径，不是已证 A 型根因**；它解释了为何部分 timeout 现场会在 40–60ms 后升级为 WDT/固件重载，但不能解释 timeout 本身为什么发生。

候选 P6（已实现于独立 WSL 分支 `y700-a-p6`，commit `046758170`，**不混入 P1–P3 验证**）：在 `nvt_ts_resume()` 中检查 `nvt_update_firmware()` 与 `nvt_check_fw_reset_state(NORMAL_RUN)` 的返回值；任一失败则保持 IRQ disabled、不置 `bTouchIsAwake`、不排队 ESD work、保持 suspend 状态并释放 `pm_stay_awake` 后返回错误，避免 timeout 后开 IRQ 读到 all-FD/FE 触发 WDT/重载。它只解决“错误后放大”，不能修复 timeout 本身；需单独提交、单独验证。补丁导出到 `work/a-type-p6/`；独立 `build-a-p6` 已 P6_BUILD_OK（Image SHA256 `39b82984…`，未刷机）。
