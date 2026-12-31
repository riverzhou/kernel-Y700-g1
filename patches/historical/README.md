# 历史与未应用补丁归档

本目录保存**不属于当前 r13 正式补丁系列**的补丁，仅供追溯。它们不会在构建正式镜像时应用。

| Patch | 归档原因 |
|---|---|
| `0019-power-supply-qcom_smbx-add-SMB5-support.patch` | SMB5 充电写路径；硬件安全原因未启用 |
| `0027-q6afe-vote-response-type-mismatch.patch` | 上游 7.3.10 已含等价修复，不重复应用 |
| `0070-misc-fastrpc-Allocate-message-buffer-from-remote-heap-for-sensors-PD.patch` | fastrpc sensors-PD remote-heap 实验，曾导致 boot loop，已撤回 |
| `0071-arm64-dts-qcom-sm8250-lenovo-tb9707f-give-sdsp-fastrpc-a-remote-heap.patch` | 同上，随 sensors-PD 实验撤回 |
| `0072-arm64-dts-qcom-sm8250-assign-the-sdsp-remote-heap-to-the-SSC-VMIDs.patch` | 历史失败实验，未部署 |
| `0073-arm64-dts-qcom-sm8250-lenovo-tb9707f-limit-sdsp_region-to-the-SDSP-DMA-pool.patch` | 历史失败实验，未部署 |
| `0074-Revert-qcom-vmids-for-sdsp-fastrpc-SCM-assign-EINVAL.patch` | 历史失败实验，未部署 |
| `0075-misc-fastrpc-fix-context-leak-and-hang-on-signal-interrupted-invoke.patch` | Linux 7.3.11 上游已包含，不重复应用 |
| `0091-input-touchscreen-nt36523-msm-kernel-display-recovery.patch` | r9 的 DRM display-only recovery；r10 起已被 0093 双 DSI 命令广播修复取代并移除 |

更早的完整审计与历史记录见 [`../HISTORY.md`](../HISTORY.md)。`0069`、`0076`、`0077`、`0078`、`0085` 已在更早的清理中删除，只保留在 Git 历史中。
