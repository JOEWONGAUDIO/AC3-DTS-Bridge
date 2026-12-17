# AC3-DTS Bridge DTS 编码实现审计

- 审计日期：2026-10-25
- 审计对象：当前工作区源码、FFmpeg 构建源码、补丁及 0.1.4 发布目录运行库
- 项目目录：`D:\AC3-DTS-Bridge-Windows\source\AC3-DTS Bridge`
- 审计方式：只读源码检查、发布清单检查、DLL 版本接口读取和 SHA256 比对
- 操作范围：本次未修改程序代码，未编译、打包或执行新的音频测试；本文为审计记录。

## 1. 审计结论

当前 DTS 功能使用 FFmpeg 原生 **`dca` 编码器**，完整名称为 **DCA (DTS Coherent Acoustics)**，输出 DTS Core 5.1。其基础版本为 **FFmpeg 7.1.2 / libavcodec 61.19.101**，并包含两份 LFE 补丁，其中一份是本项目自定义的 LFE 分析滤波修改。

当前实现将输入 PCM 重新编码成 DTS Core，并非直接转发已有 DTS 码流。应用通过 `avcodec_send_frame()` 和 `avcodec_receive_packet()` 使用编码器，FFmpeg 内部最终执行 `libavcodec/dcaenc.c` 的 `encode_frame()`。

LFE 从内部第 4 个声道（索引 3）进入，经过用户映射、推子和 Solo、限幅、S32 转换，再进入 DTS 专用 FIR 滤波、降采样和量化路径。该路径没有额外固定的 LFE +10 dB 补偿，也没有将主声道低频自动混入 LFE。

## 2. 编码器与版本核验

| 项目 | 核验结果 |
| --- | --- |
| 应用发布清单版本 | 0.1.4 |
| 编码器名称 | `dca` |
| 编码器完整名称 | DCA (DTS Coherent Acoustics) |
| 编解码器 ID | `AV_CODEC_ID_DTS`，运行库返回值为 86020 |
| FFmpeg 版本 | 7.1.2 |
| libavcodec 版本 | 61.19.101 |
| 编码动态库 | `avcodec-61.dll` |
| 编码格式 | DTS Core 5.1，有损编码 |
| PCM 采样率 | 48,000 Hz |
| PCM 声道数 | 6 |
| 编码器实际输入格式 | `AV_SAMPLE_FMT_S32`，交错有符号 32 位整数 |
| 配置码率 | 1,411,200 bit/s |
| 每帧输入 | 每声道 512 个采样，约 10.67 ms |
| IEC 61937 突发长度 | 2,048 字节 |

应用通过 `avcodec_find_encoder(AV_CODEC_ID_DTS)` 选取编码器，并未指定外部编码程序。对发布目录 DLL 的只读调用证实：按该 ID 查找得到的编码器与按名称 `dca` 查找得到的编码器相同。

编码器在 FFmpeg 中带有 `AV_CODEC_CAP_EXPERIMENTAL` 标记；应用检测到该标记后，将 `strict_std_compliance` 设置为 `FF_COMPLIANCE_EXPERIMENTAL` 才打开编码器。

### 2.1 二进制一致性

以下两个文件的 SHA256 相同：

- 发布目录：`dist\windows\AC3-DTS Bridge\avcodec-61.dll`
- 构建 SDK：`D:\AC3BuildTools\ffmpeg\sdk\bin\avcodec-61.dll`

```text
46015A9512B8150D0F9013BBC8BD6E38487749B84795234D0C7198561C89EC26
```

发布清单 `dist\windows\AC3-DTS Bridge\dependency-versions.json` 记录 FFmpeg 7.1.2 及两份补丁。运行库返回的版本字符串仍为 7.1.2，版本字符串本身不能区分补丁状态。

构建脚本启用原生 `ac3,dca` 编码器及 `spdif` muxer，采用共享库方式构建，没有配置外部 DTS 编码库。

## 3. 编码函数调用链

### 3.1 初始化

```text
FfmpegEncoder::open()
  → avcodec_find_encoder(AV_CODEC_ID_DTS)
  → avcodec_alloc_context3()
  → 设置 48000 Hz、6 声道、1411200 bit/s
  → 查询并选择支持的采样格式（DCA 为 S32）
  → 设置 AV_CHANNEL_LAYOUT_5POINT1
  → 设置 experimental 合规级别
  → avcodec_open2()
  → 按 ctx_->frame_size 分配 AVFrame
```

