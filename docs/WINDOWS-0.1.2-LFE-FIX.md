# Windows 0.1.2：DTS 低频修复

## 原因与修复

FFmpeg 7.1.2 的 DTS/DCA 编码器 `shift_history()` 把只适用于主声道的重排表用于 LFE。5.1 的末项是 -1，导致 LFE 滤波历史错误地读取右环绕数据，首项还会越界读取。结果是 LFE 衰减、调制失真和右环绕低频串入 LFE。

回移 FFmpeg 上游修复：主声道继续用重排表，LFE 改用专用 `lfe_index`。没有给 LFE 加增益，也没有改变主声道、AC-3、声道映射或 0.1.1 的防卡顿缓冲策略。

上游来源：[Michael Niedermayer 的修复](https://www.mail-archive.com/ffmpeg-devel@ffmpeg.org/msg190613.html)，[对应 5.1 测试说明](https://www.mail-archive.com/ffmpeg-devel@ffmpeg.org/msg190953.html)。补丁位于 `third_party/patches/ffmpeg-7.1.2-dca-lfe-history.patch`，构建脚本自动应用并验证；随安装包保留补丁和 LGPL 许可。FFmpeg 基础版本仍为 7.1.2，补丁单独记入 dependency-versions.json。

## 测量

48 kHz、六声道、仅目标声道输入 0.05 峰值正弦；真实编码 / IEC 封装 / 解码，跳过前 0.5 秒滤波过渡，以稳态基频幅度相对输入计算增益。

| LFE 频率 | 旧版 DTS，浮点解码 | 修复后 DTS，浮点解码 | 修复后 DTS，定点解码 |
|---|---:|---:|---:|
| 20 Hz | -7.47 dB | -0.30 dB | -0.14 dB |
| 40 Hz | -8.34 dB | -1.23 dB | -0.59 dB |
| 80 Hz | -11.93 dB | -5.01 dB | -2.47 dB |
| 100 Hz | -14.65 dB | -7.89 dB | -3.95 dB |
| 120 Hz | -18.03 dB | -11.45 dB | -5.80 dB |

在 40 Hz 仅右环绕输入、LFE 静音时，旧版错误串音相对输入约 -6.18 dB；修复后解码 LFE 为零。其他四个主声道也覆盖了相同隔离测试。

AC-3 的主声道和 LFE、DTS 的主声道在 20–120 Hz 均保持约 0 dB；本次修复没有改动这些路径。

注意：修复后的 DTS LFE 仍存在编码器及解码滤波器本身的正常频响滚降，浮点 / 定点解码路径也有差异，不能声称与 AC-3 完全相同。这里恢复的是错误丢失的低频，并消除串音，而非任意提升低音。

## 验证范围

新增低频回归测试针对 20–120 Hz 电平、DTS 浮点和定点解码、五个主声道到 LFE 的隔离。保留 0.1.1 的 60 组缓冲模拟及 AC-3 / DTS 各 120 秒持续编解码测试。

未连接用户实际的功放或 HDMI/S/PDIF 设备，硬件听感仍需更新后复测。
