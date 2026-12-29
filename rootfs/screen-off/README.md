# Y700 自动息屏拨片

GNOME 桌面应用，用原生 GTK4 / libadwaita 拨片控制 Y700 的无操作自动息屏。

- `y700-screen-off` → `/usr/local/bin/y700-screen-off`
- `y700-screen-off-ctl` → `/usr/local/libexec/y700-screen-off-ctl`
- `y700-screen-off.desktop` → `/usr/local/share/applications/`
- `y700-screen-off.svg` → `/usr/share/icons/hicolor/scalable/apps/`
- `y700-screen-off.sudoers` → `/etc/sudoers.d/y700-screen-off`

应用只控制 `/etc/default/y700-screen` 的 `IDLE_TIMEOUT`，不改 GNOME 的
`power-saver` 30 秒自动变暗。开关关闭时写 `IDLE_TIMEOUT=0` 并重启
`y700-screen-toggle.service`，短按电源键亮/熄屏仍保留；再次开启恢复上次的非零
超时（首次默认 180 秒），保存在 `/var/lib/y700-screen-off/timeout`。

GUI 以普通用户运行；只有三个固定动作（`status`/`on`/`off`）通过一条仅限
`/usr/local/libexec/y700-screen-off-ctl` 的 sudoers 规则免密码调用，不运行 root GUI，
也不开放任意 root 命令。

## 安装

在设备上以 root 运行：

```bash
bash rootfs/screen-off/install.sh
```

之后在应用列表里打开“Y700 自动息屏”。

## 手工验收

```bash
sudo -n /usr/local/libexec/y700-screen-off-ctl status
sudo -n /usr/local/libexec/y700-screen-off-ctl off
cat /etc/default/y700-screen | grep '^IDLE_TIMEOUT='
sudo -n /usr/local/libexec/y700-screen-off-ctl on
```

预期：`status` 为 JSON；`off` 后配置为 `IDLE_TIMEOUT=0`，服务 active；`on` 后恢复
之前保存的超时（默认 180），服务 active。关闭自动息屏不会改变亮度或电源模式。
