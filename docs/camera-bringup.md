# 相机专项 bring-up（2026-12-23 起）

状态：**前后摄均已实机 probe、以自动曝光预览并保存 JPEG；后摄 GT9768 VCM
（0x0c）已接入并完成自动对焦初版。用户态是自建软件 ISP（无 libcamera），仍有限制，
暂不把相机标为“完全修复/已发布”。** 所有上电参数都必须能回到本机
TB-9707F 的 DTBO / 原厂 vendor 镜像，不能从其它 SM8250 机型复制。

## 1. 本机硬件链路的权威证据

来源：本机 `downloads/ota361/extracted/dtbo.img` 与 `.418` DTBO（两者内容相同）按
`qcom,board-id = <0x2010008 0x00>` 解析出的 `fragment@43`、`fragment@44`、
`fragment@45`；不是其它机型的 camera DTS 示例。

| 项目 | 前摄 | 后摄 |
|---|---|---|
| DTBO 节点 | `qcom,cam-sensor1` | `qcom,cam-sensor0` |
| Sensor / EEPROM | S5K4H7 / `qtech_s5k4h7` | OV13B10 + GT9768 VCM / `TXD_gt9768_ov13b10` |
| DTBO 所在 fragment | `fragment@44` | `fragment@45` |
| DTBO `__fixups__` target | `cam_cci0` | `cam_cci1` |
| `cci-master` | 1 → `cci0_i2c1` | 1 → `cci1_i2c1` |
| `csiphy-sd-index` | 3 → CAMSS port 3 | 1 → CAMSS port 1 |
| MCLK / DTBO 时钟 | MCLK1，camcc `CAM_CC_MCLK1_CLK`，24 MHz | MCLK3，camcc `CAM_CC_MCLK3_CLK`，24 MHz |
| MCLK GPIO / reset GPIO | GPIO95 / GPIO109 | GPIO97 / GPIO92 |
| 8-bit I2C 写地址 | 0x20（7-bit 0x10，qtech 模块 `slaveAddr` 数组 12 次均为 0x20） | **尚未从本机资料确定**（候选不可猜写） |
| sensor-position-roll / yaw | 270° / 0° | 90° / 180° |

`fragment@44` 与 `fragment@45` 分别 target `cam_cci0`、`cam_cci1`，两者
`cci-master = <1>`；因此前摄必须放在主线的 `&cci0_i2c1`，后摄在 `&cci1_i2c1`。
先前“前后摄都在 CCI1”的记录不准确，本文按 DTBO `__fixups__` 纠正。

### 共享固定电源（DTBO `fragment@43`）

三个 `regulator-fixed` 都是 `enable-active-high`：

- `camera_vana_ldo`：GPIO84，2,800,000 µV；
- `camera_vdig_ldo`：GPIO99（0x63），1,200,000 µV；
- `camera_vio_ldo`：GPIO78，1,800,000 µV。

后摄 VAF 由 PM8150A L7 供电（DTBO 节点 `qcom,actuator0`），前期不启用
VCM/自动对焦，避免增加变量；VAF 电压待做 VCM 时再逐项解析。

## 2. 原厂 sensor module 的离线解析

本机 `vendor.img` 的原厂 `com.qti.sensormodule.qtech_s5k4h7.bin`（112,440 B）与
`com.qti.sensormodule.TXD_ov13b10.bin`（106,536 B）用公开的
`qti-chromatix-parser`（Parameter Parser V2.0.0）离线解析。只解析文件，不执行
vendor 二进制。解析结果保存在 `work/*-module-summary.txt` 与
`work/*-module.json`（不入库）。

- 两个模块的 `streamConfiguration` 都是 RAW10（MIPI DT 0x2b）、4 条数据 lane。
- 前摄 qtech_s5k4h7：37 条 init、5 个模式；各模式：
  3264×2448@30（原生 `pixel_clock_hz=284.8 MHz`，换算 4-lane RAW10 link
  frequency = 284.8×10/(2×4) = 356 MHz）、1920×1080@30（200 MHz）、
  1632×1224@60 与 1280×720@60 与 656×496@120（350 MHz）。
- 后摄 TXD_ov13b10：130 条 init、3 个模式：
  4208×3120@30（422.4 MHz → 528 MHz link）、2104×1560@60（211.2 MHz → 264 MHz）、
  1280×720@120（211.2 MHz → 264 MHz）。
- 模块里的原厂电源序列（按 downstream
  `enum msm_camera_power_seq_type`：0=MCLK、1=VANA、2=VDIG、3=VIO、4=VAF、
  8=RESET、9=STANDBY；每项为 `(type, config, delay)`）：
  - 前摄上电：`VIO→VANA→VDIG→RESET 0→RESET 1→MCLK 24 MHz`；
    下电：`MCLK 0→RESET 1→RESET 0→VDIG→VANA→VIO`（STANDBY 在本机没有
    对应 GPIO，downstream 会忽略）。
  - 后摄上电：`RESET 0→VANA→VDIG→VIO→MCLK 24 MHz→VAF→RESET 1`；
    下电：`RESET 0→MCLK 0→VAF→VIO→VDIG→VANA`。
  - 前摄 qtech 模块 `slaveAddr` 数组 12 次全为 0x20（8-bit），对应 7-bit 0x10。
  - 后摄模块没有给出明确的 sensor I2C 地址（`slaveAddr` 数组的 0xb0 仅两处，
    不能据此认定，需要实机 CCI 只读探测/原厂更权威证据确认）。前摄先验成功后
    再做后摄。
- 前摄 init 表开头有两条 `addr=0x0000` 的模板项（数据 0x12、0x48）；未确认其
  语义前不写入硬件，生成的驱动表明确跳过这两项。其它 init/mode 表保持原值。

### 与主线驱动的差异

- 主线 CAMSS、CAMCC、CCI 驱动都有 SM8250 支持；需要把 `camss`、`camcc`、`cci0`
  和使能后的 sensor 驱动从 `=m` 改成内建 `=y`。
