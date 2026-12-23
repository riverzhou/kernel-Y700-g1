# Dock 过滤、息屏/电源键、挂起与中文化（2026-12-22 17:00–17:20）

本轮最终内核为 `Linux 7.3.10 #14 SMP PREEMPT Tue Dec 22 16:51:31 CST 2026`，
最终 boot 镜像 `artifacts/boot/boot-y700-7.3.10-abl-lean.img`
（SHA-256 `f79b9ae1038aa251537f59876af1d7591c92965b34e011780bf801c6518043f8`，
16,220,160 B）。在上一轮 #13 基础上，内核配置新增：

```
CONFIG_POWER_RESET_QCOM_PON=y
CONFIG_RTC_DRV_PM8XXX=y
CONFIG_INPUT_PM8941_PWRKEY=y
```

这三项是电源键输入、PMIC RTC 唤醒和挂起后按键唤醒的基础；不需要改硬件参数。

## 1. GNOME dock 磁盘图标过滤

旧值 `org.gnome.shell.extensions.dash-to-dock show-mounts = true`，dock 会把已挂载的
UFS 分区等显示成磁盘图标。最终在 <user> 用户设置：

```bash
gsettings set org.gnome.shell.extensions.dash-to-dock show-mounts false
gsettings set org.gnome.shell.extensions.dash-to-dock show-mounts-only-mounted false
gsettings set org.gnome.shell.extensions.dash-to-dock show-mounts-network false
gsettings set org.gnome.shell.extensions.ding show-volumes false
gsettings set org.gnome.shell.extensions.ding show-network-volumes false
```

读回：dash `show-mounts=false`、`show-mounts-only-mounted=false`、`show-mounts-network=false`；
ding `show-volumes=false`、`show-network-volumes=false`。Ubuntu dock 仍保留。

## 2. 闲置自动息屏与电源键亮/熄屏（不 suspend）

### 2.1 内核：电源键与 RTC 真正出现

旧配置 `CONFIG_POWER_RESET_QCOM_PON=m`、`CONFIG_RTC_DRV_PM8XXX=m`，但 rootfs 没安装
对应模块，所以之前：

- `/proc/bus/input/devices` 里没有电源键；
- `/sys/class/rtc` 为空，无法用 RTC 唤醒；
- logind 记录到“poweroff”只能是旧的异常路径/长按，无法实现正常按键亮灭屏。

现在内建后实机：

- `input: pm8941_pwrkey` → `/dev/input/event0`，capabilities 有 `KEY_POWER`；
- `input: pm8941_resin` → 音量下键；
- `rtc-pm8xxx ... registered as rtc0`，`/sys/class/rtc/rtc0/wakealarm` 存在；
- `/sys/class/wakeup/wakeup0/name = ...pon@800:pwrkey`；
- `/sys/class/wakeup/wakeup5/name = ...rtc@6000`。

### 2.2 用户态守护：`y700-screen-toggle.service`

文件：

- [scripts/y700-screen-toggle.py](../scripts/y700-screen-toggle.py) →
  `/usr/local/sbin/y700-screen-toggle.py`
- [rootfs/etc/systemd/system/y700-screen-toggle.service](../rootfs/etc/systemd/system/y700-screen-toggle.service)
  → `/etc/systemd/system/y700-screen-toggle.service`
- [rootfs/etc/default/y700-screen](../rootfs/etc/default/y700-screen) → `/etc/default/y700-screen`

行为：

- 读取 `/dev/input/event*`（触摸、键盘、鼠标、电源键），不独占设备；
- 连续 `IDLE_TIMEOUT` 秒（默认 **180 秒**，在 `/etc/default/y700-screen` 可改，0=关闭）
  没有任何输入后，写 `/sys/class/backlight/ktz8866-backlight/bl_power=1` 熄背光；
- 任何触摸/键盘/鼠标/电源键输入后写 `bl_power=0` 亮屏；
- 清醒状态下短按电源键只做 `bl_power` 0↔1 切换（不调用 suspend、不关机）；
- 500 ms 电源键去抖；
- 通过 `/sys/power/suspend_stats/success` 计数检测挂起恢复；恢复后强制亮屏，并忽略
  唤醒瞬间的电源键事件 2 秒，避免刚唤醒又被切黑；
- logind 配置保持 `/etc/systemd/logind.conf.d/zz-y700-powerkey.conf`：
  `HandlePowerKey=ignore`、`HandleSuspendKey=ignore`、`HandleHibernateKey=ignore`、
  `HandlePowerKeyLongPress=poweroff`。GNOME `power-button-action='nothing'`，
  `idle-delay=0`、screensaver idle/lock off、sleep-inactive timeouts=0（由守护进程
  负责闲置熄屏，GNOME 不再自行黑屏/挂起）。

实测：

- 短按电源键第一次熄屏、第二次亮屏，用户已确认；守护日志记录 `screen off` / `screen on`；
- 把 `IDLE_TIMEOUT` 临时设为 15 秒，约 15 秒后 `bl_power=1`，已实测；之后恢复 180 秒；
- `dmesg --level=err,warn` 在熄屏/亮屏和挂起恢复后仍为空。

## 3. 软件菜单休眠/挂起与电源键唤醒

