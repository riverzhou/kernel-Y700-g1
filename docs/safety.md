# 硬件安全最高原则（不可违反）

> 用户 2026-12-22 明确要求：**移植驱动要特别当心各种硬件的参数，特别是电压电流之类会
> 损坏硬件的参数，绝对不能把硬件搞坏了。这条要写入最高原则。**

本文件是 `AGENTS.md` 第 0 节的展开。任何与它冲突的进度目标、参考代码或“试试看”都无效。

## 1. 参数来源的权威顺序

1. **本机原厂 DTBO / 本机原厂内核源码（若可得）** — 我们的机器是 TB-9707F，
   ZUI 15.0.418。原厂 DTBO 的 board-id 0x2010008；原厂内核 4.19.157。
2. **本机原厂固件镜像中提取的配置**（boot/vendor/modem/persist 等，只读）。
3. **本机实测**（只读寄存器、sysfs、dmesg）— 只用于观察，不能为了观察写寄存器。
4. 同型号社区移植（ShioUmiusi / Nioctris）的代码与文档 — 只能作为**候选值**，必须
   回到 1/2 核对；如果文档与实测矛盾，以实测为准并记录。
5. 其它 SM8250 设备（小米 K40S、OnePlus 8、elish 等）— **只能参考写法，不能照搬
   电压/电流/时钟/GPIO/时序**。同 SoC 不代表同板。

没有来源的数字一律不写进驱动/DTS；先写“未核对”，并让该驱动保持禁用。

## 2. 绝不能写/碰的分区

`xbl*`、`abl*`、`tz`、`hyp`、`keymaster*`、`devcfg`、`aop`、`qupfw`、`uefisecapp`、
`featenabler`、`imagefv`、`multiimgoem`、`modemst1/2`、`fsg`、`fsc`、`persist`、
`devinfo`、`frp`、`ddr`、`cdt`、`spss`、`secdata`、`misc` 等；**不要碰 slot b 的任何分区**。
只读参考也不随意 `dd` 出来公开（persist 有设备个性化校准/MAC/序列号）。

- **不要执行 `fastboot flashing lock` / 重新上锁**。
- 不要在 Linux 里用 `qbootctl -s` 切槽（Nioctris 实测 0.2.2 不换 GPT type GUID，
  会 A/B 校验失败；只用 fastboot `set_active`）。
- 写 boot_a 前确认是 `boot_a`（不是 boot_b），大小 96 MiB（0x6000000）；
  我们只写 boot_a，从未写 dtbo/vbmeta/xbl 等。
- 任何分区写前：核对分区名、大小、当前 slot、镜像 SHA256；写后读回/验证。
- EDL（9008）只用于只读或明确授权的恢复；`program` 会写 UFS，使用前必须核对
  LUN/start sector/文件大小。

## 3. 充电 / 电池（最容易烧硬件）

原厂数据（Nioctris 从本机 DTBO 提取，`y700-ref-nioctris-mainline/docs/charging.md`）：

- 电池 6550 mAh；原厂 `qcom,max-voltage-uv = 4.48 V`；FG cc-cv 4.34 V；
  FCC 最大 10 A（需 2× SMB1396 电荷泵 + PPS 才有意义）；JEITA 0..15°C 1.92 A、
  15..45°C 9.2 A、45..50°C 1.92 A；step charging 4.25..4.48 V 6.4 A。
- **bootloader/ABL 留给 Linux 的 PM8150B 设置**（实测寄存器 2026-10）：
  FCC **2.0 A** (0x1061=0x28)、FV **4.35 V** (0x1070=0x4b)、ICL **1.5 A**
  (0x1370=0x1e)、JEITA 0xdb 启用、watchdog 关闭。这是保守且安全的设置，
  Linux 只读电量计就能正常工作。
- **DANGER**：Nioctris 记录 pmOS 7.2 fork 的 `qcom_pm8150b_charger.c` 用 PMI8998 的
  FV 公式 `(uv - 3487500)/7500 + 1`；对 PM8150B 实际是 `3600 mV + 10 mV/step`，
  写 4.48 V 会算成 133 → **约 4.93 V**。绝不能直接启用。
- ShioUmiusi 的补丁 0016（独立 `qcom_pm8150b_charger.c`）默认 `init_hw=0`、
  `set_float_voltage=0`（只读）；补丁 0019（`qcom_smbx` SMB5 支持）也带
  `write_enable=0` 的 gating，但**我们因冲突且安全原因没有应用 0019，并且把
  `CONFIG_CHARGER_QCOM_PM8150B` 和 `CONFIG_CHARGER_QCOM_SMB2` 都设成未启用**。
- **在完成原厂寄存器逐项审计前**：不要启用任何 charger 驱动的写路径，不要通过
  sysfs/debugfs/module param 写 FCC/FV/ICL，不要改 `voltage-max-design-microvolt`
  让驱动去写 PMIC。当前保留 `voltage-max-design-microvolt=4480000` 只在 simple-battery
  节点里，用于电量计显示；**没有** charger 驱动会写它。
- 不要支持 2× SMB1396 快充/PD PPS（未移植）；不要把 `pm8150b_vbus` 的
  `regulator-max-microamp` 从 3 A 提高，不要改变 PD 的 5 V 广告。
