# Y700 (TB-9707F) 充电 / 快充 / 充电显示：原厂证据与安全计划

> 最高原则见 [docs/safety.md](safety.md)。**本页所有数值以本机原厂 DTBO 为唯一权威来源**；
> 没核对的数值不写入驱动/DTS。页面中的“计划/待验证”在实机验证前不得当作已完成。

## 1. 硬件与当前 mainline 状态

- 主充电器：PM8150B 内部 **SMB5**（qpnp-smb5；PMIC 0x1000 块）。mainline 驱动候选：
  `drivers/power/supply/qcom_pm8150b_charger.c`（已做只读 gating：`init_hw=0`、
  `set_float_voltage=0`；但 usb-plugin IRQ 仍会调度 `status_change_work` 写 ICL，见 §4）。
- 快充泵：**2× SMB1396**（i2c15 @0x34 master / @0x35 slave，div2 charge pump，parallel
  input mode 1 / output mode 2，min-ilim 1.0 A）。mainline **没有** 对应驱动（vendor
  源码在 `y700-ref-lwz-kernel/drivers/power/supply/qcom/smb1390-charger-psy.c`，未移植）。
  45 W 档（PD PPS + charge pump）依赖它。
- 电量计：TI BQ27Z561（i2c15 @0x55），mainline `bq27xxx` 只读。`bq27xxx_battery.c`
  的 `POWER_SUPPLY_PROP_STATUS` 按电流符号报告 CHARGING/DISCHARGING/FULL
  （bq27z561 非 `BQ27XXX_O_ZERO` 路径，signed current）。
- 当前内核 config：`CONFIG_CHARGER_QCOM_PM8150B`、`CONFIG_CHARGER_QCOM_SMB2` 均未设置；
  `CONFIG_TYPEC_QCOM_PMIC=y` 在跑，负责 Type-C/PD。ABL 留下的 PM8150B 寄存器：
  FCC 2.0 A (0x1061=0x28)、FV 4.35 V (0x1070=0x4b)、ICL 1.5 A (0x1370=0x1e)、
  JEITA 0xdb、watchdog 关闭（Nioctris 只读实测，2026-10）。
- 用户提供的原厂充电器信息（元宝截图，2026-12-22，**未独立核实**）：一代 Y700 标称
  45 W，随盒 50 W 1A1C 双口充电器（USB-A + USB-C），PD 3.0 + QC 4.0，支持旁路充电；
  电池 6550 mAh。

## 2. 本机原厂 DTBO 证据（board-id 0x2010008 → `01.dts`）

来源：`downloads/ota361/extracted/dtbo.img` 解包（`work/vendor-dtbo-entries/01.dts`）。
已核对 `.418` 的 `dtbo.img`：13 个 overlay 的 SHA-256 与 `.361` 完全相同（只是顺序不同），
所以 `.361` 解出的 01.dts 也代表 `.418`。**`01.dts` 是 board-id `0x2010008` 的 overlay**。

### 2.1 `qcom,qpnp-smb5` 节点（`fragment@2` 内）

| DT 属性 | 值 | 说明 |
|---|---|---|
| `qcom,usb-icl-ua` | `0x2dc6c0` = **3,000,000 µA** | USB 输入限流上限 3 A |
| `qcom,thermal-mitigation` | 3.0 / 3.0 / 2.5 / 2.0 / 1.5 / 1.0 / 0.5 A | 热缓解 ICL 档位 |
| `qcom,charger-temp-max` | `0x320` = 80 °C | |
| `qcom,smb-temp-max` | `0x320` = 80 °C | |
| `qcom,step-charging-enable` | 有 | 阶梯充电（见 battery profile） |
| `qcom,sw-jeita-enable` | 有 | 软件 JEITA |
| `qcom,fcc-stepping-enable` | 有 | |
| `qcom,chg-term-current-ma` | `0xfffffbb4` = **−1100** | vendor 语义待查（不得猜写） |
| `qcom,auto-recharge-vbat-mv` | `0x10ea` = 4330 mV | |
| `qcom,float-option` | 2 | |
| `qcom,sec-charger-config` | 1 | 副充电器（SMB1396）配置 |
| `qcom,lpd-disable`、`qcom,disable-suspend-on-collapse` | 有 | |

