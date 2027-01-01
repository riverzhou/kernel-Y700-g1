# Y700 维护补丁清单（Y700 r15.8，Linux 7.3.11）

当前正式维护版本：**Y700 r15.8**（tag `y700-7.3.11-r15.8`）。
内核：`7.3.11-y700-r15 #3`；WSL 源码分支/tag `y700-7.3.11-r15.8`，
commit `d651c8c3eb5927d2019405841b1c533b8a7f18c0`（父 `dccc9f0bb5a8` = r15 内核基线）。
正式配置：`kernel/config/y700-r15.config`（唯一正式配置，`CONFIG_LOCALVERSION="-y700-r15"`，
`CONFIG_NR_CPUS=8`，`# CONFIG_KALLSYMS_ALL is not set`，`CONFIG_SECURITY_LANDLOCK=y`）。
构建参数：`CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE=y`（O2）+ ThinLTO，并启用
`-march=armv8.2-a+fp16+dotprod+lse+rcpc -mno-outline-atomics`。
正式 boot：`artifacts/boot/boot-y700-7.3.11-r15.8.img`（31,510,528 B），SHA256
`0a8f817b41b9b18027c185c0a0860a427f1bd07994e0acfcd8c6ae96b1110181`；Image gz SHA256 `37b4f6c893e1056c57c99a7b15c7d781511ffd95b7aee38448726959ae362463`；DTB SHA256 `75e63c95acc54e89dab599bf24ae582aa8fb9d1a21cfa586a1e72cb9a08244aa`。
正式 cmdline 额外参数：
`qcom_pm8150b_charger.init_hw=1 qcom_pm8150b_charger.stock_policy=1 pcie_port_pm=force fw_devlink.sync_state=timeout`。

> 当前阶段只维护本地自用补丁，不再向任何上游邮件列表发送 patch、RFC、版本更新或
> 回复邮件。补丁保留原作者署名；由本项目新建或实质修改的补丁使用
> River Zhou <riverzhou2000@163.com>。详细历史与旧版审计见
> [`HISTORY.md`](HISTORY.md)；未应用/已撤回补丁见
> [`historical/README.md`](historical/README.md)。

## 目录与统计

- 当前有效补丁：**121 个 `.patch`**（`patches/*.patch`）。
  - `0001`–`0048`：ShioUmiusi 基础移植系列，46 个有效（`0019`/`0027` 已归档）。
  - `0049`–`0094`：Y700 本项目系列，35 个有效（`0070`–`0075`、`0091` 已归档；
    `0089a`/`0089b` 两个文件分别对应固件重载与 0xFE 复位）。
  - `0095`–`0119`：2026-12-30/2027-01-01 吸收的上游与社区补丁，25 个。
  - `0120`–`0130`：2027-01-01 深审 Shio 后吸收/适配的补丁，11 个。
  - `0131`–`0133`：2027-01-01 r15 dmesg/告警修复补丁，3 个。
  - `0134`：2027-01-01 r15.8 触摸 shutdown 深睡修复补丁，1 个。
- 历史归档：`patches/historical/`，9 个 `.patch`。
- 作者统计：River Zhou 47、ShioUmiusi 39、Jiekai He 21、Nioctris 4、其余上游作者 10。
- 用户态补丁仍在 `patches/userspace/`，不计入内核补丁数量。

## r13 重整记录

- **重导出为与最终 7.3.11 树一致**：
  - `0053` 从最终提交 `6265e9e1d6c6` 重导出；
  - `0057` 从最终提交 `b91ce40a9aa4` 重导出；
  - `0084` 从最终提交 `34d91c337cc6` 重导出；
  - `0089b` 从最终提交 `e678550553e3` 重导出。
  这些文件此前是 rebase 前或旧版本的导出，patch-id 与最终树不一致。
- **归档到 `historical/`**：`0019`（SMB5 写路径，未启用）、`0027`（上游已包含）、
  `0070`–`0071`（fastrpc sensors-PD 实验，已撤回）、`0072`–`0074`（历史失败实验）、
  `0075`（上游 7.3.11 已包含）、`0091`（r9 DRM display-only recovery，已被 0093
  双 DSI 命令广播取代并移除）。
- **保留**：`0092` 的重复 `set_drvdata` 与源文件 mode 清理仍在正式树中，因此继续作为
  有效补丁保留；`0091` 的 recovery 代码不在 r13 树中。
- 新增的 `0095`–`0119` 均按最终树提交直接 `git format-patch` 导出，包含原始作者、
  来源说明和本地适配说明；未改变原提交的 `From:`/`Signed-off-by:` 归属。
  其中 `0114`/`0115` 保留 ShioUmiusi 原始 header（原 patch 未带 `Signed-off-by`，
  未擅自补签）；其余 River 作者补丁均带 River Zhou 的 `Signed-off-by`。