- 主线 `ov13b10.c` 只有 ACPI 匹配、要求 19.2 MHz 外部时钟（本机为 24 MHz），
  且寄存器表是通用模式。为避免猜测，新增了一个很小的
  `y700-camera.c`（Kconfig `VIDEO_Y700_CAMERA`），使用本机模块的原始寄存器表，
  只先接前摄 qtech S5K4H7 + CAMSS/CAMCC/CCI0 完整链路。
- 前摄先采用 `&cci0_i2c1`、`camss` port@3（CSIPHY3）、MCLK1、reset GPIO109。
  传感器节点使用 `samsung,s5k4h7`，由新驱动处理本机电源顺序、24 MHz MCLK、
  4-lane RAW10 和 356 MHz link frequency。

## 3. 安全边界与阶段门

1. 只使用本机 DTBO 已核对的电压、GPIO 有效电平、MCLK 频率和电源顺序；不改变
   任何充电/电池/显示屏/其它外设参数。
2. 第一张测试镜像只接前摄；后摄节点、VCM、EEPROM、flash 暂不接。前后摄共享
   的 2.8/1.2/1.8 V GPIO 电源在驱动 runtime resume 时才打开。
3. 先确认内核 probe/ID 和 `media-ctl` 拓扑，再允许流式读图；若 I2C 无 ACK、
   ID 不符或任何异常，保持驱动 disabled 并回退，不继续“试寄存器”。
4. 出现发烫、异味、屏幕/供电异常立即停止并回退 `boot_a`；每次刷机只写 `boot_a`，
   写前校验大小与 SHA-256，写后回读。
5. 实机验证照片、曝光、前后摄切换和既有功能回归后再更新 README/AGENTS 的
   “可用”状态；未验证前只写“测试镜像/未验证”。

## 4. 待办

- [x] 构建前摄测试内核（完成 DTS/config/驱动编译与 DTB 检查）。
- [x] 实机启动，记录 probe 日志、`media-ctl -p`、V4L2 格式与首帧。
- [x] 后摄 `0x36`（7-bit）实机读到 ID `0x560d42`，`cci1_i2c1` / CSIPHY1 /
  MCLK3 / GPIO92 成功产出一帧 RAW10（4208x3120，输出 stride 5264）。
- [ ] 完成曝光/增益/自动曝光、双摄统一用户态、照片验证与回归测试。

## 5. 实机首帧（2026-12-23，进行中）

- `boot-y700-7.3.10-camera1.img`（SHA-256 `fba02326…c735`，kernel #45）只接前摄。
  dmesg：`y700-camera 21-0010: S5K4H7 chip ID 0x00487b`，
  `registered S5K4H7 (3264x2448@356000000 link)`。`media0` 为 `qcom-camss`，
  传感器 `/dev/v4l-subdev24` → `msm_csiphy3` → `msm_csid0` → `msm_vfe0_rdi0`
  → `/dev/video0`。设置链路和 `SGRBG10_1X10/3264x2448` 后，用
  `v4l2-ctl --stream-mmap --stream-count=1 --stream-to=/root/front1.raw` 得到
  9,987,840 字节 RAW10（stride 4080），无新增 CAMSS/I2C 错误，并离线解码成功。
  图像主要是很暗的房间/天花板（默认曝光仅 2 行），确认传感器有真实图像而不是
  测试图案或全黑。
- `camera2`（kernel #46）加 `V4L2_CID_EXPOSURE`，验证向 S5K4H7 的
  `0x0202=高字节 / 0x0203=低字节` 写入 2000 行后，图像明显变亮（天花板灯、
  书架可见）；确认该寄存器对是 coarse integration time，且把曝光限制在
  VTS 2530 行以内。当前增益仍保持原厂 `0x0200/0x0201=0x0dd8`，增益编码待做 AE
  时继续核实。
- `camera3`（kernel #47）加入后摄节点：`OV13B10 @ 0x36` 读到 ID `0x560d42`，
  经 `msm_csiphy1` → `msm_csid0` → `msm_vfe0_rdi0` 采到 4208×3120 的 RAW10
  （16,423,680 字节，stride 5264，末尾 4 字节填充），离线解码出真实室内图像；
  无新增 CAMSS/I2C 错误。VCM 还未驱动，后摄画面可能未合焦；仍只算 bring-up
  证据，不写成“相机完成”。
- 两个 sensor 的 raw 图像仍需用户态 ISP/AE/AWB/去马赛克/方向校正；下一步做实机
  用户态和回归。

## 6. 最终相机专项测试版（2026-12-23 晚）

- （历史节点）内核：`boot-y700-7.3.10-camera8.img`（kernel #52，SHA-256
  `6a027b21e156f7858b04b27475aead2809bf69d494930b864b1a515a9400d3d5`），
  当时 boot_a；WSL HEAD `ea094649a`；patch 0057（`y700-camera.c` + 寄存器表）、
  0058（DTS 启用 CAMSS/CAMCC/CCI0/CCI1、共享电源与两摄节点）。
- 前摄曝光/增益：`0x0202/0x0203` 曝光行数、`0x0204/0x0205` 在 0x40–0x200
  范围内实测可改变亮度（0x0200/0x0201 试验无合适增益响应，最终未使用）；
  AE 在室内收敛到 2520 行 / 0x200 增益，实拍画面能正常看到人物、书架。
- 后摄曝光/增益：`0x3500..0x3502` / `0x3508/0x3509` 已由自建驱动在 start_streaming
  与运行时控制路径写入。室内暗景在曝光 3180 行 + 增益 0x7c0 仍仅原始中位约 65
  （黑电平约 60），软件通路会按亮度拉伸并降低低光色度；画面偏软/噪点多。GT9768
  VCM 尚未接驱动；模块中有 `actuatorDriver` 和 VAF（PM8150A L7，min 2.856V /
  max 3.104V）数据，但未贸然启用。
- 用户态：`rootfs/camera/y700-cam.c`（静态 aarch64 helper）配置 media-ctl 链路和
  V4L2 格式、自动曝光、2×2 binning 去马赛克、灰度世界白平衡、低光去饱和、gamma
  和 PPM 输出；`y700_camera.py` GTK4 应用支持前/后摄切换、旋转、实时预览（约
  4–7 fps）与保存 JPEG（半分辨率：前 1224×1632、后 1560×2104）。app 的
  desktop 入口是“Y700 相机”。
