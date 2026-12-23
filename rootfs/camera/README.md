# Y700 相机用户态

本目录是 Y700 相机 bring-up 的自有用户态。当前主线没有 SM8250 CAMSS 的
可用硬件 ISP/3A；所以用一个小型 C helper 驱动 mainline V4L2，再做
软件去马赛克/自动曝光/白平衡（完整 still 可选 EGL/GLES GPU 去马赛克），
并由 GTK4“Y700 相机”窗口显示和保存 JPEG。
libcamera 0.7 已可枚举/出流，但缺 sensor helper 和调优文件，后摄偏暗，
仅作实验，不是本应用依赖。

- `y700-cam.c`：V4L2 media pipeline、AE/增益、白平衡、预览默认 4×4 binning 去马赛克
  （`--preview-bin 2` 可回 2×2）、gamma LUT、
  静态拍照用全分辨率双线性去马赛克、gamma/色调、GT9768 自动对焦（粗/细 DAC +
  块梯度）和 PPM 输出。默认静态编译无额外依赖；`--gpu` 走 `y700-cam-gpu.inc`
  的 EGL/GLES shader，动态二进制用 dlopen 按需加载 libEGL/libGLESv2。
  `--gpu` 也实现了 4×4 预览的 GPU 版本（`y700-cam-gpu-bin4.inc`），但实测 helper
  CPU 占用反而略高（front 123 vs 106 ticks/2s），所以应用预览仍用 CPU 路径。
  当前设备上的 `/usr/local/bin/y700-cam` 是带 GPU 支持的动态构建。
- `y700_camera.py`：GTK4 应用，支持前后摄切换、预览、旋转和“拍照”。
  “拍照”始终暂停预览 → 原生分辨率全幅拍照（前 3264×2448、后 4208×3120，
  后摄自动对焦）→ 保存最高画质 JPEG → 恢复预览；没有单独的“高清拍照”按钮。
  照片保存到 `~/Pictures/Y700 Camera/`。
- `cam_icp_depcheck.py`：只读扫描下游 `techpack/camera` 相对当前主线内核的
  header 依赖缺口（cam_icp/cam_isp 移植可行性证据）。
- `y700-camera.desktop`：GNOME 应用列表中的“Y700 相机”。

## 构建（在 WSL/Linux aarch64 交叉编译）

```sh
aarch64-linux-gnu-gcc -O2 -static -o y700-cam y700-cam.c -lm
# GPU still demosaic（需要 EGL/GLES 头文件；运行时 dlopen）：
aarch64-linux-gnu-gcc -O2 -o y700-cam y700-cam.c -lm -ldl
```

在设备上（root）：

```sh
sudo install -m 0755 y700-cam /usr/local/bin/y700-cam
sudo install -m 0755 y700_camera.py /usr/local/bin/y700-camera
sudo install -m 0644 y700-camera.desktop /usr/local/share/applications/
```

也可以把静态 helper 放到本目录后运行 `sudo ./install.sh`。

## 命令行

```sh
# 单张自动曝光照片；--raw 可另外保存传感器 RAW10
sudo y700-cam --camera front --out /tmp/front.ppm --iters 4
sudo y700-cam --camera rear  --out /tmp/rear.ppm  --iters 4

# 后摄自动对焦（粗/细扫描 GT9768 DAC）
sudo y700-cam --camera rear --autofocus --out /tmp/rear_af.ppm --iters 4

# 原生分辨率静态照片（前 3264×2448 / 后 4208×3120；较慢，仅拍照模式）
sudo y700-cam --camera rear --autofocus --full --rotation 0 \
    --out /tmp/rear_hd.ppm --iters 4

# 全分辨率去马赛克交给 Adreno GPU（EGL/GLES）；失败/超时由应用回退 CPU
sudo y700-cam --camera front --full --gpu --rotation 270 --out /tmp/gpu.ppm

# 预览流：每个 PPM 帧写到 stdout（GUI 用这个）
sudo y700-cam --camera front --preview --out - --iters 12

# 预览分辨率：默认 4×4 binning（前 816×612 / 后 1052×780，较快）
sudo y700-cam --camera rear --preview --preview-bin 2 --out /dev/null --iters 10
```

## 录像

