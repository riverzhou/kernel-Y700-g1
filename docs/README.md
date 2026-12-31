# Y700 文档索引

当前正式版：**Y700 r15**（`7.3.11-y700-r15 #1`，tag `y700-7.3.11-r15`）；
内核源码分支/tag `y700-7.3.11-r15`，commit `dccc9f0bb5a8`。r14 的 `y700-7.3.11-r14`、
r13 的 `y700-7.3.11-r13`、r12 的 `y700-7.3.11-r12` 与收尾 tag `y700-7.3.11-r12.1` 保留为历史/回退。

## 先读

- [../README.md](../README.md)：项目总览、当前状态、快速构建与发布。
- [../AGENTS.md](../AGENTS.md)：协作规则、作者/隐私/安全、发布流程。
- [safety.md](safety.md)：硬件安全红线。
- [build-from-zero.md](build-from-zero.md)：从 0 到完整系统的操作手册。
- [porting-lessons.md](porting-lessons.md)：移植与休眠修复经验总结。
- [patch-config-audit.md](patch-config-audit.md)：全量 patch/config 审计。

## 当前状态与记录

- [status.md](status.md)：完整时间线、实验/失败记录；当前 r15 与 2026-12-30 收尾记录在文末。
- [community-2027-01-01.md](community-2027-01-01.md)：社区调研、吸收/跳过项、r13 测试总结。
- [shio-review-2027-01-01.md](shio-review-2027-01-01.md)：Shio 全 70 个补丁深审、r14 吸收项与 CPU ISA 编译优化。
- [dmesg-boot-audit-2027-01-01.md](dmesg-boot-audit-2027-01-01.md)：r15 dmesg/journal 彻底审计、配置/启动优化与剩余非致命项。
- [lessons-learned.md](lessons-learned.md)：历史踩坑；§23 为 A/B/YRB2 总结。
- [../patches/README.md](../patches/README.md)：补丁清单、来源、顺序与审计。
- [../kernel/config/README.md](../kernel/config/README.md)：唯一正式配置说明。

## 子系统

- [audio-design-goals.md](audio-design-goals.md)：音频；
- [sensors-video.md](sensors-video.md)：传感器、视频硬解；
- [camera-bringup.md](camera-bringup.md)、[camera-isp-dsp-research.md](camera-isp-dsp-research.md)：相机；
- [charging.md](charging.md)：充电与电池安全；
- [ubuntu-install.md](ubuntu-install.md)：Ubuntu rootfs 安装；
- [boot-optimization.md](boot-optimization.md)：ABL-DTB、启动优化；
- [power-suspend-chinese.md](power-suspend-chinese.md)：桌面/中文环境（休眠历史以当前文档为准；字体/TMOG 最终状态见 status 文末）。

## 历史/研究资料

`status.md` 和 `docs/` 中较早的 A 型/B 型研究、硬件测试计划、交叉驱动调研是证据与历史，
不是当前构建指令；当前结论以 README、build-from-zero、porting-lessons、
patch-config-audit、community-2027-01-01、shio-review-2027-01-01、
dmesg-boot-audit-2027-01-01 与 status 末尾 r15 节为准。
