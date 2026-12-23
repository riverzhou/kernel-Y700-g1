# Y700 原厂 ISP/DSP 架构与主线硬件加速调研

日期：2026-12-23。范围：只读分析本机原厂镜像/设备树、参考的 SM8250 下游 camera 驱动源码、当前主线设备与公开资料；**本轮没有刷机、没有给相机硬件写新参数**。

## 0. 结论摘要

1. **原厂不是“在 CPU 上做 ISP”。** 原厂 SM8250 camera 硬件至少有 IFE(VFE480)/CSID、BPS、IPE、JPEG、A5 camera ICP（`CAMERA_ICP.elf`）等块；CamX HAL 调度这些块，kernel 的 `cam_icp`/`cam_isp`/`cam_cdm`/`cam_cpas`/`cam_smmu`/`cam_req_mgr` 提供驱动和 HFI 到 A5 固件的通道。AWB/AE/AF 等控制算法在 vendor 用户态 CamX 中；统计/配置通过 hardware 块与内核传递。
2. **当前主线能直接用的只有 CAMSS 的 raw 路径。** 主线 `drivers/media/platform/qcom/camss` 在我们的 SM8250 上枚举出 CSIPHY3/1 → CSID → VFE0..3 的 RDI0..2 raw video 节点；`media0` 没有 PIX 输出节点，也没有 IPE/BPS/A5/ICP 设备或驱动。主线 CAMSS 文档也只描述 old SoC 的 RDI raw dump 与部分 PIX 功能；对 SM8250 我们没有上游 IPE/BPS/ICP 驱动可用。
3. **原厂 IPE/BPS/ICP 是一条真正存在的硬件加速路径，但要把它们搬到主线，等于移植一整套下游 camera 驱动栈 + HFI 固件接口 + DT/时钟/电源/SMMU/总线。** 不是打开几个 Kconfig 或 V4L2 控件；风险/工作量远大于软件 ISP。
4. **近期可用的“硬件加速”**：已经接入的 IRIS 视频编码器（`/dev/video15`, H.264）是确定的硬件编码；CAMSS VFE/CSID/CSI 本身也是硬件前端；GPU 可以通过 libcamera 的 EGL software ISP 路径做去马赛克/3A，但那仍是“软件 ISP 跑在 GPU 上”，不是 Spectra IPE 硬件 ISP。
5. **DSP/FastRPC 不能直接当相机 ISP 用**：原厂 HAL 确实需要 `libcdsprpc.so`/`libcvp2.so` 并调用 `remote_handle64_*`，但 `CAMERA_ICP.elf` 由下游 `cam_icp`/HFI 驱动控制，不是主线 FastRPC 通用接口；主线虽暴露 `/dev/fastrpc-cdsp`，没有相机 ICP 固件加载/HFI/共享内存协议和配套 DT。
6. **颜色（之前已实验）**：原厂 tuned 文件的 CCM 不能直接接在现有 gray-world AWB 后（会绿/青/红偏），这一点在新的 ISP/DSP 工作里仍然是前置依赖，而不是靠硬件加速自动解决。

## 1. 原厂证据：源码、设备树、固件和 HAL

### 1.1 设备树（本机 stock DTB 反编译）

来源：`work/stock-base-0.dts`（从本机原厂镜像提取/反编译；只读）。

- `qcom,cam-isp` compatible `qcom,cam-isp`, arch-compat `ife`, status `ok`。
- `qcom,csid0@acb5200` / `csid1@acc4200`：`compatible="qcom,csid480"`, IFE0/IFE1 的 regulator/clock 通道；`qcom,ife0@acb4000` / `ife1@acc3000`：`compatible="qcom,vfe480"`, reg 0xacb4000/0xacc3000 size 0xd000。还有两个 lite VFE/CSID（cell-index 2/3）。
- `qcom,cam-icp`：`compat-hw-name = "qcom,a5", "qcom,ipe0", "qcom,bps"`, `num-a5=1,num-ipe=1,num-bps=1`, status `ok`。
- `qcom,a5@ac00000`：三个 reg 区（qgic/sierra/csr），中断 0x1cf，`fw_name = "CAMERA_ICP.elf"`，clock `icp_ahb_clk`/`icp_clk_src`/`icp_clk`，status `ok`。
- `qcom,ipe0`：reg `0xac9a000+0xc000`, reg-name `ipe0_top`, supply `ipe0-vdd`, clocks `ipe_0_{ahb,areg,axi,clk_src,clk}`, status `ok`。
- `qcom,bps`：reg `0xac7a000+0x8000`, supply `bps-vdd`, clocks `bps_{ahb,areg,axi,clk_src,clk}`, status `ok`。
- `qcom,jpegenc@ac53000` / `jpegdma`；`qcom,cam-jpeg` status `ok`。
- `qcom,cam-cpas@ac40000` 的 `client-names` 明确列出 `ife0..6`, `ipe0`, `bps0`, `icp0`, `jpeg-enc0`, `jpeg-dma0`, `fd0` 等；SMMU 有 `msm_cam_icp_fw` label `icp`、`msm_cam_smmu_icp`、`msm_cam_smmu_jpeg`。
- GDSC：`bps_gdsc`、`ipe_0_gdsc` 等电源域存在。