### 2.2 `qcom,usb-pdphy@1700` 的 `qcom,default-sink-caps`

`<0x1388 0xbb8  0x2328 0xbb8  0x2ee0 0x8ca>` →

- 5 V / 3 A
- 9 V / 3 A
- 12 V / 2.25 A

（这是**默认 sink caps**；45 W 的 PPS 档位需要 charger 驱动 / 用户态再协商，DTBO 这里没有。）

### 2.3 battery profile（`qcom,alium_860_89032_0000_3600mah_averaged_masterslave_sep24th2018`）

| DT 属性 | 值（换算后） |
|---|---|
| `qcom,max-voltage-uv` | `0x445c00` = **4,480,000 µV**（4.48 V） |
| `qcom,fastchg-current-ma` | `0x2710` = **10,000 mA**（最大值；依赖 2× SMB1396） |
| `qcom,jeita-fcc-ranges` | 0–15 °C **1.92 A**；15–45 °C **9.2 A**；45–50 °C **1.92 A** |
| `qcom,jeita-fcc-ranges-30w` | 0–15 °C 1.92 A；15–45 °C **5.8 A**；45–50 °C 1.92 A |
| `qcom,jeita-fv-ranges` | 0–15 °C 4.48 V；15–45 °C **4.48 V**；45–50 °C **4.20 V** |
| `qcom,step-chg-ranges` | 3.30–4.20 V → 9.2 A；4.20–4.25 V → 9.2 A；4.25–4.48 V → **6.4 A** |
| `qcom,fg-cc-cv-threshold-mv` | `0x10f4` = 4340 mV（FG 判满） |
| `qcom,jeita-hard-thresholds` | `<0x58ce 0x1c1e>` = 22734 / 7198（ADC code） |
| `qcom,jeita-soft-thresholds` | `<0x4615 0x20b1>` = 17941 / 8369 |
| `qcom,jeita-soft-fcc-ua` | 1.92 A / 1.92 A |
| `qcom,jeita-soft-fv-uv` | 4.48 V / 4.20 V |

### 2.4 2× SMB1396（i2c15）

- @0x34 `qcom,smb1396-div2-cp-master`：`qcom,parallel-input-mode=<1>`、
  `qcom,parallel-output-mode=<2>`、`qcom,min-ilim-ua=<0xf4240>`（1.0 A）。
- @0x35 `qcom,smb1396-div2-cp-slave`：status ok。
- @0x36 `qcom,smb1398`：status disabled。

### 2.5 vendor 内核里与 stock 策略相关的代码（只读参考）

- `y700-ref-lwz-kernel/drivers/power/supply/qcom/lenovo-jeita.c`：Lenovo 自己的
  software JEITA（读 `qcom,jeita-fcc-ranges` / `qcom,jeita-fv-ranges` 和
  `qcom,jeita-fcc-ranges-hvdcp3` 等），用 votable 投票 FCC/FV；还有电池维护 FV
  （`EXFG_STEP*_FLOAT_VOLTAGE_MV` = 4490/4420/4380/4250 mV，见 smb5-lib.h）。
- `smb5-lib.c`：`smblib_usb_pd_adapter_allowance_override()` 写
  `USBIN_ADAPTER_ALLOW_OVERRIDE_REG`（0x344）：`FORCE_5V=0x01`、`FORCE_9V=0x02`、
  `FORCE_12V=0x04`、`CONTINUOUS=0x08`。协商到 9 V/12 V 后必须让 USBIN 允许相应电压，
  否则 PMIC 会报 USBIN_OV（Shio 实测）。
