# Y700 传感器用户态配置（2026-12-23）

这里保存最终实机上使用的服务/udev/D-Bus 配置，来源是 ShioUmiusi 的
`TB-9707F_Ubuntu` 参考栈，并做了以下 Y700 修正：

- `hexagonrpcd-sdsp.service`：`After/Wants=display-manager.service`（避免和
  `graphical.target` 形成 ordering cycle）；不依赖 `tb9707f-fastrpc.service`（FastRPC 已内建）；
  `DeviceAllow=/dev/sda2 r` + `/dev/disk/by-partlabel/persist r` 只允许 helper 只读挂载 persist。
- `tb9707f-sensors`：`PERSIST_MNT=/var/lib/hexagonrpcd/persist-mnt`，使
  `ProtectSystem=strict` 沙箱内也能首次从 persist 复制 registry。
- iio-sensor-proxy 3.9 SSC 的 0002 补丁原文用 180° fallback 矩阵；实机横放支架时方向错。
  在 0002 上应用 `patches/userspace/0004-iio-sensor-proxy-proper-90deg-matrix.patch`，把
  `src/drv-ssc-accel.c` 中的矩阵改为**纯 90° 旋转矩阵**
  `parse_mount_matrix("0,1,0;-1,0,0;0,0,1", &fixed)`（det=+1）。
  早期试过的 `0,-1,0;-1,0,0;0,0,1` 是反射矩阵（det=-1），横屏正常但竖屏会上下颠倒。
- 另外 `tb9707f-fastrpc.service` 已 disable；GNOME 环境光调节
  `gsettings set org.gnome.settings-daemon.plugins.power ambient-enabled false`，
  使用 `tb9707f-als.service` 的平滑自动亮度。
- **iio-sensor-proxy 广播修复**：3.9 的 `send_dbus_event()` 只向已经 claim 的客户端发
  `PropertiesChanged`，但 Mutter 要先看到 `HasAccelerometer=true` 才会 claim，形成死锁
  （Mutter `PanelOrientationManaged` 一直为 false，自动旋转不跟随）。应用
  `patches/userspace/0003-iio-sensor-proxy-broadcast-presence.patch`（基于已应用 Shio
  0001/0002 并做了 90° 矩阵替换的源码）：初始 `PROP_ALL` 与驱动变化都向总线广播
  `Has*` 属性。必须用 `meson configure -Dssc-support=enabled` 构建；默认 `auto`
  不会启用 SSC 驱动。iio 服务用 `Restart=always`、`RestartSec=1`、`StartLimitIntervalSec=0`
  重试到 SLPI 传感器发现完成；**不要加长 ExecStartPre sleep**（曾加过 8 秒，导致
  `tb9707f-als`/`y700-screen-toggle` 延迟、开机黑屏时间从约 6 秒增至约 12 秒）。
  另应用 `0005-iio-sensor-proxy-broadcast-orientation.patch`，向所有客户端广播
  orientation/tilt 变化（尽量保持 Mutter 缓存新鲜；解锁瞬变仍需 helper 50ms 轮询兜底）。
- `y700-autorotate.py`（`y700-autorotate.service`）：claim 加速度计（若被拒绝如
  gdm-greeter，则只读 orientation），每 50ms 轮询并在启动/朝向变化/解锁时通过 Mutter
  `DisplayConfig` 给 DSI-1 应用与当前朝向对应的 0/90/180/270° transform；尊重
  `orientation-lock`。即使 Mutter 也管理方向，helper 仍会主动应用 transform，修复
  “初次登录 GNOME 短暂竖屏”和“从锁定切到旋转先转竖屏”。已用 `transform=1` 模拟后
  重启 helper 验证会纠正到 0。服务每 2 秒重试 claim，iio 服务重启后会重新 claim。
- `y700-als-toggle` + `y700-als-toggle.desktop` + `50-y700-als.rules`：在 GNOME
  应用列表提供“Y700 自动亮度”开关，允许本地桌面用户（UID 1000）无密码启停 `tb9707f-als.service`。
  已实测 active→inactive→active。
- `y700-rotate-app` + `y700-rotate-toggle.desktop`：GNOME 应用列表的“Y700 屏幕旋转”
  打开 GTK4 状态窗口，显示“自动旋转已开启/旋转已锁定”及当前开关，并直接绑定
  `orientation-lock` GSetting；即使连接蓝牙鼠标导致 GNOME 隐藏内置“自动旋转”快速开关，
  也能查看并切换状态。`y700-rotate-toggle` 保留为 CLI 切换器。

安装位置（设备）：

| 文件 | 目标 |
|---|---|
| `hexagonrpcd-sdsp.service`、`iio-sensor-proxy.service`、`tb9707f-als.service` | `/usr/lib/systemd/system/` |
| `y700-autorotate.service` | 同时安装到 `/etc/systemd/user/`（gdm-greeter 用）和 `<用户主目录>/.config/systemd/user/`；在 `/etc/systemd/user/graphical-session.target.wants/` 建启用软链 |
| `y700-autorotate.py` | `/usr/local/bin/` |
| `y700-als-toggle` | `/usr/local/bin/` |
| `y700-als-toggle.desktop` | `/usr/share/applications/` |
| `y700-rotate-toggle` | `/usr/local/bin/` |
| `y700-rotate-app` | `/usr/local/bin/` |
| `y700-rotate-toggle.desktop` | `/usr/share/applications/` |
| `50-y700-als.rules` | `/etc/polkit-1/rules.d/` |
| `60-iio-sensor-proxy.rules` | `/usr/lib/udev/rules.d/` |
| `net.hadess.SensorProxy.conf` | `/usr/share/dbus-1/system.d/` |
| `tb9707f-sensors` | `/usr/libexec/tb9707f/tb9707f-sensors` |

还需从 Shio 参考仓库/本机编译安装 `hexagonrpcd` 0.5.0（7 个 SSC 补丁）、`libssc` 0.4.4、
`iio-sensor-proxy` 3.9（Shio 0001/0002 + 本仓库 0003 + 90° 矩阵，`-Dssc-support=enabled`）
和 `tb9707f-als`。详细步骤与测试证据见
[`docs/sensors-video.md`](../../docs/sensors-video.md)。