- 已实机验证的路径：`media0` → sensor（21-0010 / 23-0036）→ `msm_csiphy3/1`
  → `msm_csid0/1` → `msm_vfe0/1_rdi0` → `/dev/video0` 或 `/dev/video3`；
  前后摄各自 auto snapshot `RC=0`，GTK 预览分别在 Xvfb+openbox 截到正确前后摄
  画面，点击“切换前后摄像头”/“拍照”均生效并生成可打开 JPEG。
- 已知限制/未完成（必须同时告知用户）：
  - 无 libcamera/硬件 ISP；标准 Chrome、PipeWire 摄像头源尚不可用，仅自带
    “Y700 相机”应用和 `y700-cam` CLI 可用。
  - 预览/拍照为半分辨率；预览 4–7 fps；暗光噪点、后摄偏软；没有闪光灯、录像、
    RAW DNG、曝光锁定、对焦/GT9768 自动对焦、更多分辨率（每摄只加载 mode0）。
  - 切换相机偶尔会出现一次 CCI timeout；应用有重试，CLI 需要重跑一次。
- 回归：同一 boot 下 gdm3/NetworkManager active、WiFi 连接正常、IRIS ready 节点仍
  存在；`systemctl --failed` 为空。未做用户登录后的音频/USB/传感器完整回归。

## 7. GT9768 VCM 与后摄自动对焦（camera10，进行中）

- **VCF/VAF 与地址**：`qcom,actuator0` 的 VAF 对应主线 `vreg_l7c_2p85`
  （min 2,856,000 / max 3,104,000 µV，DTBO）。驱动 probe 读出启动电压
  3,008,000 µV，保持 boot 默认不重设。后摄 streaming 期间按 stock 顺序使能
  VAF；在 `/dev/i2c-23`（CCI1 bus1）上以 I2C 读扫描确认唯一响应地址是 **7-bit
  0x0c**（0x12/0x18/0x1a/0x1c/0x20 等均 NAK），reg0x00 读回 0xe9。
- **GT9768 寄存器**：Power-on 默认 regs `06=01,07=20`；按本机 `TXD_ov13b10.bin`
  的 `actuatorDriver` init 序列写入 `02=00,03=00,04=00,06=00,07=01,08=20,09=00,0a=00`。
  读回 `06=00,07=01`（`08` 写 0x20 读回 0，可能只读/状态位；按原厂序列照写），
  未确认寄存器不猜。
- **DAC 实测**：写 `regs 0x03/0x04`（big-endian 10-bit DAC）。固定焦点扫描
  （固定曝光/增益的快速连拍）在 0..704 范围内块梯度曲线约在 DAC 416–464 处峰值
  （例：DAC 0=122、256=147、320=197、384=257、416=279、448=274、512=258、
  544=247、640=168、704=130）。DAC 512/448 的实拍图片肉眼看清晰；聚焦曲线随场景
  会移动，不能写死。
- 驱动实现：在 `y700-camera.c` 内加入 VCM 读写（同一 CCI adapter，addr 0x0c），
  OV13B10 start_streaming 时先做 GT9768 init，再应用 `V4L2_CID_FOCUS_ABSOLUTE`
  （0..1023，默认 512）；运行中 focus 控制更改走 s_ctrl 写 DAC。DTS 的
  camera_rear 节点加 `vaf-supply = <&vreg_l7c_2p85>`。
- 自动对焦：`y700-cam --camera rear --autofocus` 在稳定曝光后做 9 点粗扫
  （0..1023 step128）+ 以粗扫峰值中心 ±96 step24 细扫；每个点设 focus 后 sleep
  85 ms、丢弃 2 帧、取 1 帧，以 16×16 原始块的 2×2-binned luma 平均值计算相邻块
  梯度平方和。实测室内场景选择 DAC=464（sharpness 10.10，粗扫 512=9.99），
  最终 PPM 可见清晰网罩/线缆（之前不合焦时模糊）。`--preview --autofocus` 会先做
  同一扫描再开始预览（约 4 s 启动）。
- **仍有限制**：AF 是简单对比度扫描，低光/运动/低纹理可能错峰；只做后摄；当前
  `gt9768` 由 y700-camera 集成，不是独立通用 VCM 驱动；无 EEPROM/OTP 校准、闪光灯、
  录像、RAW DNG、libcamera/PipeWire。下一步若继续：把 VCM/EEPROM 拆成标准
  subdev、增加对焦区域/平滑、验证多场景与模式。

## 8. libcamera 0.7 实验（camera11–13，#55–#57，进行中）

- 安装 Ubuntu 26.04 的 `libcamera-tools`/`libcamera-ipa`/`libcamera0.7`（0.7.0-1ubuntu2）
  后，`cam --list` 的 SimplePipeline 最初报：缺少 V4L2_CID_HBLANK/VBLANK
  （0x009e0901/0x009e0902）以及 pad0 的 get_selection rectangles 0/1/2。
- camera11 给驱动补上 HBLANK/VBLANK 只读 controls 和 `get_selection`/
  `set_selection`（CROP/CROP_DEFAULT/CROP_BOUNDS/NATIVE_SIZE）。时序依据：
  前摄 stock mode0 `line_length_pclk=3688, frame_length_lines=2530` → HBLANK=424,
  VBLANK=82；后摄 stock `frame_length_lines=3196` → VBLANK=76，pixel_clock=422.4MHz、
  fps30、width4208 → HTS=round(422400000/(30×3196))=4405 → HBLANK=197。后摄
  vendor dump 的 line_length_pclk=1176 小于宽度，已注明不用于推导。
  之后 `cam --list` 显示两个 `'y700-camera'` camera（后 `/base/.../camera@36`、
  前 `/base/.../camera@10`），software ISP 被创建；仍报 “Failed to create camera
  sensor helper for y700-camera” 和缺 `y700-camera.yaml`（回退 `uncalibrated.yaml`）。
