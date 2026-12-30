# 上游补丁人工审核与本地吸收（2026-12-30）

本文件记录对 2026-12-30 晚跟踪到的上游候选补丁的人工审核结果。**只做本地吸收与测试，不向上游发送任何邮件或补丁。**

## 审核范围

- mainline `master` `f69035c81d74`（2026-12-30，7.5-rc1 merge window）
- linux-next `next-20261229`（`7fb701e686ca`）
- lore 上截至 2026-12-30 的 iris、typec、audio、bluetooth、power 相关线程
- 本地 Y700 7.3.11 r12 树（基线 `729af9bf0bc4`）

## 通过并已吸收的补丁（测试分支 `upstream-20261230-test`）

1. `ASoC: qcom: sm8250: Limit RX digital gain to 0 dB`（上游 `55df18877471`）
   - 将 RX0/1/2 数字音量上限限制为 0 dB（84），避免 PipeWire/PulseAudio
     满音量映射到 +40 dB 造成削波。改动小，已进 mainline，低风险。
2. `ASoC: qcom: qdsp6: Fix device node leaks when parsing iommus phandle`
   （上游 `2b6e81a4d50a`）
   - q6asm/q6apm/q6usb 解析 iommus phandle 后补 `of_node_put()`。已适配本地树。
3. `Bluetooth: hci_qca: Cancel memdump work items in qca_close()`
   （上游 `691e6bfc2ecd`）
   - 关闭时先取消 `ctrl_memdump_evt` / `ctrl_memdump_timeout`，避免 workqueue
     释放后的 use-after-free。QCA6390 同样适用。
4. `power: supply: bq27xxx: Recheck the status after an external power change`
   （上游 `13322da1b24e`）
   - 插拔充电器后最多复查 5 次状态，改善电量/充电状态滞后。
5. `power: supply: bq27xxx: Don't report missing battery properties as invalid`
   （上游 `376589960dd9`）
   - 缺失的 design capacity/energy 属性不再误报 invalid。
6. `usb: typec: qcom-pmic-typec: wait for CC debounce in get_cc()`
   （Vladislav Poplavskiy v6 1/6）
   - 等待 PM8150B 硬件 CC debounce，未完成时返回 `-EBUSY` 或按状态机判断断开。
7. `usb: typec: qcom-pmic-typec: drop the software CC debounce`
   （Vladislav v6 2/6）
   - 移除 2 ms 软件防抖/delayed work，改用硬件 `TYPEC_DEBOUNCE_DONE`。
8. `usb: typec: qcom-pmic-typec: start the PD PHY before the port`
   （Vladislav v6 5/6）
   - probe 时先启动 PD PHY 再使能 port IRQ，避免 TCPM 提前调用 `set_pd_rx()`。
9. `dt-bindings: usb: qcom,pmic-typec: document wakeup-source property`
   （Rakesh Kota v2 1/2）
10. `usb: typec: qcom-pmic-typec: support waking system from USB events`
    （Rakesh Kota v2 2/2）
    - 支持 `wakeup-source`，s2idle 下 VBUS/插拔事件可唤醒。
11. `arm64: dts: qcom: sm8250-lenovo-tb9707f: mark Type-C port as wakeup source`
    - 本地 Y700 DTS 给 `&pm8150b_typec` 增加 `wakeup-source`，使第 10 项生效。

## 审核未吸收 / 延后的补丁及原因

- `ASoC: qcom: sm8250: support 32-bit MI2S slots`（`a31ce44872ab`）：
  上游方案需要 `dai-tdm-slot-width = <32>` 并会恢复 48 kHz/S16_LE fixup；
  与本地补丁 0042（IBIT vote、jack、CS35L45 slot width、放开采样率）冲突，
  需要单独重构音频链路，不能一次性合并。
- `ASoC: qcom: q6asm: fix 24-bit PCM level via media format V4/V5`
  （`f29b683543cc`）：质量好，但会替换本地 0041 的 V3/container_bits 方案，
  并与 0065/0066 的 S32_LE/96 kHz 修改相邻；需单独音频回归，本轮不合并。
- q6asm 小修复 `4c15e549b7ad`、`54e89fab723d`、`222d04cf55bc`：人工核对
  本地树已经包含这些修复（压缩环边界检查、prepare 重置 queue_ptr、
  full ring position 回绕、map 时清 dsp_buf/hw_ptr），无需重复应用。
- hci_qca `45a25a1bfd26`、`eeca795cec6d`、`45e28b01e4d0`：人工核对本地树
  已经包含（qca_memdump 置 NULL、debugfs ibs 清理、qca_port_open/close 与
  serdev flush 保护），仅新增 `691e6bfc2ecd`。
- iris Gen1 系列：Dmitry Baryshkov v2 26-patch、Alexandre Rapaille v3 5-patch、
  Neil Armstrong 11-patch 互相重叠，且与本地 0036/0055 及 VA-API/EOS 改动
  冲突；需要以 next-20261229 为基线重建并做 SM8250 实机验证，本轮不合并。
- typec v6 3/6（`EXIT_SNK_BASED_ON_CC`）和 4/6（Hard Reset frame type）：
  本地补丁 0047/0048 已覆盖并已在 Y700 验证；6/6（RX 关闭 PHY）与本地 0048
  的 RX restart 方案重叠，保留本地已验证逻辑，本轮不替换。
