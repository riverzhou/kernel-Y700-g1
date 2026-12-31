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
  没有任何输入后，写 `/sys/class/backlight/ktz8866-backlight/bl_power=1` 熄背光，
  并调用各用户会话的 `org.gnome.ScreenSaver.SetActive(true)`；GDM greeter 只有在
  `greeter.dconf-defaults` 明确设置 `lock-enabled=false` 时才纳入（2027-01-01 起已
  这样配置，因此 greeter 空闲也会 DPMS Off；若无法确认锁定已关闭则只用背光兜底）。
  greeter 的 DPMS 唤醒后，若只有 gdm 会话，守护进程会在背光/DPMS 仍为 Off 时重启
  gdm 重建登录界面，再恢复背光，避免顶部 bar 可见但主界面黑屏，也避免亮→黑→亮闪两次
  （2027-01-01 r15.2）；
- 任何触摸/键盘/鼠标/电源键输入后写 `bl_power=0` 亮屏，并
  `org.gnome.ScreenSaver.SetActive(false)`；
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

#### 2026-12-29：桌面拨片开关

- 新增“Y700 自动息屏”桌面应用（GTK4/libadwaita，`rootfs/screen-off/`），用单个
  原生拨片开启/关闭本节的 `y700-screen-toggle.service` 自动息屏。
- 应用以普通用户运行；root helper 原子改写 `/etc/default/y700-screen` 的
  `IDLE_TIMEOUT` 并重启服务。`off` 写 `IDLE_TIMEOUT=0`，服务仍运行，电源键手动
  亮/熄屏不受影响；`on` 恢复上次非零值（默认/首次 180，保存在
  `/var/lib/y700-screen-off/timeout`）。
- `/etc/sudoers.d/y700-screen-off` 只允许 `%sudo` 组免密码执行 helper 的
  `status|on|off` 三个固定命令；不运行 root GUI，不放开任意命令。
- 实机用 Xvfb 下的真实鼠标点击验证 180→0→180、界面状态刷新、服务 active 和
  helper 状态 JSON；重启守护后仍保持设置。该拨片**不控制** GNOME 电源模式
  `power-saver` 的 30 秒自动变暗。安装和手工验收见
  [rootfs/screen-off/README.md](../rootfs/screen-off/README.md)。

#### 2026-12-25：熄屏时同时关 DPMS（省电，不再只关背光）

- **旧行为只写 `bl_power=1`**：写完后 `card0-DSI-1/dpms=On`、`enabled=enabled`，
  `ae01000.display-controller` / `ae94000.dsi` 仍 `runtime_status=active`，
  `dsi0vco_clk enable_cnt=1`（约 998 MHz），pixel clk 也在跑；Adreno GPU/GPUCC
  在空闲时本来已 runtime suspended。也就是说“黑屏”仅背光灭，显示控制器+DSI
  链路仍全速运行。
- **新行为**：`set_screen_off()` 在写 `bl_power` 的同一条路径里调用
  `gnome_screensaver_set(active)`（`setpriv --reuid/--regid --init-groups` +
  `gdbus call … org.gnome.ScreenSaver.SetActive true|false`，遍历 `/run/user/*/bus`；
  没有 GNOME 会话或 gdbus 失败时仍保留旧的 bl_power-only 回退）。
  gnome-shell 进入 screen-shield 状态后，mutter 把输出真正关掉：`dpms=Off`、
  `enabled=disabled`、display-controller/DSI `runtime suspended`、`dsi0vco_clk
  enable_cnt=0`。`SetActive(false)` 后全部恢复 `On/enabled/active`，PLL 回来。
- **实测**：idle 180 s → 日志 `gnome screen saver active (DPMS off)` + `screen off`，
  上述 dpms/clocks 全部为 Off/suspended；用 `/dev/uinput` 虚拟键盘发 `KEY_F20`
  （模拟一次键盘输入）→ 日志 `gnome screen saver inactive` + `screen on` →
  `dpms=On`、`bl_power=0`、PLL 恢复。电源键/触摸走同一个 input 分支，代码未改。
  注意 uinput 测试设备要存活 >2 s（daemon 每 2 s 才扫一次 `/dev/input` 新节点）。