- camera12 启用 `CONFIG_DMABUF_HEAPS_SYSTEM=y`（原为 m），此时出现
  `/dev/dma_heap/linux,cma` 等；libcamera 选 `linux,cma` 分配 52MB frame 失败
  （`dma-heap allocation failure for frame-0`）。运行时暂时把该节点改名确认
  `system` heap 可用后，camera13 设 `CONFIG_DMABUF_HEAPS_CMA=n`、保留
  SYSTEM=y；重启后 `/dev/dma_heap` 只剩 `system`，`cam` 成功。
- 验证：`cam -c1 -C20 -F'/tmp/lc_#.ppm'` 成功采到 20 帧 4200×3120 RGB
  software-ISP PPM，seq0 为未初始化白帧，seq2+ 开始有画面，seq4+ 有内容；
  `cam -C40` 显示 ~29.8 fps 稳定。前摄 `cam -c2 -C8 -F'/tmp/lcf_#.ppm'`
  成功采 8 帧 3264×2448，~30.0 fps，seq6/7 的 RGB 均值约 78/84/81（可用亮度）。
  后摄输出仍暗（见下）。camera13 下自带 `y700-cam` 后摄 autofocus
  仍选 DAC=464、前摄 snapshot 仍正常。
- **尚未解决（因此 libcamera 只是实验性，不是主相机）**：
  `IPASoft: Failed to create camera sensor helper for y700-camera`；
  AGC 在固定曝光 3180 下把 gain 从 992 缓慢升到约 1930，之后亮度稳定在
  RGB mean ≈38/40/38（输出很暗），无法与自带应用的 AE/色调相比；缺
  sensor-specific tuning file（使用 uncalibrated.yaml），没有 AF 控制；
  `Recommended V4L2 control 0x009a0922 not supported`（不影响创建）；
  Quick/Chrome/PipeWire 摄像头源尚未打通。下一步需要为 S5K4H7/OV13B10 写
  libcamera CameraSensorHelper（曝光/增益转换）并配置调优与 PipeWire。

## 9. 全分辨率静态拍照（应用 + helper，camera13 #57 下验证）

- 用户态 helper 增加 `--full`：保留预览用 2×2 binning 快通路，静态拍照用
  全分辨率双线性 Bayer 去马赛克（SGRBG 四相位），在 3 个 float 平面上做全图平均
  AWB、p15/p97 亮度拉伸、低光去饱和、gamma 2.2，并支持 0/90/180/270 旋转。
  `--out -` 写 P6 PPM 到 stdout；`--iters` 与 `--autofocus` 仍适用。
- 实拍：后摄 `--full --autofocus --iters 4` 约 4.4 s，输出 3120×4208（原生
  4208×3120，rot90）；前摄 `--full --iters 4` 约 1.2 s，输出 2448×3264
  （rot270）。两张全幅图均可读，细节明显多于半分辨率预览。
- GTK 应用新增“高清拍照”：暂停预览 → 后台 `y700-cam --full [--autofocus]` →
  PIL 解码 PPM → JPEG（quality 92，`*_HD.jpg`）→ 恢复预览。Xvfb 实测：后摄
  点“高清拍照”写出 `_HD.jpg` 4208×3120（6,994,755 B），随后预览进程
  `--camera rear --preview --iters 0 --out - --autofocus` 恢复运行；“拍照”仍
  即时保存当前半分辨率预览帧。
- 仍有限：全幅双线性去马赛克无 CCM/降噪/LSC；高清拍照期间预览暂停约 4–5 s；
  libcamera helper/tuning 仍未完成。测试用 Xvfb/openbox/xdotool 已卸载，
  `systemctl --failed` 为空、gdm3/NetworkManager active、WiFi 正常。

## 10. 2026-12-23 15:00 性能优化：gamma LUT + 4×4 预览 + MemoryTexture

- 基线：修改前 helper preview 输出 /dev/null，前摄 12 帧合计 2047 ms、后摄 8 帧
  1794 ms（命令总耗时，含启动）。后摄 4208×3120 raw 的像素量约为前摄 1.64×。
- 第一轮：
  - 把每像素 3 次 `powf` 换成 4096 项 gamma LUT，预览/半幅/全幅共用。
  - GTK 应用改为每帧只解码一次 RGB（不再在 worker 和解码 drain 各做一次）；
    预览纹理从 `GdkPixbuf`+弃用 `Gdk.Texture.new_for_pixbuf` 改为
    `Gdk.MemoryTexture.new(..., Gdk.MemoryFormat.R8G8B8, GLib.Bytes, stride)`，
    去掉一次拷贝；状态栏增加 2 秒窗口实测 fps。
  - 首轮结果：Xvfb 状态栏前摄 **18.3 fps**、后摄 **11.8 fps**；helper 前 12 帧
    1199 ms、后 8 帧 1128 ms（均含启动）。
- 第二轮：预览默认 4×4 binning（`--preview-bin 2|4`，默认 4）：
  - 前摄 816×612、后摄 1052×780；每 4×4 块均摊 4 R / 8 G / 4 B，再做 AWB/色调/
    gamma LUT；半幅 snapshot（2×2）和 `--full` 原生仍然保留。
  - Xvfb 状态栏实测前摄 **28.2 fps**、后摄 **18.5 fps**（前摄提升约 4.8×，
    后摄约 4.1×，相对最初约 4–7 fps 的报告；Xvfb 软件渲染值，真机待复测）。
  - 预览 sysfs/实测：`--preview --iters 16` 前摄 16 帧 1191 ms、后摄 12 帧
    1156 ms（含启动）；snapshot `--focus 512 --iters 1` 仍输出 1560×2104 半幅。
- 剩余瓶颈：每帧仍把 13M 原始像素 unpack 到 px 数组再由 bin4 读回；下一步可在
  一次 raw 解码中直接求 4×4 块并同时算 stats，或交 GPU/EGL 去马赛克；颜色/CCM、
  录像、硬件加速仍在后续目标内。

## 11. 2026-12-23 15:15 预览：RAW10 直读 4×4 块（融合解码与 bin）

- 把 `demosaic` 后处理抽成 `demosaic_finish`（AWB、直方图 tone、饱和度、gamma LUT、
  旋转、输出），`demosaic_binned`（snapshot 半幅）和新的
  `demosaic_raw_bin4` 共用。