- `qcom-spmi-pmic` flat DT RFC v2 55-patch：DT/PMIC 大重构，尚未收敛，不吸收。
- cs35l45 上游新增 SYNC/ABPE/LDPM/NGATE 特性：非本轮缺陷修复，且与本地 0050
  重叠，暂不吸收。
- ath11k CVE-2026-139763 的 AHB CE 中断修复：Y700 使用 QCA6390 PCIe，不适用。
- linux-firmware 20261224 的 WCN6855 `amss.bin` 回归：Y700 使用 QCA6390，
  不直接受影响，但不要盲目更新 linux-firmware。

## 集中测试版本

- 分支：`upstream-20261230-test`（基于 `729af9bf0bc4`）
- 构建目录：`/home/river/y700/build-upstream-20261230`
- 产物目录：`/home/river/y700/upstream-20261230`
- 构建脚本：`work/upstream-v3/build_upstream_test.sh`
- 测试项：启动/显示/触摸/WiFi/BT 正常；RX_RX0/1/2 Digital Volume 最大值
  为 84（0 dB）；充电器插拔与 PD 协商；s2idle 下 Type-C VBUS/插拔唤醒；
  bq27xxx 状态及时更新；短 s2idle 循环及 dmesg 无新增 WARNING/BUG/Oops。
- 结果记录到 `docs/status.md`；本次按用户指令仅刷入 `boot_a`，不重启，等待用户
  指令后再做集中测试。

## 构建与刷写状态（2026-12-30 22:23）

- 构建成功，产物复制为 `artifacts/boot/test-upstream-20261230.img`：
  - 大小：32,776,192 B
  - SHA256：`0470b09206b6ed0f92b19865b91202d84c723bcfba7af9ac73a1a3d84d897035`
  - DTB SHA256：`8208db2062bc2e90343175d1f1c1f048ee976175d8f3ef8900a022ca44ed0341`
  - Image gz SHA256：`962d84495540e623c22ce2b4284312bfe1e9a53039a8d4c05447ace7930f79c4`
- 已仅向 `boot_a` 刷入并回读校验 SHA 与镜像一致；**未重启**。
- 设备当前仍运行正式 r12；重启与实机集中测试等待用户指令。
- 测试脚本：`work/upstream-v3/test-upstream-20261230.py`

## 实机集中测试结果（2026-12-30 22:47）

- 重启进入测试内核：`7.3.11-y700-r12 #1 SMP PREEMPT Wed Dec 30 22:23:18 CST 2026`；
  `boot_a` SHA256 回读为 `0470b092...`，与镜像一致。
- 启动状态：`systemctl --failed` 0 项；GDM active；DPMS On；brightness=1234；
  DSI-1 connected 1600x2560；触摸/笔输入设备存在。
- 吸收项验证：
  - RX_RX0/1/2 Digital Volume max=84（0 dB），生效；
  - 48 kHz/96 kHz S16_LE capture、96 kHz S32_LE capture、48 kHz S16_LE
    playback 均 rc=0；S24_3LE capture 不在当前格式列表，属已有行为；
  - WiFi wlp1s0 UP（ath11k QCA6390）；Bluetooth hci0 UP RUNNING；
  - 充电器 online=1，bq27z561 Charging；Type-C `power/wakeup=enabled`。
- 已知非本次引入：`typec_displayport ... -71`（接非 DP 充电器时已知）；
  `rtc-pm8xxx ... error -34` 无 `/dev/rtc0`，因此 `rtcwake` s2idle 循环未实际
  执行。dmesg 未见新增 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout。
- 测试日志：`work/upstream-v3/upstream-20261230-test.log`。

## RTC 回归修复（2026-12-30 23:25）

- r11/r12 的 `5483a4260ec5` 把 RTC offset cell 放到 PM8150 SDAM 的 0xa0；
  SDAM 实际 128 字节、nvmem 窗口仅 0x40..0x7f，`nvmem_cell_read()` 返回
  `-ERANGE`，导致 `rtc-pm8xxx` probe `-34`、无 `/dev/rtc0`。
- 测试分支 `upstream-20261230-test` 的 `1c36412ccd49` 将 cell 移到
  `rtc-offset@60`，并用 `hwclock -w` 初始化 offset。
- 同时修复 `typec_displayport -71` 日志：非 host 数据角色时 altmode probe 改为
  返回 `-ENODEV`，commit `3f7cf29618e2`。
- 新镜像 `artifacts/boot/test-upstream-20261230-rtc.img`，SHA256
  `6e289681a3c2233d8c254516b9e32f6f5bba9a673e3c900221081ac6cd5b9fe6`；
  已刷 `boot_a`。
- 验证（内核 `7.3.11-y700-r12 #2 ... 23:31:23 CST 2026`）：`/dev/rtc0` 注册；
  启动时间 `2026-12-30T15:32:07 UTC`；`hwclock -r` 正确；5 轮
  `rtcwake -m mem -s 5` 成功，`suspend_stats success=5 fail=0`；重启后 offset
  与时间保持；`typec_displayport` 错误消失。