- `smb5-lib.c` / `battery.c`：parallel 充电（SMB5 + SMB1396）时，`main_fcc_max`
  由用户态设置，charge pump 分摊剩余 FCC；`main_fcc_max` 的 stock 值来自 Android
  userspace，**DTBO 里没有**，不能猜。

## 3. 事实与推论：为什么会重启（待日志确认）

- 2026-12-22 20:20 用户报告：正常 GNOME 中插入原厂充电器后突然重启。
- 当前 mainline 的 sink PDO 是 **5 V/3 A + 9 V/2 A + 12 V/1.5 A**（Shio DTS 原值，
  比 stock `default-sink-caps` 保守），TCPM 会与 PD 源协商到 9 V 或 12 V。
- 但 `CONFIG_CHARGER_QCOM_PM8150B`/`SMB2` 未设置 → 没有任何代码在协商后设置
  `USBIN_ADAPTER_ALLOW`（Shio 实测：不匹配时 `0x1310` 读到 USBIN_OV、停止充电）。
- 因此**假设 A**：高电压协商 + PMIC USBIN_OV（或由此触发的异常）导致重启。
  其它假设（待 `journalctl -b -1` / pstore / dmesg 排除）：
  - **B**：dwc3 从 host 切到 device（此前从未进入 device 模式）时内核 oops；
  - **C**：电池电量过低/电压跌落，与插充电器时间巧合；
  - **D**：其它（PMIC 保护、TCPM 状态机、redriver 等）。
- 在拿到上一次 boot 的日志前**不能下结论**，也不能把“拔掉充电器就好了”当成修复。

## 4. 现有 `qcom_pm8150b_charger.c` 的安全审计（未启用，config 中未设置）

之前为只读安全加的 gating（`init_hw`、`set_float_voltage` 默认 false）**不完整**：

1. `smb5_handle_usb_plugin()` 无条件
   `schedule_delayed_work(&chip->status_change_work, 1500 ms)`；`status_change_work`
   最后会调用 `smb5_set_current_limit()` → **写 `USBIN_CURRENT_LIMIT_CFG`**。
   即 `init_hw=0` 时插入充电器仍会写 ICL。
2. `smb5_handle_wdog_bark()` 会写 `BARK_BITE_WDOG_PET`（看门狗已由 ABL 关闭）。
3. `POWER_SUPPLY_PROP_CURRENT_MAX` 可被用户态写 → 直接写 ICL（`smb5_set_property`）。
4. `set_float_voltage` 的 FV 公式仍是 PMI8998 的 `(uv-3487500)/7500+1`（**错误**，
   对 PM8150B 会写成 ~4.93 V）。**绝不能打开**，必须先改成
   `(uv-3600000)/10000`（3600 mV + 10 mV/step，PM8150B 尺度；Nioctris 实测 0x4b=4.35 V）。
5. 驱动没有 FCC / JEITA / step charging / PDO 协商后的 adapter-allow 逻辑。

结论：启用前必须先把它改成“真正只读”（或把写路径完整审计并实现 stock 策略）。

## 5. 分阶段安全计划

### 阶段 0（现在）：恢复访问、取证
- 拔掉原厂充电器；Orange 警告屏短按电源键；进入系统后接回 USB hub / WiFi。
- 读 `journalctl -b -1`（崩溃那次）、`journalctl --list-boots`、`/sys/fs/pstore`、
  `dmesg` 的 typec/PD/charger 行、`/sys/class/power_supply/*` 的
  capacity/voltage_now/current_now/status（确认是否电量耗尽）。

### 阶段 1（安全止血 + 充电显示）
- **先把 DTS sink PDO 改回 5 V only**（Nioctris 的做法），在 charger 写路径未完成前
  不再协商 9 V/12 V。
- 把 `qcom_pm8150b_charger.c` 改成真正只读（不调度 ICL work、不 pet wdog、
  `CURRENT_MAX` 不可写），启用它 → 注册 `pm8150b-charger` power_supply，供 UPower
  显示充电状态；bq27xxx 继续报容量/电流。