## r15 dmesg/告警修复（0131–0133）

r15 对 r14 的完整 dmesg/journal 做了逐项审计，新增以下 3 个驱动修复；其余非致命项分类见
[docs/dmesg-boot-audit-2027-01-01.md](../docs/dmesg-boot-audit-2027-01-01.md)。

| Patch | Subject | Author |
|---|---|---|
| [0131](0131-drm-msm-dsi-quiet-expected-deferred-probe-while-waiting-for-PHY.patch) | drm/msm/dsi: quiet expected deferred probe while waiting for PHY | River Zhou <riverzhou2000@163.com> |
| [0132](0132-misc-fastrpc-set-DMA-mask-before-initializing-reserved-memory.patch) | misc: fastrpc: set DMA mask before initializing reserved memory | River Zhou <riverzhou2000@163.com> |
| [0133](0133-ASoC-lpass-rx-macro-sort-reg_defaults-before-registering-regmap.patch) | ASoC: lpass-rx-macro: sort reg_defaults before registering regmap | River Zhou <riverzhou2000@163.com> |

## r15.8 触摸 shutdown 修复（0134）

| Patch | Subject | Author |
|---|---|---|
| [0134](0134-input-touchscreen-nt36523-put-touch-IC-into-deep-sleep-on-shutdown.patch) | input: touchscreen: nt36523: put touch IC into deep sleep on shutdown | River Zhou <riverzhou2000@163.com> |

## r14 吸收 Shio 改进（0120–0130）

r14 对 ShioUmiusi/TB-9707F_Mainline 的 0001–0071 全部补丁做了 patch-id 与源码级复核，
吸收以下低风险/高价值修复；完整评估、未吸收项理由和 CPU ISA 实验见
[docs/shio-review-2027-01-01.md](../docs/shio-review-2027-01-01.md)。

| Patch | Subject | Author |
|---|---|---|
| [0120](0120-clk-qcom-camcc-sm8250-add-runtime-PM-and-keep-camera-GDSC-clock-on.patch) | clk: qcom: camcc-sm8250: add runtime PM and keep camera GDSC clock on | ShioUmiusi <i@seaslug.moe> |
| [0121](0121-arm64-dts-qcom-sm8250-lenovo-tb9707f-wire-GPU-DDR-bandwidth-votes.patch) | arm64: dts: qcom: sm8250-lenovo-tb9707f: wire GPU DDR bandwidth votes | River Zhou <riverzhou2000@163.com> |
| [0122](0122-media-iris-fix-Gen1-encoder-profile-level-timestamps-crop-and-controls.patch) | media: iris: fix Gen1 encoder profile/level, timestamps, crop and controls | River Zhou <riverzhou2000@163.com> |
| [0123](0123-ASoC-cs35l45-clear-preload-state-before-component-removal.patch) | ASoC: cs35l45: clear preload state before component removal | ShioUmiusi <i@seaslug.moe> |
| [0124](0124-soundwire-qcom-preserve-DT-IRQ-trigger-and-check-hclk.patch) | soundwire: qcom: preserve DT IRQ trigger and check hclk | ShioUmiusi <i@seaslug.moe> |
| [0125](0125-ASoC-qcom-qdsp6-fix-ADSP-readiness-and-AFE-vote-handle-race.patch) | ASoC: qcom: qdsp6: fix ADSP readiness and AFE vote handle race | ShioUmiusi <i@seaslug.moe> |
| [0126](0126-ASoC-qcom-q6asm-dai-roll-back-prepare-on-format-read-failure.patch) | ASoC: qcom: q6asm-dai: roll back prepare on format/read failure | ShioUmiusi <i@seaslug.moe> |
| [0127](0127-ASoC-qcom-q6afe-dai-stop-AFE-port-before-releasing-IBIT.patch) | ASoC: qcom: q6afe-dai: stop AFE port before releasing IBIT | ShioUmiusi <i@seaslug.moe> |
| [0128](0128-ASoC-qcom-sm8250-configure-all-codec-DAIs-and-clean-up-jack.patch) | ASoC: qcom: sm8250: configure all codec DAIs and clean up jack | ShioUmiusi <i@seaslug.moe> |
| [0129](0129-misc-fastrpc-keep-DMA-handle-and-device-reference-across-teardown.patch) | misc: fastrpc: keep DMA handle and device reference across teardown | ShioUmiusi <i@seaslug.moe> |
| [0130](0130-remoteproc-qcom_q6v5_pas-keep-mappings-on-shutdown-failure.patch) | remoteproc: qcom_q6v5_pas: keep mappings on shutdown failure | ShioUmiusi <i@seaslug.moe> |

