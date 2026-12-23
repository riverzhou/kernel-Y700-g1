# Y700 相机用户态

本目录是 Y700 相机 bring-up 的自有用户态。当前主线没有 SM8250 CAMSS 的
可用 ISP/3A，也没有本机 sensor 的 libcamera 配置；所以用一个小型静态 C
helper 驱动 mainline V4L2，再做软件去马赛克/自动曝光/白平衡，并由 GTK4
“Y700 相机”窗口显示和保存 JPEG。

- `y700-cam.c`：V4L2 media pipeline、AE/增益、白平衡、2×2 binning Bayer 去马赛克、
  gamma/色调、GT9768 自动对焦（粗/细 DAC + 块梯度）和 PPM 输出。只用 libc，
  静态编译后无额外依赖。
- `y700_camera.py`：GTK4 应用，支持前后摄切换、预览、旋转和拍照；照片保存到
  `~/Pictures/Y700 Camera/`。
- `y700-camera.desktop`：GNOME 应用列表中的“Y700 相机”。

## 构建（在 WSL/Linux aarch64 交叉编译）

```sh
aarch64-linux-gnu-gcc -O2 -static -o y700-cam y700-cam.c -lm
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

# 预览流：每个 PPM 帧写到 stdout（GUI 用这个）
sudo y700-cam --camera front --preview --out - --iters 12
```

前摄 S5K4H7 的曝光寄存器 `0x0202/0x0203`（big-endian，行数，上限 2520）和
模拟增益 `0x0204/0x0205`（0x40–0x200 为实测可用范围）已由本机实机首帧验证；
后摄 OV13B10 使用主线同款寄存器定义（曝光 `0x3500..0x3502`、模拟增益
`0x3508/0x3509`），由本机 vendor 模块表初始化；GT9768 VCM 在 CCI1 7-bit 0x0c，
VAF 来自 PM8150A L7（实测启动值 3.008V，DTBO 范围 2.856–3.104V），焦点
`V4L2_CID_FOCUS_ABSOLUTE` 0–1023，自动对焦用同一 CCI 总线 DAC 0x03/0x04。
相机节点/链路/GPIO/电压证据见
[docs/camera-bringup.md](../../docs/camera-bringup.md)。

## 已知限制

- 这是无 libcamera / 无硬件 ISP 的软件通路，预览约 4–7 fps，输出为半分辨率
  （前摄 1224×1632，后摄 1560×2104）的 PPM→GTK 显示；拍照保存当前预览帧。
- 后摄自动对焦是软件对比度 AF（低速、低光下偶有不准），前摄/低光画面噪点较高。
- 切换相机时若遇到偶发 CCI timeout，helper/应用程序会自动重试。
- 只有在前置 camera app 第一次打开时需把用户加入 `video` 组；本机部署已验证。
