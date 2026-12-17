# 0.1.6 正式版 — C2 与实时管线延迟

DTS 回退到已试听的 C2 512 抽头 FIR，保留 LFE history、64 位累加和溢出保护。移除默认编码路径中的 P1024 一帧前瞻、额外主声道对齐和动态保护混合。AC3、声道映射、IEC 61937、WASAPI 独占及防卡顿缓冲策略不变；RATE 修复不混入本版。

顶部直通状态新增“延迟 ≈ xx.x ms”。每个输入样本携带 WASAPI 捕获 QPC 时间戳，经过 PCM 队列、编码、码流队列后，与输出 IAudioClock 关联时钟及该码流包的实际提交帧位置计算延迟。此指标是采集首样本到对应 IEC 包开始输出的管线估计，包含采集、排队、处理和输出缓冲，不代表游戏事件到扬声器发声的总延迟，也不包含功放解码。未用编码函数耗时冒充总延迟。

无有效捕获时间戳、捕获不连续、输出时钟无效、欠载、断开、停止或数据超过一秒未更新时，显示不可用或清除数值。读取时钟失败不影响音频播放。时间戳只作为旁路元数据，不修改 PCM 或 IEC 负载，也不调整音频队列。

计算依据：[Microsoft IAudioClock::GetPosition](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclock-getposition)、[IAudioCaptureClient::GetBuffer](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudiocaptureclient-getbuffer)。双方 QPC 均使用 100 ns 单位；设备位置必须除以 GetFrequency 返回的设备频率，不能假设单位始终为帧。

正式版延用 AC3-DTS Bridge 的配置、自启项、IPC 与安装身份，保留用户已有设置；实验版配置不自动覆盖正式版。历史 0.1.4 和 C1/C2/P1024 测试包保留供回退。正式安装包只生成，不自动安装或启动 GUI。
