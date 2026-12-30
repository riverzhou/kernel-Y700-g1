# Y700 (TB-9707F) 音频设计目标与验收基线

> 2026-12-27 定案（用户）。此前 88.2/96 kHz 需求已取消；录音只需要 48 kHz。
> 2026-12-30 r12 更新：44.1/48 kHz 都保留；最终用 PipeWire
> `default.clock.min-quantum = 2048`（实际 sink quantum=1024）加 QQM 的 PulseAudio
> 缓冲规则，修复两种采样率下的低延迟 xrun/爆音/卡顿，详见 §8。

## 1. 设计目标（验收标准）

| 项目 | 目标 |
|---|---|
| 播放（playback：扬声器/耳机） | **44.1 kHz 与 48 kHz 都原生支持，无缝切换、无爆音**。44.1 来源走 44100、48 来源走 48000，不做重采样。 |
| 录音（capture：内置/耳麦麦克风等输入） | **只要求 48 kHz 原生**。44.1 采集不在设计目标内。 |
| 位深 | **24-bit 有效位**；可选 32-bit 容器（`S32_LE`，24 valid bits，LOW 8 位为 0）。不要求真 32-bit 分辨率。 |
| 不采用 | 88.2 / 96 / 192 kHz 等高采样率；DSP/软件层的重采样回退不得成为正常路径。 |
| 稳定性 | 播放/录音/切换期间无 ASoC/ADSP/AFE 错误；PipeWire/WirePlumber 配置与内核约束一致；重启后保持。 |

## 2. 实现落点（哪个文件/哪层负责）

| 层 | 实现 | 位置 |
|---|---|---|
| 内核 playback rate | `sm8250_snd_startup()` 对 PLAYBACK runtime `snd_pcm_hw_constraint_minmax(... RATE, 44100, 48000)`（patch 0086, WSL `ff45e06e3`） | `sound/soc/qcom/sm8250.c` |
| 位深/容器 | `q6asm-dai.c`：`S32_LE` → `bits_per_sample=24`，`container_bits=params_physical_width()`=32；`q6afe-dai.c` capture `bit_width=24` | `sound/soc/qcom/qdsp6/q6asm-dai.c`, `q6afe-dai.c` |
| ALSA format | playback + capture 都暴露/使用 `S32_LE`（24 valid bits） | q6asm-dai.hw / q6afe-dai |
| PipeWire graph | `default.clock.allowed-rates = [ 44100 48000 ]`，`default.clock.rate = 48000`，`default.clock.min-quantum = 2048` | `/etc/pipewire/pipewire.conf.d/99-y700-rates.conf` |
| WirePlumber | sink + source `audio.format="S32LE"`, 2ch FL/FR；**source `audio.rate=48000`**（录音固定 48k）。allowed-rates 同 [44100 48000] | `/etc/wireplumber/wireplumber.conf.d/51-y700-format.conf` |
| PipeWire Pulse | QQM 专用 `pulse.min.req=2048/44100`、`pulse.min.quantum=1024/44100`（只匹配 `application.name="QQM"`） | `/etc/pipewire/pipewire-pulse.conf.d/99-y700-qqm-buffer.conf` |
| 仓库源 | 以上配置来自 `rootfs/99-y700-rates.conf`、`rootfs/51-y700-format.conf`、`rootfs/99-y700-qqm-buffer.conf` | `rootfs/` |

> source 的 `audio.rate=48000` 不可删除：实测删掉后 capture 节点 `set_hw_params: EINVAL`（PipeWire 报无效参数），`pw-record` 0 字节；hw:0,1 直接测试 44100 采集也在 ALSA 层失败，48k 正常。因此录音固定 48k 是由该属性保证，正合设计目标。

## 3. 验收结果（2026-12-27，干净基线 #151）

- 版本：`UTS #151 SMP PREEMPT Sun Dec 27 05:25:57 CST 2026`；WSL commit `504871665`，tree = `edda7648b`（#140）。
- `pw-metadata -n settings`：`clock.rate=48000`；`clock.allowed-rates=[ 44100, 48000 ]`。
- **playback 44100 → `/proc/asound/card0/pcm0p/sub0/hw_params`: `format: S32_LE`, `rate: 44100 (44100/1)` ✓**
- **playback 48000 → `format: S32_LE`, `rate: 48000 (48000/1)` ✓**
- **capture 48000 → `/proc/asound/card0/pcm1c/sub0/hw_params`: `format: S32_LE`, `rate: 48000 (48000/1)`，录到 1.47 MB ✓**
- capture 44100：不在目标内；实测 ALSA 层直接失败（不属于回归）。
- dmesg：`ASoC error=0`, `DSP returned=0`, `AFE enable=0`, `WARNING=0`（仅一条 boot 时既有的 MultiMedia1 no backend DAIs 提示）。
- 诊断日志确认已从干净基线移除：`DSI_DBG=0`, `PHY_DBG=0`, `DBG.WDT=0`。

## 4. 明确不在目标内 / 限制

- **真 32-bit 分辨率做不到**：ADSP ASM 对 `bits_per_sample=32` 返回 `DSP returned error[9]`；`q6afe` TX codec DMA 也拒绝 `bit_width=32`（AFE enable -22）。所以 `S32_LE` 只是 32-bit 容器 + 24 valid bits。是否 codec 本身能更好未证明，也非本设计目标。
- **44.1 capture 不支持**（设计上不需要）：`arecord -D hw:0,1 -f S32_LE -r44100` 挂住/无数据；`-r48000` 正常。使用 PipeWire 时 source 固定 `audio.rate=48000`，44.1 来源的录音内容会重采样到 48k。
- **不是 bit-perfect承诺**：PipeWire 图内部固定 float32；软件音量、EQ、混音会改样本。44.1/48 playback 在 graph 允许的 rate family 内切到对应原生频率（无正常路径重采样）；要严格 bit-perfect 需 bypass 软件处理。
- 88.2/96 不再出现在 allowed-rates；即使来源是 96k，也会被约束/重采样到 48k。