### 3.2 每帧编码

```text
FfmpegEncoder::encode()
  → av_frame_make_writable()
  → 非有限样本归零、限幅至 [-1, 1]
  → 浮点样本 × 2147483647.0，转换为交错 S32
  → 设置 PTS
  → avcodec_send_frame()
  → avcodec_receive_packet()
  → 将编码包复制到应用输出缓冲区
```

FFmpeg 内部通过编码回调调度。`ff_dca_encoder` 使用 `FF_CODEC_ENCODE_CB(encode_frame)` 注册实际编码函数，最终进入 `libavcodec/dcaenc.c::encode_frame()`。应用没有直接调用该静态函数。

`encode_frame()` 的关键处理顺序为：

```text
subband_transform()       全频声道子带变换
lfe_downsample()          LFE 专用滤波和降采样
calc_masking()            掩蔽计算
adpcm_analysis()          按配置执行预测分析
find_peaks()              包括 LFE 在内的峰值分析
assign_bits()             比特分配
calc_lfe_scales()         LFE 量化比例计算
shift_history()           更新后续帧使用的历史样本
put_frame_header()
put_primary_audio_header()
put_subframe()            写入 LFE 及全频声道数据
flush_put_bits()
```

## 4. LFE 声道完整处理路径

### 4.1 输入映射

内部 PCM 顺序固定为：

```text
索引： 0   1   2    3    4   5
声道： FL  FR  FC   LFE  SL  SR
```

Windows 采集路径通过 `config.mapping[c]` 选取实际输入声道。LFE 取 `config.mapping[3]` 指向的输入，默认映射为 `{0,1,2,3,4,5}`。因此，用户修改映射后，LFE 的实际来源也会改变。

### 4.2 推子、Solo 和限幅

`ChannelMixer` 对所有声道执行同一套处理：

1. 将非有限输入值归零。
2. 使用 `10^(dB/20)` 将推子值转换为线性增益，默认 0 dB。
3. 存在 Solo 选择时，将未选声道的目标增益设为零。
4. 控制变化使用 240 个采样帧、即 48 kHz 下 5 ms 的平滑过渡。
5. 记录处理后、限幅前的峰值；幅值达到或超过 1 时设置过载标记。
6. 将实际送编码器的样本硬限幅到 `[-1,1]`。

LFE 未设置独立固定增益补偿。增加推子增益可能触发编码前限幅，不能视为无损的低频增强。

### 4.3 S32 转换与 FFmpeg 声道识别

应用将上述浮点 PCM 转换为交错 S32，提交给 `AV_CHANNEL_LAYOUT_5POINT1` 编码上下文。

FFmpeg 对 6 声道配置设置：

- `channel_config = 9`
- `lfe_channel = true`
- `fullband_channels = 5`
- `lfe_index[9] = 3`

五个全频声道按内部重排表处理，LFE 则单独从输入索引 3 读取，不作为第六个全频声道处理。

### 4.4 FIR 滤波、降采样和历史缓存

`lfe_downsample()` 使用 512 个历史样本和 512 抽头 FIR。每生成一个 LFE 采样，更新 64 个输入样本；每帧生成 8 个 LFE 采样，对应 64 倍降采样，有效 LFE 编码采样率为 750 Hz。

当前滤波系数在 `encode_init()` 中构建：

```c
c->lfe_fir_64i[64 * j + k] =
    4 * ff_dca_lfe_fir_64_fixed[8 * k + j];
c->lfe_fir_64i[64 * (7-j) + (63-k)] =
    4 * ff_dca_lfe_fir_64_fixed[8 * k + j];
```

该部分已应用本项目滤波补丁。乘以 4 用于 Q23 到 Q25 的系数定点尺度换算，不应直接解释为给输入音频增加约 12 dB。

`shift_history()` 对 LFE 使用 `lfe_index[channel_config]` 更新历史样本。这是另一份补丁修改的位置，确保后续帧所用 LFE 历史来自正确声道。

### 4.5 量化与码流输出

`find_peaks()` 分析降采样后的 LFE 峰值，`calc_lfe_scales()` 计算 LFE 量化比例。`put_subframe()` 写入 8 个 8 位 LFE 量化值及 8 位比例因子；帧头将 LFE 标记设置为对应 64 倍降采样的值 2。