- 实机确认：GNOME 电池图标显示“充电中/已充满/未充电”，百分比正确；ABL 的
  FCC 2.0 A / FV 4.35 V / ICL 1.5 A 不变；插拔充电器不再重启。

### 阶段 2（快充：与 stock 一致的安全子集）
- 实现 PM8150B SMB5 写路径（可基于现有 qcom_pm8150b_charger.c 或修复后的 qcom_smbx
  SMB5 补丁），全部数值来自 §2：
  - FV 4.48 V（JEITA 45–50 °C → 4.20 V）；
  - step charging：4.25–4.48 V 降到 6.4 A；JEITA 低温/高温 1.92 A；
  - ICL ≤ 3.0 A（`qcom,usb-icl-ua`），并受 PD 源 CURRENT_MAX 限制；
  - PD sink PDO 恢复 stock 的 5 V/3 A + 9 V/3 A + 12 V/2.25 A；
  - 协商到 9 V/12 V 后设置 `USBIN_ADAPTER_ALLOW`（0x02/0x04），否则 USBIN_OV。
- **没有 SMB1396 charge pump 时不得把 FCC 设成 stock 的 9.2 A / 6.4 A**：
  那些值假设 2× SMB1396 并联分流。必须先把 FCC 限制在“仅 PM8150B 主充电器”
  可安全承受的值，并且**该值需要额外证据**（datasheet / stock main_fcc_max / 实测）
  才能写。未确定前保持 ABL 的 FCC 2.0 A（或只启用只读）。
- 45 W PPS 快充（SMB1396 div2 pump master/slave）需要移植 vendor
  `smb1390-charger-psy.c` 并按本机 DTBO 的 parallel mode / min-ilim 核对；在完成
  前不宣称 45 W，也不向 PD 源请求 PPS。

### 阶段 3（验证与文档）
- 每次改动记录：来源（DTBO 行号）、寄存器地址、旧值/新值、读回值、实测温度/电流。
- 安全护栏：若 VBAT > 4.40 V（除已核对的 4.48 V 档）、T > 45 °C、充电电流异常，
  立即停充（先做只读监测，再决定是否自动停充）。

## 6. 已实现（离线构建，待实机验证）

- `patches/0051`（阶段 1，`subsystems13`，#24）：DTS sink PDO 5 V only；`qcom_pm8150b_charger.c`
  真正只读（不写 ICL、不 pet 看门狗、`CURRENT_MAX` 不可写）；SMB5 状态枚举修正。
  `CONFIG_CHARGER_QCOM_PM8150B=y`（`init_hw=0`、`set_float_voltage=0` 默认）。
- `patches/0052`（阶段 2，`subsystems14`，#26）：`stock_policy=1` 时的 2 s 周期策略，
  数值全部来自本页 §2：
  - JEITA FCC（`jeita-fcc-ranges-30w`）：0–15 °C 1.92 A、15–45 °C **5.8 A**、
    45–50 °C 1.92 A；超出 0–50 °C 停充（清 `CHARGING_ENABLE_CMD`），回范围恢复。
  - JEITA FV：0–45 °C 4.48 V、45–50 °C 4.20 V。
  - step charging：VBAT ≥ 4.25 V 时 FCC ≤ 6.4 A（30 W profile 下已被 5.8 A 覆盖）。
  - ICL = min(3.0 A, tcpm-source-psy CURRENT_MAX)；写 `USBIN_ADAPTER_ALLOW_CFG` 0x360：
    12 V → 0x04、9 V → 0x02、5 V → 0x00。
  - `init_hw=1` 时 init seq 清 `APSD_START_ON_CC`、清 HVDCP 自主/认证位（只留 BC1.2
    source detect）、AICL rerun 12 s、清 USBIN suspend、开充电、关 watchdog。
  - DTS sink PDO 恢复 stock `default-sink-caps`（5V/3A + 9V/3A + 12V/2.25A）。
  - 使能方式：cmdline `qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1`
    （`scripts/pack_boot.py` 支持 `Y700_CMDLINE_EXTRA`）。不带参数时仍是只读。
