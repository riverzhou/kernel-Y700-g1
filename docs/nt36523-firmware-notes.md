# nt36523 固件逆向笔记（2026-12-26）

固件：`work/fw/novatek/nt36523.bin`（196608 = 0x30000 bytes）。

## 头与分区（按 nvt_bin_header_parser 解）

- bytes[0:4] = end = 0x200；byte0x20=0x03 → cascade_2nd_header_info=1。
- info_sec_num = 14（cascade 时从 0x30 到 end/2，最后 +1）；partition = 16。
- **ILM**: BIN 0x200, size 0x189ef → SRAM 0x0, crc 0xb0f2147b
- **DLM**: BIN 0x22000, size 0xbef7 → SRAM 0x20000, crc 0x7011c8db
- 尾部两个 header（各0xff）在 SRAM 0x2bef8 / 0x2bff8；文件 0x18bef..0x22000 和
  0x2def7..0x30000 为 gap/其他（未详解）。
- 解析脚本：按驱动 `nvt_bin_header_parser()` 的 cascade 逻辑（先 ILM/DLM 12字节头，
  然后 info 段 16字节/项，find_bin_header 后 cascade 时 pos=end-0x10）。

## ISA

- **Andes NDS32**，混合 16/32 位；Black Alps 2026 talk “The MCU Under Your Fingertips:
  Reversing Tablet Touchscreen Controller”（Petr Hodina / David Heidelberg）对 Xiaomi Pad 5
  的 NT36523 固件同样判为 NDS32，并扩展 radare2 ESIL 做 MMIO 跟踪。
  https://blackalps.ch/ba-26/talk/the-mcu-under-your-fingertips-reversing-tablet-touchscreen-controller
- WSL 构建的 radare2 6.2.7 有 nds32 插件：
  `/tmp/r2src/build/binr/radare2/radare2 -q -a nds32 -b 32 -c "aaa; pd 40 @ 0x344" /tmp/ilm.bin`
  （/tmp/ilm.bin 是 BIN 0x200 开始 size 0x189ef 的 ILM；DLM 为 /tmp/dlm.bin）。
  `aaa` 能发现一批函数；没有 ESIL/反编译可用但反汇编足够读控制流。

## 入口（初读）

- 0x0: `j 0x344`（重置向量）。
- 0x344 的代码检查 `sp == 0`（beqz sp,0x388）：cold boot 走 0x388 初始化；否则异常
  返回路径（保存到栈、sret 等）。0x388 之后设置 IVB、`movi sp, 196096`（0x2FE00，恰是
  EVENT_BUF 顶！）、读 MSC_CFG 等，最后 `movi ta, 0x4ba; jral5 ta` 调用 0x4ba。
- 0x4ba 是一段小型初始化：写 MMIO 地址 258285=0x3f0ed、258266=0x3f0da、258121=0x3f049
  （movi a0/a1，lbi/sbi 读写）——后续可对照驱动 mem_map 命名。
- 下一步：从 0x4ba 的调用图及 event-buffer 相关地址（0x2fe00 区域）追 reset-state
  (0xA0–0xA3) 的写入/读取逻辑；host 命令链等。

## IDA Pro 9.5 使用记录（2026-12-26）

- `procs/nds32.dll` 存在 → IDA 能反汇编 NDS32：以 raw binary、processor=nds32、
  image_base=0、entry_point=0、file_type=binary 打开（`work/fw/nt36523-ilm.bin`）。
- MCP ida：`idb`成功打开；`ida_auto.plan_and_wait(0, maximum_ea)` 后 `ida_funcs.get_func_qty()=957`
  （自动分析默认没跑，要 plan_and_wait）。
- **Hex-Rays 没有 NDS32 解编译器**：plugins 里只有 hexarm/hexmips/hexppc/hexrv/hextricore/
  hexv850/hexdalvik/hexqdsp6/hexx64/hexarc 等，没有 hexnds32；
  `ida_hexrays.init_hexrays_plugin()` 返回 False，`decompile(0x344)` 返回 None。
  → 无法用 IDA 的“反编译”功能做 NDS32 的 C 伪代码；只能用 IDA 的反汇编/函数图/xref，
  外加 radare2 NDS32 反汇编、人工读汇编。
- IDA 的自动分析把 0x0..0x3c8 认成一个函数 sub_0（含 0x344），0x4ba 可另建函数；之后
  可用 IDA 函数浏览器/交叉引用来读调用图。

## RESET_COMPLETE (0x2FE60) 相关函数（IDA 反汇编初读，2026-12-26）

IDA 搜 immediates 0x2F000–0x31000 得 169 条；其中：
- fcn 0x56e–0x59a：先 `jal 0x2296`；若返回0则ret；否则
  `movi r1,0xffffff9f; movi r0,0x2FE60; sbi r1,[r0]`（写 0x9F 到 RESET_COMPLETE?），
  再把 r6 的低字节/>>8 写入 0x2FE61、0x2FE62；若 r6!=0 还写 `0x3F04A <- 0x55`，
  然后循环。可能与清零/重置状态写有关，还不能确定语义。
- fcn 0x698–0x73a：读 0x2FE78、0x2FEF1/2FEF0；分支里写 0x2FE60=0x8F、0x2FE61、
  0x2FE62、0x2FE63、0x2FE64（读 0x3F007/0x3F004 的字节写入）；调用 sub_24C2 三次
  （参数含 2、1 等）并在 0x2FE78 写0。这像是 RESET/FW-info/事件缓冲的一组字段写入。
- 仍需：把 0x2FE00 区各 offset 对到驱动 mem_map 的名字；找写 0xA0–0xA3 的代码/延迟状态机。
  （IDA 无 NDS32 Hex-Rays，以上是读 IDA 反汇编；radare2 也一致。）

### 2026-12-26 19:40 ILM xref 续查（IDA headless；无 Hex-Rays，NDS32 反汇编）

- `RESET_COMPLETE`(host读 0x2FE60..65，检查buf[1]=**0x2FE61**) 的直接 immediate store 只有 5 处：
  - sub_56E 0x57a: 写 0x9F 到 2FE60（+r6 low/high 到 2FE61/62）；
  - sub_698 0x6c0: 写 0x8F；sub_758 0x812: 写 0x00；sub_88FE 0x8920/0x8934: 写 0x8E / 0x9E（sub_8938 往2FE61写-1）。
  这些都不是正常状态 0xA1/A2/A3。
- 0x2FE61/62/63 直接 immediate 也只出现在上述失败/异常写者。
- 0xA1/A2/A3 常量出现在 `sub_9AD6`（0x9af4/9b00/9b0c）、`sub_B494`（0xb4a6/b4b2/b4d4）等，但都是 `mov r0,#9; mov r1,#0xA1..; jal nullsub_4`
  → `nullsub_4` 位于 0x98CC 仅 `ret lp`（编译掉/占位），**不写状态**。
- 之前猜测 `sub_5382` 写 reset state：查 `[gp-0x105C]` 由 sub_45A2→`jal sub_867E`返回；sub_867E→sub_E630 `movi r0,#0x2FE00; ret`。
  所以 sub_5382 写的是 `0x2FE00+0xA0..=0x2FEA0..` 一组字段（16-bit 状态来自 `gp+0x8E0`），**不是 host 读的 0x2FE61**。纠正早先猜测。
- 学到的：`gp+0x8E0` 两个写者 sub_7012(0x70b8, 写 gp-0x14B4 的值)/sub_7CD8(0x7e80, 写0x7D) → 它也非 host reset state。
- 下一步：正常 0xA1/A2/A3 很可能通过 base 0x2FE00+0x60 的指针/间接 store（或 DMA）；需找 sub_E630 的调用者/在该区域内基于base+0x60的写。

### 2026-12-26 19:50 ILM：找到 host 读的 state 字节写者 sub_49B6