应用中的“开始录像/停止录像”使用 `/dev/video15`（qcom-iris-encoder）的硬件
H.264 编码：预览线程把每个 816×612（前）/1052×780（后）PPM 帧通过管道交给
ffmpeg，`-c:v h264_v4l2m2m`，输出 MP4 到 `~/Pictures/Y700 Camera/VID_*.mp4`。
注意：当前实测该编码器要求宽 128、高 16 像素对齐（896×612 使 testsrc 段错误，
896×624 正常），所以 ffmpeg 用
`pad=ceil(iw/128)*128:ceil(ih/16)*16:(ow-iw)/2:(oh-ih)/2:black` 居中补黑边，不裁切或缩放；
同时以 `-f pulse -i default` 采集默认输入（内置 stereo microphone）并编码 AAC
48 kHz 双声道 128 kbps（`-shortest` 对齐视频长度）。成片前 896×624、后 1152×784。
ffmpeg stderr 位于 `/tmp/y700-camera-ffmpeg-<uid>.log`（按 uid 隔离，避免跨用户权限冲突）。

前摄 S5K4H7 的曝光寄存器 `0x0202/0x0203`（big-endian，行数，上限 2520）和
模拟增益 `0x0204/0x0205`（0x40–0x200 为实测可用范围）已由本机实机首帧验证；
后摄 OV13B10 使用主线同款寄存器定义（曝光 `0x3500..0x3502`、模拟增益
`0x3508/0x3509`），由本机 vendor 模块表初始化；GT9768 VCM 在 CCI1 7-bit 0x0c，
VAF 来自 PM8150A L7（实测启动值 3.008V，DTBO 范围 2.856–3.104V），焦点
`V4L2_CID_FOCUS_ABSOLUTE` 0–1023，自动对焦用同一 CCI 总线 DAC 0x03/0x04。
相机节点/链路/GPIO/电压证据见
[docs/camera-bringup.md](../../docs/camera-bringup.md)。

## 已知限制

- 这是无硬件 ISP 的软件通路。预览默认 4×4 binning（前 816×612、后 1052×780），
  gamma 查表，并在原始 RAW10 解码时直接求 4×4 块；Xvfb 下状态栏实测前 30.0 fps、
  后 29.8 fps（真机 DRI3 环境可能不同）。
  “拍照”始终用全分辨率双线性去马赛克（前 3264×2448、后 4208×3120），
  会暂停预览约 4–5 秒（后摄含对焦）。
- 后摄自动对焦是软件对比度 AF，前摄/低光画面噪点较高。
  后摄预览启动先显示缓存/默认焦点的首帧（约 0.5 秒），随后在同一个流上自动对焦：
  半分辨率绿平面 Gaussian 模糊后的梯度平方评分 + 从缓存 DAC 出发的 64-DAC 爬山
  （典型 4–6 次评估，约 1–2 秒），成功后写回 `/tmp/y700-cam-focus-<uid>`。
  “重新对焦”按钮会重启预览并再次执行同一自动对焦。全幅拍照也运行 AF。
- 前摄 S5K4H7 前端是 GRBG；后摄 OV13B10 的 vendor 初始化表 `0x3813=0x08`
  （upstream SGRBG 表为 0x09）使实际相位为 **BGGR**。helper 按相机类型分别解马赛克；
  若改回错相位，红色物体会明显偏绿。
- 全幅拍照的 GPU path 在当前设备上验证为 freedreno FD650（surfaceless EGL）：
  固定一次曝光下后摄总拍照约从 0.74–0.87 s 降到 0.63–0.69 s（省 ~0.1 s），前摄
  因 GPU 初始化/读回开销与 CPU 差不多；应用会先试 `--gpu`（20 s 超时），失败时
  自动回退 CPU。GPU 输出打开成功但读回必须使用 RGBA；`GL_RGB` readback 在
  GLES 上会 GL_INVALID_OPERATION。不要在旧静态 glibc 二进制中使用 dlopen EGL
  （实测段错误），使用动态构建。
- 录像为硬件 H.264 + AAC 麦克风；编码要求宽 128/高 16 对齐，画面四周会有小
  黑边（居中 pad）。
  ffmpeg 软件解码可能对首个 SPS 包报一次 “missing picture”，画面随后可正常解码。
- 切换相机时若遇到偶发 CCI timeout，helper/应用程序会自动重试。
- 预览 helper 收到 SIGTERM/SIGINT 会优雅停止 V4L2 流；DQBUF 有 3 秒 poll
  超时，防止 preview→snapshot 切换时卡死。
- 用户需在 `video` 组访问 `/dev/video*`/`/dev/v4l-subdev*`；本机已满足，
  普通用户运行 `y700-cam` 已验证。
