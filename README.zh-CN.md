<p align="center">
  <img src="docs/assets/icon.png" width="112" alt="AC3-DTS Bridge 图标" />
</p>

<h1 align="center">AC3-DTS Bridge</h1>

<p align="center"><strong>面向 Windows 11 的实时 5.1 AC-3 / DTS 码流桥接工具</strong></p>

<p align="center">
  <a href="README.md">English</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%2011%20x64-0078D6?logo=windows" alt="Platform: Windows 11 x64" />
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus" alt="C++20" />
  <img src="https://img.shields.io/badge/Version-0.2.7-blue" alt="Version 0.2.7" />
  <img src="https://img.shields.io/badge/License-MIT-green" alt="License: MIT" />
</p>

AC3-DTS Bridge 从虚拟输入设备或 WASAPI 系统回环端点采集多声道 PCM 音频，实时编码为 **AC-3（Dolby Digital）** 或 **DTS Core**，再通过 HDMI / S/PDIF 独占输出把 **IEC 61937** 码流发送给功放或回音壁。它面向低延迟 5.1 游戏与系统音频场景，并配有原生 Windows 11 图形界面。

**英文文档：** [README.md](README.md)

## 界面截图

<p align="center">
  <img src="docs/assets/screenshot-main.png" width="860" alt="AC3-DTS Bridge 主界面" />
  <br />
  <sub>主界面：编码格式选择、音频路由、六声道电平与直通控制。</sub>
</p>

| 设置 — 界面语言与启动 | 设置 — VB-CABLE 与 5.1 输入 |
| :---: | :---: |
| <img src="docs/assets/screenshot-settings.png" width="420" alt="设置界面：界面语言、登录自启与低延迟选项" /> | <img src="docs/assets/screenshot-vb-cable.png" width="420" alt="设置界面：VB-CABLE 配置说明与三步 5.1 输入引导" /> |
| 界面语言、启动行为、自动直通与低延迟档 | VB-CABLE 配置说明、官方下载按钮（驱动由用户自行安装）与 Windows 5.1 设置步骤 |

<sub>截图为英文界面。界面语言可在设置中切换（共十种语言，默认为跟随系统语言）。</sub>

## 功能特性

- **实时编码**
  - AC-3 640 kbps、48 kHz、5.1 声道（输入 48 kHz PCM）。
  - DTS Core 1.4112 Mbps、48 kHz、5.1 声道（Beta）。
  - 固定 `FL FR C LFE SL SR` 布局，支持逐声道显式输入映射。
- **灵活输入**
  - 共享模式 WASAPI 采集，支持录制端点与渲染端点 Loopback。
  - 支持 Float32、PCM16、PCM24、PCM32 输入格式，采样率 48 kHz。
  - 真正的 5.1 输入需要至少六声道；双声道输入仅可监听。
  - 保存的设备 ID 会被保留，不会自动切换到其他音频端点。
- **独占数字输出**
  - 通过 HDMI 或 S/PDIF 以 WASAPI 独占模式输出 IEC 61937 压缩码流。
  - 启动前验证端点是否支持压缩格式，不接受普通 PCM 回退。
  - 同时支持旧式压缩 `WAVEFORMATEX` 与 IEC 61937 扩展格式。
- **低延迟模式**
  - 事件驱动编码调度、预分配流队列与 MMCSS Pro Audio 工作线程。
  - AC-3/DTS 均提供**低延迟档**与**稳定档**。
  - 在支持的硬件上，低延迟档实测「采集到 IEC 输出」延迟约为 AC-3 57 ms、DTS 五十几毫秒；功放与显示设备自身延迟另计。
  - 登录自启并自动直通时会保留低延迟档；若开机时音频设备尚未就绪，会在约 1.2 秒后自动重试启动一次。
- **混音与电平表**
  - 六声道增益 -12 dB 到 +12 dB，支持单声道 Solo，双击推子归零。
  - 输入与输出电平表、输出过载检测，以及过载保持/清除控制。
- **原生 Windows 11 界面**
  - 基于 C++20 / Win32 / Direct2D / DirectWrite / DWM / DirectComposition。
  - 支持 Mica / Acrylic 系统背景、深浅色主题自动跟随与 Per-Monitor V2 高 DPI 缩放。
  - 支持关闭到系统托盘、单实例唤醒、设置对话框与完整鼠标交互。
- **虚拟声卡说明**
  - 本软件**不内置、不复制、不自动安装** VB-CABLE。
  - 设置页提供「打开 VB-CABLE 官方下载页面」按钮，点击后使用系统默认浏览器打开官方页面，由用户自行下载并以管理员身份安装。

## 系统要求

- Windows 11 x64（内部版本 22000 或更高）。
- 连接支持 AC-3 和/或 DTS 解码的功放或回音壁的 HDMI / S/PDIF 输出。
- 48 kHz、至少六声道的输入源，或可用的多声道 Loopback 端点。
- 可选：由用户自行安装的虚拟音频驱动（例如 VB-CABLE），用于把应用音频路由进桥接器。

## 安装与使用

请从仓库的 **Releases** 页面下载最新 Windows 安装包并运行。安装程序按当前用户安装到 `%LOCALAPPDATA%\Programs\AC3-DTS Bridge`，不会安装任何音频驱动。