- 电量计 `bq27xxx` 只读。监测电池电压/温度，发现异常先断电，不要继续试验。

## 4. 显示 / 背光

- 面板电源轨顺序（Shio 文档，已实测）：vddio 1.85 V (vreg_l14a_1p88, 20 ms) →
  vdd 3.3 V (vreg_l11c_3p0) → lab 4.6 V / ibb 3.8 V (pmi8998-lab-ibb, 20 ms) →
  复位 5 脉冲 <1 10><0 10><1 10><0 10><1 20> → 背光。
- **2026-12-24 r5 最终修复**：不要禁用 LAB/IBB；r5 的 patch 0064 在首次成功 init 后
  保留 vddio/vdd/lab/ibb 电源轨、resume 不再重新 regulator_enable，不改任何电压/电流
  数值；patch 0063 只跳过 suspend 中 charger policy I2C I/O。若回退/改电源策略必须
  先征询用户（他要求不要乱动电压/电流）。
- **2026-12-24 血泪教训**：曾尝试删除面板 `lab-supply`/`ibb-supply` 并禁用 `labibb`
  来绕过 resume 的 IBB enable timeout，结果屏幕花屏（r4 已撤回）。LAB/IBB 偏置是
  正常显示所需，**严禁为了绕错误而禁用/改动它们**；用户明确要求不要再动电压、
  电流、电源轨之类。遇到 suspend 问题先保持 r3/#58 的已知良好状态并征询用户。
- 不要改 panel 的电压/时序，不要从 Xiaomi Pad 5 Pro 等设备复制 KTZ8866 的
  `kinetic,current-num-sinks`、`kinetic,enable-lcd-bias` 等属性（Shio DTS 注释：
  写 LCD_BIAS_CFG1 固定 0x9f 会把 bootloader 的 bias 冲掉）。
- 背光电流档位/亮度上限保持原厂；不要用测试“拉满亮度”的方法。
- DSI C-PHY 3-lane（不是 D-PHY 4-lane）：LANE_CFG1=0x04，LANE_ST0/ST1=0x17。
  不要从 TB321FU 等其它 3-lane 设备照搬 0x84。
- 不要写 dispcc PLL/时钟到未核对的值；Shio 的补丁 0006（dispcc 不 park MDP 时钟）
  等来自他们的实机验证，改动前读补丁说明。

## 5. 时钟 / 稳压器 / GPIO / USB

- 所有 regulator min/max、GPIO 有效电平、复位时序来自本机 DTBO 或 Shio/Nioctris
  的实机验证；不得随意“提高一点试试”。
- USB：VBUS 保守（Shio DTS `pm8150b_vbus` max 3 A，Nioctris 的 5 V-only 方案更保守）。
  不要把 PD 广告电压提高；不要启用未核对的 USB3/DP 组合 PHY 参数。
- 游戏模式拨键、音量键、振动等 GPIO 以 DTS 为准。
- 不要动 UFS/存储 PHY 的电压/时钟；不要写 `ddr`/`cdt` 等。

## 6. 实验流程的安全规则

1. 每次改动先写清：改了什么参数、来源、对照的本机证据。
2. 首次 bring-up 用最小驱动集合；未完成/未核对的驱动不启用。
3. 出现异常（发烫、异味、屏幕异常、电压异常）立即停止并断电，不继续试。
4. 刷机前确认 boot_a 的 slot 状态、retry 计数、回滚（slot b / 原厂 boot 镜像）。
5. 用户要求“先调研、未授权不动手”时严格只读。
6. 所有高风险参数（电压/电流）修改必须用户明确批准，并写入 docs/status.md。

## 7. 我们当前的保守选择（初始 bring-up）

- 充电驱动 **全部关闭**；保留 bootloader 的 FCC 2.0 A / FV 4.35 V / ICL 1.5 A + JEITA。
- 只启用 `BATTERY_BQ27XXX=y` 只读电量计。
- 不加 `androidboot.*` 以外未知的电源参数；不改 DTS 里的 regulator 数值。
- 若为了调试要改 DTS，先确认改动不涉及电压/电流/时序。

## 8. 2026-12-22 充电修复后的现状（取代 §3/§7 的“全部关闭”）

- `CONFIG_CHARGER_QCOM_PM8150B=y`（默认 `init_hw=0`、`set_float_voltage=0` 只读），
  `CONFIG_CHARGER_QCOM_SMB2` 仍未设置，`CONFIG_QCOM_SPMI_ADC5=y`。
- 阶段 2 镜像（当前 subsystems18/#31）cmdline：`qcom_pm8150b_charger.init_hw=1
  qcom_pm8150b_charger.stock_policy=1`，启用 stock 策略写路径；参数逐项来自本机 DTBO
  （docs/charging.md）：stock 30 W profile FCC 5.8 A、FV 4.48 V、JEITA 1.92/5.8/1.92 A、
  step 6.4 A、ICL 3.0 A、sink PDO 5V/3A+9V/3A+12V/2.25A、adapter-allow 跟随 9V/12V。
- **仍禁止**：`set_float_voltage=1`（FV 公式是错误 PMI8998 尺度）；写 9.2 A（45 W 需
  2× SMB1396 泵，未移植）；在没设 adapter-allow 的情况下协商 9V/12V（2026-12-22
  20:17 的重启最可能与此有关）；未核对来源的电压/电流。
