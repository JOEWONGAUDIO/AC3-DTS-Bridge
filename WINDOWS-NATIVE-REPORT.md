# Windows 11 原生版实现与验证记录

日期：2026-10-23。用户要求恢复已有 Windows 工程，并使用 Windows 原生 UI 延续 macOS 相同视觉样式。

## 当前结论

**Windows 原生前端、引擎扩展、构建与验证脚本已落地；Windows 实际 configure/build/运行尚未验证，没有已验收的 Windows EXE。** 当前执行环境为 Intel macOS 15.7.9，没有 Windows 开发机或虚拟机。不可把下述跨平台测试冒充 Windows 验收，亦不能声称已经实现逐像素一致或完成真实 HDMI/S/PDIF 播放。

macOS 既有 App 产物保留；Windows Phase 0 骨架源码和配置保留。此前 `PHASE-0.5-REPORT.md` 是历史记录，原 Windows 验收仍未完成；本次用户新要求授权恢复 Windows 功能开发，不表示 Phase 0.5 已通过。

## 已实现源码

| 部分 | 实现 |
| --- | --- |
| 原生前端 | `app/windows/AC3DTSBridge.WinUI`，WinUI 3 / C# 12 / XAML，无 Qt Quick 前端 |
| 视觉 | 深色薄荷绿、同源 App 图标、磨砂 Desktop Acrylic、编码卡片、设备路由、六声道电平、底部开关、原生设置页 |
| 交互 | AC-3 / DTS Beta、输入/输出选择、真实电平监控、开始/停止、声道映射、断线重连、日志、诊断复制 |
| 登录启动 | HKCU 当前用户 Run，自定义开关，默认关闭，附 Windows 登录启动设置入口；未在本机注册任何 Windows 登录项 |
| 既有结构复用 | CMake / C++20 引擎、Qt Core/Network 控制面、spdlog、FFmpeg shared 导入及运行库部署、原 config/doctest；原 Phase 0 源码未删除 |
| 共享核心 | `core/encoder/live_encoder.*`、SPSC、IEC 分段游标；相同 AC-3 640 kbps / DTS 1.4112 Mbps 编码路径 |
| Windows 音频 | `platform/windows/audio_backend.*`，MMDevice、WASAPI shared capture / render loopback、exclusive compressed render、MMCSS、三个音频线程 |
| 输入格式 | 48 kHz Float32 / PCM16/24/32；5.1 至少六声道；5.1 side/back 和 7.1 speaker mask 映射；未知/不支持格式明确失败 |
| 输出约束 | 实际探测 IEC61937 扩展及旧式压缩格式；不发送压缩数据到普通 PCM；按原端点恢复，不切换其他设备 |
| 时序 | 请求设备最小周期，处理 buffer-alignment 重开；游标允许设备 buffer 跨越编码帧边界；欠载发送编码静音、队列有限、PCM 漂移丢弃 |
| 控制 | SID 派生用户隔离命名管道、UserAccessOption ACL、v2 JSON、64 KiB 限制、50 ms 真状态及电平、有限重连、关闭时等待引擎清理 |
| 配置 | 原子替换、schema 2、独立 `windows-settings.json`，不覆盖旧 config.json；损坏和未知版本文件不覆盖 |

默认不开始音频、不设置系统默认设备、不修改 VB-CABLE，不开发 installer/driver。不承诺 10 ms 内：AC-3 一帧 32 ms，当前 DTS 一帧约 10.67 ms，另有采集/对齐/设备/功放延迟。

## 本机实际执行结果

