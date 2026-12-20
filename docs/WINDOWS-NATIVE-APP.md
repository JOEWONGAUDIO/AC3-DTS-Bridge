# Windows 11 原生版

前端：原生 C++20 / Win32 API / Direct2D / DirectWrite / DWM / DirectComposition（源码 `app/windows/native`，CMake 目标 `AC3DTSBridge`）。界面保留原布局与交互：圆角无边框窗口、DWM 系统背景（Windows 11 Mica，失败时回退 Acrylic，再回退不透明绘制）、自动跟随系统深色/浅色主题、自绘标题栏与窗口按钮、现代按钮/开关/下拉菜单、六声道电平与金属推子、Solo 增益控制、设置对话框、系统托盘、全部悬停/按压/开关/遮罩平滑动画，以及 Per-Monitor V2 高 DPI 缩放。前端不再使用 WinUI 3 / C# / XAML / .NET，也不依赖 Qt。

引擎：现有 C++20 工程继续保留 Qt Core / Network 控制面、测试、spdlog、FFmpeg shared 部署与 WASAPI 后端；复用 `core/encoder/live_encoder.*` 和 SPSC 数据面。原生前端通过相同的用户 SID 隔离 v2 命名管道与同一引擎协议通信。

**当前状态（2026-12-16）：已在 Windows 11 x64 上完成原生前端编译、CTest 以及自动化 GUI 合同验证（模拟引擎管道、编码格式往返切换、增益/Solo/过载清除、启动最小化与单实例恢复）。深色/浅色主题切换、设置对话框布局已通过真实窗口截图检查。** WASAPI 设备采集/独占输出、功放锁定、登录启动重启和实际音频质量仍须在带音频硬件的 Windows 环境人工验证；不能将 UI 合同等同于音频验收通过。原 `PHASE-0.5-REPORT.md` 仍为历史记录。

## 功能

界面沿用“直通”名称；实际实时路径是将输入 PCM 重新编码为 AC-3/DTS 后输出，不是将已有压缩码流原样转发。

- AC-3 640 kbps、DTS Core 1.4112 Mbps（Beta）；48 kHz、逻辑 FL FR C LFE SL SR。
- 录制端点采集或渲染端点 WASAPI loopback；支持 Float32 / PCM16/24/32，48 kHz。真正 5.1 输入需至少六声道；双声道输入只可监控。
- Windows speaker mask 自动映射 5.1 side/back 和 7.1 的侧环绕，可在设置中手动分配六个不同输入通道。
- 固定 endpoint ID；不自动选择另一个音频端点。格式不符会报错，需要用户自行配置 48 kHz；当前无重采样。
- HDMI / S/PDIF 使用 WASAPI exclusive，先验证压缩格式，再初始化实际输出。不接受普通 PCM 回退；旧式压缩 WAVEFORMATEX 与 IEC61937 扩展格式均有探测路径。
- 请求设备最小独占周期，遇到 SDK 对齐要求则重新激活客户端；较小的设备缓冲也保持 IEC 字节流边界。三线程采集 / 编码 / 输出，预分配队列，MMCSS Pro Audio，输出时钟消费整条 IEC 字节流；欠载发送编码静音，PCM 漂移有界丢弃，错误后按原设备最多重试三次。
- 用户 SID 隔离命名管道，Qt UserAccessOption ACL，最多 64 KiB JSON 消息；界面电平来自引擎，无模拟活动。
- 当前用户 HKCU Run 登录启动，默认不开启；默认不自动开始音频。系统任务管理器或策略仍可能阻止启动，重启行为需验证。登录自启并自动直通时若音频设备尚未就绪，会保留低延迟档并在一秒后自动重试一次启动，避免被启动瞬态锁定在稳定档。
- 本软件不内置 VB-CABLE 驱动。主界面“虚拟输入 / 系统回环”旁的“安装虚拟声卡驱动 ›”可跳转到设置中的驱动区；设置页的“打开 VB-CABLE 官方下载页面”会在默认浏览器打开 `https://vb-audio.com/Cable/`，由用户自行下载安装官方驱动。页面同时提示安装重启后在输入中选择“CABLE Output (VB-Audio Virtual Cable)”，并把要采集的播放设备设为“CABLE Input (VB-Audio Virtual Cable)”。VB-CABLE 为 VB-Audio 专有免费软件，详见 `THIRD_PARTY_NOTICES.md`。
- 设置采用新 `windows-settings.json` schema 2；不覆盖旧 Phase 0 `config.json`。无效或未知版本文件保持只读。
- 关闭主窗口默认隐藏到系统托盘；托盘菜单“退出”才请求引擎停止并退出。GUI 意外崩溃时，引擎可保持运行；重新打开按真实状态恢复控制。