- **电量粗测**（`/sys/class/power_supply/bq27z561-0/charge_now` 60 s 差分，
  4.2 V 左右）：亮屏空闲约 660 mA → 熄屏（DPMS off）约 180 mA。同时刻
  `current_now` 瞬时采样噪声很大（同一状态不同时刻 340–630 mA），只看趋势。
  GNOME 用户 dconf 保持 `lock-enabled=false`、`idle-delay=0`、`idle-dim=false`
  （读 gsettings 要带用户 `HOME`/`XDG_RUNTIME_DIR`，用 root 自己的 HOME 会读错）。
- 其它省电观测（未改；按用户要求只处理“周期任务”一项，其余会影响使用）：
  `powerprofilesctl get`=balanced；cpufreq=`schedutil`（min 300 MHz，cpu0–3 max
  1.8 GHz / cpu4–6 2.42 GHz / cpu7 3.19 GHz）；cpuidle 只有 `WFI` 和
  `cpu-sleep-0-0` 两态；WiFi `powersave` 仍关（可靠性）、`bluetoothctl show`
  Powered=yes（当前无连接）、`a6f8800.usb` `power/control=on`、
  `ae90000.displayport-controller` 无 DP 连接也 runtime active；
  `iio-sensor-proxy`/`hexagonrpcd-sdsp`（自动旋转需要）常驻。

#### 2026-12-25：只清理周期任务（用户明确只修这一项）

- system 级 `disable --now`：`update-notifier-download.timer`、
  `update-notifier-motd.timer`、`ua-timer.timer`、`sysstat-collect.timer`、
  `sysstat-rotate.timer`、`sysstat-summary.timer`、`unattended-upgrades.service`
  （`apt-daily.timer`/`apt-daily-upgrade.timer` 原本就是 disabled）。
- **user 级 unit 必须 mask 才压得住**：`ubuntu-insights-collect.timer`、
  `ubuntu-insights-upload.timer`、`launchpadlib-cache-clean.timer` 在
  `/etc/systemd/user/timers.target.wants` 里是**全局启用**的，只在 uid 1000
  `systemctl --user disable` 不够（还会 enabled）；用
  `systemctl --user mask`（~/.config/systemd/user/<unit> -> /dev/null）+
  `systemctl --global mask`（/etc/systemd/user/<unit> -> /dev/null）。
  另外 root 的 user manager（`user@0`，ssh 会话常用）也会加载并运行
  ubuntu-insights（日志里 06:35/06:37/06:39 就是它）：mask 后要对
  `XDG_RUNTIME_DIR=/run/user/0 systemctl --user daemon-reload` +
  `--user stop ...` 才停。验证 `--user is-enabled`=masked、`--user list-timers`
  全为空。
- 验证：`systemctl list-timers --all` 只剩 `anacron.timer`、`dpkg-db-backup.timer`、
  `logrotate.timer`、`systemd-tmpfiles-clean.timer`、`apport-autoreport.timer`
  （inactive）；`systemctl --failed` 空。`sysstat.service` 仍 enabled（仅 boot
  oneshot，计时器已 disable）。
- **保留未动**：anacron/dpkg-db-backup/logrotate/systemd-tmpfiles-clean 这些系统
  常规维护；`apport-autoreport` 本来 inactive。
- 需要恢复自动更新/统计时：`systemctl enable --now <timer|service>`，
  user 级 `systemctl --global unmask ...` / `systemctl --user unmask ...`。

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

## 4. 中文系统、字体、输入法；主目录保持英文（2026-12-30 核对）

最终字体与 TMOG 状态见 [status.md](status.md) 文末 2026-12-30 节：系统使用
发行版默认 fontconfig（无自定义 99 规则）；TMOG 使用原版 AppImage，仅设
`applicationLanguage=en`。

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