其中 `0121` 补齐了已吸收 A650 BCM 补丁缺失的 GPU OPP/interconnect DTS 前提；
`0122` 修复 Gen1 Iris 编码器的 profile/level 越界、时间戳、crop、header/QP 控制；
其余为 Shio 0042/0044/0045/0050/0052/0059/0060/0071 的低风险子集。

## 本轮新增/吸收补丁（0095–0119）

| Patch | Subject | Author |
|---|---|---|
| [0095](0095-ASoC-qcom-sm8250-limit-RX-digital-gain-to-0-dB.patch) | ASoC: qcom: sm8250: Limit RX digital gain to 0 dB | Filippo Falezza <effeffe99@gmail.com> |
| [0096](0096-Bluetooth-hci_qca-cancel-memdump-work-items-in-qca_close.patch) | Bluetooth: hci_qca: Cancel memdump work items in qca_close() | Lee Jones <lee@kernel.org> |
| [0097](0097-power-supply-bq27xxx-recheck-status-after-external-power-change.patch) | power: supply: bq27xxx: Recheck the status after an external power change | Alexey Charkov <alchark@flipper.net> |
| [0098](0098-power-supply-bq27xxx-dont-report-missing-battery-properties-as-invalid.patch) | power: supply: bq27xxx: Don't report missing battery properties as invalid | Hex Lindqvist <hex@freenixos.com> |
| [0099](0099-ASoC-qcom-qdsp6-fix-device-node-leaks-when-parsing-iommus-phandle.patch) | ASoC: qcom: qdsp6: Fix device node leaks when parsing iommus phandle | River Zhou <riverzhou2000@163.com> |
| [0100](0100-usb-typec-qcom-pmic-typec-wait-for-CC-debounce-in-get_cc.patch) | usb: typec: qcom-pmic-typec: wait for CC debounce in get_cc() | Vladislav Poplavskiy <vladislav.poplavskiy2004@gmail.com> |
| [0101](0101-usb-typec-qcom-pmic-typec-drop-software-CC-debounce.patch) | usb: typec: qcom-pmic-typec: drop the software CC debounce | River Zhou <riverzhou2000@163.com> |
| [0102](0102-usb-typec-qcom-pmic-typec-start-PD-PHY-before-port.patch) | usb: typec: qcom-pmic-typec: start the PD PHY before the port | River Zhou <riverzhou2000@163.com> |
| [0103](0103-dt-bindings-usb-qcom-pmic-typec-document-wakeup-source.patch) | dt-bindings: usb: qcom,pmic-typec: document wakeup-source property | River Zhou <riverzhou2000@163.com> |
| [0104](0104-usb-typec-qcom-pmic-typec-support-waking-system-from-USB-events.patch) | usb: typec: qcom-pmic-typec: support waking system from USB events | River Zhou <riverzhou2000@163.com> |
| [0105](0105-arm64-dts-qcom-sm8250-lenovo-tb9707f-mark-Type-C-port-wakeup-source.patch) | arm64: dts: qcom: sm8250-lenovo-tb9707f: mark Type-C port as wakeup source | River Zhou <riverzhou2000@163.com> |
| [0106](0106-arm64-dts-qcom-sm8250-lenovo-tb9707f-fix-RTC-SDAM-offset.patch) | arm64: dts: qcom: sm8250-lenovo-tb9707f: fix RTC SDAM offset | River Zhou <riverzhou2000@163.com> |
| [0107](0107-usb-typec-altmodes-displayport-reject-non-DFP_U-match-quietly.patch) | usb: typec: altmodes: displayport: reject non-DFP_U match quietly | River Zhou <riverzhou2000@163.com> |
| [0108](0108-arm64-dts-qcom-sm8250-mark-CPU-DDR-interconnect-votes-active-only.patch) | arm64: dts: qcom: sm8250: mark CPU-DDR interconnect votes active-only | ShioUmiusi <i@seaslug.moe> |
| [0109](0109-scsi-ufs-ufs-qcom-enable-only-lane-clocks-in-lane-clock-APIs.patch) | scsi: ufs: ufs-qcom: Enable only lane clocks in lane clock APIs | Nitin Rawat <nitin.rawat@oss.qualcomm.com> |
| [0110](0110-drm-msm-a6xx-add-BCM-list-for-A650-so-GMU-votes-DDR-bandwidth.patch) | drm/msm/a6xx: add BCM list for A650 so the GMU votes DDR bandwidth | Nioctris <nioctris@gmail.com> |
| [0111](0111-firmware-qcom-scm-keep-VMIDs-ge-32-in-qcom_scm_assign_mem.patch) | firmware: qcom: scm: Keep VMIDs >= 32 in qcom_scm_assign_mem() | Ramon Jesus Miranda <ramonjesusmiranda@gmail.com> |
| [0112](0112-soc-qcom-pdr-send-synchronous-INDACK-before-UP-callbacks.patch) | soc: qcom: pdr: send synchronous INDACK before UP callbacks | ShioUmiusi <i@seaslug.moe> |
| [0113](0113-ASoC-codecs-wcd938x-symmetric-reset-pulse-MBHC-deinit-lock-CLSH-guard.patch) | ASoC: codecs: wcd938x: symmetric reset pulse, MBHC deinit lock, and CLSH guard | ShioUmiusi <i@seaslug.moe> |
| [0114](0114-ASoC-wcd938x-synchronize-slave-IRQ-dispatch-and-teardown.patch) | ASoC: wcd938x: synchronize slave IRQ dispatch and teardown | ShioUmiusi <i@seaslug.moe> |
| [0115](0115-media-iris-record-LAST-on-error-and-complete-pending-drain.patch) | media: iris: record LAST on error and complete pending drain | ShioUmiusi <i@seaslug.moe> |
| [0116](0116-usb-gadget-u_ether-wake-TX-on-RX-after-suspend.patch) | usb: gadget: u_ether: wake TX on RX after suspend | Nioctris <nioctris@gmail.com> |
| [0117](0117-misc-fastrpc-make-userspace-invoke-wait-freezable.patch) | misc: fastrpc: make userspace invoke wait freezable | ShioUmiusi <i@seaslug.moe> |
| [0118](0118-PCI-qcom-clear-hotplug-capability-for-D3cold-suspend.patch) | PCI: qcom: clear hotplug capability for D3cold suspend | Nioctris <nioctris@gmail.com> |
| [0119](0119-backlight-ktz8866-add-LCD-bias-regulator-for-panel-power-management.patch) | backlight: ktz8866: add LCD bias regulator for panel power management | Nioctris <nioctris@gmail.com> |