没有修改系统默认音频设备或 VB-CABLE 配置；安装包不包含任何驱动或 VB-CABLE 组件。注册登录启动只有用户在设置中保存时才执行。

## Windows 开发机要求

Windows 11 x64；Visual Studio 2022 的 Desktop development with C++ / MSVC v143 / Windows SDK（Direct2D / DirectWrite / DWM / DirectComposition / WIC / BCrypt 均为系统 SDK 组件）；CMake 3.24+；Qt MSVC x64 SDK（建议与当前 macOS SDK 同为 6.10.3）；vcpkg 的 spdlog 和 doctest；FFmpeg 7.1.2+ LGPL shared SDK，包含 headers、MSVC import libs 和 DLL。编码器需 ac3/dca，解码器 ac3/dca，muxer spdif；此工程仍沿用原 swresample DLL/import lib 依赖。原生前端不再需要 WinUI / Windows App SDK / .NET 运行时；.NET SDK 仅用于可选的 `GuiContract` 模拟管道自动化测试。

前端直接编译为原生 `AC3DTSBridge.exe`（C++20，`<UseWinUI>` 等不再参与构建）。系统最低 Windows 11 build 22000（Mica 在 22H2+ 可用；更旧系统会回退 Acrylic 或不透明背景）。当前只构建 x64。

## 构建与验证

在 Visual Studio 2022 x64 Developer PowerShell 中，使用自己的实际路径：

```powershell
./scripts/build-windows.ps1 `
 -QtRoot C:/Qt/6.10.3/msvc2022_64 `
 -FFmpegRoot C:/sdk/ffmpeg-lgpl-shared `
 -VcpkgRoot C:/src/vcpkg
