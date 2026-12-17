# macOS App 使用与构建

当前产物为 `dist/AC3-DTS Bridge.app`，Intel x86_64，macOS 15+，开发用 ad-hoc 签名，尚未公证。Qt、FFmpeg 和 spdlog 动态库随 App 打包，无须在目标机器安装这些 SDK。

## 使用

先将 `dist/AC3-DTS Bridge.app` 拷贝到“应用程序”再日常使用及配置登录启动。当前版本未公证，首次打开可能需要在系统安全设置中允许。

1. 安装 BlackHole 的多声道版本（至少 6 声道，建议 16ch），在 Audio MIDI Setup 中使用 48 kHz，并将需要编码的系统/应用音频送到这个设备。BlackHole 2ch 可用于电平监控，不能产生真正的 5.1 输入。
2. 接上 HDMI 或 S/PDIF 音频设备，在 App 中刷新并选择输入、输出；需要输出驱动实际公开可用的压缩格式。只有 PCM 的设备会被拒绝，不会把压缩数据当 PCM 播放。
3. 首次监控或开始传输时允许麦克风/音频输入权限。可先使用监控检查六声道电平和设置中的声道映射。
4. 选择 AC-3 或 DTS（实验性）并打开开始直通开关。这里的实时功能是将 PCM 编码后通过 IEC 61937 输出，并非原有码流的无损转发。
5. 停止后引擎尝试还原独占期间更改的设备状态。设备断开、格式变化和数据停顿会停止当前会话，按设置进行有限重连。

设置包含登录时启动、启动后自动传输（默认关闭）、断线重连、六声道映射、日志和诊断。登录启动通过 macOS SMAppService 注册；系统可能需要用户在登录项设置中批准。关闭窗口隐藏到菜单栏；菜单栏“退出”才关闭 App 和引擎。

AC-3 48 kHz 的一帧为 32 ms，DTS 当前一帧约 10.67 ms，采集、队列、设备及功放仍会增加延迟。因此本产品不能承诺端到端 10 ms 内，也没有将估算值当作实测延迟。

## 构建

安装 Xcode / CMake，准备 Qt 6.10.3 macOS SDK、spdlog 1.15.3 源码和 FFmpeg 7.1.2 shared SDK。FFmpeg 最小构建参考 `scripts/build-live-ffmpeg.sh`，精确依赖记录见 `resources/macos-app-dependencies.json`。项目当前使用 `build/deps/spdlog` 源码目录。

```sh
BRIDGE_QT_ROOT=/path/to/Qt/6.10.3/macos \
BRIDGE_FFMPEG_ROOT=/path/to/ffmpeg/sdk \
CMAKE_BIN=/path/to/cmake scripts/package-macos.sh
python3 tools/tests/engine_ipc_test.py 'dist/AC3-DTS Bridge.app/Contents/MacOS/AC3DTSBridgeEngine'
```

脚本完成 Release configure/build、CTest、Qt/FFmpeg 依赖部署、许可证打包和 ad-hoc 签名。正式分发还需要 Developer ID 签名、公证、目标架构构建及真实硬件兼容性测试。

实际验证范围、命令与限制见根目录 `MACOS-APP-REPORT.md`。