## 完整有效补丁表（0001–0048）

| Patch | Subject | Author |
|---|---|---|
| [0001](0001-arm64-dts-qcom-sm8250-drop-unit-addresses-from-memor.patch) | arm64: dts: qcom: sm8250: drop unit addresses from memory and soc | ShioUmiusi <i@seaslug.moe> |
| [0002](0002-arm64-dts-qcom-pm8150l-add-a-label-to-the-PMIC-node.patch) | arm64: dts: qcom: pm8150l: add a label to the PMIC node | ShioUmiusi <i@seaslug.moe> |
| [0003](0003-arm64-dts-qcom-build-the-Lenovo-Y700-device-tree.patch) | arm64: dts: qcom: build the Lenovo Y700 device tree | ShioUmiusi <i@seaslug.moe> |
| [0004](0004-arm64-use-a-device-tree-linked-into-the-image-on-the.patch) | arm64: use a device tree linked into the image on the Lenovo Y700 | ShioUmiusi <i@seaslug.moe> |
| [0005](0005-drm-msm-dsi-phy-7nm-program-the-lane-config-for-C-PH.patch) | drm/msm/dsi: phy 7nm: program the lane config for C-PHY and start the PLL | ShioUmiusi <i@seaslug.moe> |
| [0006](0006-clk-qcom-dispcc-sm8250-do-not-park-the-MDP-clock-sou.patch) | clk: qcom: dispcc-sm8250: do not park the MDP clock source at init | ShioUmiusi <i@seaslug.moe> |
| [0007](0007-drm-msm-dsi-do-not-gate-the-command-DMA-on-a-TE-sign.patch) | drm/msm/dsi: do not gate the command DMA on a TE signal nobody provides | ShioUmiusi <i@seaslug.moe> |
| [0008](0008-drm-msm-dsi-trigger-read-commands-on-the-link-that-i.patch) | drm/msm/dsi: trigger read commands on the link that issued them | ShioUmiusi <i@seaslug.moe> |
| [0009](0009-drm-msm-dsi-start-video-mode-after-the-panel-has-bee.patch) | drm/msm/dsi: start video mode after the panel has been initialised | ShioUmiusi <i@seaslug.moe> |
| [0010](0010-drm-msm-dsi-keep-the-video-engine-down-across-a-cont.patch) | drm/msm/dsi: keep the video engine down across a controller reset | ShioUmiusi <i@seaslug.moe> |
| [0011](0011-drm-panel-novatek-nt36523-match-the-documented-reset.patch) | drm/panel: novatek-nt36523: match the documented reset sequence | ShioUmiusi <i@seaslug.moe> |
| [0012](0012-drm-panel-novatek-nt36523-support-the-additional-sup.patch) | drm/panel: novatek-nt36523: support the additional supply rails | ShioUmiusi <i@seaslug.moe> |
| [0013](0013-drm-panel-novatek-nt36523-add-the-Lenovo-Legion-Y700.patch) | drm/panel: novatek-nt36523: add the Lenovo Legion Y700 panel | ShioUmiusi <i@seaslug.moe> |
| [0014](0014-drm-msm-restore-the-MDSS-core-reset-on-the-Lenovo-Y7.patch) | drm/msm: restore the MDSS core reset on the Lenovo Y700 | ShioUmiusi <i@seaslug.moe> |
| [0015](0015-tty-serial-add-an-early-console-for-the-Lenovo-Y700.patch) | tty: serial: add an early console for the Lenovo Y700 | ShioUmiusi <i@seaslug.moe> |
| [0016](0016-power-supply-add-a-PM8150B-charger-driver-for-the-Le.patch) | power: supply: add a PM8150B charger driver for the Lenovo Y700 | ShioUmiusi <i@seaslug.moe> |
| [0017](0017-input-touchscreen-add-the-Novatek-NT36523-SPI-driver.patch) | input: touchscreen: add the Novatek NT36523 SPI driver | ShioUmiusi <i@seaslug.moe> |
| [0018](0018-input-misc-add-the-Awinic-AW8697-haptic-driver.patch) | input: misc: add the Awinic AW8697 haptic driver | ShioUmiusi <i@seaslug.moe> |
| [0020](0020-usb-typec-mux-nb7vpq904m-fix-null-pointer-on-remove.patch) | usb: typec: mux: nb7vpq904m: fix NULL pointer on remove | Chaz Bailey <charles.s.bailey@gmail.com> |
| [0021](0021-usb-typec-mux-nb7vpq904m-stop-touching-chip-during-removal.patch) | usb: typec: mux: nb7vpq904m: stop touching the chip during removal | ShioUmiusi <i@seaslug.moe> |
| [0022](0022-usb-typec-mux-nb7vpq904m-probe-without-vcc-supply.patch) | usb: typec: mux: nb7vpq904m: probe without a described vcc supply | ShioUmiusi <i@seaslug.moe> |
| [0023](0023-dt-bindings-usb-onnn-nb7vpq904m-equalisation-properties.patch) | dt-bindings: usb: onnn,nb7vpq904m: document equalisation properties | ShioUmiusi <i@seaslug.moe> |
| [0024](0024-usb-typec-mux-nb7vpq904m-board-equalisation-settings.patch) | usb: typec: mux: nb7vpq904m: allow board specific equalisation settings | ShioUmiusi <i@seaslug.moe> |
| [0025](0025-usb-dwc3-disable-for-usb-role-none.patch) | usb: dwc3: disable for USB_ROLE_NONE | John Keeping <jkeeping@inmusicbrands.com> |
| [0026](0026-usb-typec-mux-nb7vpq904m-register-a-typec-mux.patch) | usb: typec: mux: nb7vpq904m: register a typec mux so mode changes reach the redriver | ShioUmiusi <i@seaslug.moe> |
| [0028](0028-drm-msm-dpu-start-only-the-master-INTF-timing-engine.patch) | drm/msm/dpu: start only the master INTF timing engine for C-PHY dual-DSI | Jiekai He <i@seaslug.moe> |
| [0029](0029-q6afe-cdc-dma-sample-rate-u32.patch) | ASoC: qcom: q6afe: widen cdc_dma_cfg.sample_rate to u32 | Jiekai He <i@seaslug.moe> |
| [0030](0030-q6adm-device-open-endpoint-id-2.patch) | ASoC: qcom: q6adm: mark endpoint_id_2 unused in device open | Jiekai He <i@seaslug.moe> |
| [0031](0031-input-touchscreen-nt36523-defer-hw-init-to-panel-enabled.patch) | input: touchscreen: nt36523: defer HW init to DRM panel_enabled | Jiekai He <i@seaslug.moe> |
| [0032](0032-ASoC-qcom-q6routing-handle-S24_3LE-in-routing_hw_params.patch) | ASoC: qcom: q6routing: handle S24_3LE in routing_hw_params() | Jiekai He <i@seaslug.moe> |
| [0033](0033-ASoC-qcom-common-set-ignore_pmdown_time-on-DPCM-frontends.patch) | ASoC: qcom: common: set ignore_pmdown_time on DPCM frontends | Jiekai He <i@seaslug.moe> |
| [0034](0034-ASoC-codecs-wcd-clsh-v2-track-active-states-as-bitmask-and-guard-v3.patch) | ASoC: codecs: wcd-clsh-v2: track active states as bitmask and guard v3 transitions | Jiekai He <i@seaslug.moe> |
| [0035](0035-ASoC-codecs-wcd938x-fix-wrong-RDAC-HD2-register-in-HPHL-DAC-POST_PMD.patch) | ASoC: codecs: wcd938x: fix wrong RDAC HD2 register in HPHL DAC POST_PMD | Jiekai He <i@seaslug.moe> |
| [0036](0036-media-iris-defer-CAPTURE-buffers-in-iris_vdec_qbuf-until-streaming.patch) | media: iris: defer CAPTURE buffers in iris_vdec_qbuf() until streaming | Jiekai He <i@seaslug.moe> |
| [0037](0037-drm-msm-dsi-phy-7nm-configure-slave-PHY-clock-divide.patch) | drm/msm/dsi/phy: 7nm: configure slave PHY clock dividers before PLL start | Jiekai He <i@seaslug.moe> |
| [0038](0038-drm-msm-dsi-configure-C-PHY-mode-before-enabling-DSI.patch) | drm/msm/dsi: configure C-PHY mode before enabling DSI controller | Jiekai He <i@seaslug.moe> |
| [0039](0039-drm-msm-dsi-toggle-7nm-PHY-resync-FIFO-before-panel-init.patch) | drm/msm/dsi: toggle 7nm PHY resync FIFO before panel init | Jiekai He <i@seaslug.moe> |
| [0040](0040-soundwire-qcom-follow-PCM-width-on-RX-keep-1-bit-PDM-on-TX.patch) | soundwire: qcom: follow PCM sample width on RX and keep 1-bit PDM on TX | Jiekai He <i@seaslug.moe> |
| [0041](0041-ASoC-qcom-q6asm-24-bit-format-block-and-containers.patch) | ASoC: qcom: q6asm: send V3 PCM format block and support 24/32-bit containers | Jiekai He <i@seaslug.moe> |
| [0042](0042-ASoC-qcom-MI2S-32-bit-slots-IBIT-vote-and-sm8250-jack.patch) | ASoC: qcom: SM8250 MI2S 32-bit slots, IBIT clock vote, jack DAIs, and CS35L45 slot width | Jiekai He <i@seaslug.moe> |
| [0043](0043-ASoC-qcom-qdsp6-set-drvdata-before-registering-clocks.patch) | ASoC: qcom: qdsp6: set drvdata before registering clocks in q6dsp_clock_dev_probe() | Jiekai He <i@seaslug.moe> |
| [0044](0044-ASoC-qcom-qdsp6-q6afe-handle-LPASS-vote-rsp-and-guard-NULL.patch) | ASoC: qcom: qdsp6: q6afe: handle LPASS vote/devote basic rsp and guard NULL drvdata | Jiekai He <i@seaslug.moe> |
| [0045](0045-ASoC-qcom-qdsp6-q6afe-dai-vote-LPASS-MACRO-and-DCODEC.patch) | ASoC: qcom: qdsp6: q6afe-dai: vote LPASS MACRO and DCODEC while MI2S IBIT is active | Jiekai He <i@seaslug.moe> |
| [0046](0046-usb-typec-mux-nb7vpq904m-disable-chip-during-system-suspend.patch) | usb: typec: nb7vpq904m: disable chip during system suspend | Jiekai He <i@seaslug.moe> |
| [0047](0047-usb-typec-qcom-pmic-typec-port-write-TYPEC_MODE_CFG-on-set_cc.patch) | usb: typec: qcom-pmic-typec: write TYPEC_MODE_CFG and hold CCOUT on set_cc | Jiekai He <i@seaslug.moe> |
| [0048](0048-usb-typec-qcom-pmic-typec-pdphy-fix-hard-reset-tx_sig-and-rx-restart.patch) | usb: typec: qcom-pmic-typec: fix Hard Reset frame type, SIG_TX completion, and RX restart | Jiekai He <i@seaslug.moe> |