这些是**本机硬件存在的直接证据**；当前主线 Y700 DTS 没有这些节点/驱动，只添加了 CAMSS/CCI 与传感器（0057–0061 patches）。

### 1.2 下游 reference SM8250 camera 源码（`y700-ref-lwz-kernel/techpack/camera`）

只读参考目录（未合并进当前 7.3.10 mainline 树）：

- `drivers/cam_isp`：IFE/VFE 硬件相关（CSID/VFE、CDM 配置）。
- `drivers/cam_icp`：`cam_icp_context.c`, `cam_icp_subdev.c`, `hfi.c`；`icp_hw/a5_hw`, `icp_hw/ipe_hw`, `icp_hw/bps_hw`, `icp_hw/icp_hw_mgr`。
- `drivers/cam_cdm`, `cam_cpas`, `cam_smmu`, `cam_req_mgr`, `cam_jpeg`, `cam_lrme`, `cam_fd` 等。
- `cam_icp/fw_inc/hfi_session_defs.h` 定义 BPS/IPE 命令 opcode（`BPS_CONFIG_IO`, `BPS_FRAME_PROCESS`, `IPE_CONFIG_IO`, `IPE_FRAME_PROCESS`, wait-for-IPE/BPS 等）；说明 A5 固件负责调度 IPE/BPS。
- `cam_icp/fw_inc/hfi_intf.h` 定义 HFI memory（qtbl/cmd_q/msg_q/dbg_q/shmem 等）和 `cam_hfi_init`；这是专用 firmware/HFI 协议，不是普通 V4L2。
- `techpack/camera/config/konacamera.conf` 等指向 SM8250/Kona 下游 camera 配置（参考树）；`tb9707f_defconfig` 里 `# CONFIG_MSM_CAMERA is not set`（该参考内核的默认配置未启用 camera，但不表示 stock Android kernel 没启用；我们以 stock DTB/固件和 vendor HAL 为直接证据）。

### 1.3 原厂固件

- 本机 `/vendor/firmware/CAMERA_ICP.elf`（vendor-fs 中 3.7 MB）字符串包含 `BPS_CDM`, `IPE0_CDM`, `IPE1_CDM`, `IPE_BPS_WR`, `IPE_0_RD`, `EnqueueBpsWaitForIpe`, `EnqueueIpeWaitForBps` 等，内部源路径如 `fw_core/HLD/API/src/api_imp_bps.c` / `api_imp_ipe.c`。
- 因此原厂把 IPE/BPS 的 frame process 调度放进 A5 camera ICP 固件；不是由 CamX 直接逐寄存器写 IPE/BPS。

### 1.4 vendor HAL 库

- `/vendor/lib64/hw/camera.qcom.so`（8.6 MB）是 CamX camera HAL。
- `readelf -d` 的 NEEDED 包含 `libcdsprpc.so`、`libcvp2.so`、`libcvp_common.so`、`libcamxfdengine.so`、`libcamximageformatutils.so`、`libcamxncs.so`、`libcamxstatscore.so` 等。
- 未定义符号包含 `remote_handle64_open/invoke/close` 以及 `cvpCreateSession`, `cvpStartSession`, `cvpDme_Async`, `cvpStopSession`, `cvpDeleteSession` 等；说明 vendor 相机栈有 FastRPC/CDSP 与 CVP（Computer Vision Processor）相关路径，但仅凭导入符号不能断定所有默认拍照/预览都使用 DSP。
- `/vendor/bin/hw/android.hardware.camera.provider@2.4-service_64` 是 HIDL provider；init rc 由 `user cameraserver`, `group audio camera input drmrpc oem_2907` 运行，写 `/dev/cpuset/camera-daemon/tasks`。CamX 在用户态负责 3A（AE/AWB/AF）和管线配置，kernel 负责硬件队列/固件。
- 本机 vendor 还有 `libcamxifestriping.so`, `libcamxtintlessalgo.so`, `libcamxswprocessalgo.so`, `libcamera_nn_stub.so`, `/lib/rfsa/adsp/libcamera_nn_skel.so` 等（相机相关算法/Neural Network stub），进一步表明 vendor 栈是“CamX 用户态 + HFI/ICP + CDSP/CVP”的混合体；不宜把某一算法一概说成 CPU 或 DSP。