- `CanSuspend=yes`（logind）；`/sys/power/mem_sleep = [s2idle]`；
- `/sys/power/state` 含 `freeze mem disk`；
- `CanHibernate=na`（无 swap；真正的 S4 hibernate 未配置，也不声称支持）。
- 系统软件菜单入口：[rootfs/usr/share/applications/y700-suspend.desktop](../rootfs/usr/share/applications/y700-suspend.desktop)
  → `/usr/share/applications/y700-suspend.desktop`，名称 **休眠**，执行
  `systemctl suspend`；GNOME 右上角电源菜单的“挂起”也可用。
- 用户已实测：菜单里能选择休眠/挂起，等几秒按一次电源键可唤醒回到桌面，触摸正常。

### 3.1 挂起后触摸失效的根因与修复

第一次 s2idle 测试：`PM: suspend entry (s2idle)` → `PM: suspend exit` 成功，USB 键鼠和屏幕
恢复，但触摸无反应。dmesg 明确：

```
NVT-ts-spi spi14.0: Direct firmware load for novatek/nt36523.bin failed with error -2
... nvt_ts_resume: download firmware failed
... (NULL device *): Direct firmware load for qcom/sm8250/a650_zap.mbn failed with error -2
```

根因：initramfs 在 `switch_root` 后被释放，触摸/GPU 驱动 resume 时再次
`request_firmware()`，但 rootfs `/lib/firmware` 缺少 `novatek/nt36523.bin` 和
`qcom/sm8250/a650_zap.mbn`。已把 4 个运行期固件全部安装到 rootfs：

```
/lib/firmware/novatek/nt36523.bin        196608 B
/lib/firmware/qcom/sm8250/a650_zap.mbn    13964 B
/lib/firmware/qcom/a650_gmu.bin           41548 B
/lib/firmware/qcom/a650_sqe.fw            31964 B
```

修复后再次挂起/唤醒：`suspend_stats/success=3 fail=0`，`dmesg --level=err,warn` 为空，
用户确认触摸正常。initramfs 仍只保留启动阶段需要的这 4 个文件；rootfs 是 resume 所需的
第二份副本，两者都要保留。

## 4. 中文系统、字体、输入法；主目录保持英文

已安装（Ubuntu 26.04）：

```
language-pack-zh-hans
language-pack-gnome-zh-hans
fonts-noto-cjk
fonts-noto-cjk-extra
ibus-libpinyin
ibus-gtk3
ibus-gtk4
```

配置：

- `/etc/default/locale` / `/etc/locale.conf`：
  `LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:zh`；`localectl status` 为 `zh_CN.UTF-8`。
- AccountsService 当前桌面用户的 `Language=zh_CN.UTF-8` 已设置。
- GNOME Shell 进程环境实机 `LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:en`。
- `fc-match 'sans-serif:lang=zh-cn'` → `Noto Sans CJK SC`；
  `serif:lang=zh-cn` → `Noto Serif CJK SC`。
- `/home/<user>/.xinputrc`：`run_im ibus`（`im-config -n ibus`）。
- `gsettings get org.gnome.desktop.input-sources sources` →
  `[('xkb', 'us'), ('ibus', 'libpinyin')]`；`mru-sources` 相同；
  IBus `list-engine` 中有 `libpinyin - Intelligent Pinyin`，`ibus engine libpinyin` 实测可切换。
  默认当前引擎为 `xkb:us::eng`，用 **Super+Space** 切换到中文拼音。
- 主目录保持英文：`/home/<user>/{Desktop,Documents,Downloads,Music,Pictures,Public,Templates,Videos}`
  未改名；`~/.config/user-dirs.dirs` 仍全部是英文 `$HOME/Desktop` 等；
  `~/.config/user-dirs.locale` 由 xdg-user-dirs 写为 `zh_CN`（与当前 locale 对应，阻止下次登录
  自动改成中文目录名）。`xdg-user-dir DESKTOP` = `/home/<user>/Desktop`，
  `xdg-user-dir DOWNLOAD` = `/home/<user>/Downloads`。

## 5. Patch 梳理与提交

完整逐项清单见 [patches/README.md](../patches/README.md)：

- ShioUmiusi 0001–0048 中应用 46 个；0019（SMB5 充电写路径）因硬件安全未应用；
  0027 已在 v7.3.10 上游；
- 0004 的内嵌 DTB 交换被我们的 `de113e0fb` 取代（改为 ABL DTB）；
- 我们的 `patches/y700-abl-lean-cleanup.patch` 已应用并实机验证；
- 最终配置 `kernel/config/y700-abl-lean.config` 中充电驱动 PM8150B/SMB2 均未设置；
- 本轮的 PON/RTC/INPUT_PWRKEY 是配置变更，已写入最终 config，不需要额外源码 patch。

## 6. 回归结果

- 内核 #14，`systemd-analyze`：1.341s kernel + 3.144s userspace = 4.486s；
  GNOME Shell 约 7.689s 注册（最终 boot 实测）。
- `dmesg --level=err,warn` 为空；`journalctl -b -p err` 为空（含两次挂起/唤醒后）。
- DRM `card0-DSI-1 connected`、`msmdrmfb`；背光 628/2047；GPU devfreq 正常；
  触摸/电源键/RTC/有线网卡都在；`systemctl --failed` 0 个。
- 仍需注意：真正的 hibernate-to-disk（S4）没有 swap/resume 配置，当前“休眠”菜单是
  **s2idle 挂起**；Y700 的挂起唤醒依赖 PMIC pwrkey/RTC，实测可用。
