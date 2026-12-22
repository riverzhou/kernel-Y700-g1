# Y700 一代 12GB 版启动问题 — 调研结论（2026-12-22）

本轮严格按用户要求：**先查全资料、搞清楚原因，再动手**。下面是查到的原始资料、证据链和结论。

## 1. 我们这台机器的关键事实

- **12GB 内存版**（用户确认；256GB 存储）。
- 12GB 版与 8GB 版的差异（来源：QingTin-YL `ubuntu/README.md` + 本机 `.361` 原厂
  DTB 的 reserved-memory + Android `/proc/device-tree` 的节点名）：

| 项 | 8GB（ShioUmiusi DTS 原始值） | 12GB（本机 / ABL 报告） |
|---|---|---|
| `/memory` 第一段 | `0x80000000 + 0x3bb00000` | `0x80000000 + 0x39900000` |
| `/memory` 第二段 | `0xc0000000 + 0xc0000000`（3 GiB） | `0xc0000000 + 0x140000000`（5 GiB） |
| `/memory` 第三段 | `0x180000000 + 0x100000000`（4 GiB） | `0x200000000 + 0x180000000`（6 GiB） |
| xbl-aop | `0x80600000 / 0x260000` | `0x80700000 / 0x160000` |
| cdsp-secure-heap | `0x8e100000 / 0x4600000` | `0x8bf00000 / 0x4600000` |

- 我们已改完这三处（DTS：`sm8250-lenovo-tb9707f.dts` 的 `&{/memory}`，dtsi 里的
  `xbl_aop_mem`、`cdsp_secure_heap`、以及 dtsi 的 `memory` 节点），但**仍然卡 Legion 标志**。
  说明还有别的问题。

## 2. 关键线索：GitHub issue #1 / #2（ShioUmiusi/TB-9707F_Mainline）

- issue #1（2026-12-10，12GB 用户 QingTin-YL）：
  https://github.com/ShioUmiusi/TB-9707F_Mainline/issues/1
  - 12GB 版 v7.3 + 补丁：内核能启动并打印早期日志，但 `setup_arch` 的
    `parse_early_param()` 之后卡死（不 panic、不重启）。
  - 排查中修了 earlycon（`earlycon=y700fb,0x9c000000`、y700-earlycon 读
    `port->mapbase`、非缓存映射、idmap 等），能跑到 `setup_system_features()`
    0.84s；后来他们做到完整用户空间（12GB，Arch）。
  - ShioUmiusi 回复（12-15）：**12GB 版没有实机，没验证过**；他手上是 8GB。
  - issue 最后没有给出一个“12GB 已合并进主线补丁”的结论；QingTin 的本地
    `local-mods.diff` 含大量调试探针、earlycon、音频/充电临时改动。
- issue #2（2026-12-21，Nioctris）：
  https://github.com/ShioUmiusi/TB-9707F_Mainline/issues/2
  - 0016 的 `set_float_voltage=1` 用 PMI8998 公式，会把 4.48V 算成 ~4.93V（我们本来就
    没启用 0016 充电驱动，且默认参数是 off）。
  - **硬编码 /memory 是 8GB 布局，12GB 机器会丢 4GB，并且第一段多出 34MB 非法内存**
    （ABL 在 12GB 上第一段结束 0xb9900000，Shio DTS 写到了 0xbbb00000）。
  - 建议把 `/memory` 从 vendor FDT 复制过来，或者不用嵌入 DTB 而让 ABL 填。

## 3. 决定性线索：XDA 上 Nioctris 关于 12GB 早期死机的回帖

Thread: `[ROM][UNOFFICIAL][17][Gen 1] LineageOS 24.0 for Legion Y700 2022 (TB-9707F)`
https://xdaforums.com/t/rom-unofficial-17-gen-1-lineageos-24-0-for-legion-y700-2022-tb-9707f.4813616/

Nioctris（legion-y700-g1-linux 作者，他自己也是 **12GB** 机器，`docs/hardware.md`
写 RAM 12 GB / MemTotal 11.4 GiB）在回帖里说（原文）：

> My mainline port is here: legion-y700-g1-linux (dts/, kernel/build_dtbo.sh, docs/boot.md).
> I don't embed the DTB, it goes through ABL. My dts keeps the stock memory@80000000 node
> from sm8250.dtsi with size 0, and ABL fills it in (11.5 GB on my 12 GB unit). Same for
> initrd, bootargs and kaslr-seed. So you don't have to sync anything by hand.
>
> kaslr-seed shouldn't matter, without it the kernel just doesn't randomize. Boot with
> nokaslr to rule it out.
>
> **My bet is reserved-memory. The stock fdt marks every hyp/TZ/subsystem carveout no-map.
> If any of them is missing or shifted in your dtb, the kernel maps or touches protected
> memory and the board dies right after the MMU comes up, before any output. Try copying
> /reserved-memory from your stock dump into your dtb as is. If it boots, trim it down
> from there.**

这正好解释我们的现象：**卡在 Legion 标志、无任何输出** = 在 MMU 刚打开后、任何
console 输出之前就死了（不是 panic）。Nioctris 的原话是 “my bet”，不是实测定论；
但它是 12GB 机器上的实际移植经验，也是目前最吻合的解释。

另一个要点：Nioctris 的 12GB 机器**不在 DTB 里嵌入主线的 DTB**，而是让 ABL 把
`/memory`、`/chosen/bootargs`、initrd、kaslr-seed 填进主线 DTB；他的 `memory@80000000`
保持 size 0。我们走的 ShioUmiusi 路线（把 DTB 嵌进 Image，setup_arch 再换）则必须自己
提供这些信息。这是两条不同路线。