### 1.5 原厂想用的高价值硬件块及现状

| 原厂块 | 作用 | 当前主线状态 |
|---|---|---|
| CSIPHY/CSID | MIPI D-PHY / CSI-2 解码 | 已用：CAMSS 驱动，sensor 可出 30fps RAW10 |
| VFE480 (IFE) | FE：黑电平、LSC、Bayer 前处理/统计等；RDI raw dump | 驱动存在；设备只暴露 RDI0–2 video 节点；**未用 VFE 内部 ISP 流水线/PIX 输出，也没有 3A** |
| BPS | Bayer Processing Segment（IFE 后级：线性化/LSC/ABF/GTM/Gamma 等） | **无主线驱动/DT/固件接口**，只找到 stock DT/下游源码/固件证据 |
| IPE | Image Processing Engine（ANR/ASR/CV/CCM/GTM/TF 等后处理） | **无主线驱动/DT/固件接口** |
| A5 camera ICP | 跑 CAMERA_ICP.elf，调度 BPS/IPE、HFI 命令 | **无主线驱动/DT/固件加载**；主线 FastRPC 不能直接替代 |
| JPEG enc/dma | 硬件 JPEG | 主线未接 camera JPEG 子块；当前用 Pillow/CPU 编码 |
| CDSP/CVP FastRPC | vendor 高级视觉/相机算法 | 主线有 FastRPC 设备，但无 camera ICP/CamX 协议、固件 load 链；不能直接用 |

### 1.6 当前主线设备实测（只读）

- `media-ctl -d /dev/media0 -p` 可看到 `msm_vfe0..3` 及 `msm_vfeN_rdi0..2`，没有 `msm_vfeN_pix` 实体。
- `/dev/video0..13` 名称全为 `msm_vfeN_videoM`（RDI raw 输出）；`/dev/video14/15` 是 IRIS codec（decoder/encoder），不是 camera ISP。
- `/sys/firmware/devicetree/base/soc` 下只有 `camss@ac6a000`、CCI、传感器节点；没有 A5/IPE/BPS。
- `ls /dev` 没有 camera ICP/HFI 节点；没有 `cam_isp`/`cam_cdm` 等下游驱动注册。
- 当前内核配置：`CONFIG_VIDEO_QCOM_CAMSS=y`, `CONFIG_VIDEO_QCOM_IRIS=y`；没有 `MSM_CAMERA`/techpack camera 选项。

## 2. 公开资料：其他厂商/开源是如何做 ISP/3A 的

> 以下为 2026-12-23 检索的公开页面；外部 URL 仅作资料引用。

### 2.1 主线 Linux 上的 Qualcomm CAMSS

