# s2idle B：一锤定音判别方案（2026-12-27）

## 背景
- #158 全量20Hz + DSI-first 后，条纹（success5 有A、success14 纯B）与 normal 对比：
  31 blocks/SSPP/DSI/PHY/ICC/clocks 全部无条纹特异差异（PLL 校准差=正常波动）。
- 20Hz≈50ms，可能漏掉 <50ms 的 enable 瞬态。
- **事故**：fastsamp4 的 fork 探测反复读断电 DPU MMIO（SIGBUS）导致第17次 s2idle 后自动重启 → 调试引入，禁止再用。
  已禁止：/dev/mem 读 DPU/SSPP；fork probe。已证明安全：debugfs 读 blocks（ctld0 ~7008/s）；DSI/PHY /dev/mem mmap 跑了16轮无事故。

## 一次判别要做到什么
**不猜根因，只看“条纹发生的那次”有没有以下两类之一**：
1. **3kHz 级 transition 顺序/时序差**（20Hz看不到的 <50ms 窗口）；
2. after-stripe 的 **画面内容 vs 输出链路** 分流（screenshot/拍照：compositor 画面正常→DSI/panel；同条纹→framebuffer/内容）。

## 安全测试步骤（不改内核、不 fork、不读断电 MMIO）
1. 设备已重启后 success=0, /tmp 已清空。重新部署：
   - `dpusamp4.py`：已安全16轮的20Hz全量 sampler（31 blocks + SSPP + DSI/PHY + ICC）；
   - `fastsamp5.py`：**安全 fast** — DSI/PHY 用已安全 mmap；DPU CTL/SSPP 只用 debugfs（实测 3014 次/s，读 1 秒无 SIGBUS）。
   - 都用 `systemd-run --unit=...` 起（避免 SSH 会话 cgroup 清理）。
2. 只发**一次** `systemd-run --on-active=4 ... systemctl suspend`；请用户按电源键。每次成功唤醒后观察；若不条纹→同一安全配置再试（概率约10%）。**不做自动循环**。
3. 一旦条纹：立刻停；取：
   - fastsamp5 `successN.txt` 的 3kHz transition 序列（DSI ctrl/status、CTL TOP/INTF_ACTIVE/LAYER_ACTIVE/PIPE、SSPP9 size）；
   - dpusamp4 20Hz 全量。
4. 判别表：
   | 观察 | 结论 |
   |---|---|
   | 3kHz 中 stripe 的顺序/时序（如 DSI video enable vs CTL active/SSPP 的先后、DSI 状态）偏离 normal | 根因在 enable 瞬态，按差异定位 |
   | 3kHz 序列与 normal 也一致 | 排除“数字寄存器/开关时序”→ 剩内容/面板/模拟；下一步 only：条纹时截图/拍照判别 |
5. 终止条件：若出现任何“自动重启”或异常，立即停用 sampler，回到 core-config 研究。

## 安全红线（重申）
- 不在功率域开前用 /dev/mem 读 DPU/SSPP；不 fork 探测；不 remap 试探；
- 出现条纹不重启；不自动循环；
- 任何新 sampler 先跑 1s 压测验证不崩、再挂到 success 触发。