## 4. 本地证据：我们的 DTB 与 vendor DTB 的 reserved-memory 对比

- `.361` OTA 的 boot.img 里带 4 个 vendor DTB（v2.1/v2/v1/stub）；v2.1 的
  reserved-memory 地址与本机 Android `/proc/device-tree/reserved-memory` 看到的
  `cdsp_secure_heap@8bf00000` 一致 → 这份 vendor DTB 是 **12GB 布局**。
- vendor `reserved-memory` 有 **34** 个子节点；我们 mainline 合并后的 DTB 只有 **21** 个
  （其中很多节点只是名字不同、范围相同）。
- 我们 DTB 缺少的 vendor 节点（按 reg 范围/名字比对）：

| 节点 | reg / 属性 |
|---|---|
| `res_xbl_uefi_log_region@80880000` | `0x80880000 + 0x14000`，`removed-dma-pool`, no-map |
| `disp_rdump_region@9c000000` | `0x9c000000 + 0x800000`，label |
| `dfps_data_region@9e300000` | `0x9e300000 + 0x100000`，label |
| `adsp_region` | shared-dma-pool, reusable, size 0xc00000, align 0x400000 |
| `sdsp_region` | reusable, size 0x800000 |
| `cdsp_region` | reusable, size 0x400000 |
| `mem_dump_region` | reusable, size 0x2800000 |
| `sp_region` | reusable, size 0x1000000 |
| `user_contig_region` | reusable, size 0x1000000 |
| `qseecom_region` | reusable, size 0x1400000 |
| `qseecom_ta_region` | reusable, size 0x1000000 |
| `secure_display_region` | reusable, size 0xa400000 |
| `cnss_wlan_region` | reusable, size 0x1400000 |
| `linux,cma` | reusable, size 0x2000000, `linux,cma-default` |
| `mailbox_region` | no-map, alloc-ranges, align 0x400000, size 0x20000 |

- 另有 vendor `hyp_region@80000000`、`xbl_aop_region@80700000`、`reserved-memory@80860000`、
  `smem_region@80900000`、`removed_region@80b00000`、`pil_*` 等 19 个节点，与 mainline
  现有节点范围相同、只是名字不同（如 mainline 的 `memory@80000000` 就是 vendor 的
  `hyp_region@80000000`），不需要重复添加。
- 我们已改的三处（memory/xbl-aop/cdsp-secure-heap）在 mainline DTB 中确认生效：
  - `/memory reg` = 0x80000000+0x39900000, 0xc0000000+0x140000000, 0x200000000+0x180000000
  - xbl-aop@80700000 0x160000，cdsp-secure-heap@8bf00000 0x4600000。
- mainline 还多了一个 upstream 的 `adsp-rpc-remote-heap`（reusable/no-map），不在 vendor
  列表里；暂时保留。

## 5. 结论 / 下一步（已研究清楚，按此动手）

**最可能的原因**：我们的嵌入式 DTB 的 `/reserved-memory` 不完整（缺 15 个 vendor carveout）。
在 12GB 版上，某些被 TZ/hyp/子系统保护的区域被内核当成普通内存映射/触碰 → MMU 打开后
立刻死，屏幕停在 Legion 标志，USB 还没起来，没有 panic 日志。Nioctris 在 12GB 上给出
的同款建议是“把 stock /reserved-memory 原样复制到你的 dtb；能启动后再精简”。

**修复**：把上表 15 个 vendor reserved-memory 节点（含属性）加入
`kernel/dts/sm8250-lenovo-tb9707f.dtsi` 的 `reserved-memory` 块（用本机 `.361` vendor DTB
的 12GB 数值），保留现有 21 个节点。重新编译 DTB + Image + initramfs（不涉及任何电压/电流
参数，安全）。刷 boot_a 测试。

**备选/验证**：
- 若复制后仍不行：试 Nioctris 的“ABL 直接传主线 DTB”路线（自定义 dtbo_a，mainline
  DTB 不再内嵌；ABL 会填 memory/bootargs/initrd/kaslr-seed）。
- 可在 `chosen/bootargs` 加 `nokaslr` 排除 KASLR；加 `earlycon=qcom_geni,0xa90000
  console=ttyMSM0,115200` 尝试串口（本机没物理 UART，仅备选）。
- QingTin 的 `local-mods.diff` 里除 /memory 外的早期修改（earlycon/idmap、stop_machine、
  skip free_initmem、slub 探针）大多是调试代码，不是当前首要；若 reserved-memory 修复后
  仍卡在 `setup_system_features` 再回看它们。
- 还可用 XDA 回帖的“ABL 填 memory/bootargs/initrd”路线直接绕过 embedded-DTB 问题。

## 6. 资料链接

- ShioUmiusi/TB-9707F_Mainline: https://github.com/ShioUmiusi/TB-9707F_Mainline
- issue #1: https://github.com/ShioUmiusi/TB-9707F_Mainline/issues/1
- issue #2: https://github.com/ShioUmiusi/TB-9707F_Mainline/issues/2
- QingTin-YL/y700-arch-steamos: https://github.com/QingTin-YL/y700-arch-steamos
  (`arch-steamos/local-mods.diff`, `ubuntu/README.md`)
- Nioctris/legion-y700-g1-linux: https://github.com/Nioctris/legion-y700-g1-linux
- XDA thread: https://xdaforums.com/t/rom-unofficial-17-gen-1-lineageos-24-0-for-legion-y700-2022-tb-9707f.4813616/
  （post-90867745 附近 Nioctris 的 12GB reserved-memory 回帖）
- Nura wiki: https://wiki.nura.eco/wiki/Lenovo_Legion_Y700
- lore.kernel.org 上的 Y700 Gen1 DSI/C-PHY 线程（Jiekai He）