- **尚未实机验证**；45 W（PPS + SMB1396）未实现。下一步见 §5。

## 7. 固定充电挡位对照表（原厂 vs 当前 mainline，2026-12-23）

### 7.1 PD 固定 PDO（sink）—— 逐项相同，没有缺失

| # | 电压 | 电流 | 功率 | 原厂 `qcom,default-sink-caps`（DTBO 01.dts） | 现在 DTS `sink-pdos` | 实机验证 |
|---|---|---|---|---|---|---|
| 1 | 5 V | 3 A | 15 W | ✅（首 PDO flags: dual_role_power, usb_communication_capable, dual_role_data） | ✅ 同（`PDO_FIXED_DUAL_ROLE｜PDO_FIXED_USB_COMM｜PDO_FIXED_DATA_SWAP`） | 阶段 1（5V-only 镜像）实测 5V/3A |
| 2 | 9 V | 3 A | 27 W | ✅ | ✅ | 阶段 2 实测协商 9V/3A（#29–#31） |
| 3 | 12 V | 2.25 A | 27 W | ✅ | ✅ | **2026-12-29 外接显示器实测**：PD 12 V/2.25 A，见 §12 |
| — | 15 V | — | — | ❌ | ❌ | 原厂也没有 |
| — | 20 V | — | — | ❌ | ❌ | 原厂也没有 |

来源：原厂 DTBO `qcom,usb-pdphy@1700` 的 `qcom,default-sink-caps = <0x1388 0xbb8 0x2328 0xbb8 0x2ee0 0x8ca>`；
vendor `drivers/usb/pd/policy_engine.c` 只读这一条属性（没有运行时再改 sink caps），首 PDO 补
`dual_role_power/usb_communication_capable/dual_role_data` 三个 flag。当前 DTS 见
`kernel/dts/sm8250-lenovo-tb9707f.dtsi` 的 `sink-pdos`（Stage 2 起）。**固定 PD 档 3/3 一致。**

### 7.2 非 PD 的固定模式（补充，来源为 vendor 代码默认值，非 DTBO）

| 模式 | 固定档 | 原厂 | 当前 mainline |
|---|---|---|---|
| BC1.2 SDP | 5 V / 0.5 A | ✅ `SDP_CURRENT_UA=0.5A` | 驱动能识别 SDP；`stock_policy` 下 ICL = min(3A, tcpm 上报)，非 stock 的 0.5A 分档 |
| BC1.2 CDP | 5 V / 1.5 A | ✅ `CDP_CURRENT_UA=1.5A` | 驱动能识别 CDP；ICL 同上 |
| BC1.2 DCP | 5 V / 3 A | ✅ `DCP_CURRENT_UA=3A` | 已实测 `usb_type=DCP`；ICL 同上 |
| QC2.0 / HVDCP 固定档 | 5 / 9 / 12 / 20 V | ✅ 固件默认启用 HVDCP（DTBO 未设 `qcom,hvdcp-disable`；`hvdcp2/3-max-icl-ua` 默认 3A；PD 失败时回退） | ❌ init 清 HVDCP 位（只走 PD）；**这是当前相对原厂缺失的固定模式** |
| QC3.0（可编程） | 3.6–20 V / 200 mV | ✅ | ❌（按要求不计） |
| PD PPS（可编程） | 3.3–11 V / 20 mV | ✅ | ❌（未实现） |

- 原厂 45W 标称来自 PPS + 2× SMB1396，不是靠更高的固定 PDO。
- 原厂 `default-sink-caps` 只有这 3 个固定 PDO；没有 15V/20V 固定档。

## 8. 2026-12-23：BC1.2 三档 ICL 补齐（patch 0055，#32/subsystems19）