## 完整有效补丁表（0049–0094）

| Patch | Subject | Author |
|---|---|---|
| [0049](0049-arm64-y700-boot-from-ABL-DTB-and-clean-up-warnings.patch) | arm64: y700: boot from the ABL-provided DTB and clean up boot warnings | River Zhou <riverzhou2000@163.com> |
| [0050](0050-ASoC-cs35l45-fix-boot-remap-SYNC-and-hibernate-handling.patch) | ASoC: cs35l45: fix boot remap, SYNC and hibernate handling | River Zhou <riverzhou2000@163.com> |
| [0051](0051-arm64-dts-qcom-y700-enable-wifi-bluetooth-audio-and-DP.patch) | arm64: dts: qcom: y700: enable WiFi, Bluetooth, audio and DisplayPort | River Zhou <riverzhou2000@163.com> |
| [0052](0052-power-supply-bq27xxx-expose-gauge-charge-voltage.patch) | power: supply: bq27xxx: expose the gauge charge voltage | River Zhou <riverzhou2000@163.com> |
| [0053](0053-power-supply-pm8150b-Y700-charger-stock-policy.patch) | power: supply: pm8150b: add the Y700 charger driver with the stock charging policy | River Zhou <riverzhou2000@163.com> |
| [0054](0054-arm64-dts-qcom-y700-advertise-stock-PD-sink-PDOs.patch) | arm64: dts: qcom: y700: advertise the stock PD sink PDOs | River Zhou <riverzhou2000@163.com> |
| [0055](0055-media-iris-fix-SM8250-HFI-Gen1-decode-EOS-and-add-VA.patch) | media: iris: fix SM8250 HFI Gen1 decode EOS and add VA-API | River Zhou <riverzhou2000@163.com> |
| [0056](0056-arm64-dts-qcom-y700-enable-SLPI-CDSP-and-Venus.patch) | arm64: dts: qcom: y700: enable SLPI, CDSP and Venus | River Zhou <riverzhou2000@163.com> |
| [0057](0057-media-i2c-y700-add-S5K4H7-and-OV13B10-sensor-driver.patch) | media: i2c: add Y700 S5K4H7 and OV13B10 sensor driver | River Zhou <riverzhou2000@163.com> |
| [0058](0058-arm64-dts-qcom-y700-enable-front-and-rear-cameras.patch) | arm64: dts: qcom: y700: enable front and rear cameras | River Zhou <riverzhou2000@163.com> |
| [0059](0059-media-i2c-y700-camera-add-GT9768-VCM-power-and-focus-control.patch) | media: i2c: y700-camera: add GT9768 VCM power and focus | River Zhou <riverzhou2000@163.com> |
| [0060](0060-arm64-dts-qcom-y700-add-rear-camera-VAF-supply.patch) | arm64: dts: qcom: y700: add rear camera VAF supply | River Zhou <riverzhou2000@163.com> |
| [0061](0061-media-i2c-y700-camera-add-hblank-vblank-controls-and-selection-rectangles.patch) | media: i2c: y700-camera: add hblank/vblank controls and | River Zhou <riverzhou2000@163.com> |
| [0062](0062-power-supply-sysfs-add-gauge-voltage-attribute.patch) | power: supply: add the missing GAUGE_VOLTAGE sysfs attribute | River Zhou <riverzhou2000@163.com> |
| [0063](0063-power-supply-pm8150b-skip-stock-policy-work-while-suspended.patch) | power: supply: pm8150b: skip charger policy I/O while | River Zhou <riverzhou2000@163.com> |
| [0064](0064-drm-panel-novatek-nt36523-keep-initialized-power-rails-across-unprepare.patch) | drm: panel-novatek-nt36523: keep initialized power rails | River Zhou <riverzhou2000@163.com> |
| [0065](0065-ASoC-qcom-q6asm-expose-MSB-aligned-24-bit-capture-as-S32_LE.patch) | ASoC: qcom: q6asm: expose MSB-aligned 24-bit capture as S32_LE | River Zhou <riverzhou2000@163.com> |
| [0066](0066-ASoC-qcom-q6asm-allow-96-kHz-capture.patch) | ASoC: qcom: q6asm: allow 96 kHz capture | River Zhou <riverzhou2000@163.com> |
| [0067](0067-wifi-ath11k-don-t-free-HAL-SRNG-memory-when-crash-re.patch) | wifi: ath11k: don't free HAL SRNG memory when crash recovery | River Zhou <riverzhou2000@163.com> |
| [0068](0068-wifi-ath11k-use-kvmalloc-for-the-TX-completion-statu.patch) | wifi: ath11k: use kvmalloc() for the TX completion status | River Zhou <riverzhou2000@163.com> |
| [0079](0079-drm-msm-dpu-delete-timeout-timer-when-encoder-is-not-busy.patch) | drm/msm/dpu: delete timeout timer when encoder is not busy | River Zhou <riverzhou2000@163.com> |
| [0080](0080-Bluetooth-hci_qca-reset-ibs-on-power-off-and-break-crash-loop.patch) | Bluetooth: hci_qca: apply two pending upstream candidates | River Zhou <riverzhou2000@163.com> |
| [0081](0081-input-touchscreen-nt36523-always-re-upload-firmware-on-resume.patch) | input: touchscreen: nt36523: always re-upload firmware on | River Zhou <riverzhou2000@163.com> |
| [0082](0082-input-touchscreen-nt36523-serialize-post-resume-pen-SPI-with-touch-IRQ.patch) | input: touchscreen: nt36523: serialize post-resume pen SPI | River Zhou <riverzhou2000@163.com> |
| [0083](0083-drm-msm-dpu-count-the-pending-frame-before-kicking-it-off.patch) | drm/msm/dpu: count the pending frame before kicking it off | River Zhou <riverzhou2000@163.com> |
| [0084](0084-input-touchscreen-nt36523-allow-up-to-2s-for-NORMAL_RUN-after-resume.patch) | input: touchscreen: nt36523: allow up to 2s for NORMAL_RUN after resume | River Zhou <riverzhou2000@163.com> |
| [0086](0086-ASoC-qcom-sm8250-cap-Y700-playback-to-48kHz-for-CS35L45-protection-DSP.patch) | ASoC: qcom: sm8250: cap Y700 playback to 48kHz for CS35L45 | River Zhou <riverzhou2000@163.com> |
| [0087](0087-input-touchscreen-nt36523-remove-noncompliant-panel-reinit-recovery.patch) | input: nt36523: remove noncompliant panel reinit recovery | River Zhou <riverzhou2000@163.com> |
| [0088](0088-drm-msm-dsi-fix-AHB-clock-staying-enabled-across-suspend.patch) | drm/msm/dsi: fix AHB clock staying enabled across suspend | Arpit Saini <arpit.saini@oss.qualcomm.com> |
| [0089a](0089a-input-touchscreen-nt36523-restore-vendor-firmware-reload-on-WDT-recovery.patch) | input: nt36523: restore vendor firmware reload on WDT | River Zhou <riverzhou2000@163.com> |
| [0089b](0089b-input-touchscreen-nt36523-restore-vendor-0xFE-WDT-reset-sequence.patch) | input: nt36523: restore vendor 0xFE WDT reset sequence before firmware reload | River Zhou <riverzhou2000@163.com> |
| [0090](0090-drm-atomic-helper-hold-modeset-locks-across-resume-reset.patch) | drm/atomic-helper: hold modeset locks while resetting modes during resume | River Zhou <riverzhou2000@163.com> |
| [0092](0092-yrb2-audit-cleanup-duplicate-set-drvdata-and-source-modes.patch) | YRB2: audit cleanup: drop duplicate set_drvdata calls and fix source modes | River Zhou <riverzhou2000@163.com> |
| [0093](0093-drm-msm-dsi-support-dual-DSI-command-broadcast.patch) | drm/msm/dsi: support dual-DSI command broadcast | ShioUmiusi <i@seaslug.moe> |
| [0094](0094-power-supply-pm8150b-restart-AICL-after-PD-contract-updates.patch) | power: supply: pm8150b: restart AICL after PD contract updates | River Zhou <riverzhou2000@163.com> |