- `demosaic_raw_bin4` 直接从每个 5-byte MIPI RAW10 group 解出 4 行像素，累加 4×4
  块的 4 R / 8 G / 4 B 平均值，不再分配/写回 13M 像素的 uint16 中间数组，也不再单独
  跑 `unpack_raw10` + `get_stats`。AE 的 mean/p01/p995 从 binned green 平面重新计算
  （`struct frame_stats` 语义不变，数值略有平滑），再走原有 `ae_step`。
- 注意：第一版融合路径忘了在共享 finish 中调用 `init_gamma_lut()`，实测预览 PPM
  全黑（全 0）；补上后恢复正常（前摄 RGB mean≈124，后摄≈125–129，画面内容正确）。
  snapshot 的 `--focus 512 --iters 1` 仍输出 1560×2104；`--full` 仍 2448×3264。
- 实测（Xvfb 无 DRI3 软件渲染，状态栏 2s 平均）：
  - 前摄 **30.0 fps**（816×612），后摄 **29.8 fps**（1052×780）。
  - helper preview→/dev/null（含启动）：前 16 帧 966 ms、后 12 帧 920 ms；
    对比上一版 1191/1156 ms、最初 2047/1794 ms。
  - 两摄从最高 mode0 raw 的软件 ISP 走到约 30 fps 预览；这是 fmax 受传感器 30fps/
    V4L2 节奏限制的数值，建议真机 GNOME 会话复测。
- 下一步：颜色（用原厂 cc13 CCT CCM、gamma/LSC、改进 AWB/降噪，先确认触发表映射）、
  录像、GPU/硬件加速评估。当前仍未使用 GPU 去马赛克；Xvfb 的 EGL 只是 GTK 纹理显示。

## 12. 2026-12-23 15:20 拍照按钮改为始终最高画质

- 用户明确“拍照只需要最高画质”。GTK 应用移除单独的“高清拍照”按钮；红色
  “拍照”现在始终：
  1. 暂停预览并释放相机；
  2. 后台运行 `y700-cam --camera <...> --full --rotation <当前旋转> --out -`
     （后摄附加 `--autofocus`）；
  3. 读取原生全幅 PPM（前 3264×2448 / 后 4208×3120），用 PIL 保存
     `IMG_%Y%m%d_%H%M%S.jpg`（quality 92, optimize）；
  4. 重启预览。
- 普通“拍照”不再保存预览帧，也不再写 `_HD` 后缀文件名。Xvfb 下实测：前摄
  拍照成片 3264×2448（2,042,950 B），后摄 4208×3120（7,033,539 B），
  两次拍照后预览进程都自动恢复；界面只剩“切换前后摄像头 / 旋转画面 /
  重新对焦 / 拍照”。拍照期间预览暂停数秒（后摄含 AF），这期间按钮切换会被忽略。
- 未完成仍是颜色（CCM/AWB/降噪）、录像、GPU/硬件加速；但拍照输出已统一为全幅。

## 13. 2026-12-23 15:22 硬件 H.264 录像（IRIS encoder）

- 设备本来就枚举出 `/dev/video15`：`qcom-iris-encoder`（iris_driver），V4L2 M2M，
  输入 NV12，输出 H264/HEVC（128×128–8192×8192）。以前只验证了 `qcom-iris-decoder`
  的硬解；现在用 ffmpeg 的 `h264_v4l2m2m` 做硬件编码。
- 关键实测：ffmpeg testsrc 在 1024×768/896×768/1024×640 正常；在 816×612/832×640
  输出是横向花屏（不是 DTS 警告，是图像损坏）。把输入 pad 到宽高都 128 的倍数
  （`pad=ceil(iw/128)*128:ceil(ih/128)*128:0:0:black`）后 camera PPM 流正常解码。
  结论：iris 编码器至少要求宽度 128 对齐（是否全部高度要求尚未细分）；不改相机硬件。
- 应用新增“开始录像/停止录像”：预览线程把每帧组件 PPM 写入 ffmpeg stdin，
  ffmpeg 参数 `-f image2pipe -vcodec ppm -framerate 30 -i - -an -vf pad... -pix_fmt nv12
  -c:v h264_v4l2m2m -b:v 6M`，输出 `~/Pictures/Y700 Camera/VID_*.mp4`。
  录时禁止切换摄像头/旋转/对焦/拍照（先停止录像），异常/关闭会关 stdin 收尾。
  当前无音频轨。`/tmp/y700-camera-ffmpeg.log` 存 ffmpeg stderr。
- Xvfb 实测：
  - 前摄 5.7s 录像：H.264 896×640，30/1 fps，172 帧，约 23.2 MB；停止后预览恢复。
  - 后摄（先 AF）5.53s 录像：H.264 1152×896，30/1 fps，167 帧；停止后预览恢复。
  - 解码出的画面内容正确（右侧/下方为 pad 黑边）；ffmpeg 解码开始会报一次
    `missing picture in access unit with size 27`（小 SPS 包），完整解码
    `ffmpeg -v error -i file -f null -` 返回 0；后续可再优化封装/首包。
- 当前仍为“软件 ISP 预览 + 硬件 H.264 编码”，GPU 去马赛克/缩放、硬件 ISP、
  DSP/FastRPC 未接；音频、录时变焦/分辨率切换、HEVC、码率是否生效待完善。

## 14. 2026-12-23 15:36 录像加入麦克风 AAC

- 用户会话的 PipeWire 提供默认源 `内置音频 On-board stereo microphones`；ffmpeg
  在用户环境下用 `-f pulse -i default` 可采集（root 因 Pulse 的 uid 检查不能直接读
  用户 runtime，故真实测试以登录用户运行应用）。
- ffmpeg 输出增加音频：`-f pulse -i default -map 0:v -map 1:a -c:a aac -b:a 128k
  -shortest`，仍用硬件 H.264 视频。A/V 同步以 `-shortest` 对齐。
- 修复跨用户日志权限问题：ffmpeg stderr 从固定的 `/tmp/y700-camera-ffmpeg.log`
  改为 `/tmp/y700-camera-ffmpeg-<uid>.log`。此前 root 的 Xvfb 测试留下同名 root
  own 文件，导致用户会话打开日志 PermissionError、录像按钮静默失败；现在按 uid
  隔离，并在后续测试中确认用户会话成功。