- 之前 `stock_policy` 只按 tcpm CURRENT_MAX 设 ICL；非 PD 时 tcpm 对 Rp default 报 0
  （qcom-pmic-typec 没实现 get_current_limit），policy 会退回 3 A（对 SDP 超限）。
- 现按 vendor `smb5-lib.c` 的 stock 逻辑：typec_ua>0（PD 合约或 Rp 1.5A/3A）→
  `min(3A, typec_ua)`；typec_ua==0（Rp default）→ APSD 结果：**SDP 0.5A、CDP 1.5A、
  DCP 3A**（`default_icl_ua` = `qcom,usb-icl-ua` 3A），未知 → 0.5A 保守。
- 旧驱动常量也改成 stock 值：`SDP_CURRENT_UA 500000`、`CDP_CURRENT_UA 1500000`、
  `DCP_CURRENT_UA 3000000`。
- 实机：PD 9V/3A 回归正常（#32）。BC1.2 SDP/CDP/DCP 三档 ICL 尚未用非 PD 源实测。


## 9. 2026-12-23：HC ICL mode（patch 0056，#33/subsystems20）

- 接 PC 的 USB-C 口（CC Rp=3A、BC1.2 SDP）：policy 写了 0x1370=3A，但 PMIC 的
  ICL 状态寄存器 0x1106/1107/1108 读 0x12=0.9A（HW auto 按 SDP USB3 900mA 限）。
- 补丁：policy 首次运行时置 `USBIN_LOAD_CFG.ICL_OVERRIDE_AFTER_APSD=1`
  （0x1365 0xa5→0xb5），保持 USBIN_MODE_CHG=1、CMD_ICL_OVERRIDE=0（vendor
  `SW_OVERRIDE_HC_MODE`）；之后 0x1370 的 ICL 在 APSD 后生效。
- 实测：dmesg `HC ICL mode (ICL_OVERRIDE_AFTER_APSD=1)`；0x1106=0x3c（3A），
  0x1107/0x1108=0x1f（AICL 稳定 1.55A，5V 被拉到 ~4.74V 自动降流）；0x1370=0x3c；
  0x1310=0x10；电池 Charging +0.236A、100%、4.479V。比之前 0.9A 有提高。
- 未验证：CDP/DCP 源实测；SDP Rp default 时是否需 SW_OVERRIDE_USB51_MODE。

## 10. 2026-12-23：第三方非 PD 12V 充电器（安全拒绝）

- 现象：插入某第三方充电器后 `pm8150b-charger` 为 `Not charging`、`online=1`，
  `usb_type` 初始 Unknown，重插后 APSD 结果为 DCP；电池仍在放电（约 −0.8A）。
- Type-C partner：`supports_usb_power_delivery=no`、`power_operation_mode=1.5A`，
  `power_role=source [sink]`；tcpm 的 `voltage_now=5V` 并不代表 PMIC 输入实际电压。
- PM8150B 寄存器（regmap 0-02，基址 0x1000）：`0x1006=0x47`（DISABLE_CHARGE、
  ZERO_CHARGE_CURRENT）、`0x1007=0x08`、`0x1310=0x18`（USBIN_PLUGIN + **USBIN_OV**）、
  `0x1360=0x00`（USBIN_ADAPTER_ALLOW=5V）、`0x1370=0x1e`（ICL=1.5A）。
  PM8150B ADC 的 `in_voltage_usb_in_v_div_16_input≈12,111,072 µV`（约 **12.1V**）。
- 结论：充电器不是 PD 源，却输出约 12V；PMIC 的 USBIN 过压保护正确禁止充电。
  不能将 `USBIN_ADAPTER_ALLOW` 改为 12V（没有 PD 合约，不安全），也不能绕过 USBIN_OV。
  应使用标准 5V USB-C 或支持 PD 的充电器；原厂 PD 充电器已验证 9V/3A。
- 调试时曾 unbind 再 bind 充电驱动以尝试重跑 init；bind 因 wake IRQ 已存在返回
  -EEXIST，随后重启恢复。此操作未改善充电，不应作为常规手段。