## 验证与构建

- 正式构建入口：[`scripts/build_boot.sh`](../scripts/build_boot.sh)。
- 测试镜像与日志：`artifacts/boot/test-community-20270101.img`（SHA256
  `00f12b902e2f423f70d14581465c309996a9762039076d525cf8a0843fb27b9e`）与
  `work/upstream-v3/` 下日志；正式 r13 镜像构建后实机验证记录见
  [docs/community-2027-01-01.md](../docs/community-2027-01-01.md) 和
  [docs/status.md](../docs/status.md)。
- 验证摘要：5 轮 `rtcwake -m mem -s 5` 全部成功（`success=5 fail=0`）；每轮 PCIe
  重新上电、ath11k 固件重载并自动重连 WiFi；RTC 时间持久化；显示 connected /
  DPMS On / LCD bias enabled；48 kHz 采集/播放、96 kHz S32_LE 采集正常；Iris
  VA-API H.264 48 帧解码 0 错误；Vulkan Turnip 正常；SLPI/CDSP/ADSP 与传感器
  进程在休眠后保持运行；未发现新增 WARNING/Call trace/BUG/Oops/DRM_ERROR/NVT timeout。
- 已知非致命既有日志：`msm_dsi ... phy driver is not ready`、SoundWire port mismatch、
  fastrpc DMA range、`rx_macro` reg_defaults、`MultiMedia1 no backend DAIs`、
  `gcc-sm8250`/`sm8250-gpucc` `Forcing sync_state()`（`fw_devlink.sync_state=timeout`
  的预期行为）等。