- 用户会话实机（Xvfb 显示、应用以登录用户身份运行）验证：
  - 前摄 13.1 s 录像：H264 896×640 30 fps，394 帧；AAC 48 kHz stereo，614 帧；
    文件 52,299,492 B；`ffprobe` 两条流均存在，完整解码返回 0（仍有首个 SPS
    `missing picture` 警告）。停止后预览恢复。测试文件随后删除（未动用户其他照片）。
  - 应用录时状态提示“正在录像（硬件 H.264 + AAC 麦克风）”。
- 下一步：控制码率/文件体积（当前约 32 Mbps 偏高）、消除或解释首包警告，
  以及更根本的颜色/ISP 工作。

## 15. 原厂 CCM 离线实验（2026-12-23 15:30–15:35，未接入）

- 已从 tuned 文件 symbol 引用链确认：`cc13_ife` / `cc13_bps` 只到身份 CCM
  （`mod_cc13_cct_data` 374/444，CCT 10000K）；**`cc13_ipe` 才引用完整的
  CCT 表**（OV13B10：679/680/681 + 683；S5K4H7：503/504/505）。
  每项是 18 个 float：CCT 区间（如 4800–5800）、9 个 float 的 3×3 矩阵、尾部 0。
  例：OV13B10 4800–5800K 的 679 组矩阵
  `[[1.967,-1.124,0.158],[-0.212,1.507,-0.295],[-0.037,-1.363,2.400]]`。
- 离线原型（`work/camera/ccm_experiment.py`，未跟踪）在本次 rear RAW10
  （4208×3120，exp3180/gain1984）上验证：
  - 矩阵放在当前 gray-world AWB 之后、tone 之前，并做线性/ gamma 域再平衡：
    结果出现强绿色偏色（mean rgb 约 G 高 R/B 10–15%），增加饱和度后更明显；
  - 改为先 CCM 再做 gray-world 或按通道 percentile：仍有明显绿/品红偏色；
  - 因此这批矩阵**尚未接入 driver/app**，不能把“提取到 CCM”当作颜色已修复。
- 结论：下一步必须先把 **AWB / 色彩空间 / ISP 阶段顺序** 对齐原厂（或做灰卡/色卡
  标定），不能把从 tuned 文件拿到的 3×3 矩阵直接套在现有 gray-world 后面。
  当前软件 ISP 的颜色仍基于 gray-world + 低光去饱和；这是已知差距。

## 16. 2026-12-23 15:46 录像对齐/居中与颜色补充实验

- **编码对齐条件更精确**：ffmpeg testsrc 测试 896×612 返回 139（段错误），896×624
  正常；camera PPM 流经 896×624 输出 31 帧、ffprobe 正常。结论：IRIS encoder
  宽度需 128 对齐，高度需 16 对齐（先前 896×640 可用，是因为高度是 16 的倍数）。
  ffmpeg filter 改为
  `pad=ceil(iw/128)*128:ceil(ih/16)*16:(ow-iw)/2:(oh-ih)/2:black`：
  front 896×624（仅 12px 底边），rear 1152×784；画面居中，黑边更小。新 filter
  已直接通过 camera PPM→ffmpeg 流水线验证 896×624/31 帧；AAC 同时录制的 GUI
  完整流程沿用上一节已验证的 Pulse 参数，新尺寸的 GUI 复测尚未做。
- **码率控制试验**：IRIS encoder 暴露 `video_bitrate` (V4L2, default 20,000,000)
  与 `video_bitrate_mode`(VBR) 等控件，但 `ffmpeg -b:v 6M` 运行期间
  `v4l2-ctl -C video_bitrate` 仍读 20,000,000；非录制时 `v4l2-ctl -c video_bitrate=6000000`
  后回读仍是 20,000,000。即当前 ffmpeg / IRIS 路径没有成功调节码率，实测 MP4
  仍约 30 Mbps；不要以“-b:v 6M”为依据声称已限码率。
- **CCM 进一步对比**：矩阵转置（列主序假设）会使图像几乎全黑；前摄也套用
  同一套 CCM 出现严重红/青色偏（即使 gamma 域灰度均衡，视觉仍明显失真）。
  行主序、按 CCT 区间取矩阵的读法正确，但直接套在现有 AWB 输出上不可用；
  颜色调校仍需先做可靠的 AWB/色彩空间匹配或标定。
- **提高低光饱和度试验**：原型把饱和下限从 `(high-low)/80`（rear 4×4 约 0.23）
  提到 `(high-low)/45` 的下限 0.30（rear 约 0.41），并在 gamma 输出后再做一次
  R/B 到 G 的均值对齐。数值上三通道均值更接近（后摄约 124.2/125.1/124.3），
  但样张出现明显品红/绿色彩噪点，视觉并未确定改善，故**没有改默认值**。
  要提升低光色彩，需要真正的降噪/更可靠 AWB，而不是单纯加饱和度。

## 17. 2026-12-23 16:24–16:33 GPU 全分辨率去马赛克（实验性）

- 方案：`y700-cam-gpu.inc` 在动态构建的 y700-cam 里 `dlopen("libEGL.so.1")` /
  `libGLESv2.so.2`，`setenv("EGL_PLATFORM","surfaceless",1)` 后建立 ES3 context；
  输入是 CPU `unpack_raw10` 后的 `uint16_t px`（`GL_R16UI` 纹理），fragment shader
  做 SGRBG 双线性去马赛克、gray-world AWB、低光饱和、tone 与 gamma，直接写入
  GL_RGBA8 FBO；`glReadPixels(GL_RGBA)` 再打包为 RGB PPM。AWB/percentile 统计在
  CPU 上按原 CFA 位置采样（与 CPU 完整路径近似；同一帧无法直接对比）。
- 设备实测 renderer：`freedreno FD650`，`OpenGL ES 3.2 Mesa 26.2.4`（surfaceless
  EGL；freedreno 是 Adreno GPU 内核驱动，不是 llvmpipe）。root 和普通用户都能成功。
