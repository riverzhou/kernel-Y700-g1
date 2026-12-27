# A 型 s2idle 全黑屏：实机验证计划（2026-12-27 晚）

> 用户 2026-12-27 20:59 全权授权实机试验并要求恢复自动执行。本计划只在 `boot_a` 上刷候选镜像；保留 #164 / `s2idleb1` 回滚；不写 slot b、dtbo、vbmeta、xbl/abl 等分区；不改电压/电流/时钟数值。
> 目标：用分阶段、可回退的单变量测试，确认“qcom-labibb 对 PM8150L AB/IBB 的 SWIRE_RDY/直接写语义错配 + rails_kept 保持 vddio/vdd 上电”这一根因候选，并验证 P1–P3 修复；P6 只作为独立错误路径硬化，不混入根因判定。

## 1. 当前基线

- 设备：Y700 TB-9707F，当前 #164 `s2idleb1`（`y700-7.3.10-s2idle-baseline`，tag `ac16bd316`），s2idle 可用。
- 进入测试时：`mem_sleep=[s2idle]`；boot 后 `suspend_stats success=0 fail=0`；背光 `bl_power=4`（灭）、DPMS Off；需要先由 loop 的 `unblank` 拉亮到 brightness=1/2047，保持 GNOME ScreenSaver inactive、CRTC/panel active。
- 历史 A 型率：同一 `adiag_loop_base.sh` 条件（RTC alarm 30s、brightness 1、8s post-resume、stop on NVT timeout/WDT）下，#164 50 轮 1 次 timeout；#172/#173/#174/#179 等多次在 cycle1–12 命中。粗略 2–4%/cycle，仅作对照，不替代本轮数据。
- 设备访问与刷机脚本只在本地 `work/` 使用，不在文档记录地址/用户名/密钥。

## 2. 测试矩阵（按优先级/顺序）

| 阶段 | 变体 | 目的 | 预计轮数 |
|---|---|---|---:|
| A | P1-only | 只解绑 `qcom-labibb`、fixed SWIRE AB/IBB；保留 `rails_kept` 和旧 off timing。验证“清 SWIRE_RDY/直接写 0xdc46”是否单独足以消除 A 型 | 150（命中即停） |
| B | P1+P2+P3 | 最终组合：fixed rails + 删除 rails_kept/恢复 vddio-vdd 循环 + vendor off timing。确认组合修复 | 150–200 |
| C | P1+P2（或 P1+P3） | 仅当 A/B 结果需要隔离 P2/P3 时做单变量对照 | 100–150 |
| D | P6（可选） | 在根因修复后验证 timeout 错误路径不再放大为 WDT；不混入 A 型根因判定 | 50–100 或定向 |

> 先做 A：P1-only 是最小、最低风险的单变量；若 150 轮无 A 型，再确认 P1+P2+P3 组合。若 P1-only 命中，则 P1 单独不足，转组合并隔离 P2/P3。
> P6 不是根因修复；只有在 P1–P3 验证通过后才考虑单独应用/测试。

## 3. 统一循环与判定

- 设备端脚本：使用现有 `adiag_loop_base.sh` 的同一逻辑（复制到 `/tmp/y700-a-test-loop.sh`）：
  - `MAX=150`（或阶段指定）、`ALARM=30`；
  - 背光 brightness=1/2047；unblank 使 `card0-DSI-1/dpms=On`；保持 GNOME ScreenSaver inactive；
  - 每轮设置 RTC +30s，`systemctl suspend`；等 `suspend_stats.success` 增加；sleep 8；
  - 用 `dmesg` 计数新增 `firmware not NORMAL_RUN` / `Recover for fw reset` / WDT（A-DIAG 计数在无诊断内核上恒 0，不作依赖）；命中即停止并保存 `/tmp/y700-adiag-dmesg.txt`、`/tmp/y700-adiag-loop.copy`。
- A 型终点（任一）：
  - `nvt_check_fw_reset_state ... error` / `firmware not NORMAL_RUN`；
  - `Unknown pen format id 0xFE/0xBE` 后 `Recover for fw reset` / WDT；
  - `WDT all-0xFD/0xFE frame; reloading firmware`。
- 通过标准：阶段达到预定轮数且零 A 型；同时 `suspend_stats.fail=0`、DPMS On、无 WARNING/Call trace、无面板 init/IBB 错误。
- 统计说明：若基线率 2–4%/cycle，150 轮零事件对应“真实率仍≥2%”的概率约 5% 以下（规则 3 的 95% 上界约 2%）；200 轮更严格。命中一次即说明该变体仍有 A 型，不能判通过。

## 4. 阶段 A（P1-only）步骤

1. 构建 P1-only（WSL 分支 `y700-a-p1`，commit `3c4190855`；独立 `build-a-p1`）；已得到 Image SHA256 `17db44b8…`、DTB SHA256 `f48794d8…`；boot 镜像 `artifacts/boot/boot-y700-7.3.10-p1only.img` 32,804,864 B，SHA256 `b43b303c5acb49a4ebf3e5bf69a5c42296c7dc1c732a075927748aaf68987609`。
2. 刷机前：确认设备当前 #164、`boot_a` 大小 100,663,296 B、回滚镜像 `artifacts/boot/boot-y700-7.3.10-s2idleb1.img` 可用；只写 `boot_a`，回读 SHA，真实重启。
3. Boot 安全确认：
   - `uname -a` 新构建；dmesg 无 `qcom-lab-ibb-regulator`/`pmi8998-lab-ibb` probe，fixed `regulator-panel-lab/ibb` 存在；
   - 面板 init 成功、DPMS On、背光正常、无 `failed to initialize panel`/IBB timeout；观察是否出现 r4 类似花屏/黑屏；如异常立即停并回滚 #164。