- `sub_49B6`: `lwi r1,[gp-0x105C]`（=0x2FE00）→ `sbi r0,[r1+0x61]`（即 **0x2FE61**），另写 `[gp-0x180C]+0x3E`；34 个 caller。
- 这些 caller 前一条 `movi r0,#...` 的常量：1,2,3,4,5,6,0xA,0xB,0x66,0x67,0x68,0x69,0x6A,0x6F,0xD0..0xD3,0x51,0x52,0x82..0x84,0x60..0x62,0x65,0x7,0xC 等（大致）。
  → 0x2FE61 是**通用 fw 状态/事件码**；boot 初期它会是 A0..A3，之后会被设成别的值。host 的 `nvt_check_fw_reset_state` 仅在这个窗口读。
- `sub_49A6`: `sbi r0,[0x2FE60]`（低位字节），5 callers。
- 尚未找到设 A1/A2/A3 的 caller（可能后续由寄存器/变量/表驱动，或某些 caller 的 r0 非 immedi）。下一步：继续在 caller 的间接赋值/表里找；别把“general status byte”当作纯 reset 状态。

### 2026-12-26 20:00 纠正 + 状态机调用链（ILM）

**纠正上条**：Novatek SPI read 的 buf[0] 是地址；参考 `nvt_read_pid`（buf[1]=data@PROJECTID 0x78），
host 的 `buf[1]` 对应 **0x2FE60**（不是 0x61）。因此写 0x2FE61 的 `sub_49B6` 不是 host reset state 的 setter
（那是另一个 fields/event code）；真正的 setter 是写 `0x2FE00+0x60` 的 **`sub_49A6`**。

`sub_49A6` 的 5 个 caller（前面的 movi r0）就是状态迁移：
- `0x99de` (sub_99C4) → **0xA0 (INIT)**
- `0x9a4a` (sub_9A36) → **0xA1 (REK)**
- `0x8328` (sub_8312) → **0xA2 (REK_FINISH)**
- `0x1738` (sub_171A) / `0x9d42` (sub_9D2E) → **0xA3 (NORMAL_RUN)**

`sub_9A36` 设 A1 后顺序调用：`sub_523C` → `sub_9A02` → **`sub_9176`**（430B 大函数）→ **`sub_8312`**（入口即设 A2）。
→ **卡在 A1 未到 A2 = 卡在 sub_9176 及其调用链里，根本没走到 sub_8312。**
`sub_9176` 内有多处自旋等待（如 0x9278 wait 某变量==1、0x928a wait ==0xA、0x9298 wait 某变量），
也有 `sub_DF1C` 之类调用；下轮要逐条分析这些等待/依赖（可能就是 REK baseline 的硬件握手/校准）。

### 2026-12-26 20:10 sub_9176 内等待分析

`sub_9176`（163 instr）里 backward 循环：
- 0x9278: `lbi r0,[r1]; bnec r0,#1,loc_9278`，r1=[gp-0x13BC]；该 [ptr] 在 0x91d6 才被设 1 → 通常立即通过（除非别处改 0）。
- 0x9288: `lwi r0,[gp-0x13C4]; bnec r0,#0xA,loc_9288` → **等 gp-0x13C4 == 0xA**（在 sub_2296()!=0 分支里）。
- 0x9298: 等 [gp-0x13BC]==1（同前，正常应已1）。
→ 唯一明显的“可能永久等”是 0x9288 等 gp-0x13C4==0xA。gp-0x13C4 在 ILM 中 45 处读写（全局状态机/计数器）。
下一步：看 `sub_2296()` 是什么条件；以及其他可能阻塞的调用（sub_DF1C 等）。

### 2026-12-26 20:20 sub_9176 等待依赖（gp-13C4==0xA）

- `sub_2296()`: `return (*(u8 *)(gp-0x1131) <= 1)` 的布尔；gp-0x1131 只在 sub_2574 (0x25ce) 由 r6 的 flag 位计算后写入。
- 写 gp-13C4=0xA 的地方（从 45 处 xref 中筛出）：
  - **sub_341E** 0x34da / 0x351a / 0x353e —— 依赖 gp-0x123D / gp-0x123F 归零等计数器条件；
  - **sub_1171C** 0x11760 —— 先 `sub_2296()!=0`，再等 `[0x2FEF0]==0x32`，然后 set 0xA；
  - sub_10CF8 写 r8（非 immediate）；其它多为收尾设 0xD。
- 所以 sub_9176 的 wait(0x9288) 是**等另一条状态机/事件把它推进到 0xA**；若那条线没被运行/条件永远不满足，就卡 A1。
- 下一步：把 sub_9176 的调用树（sub_DF1C/sub_F506/sub_CA4C/sub_CB2C/sub_CC18/sub_90FA/sub_89D0/sub_8A28/sub_838C/sub_2296 等）与 sub_341E/sub_1171C 的触发路径对照，确认谁会设 0xA、是否可能缺失。

### 2026-12-26 20:30 sub_9176 → 0xA 生产者路径 / 前置 gate

BFS(IDA CodeRefs) 最短路：
```
9176 -0x924e jal-> 90FA -0x9150 ifcall-> 9156 -0x9162 jal-> 9050
 -0x90d2 jal-> 113D0 -0x113f4 ifcall-> 11432 -0x1147e jal-> D2C2
 -0xd2e4 jal-> 1171C  → (sub_2296()!=0 且 [0x2FEF0]==0x32) set gp-0x13C4=0xA
```
`sub_9050` 自己在 0x90c4/0x90c6 设置 `[0x2FEF0]=0x32`（然后调用113D0...），所以那条等待条件本应先满足。

**但 sub_9050 有一串前置 gate（提前 return 就没人设0xA）**：
- 0x9052: `gp-0x159E != 1` → return
- 0x9058: `sub_DF1C() != 0` → return
- 0x905c..9060: 自旋等 `[gp-0x13BC]==1`，随后 9064..9066 再确认 `==1`，否则 return
- 0x906a..9070: `*(gp-0x1410) != 1` → return
- 之后 907a sub_8D04、9084 sub_2296 分支、90d2 sub_113D0...
- `sub_9156` 9156→9150 后又在 9166..916a 等 `[gp-0x13BC]==0`（bnez 9168 自旋）。

若这些 gate 任一个失败 → sub_90FA 返回但没设先生 0xA → sub_9176 @0x9288 就永远等 gp-0x13C4==0xA。
下一步：分析 gp-0x159E, gp-0x1410, sub_DF1C 的意义（以及9156 的 gp13BC==0 等待是否更可能挂）。

### 2026-12-26 20:40 gate 语义初解

- **sub_DF1C()**（0xdf1c）：
  - sub_DF12() → 读 **0x3F061** bit7；若 bit7=1 → return 0
  - 否则 sub_DF08() → 读 0x3F061 bit2；若 bit2=1 → return 2
  - 否则 → return 1
  → 它是基于寄存器 0x3F061 的 3 态条件（0/1/2）。0x3F061 的硬件意义待查。
- **gp-0x1410** 是 pointer，sub_7CD8 在 0x7d6a 初始化为 **0x38D31**；相邻 gp-0x13BC=0x38D30。
  `[gp-0x1410]` 即读 0x38D31 byte（在 sub_9050 gate 要求 ==1）。
- **gp-0x159E** 是 byte flag；写者：sub_7CD8 0x7e4c、sub_F506 0xf536/0xf53e、sub_F900 0xf904。
  sub_9050 要求 ==1；sub_9176 也有该 flag 关联。
- 所以 sub_9050 gate 实际是：gp-159E==1、sub_DF1C()==0（0x3F061 的 bit7=1）、0x38D31==1 等；任一失败即提前 return → 无人设 gp-13C4=0xA → sub_9176 死等。

## 2026-12-27 A 型 resume 卡 A1 的 gate 实测（#142–#144，临时诊断，不在正式树）

- 启动 0x39c: `movi gp,#0x2D698` → 变量真实地址（`gp` 偏移）：
  - gp-0x13C4=**0x2C2D4**（sub_9176 等它==0xA 的自旋）；gp-0x159E=**0x2C0FA**；gp-0x1410=**0x2C288**（→0x38D31）；
  - gp-0x13BC=0x2C2DC（→0x38D30）；gp-0x1131=**0x2C567**（sub_2296: 值<=1→true）。