- 必须用 `GL_RGBA` readback：`GL_RGB` 使 `glReadPixels` 报 `GL_INVALID_OPERATION`。
  **不能在旧静态 glibc 二进制中 dlopen EGL**（实测段错误）；当前设备 helper 改为
  动态构建（`aarch64-linux-gnu-gcc -O2 -o y700-cam y700-cam.c -lm -ldl`），
  CPU-only 仍可用同样的动态二进制。
- 设备计时（`--no-ae --exposure 3180 --gain 1984 --focus 512 --iters 1 --full
  --rotation 0 --out /dev/null`，rear 4208×3120）：CPU 四次 865/738/752/754 ms；
  GPU 630/688/656 ms（另一次 run 的 subprocess 在 60s 外部 timeout 才返回，
  但日志已打印 snapshot 完成，怀疑 EGL/进程退出等待；app 有 20s 超时回退）。
  快 ~80–150ms，不是数量级提升。front rot270：GPU 754ms vs CPU 723ms（基本相同）。
  比较解析力需同帧；跨帧噪声使直接 PSNR 只有 19.61，但 16×16 降采样后 PSNR
  36.94（结构/色调一致），旋转输出尺寸一致。
- 应用：`_photo_worker` 先运行带 `--gpu` 的 full snapshot（20s 超时），任何失败/超时
  回退 CPU；拍照结束的 stderr 日志会打印 `photo: gpu|cpu demosaic, WxH -> path`。
  Xvfb 以登录用户实点“拍照”（前摄，3264×2448）：日志确认 `photo: gpu demosaic`，
  新 JPEG 2,039,100 B、预览恢复。后摄 app 实点失败：`_stop_preview` 后新的 full
  helper 在 `v4l2_stream` 触发 kernel WARNING `v4l2-subdev.c:484 call_s_stream`
  并睡在 `vb2_core_dqbuf`，还没有走到 GPU；这是已有的 preview→snapshot 时序竞态，
  本次未修复，需下一轮处理（不要把它误判成 GPU 问题）。测试 photos / Xvfb 包已清理。

## 18. 2026-12-23 16:35–16:37 preview→snapshot V4L2 竞态修复

- 复现：Xvfb 以用户运行，切到后摄预览（`--autofocus`）等 16s，点击拍照；app
  `_stop_preview` 直接 SIGTERM 预览 helper，新 full helper 在
  `v4l2_stream(1)` 触发 `v4l2-subdev.c:484 call_s_stream` WARNING（某个 subdev
  的 `s_stream_enabled` 仍为 true），随后 `VIDIOC_DQBUF` 永久阻塞。
- 根因方向：预览 helper 被 SIGTERM 直接杀死，没有走正常的 streamoff/close 路径；
  仅靠进程退出释放 V4L2 fd 不足以保证每个 subdev 的 streaming 状态清零。
- 修复（用户态、无硬件参数改动）：
  - `preview_frames()` 安装 `SIGTERM`/`SIGINT` handler，只置 `stop_requested`；
    预览循环检查该标志，退出后照常调用 `v4l2_stream(&ctx,0)` 和 `v4l2_close()`。
  - `v4l2_dequeue_copy()` 在 `VIDIOC_DQBUF` 前先 `poll(fd,POLLIN,3000ms)`；
    超时返回 -1，不再无限睡在 `vb2_core_dqbuf`。
- 同样流程复测（Xvfb 用户；启动→切到后摄预览等 16s→点拍照）：
  - 日志：`photo: gpu demosaic, 4208x3120 -> .../IMG_20261223_083640.jpg`
  - JPEG 6,952,483 B；新预览 helper 正常运行；没有再出现新的 call_s_stream
    WARNING（dmesg 末尾仍是修复前的旧 trace）。测试照片/Xvfb 包已清理。

## 19. 2026-12-23 16:40–16:43 GPU bin4 预览试验（功能可行，但未启用）

- 扩展 `y700-cam-gpu-bin4.inc`：把 `--gpu` 也用于 4×4 预览。输入改为原始
  MIPI RAW10 字节 `GL_R8UI` 纹理（宽 = stride，高 = raw height）；shader 解码
  每个 4×4 块的 20 个 raw 字节并算 binned R/G/B + tone/gamma，输出前旋转；
  CPU 只做 1/4 采样块的 AWB/tone 统计，不走 `demosaic_raw_bin4` 的 16M 字节逐字节
  解码循环。`GL_RGBA` FBO readback 成功。
- 直接设备验证（root）：
  - front `--gpu --preview --iters 30`：成片 816×612（默认旋转 270° 后 612×816），
    `isp(gpu bin4)` 日志正常，无 GL error。
  - rear 同样成功，1052×780（旋转 90° 后 780×1052）。
  - 视觉内容正确（方向与 CPU 默认旋转一致）；GPU 路径 tone 统计因采样不同
    与 CPU 略有差别（例如 front tone low 96.9 vs 80.9），不是同帧一致。
- **没有获得 CPU 加速**：helper 预览 2 秒的 CPU ticks（100Hz；越大越耗 CPU）：
  front CPU 106 vs GPU 123；rear CPU 127 vs GPU 137。GPU 上传/统计/回读和
  `glFinish` 的 CPU 开销超过了去马赛克节省；app 的预览仍走 CPU bin4 路径（未传
  `--gpu`）。`--gpu` 目前只用于应用的全幅 still 拍照；bin4 GPU 仅保留作实验选项。

## 20. 2026-12-23 17:04–17:10 后摄 CFA 纠正（BGGR）与快速开启

### 20.1 后摄颜色：前端是 GRBG，后摄是 BGGR

- 症状：用户报告后摄红色几乎变绿、黑红物体发绿；前摄正常。原 helper 把前、后摄
  都按 `SGRBG`（2×2: G R / B G）解马赛克。
- 证据：主线 `ov13b10.c` 的 `SGRBG` 模式表 V_WIN_OFFSET `0x3813=0x09`，本机 vendor
  `TXD_ov13b10` init 表是 `0x3813=0x08`（其余窗口/翻转相同，0x3820=0x88,
  0x3821=0x00）；少一行意味着活动区起始行奇偶翻转，正确输出 Bayer 相位变成
  **BGGR**（B G / G R）。这也解释了此前 gray-world 下“绿色通道均值反而最低”。