- CMake configure/build（macOS 目标及共享核心）：PASS。
- CTest **5/5 PASS**：新增 Windows PCM/speaker/载波游标合同，加上既有 macOS probe、输出生命周期、离线 AC-3、共享实时 AC-3/DTS 测试。
- Windows 相关纯 C++ 测试覆盖 5.1 side/back、7.1、缺失声道、PCM16/24/32、Float32 NaN/裁剪，以及 2048/6144 字节载波经不规则设备缓冲分段后的字节连续性。
- C# 设置与管道客户端真实 .NET 8.0.426 编译/运行：PASS。覆盖 DTS/Unicode 端点持久化、默认不自动编码、重复映射拒绝、损坏/未来 schema 文件保护、管道握手、分段 JSON、命令、超大消息和取消清理。使用 macOS 的 .NET 本地 pipe transport，**不是 Windows 命名管道或 ACL 验证**。
- Roslyn C# 12 语法检查：5 个前端源文件，0 个语法错误。**不是 WinUI API 类型检查或 XAML 编译**。
- XAML / csproj / manifest XML 解析：PASS。**不是实际界面渲染检查**。
- `git diff --check`：PASS。

日志：`build/windows-change-final-build.log`、`build/windows-change-final-tests.log`、`build/windows-settings-contract.log`、`build/windows-csharp-syntax.log`。

## Windows 上仍未执行

| 验收项 | 状态 |
| --- | --- |
| MSVC / Windows SDK 原生编译、CMake / CTest | NOT RUN |
| WinUI XAML / C# 平台编译与 DLL 闭包 | NOT RUN |
| Windows GUI 启动、Acrylic、DPI、实际截图 | NOT RUN |
| Windows 引擎启动、用户管道 ACL、GUI ↔ Engine | NOT RUN |
| WASAPI 六声道采集、AC-3/DTS 功放锁定 | NOT RUN |
| HDMI / S/PDIF 连续播放、拔插恢复、独占释放 | NOT RUN |
| 登录启动/重启、权限及系统策略 | NOT RUN |
| 端到端延迟测量、性能/实时线程 profiling | NOT RUN |

## 固定与实际版本的边界

源代码选定 WinUI SDK `Microsoft.WindowsAppSDK 1.8.260921001`、Windows SDK BuildTools `10.0.26100.4654`、.NET 8/C#12、Windows 11 x64 build 22000+。这些不是 Windows 上已验证过的版本。

沿用 Qt MSVC shared 和 vcpkg spdlog/doctest；FFmpeg 要求 7.1.2+ LGPL shared。Windows 构建脚本会从实际运行库读取 FFmpeg version/configuration/license、Qt runtime 和 MSVC/Windows SDK/vcpkg commit/包 status，生成 `dependency-versions.json` 与 hash 证据；没有伪造尚未取得的 Windows 依赖版本。

本次本机 .NET SDK 8.0.426 仅用于可移植 C# 测试，原生 macOS 核心仍使用既有 Qt 6.10.3 / FFmpeg 7.1.2 / spdlog 1.15.3 环境。

## 在 Windows 执行的完整入口

```powershell
# VS 2022 x64 Developer PowerShell；用实际 SDK 路径替换示例。
./scripts/build-windows.ps1 `
 -QtRoot C:/Qt/6.10.3/msvc2022_64 `
 -FFmpegRoot C:/sdk/ffmpeg-lgpl-shared `
 -VcpkgRoot C:/src/vcpkg
./scripts/validate-windows.ps1 -AppDirectory './dist/windows/AC3-DTS Bridge'
```

预期产物：`AC3DTSBridge.exe`（WinUI）、`AC3DTSBridgeEngine.exe`、运行依赖、图标、许可证、依赖版本；测试程序 `bridge_tests.exe`、`bridge_windows_format_tests.exe`、`bridge_windows_codec_tests.exe`。这些是预期名称，本机没有生成 Windows PE 产物。

`.github/workflows/windows-native.yml` 已准备 Windows runner 的 WinUI XAML/C# 编译、WASAPI adapter 实际 SDK 编译与相关测试。尚未推送或执行，不将工作流文件当作 CI 已通过。另提供完整 development-bundle job：从校验过的 FFmpeg 源码构建 LGPL shared，再做完整引擎链接、GUI 编译、CTest、设置/pipe 合同、PE 依赖闭包和 Windows 引擎 IPC，上传实际产物；runner 上明确跳过 GUI/硬件运行。全部 job 本次均未执行，工作流不等于已有可下载产物或真实硬件验收。

详细使用、部署与手动验收要求见 `docs/WINDOWS-NATIVE-APP.md`。