## 11. 2026-12-23 18:00：原厂充电器已插但不涨电（AICL 滞留，重启恢复）

- 用户报告插原厂充电器但不显示充电（相机对焦最终修复后）。只读检查：
  - `bq27z561-0`: `Discharging`, `current_now≈-2.1..-2.35 A`, `voltage≈3.71 V`,
    `capacity 30%`；`pm8150b-charger`: `online=1`, `status=Charging`, `9.01 V`；
    `tcpm-...`: PD 9 V/3 A (`CURRENT_MAX=3000000`)。
  - PM8150B regmap (`0-02`, 基址0x1000) 关键值：`1006=03` FULLON_CHARGE、
    `1042=01` 充电使能、`1310=10` USBIN_PLUGIN、`1340=00` 无 USBIN suspend、
    `1360=02` 9V allow、`1365=b5` HC mode、`1370=3c` programmed ICL 3A、
    `1106=3c` ICL_STATUS 3A；但 **`1108=0a` AICL_STATUS=500 mA**。
    实际输入电流几乎为0，因此电池在放电。无充电错误级 dmesg。
  - 这次没有改任何充电寄存器或 PDO，也没有 unbind 驱动；相机提交不包含充电/
    PMIC 改动，不能据此判断硬件损坏。
- **恢复**：`sync; reboot` 后 charger `status=Charging,current_max=3000000`；
  battery `status=Charging, current_now≈+4.0..4.3 A, voltage 3.92..3.95 V,
  capacity 28→32→38%`（约 7 分钟观察）。之后用最终 camera14 #58 镜像重刷重启，
  仍保持 Charging，电量继续上升。说明该次是 AICL 状态滞留（之前在 12V 非 PD
  充电器/长时间插拔下也出现过类似状态），重新初始化即可恢复；不是相机固件损坏。
- 复发处置：先换原厂 PD 充电器+原厂线，若 charger online 且合约9V但 AICL 仍
  500mA、battery current 为负，**重启恢复**；不要通过修改 FV/FCC/ICL 绕过。

## 12. 2026-12-29：外接显示器作为 PD source 实测 12 V/2.25 A

- 现场：USB-C 外接显示器连接，`card0-DP-1` connected/enabled/On，同时
  `port0` 为 `data_role=[host] device`、`power_role=source [sink]`（本机数据 host、
  电源 sink，正是 DP Alt Mode 下由显示器反向供电的角色组合）。
- `tcpm-source-psy` 报 `voltage_now=12000000`、`current_max=2250000`、
  `usb_type` 含 PD；`pm8150b-charger` online=1/status=Charging；
  `bq27z561` status=Charging。12:48:11→12:53:54 的只读采样：
  capacity **72%→79%**，`charge_now` 约 4.839 Ah（`charge_full` 约 6.073 Ah），
  `current_now` +3.856 A→+4.069 A，电池 4.267→4.339 V、30.3→33.9 °C。
- 12:34:55 热插时 dmesg：`stock-policy: adapter_allow=0x04 (vbus=12000000 uV)`，
  `icl register ... != 2250000 uA, re-asserting`，`icl=2250000 uA`。12:34:57
  曾短暂变成 5 V/0.5 A，12:34:58 恢复 12 V/2.25 A，之后合约稳定。
- 结论：能充电的直接原因是显示器按 PD 提供 12 V/2.25 A，且当前内核的 stock policy
  根据 TCPM 合约把 `USBIN_ADAPTER_ALLOW` 置为 12 V、ICL 限为 2.25 A。此前只有
  9 V/3 A 的原厂充电器实测；无 adapter-allow 时 12 V 合约会被 PMIC 的 USBIN_OV
  拒绝，这与 2026-12-22 的阶段 1/2 记录一致。旧时连同一显示器的日志未保留，
  所以不能把历史“不充→充”当作已做单变量 A/B 的结论。