## 5. 复验命令（`<user>` 等占位符；设备上以登录用户运行）

```sh
pw-metadata -n settings 0 clock.rate
pw-metadata -n settings 0 clock.allowed-rates
pw-play tone44100.wav & sleep 1; grep -E 'format:|rate:' /proc/asound/card0/pcm0p/sub0/hw_params; wait
pw-play tone48000.wav & sleep 1; grep -E 'format:|rate:' /proc/asound/card0/pcm0p/sub0/hw_params; wait
pw-record --format s32 --rate 48000 --channels 2 /tmp/r.raw & sleep 2
grep -E 'format:|rate:' /proc/asound/card0/pcm1c/sub0/hw_params; wait; ls -l /tmp/r.raw
```

## 6. 基线版本

- **#151 `cleanaudio1`**：树恢复为 #140 `edda7648b`（含音频 0086），去掉 #141–#150 的全部诊断代码与 TDDI 候选。
- 镜像：`artifacts/boot/boot-y700-7.3.10-cleanaudio1.img`。
- 设备已刷入并验收（2026-12-27 05:27 boot OK）。

## 7. 用户听感验收与结案（2026-12-27 05:45）

- 2026-12-27 05:36:35–05:41:33 在 #151 基线上做 24 段交替回归（44.1→48 … ×3，来源均为公开 16-bit WAV，44.1 用 10ms 淡入淡出裁剪）：
  实测 hw_params 在 44100 (S32_LE) 与 48000 (S32_LE) 间正确切换；本 boot PipeWire error/xrun=0；24 play / 24 end。
- 麦克风：48k S32_LE 录 7s，2.63MB，peak≈0.84e9 / RMS≈109M / 99.5% 非零 → 有强信号，录音路径正常。
- **用户听感结论：全部正常（音质正常、44.1/48 切换无爆音）。→ 音频 PASS，结案。**
- 基线 tag：`y700-7.3.10-audio-baseline`（workspace HEAD 含本文件；kernel #151 `cleanaudio1`，WSL 504871665，tree #140 edda7648b）。
- 基线镜像：`artifacts/boot/boot-y700-7.3.10-cleanaudio1.img`（32,804,864 B，SHA-256 `7898baa175ef1129d8c9e7e68fd4674488761f7d43df09617e1b8059cb695696`）。

## 8. 2026-12-30 r12：44.1/48 kHz 低延迟 xrun 修复

- **现场（44.1 kHz）**：QQM AppImage（Flutter/miniaudio）播放 44.1 kHz 音乐，
  PipeWire stream node `node.latency=276/44100`、sink quantum=256、hw
  `S32_LE/44100`。`pw-top` ERR 在 08:18:31→08:20:17 从 sink 445→517、
  QQM 260→500；可闻爆音/卡顿。
- **48 kHz 对照**：`pw-metadata -n settings 0 clock.force-rate 48000` 后 hw=48000；
  08:20:19→08:20:39 的 20 秒 sink/QQM ERR 保持 520/505（无新增）；reset
  force-rate=0 回 44.1 后 08:20:42→08:20:56 sink/QQM 526/520→542/574，xrun 复现。
- **第一轮不够**：44.1 下 `clock.force-quantum 1024` 或 `clock.min-quantum 1024`
  后 sink quantum=512，当时 ERR 暂稳；但重启后用户仍听到轻微卡顿，采样确认
  sink=512 时 QQM ERR 仍 8→20→36→42→…→90 持续增长。因此 512 帧不够。
- **最终修复**：
  - `rootfs/99-y700-rates.conf`：`default.clock.min-quantum = 2048`；重启后
    `pw-metadata -n settings` 的 `clock.quantum/min-quantum/max-quantum=2048`，
    实际 sink quantum=1024（44.1/48 kHz 都是 1024）。
  - `rootfs/99-y700-qqm-buffer.conf`（安装到
    `/etc/pipewire/pipewire-pulse.conf.d/99-y700-qqm-buffer.conf`）：只匹配
    `application.name="QQM"`，`pulse.min.req=2048/44100`、
    `pulse.min.quantum=1024/44100`。实测 QQM `node.latency` 在 44.1 kHz 为
    `2048/44100`、在 48 kHz 为 `2230/48000`；`pulse.attr.minreq` 从 2200 字节
    升到 8192（44.1 mono f32）/8920（48k mono f32）。
  - 干净低延迟对照：`pw-play --latency 276` 44.1 与 48 kHz 都落在 sink
    quantum=1024，15 秒 ERR=0，`/proc/asound/.../hw_params` 分别 44100/48000。
  - QQM 60 秒自动播放测试（`QM_AUTO` 带 44.1/48 kHz 音轨的视频）：44.1 与 48 kHz
    的 sink/QQM ERR 在 8/26/44/54 秒采样始终为 0；硬件率分别为 44100/48000。
- **结论**：44.1 kHz 与 48 kHz 都保留，24-bit S32LE 不变。根因是 QQM 的
  miniaudio/PulseAudio 小缓冲（minreq≈275 帧）叠加图 quantum 过低；最终同时需要
  PipeWire `min-quantum=2048`（实际 sink=1024）与 QQM 的 PulseAudio 缓冲规则，
  不能只靠 512 帧或关闭 44.1 kHz。
