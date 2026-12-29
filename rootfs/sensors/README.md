# Y700 传感器用户态配置（2026-12-23）

这里保存最终实机上使用的服务/udev/D-Bus 配置，来源是 ShioUmiusi 的
`TB-9707F_Ubuntu` 参考栈，并做了以下 Y700 修正：

- `hexagonrpcd-sdsp.service`：`After/Wants=display-manager.service`（避免和
  `graphical.target` 形成 ordering cycle）；不依赖 `tb9707f-fastrpc.service`（FastRPC 已内建）；
  `DeviceAllow=/dev/sda2 r` + `/dev/disk/by-partlabel/persist r` 只允许 helper 只读挂载 persist。
- `tb9707f-sensors`：`PERSIST_MNT=/var/lib/hexagonrpcd/persist-mnt`，使
  `ProtectSystem=strict` 沙箱内也能首次从 persist 复制 registry。
- **最终方向方案是纯原生，没有自动旋转 helper 服务**：
  - 面板 DTS 保持 `rotation = <90>;`（原厂面板方向）。
  - iio-sensor-proxy 3.9 SSC 使用 Shio 0002 的 **180° fallback 矩阵**
    `parse_mount_matrix("-1,0,0;0,-1,0;0,0,1", &fixed)`；**不要再应用旧的
    `0004` 90° 矩阵补丁**。90° 矩阵只在旧 helper 直接改 DisplayConfig transform 时有效；
    与 Mutter 原生 panel orientation 叠加会差 90°。
  - iio 属性广播补丁 `patches/userspace/0003-iio-sensor-proxy-broadcast-presence.patch`
    和 `0005-iio-sensor-proxy-broadcast-orientation.patch` 让 Mutter 能 claim 并更新朝向；
    必须用 `meson configure -Dssc-support=enabled` 构建（默认 `auto` 不启用 SSC 驱动）。
  - GDM greeter 使用原生 `monitors.xml`（`rootfs/gdm/monitors.xml` → 
    `/var/lib/gdm3/seat0/config/monitors.xml`），DSI-1 为 2560x1600 横屏。
  - 用户已实测：原生自动旋转横屏/竖屏方向正确、跟随正常；锁定→解锁不再闪竖屏。
    连接鼠标时 Mutter 的 `touch-mode=false`，自动旋转停止（这是接受的行为）。
- 另外 `tb9707f-fastrpc.service` 已 disable；GNOME 环境光调节
  `gsettings set org.gnome.settings-daemon.plugins.power ambient-enabled false`；
  GDM greeter 也设置 `ambient-enabled=false`。
- **2026-12-24 用户要求关闭自动调光**（r6 最终状态）：`tb9707f-als.service` 已
  `disable --now`（inactive/disabled），手动亮度 **1234/2047**。早前默认 enable 的
  `graphical.target` 会在重启后自动拉高亮度；现在默认关闭，不要擅自 enable。
  需要时用 `systemctl enable --now tb9707f-als.service`。`ambient-enabled` 仍 false。
- iio 服务用 `Restart=always`、`RestartSec=1`、`StartLimitIntervalSec=0` 重试到 SLPI
  传感器发现完成；**不要加 ExecStartPre sleep**（8 秒等待曾让开机黑屏从约 6 秒增至约
  12 秒）。
- `y700-als-toggle` + `y700-als-toggle.desktop` + `50-y700-als.rules`：在 GNOME
  应用列表提供“Y700 自动亮度”开关，允许本地桌面用户（UID 1000）无密码
  `start`/`stop` `tb9707f-als.service`；**只对当次启动有效，不改变 enable 状态**
  （原实测 active→inactive→active；r5 重启后因默认 enable 被拉起，这是亮度回升
  的原因）。r6 已 disable 服务；要持久启用请手动 enable --now。
- `y700-rotate-app` + `y700-rotate-toggle.desktop`：GNOME 应用列表的“Y700 屏幕旋转”
  打开 GTK4 状态窗口，显示“自动旋转已开启/旋转已锁定”及当前开关，并直接绑定
  `orientation-lock` GSetting。`y700-rotate-toggle` 保留为 CLI 切换器。
- **`y700-autorotate.py` / `y700-autorotate.service` 已彻底删除**，不再安装到系统或用户
  systemd 单元。
- **2026-12-29 新增电脑模式方向记忆**（不是自动旋转 helper）：
  `y700-desktop-orientation.py` + `y700-desktop-orientation.service` 只处理 GNOME
  因接实体键盘/鼠标而停止自动旋转（`PanelOrientationManaged=false` 且检测到真实
  键盘/鼠标）时用户手工设置的 DSI-1 方向。它通过 Mutter `ApplyMonitorsConfig`
  method=1 临时应用并监视 transform，保存到用户
  `~/.config/y700/desktop-orientation`；不修改 `monitors.xml`、不改 `orientation-lock`，
  平板模式下完全让给 GNOME 原生重力自动旋转。安装脚本：
  `rootfs/sensors/install-orientation-memory.sh`（root 运行）；当前用户用
  `systemctl --user enable --now y700-desktop-orientation.service` 启用。

安装位置（设备）：

| 文件 | 目标 |
|---|---|
| `hexagonrpcd-sdsp.service`、`iio-sensor-proxy.service`、`tb9707f-als.service` | `/usr/lib/systemd/system/` |
| `y700-als-toggle` | `/usr/local/bin/` |
| `y700-als-toggle.desktop` | `/usr/share/applications/` |
| `y700-rotate-toggle` | `/usr/local/bin/` |
| `y700-rotate-app` | `/usr/local/bin/` |
| `y700-rotate-toggle.desktop` | `/usr/share/applications/` |
| `y700-desktop-orientation.py` | `/usr/local/libexec/y700-desktop-orientation` |
| `y700-desktop-orientation.service` | `/etc/systemd/user/` + `graphical-session.target.wants/` |
| `50-y700-als.rules` | `/etc/polkit-1/rules.d/` |
| `60-iio-sensor-proxy.rules` | `/usr/lib/udev/rules.d/` |
| `net.hadess.SensorProxy.conf` | `/usr/share/dbus-1/system.d/` |
| `tb9707f-sensors` | `/usr/libexec/tb9707f/tb9707f-sensors` |

GDM 登录屏额外需要：

- `rootfs/gdm/monitors.xml` → `/var/lib/gdm3/seat0/config/monitors.xml`
- greeter 的 `ambient-enabled=false`（按 greeter 实际的 `XDG_CONFIG_HOME` 设置）

还需从 Shio 参考仓库/本机编译安装 `hexagonrpcd` 0.5.0（7 个 SSC 补丁）、`libssc` 0.4.4、
`iio-sensor-proxy` 3.9（Shio 0001/0002 + 0003/0005，`-Dssc-support=enabled`）和
`tb9707f-als`。详细步骤与测试证据见 [`docs/sensors-video.md`](../../docs/sensors-video.md)。