4. 启动 `systemd-run --unit=y700-a-p1-run --collect /bin/bash /tmp/y700-a-test-loop.sh 150 30`（仅 boot_a 已刷，候选内核运行）。
5. 每约 5–10 分钟 SSH 检查 `/tmp/y700-adiag-loop.log` 最后行、`/tmp/y700-adiag-last`、`/tmp/y700-adiag-result`、`suspend_stats`；WiFi 在 s2idle 中可能不可达，属正常，等待恢复。
6. 命中或跑满：停 unit；取回 `/tmp/y700-adiag-loop.log`、`/tmp/y700-adiag-dmesg.txt`、`/tmp/y700-adiag-result` 到本地 `work/a-type-hw-p1/`；确认无残留 unit/诊断代码。若命中，分析 dmesg 是否仍是 A 型，再进入组合/隔离；若 150 轮通过，进入阶段 B。

### 4.1 阶段 A 实机结果（2026-12-27 21:13）

- P1-only 刷入后 boot 安全正常：fixed lab/ibb 存在、qcom-labibb 消失、DPMS On、无 WARNING/panel init 错误。
- cycle1/2 正常；**cycle3 命中 A 型 timeout**：`buf[1]=0xA1, event 0x66`、`firmware not NORMAL_RUN (ret=-1)`，`WDT=0`。loop 停止，日志取回 `work/a-type-hw-p1/`。
- **P1 单独不足**：SWIRE_RDY 直接写语义错配不是唯一因素；下一步用 P1+P2（恢复 vddio/vdd 循环、保留旧 off timing）隔离 P2。

### 4.2 阶段 B/C 实机结果（2026-12-27 21:25–21:33）

- **P1+P2+P3（最终组合）**：cycle15 命中 A0/event01，`firmware not NORMAL_RUN`，WDT=0；日志 `work/a-type-hw-p123/`。组合没有消除 A 型，且失败状态从 A1/0x66 变为 A0/0x01。
- **P1+P2（隔离 P2，无 P3）**：cycle10 命中 A0/event01，WDT=0；日志 `work/a-type-hw-p12/`。因此 P2（恢复 vddio/vdd 循环但缺少 vendor 的 KTZ8866 bias/hw_en 上下电）与 A0 相关；P3 不参与该失败。
- 下一步：等 **P1+P3**（fixed rails + vendor off timing，保留 rails_kept）结果，看 P3 是否改善原始 A1；并实现/测试 **P4（KTZ8866 lcd_set_bias/hw_en）**，验证“完整 vendor 电源循环（P1+P2+P4）”是否消除 A0/A1。

### 4.3 2026-12-28 00:xx 后：vendor resume/charger 方向与短周期

- vendor1（REK 放行 + charger HOST_CMD）长周期 150 轮通过，但 alarm +2s 短周期在 cycle40 命中 WDT；vendor2（A3+charger）短周期 cycle12 WDT；vendor3（REK→charger→A3→IRQ）短周期 cycle13 WDT；vendor4（REK→charger→A3→IRQ，无 A3 后重发）短周期 cycle68 A1 timeout。**没有候选通过短周期 75 轮，不能称修复。**
- baseline #164 用 alarm +2s 短周期对照时设备从约 01:17 起无法 SSH/无唤醒，疑似 RTC alarm 在 suspend 真正进入前被消费（测试 race），不一定是 A 型；设备需物理电源键恢复。
- **短周期改为 alarm +5s、sleep3（约 10s/轮）**，仍在用户要求的 6–10s/轮范围；长周期为 alarm +15s、sleep8（约 25s/轮）。两种都跑 75 轮。设备恢复后先重跑 baseline alarm5 对照，再测 vendor4/vendor1 alarm5 与 long15。

## 5. 阶段 B（P1+P2+P3 最终组合）

- 使用已构建的 WSL 分支 `y700-a-candidate`（commits `3c4190855` / `33d1dd639` / `3c6522e02`）Image/DTB；只写 boot_a、回读、重启、boot 安全确认（fixed rails + vddio/vdd 循环；无 panel init/IBB 错误）。
- 同条件循环 150–200 轮；通过标准同 §3。若通过，记录为候选修复的实机证据；若仍命中，保留现场，进入 P1+P2 / P1+P3 单变量隔离。
- 只有阶段 B 通过且无显示/触摸异常，才考虑 P6 单独测试和正式 patches/master 更新。

## 6. 回滚与停止条件

- 任一异常（boot 失败、花屏、黑屏不恢复、IBB/panel init 错误、WARNING/Call trace、电池异常、温度异常）立即停 loop，必要时按现有流程只写 boot_a 刷回 `boot-y700-7.3.10-s2idleb1.img`（#164），回读 SHA，真实重启确认 #164；不写 slot b。
- 测试期间保持电池 >30%；不进行充电参数实验；不改变电压/电流/时钟/亮度以外的硬件参数。
- 所有原始日志只放 `work/`（不提交 Git）；结论/失败/成功摘要写 `docs/status.md` 和本计划更新。