- #142 timeout 时通过 host SPI(nvt_set_page+CTP_SPI_READ)读：`buf[1]` 是该 addr 的值（用 0x2c288→31 8d 03=0x38D31 验证）。
  - timeout: 0x2C2D4=**0x0D**, 0x2C0FA=**0x00**, ptrs ok, 0x2C567=1, **0x3F061=0x00**；
  - #143/#144 成功时 PRE（等待前）与 OK：以上**全部同 timeout**（0x0D、0、ptrs、1），**唯一差异 0x3F061**：成功=0x04/0x14/0x1c/0x24（都 bit2=1），timeout=0x00。
  - 0x3F062：成功 0x0e（变化前）、timeout 0x02。
  - **更正**：不能说 0x0D/0 是 failure gate（成功也一样）；只能确认 0x3F061 bit2 与成败相关。成功时 bit2 在等待开始前就是1 → 条件差异，不是成功后置位。
- `sub_DF1C`: 0x3F061 bit7→return0，否则 bit2→2，否则1。**84 个调用点**多数 `bnec r0,#2` 把2当正常模式；少数 `beqz r0` 自旋等0。→ 0x3F061 是全局模式选择位，不是普通计数器。
- 公开源码无 0x3F061/62 命名（元宝/NVT 子代理查 99degree/Rasenkai/LineageOS 无命中）。
- 20s wait 诊断(#141)：retry100→2000 每秒 log，state 一直0xA1（0x66 0x2B 0x23 0x20 / #142 0x62..），20s 后仍 failure → **不是等得短**，是 REK gate 死等。
- 现象：timeout 后下轮 wait 若撞到 loop 的5s rtcwake → alarm过期→长睡（loop 设计坑）；以后 loop 的 rtcwake 需 >最坏 wait。

### 2026-12-27 A0 (INIT) timeout 路径（03:11:50 新现场）

- `sub_99C4`（唯一调用者 0x15AC，经0x15bc；先调 sub_98D2，若返回!=8才走INIT）：写A0 @0x99de → `sub_8F14(0x2C254,...)` → sub_49B6(0x51) → 循环：
  - `sub_93BC`: `lbi 0x3F07F; btst #4; ret`。循环中若返回0 → 写 0x55 到 0x3F04A → 再 `sub_93BC`，直到 bit4=1；退出后 sub_49B6(0x52) → 返回 → 调用者 0x15d6 才 `sub_9A36` 写 A1。
- ⇒ host 见 A0 = 固件尚未从 sub_99C4 返回：要么卡在 **sub_8F14**，要么在 **等 0x3F07F bit4** 的 loop。
- 0x3F07F 只3处引用：0x93bc(bit4等)、0x8534/0x96cc(andi 0xC, bits2/3 选择值)；没有写它的固件指令（疑硬件状态）。
- 下次 timeout 诊断应同时读 0x3F07F、0x3F04A，并保留 gate（0x3F061等）读数，区分卡点。
- 03:11:53 timeout 读数：retry=201(2s), buf[1]=0xA0, buf[2..5]=0x01,0x2B,0x23,0x20（A0时 buf[2]=0x01；A1时0x66/0x62）。

### 2026-12-27 03:23 #145 成功读数（重要修正）

- 成功 PRE/OK 时 SPI 读：0x3F07F raw `7f 07 e0 ff ff ff` → buf[1]=0x07（bit4=0），0x3F04A raw PRE `4a 00 ff 00 00 01`、OK `4a 00 ff bf c4 01`。
- 若 `btst r0,r0,#4` 是“bit4→r0，非0才退出”，成功时 bit4=0 应卡住；与观察矛盾。
  → **不能断言“等0x3F07F bit4==1”**；NDS32 btst 语义/位序或读取解释待核。只保留 raw 值：success 0x3F07F=0x07。
- 期待 timeout 的 0x3F07F/0x3F04A 对比（#145 尚未出现 timeout）。

### 2026-12-27 03:25 NDS32 btst 语义核实
- Ghidra NDS32 SLEIGH (Noelo-Lab/kuna nds32.sinc): `:btst Rt, Ra, Imm5u { Rt = (Ra >> Imm5u) & 1; }` → `btst r0,r0,#4` 确实测试 bit4。
- 成功时 0x3F07F=0x07(bit4=0) 与 loop 不矛盾：成功 resume 可能不走 sub_99C4（sub_98D2()==8 分支/已 NORMAL_RUN），不在同一阶段。不能以成功读数否定“等bit4”；仍需 timeout 时的 0x3F07F。

### 2026-12-27 11:51 #164 新基线 succ50 再复现 A1 timeout（签名完全同旧）
- `nvt_check_fw_reset_state retry=201 buf[1]=0xA1, 0x66, 0x2B, 0x23, 0x20`；`firmware not NORMAL_RUN ret=-1`。
- 与 #141/#142 A1 timeout 的 buf 完全一致（非 A0 的 buf2=0x01）→ 老 A1（REK baseline sub_9176 gate）死等复现，不是新亚型。
- 之后 DPMS off→on 重新 panel prepare 后无新 NVT_ERR；用户说屏亮。
- 下一步：若再抓，需要诊断 build 同时读 timeout 时 0x3F07F/0x3F04A + gate（0x3F061等）；clean #164 没有这些读数。

### 2026-12-27 12:05 细读 sub_9050 / sub_DF1C / sub_9176 的反汇编更正

- `sub_DF12`: 读 0x3F061 **bit7**（srli r0,#7）；`sub_DF08`: 用 btst 测 **bit2**。
- `sub_DF1C`: bit7=1 → return 0；否则 bit2=1 → return 2；否则 return 1。
- `sub_9050`（0x9050–0x90f8）逐行：
  - 9052 gp-159E !=1 → return
  - 9058 jal sub_DF1C; **905a bnez r0 → return**（必须返回0，即 0x3F061 的 bit7=1）
  - 905c..9066 等并确认 gp-13BC==1；906a..9070 要求 gp-1410==1
  - 9074..9082 写 [gp-1464+1]=9、sub_8D04、写 [gp-1464+1]=0xA
  - 9084 sub_2296 → r7；**908a beqz r7, 90A4：返回非0走 908c 提前返回；返回0才走 90A4**
  - 90A4..90d2：写 0x2FEF2=0、0x3F04A=0x55、等 sub_EF98、sub_3FA4、写 0x2FEF0=0x32、sub_24C2、jal sub_113D0（后者可达 1171C set gp13C4=0xA）
- 所以 **成功读数 0x3F061=0x04 (bit7=0,bit2=1) → sub_DF1C=2**：`sub_9050` 905a 会立即 return，不能由 9050→113D0 设0xA。成功时 0x3F061 bit2=1 path 走的是 `sub_9176` 的 91ae branch（不是 91c0）。此前“timeout 因 sub_9050 gate 早退 → 没人设0xA”的推断不完整。
- `sub_9176` 关键分支：91a6 sub_DF1C；**91aa bnec r0,#2, 91c0**（==2 走91ae；否则91c0）。之后 9206/9222/9230/9252 还依赖 gp-D5FC、gp-11DA、gp-1568 等。9284 call sub_2296；**9286 beqz → 9296（等 gp-13BC==1）；非0才 9288 自旋等 gp-13C4==0xA**。
- → 是否真的死在 9288 不能只凭 gp13C4=0x0D+success 3F061=4 推定；需同时知道 gp-D5FC/gp-11DA/gp-1568 两条分支的实际值。旧 gate 对比也不完整。下一步逐条跟踪 sub_9176 的分支条件，对照能取得的既有日志。

### 2026-12-27 12:12 继续逐行：gp13C4→0xA 生产链

- **sub_2296**（0x2296）: `lbi gp-1131; subi #1; slti #1; ret` ⇒ 返回 `gp-1131 <= 1`。
- **sub_90FA/sub_9156**（同一段）：90FA 读 `[r10]` 字节；==1 时 jal sub_10D52→r9，然后调 sub_9156；`sub_9156` 里 call sub_8A9A（带参数 gp-D696/D695）、`jal sub_9050`，随后 **9166..916a 自旋等 `[gp-13BC]==0`**，最后写 `[0x3F04A]=0x55` 返回0。若 `[r10] != 1` 则直接到 916C 写 0x55 返回。→ 调用子9050后还多一个 13BC==0 等待条件。
- **sub_113D0**：写 0x3F04A=0x55，`gp-123A` 等调度环，调 sub_431A(1)；若==1 则 ifcall sub_11432；循环取决于 `[0x2FEF2]`、gp-123A 状态；非直接 gp13C4 setter（链中可达 1171C）。
- **sub_1171C**：清 gp-13BC、gp-1410，`sub_EFC6(1)`；若 `sub_DF1C()!=2` 写 `[0x2FEF0]=0x30`；写 0x3F04A=0x55；自旋等 `[0x3F403]==0`；若 `sub_2296()!=0` → 自旋等 `[0x2FEF0]==0x32` → **写 gp13C4=0xA**；若 sub_2296()==0 → 写0x2FEF0=0x32、调 sub_24C2(...)（不写0xA）。
- **sub_341E**：多分支事件处理（gp-123D/123E/123F、gp-264、gp-20C/210、0x3F403 等）；在 34D8-34DA、3518-351A、353C-353E 等可写 gp13C4=0xA，条件是计数器归零 / gp1131==1 等。
- 关键待解：timeout 的 gp-D5FC、gp-11DA、gp-1568、gp-123A/123D 等的实际值旧日志没采；没有这些，静态上无法唯一确定它是卡在 9288 还是 11758/11758 等别的自旋。

### 2026-12-27 12:20 继续逐行：下一层函数与更多等待点

已读：sub_431A / EFC6 / EF98 / 8A9A / 8632 / 45C2 / 1694C(memset library) / 10D52 / 10D8A / 1057A / 11432 / D1E8 / 24C2 / 3FA4。

- `sub_EF98`: 返回 `0x3F403 < 1`（即==0）——9050 path在90ba处循环等它非0(=0x3F403==0)。
- `sub_1057A`: 写0x3F04A=0x55 后自旋等 `0x3F403==0`。
- `sub_1171C`: 同样先清0x3F04A=0x55 并自旋等0x3F403==0，然后等 sub_2296!=0 且 [0x2FEF0]==0x32 才 set gp13C4=0xA。
- `sub_24C2`: 把参数写入 0x3F7C0..0x3F7C8，设置 0x3F7CC/3F7CB=1 触发，然后 **自旋等 `[0x3F7CB]`/对应标志归零**，期间循环写0x3F04A=0x55。若 ack 永远不来会卡这里。
- `sub_10D52`: 清缓冲并 sub1057A，设0x38D40=2，调 sub_10D8A，然后 **等 0x38D42==0x8F** 才继续（写0x3F04A=0x55）。
- `sub_11432`: 只处理 gp-123A 状态 4/6/10/9/11；`sub_45C2` 会在满足条件时把 0x2FEF3 的值(4/3/6/10/9/11)写入 gp-123A。它通过 ifcall从 113D0 被调用。
- `sub_10D8A`→ ifcall sub_10DE0（未读）
- `sub_3FA4` 操作 0x3F7F8/7FC/7CD、gp-123F、0xC8 循环及 BC5A；`sub_431A` 看 gp-1131==1 调 sub432C(0x2C290) else 0x2C218（未读 432C）。
- 结论：失败可能是多个自旋点之一（0x3F403、0x38D42==0x8F、0x3F7CB ack、0x2FEF0==0x32、gp13C4==0xA、gp13BC==1）；旧日志只有部分值，静态无法唯一确定。

### 2026-12-27 12:28 继续逐行：432C/10DE0/BC5A/DEB4/E48C/11278/11370/D2C2/96A6/93A8

- `sub_432C`: 按 r0 索引读 `r1[2*r0]`，`(val-0xA5)<1` 判断是否==0xA5（返回bool）。
- `sub_10DE0`: 调 sub_10C78；若 r6==1 置 r0=r6（继续到10DEE未读）。
- `sub_BC5A`: 参数 n→延时循环（milliseconds/?? 计算），每轮写0x55到0x3F04A；r0==0则跳过。
- `sub_DEB4`: 写0x3F06A：`xlsb r0` 清除bit0，再或入 r0 bit0 → 设置/清除0x3F06A bit0，并保存 OR 后的值到 `[0x3F06A]`。
- `sub_E48C`: `r0 = (r0<<5)|r1` 写 `0x3F042`。
- `sub_11278`（`11432` state4 的处理）：
  - `if gp-1818 < gp-151A return`；否则把 [gp-1464+1] 设为4并 sub_F506
  - call sub_93A8；若返回非0或 gp-153B∈{4,5}...
  - 看 gp-F5E==1 则在一堆 gp-1314/sub_8632 循环（直到 gp-1314==0）；否则 sub_D3F8
  - 然后 sub_2296 分支：1→根据 gp-153B/gp-17C4 调 sub_DEDA 多组参数；0→sub_DEFE
  - finally call sub_229E/sub_22B6/..., gp-1410=1, sub_8632
- `sub_11370`（state6 处理）：设 state6、sub_F506、sub_F5AE（0x38D40==?），清 gp-14DC，置 gp-13BC/gp-1410=1、gp-1523=1；若 gp-1588==1 则 sub_8D04→sub_D0C4→sub_8632。
- `sub_D2C2`: 写 0x2C4CC+..., sub_D2FA/9672；state9；sub_F506→**sub_1171C**；之后设标志/BCCC。→ state 路径可直接到 1171C（gp13C4=0xA 的生产者）。
- `sub_96A6`: 调 sub_9646 延时（gp-1816*0x186A0 参数）
- `sub_93A8`: `if gp-F5E==1 return 1; else return (1 < gp-1575)`（bool）
- 仍未读：DB3C/E3AE（大）、D0C4、DEDA、DEFE、D3F8、10C78、10DEE、10CE...等；198可达列表继续推进。

### 2026-12-27 12:35 继续逐行：DB3C/E3AE/D0C4/DEDA/DEFE/D3F8/10C78 系

- `sub_DB3C` (198B): 组装共享寄存器邮箱（0x3F...）后写0x3F04A=0x55、置 **0x3F140=1**，然后 `lbi; beqc #1, loc_DBFA` 自旋等 [0x3F140]!=1。若一直为1会卡这里。是 where event/queue packing ends.
- `sub_E3AE` (222B): r7==2时先 sub2296; 有 `0x2FEF6==0xEC` 等待环, sub_24C2; 写0x3F00E/3F01A=0、0x3F040=OR(r6,r7)，0x3F04A=0x55；r7==2还要等 sub_E646 返回0；清中断掩码；DF1C==0时写3F046=0；最后写 3F0DA=低 nibble 等 & r10、3F0ED & 3F041=0x55。是事件/IRQ发送尾段。
- `sub_D0C4`: state4 时按 gp1588 从 0x2FExx+2/+3取值，若 gp1523==2 且值>=4 减3；否则取 [r0+4]；返回。
- `sub_DEDA`: 写入组合字到 GP128C+3F06E，并置 0x3F06D=5；`sub_DEFE`: 清0x3F06D=0。
- `sub_D3F8` (state4 内 sub_D3F8 分支): 跑 sub_F506/gp1410=1/清gp1314，循环 gp1314 (若未0则不断 sub8632)；若 early gpF5E!=1 → gpF5E==0才继续 sub2296；在 D438 等 **sub_EF98（0x3F403==0）**，否则循环 8632/写3F04A；之后可能 sub_A98A→sub_24C2，最终 sub_F506 写 state8。
- `sub_10C78` (big 218B): 以 0x31C20等 0x190字节缓冲反复循环 gp1530<r12；**10CF2: 等 gp13C4==0xA**，随后写回 gp13C4=0xD，按 r7 的 1/2/other 调 sub_FDC2/FE16/10C56；调用 sub_1057A 处理邮箱；循环通过 sub95EE/E330/FF46等。
- `sub_10DE0`→`sub_10C78`，r6==1→10DEE→sub_1057A→FF76。
- 这些是 A1 时间窗内可能触及的握手/状态机延续；仍无法单靠静态确定 timeout 卡哪一台。

### 2026-12-27 12:45 继续：A360/E138/EA9C/CD24/A83A（大批量）

- **sub_A360** (440 insn, biggest) + **sub_A83A**: 大量查表/除法插值循环，表在 0x320D0/0x32260/0x32710/0x328A0/0x21680/0x219A0/0x34C10/0x34F30 等；读 gp-D696/D695/D674/D673/1248/1583 等，最后较大拷贝调用 168E4/27BE；**不写 0x3F04A，不碰 reset-state/gp13C4，像触摸/笔校准或数据计算 routine**。是否 A1 相关：只是从 9A36 可达（计算库），不是 boot 状态机 gate。
- **sub_E138**: 0x3F500..3F51A/3F578..579 配置，DD10 延时、BC5A 延时；r0==3 时走 sub2296 分支；r0==0 或1 控制 0x3F500/501 等位（唤醒/手势/状态）。不是224/13C4；可能是 DSI/TDDI mode 相关状态。
- **sub_EA9C**: 读 gp-1556、gp-1464+1 状态、DF1C==2 等选择多个常数写 [r6]，并写 3F44/2FF80等; 像是事件/坐标值填表（从 sub_F506 的日志路径调）。
- **sub_CD24**: 调 sub8D04/DF1C; 若DF1C==2 →写 gp1424+0x80 |=0x3000; 清13BC/1410, EFC6; 等 DF1C未==2时写0x2FEF0=0x30; 然后等 **sub_EF98 (0x3F403==0)**、sub2296; 若2296==1 →等 **sub_2C96** 返回0; 再按DF1C分支、写0x2FEF0=0x32、sub_24C2；后段还有 gp-1818/151A/3F423/7C8E 等。是另一条会阻塞的 gate。

### 2026-12-27 12:50 继续：9F6A/9494/5C74/C8C4

- `sub_9F6A`(101): 以 0x2E054.. 查表(2×0x640 entries)，比较 0x96阈值，设置位图；0x33070/35BB0 表读取+sub_A07E/sub_A83A；像压力/范围/校准数据处理，不碰0x3F04A/reset state。
- `sub_9494`: 复制 0x17234/17240 表到栈，计算 count/阈值并写 0x2FFE0..2FFE3、0x0??; 根据计数延时 sub_BC5A；sub_865E；最后 sub8632 投递事件。
- `sub_5C74`(88): 循环200次查 0x2D560 表插值（`mul/div 0x1EA`, 0x31/0x64 阈值）；像触摸坐标/压力线性化；不碰状态机。
- `sub_C8C4`(81): 状态机：E330、DF1C!=2 时 sub2C10；置13BC/1410=1；清gp12EC；按 gp11A4、r6 写 gp14FF、gp14FE；49B6(0x60)；若DF1C==2: 若r6!=1→49B6(0x61)循环等 gp12EC=0、每次重写0x3F04A=0x55并置gp1410=1; r6==1→EFC6→**等sub_EF98(0x3F403==0)**→49B6(0x62)... 还会等 0x3F423==2; 多分支…

### 2026-12-27 12:57 继续：D130/F5AE/DDAE/10308

- `sub_D130`: 写0x3F04A=0x55; 若 gp-12F0==0则循环 sub_8632 (可能有gp1579->87D0); 否则 sub2296!=0时循环等 **[0x2FEF0]==0x32** 再自旋等 **gp13C4==0xA**; 然后 sub_24C2(2,0x2C2FC,1), 视 gp-11B0 调 sub_2CA8(9/gp13C4) ; 若 sub49AE()==0xA1 或 ... sub_229E/22B6/965E/967E...
- `sub_F5AE`: 写表 0x2DDF8/2E034/2E3DC 等（索引gp134A/1339）；DF1C==2 且有 sub_F668/F68A 循环（等返回0x20），再 sub_F46E；属于滑动/手势相关转换。
- `sub_DDAE`: 配置 0x3F280/3F281/3F284/3F283（字段来自结构体），DD94/DD84/DD78/BC3E；等 3F280 bit2/3 的变化（循环最多15次，每次写0x3F04A=0x55）; gp119B等联动。
- `sub_10308`: 依 gp-1534 与 gp-1468 的 state 从 gp-26C/210/230/218/268/22C/214/24C/228/248/224 中选值返回（很大 switch 表）。

### 2026-12-27 13:05 继续：230C/27BE/FD32/CB96/8D04

- **sub_8D04** (called很多): 写0x3F04A=0x55 →  `lbi 3F380; beqc #1, loc_8D26` **自旋等 [0x3F380] != 1**；然后按 DF1C/state 跳转表（r6=0/1/2）调不同分支（含 sub_E138、sub_E4B4）；不先等该位则不能进行。
- sub_230C / sub_27BE: 填 0x3F7C0..3F7C8 + 触发 3F7CC或3F7CB=1，再循环等该位归零（期间写3F04A=0x55）。与 sub_24C2 同类 mailbox 通信。
- sub_FD32: 表扫描/极值区间检查（按 t 数组，0x216..窗），写 gp+0x1808..1814的候选值。
- sub_CB96: 读 0x174BC/0x174CC 常量表，按 r0 选 lane；按 gp-D664 数量做线性插值/修正，最后 sub_227C。

### 2026-12-27 13:12 **重大修正：sub_9A36 先设 A1 → sub_9A02 自旋等 0x3F403==0 → 之后才调用 sub_9176**

- `sub_9A36`: nullsub4(4,0x61) → gp-1503=4 → **sub_49A6(0xA1)** [写0x2FE60=0xA1] → gp1464→sub_523C(0x2C170,0x2C2F0,0) → gp1579==1时 88A6/E74A → gp13BC=2、gp1410=2 → **jal sub_9A02** → nullsub(4,0x68) → **jal sub_9176** → E73E → sub_8312 → sub_858E(2) → nullsub(4,0x69) → ret.
- `sub_9A02`（核心）：
  9a04 sub_858E(0xF); 9a0a nullsub(4,0x62); 9a12 写 **0x3F04A=0x55**; 9a16..9a1a:
  `lbi r0,[0x3F403]; bnez r0, loc_9A18` → **自旋等 0x3F403==0**；
  9a1c..9a34: sub_49B6(0x82)、sub_49B6(0x83)、sub_433A(1)、sub_49B6(0x84); ret.
- 因为 A1 在 `9a46..9a4a` 已经写入 0x2FE60，而 host 是异步 SPI 读 0x2FE60，**若卡在 9A02 等 0x3F403，host 看到的就是永远 A1，而且根本没到 9176**。此前只盯 9176 的 gp13C4 结论不完整。
- 0x3F403==0 这个 gate 也反复出现在 1171C/1057A/D3F8(EF98)/C8C4 等 → **0x3F403 很可能是关键公共握手/忙标志**。下一步：追踪谁写/清 0x3F403（寄存器可能 hardware/gpio/timeout）；读 sub_433A/858E/49B6；若阈值/超时缺少重试→可解释 A1。

### 2026-12-27 13:20 **0x3F403 是固件软件 flag：全ILM只有两处写**
- 11处引用中，只有 `sub_EF8A@ef94: sbi 1 -> 3F403` 置1，`sub_EFBC@efc2: sbi 0 -> 3F403` 清0；其余全是读/自旋。
- EF8A/EFBC 的调用者：`EFC6` 根据参数(=1→EF8A else EFBC)、`a1e`（某初始化/校准 routine 内，call DE60→EFBC）、`1320`（call EF98 检查：若不到零→DC96，否则EFBC）、`E6AE@e6b0`（先 EFBC→sub2296…）。
- 所以在 9A02/1171C/1057A/D3F8 等自旋等0 期间，必须这些路径/其它 context 执行 EFBC 清0，否则永远A1。
- 下一步：读这些清除点所在上下文（a1e所在函数、1320所在中断/事件入口、E6AE），判断固件是否单线程/被什么调度，为何可能没人清0。

### 2026-12-27 13:25 0x3F403 清0上下文
- `sub_9F6`(a1e): 读0x3F06B->gp1517；DF1C!=0 或 (gp1517&7)!=0xF → sub_DE60(20ms)? → **EFBC清3F403** → sub8D04(2) → EFF2 → 8632。→ timeout时DF1C=1，本会走 EFBC! 若被调度就能解。
- `sub_130A`(1320): DD00 → EF98；若3F403==0→EFBC 否则 DC96。
- `sub_E6AE`(e6b0): **EFBC** → sub2296；为1→E684；2C54(1)；后 **无限循环 sbi 0x55→0x3F04A（e6c8/e6ca）**——像在复位/触发重启。
- 结论：清0依赖这些事件/中断/恢复上下文被调度。**若固件是单线程而 9A02 在自旋等0，没人能来清0**；除非中断上下文可以执行 EFBC。下一步要弄清固件是否单线程/中断向量/主循环，以及 9A02 之前什么导致3F403=1。EOF

### 2026-12-27 13:35 小函数组：439A/43B2/229E/227C/22B6/2C3E/2C54/2C96/F4F6/29A0
- `sub_229E`: 写0x55→等 **0x3F7F1 bit0==0**（xlsb）。`sub_22B6`: 写0x55→等 **0x3F7F0 bit0==0**。
- `sub_227C`: 读0x3F080—改低5位(|0xA0)→`sub_168E4`?→写回。
- `sub_2C3E`: gp1131==1 ? 0x3F02A bit4 : bit3；`sub_2C54`: 0x3F02B bit5 = r0；`sub_2C96`: 返回 (gp13BC==0) || (gp123D<1)。
- `sub_439A`: 写0x55→0x38D44=r7; ifret loop 0xA5；`43B2`: r0=(r6-0x50), 0x38D44=...; 写0x2C218 table。
- `sub_F4F6`: 改 fp+0x24 bits (clear bitF? ori #4)。
- `sub_29A0`: gp1131==1→0x20A00 else0x24A00。
- 已读约76/198，剩~122（大量小helper）；**新增 0x3F7F0/0x3F7F1 等待点**。

### 2026-12-27 13:45 补读 433A/858E/49B6
- **sub_433A**: 写0x55→**又自旋等 0x3F403==0**（4344–4348）。随后按 gp1131：==1: sub24C2(2,...), sub229E, 439A, 自旋等 `[0x2C290+idx]==0xA5`, 43B2；else 走 0x2C290 另一分支同样 24C2/229E。→ 9A02 清gate后又立即再等同一个 0x3F403。
- **sub_858E**: 写事件日志环 `[gp-0x180C]`：追加一字节 r0，每项记录，环最大0x3B，末尾写0xFF。
- **sub_49B6**: 写 0x2FE61=r0 事件码 + `[gp-180C]+0x3E=r0`（此前已知），非复位状态。

### 2026-12-27 12:xx 收尾：A1 直接调用闭包剩余 114 函数全部逐行读完

- 以 `sub_9A36` 为根，按反汇编中的直接 `jal/ifcall` 目标求闭包：**201 个 ILM 函数**；其中此前已逐行 87 个，剩余 **114 个、2210 条指令**（按地址/大小分三组读完，含所有小 helper 与 5 个最大的 A360/A83A/CD24/E138/EA9C）。到此**这个直接调用闭包 201/201 有逐行记录**。
- **范围限制**：ILM 全量有 958 个函数；这里说的是 A1 直接可达闭包，不是声称 958 个全部读完。直接调用图也会漏掉通过向量表/函数指针到达的入口，所以另补读了下面的入口与中断相关路径。
- 未读函数里没有发现第二套 A1 主状态机：大量是新分组里的触摸数据处理、查表插值、坐标编码、延时、中断掩码、日志和队列 helper；真正会阻塞的仍是前面已列的 mailbox/状态变量自旋。

#### 入口拓扑 / 谁能在自旋期间清 0x3F403（重要补充）

- `sub_758`（镜像 0x12c 的向量/入口表项）→ 0x88a `ifcall sub_894` → 0x8ea `jal sub_15AC` → 0x15bc/0x15d6 分别调用 `sub_99C4`(INIT) 和 `sub_9A36`(REK)。`sub_15AC` 还有后续事件状态处理，但进入 A1 的那一条是 `sub_758 → 894 → 15AC → 9A36`。
- 向量/入口指针表在镜像 0x100 起。`sub_9F6` 只出现在表项 **0x15c**，`sub_130A` 只出现在 **0x1c4**；两者用 `smw.adm`/`lmw.bim` 保存恢复现场并以 `ret lp` 返回，没有普通 `jal/ifcall` 调用者。它们是**异步向量处理程序**（具体硬件中断源/优先级尚未识别），不能因为从 9A36 的普通调用图找不到就忽略。
- **`sub_9F6`**（0x9f6–0xa3c，逐行）：读 `0x3F06B→gp1517` → `DF1C()`；若 `DF1C!=0` 或 `(gp1517 & 7)!=0xF` → `858E(0x20)`、`gp1324=1` → **`DE60(1)` → `EFBC` 清 0x3F403** → `8D04(R=gp1464,r1=2)` → `EFF2()` → `8632(...)`。timeout 的 `3F061=0 → DF1C=1` 恰好满足它的分支条件；**若该向量被送到，它会清 0x3F403**。
- **`sub_130A`**（0x130a–0x132c）：`858E(0x29)` → `gp12D8=1` → `DD00` → `EF98()`；若 `0x3F403!=0` 则 `EFBC` 清 0，否则 `DC96` 做另一条握手。它也有直接清 0 的能力。
- `sub_E6AE`（被多个向量项、`87D0` 等调用）首条就是 `EFBC`，随后若 `2296()!=0` 调 `E684` 填全 FD 并进入无限写 0x55 的 panic 循环；它是清标志的另一路径，但会带来自杀式 all-FD，不是正常恢复。
- 因此结论要从“没人能清 3F403”改成：**清除逻辑存在于异步向量上下文，主自旋本身没有清；A1 卡住只能是 (a) 向量没被送达/被屏蔽/条件不满足，或 (b) 卡在别的自旋。** 目前没有 timeout 时的 PC/3F403 读数，不能唯一选 (a1)/(a2)。不靠新一轮现场抓取，下一步应从已有日志的事件码/0x2FE61 历史和中断使能路径静态判定。

#### 0x3F060/0x3F061 与 DE60（新验证）

- `sub_DE60` 才写 **0x3F060**：`r0==1` 时置 bit2；其余值清 bit2；同时 `r0==0` 递增字节 0x38D25，非0递增 0x38D26。是带计数的“请求/控制”写，不是普通内存写。
- DE60 调用点：`sub_9F6@a1c`、`sub_8F14@8fe2`、`sub_40FE@4116/412e` 用 `r0=1` 置位；`sub_11E00@11e2e` 用 `r0=0` 清位；`sub_8F14@8fdc/8fe0` 先 `EFC6(0)` 再 `DE60(1)`。
- `0x3F061` 在 ILM 的全部立即数引用仍只有 3 处读（`dfc` 日志、`df08` bit2、`df12` bit7），没有写立即数、没有指向它的字面量指针，也未见驱动写它。故它**多半是 TDDI/硬件异步更新的状态**；`3F060` 是触摸固件可写的邻接寄存器，二者可能是请求/状态对，但语义仍未证实（不要写成定论）。`3F061 bit2` 与成/败的相关仍只是条件性证据，不是因果证明。

#### 其余新读完函数里与 A1 阻塞链直接有关的

- **`sub_95EE`**：`DF1C==2` 时，`r7!=0` 直接返回；否则状态4 → `CD24`，否则 `9368`。`DF1C!=2` 时，状态0xB 返回；`r6!=4` 调 `958E(...3)`；然后状态9 → `CD24`，否则 `9324`。它把不同显示模式路由到不同的清门/置门分支，正常 mode2 不会再走旧的 9050 路径。
- **`sub_9368`**：要求状态!=6、gp158A==0、gp1527==0、0x38D30/31 均为1；`8D04` 后清 gp13BC/1410，然后 **`EFC6(1)` 置 0x3F403** 并返回。
- **`sub_9324`**：与 9050 同样的前置（gp159E==1、DF1C==0、13BC==1、1410==1）；写状态9/0xA、清 13BC/1410，然后 **`EFC6(1)`**。它也不是 gp13C4=0xA 的生产者。
- **`sub_CD24`** 全文读完：mode2 时置 gp1424+0x80 的 0x3000；清 13BC/1410；**`EFC6(1)` 置 0x3F403**；非 mode2 写 2FEF0=0x30；`8632(...)` 后循环等 `EF98()`（0x3F403==0）或 gp12F0!=0；若 `2296()!=0` 等 `2C96()` 非0（nullsub_3 前后两处），再按 DF1C 分支；非mode2 写 2FEF0=0x32 并 `24C2`。其尾部在 mode2/状态4/3F423<4/2296==0 时调用 `7C8E`（通过 0xAB00/0xAB01 邮箱）并可能再 24C2。调用者 `95EE` 及 `D644` 两处。
- **`sub_87D0`**：给指针指向的 16bit 计数加1；到 0x190 时 `858E(5)` → **`EFC6(0)` 清 0x3F403** → `E6AE(0x69)`。调用者 `D130@d148`、`1107E@110aa`。说明计数型超时也有清门路径，但会进一步走 E6AE。
- **`sub_DD10`** 是 3F384→DC96→等 3F380!=1 的握手，再在 3F386/3F387 被置1时循环 `DD00→DC96`；**`DC96`** 本身先写3F04A=0x55、等3F403!=1、置3F380=1再等其清零。属于显示/触摸控制寄存器组的另一组 mailbox，不是 gp13C4 直接写者。
- **`sub_CADE`** 是状态/事件收尾：`C8C4→state10→11B0=1→F506→157C=1→11F2=3→49B6(7)→DF1C`；mode2→state0xD，非mode2且1532==2→0xA，最后 F506 并 49B6(0x6F)。`sub_CC80` 中是等 13BC==1 后按 2296 再等 gp13C4==0xA 的校准/上报过程，不是主 REK。
- **`sub_95EE`/若只按 mode2 正常流程：** `CD24` 在 mode2 会直接跳过两个 3F403==0 的长等待（`cd4c beqc mode2 → cd5a`，之后 `cd90 beqc mode2 → cdba`）。所以先前把 `CD24` 当 timeout 的必经 gate 也不成立；只有在非 mode2 才进入显式等 0x3F403 清零/2FEF0==0x32 的分支。这与 `3F061 bit2=0` 时切换到“慢/异常模式”的图景一致，但仍需运行时 PC/事件码才能落在某一行。

#### 其余新读完的非阻断组（排除误当 gate）

- `A360`+`A83A` 区段（A360–A988）：按 gp1248(=0xA0/0xA1/其他)、gp1583、gpD673/4/6 选择 0x320D0/32260/32710/328A0 等压力/电容表做移位/相减/缩放并写 0x21680/219A0/34C10/34F30 等；高阈值 0x259 时写 0x1388/0xFF、清状态并调 `A83A`。另一支经 `168E4` 复制 0x180/0x190 表并调用 `27BE(...0x320)` 写大配置块。**不写 3F403、3F04A、gp13C4、gp13BC**，是触控校准/参数更新；`sub_A83A` 的独立入口位于 0xa83a，仅 `j locret` 返回，0xa83e 之后的性能代码是 A360 的分支目标，不能误算成它的独立主体。
- `E138`：按 r0=0/1/3 切换并写 0x3F500–0x3F509/0x3F51A/0x3F578–579 等寄存器，期间 `DD10`、`BC5A` 延时，是触摸/显示模式（TDDI）配置序列；无 REK mailbox gate 写。
- `EA9C`：将状态/坐标打包入 gp1424、0x2FF80..0x2FF9F，读 DF1C、10308，写 0x3F400/0x3F402（不碰 0x3F403）、29A0；属事件/坐标上报。
- `5Dxx` 一组是压力/轨迹算法（0xC9 阈值、查表、边界限幅）；`8950` 是 0x38D41 索引的触摸增益表更新；`CC80`/`CB96`/`FD32`/`FDC2`/`FDE2`/`FCF6`/`FE7E`/`10C56`/`F2E6` 是线性插值、极值扫描、位打包；`F46E/F568/F4A0/F668/F68A/F59A` 是 32 字节特征打包/滑动状态；`E330/E344/E380/E358` 是 int_mask2/3 的位使能/清 pending，`E392` 改 PSW bit0（中断总使能）；`E380` 被 `8FC`/`10CE`/`941E`/`947E` 调，`E330` 被 `10C78`、`8312`、`8D04` 系等调。另有 `DACA/DAB8/DB24/DC02/DC5A/DC96` 坐标/寄存器和握手，`BC3E` 单纯循环写 0x55，`BC5A` 定时，`E674/E684/E69C` all-FD panic。均未发现新的 3F403 清除者或 gp13C4=0xA 写者。

#### 当前静态结论边界

1. 已经读完 A1 **直接可达全部 201 个函数**，并补读异步向量项与入口；仍未识别 `0x3F061 bit2` 的硬件语义/为何 resume 后偶发为0。不能称 A 根因已明。
2. `sub_9176` 在 mode2 正常路径的实际分支与 `sub_9050` 的 gate 不同；此前“9050 gate→无人写0xA”推导已撤回。timeout 时 `gp13C4==0xD` 与成功也相同，故不能单凭它断言死等9288。
3. 候选卡点仍是多条真实自旋：9A02 `3F403==0`、9176 mode-non2 `gp13C4==0xA`、1171C/24C2/1057A/EF98 的握手、D130 的2FEF0/13C4、10C78 的13C4、CD24 非mode2的3F403等。下一步应优先从**已有**日志的 FW event code/命令应答序列串接静态路径，而不是继续猜一个等待点或增加现场诊断。
4. H1（显示侧状态→3F061 bit2=0→固件异常分支）仍是工作假设。可研究/可上游方向是 panel 0x29 后补写触摸刷新率同步页、恢复时重下固件的标准时序、以及 0x69 reset 是否影响 TDDI 显示侧；没有完成合规修复验证前不改正式树。

### 2026-12-27 12:33 **重大收窄：timeout 的 buf[2]=0x66 直接定位到 `sub_CC18` 校准循环**

- 纠正字段对应：`nvt_check_fw_reset_state()` 的 `buf[0]` 是 SPI 地址回显；`buf[1]` 是 `0x2FE60`=reset state；**`buf[2]` 是 `0x2FE61`=固件事件码**（由 `sub_49B6` 写）；buf[3..5]=0x2FE62..64。因此 timeout 日志 `buf[1]=0xA1, 0x66, 0x2B, 0x23, 0x20` 的 **0x66 是最后写入的事件码**，并不只是随机的伴随字节。
- 全 ILM 中写入 `0x66` 只有 **sub_9176@0x925c** 一处。9176 的序列：`9202: 49B6(0x06)`；按分支 `921a:49B6(0x0A)`、`922c:49B6(0x0B)`；**`925c:49B6(0x66)`**；随后 **`9262: jal sub_CC18`**；之后不论 `CC18` 返回值是否为1，**都必然到 `927e:49B6(0x68)`**。所以 timeout 二十分钟后仍读到 buf[2]=0x66，**等价于主流程没有从 sub_CC18 返回**，不是在 9A02 或 1171C 的某个自旋等，也不能只泛称“卡在9176”。
- 能到达0x66的路径本身有约束：`9252 gpD5FC==1`、`9258 gp11DA==0`；且 gp11DA 只有在 `CA4C` 中 `CADE` 返回1时被置1（ca9a），置1后本次9176不会再清0，因此0x66也排除了那条提前置11DA的分支。在 `9206` 时若 gp11DA=0 还须依次经过 `9222 D5FC==1`、`9226 DF1C()==2`，否则会跳到92BA。故**至少在该次（DF1C读取）瞬间 0x3F061 bit2=1/正常mode2**，而 timeout 事后 gate 读数0x3F061=0。先前“进入时 bit2=0 就走错分支导致卡死”的简化模型不成立：实际更像**正常mode2进入、完成到REK校准阶段后bit2状态丢失/校准握手不再推进**（或这两次读数处于不同阶段，需进一步核实）。
- `sub_C8C4`（CA4C/CADE 链上也调用它）有事件码 `0x60→0x61→0x62`；它等待 `gp12EC` 等异步应答，且调用 `1171C`（内部可置gp13C4=0xA）或CD24。历史上500ms窗口见到0x62说明当时还没走到0x66，可能是较早阶段；#141/#164那种20s不前进最终停在0x66，则已是下一阶段。

#### `sub_CC18` + `CC80` 合并主体的真实控制流

- IDA 因 inline-call 把 `CC80` 单独列成函数；它没有自己的入口保存/返回，实际与 `CC18` 共享栈帧，必须连续读 `0xCC18..0xCCCA`（`CC18` 的后续块还有未自动列出的 `c9xx` 类似情况，判读时要用地址范围补全）。
- `CC18` 开头 `E330(1)`（int_mask2 bit23 置使能并清pending；本函数末尾 `E330(0)`），清 gp12E4/gp156C/gp159C等，随后 **r7 从0巡回到4共五轮**。r7<4 时 `F8DA(r0=3,…,r2=r7,r3=0x38D41)` 把 `[0x38D40]=3`、`[0x38D41]=r7`；r7==4 时写 `[0x38D40]=0,[0x38D41]=0`。每轮还置 `[gp1410]=1`。
- 对每轮：先在 **`cc70`: 自旋等 `[gp13BC]==0`**；清0后调用 `2296()`。若2296真且计数条件满足，进入 `CC80` 共享块：`10B5A()`（恒返1）、`CB96(r0=r11,r1=1)`（按r0选表、对0x1d800/0x26238/0x36510数据做校准修正，最后写3F080），然后看 `[0x38D40]`：
  - 若 `0x38D40==3`：**`cc9c`: 等 `[gp13BC]==1`**；随后 `2296` 为真时 **`cca6..cca8`: 自旋等 `gp13C4==0xA`**；满足则调 `89D0` 做事件日志拷贝。再走 `ccb2`。
  - 若 `0x38D40!=3`（r7==4）：**`ccba`: 等 `[gp13BC]==1`**，不检查gp13C4；再走 `ccc0`。
- 每轮结束后 `r7++`，`r7<5` 回 `cc32`；五轮完成才到 `ccd2 E330(0)` 并返回0。也就是说该阶段是一个**多轮、每轮需要异步上下文来回翻转 gp13BC（先0后1）的REK校准/补偿握手**；对r7<4轮，2296为真时还需等 gp13C4==0xA。这解释为何gp13C4为0xD状态代表示尚未完成，但单读gp13C4仍不能区分停在哪一行。
- 仅凭代码，20s时最终卡点只能在三个自旋之一：**(a) cc70等gp13BC==0；(b) cc9c等gp13BC==1；(c) cca8等gp13C4==0xA**。已保存的timeout gate只测了gp13C4(=0xD)、gp159E(=0)、gp1131(=1)以及gp13BC的指针值，并**没有读[0x38D30]、[0x38D31]、0x38D40/41的值或pc**，所以静态上不能再唯一三选一。若用户后续允许诊断，最低只需读这几个已有RAM地址，不必再抓大现场；当前按用户方向不新增现场实验。

#### 可能与异步握手失联的路径

- `gp13BC` 在9176入口由代码置1；CC18内部没有把它清0的写者，所以从cc70过到cc9c必经**异步上下文**。反向扫写者，`sub_10CE`（向量表0x18c）会按 `93C6()`（=3F07F的bit4）二选一调用 **`EF2`**（估计是触摸处理主路径）或 **`1058`**；两者在特定状态机前置满足时都能把gp13BC清0并写gp13C4=0xD。`1058` 的条件尤其明确：先要求gp157C!=0，然后 gp159E==0、gp13BC==1、gp1410==1；之后调用8D04、EFC6、把13BC/1410写0、写C4=D。`EF2`也有多个LBI条件才进入清门段。若这些前置条件/中断未满足，CC18就会停在cc70。gp-157C 只由 `CADE@caf2` 或 `D1E8` 置1，由1058清0；CADE又只在CA4C等路径运行；这给出可静态串起的依赖链。
- 中断掩码 helper（逐行）：`E330(r0)` 改int_mask2 bit23，`E344`改int_mask2 bit15，`E380`改int_mask2 bit1，`E358`改int_mask3 bit9并清3F7EF bit0；`E392`改PSW bit0。若硬件IRQ表项确实从0x150起、按IRQ号线性排列，则 mask2 bit1/15/23 恰对应表项 `0x154=sub_8FC` / `0x18c=sub_10CE` / `0x1ac=sub_D50`，这**高度吻合**三个处理程序的职责（8FC为短时重试/计数、10CE为REK支持、D50为周期服务并置gp12EC供C8C4等待）。E330(1)在CC18开头开启的更像D50周期服务；它本身不直接清13BC；清13BC的10CE/EF2/1058是否已被E344使能/能否满足前提仍是待证关键。中断号映射为根据表和位号推断，未拿到完整NDS32 SoC手册前不当作定论。
- `sub_D50` 全文58条：每触发先 `gp12EC=1`、gp12E4++、38D46++，调2D02/38E4等再返回；直接服务C8C4等循环的应答。`sub_10CE`全文198条：入口先2420/2296及gp1514重入guard，再读3F403；若忙则延迟/队列等处理，闲则改走93C6→EF2或1058；中间还调用24C2、96CA、267A、433A、23A8等。它把“触摸校准的步进”与3F403握手/异步服务紧密挂钩。
- **又补读校准回调 `sub_1118A`（80条，唯一直接调用者 `sub_120B0@12152`；后者是状态分发续段，不属于9A36直接闭包）**：它先按r0/r1配置38D40/41；若r0==1还会在gp11DA==1时调用`CCDA`；统一在111de执行 **`E344(1)`启用中断**，然后 `111e4..111ea` **等[gp13BC]==1**，把[gp1410]写0，调用`95EE(R=1)`，接着 `111f6..11200` **等13BC==0再==1**，`sub2296()!=0`时 `11206..11208` **等gp13C4==0xA**，再做89D0/110DC等，最后恢复flags。这与CC18使用同一套 13BC/13C4/38D40 异步握手协议，且明确由E344(1)开10CE对应的mask2 bit15；加强“向量索引对应位号”的判断，也说明这套协议分布在多个校准阶段，不能把单独读到0xD当成具体故障原因。
- 与外部先例合看：这使H1仍合理但需改写——不是“位不在导致一开始走错路”，而是“初始化到 REK 校准时，异步服务链未完成，最后状态位落0且固件不再前进”。异步服务10CE/EF2/1058可能与TDDI显示同步中断/扫描状态相关；若是显示侧未运行则校准握手无法推进。此因果还需往10CE的触发源和EF/1058前置条件追，未有合规修复。
