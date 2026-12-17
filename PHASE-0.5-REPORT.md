# PHASE 0.5 — Windows Build Validation

日期：2026-10-08（Asia/Shanghai）

**状态：尚未完成；等待真实 Windows 10/11 x64 执行环境。**

本报告是阻塞记录，不是验收通过报告。没有开始 Phase 1，也没有开发音频功能。

## 1. Windows 版本

未取得 Windows 环境。当前执行主机为 Darwin JoedeMBP 24.6.0，x86_64（macOS），不满足验收要求。

## 2. Visual Studio / MSVC 版本

未验证。要求 Visual Studio 2022、Desktop development with C++ 和 x64 MSVC。未在当前 macOS 主机安装 Windows 工具链。

## 3. Windows SDK 版本

未验证；必须在目标 Windows 开发机记录实际使用的 SDK 版本。

## 4. Qt 版本

未验证。工程要求 Qt 6.5+ MSVC x64；docs/BUILD.md 中的版本路径仅为示例，不代表已安装或已验证版本。

## 5. FFmpeg 版本与 build configuration

未选择或验证实际 LGPL shared SDK。尚无 `ffmpeg -version`、`ffmpeg -buildconf`、归档 SHA-256 或 DLL/import library 对应关系的验证证据。

## 6. vcpkg dependencies 版本

vcpkg.json 声明 spdlog 和 doctest；实际解析版本与传递依赖尚未取得。未将候选版本冒充验证版本，也未生成已验证依赖锁定记录。

## 7. 完整构建命令

待执行的 configure/build/CTest/runtime deployment 命令见 docs/BUILD.md。当前没有成功执行的 Windows 命令记录。必须用目标机实际 Qt、vcpkg 和 FFmpeg 路径替换示例路径，并记录完整命令和输出。

## 8. 所有生成文件

本次未生成 AC3DTSBridge.exe、AC3DTSBridgeEngine.exe 或 bridge_tests.exe。仅新增本报告。

## 9. 测试结果

| 验收项 | 状态 | 原因 |
|---|---|---|
| CMake Configure | NOT RUN | 无 Windows 执行环境 |
| Build | NOT RUN | 同上 |
| CTest / doctest | NOT RUN | 未生成 bridge_tests.exe |
| GUI Launch / QML / DLL | NOT RUN | 未生成 Windows GUI 程序 |
| Engine Launch | NOT RUN | 未生成 Windows Engine 程序 |
| GUI ↔ Engine IPC | NOT RUN | 未执行 Windows GUI/Engine |

这些状态不表示代码已通过验证，也不表示已发现编译失败。

## 10. GUI / Engine 实际运行结果

没有 Windows 实际运行结果；无截图、QML 加载日志或 IPC 成功响应证据。

## 11. 遇到的问题与修复方式

确认当前为 macOS 主机；PATH 未找到 cmake、prlctl、VBoxManage、vmrun 或 virsh；项目没有 Git 远程仓库。现有工具未提供可直接调用的 Windows 执行通道。这些检查不能证明用户没有 Windows 开发机，只表明当前没有可用的访问方式。

需要用户提供可访问的 Windows 开发机连接方式（例如 SSH 主机别名和项目路径），或在 Windows 上打开此项目继续任务。取得环境后，依次确认/安装依赖、configure、build、CTest、部署运行库、实际启动 GUI/Engine 并验证 IPC，按真实失败修复，记录并固定通过验证的依赖版本。

本次未修改实现代码，也未声称修复任何尚未复现的 Windows 问题。

## 12. 是否满足进入 Phase 1 的条件

**不满足。** 六项 Windows 验收均未执行。Phase 0.5 必须继续完成；不得进入 Phase 1。

未开发 WASAPI capture、AC-3/DTS encoder、installer 或 driver；未修改 Windows 音频设置或 VB-CABLE。