- 修改：`camera_desc` 加 `cfa_bggr`（front 0、rear 1），所有解马赛克路径按它选
  通道：`demosaic_binned`（bin2/bin4）、`demosaic_raw_bin4`、`demosaic_full`、
  GPU full / bin4 shader、以及自动对焦的 luma block 采样。未改任何传感器寄存器。
- 当前照验证：同一后摄场景约 20 帧预览均值从旧
  RGB≈(119.5, 124.0, 120.0)（G 最高、绿偏）变为
  ≈(121.4, 118.1, 121.3)（G 不再最高）；用户报告红→绿主要由此解释。尚未用
  红色实体靶做同帧人工确认，需用户用实际红色物体目视确认。

### 20.2 切换/打开慢：预览不再每次跑自动对焦（策略已被第 21 节取代）

- 原因：`_spawn_preview` 每次切到后摄都传 `--autofocus`，helper 先做 9 coarse +
  9 fine 的 VCM 扫描（每次 set focus + 85ms settle + 3 帧 drain）。实测后摄预览
  首帧：带 AF **2.69 / 2.67 s**，不带 AF **0.529 / 0.543 s**。
- 修改：正常打开/切换/旋转/拍照后恢复预览都不再传 `--autofocus`；只有用户点
  “重新对焦”时才传。helper 成功后把最后 DAC 写入 `/tmp/y700-cam-focus-<uid>`，
  无 AF 的后摄预览启动时读回该值并设置 V4L2_CID_FOCUS_ABSOLUTE；无缓存时用
  VCM 驱动默认值 512。全幅拍照仍保留 `--autofocus` 以保证最高画质。
- Xvfb 登录用户验证：启动→切后摄，约 2 s 内出现 1052×780 预览（23.2 fps 初始
  统计），pgrep 参数为 `--camera rear --preview --iters 0 --rotation 0 --out -`
  （无 `--autofocus`）。点击“重新对焦”后进程参数确实带 `--autofocus`，完成后
  `/tmp/y700-cam-focus-1000` 写入 640；再切前摄→切回后摄，1.1 s 截图已显示后摄预览
  且新进程无 `--autofocus`。
- 对焦质量抽查（当前场景、固定曝光）：DAC 384/480/512/640 的 Laplacian 方差
  3162/3448/3319/3609，640 略高，自动对焦结果 640 合理。测试用 Xvfb/包已清理。

## 21. 2026-12-23 17:35–17:55 对焦重做：模糊绿边评分 + 64-DAC 爬山 + 首帧先出

用户反馈颜色/打开速度正常，但画面糊，且“重新对焦”无效。20.2 默认不 AF + 缓存
命中旧 DAC 会使焦点停留在旧位置；而旧 AF 评分本身也不可靠。

- **旧 AF 为什么错**：旧 `raw_sharpness` 用 16×16 block luma 的相邻均值差平方。
  对当前细密网罩/网格场景会与周期纹理混叠；即使固定曝光，AF 日志也在 DAC 56/128/
  448/640/768 间跳，sharpness 6 到 13 波动。大跨度 set focus(85ms+sleep)+drain
  2 帧也无法稳定读到稳定焦点（长 settle 测试中 250ms 仍偶发选错）。
- **新评分**：从 RAW 取半分辨率绿色平面（按 BGGR/GRBG 正确位置），连续跑两遍
  5-tap Gaussian（sigma≈1.4）后计算全图中央差分梯度平方均值。
  回归方法：用固定曝光采集的 30 帧/焦点预览，在真实清晰范围约 448–576 DAC 处
  blur+meanSq 出现明确峰值，而错误的 896/1023 明显低；直接把窗口/图像存盘并用
  sigma=1.5 的同类指标也能复现（例如 448/512/576≈10.47/10.59/10.55，320≈8.53，
  896≈7.01）。该指标对噪声不敏感，不再受块采样相位影响。
- **搜索**：从 `/tmp/y700-cam-focus-<uid>` 缓存（无则 512）最近的 64-DAC 格点出发，
  评估左右邻点，朝分数更高方向走 64 DAC 一步，直到两边都不再提高。
  典型 4–6 次评估，不再固定 18 点扫描；缓存错仍可沿坡度爬到峰值。成功 DAC
  写回缓存。`Y700_AF_SETTLE_MS`（默认 250）和 4 帧 drain 可在调试时覆盖。
- **曝光**：AF 请求且未强制 gain 时，后摄初始 gain 用 `cam->gain_max`（0x7c0），
  避免之前 AF 在 gain 992 的暗帧上评分；AE 仍会在首帧后把曝光补到 3180。
- **首帧先出**：`preview_frames` 不再在流开始前阻塞做 AF。后摄 preview 每帧循环
  先取第一帧（用缓存/默认焦点）、正常写 PPM 给 app；`frame_no==1` 后在同一个流上
  执行 hill-climb，设最终 focus/write cache，然后才继续输出后续帧。
  app `_spawn_preview` 恢复对每次后摄 preview 都传 `--autofocus`。
- 实测（以登录用户直接读 helper stdout）：
  - 首帧 **0.494 s / 0.523 s**；第二帧（AF 完成后）在 **1.375 s / 1.125 s** 后到达；
    总到清晰帧 1.868 s / 1.648 s。
  - 缓存从 512→448 的首次运行选中 **448**；缓存已是 448 时第二次仍选 448。
  - Xvfb 用户：切到后摄 0.9s 截图已显示缓存帧（`--autofocus` 在运行）；2.9s
    后为 AF 后 sharper 预览，1.5fps 是 2s 窗口内包含 AF 停顿所致；4s 后恢复。
    点“重新对焦”后进程仍带 `--autofocus`，完成后缓存 448，循环继续运行。
  - 全幅 GPU 拍照回归：`--full --gpu --autofocus` 2.64s，AF eval 448→384→512→576，
    选中 512，`isp(gpu)` 输出 4208×3120 正常。
- 未改传感器/VCM 寄存器；测试用 Xvfb/包已清理。