快速开始：

1. 将 HDMI 或 S/PDIF 输出连接到兼容的功放或回音壁。
2. 如需要虚拟声卡，打开 **设置 → 虚拟音频驱动（VB-CABLE）**，点击按钮前往官网下载 VB-CABLE；以管理员身份安装后重启电脑。
3. 在主界面选择 5.1 输入端点与数字输出端点。
4. 选择 **AC-3** 或 **DTS Core**，点击 **开始直通**。
5. 游戏场景可在设置中选择低延迟档；若功放或驱动需要更大缓冲，可改用稳定档。

如果使用 VB-CABLE，请在 Windows 声音设置中把要采集的应用或播放设备设为 `CABLE Input (VB-Audio Virtual Cable)`，并在 AC3-DTS Bridge 的输入中选择 `CABLE Output (VB-Audio Virtual Cable)`。

## 从源码构建

### 依赖环境

- Windows 11 x64，Visual Studio 2022（Desktop development with C++ / MSVC v143 / Windows SDK）。
- CMake 3.24 或更高版本。
- Qt 6.10.3 MSVC x64 共享库（Core、Network）。
- 已应用本项目 DCA LFE 补丁的 FFmpeg 7.1.2 LGPL 共享 SDK，包含 `avcodec`、`avformat`、`avutil`、`swresample`。
- vcpkg 依赖：`spdlog`、`doctest`（仓库已包含 `vcpkg.json`）。
- .NET 8 SDK，用于可选的 GUI 合同测试。
- Inno Setup 6，用于生成安装包。

完整构建与部署流程请参考 [Windows 原生版说明](docs/WINDOWS-NATIVE-APP.md)、[构建文档](docs/BUILD.md) 与 [scripts/build-windows.ps1](scripts/build-windows.ps1)。

典型构建与验证命令：

```powershell
./scripts/build-windows.ps1 `
  -QtRoot C:/Qt/6.10.3/msvc2022_64 `
  -FFmpegRoot C:/sdk/ffmpeg-lgpl-shared `
  -VcpkgRoot C:/src/vcpkg

./scripts/validate-windows.ps1
./scripts/build-installer.ps1 -ISCC 'C:/Program Files (x86)/Inno Setup 6/ISCC.exe'
```

版本号与 `dist/windows/AC3-DTS Bridge <version>` 目录名由 `scripts/version.ps1` 从 [CMakeLists.txt](CMakeLists.txt) 的 `project(... VERSION ...)` 读取；请勿在构建、验证、安装包或 CI 命令中重复硬编码。CI 工作流通过 `build-windows.ps1` 的 GitHub Actions step output 获取实际构建目录。

FFmpeg C2 补丁版共享 SDK 可使用 [scripts/build-windows-ffmpeg.sh](scripts/build-windows-ffmpeg.sh) 从 FFmpeg 7.1.2 源码包构建；构建时会校验补丁与系数指纹。

### 测试

原生引擎测试已注册到 CTest；GUI 合同测试使用模拟引擎管道，不依赖真实音频硬件。

```powershell
ctest --test-dir build/windows-native-ui -C Release --output-on-failure
dotnet run --project tests/windows/GuiContract/GuiContract.csproj -c Release -- `
  build/windows-native-ui/Release/AC3DTSBridge.exe build/windows-native-ui/gui-contract
```

`scripts/validate-windows.ps1` 还会验证真实 IPC 协议、畸形消息处理、静默电平、引擎退出以及 GUI 冒烟截图。

## 项目结构

```text
app/windows/native/      原生 Win32/Direct2D 前端（C++20）
engine/windows/          引擎入口与 IPC 服务
platform/windows/        WASAPI 采集、独占输出与编码调度
core/                    编码器抽象、IEC 61937 封装、缓冲与声道混合
config/                  设置 schema 与持久化
tests/                   原生、Windows 与 GUI 合同测试
docs/                    架构、构建与 Windows 相关文档
scripts/                 FFmpeg 构建、Windows 构建与验证脚本
installer/               Inno Setup 安装包定义
third_party/             许可证文本、FFmpeg 补丁与来源记录
```

仓库中保留了历史 macOS/Qt 前端源码与旧 WinUI 目录作为参考；Windows 实际发布的前端为 `app/windows/native`。

## 许可证与第三方说明

本项目采用 [MIT License](LICENSE) 开源。

第三方组件及其许可证详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)：

- FFmpeg 7.1.2 共享库，LGPL-2.1-or-later，包含记录于 `third_party/patches` 的本地 DCA LFE/C2 补丁。
- Qt 6 Core/Network，LGPLv3（或商业许可证）。
- spdlog 与 fmt，MIT。
- VB-CABLE 为 VB-Audio 的专有捐赠软件，本项目不内置、不再分发其任何二进制文件。

## 免责声明

AC3-DTS Bridge 是独立项目，与 Dolby Laboratories、DTS, Inc.、VB-Audio 或任何影音硬件厂商没有关联、背书或赞助关系。AC-3 与 DTS 是其各自所有者的商标。DTS Core 编码仍标记为 Beta，不同功放设备的兼容性存在差异。请仅在拥有合法处理权利的内容上使用本软件，并遵守所在地区的法律及许可证条款。