./scripts/validate-windows.ps1
./scripts/build-installer.ps1 -ISCC 'C:/Program Files (x86)/Inno Setup 6/ISCC.exe'
```

版本号唯一来源于 `CMakeLists.txt` 的 `project(AC3DTSBridge VERSION ...)`：`scripts/version.ps1` 负责解析，`build-windows.ps1` 据此生成 `dist/windows/AC3-DTS Bridge <version>` 并向 GitHub Actions 输出 `app_directory`，`validate-windows.ps1` 默认使用同一目录，`build-installer.ps1` 用 `/DAppVersion=<version>` 把版本传给 `installer/windows.iss`。不要在各脚本、安装包定义或工作流中硬编码版本或构建目录。

构建脚本执行 CMake configure/build/CTest、原生前端构建与 `GuiContract` 模拟管道合同、Qt Core/Network 部署、FFmpeg/vcpkg DLL 部署、许可证复制；读取引擎实际 FFmpeg 版本/configuration/license 并拒绝非 LGPL；记录 Qt / MSVC / Windows SDK / vcpkg commit 和包版本、DLL hash 清单；另用 dumpbin 检查发布目录的 PE 导入依赖，避免漏带非系统 DLL。依赖库真正解析版本留在 `licenses/vcpkg-status.txt`。

输出应包含：`AC3DTSBridge.exe`（原生 Win32/Direct2D 前端）、`AC3DTSBridgeEngine.exe`、`Assets/Bridge.ico`、Qt6Core/Network 和 FFmpeg/spdlog 等 DLL。测试程序位于 `build/windows-native/Release`：`bridge_tests.exe`、`bridge_windows_format_tests.exe`、`bridge_windows_codec_tests.exe`。

验证脚本用隔离 pipe 检查状态、静默电平、协议/JSON/无设备错误和 shutdown；再启动实际原生 GUI（`--smoke-test`），抑制自动编码，通过 WIC 离屏渲染保存界面 PNG 与 GUI ↔ Engine 连接证据。自动化合同还会以模拟管道验证：登录最小化启动被单实例唤醒、AC-3↔DTS 往返切换、增益/Solo 混音、输出过载保持/清除，以及退出 shutdown 序列。先关闭已有 App。它不启动采集、不向功放播放、不启用登录项。

原生前端保留了原有测试入口：`--login`、`--smoke-test <image>`、`--test-pipe <name>`、`--test-settings <path>`、`--test-minimized`、`--test-switch`。新增 `app/windows/native` 源文件；`app/windows/AC3DTSBridge.WinUI` 仅作历史参考，不参与构建或打包。

音频实测需另行完成：六声道独立测试信号、AC-3/DTS 功放锁定、HDMI/S/PDIF 分别播放、长时间 drift/欠载、拔插恢复、退出释放独占、系统登录启动、100%/150%/200% DPI 和透明效果/高对比度。AC-3 单帧 32 ms，当前 DTS 单帧约 10.67 ms；端到端 10 ms 内无法承诺。

## 原工程保留

`app/gui`、`engine/main.cpp` 和 `ipc/protocol.h` 为 Phase 0 历史骨架。`BRIDGE_BUILD_LEGACY_QT_GUI=ON` 可额外构建 Qt 预览，使用旧 v1 状态协议，不能控制新的 v2 引擎。默认 Windows 构建由 CMake 同时生成新的原生前端 `AC3DTSBridge.exe` 与 `AC3DTSBridgeEngine.exe`；旧 `app/windows/AC3DTSBridge.WinUI` 仅保留历史参考。

## 官方参考

- https://learn.microsoft.com/windows/win32/direct2d/direct2d-portal
- https://learn.microsoft.com/windows/win32/directwrite/direct-write-portal
- https://learn.microsoft.com/windows/win32/api/dwmapi/ne-dwmapi-dwmwindowattribute
- https://learn.microsoft.com/windows/win32/directcomp/directcomposition-portal
- https://learn.microsoft.com/windows/win32/coreaudio/representing-formats-for-iec-61937-transmissions
- https://learn.microsoft.com/windows/win32/api/audioclient/nf-audioclient-iaudioclient-initialize

## 无本地 Windows 电脑时的构建入口

`.github/workflows/windows-native.yml` 提供 Windows runner 的原生 UI/SDK 编译与完整 development bundle job。完整 job 使用 Qt 6.10.3 qtbase、校验 SHA-256 的 FFmpeg 7.1.2 源码，经 MSVC 构建 LGPL shared SDK，再执行上述构建脚本、CTest、设置/pipe 合同、DLL 依赖检查及真实 Windows 引擎 IPC 检查，上传 App 目录与日志。IPC 验证与上传路径取自 `build-windows.ps1` 输出的 `app_directory`，不硬编码版本号。工作流明确跳过 GUI（runner 不代表可交互 Windows 11 桌面）和真实音频测试。

工作流由 push 到 `main` 或手动 `workflow_dispatch` 触发；正式源码包和安装包只在完整 Windows CI 全部通过后交付。通过记录仍须区分编译/IPC、GUI 和硬件验收。

手动准备 FFmpeg SDK 可在继承 VS x64 developer 环境的 MSYS2 中运行 `scripts/build-windows-ffmpeg.sh`；该脚本尚未在本次 macOS 环境执行。