可选字体：`fonts-wqy-microhei`、`fonts-wqy-zenhei`、`fonts-arphic-ukai`、
`fonts-arphic-uming`；它们不参与默认回退。

配置：

- `/etc/default/locale` / `/etc/locale.conf`：
  `LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:zh`；`localectl status` 为 `zh_CN.UTF-8`。
- AccountsService 当前桌面用户的 `Language=zh_CN.UTF-8` 已设置。
- GNOME Shell 进程环境实机 `LANG=zh_CN.UTF-8`、`LANGUAGE=zh_CN:en`。
- 使用发行版默认 fontconfig，无自定义 99 规则：`fc-match 'sans-serif:lang=zh-cn'`
  → `Noto Sans CJK SC`；`serif:lang=zh-cn` → `Noto Serif CJK SC`；
  `system-ui:lang=zh-cn` → `Noto Sans CJK SC`；`monospace` 主字体为
  `DejaVu Sans Mono`（Ubuntu 默认），中文由后备列表中的 `Noto Sans Mono CJK SC` 覆盖。
- `/home/<user>/.xinputrc`：`run_im ibus`（`im-config -n ibus`）。
- `gsettings get org.gnome.desktop.input-sources sources` →
  `[('xkb', 'us'), ('ibus', 'libpinyin')]`；`mru-sources` 相同；
  IBus `list-engine` 中有 `libpinyin - Intelligent Pinyin`，`ibus engine libpinyin` 实测可切换。
  默认当前引擎为 `xkb:us::eng`，用 **Super+Space** 切换到中文拼音。
- TMOG（Task Manager OG）：使用原版 AppImage，仅将 `applicationLanguage` 设为
  `en`；`applicationFont=Selawik`、`theme=system`，不使用任何字体/AppImage 补丁。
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

## 7. 2026-12-23 更新：单一熄屏执行器 + GNOME idle inhibitor

- 实机复查发现用户 dconf 曾回到默认值：`idle-delay=300`、`idle-dim=true`，
  而旧文档所写的 `0`/关闭并未保持；同时独立守护仍在跑。用户播放视频时
  `org.gnome.SessionManager.IsInhibited(8)` 为 true（Chrome 的
  `Video Wake Lock` flags=8、`Playing audio` flags=4，mutter 也有 idle-inhibit）。
  旧守护只按输入事件计时，会在看视频时 180 s 熄背光，这是实际痛点。
- 决定：保留独立守护为**唯一熄屏执行器**（短按电源键只切背光、不挂起是刚需），
  不给 GNOME 原生 idle blank/dim；GNOME SessionManager 只提供 idle-inhibit 信号。
  重新设用户设置：`org.gnome.desktop.session idle-delay=0`、
  `org.gnome.settings-daemon.plugins.power idle-dim=false`；
  `screensaver idle-activation-enabled=false`、`lock-enabled=false`、
  `power-button-action='nothing'`、`sleep-inactive-ac-type/battery-type='nothing'`
  保持。
- `scripts/y700-screen-toggle.py` 新增 `gnome_idle_inhibited()`：每 2 s 扫描
  `/run/user/*/bus`（跳过 uid 0），通过 `setpriv --reuid --regid --init-groups`
  降到该 uid 后调用 `/usr/bin/gdbus ... org.gnome.SessionManager.IsInhibited 8`。
  有 idle inhibitor 时刷新 `last_activity`、不自动关背光；inhibitor 解除后重新给
  完整 `IDLE_TIMEOUT`。日志记录 `idle inhibitor ON/off`。用 setpriv 而非
  runuser，避免每 2 s 在 journal 产生 PAM session 开/关记录。
- 部署：更新 `/usr/local/sbin/y700-screen-toggle.py`，重启服务；最终
  `IDLE_TIMEOUT=180`（/etc/default/y700-screen），journal 无 PAM 刷屏。
  验证：视频播放中 `IsInhibited(8)=(true,)`；暂时 `IDLE_TIMEOUT=15` 并从
  `bl_power=0` 重启，约 22 s 后 `bl_power` 仍为 0，日志只有
  `idle inhibitor ON`、没有 `screen off`；恢复 180 s 后再查服务 active。
  另用假 backlight 目录的模拟测试（`IDLE_TIMEOUT=2`）：未 inhibited 时
  bl_power 写 1；inhibited 时保持 0。