应用收到 DTS 编码包后，通过 FFmpeg `spdif` muxer 的 `av_write_frame()` 和 `avio_flush()` 生成 IEC 61937 数据，然后送往 WASAPI 独占输出。该封装阶段没有另行调整 LFE 电平。

## 5. 两份 LFE 补丁的性质

| 补丁 | 修改位置 | 作用与性质 |
| --- | --- | --- |
| `ffmpeg-7.1.2-dca-lfe-history.patch` | `shift_history()` | 补丁文件标注为上游修复的回移植。LFE 历史样本使用专用索引，避免错误使用全频声道重排表。 |
| `ffmpeg-7.1.2-dca-flat-lfe-analysis.patch` | `encode_init()` | 本项目自定义修改。以固定系数表重建 LFE 分析滤波器，改变其频率响应。 |

第二份补丁的说明称，其目的是修正原滤波原型用于分析时的通带衰减。应区分“补丁说明中的滤波器分析结果”和“实际接收设备的解码输出”：本次未重新测量滤波响应，也未测试 ESS 设备输出，不能据此认定实际设备上 AC-3 与 DTS 的低频已经一致。

## 6. 审计关注点与边界

1. **当前编码器并非原版 FFmpeg 7.1.2。** 两份补丁均影响 LFE，尤其自定义 FIR 修改会直接影响频率响应；追溯行为时必须同时记录补丁和 DLL 哈希。
2. **输出电平表位于编码前。** 它显示推子和 Solo 处理后、硬限幅前的 PCM 峰值，不是 DTS 解码输出，也不是 ESS 设备实际输出。电平表一致不能证明最终低频一致。
3. **实际 LFE 输入受声道映射和 Solo 状态影响。** 审查或复测应记录这些设置，不能只比较编码格式名称。
4. **没有额外固定的 LFE +10 dB 软件补偿。** 本结论只描述应用编码路径，不能据此推定外部解码器的 LFE 增益处理。
5. **本次为实现审计。** 核验对象为当前源码及发布目录运行库，没有核对另一台机器正在运行的已安装副本，也没有开展硬件听测或端到端电平测量。

## 7. 证据位置

以下源码行号对应本次审计快照，后续编辑可能导致行号变化。

| 证据 | 位置 |
| --- | --- |
| DTS 码率与突发长度 | `core/encoder/live_encoder.cpp:14` |
| 编码器选择、格式与初始化 | `core/encoder/live_encoder.cpp:21` |
| S32 转换和公开编码 API | `core/encoder/live_encoder.cpp:42` |
| IEC 61937 写入 | `core/encoder/live_encoder.cpp:92` |
| PCM 声道顺序 | `core/encoder/encoder_interface.h:6` |
| Windows 输入映射和混音调用 | `platform/windows/audio_backend.cpp:275` |
| 推子、Solo、平滑、峰值和限幅 | `core/audio/channel_mix.h:33` |
| 依赖版本与补丁清单 | `dist/windows/AC3-DTS Bridge/dependency-versions.json` |
| FFmpeg 构建配置 | `scripts/build-windows-ffmpeg.sh` |
| LFE 历史缓存补丁 | `third_party/patches/ffmpeg-7.1.2-dca-lfe-history.patch` |
| LFE 自定义滤波补丁 | `third_party/patches/ffmpeg-7.1.2-dca-flat-lfe-analysis.patch` |

FFmpeg 源码根目录：`D:\AC3BuildTools\ffmpeg\ffmpeg-7.1.2`。

| FFmpeg 证据 | 位置 |
| --- | --- |
| LFE 系数构建 | `libavcodec/dcaenc.c:309` |
| LFE FIR 与降采样 | `libavcodec/dcaenc.c:414` |
| 历史缓存更新 | `libavcodec/dcaenc.c:966` |
| LFE 比例计算 | `libavcodec/dcaenc.c:1015` |
| LFE 数据写入 | `libavcodec/dcaenc.c:1239` |
| 实际编码函数 | `libavcodec/dcaenc.c:1257` |
| 编码器注册与 S32 声明 | `libavcodec/dcaenc.c:1314` |
| LFE 索引表 | `libavcodec/dcaenc.h:107` |
| 编码回调调度 | `libavcodec/encode.c` 中的 `ff_encode_encode_cb()` |

