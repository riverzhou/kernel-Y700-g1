# 相机 bring-up 调研（2026-12-23，未上电）

状态：**未修复、未上电、未写相机寄存器**。本文只记录本机可核实的硬件/软件事实，供后续
driver 移植使用；任何参数在写入前仍须回到本机原厂 DTBO/固件核对。

## 1. 本机硬件证据

来源：`downloads/ota361/extracted/vendor.img`、`downloads/ota361/extracted/dtbo.img`
（`.361` 与 `.418` DTBO 内容相同，见 `docs/status.md`）以及 ShioUmiusi 的 Y700 文档。

- 后摄：`qcom,cam-sensor0`（`cell-index=0`、`reg=0x03`、`csiphy-sd-index=1`、
  `cci-master=1`），reset `TLMM 0x5c=92`、MCLK3（原厂 `clock-rates=0x16e3600=24 MHz`）；
  带 `actuator0`（GT9768）与 `eeprom0`。Shio 文档标为 **OV13B10**。
- 前摄：`qcom,cam-sensor1`（`cell-index=1`、`reg=0x01`、`csiphy-sd-index=3`、
  `cci-master=1`），reset `TLMM 0x6d=109`、MCLK1（同样 24 MHz）；带 `eeprom1`。
  Shio 文档标为 **S5K4H7**。
- 共享 GPIO 固定电源（原厂 `fragment@43`）：
  - `camera_vana_ldo`: 2,800,000 µV，GPIO 84（0x54），enable-active-high；
  - `camera_vdig_ldo`: 1,200,000 µV，GPIO 99（0x63）；
  - `camera_vio_ldo`: 1,800,000 µV，GPIO 78（0x4e）。
  - 后摄 VAF（actuator）原厂由 PM8150A L7 供电（DTBO phandle 需在 base DTB 解析）。
- 原厂 `vendor.img` 的 `/lib64/camera/` 存在本机传感器/EEPROM 模块与配置：
  - `com.qti.sensor.qtech_s5k4h7.so`、`com.qti.sensor.TXD_ov13b10.so`（另有 ofilm OV13B10）；
  - `com.qti.sensormodule.qtech_s5k4h7.bin`（112,440 B）、
    `com.qti.sensormodule.TXD_ov13b10.bin`（106,536 B）：QTI Chromatix “Parameter Parser”
    数据，包含 `sensorName`、`powerSetting`、`regSetting`、`slaveAddr`、`resolutionInfo`、
    `streamConfiguration` 等；只做了 `strings`/hex 只读分析，**没有执行或写入硬件**。
  - 原厂 `/etc/permissions` 有 `android.hardware.camera.front.xml`、`camera.full.xml`、
    `camera.raw.xml`、`camera.flash-autofocus.xml`，确认产品具备前后摄/RAW/闪光灯特性。
- 本机没有公开可得的 Lenovo TB-9707F 原厂 kernel source；`y700-ref-lwz-kernel` 是
  TB-Q706F 的 4.19 源码，其 techpack 只有 `cam_sensor_core.c` 中的型号字符串，
  **没有** S5K4H7/OV13B10 的完整 sensor driver 源码。
- 2026-12-23 的 lore.kernel.org 搜索 `s5k4h7` 只有 2026-04 的 Gaokun3 前置摄像头 DTS
  讨论（其中提到某些版本用 S5K4H7@2d，但该系列使用的是 hi846 驱动，没有 S5K4H7 驱动）。
  主线 7.3.10 树里也只有 `sdm632-fairphone-fp3.dts` 的注释，没有对应 driver。

## 2. 主线 7.3.10 缺口

- `CAMSS`（SM8250）、`CAMCC`（`camcc-sm8250.c`）、CCI/CSIPHY 驱动在主线存在；
  elish 的 `sm8250-xiaomi-elish-common.dtsi` 有 CAMSS + CCI + OV8856 的可用写法参考。
- 当前 Y700 DTS：`&camss`、`&camcc`、`&cci0`、`&cci1` 均 `disabled`；**没有相机 sensor 节点**。
- 前摄 S5K4H7：主线没有 `s5k4h7` driver（全树搜索只有 `sdm632-fairphone-fp3.dts` 的注释）。
- 后摄 OV13B10：主线有 `drivers/media/i2c/ov13b10.c`，但它
  - 只有 ACPI `acpi_match_table`，**没有 OF compatible / of_match_table**；
  - 要求外部时钟 `OV13B10_EXT_CLK=19,200,000 Hz`，而本机 DTBO 为 24 MHz；
  - 需要 `dovdd/avdd/dvdd` supplies、reset GPIO、2/4-lane CSI2 endpoint 和
    560 MHz link frequency；这些都需要按本机核对后写 DTS。
- VCM GT9768：主线 `dw9768.c` 有 `giantec,gt9769`，不等于 GT9768；先做静态拍照可暂不启用
  VCM，但不能猜寄存器。
- Nioctris/Shio 都明确把 Y700 相机列为“未支持/开发中”，没有可借用的已验证 DTS。

## 3. 安全边界与下一步（顺序不能跳）

1. **保持 `camss`/`camcc`/`cci*` 与相机电源 GPIO 全部 disabled/不操作**。
2. 先静态核对原厂 DTBO 的 `qcom,cam-sensor0/1`、`qcom,eeprom*`、`qcom,actuator0`、
   共享 regulator 及 `camcc` 的时钟/电源域；不要从 elish/其它 SM8250 设备复制电压/时钟值。
3. 从本机 vendor 的 `sensormodule.qtech_s5k4h7.bin` 解析出该板的寄存器序列和
   `sensorSlaveAddress`；先在离线文档中审阅，不直接执行 vendor 二进制。
4. 在主线新增/适配 S5K4H7 驱动（或先只做后摄 OV13B10：给 `ov13b10.c` 加 OF match，
   并按本机 24 MHz 时钟核对/修改 driver 的 EXT_CLK 约束）。
5. DTS 中只先接一个 sensor（建议先用已知型号的 OV13B10 后摄，减少变量），
   配置 `csiphy1`/`cci1_i2c1`、reset、supplies、pinctrl、endpoint；先不接 VCM/EEPROM。
6. 用最小 `media-ctl`/`v4l2-ctl`/`libcamera` 做只读 probe；确认 sensor ID 后才允许流式
   读图。任何发烫/异常立即断电并恢复 disabled。

## 4. 本轮结论

相机是本目标中**唯一仍未修复且可继续推进**的项目；原因不是 DTS 少一个 `status=okay`，
而是缺少可用的主线 sensor driver 与时钟/电源核对。硬件、原厂配置和待办已记录，但当前
不会把相机标成已支持，也不会在未核对前给相机上电。
