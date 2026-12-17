# P1024-Gaming 原生集成

版本 0.1.5-p1024-gaming-test，2026-10-26。

FFmpeg 7.1.2 依次应用 history、C2、P1024-Gaming 三份补丁。默认 DCA 仍使用 C2；Bridge 通过 bridge_p1024_gaming=1 显式启用实验路径，不允许旧 DLL 静默退回。

live_encoder.cpp 保存一帧规范 PCM，将下一帧原始 LFE 的 512 个 S32 样本通过 AVFrame.opaque_ref 传给私有 ABI。编码器内使用 int64 分析累加，匹配 192 样本主声道延迟，再用选定的 Q16 保护控制混合 C2/P1024。量化、RATE、IEC 与 WASAPI 策略不变。正常实时调用仅第一帧无包，后续每帧一包；静音启动处理同一前瞻契约。

flush 丢弃 pending 并重新打开编码器；离线 drain 输出最后输入帧及三帧零输入滤波尾部，直至 size=0。新流必须 reset。AC3 不缓冲，不改变其编码输入、滤波或输出。

tests/windows/p1024_gaming_test.cpp 检查首包、EOS、排空、重置与新编码器的静音位一致性；live_audio_test.cpp 检查声道、IEC、持续编码、频响、混叠和相位。p1024_benchmark.cpp 为无并行构建时的独立耗时检查。绝对时间戳值没有作为外部接口交付，编码输入 PTS 从零按帧量子递增。

完整测试包的配置、单实例名称、自启项及 IPC 名称与正式版隔离；engine/windows/test_runtime_identity.h 校验实际加载路径与 SHA256，WinUI 启动日志也记录打包 DLL 指纹。

128 秒持续六声道编码平均 0.781 ms、p99 1.030 ms、最大 4.261 ms，单帧预算 10.667 ms。并行编译时一组音频测量曾出现 p99 11.325 ms，随后通过单独性能复测。结果不能代替 Windows 调度与硬件延迟保证。

74 组 LFE 分析/控制/量化与精确整数模型相符，独立 libdca 解码正常；33 个正弦及 5 个节目片段与既有同源 P1024 码流逐字节一致。libdca 20–120 Hz 的 −36/−18/−6 dBFS 结果为 −0.219 至 +0.199 dB。−1 dBFS/120 Hz 沿用 C2 已有削顶限制；高峰值会主动减少补偿。

交付到 output/AC3-DTS-Bridge-P1024-Gaming-Test，ZIP 与独立 Setup 使用测试版名称，不替换正式版。未做 GUI 自动化或硬件试听。
