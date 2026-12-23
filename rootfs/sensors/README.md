# Y700 传感器用户态配置（2026-12-23）

这里保存最终实机上使用的服务/udev/D-Bus 配置，来源是 ShioUmiusi 的
`TB-9707F_Ubuntu` 参考栈，并做了以下 Y700 修正：

- `hexagonrpcd-sdsp.service`：`After/Wants=display-manager.service`（避免和
  `graphical.target` 形成 ordering cycle）；不依赖 `tb9707f-fastrpc.service`（FastRPC 已内建）；
  `DeviceAllow=/dev/sda2 r` + `/dev/disk/by-partlabel/persist r` 只允许 helper 只读挂载 persist。
- `tb9707f-sensors`：`PERSIST_MNT=/var/lib/hexagonrpcd/persist-mnt`，使
  `ProtectSystem=strict` 沙箱内也能首次从 persist 复制 registry。
- iio-sensor-proxy 3.9 SSC 的 0002 补丁原文用 180° fallback 矩阵；实机横放支架时方向错，
  最终把 `src/drv-ssc-accel.c` 中的 `parse_mount_matrix("-1,0,0;0,-1,0;0,0,1", &fixed)`
  改为 `parse_mount_matrix("0,-1,0;-1,0,0;0,0,1", &fixed)`（90° 旋转）。应用 Shio 0002
  补丁后再用 `sed` 做这一处替换即可。
- 另外 `tb9707f-fastrpc.service` 已 disable；GNOME 环境光调节
  `gsettings set org.gnome.settings-daemon.plugins.power ambient-enabled false`，
  使用 `tb9707f-als.service` 的平滑自动亮度。

安装位置（设备）：

| 文件 | 目标 |
|---|---|
| `hexagonrpcd-sdsp.service`、`iio-sensor-proxy.service`、`tb9707f-als.service` | `/usr/lib/systemd/system/` |
| `60-iio-sensor-proxy.rules` | `/usr/lib/udev/rules.d/` |
| `net.hadess.SensorProxy.conf` | `/usr/share/dbus-1/system.d/` |
| `tb9707f-sensors` | `/usr/libexec/tb9707f/tb9707f-sensors` |

还需从 Shio 参考仓库/本机编译安装 `hexagonrpcd` 0.5.0（7 个 SSC 补丁）、`libssc` 0.4.4、
`iio-sensor-proxy` 3.9 SSC 版本和 `tb9707f-als`。详细步骤与测试证据见
[`docs/sensors-video.md`](../../docs/sensors-video.md)。