- [Linux kernel docs: Qualcomm Camera Subsystem driver](https://docs.kernel.org/admin-guide/media/qcom_camss.html) 说明上游 CAMSS 驱动主要由 CSIPHY、CSID、ISPIF、VFE 组成；VFE 有 RDI raw dump 和 PIX 处理通路，但文档描述的只到旧 SoC（8916/8996）能力；3A/颜色控制不在内核驱动里。
- SM8250 的 VFE480 上游支持是后加的；在我们这版内核，`camss-vfe-480.c` 只注册 RDI 输出，未能在 media graph 中看到 PIX 输出。主线 CAMSS 生态的常见做法是：**kernel 出 RAW + 用户态 3A/ISP（libcamera simple pipeline / soft ISP）**；Qualcomm 原厂 Spectra IPE/BPS 驱动没有进入主线。

### 2.2 libcamera simple pipeline / software ISP / GPU

- libcamera 的 `simple` pipeline 适配无完整硬件 ISP 的 sensor：exposure/gain/focus 控制走 V4L2，去马赛克/AGC/AWB 等由软件 ISP 完成；有 [软件 ISP 与 raw stream 的系列](https://patchwork.libcamera.org/cover/24710/)，2025–2026 的 patch 系列出现 [`debayer_egl`](https://lists.libcamera.org/pipermail/libcamera-devel/2025-October/053810.html#1) 让 GPU（EGL）承担去马赛克。
- 本机实际运行 libcamera 0.7（previous 条目的 `cam`/SimplePipeline）时，日志显示 `Debayer debayer_egl.cpp` 被加载并走 EGL/GPU 路径（2026-12-23 16:18 复测 `cam -c2 -C4`：`DEBUG Debayer debayer_egl.cpp:589 Available fragment shader texture units 16`，且逐帧出现 CCM/black-level/gamma/contrast shader uniform）；前摄可用 30fps 出流；后摄因缺 `CameraSensorHelper`/tuning 而偏暗。**这是一条可用的 GPU 加速路径，但它仍然是 software ISP，不是 Spectra IPE。**
- 参考：[libcamera v11 GPUISP default 讨论](https://lists.libcamera.org/pipermail/libcamera-devel/2026-January/056148.html#1), [libcamera DebayerEGL 源码页](https://git.gitlab.arm.com/media/isp/libcamera/-/blob/a75d59f196dbb2cf1ba59eb260e54ce93a58e44b/src/libcamera/software_isp/debayer_egl.h#1)

### 2.3 Raspberry Pi PiSP（硬件 ISP 的“主线正确姿势”）

- [Linux kernel docs: Raspberry Pi PiSP Back End](https://docs.kernel.org/admin-guide/media/raspberrypi-pisp-be.html)：PiSP BE 是内存到内存的硬件 ISP；kernel 暴露 input/output/config video nodes + ISP subdev；低层 tiling/参数计算由开源 `libpisp` 完成；完整 pipeline 由 libcamera 的 Raspberry Pi 支持实现。
- 对比 Y700：Broadcom/Pi 平台把 ISP 编程模型、参数 buffer 和驱动都上游化，3A 参数由 userspace 库生成；Qualcomm SM8250 的 IPE/BPS 没有对应上游驱动，因此无法直接用同一种方式。

### 2.4 Rockchip RKISP1 / NXP i.MX8MP

- [RKISP1 V4L2 metadata formats](https://docs.kernel.org/userspace-api/media/v4l/metafmt-rkisp1.html)：RKISP1 kernel 驱动通过 `V4L2_META_FMT_RK_ISP1_PARAMS` 接收 userspace 的 ISP block 配置（BLS/LSC/AWB gain/Demosaic/CCM/GOC/DPF 等），通过 `RK_ISP1_STAT_3A` 把 AE/AWB/AF/直方图统计送回 userspace；**3A 算法由 userspace 库执行软件控制回路**。同页面列出 `RKISP1_V_IMX8MP`，i.MX8MP 也属于这条驱动家族。
- 对 Y700 的启示：这是“ISP 硬件在 kernel 下游、3A 在用户态”的典型；前提是内核有 IPE 等价驱动和完整参数/统计 ABI，我们当前没有。

### 2.5 MediaTek / 其他

- LKML 2025 有 [MediaTek ISP7.x camera system support](https://lkml.iu.edu/2507.0/08527.html) 的 patch series，说明主要 SoC 厂商也在陆续把硬件 ISP 驱动/管线送上游；但具体到 SM8250 Qualcomm 的 IPE/BPS 没有看到对应的主线驱动。
- postmarketOS 的 [Camera wiki](https://wiki.postmarketos.org/wiki/Camera) 记录大量 Qualcomm 设备的 mainline 相机仍依赖 libcamera/soft ISP 或尚未可用；其做法是 sensor driver + libcamera tuning，而非直接运行 Android CamX。
- 高通公开的 [Spectra 480](https://docs.qualcomm.com/doc/80-88500-4/topic/124_Qualcomm_Spectra_480.html?product=1601111740013082) 与 [RB5 Capture Subsystem 资料](https://developer.ridgerun.com/wiki/index.php?title=Qualcomm_Robotics_RB5/Capture_Subsystem/Software_Capture_Components&diff=cur&oldid=60793) 介绍了 IFE/BPS/IPE/CVP/ICP 的角色与 vendor 软件框架；这些接口属于 downstream Android 软件栈，不是主线 ABI。

### 2.6 归纳

- **Raspberry Pi / Rockchip / NXP i.MX8MP**：kernel 内有硬件 ISP 驱动 + V4L2 params/stats 元数据接口；3A 和调优在 userspace（libcamera/libpisp/rkaiq 等）。
- **Qualcomm 主线**：目前可用的是 CAMSS（raw/VFE RDI 或较老的 PIX）和 libcamera simple soft ISP；Spectra 的 BPS/IPE/A5 固件栈仍在 downstream Android。
- **Qualcomm 原厂**：CamX userspace（3A/配置/算法）+ downstream kernel camera drivers + CAMERA_ICP.elf A5 固件 + 可能 CDSP/CVP FastRPC。
- 因此要在 Y700 主线“彻底用起 ISP/DSP”，现实路径不是配置，而是**移植/重写下游 cam_icp/cam_isp/cam_bps/cam_ipe 驱动 + DT + HFI/固件协议**；折中是 GPU software ISP（libcamera EGL）或把 GPU 引入自研软件 ISP。

## 3. 对 Y700 的可选路线与工作量/风险

### 路线 A（低成本、可逆）：GPU software ISP
- 用 libcamera SimplePipeline 的 EGL debayer 代替 CPU demosaic，或给自研 `demosaic_raw_bin4` 写 GLES 计算 shader。
- 需要给两摄补 libcamera `CameraSensorHelper` + tuning（后摄缺这个所以暗），或者扩展自研 EGL 程序。只改用户态、不碰寄存器，风险低。
- 收益主要是释放 CPU 给录像/降噪/颜色；当前预览已被 30fps sensor 节奏封顶，单独换 GPU 对帧率上限影响有限。
- 验证：同场景对比 CPU/GPU 输出、颜色、人工观感与 CPU 占用/功耗；保留当前 helper 回退。

### 路线 B：只读研究 + 实验性 VFE PIX/增强路径
- 先从 LKML `SM8250 CAMSS` 支持和旧 SoC 的 PIX 代码对比 `camss-vfe-480.c`，确认是否有可上游化的 PIX 寄存器序列；只读源码/反汇编核对，不能猜寄存器。
- 若只做 PIX 多一个 raw 输出，不会自动得到 3A/颜色；VFE 内的 ISP pipeline 与统计、3A 接口需要另外的协议。
- 风险：改动 camss 可能影响当前 RDI 与录像；必须有独立的测试镜像、boot_a 回滚和逐项回归。

### 路线 C（大工程）：移植 downstream camera ICP/IPE/BPS
- 从 `techpack/camera/drivers/cam_icp` 等移植大量下游代码，补 DTS（a5/ipe0/bps、GDSC、clock、interconnect、SMMU、CPAS）；需要 HFI、firmware load、共享内存、I/OMMU、以及匹配 HAB/固件的安全加载。
- 规模证据：reference 树的 `techpack/camera/drivers/cam_icp` 有 13 个 `.c` + headers，合计约 13,065 行；整个 `techpack/camera` 的 C/H 约 159,641 行。当前主线树 `/home/<user>/y700/linux/techpack` 不存在，`drivers/staging/android` 也不存在；cam_icp 还依赖 cam_cpas/cam_smmu/cam_req_mgr/cam_mem_mgr 等一大批下游基础设施。
- 这不是单纯的“打开硬件”；必须核对 stock DTS 的时钟/电源/权限，逐步 bring-up，任何未验证值都不能写。工作量和失败风险都高。
- 建议先做静态可行性 spike：试图在 off-tree 编译 `cam_icp` 看缺少哪些上游 API/依赖，不加载到设备；确认后再谈小范围硬件 enable。

### 路线 D（不推荐）：FastRPC 直调 vendor DSP/CVP
- 原厂 HAL 依赖 `libcdsprpc.so`、`libcvp2.so` 和 A5 camera ICP 专用 HFI；主线有 `/dev/fastrpc-cdsp` 但没有 camera ICP 固件加载协议、NDA 固件接口和 DT 资源。直接搬 Android 库到 Ubuntu 不可行且风险高。

## 4. 本轮实际验证/产物

- 只读：未修改内核、未刷新镜像、未打开/时钟化新的硬件块。
- 本机证据：
  - `work/stock-base-0.dts` 的 `qcom,cam-icp`, `qcom,a5@ac00000`, `qcom,ipe0`, `qcom,bps`, `qcom,cam-isp`, `ife0/ife1`, `jpegenc` 等节点（stock DTB 反编译）。
  - `/home/<user>/y700/vendor-fs/firmware/CAMERA_ICP.elf`（3.7MB，含 BPS/IPE CDM 与 Enqueue* 字符串）。
  - `/home/<user>/y700/vendor-fs/lib64/hw/camera.qcom.so`（NEEDED: libcdsprpc.so, libcvp2.so 等；未定义符号 remote_handle64_open/invoke/close、cvpCreateSession 等）。
  - `/d/GitHub/y700-ref-lwz-kernel/techpack/camera/drivers/{cam_icp,cam_isp,cam_cdm,cam_cpas,cam_smmu,cam_req_mgr,...}` 与 `cam_icp/fw_inc/hfi_session_defs.h`。
  - 主线 `drivers/media/platform/qcom/camss/camss-vfe-480.c` / `camss-vfe.h` / `Documentation/admin-guide/media/qcom_camss.rst`。
  - 当前设备 `media-ctl -d /dev/media0 -p` 只有 `msm_vfeN_rdi0..2`、没有 PIX 输出实体；`/sys/firmware/devicetree/base/soc` 只有 `camss`；无 `/dev` camera ICP/HFI 节点。
- 外部链接见第 2 节（2026-12-23 检索）。

## 5. 对下一步的具体建议

1. 先做 **路线 A 的 GPU 去马赛克/缩放**：把自研软件 ISP 的热点（去马赛克/缩放/颜色矩阵）尝试迁到 EGL/GLES；保证画质至少不降、CPU 占用下降。它符合“尽可能用 GPU”，且不牺牲稳定性。
2. 并行调研 **路线 C 的可行性**：读通 techpack `cam_icp` 的 firmware load/HFI 初始化/时钟电源；用 off-tree 编译探明缺口，再评估是否值得做一个独立测试内核实验；没有充分证据前不往当前设备写寄存器或启用新电源。
3. 颜色继续走“粗略可用”即可，不再追求精调：当前 gray-world+低光去饱和是稳定默认；原厂 CCM 表已提取但不能直接套用，记录为后续可选研究。
4. 录像已有硬件 H264+AAC；若要做 GPU 加速的 YUV/scale/降噪，可在路线 A 里一并评估。

## 6. cam_icp/cam_isp off-tree 依赖扫描（2026-12-23 16:48）

工具：`rootfs/camera/cam_icp_depcheck.py <reference-techpack-camera> <mainline-linux>`（只读，不编译/不加载）。

- 参考源码是 **Linux 4.19.157** 的 `techpack/camera`；当前主线是 **7.3.10-y700**。
- `techpack/camera/{drivers,include}`：**331 个 .c/.h，159,641 行**；所有子目录
  （cam_icp/cam_isp/cam_cdm/cam_cpas/cam_smmu/cam_req_mgr/cam_sync/cam_sensor_module/
  cam_jpeg/cam_fd/cam_lrme/cam_cust/cam_utils/cam_core）由同一个
  `CONFIG_SPECTRA_CAMERA=y` 开关编译，没有只选 ICP 的独立开关。
- `cam_icp` 自身：13 个 `.c` + headers，约 13,065 行；包含 9 处 `cam_icp_hw_mgr_intf.h`
  等对其它 camera 模块的依赖。它不是可独立加载的模块。
- 对当前主线与 reference 做 include 解析（本地头文件按 basename 索引；主线仅扫
  include/arch headers）：仍缺 **13 个 header 名字、26 处引用**，涉及 **22 个
  camera 源文件**。缺失清单：
  `linux/of_gpio.h`(9), `dt-bindings/msm/msm-camera.h`(4), `linux/msm_ion.h`(2),
  `linux/dma-contiguous.h`(2), `linux/msm-bus.h`, `linux/ion.h`, `linux/ion_kernel.h`,
  `linux/leds-qpnp-flash.h`, `linux/msm_dma_iommu_mapping.h`, `linux/dma-iommu.h`,
  `soc/qcom/secure_buffer.h`, `synx_api.h`, `soc/qcom/cx_ipeak.h`。
- 这还只是“头文件存在性”；参考树为 4.19，主线为 7.3，缺少的子系统 API、
  `techpack/camera` 顶层 Kbuild/Kconfig 接入、`CONFIG_ARCH_KONA` 等都需要重写/适配。
- 结论：把原厂 IPE/BPS/ICP 当普通 off-tree module 加载不可行；至少要做
  “临时克隆主线树 + 引入 techpack + 适配上述 API + DT 改动”的大工程 spike。
  本轮没有对当前内核/设备做任何此类编译或加载。