- 遗留异常（未阻断功能）：attach/re-discovery 时可见
  `typec_displayport port0-partner.0: probe with driver typec_displayport failed with error -71`，
  并有 xHCI 重新注册/role 抖动。没有观察到持续的 charger error 或掉充；不要为了
  这些日志改 12 V/ICL/FCC 等参数。

## 13. 2026-12-29：热插后 AICL 状态机卡住与 RESTART_AICL 修复

- **现象**：标准 PD 充电器热插后 TCPM 已协商 9 V/3 A，PM8150B 已写
  `adapter_allow=0x02`、`ICL=3 A`、充电使能=1，但输入电流≈0、电量计 Discharging；
  `pm8150b-charger` 的 `current_max`（读 AICL_STATUS）为 0.9 A。用户插拔多次可恢复，
  重启也恢复。这不是 PD/充电器未识别，也不是 `USBIN_OV`。
- **失败现场寄存器**（`work/diag-20261229/` 的只读诊断模块，未进正式内核）：
  `0x370=0x3c`（编程 ICL 3 A）、`0x360=0x02`（9 V allow）、`0x340=0x00`
  （USBIN 未 suspend）、`0x10b=0x95`、`0x042=0x01`、`0x380=0xfc` 都与正常 boot
  一致；差异是 **`0x107 ICL_STATUS=0x00`、`0x108 AICL_STATUS=0x12`（0.9 A）**。
  正常充电时两者均为 `0x3c`。按 vendor `smb5-lib.c` 的
  `smblib_run_aicl()`：`AICL_CMD=1`（RERUN）等待 12 s 无效；`AICL_CMD=2`
  （RESTART）3 s 内恢复 0x3c/0x3c，电池重新 Charging +2.04 A。
- **根因**：快速 USB-C 重插会让 PM8150B 的有效 ICL/AICL 状态锁住；现有 Y700
  stock policy 只启用 AICL periodic rerun，没有在 `usbin-plugin`/PD 合约更新后
  发 vendor 定义的 `AICL_CMD.RESTART_AICL`，所以直到再次插拔/重启才重新初始化。
  第一版仅在 ICL 值变化时 restart 的候选仍在“第三次快速重插、ICL 值未变”时复现
  （`0x107=0x00 / 0x108=0x3c`），故 v2 必须在每次 replug IRQ、adapter-allow 变化
  或 ICL 变化后 restart。
- **修复**：补丁 `0094-power-supply-pm8150b-restart-AICL-after-PD-contract-updates.patch`
  （WSL commit `729af9bf0bc4`）在 `smb5_handle_usb_plugin()` 置
  `policy_replug`，在 policy 完成 PD 合约/allow/ICL 更新后且 `typec_ua>0` 时写
  `AICL_CMD.RESTART_AICL`（`chip->base + 0x644`，bit1）。**不改 FV/FCC/ICL 数值、
  PDO、USBIN allow 值或 AICL 运行时限流策略**；仅重新启动厂商状态机。
- **验证**：v2 先作为候选 boot
  `artifacts/boot/boot-y700-7.3.11-r10-aicl.img`（SHA256 `b116a036...f327f0dd`，
  32,698,368 B；仅写 boot_a 并回读验证）验证；用户连续拔插标准 PD 充电器 **15 次**，
  全部恢复充电；watch 日志 15 次 offline→online，dmesg 21 次
  `AICL restarted after ICL/contract update`，无 `restart failed`/charger err。
  最后电量 99%，Full/Not charging 为满电终止。0094 随后正式纳入 **r11**：
  `artifacts/boot/boot-y700-7.3.11-r11.img`，32,702,464 B，SHA256
  `a069eb7e7fe57e105a16faa0486c25ff99f57b88c3cfa8b4cc60732807751daa`；
  r11 上用户插标准充电器实测 Charging +2.906 A，PMIC 输入 0.457 A、AICL/ICL 3 A，
  dmesg `AICL restarted after ICL/contract update`，无 charger err/warn。