- 电源键亮/熄屏、任意输入唤醒和挂起恢复的代码路径未改（之前已验证）；仍需在
  用户实际暂停视频后观察一次“无 inhibitor → 180 s 自动熄屏”。测试结束当前屏幕
  `bl_power=0`、brightness=1926，守护 active。

## 9. 2026-12-24 重要回退：r4 面板 LAB/IBB 试验导致花屏

- r4（kernel #59）曾用 DTS 禁掉 panel 的 LAB/IBB supply 来消除 resume 的
  `ibb: Enabled check timed out`。日志成功，但屏幕出现花屏；用户报告后立即刷回
  r3/camera14 #58，用户确认显示恢复。r4 已撤回、tag 已删除、镜像在
  `artifacts/boot/withdrawn/`。
- 因此本文件 §3 说的“挂起/唤醒已验证”只适用于历史早期配置，**当前 r3/#58 的
  s2idle resume 仍有 IBB enable timeout → 面板 prepare 失败的问题，请勿测试**。
  用户要求不再改动电压/电流/电源轨；休眠修复暂停，除非用户明确批准新的不碰电源
  参数的方案。详见 docs/status.md 与 docs/lessons-learned.md §19。

## 10. 2026-12-24 r5：s2idle resume 真正恢复（patch 0063/0064，kernel #61）

- **修复**：r4 禁 LAB/IBB 导致花屏已撤回。r5 `panel-novatek-nt36523.c` 的
  `rails_kept` 使首次 prepare 成功后四电源轨保持，unprepare 不再 disable、resume
  prepare 跳过 regulator_enable 只做 reset/init；不改任何电压/电流值/时序。另
  `smb5_policy_work` 在 suspend 期间跳过 I2C（patch 0063）。
- **实测**：标准 GDM + `systemctl suspend` + RTC 闹钟：success=1 fail=0、taint=0、
  GDM/gnome-shell 存活，`bl_power=0`、`dpms=On`；GNOME 用户会话 RTC 也 success=1；
  resume 日志 `reusing retained panel power rails across unprepare` → `PM: suspend
  exit`，无 IBB timeout、无 NVT firmware failure。
- **当前默认**：标准 GDM / GNOME 50.1 Wayland（不是 Phosh）；Phosh/Phoc Vulkan 试验
  已按用户要求全部卸载并恢复 GDM（详见 docs/status.md r5 节）。r5 镜像
  `boot-y700-7.3.10-r5.img` / #61，SHA-256
  `75ffb11fa16a809318792825725d6ec83967afbca1aebc1edc1a9dc1b05ea943`。
  物理电源键/触摸仍建议用户手测确认；既有 SLPI sensor crash 与 I2C 温度瞬态仍在。

### 2026-12-24 00:27–00:28 用户手动实测通过

- kernel #61 / r5，标准 GDM/GNOME；三轮 GNOME 桌面 suspend → 物理电源键唤醒：
  00:27:12→00:27:20、00:27:36→00:27:46、00:28:04→00:28:13；
  `suspend_stats success=4 fail=0`（含早前1次 GDM RTC）、taint=0；gnome-shell
  --mode=ubuntu 存活、bl_power=0/dpms=On，每轮日志有 `reusing retained panel
  power rails across unprepare`，无 IBB/NVT/panel error。SLPI sensor crash 与 I2C
  temp 瞬态仍在，未阻断唤醒。
- GDM 登录界面（非已登录桌面）的 greeter 默认 `power-button-action=interactive`，
  在登录界面按电源键会打开 end-session dialog；曾因此误以为“桌面进不去”。重启
  gdm3 后用户成功登录；登录后桌面内的用户设置为 nothing，物理电源键实测成功。
  不要在 GDM 登录界面把电源键当点亮键。
