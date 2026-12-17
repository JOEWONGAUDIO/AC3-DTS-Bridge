# AC3-DTS Bridge macOS App 开发验证报告

日期：2026-10-23。Windows 工作暂停，本文不代表 Windows Phase 0.5 验收。

## 实现与产物

- 原生 C++20 / Qt Quick GUI，AppKit 磨砂半透明背景、菜单栏、六声道真实电平、AC-3 / DTS 选择、开始/停止与输入监控。
- 设置：SMAppService 登录启动、启动后自动传输、有限断线重连、六声道映射、日志及诊断。
- 独立引擎：BlackHole Float32 PCM 48 kHz 采集、预分配 SPSC 队列、独立编码线程、FFmpeg AC-3/DTS、IEC 61937、受控 Core Audio 压缩输出。
- 精确设备 UID 选择、输入格式检查、设备监听、输出独占与格式还原、欠载静音载波、启动超时、用户隔离 IPC 和配置原子写入。
- 可运行产物：`dist/AC3-DTS Bridge.app`。内部主程序 `Contents/MacOS/AC3DTSBridge`，引擎 `Contents/MacOS/AC3DTSBridgeEngine`；Qt frameworks、FFmpeg dylibs、spdlog、QML、图标和许可证随包部署。
- 构建目录另生成 `AC3DTSBridgeProbe`、`AC3DTSBridgeFixture`、`AC3DTSBridgeOutputTest`、`macos_probe_tests`、`macos_output_tests`、`macos_live_audio_tests`。

## 环境及固定依赖

实际开发机：Intel x86_64，macOS 15.7.9 (24G830)，Xcode 26.3 (17C529)，Apple Clang 17，CMake 3.31.6。

App 最低系统 15.0，当前仅 x86_64；不是 Universal 构建。开发用 ad-hoc 签名，未进行 Developer ID 公证。

Qt 6.10.3 shared；spdlog 1.15.3 shared（bundled fmt 11.2.0）；FFmpeg 7.1.2 LGPL shared。详细版本、源文件 SHA-256、编码码率和 configure 选项固定于 `resources/macos-app-dependencies.json`。此 macOS 路径未使用 vcpkg。

以下配置通过当前共享库的 `avcodec_configuration()` 读取，版本通过 `av_version_info()` 确认为 7.1.2；完整原始值：

```text
--prefix=/tmp/ac3bridge-ffmpeg-live/sdk --disable-all --disable-autodetect --disable-programs --disable-doc --disable-debug --disable-network --disable-x86asm --disable-gpl --disable-nonfree --disable-version3 --enable-shared --disable-static --enable-avcodec --enable-avformat --enable-avutil --enable-encoder='ac3,dca' --enable-decoder='ac3,dca' --enable-muxer=spdif --cc=clang
```

配置选项展开：

```text
--disable-all --disable-autodetect --disable-programs --disable-doc
--disable-debug --disable-network --disable-x86asm --disable-gpl
--disable-nonfree --disable-version3 --enable-shared --disable-static
--enable-avcodec --enable-avformat --enable-avutil
--enable-encoder=ac3,dca --enable-decoder=ac3,dca --enable-muxer=spdif --cc=clang
```

重建脚本显式指定 macOS 15.0 deployment target。AC-3 为 48 kHz / 640 kbps；DTS 为 48 kHz / 1.4112 Mbps，当前标记实验性。

## 实际构建命令

```sh
/tmp/ac3bridge-cmake-venv/bin/cmake -S . -B build/macos-app-release \
 -DCMAKE_BUILD_TYPE=Release -DBRIDGE_BUILD_MAC_APP=ON \
 -DBRIDGE_BUILD_OFFLINE_FIXTURE=ON \
 -DFFMPEG_ROOT=/tmp/ac3bridge-ffmpeg-live/sdk \
 -DCMAKE_PREFIX_PATH=/tmp/ac3bridge-qt/6.10.3/macos \
 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
/tmp/ac3bridge-cmake-venv/bin/cmake --build build/macos-app-release --parallel 4
/tmp/ac3bridge-cmake-venv/bin/ctest --test-dir build/macos-app-release --output-on-failure
scripts/package-macos.sh
python3 tools/tests/engine_ipc_test.py 'dist/AC3-DTS Bridge.app/Contents/MacOS/AC3DTSBridgeEngine'
'dist/AC3-DTS Bridge.app/Contents/MacOS/AC3DTSBridge' \
 --smoke-test "$PWD/build/app-packaged.png" --smoke-settings
codesign --verify --deep --strict 'dist/AC3-DTS Bridge.app'
```

## 测试与验证范围

Release configure / build：PASS。CTest：4/4 PASS，覆盖设备格式合同、输出生命周期与回滚、离线 AC-3 fixture、实时编码模块。

实时模块自动测试包括 50 万样本 SPSC 压力测试、AC-3 与 DTS 各 96 帧编码、IEC 封装及独立解码、六声道能量与顺序、大小端/填充/容量边界和编码器 reset。

独立引擎 IPC 自动测试 PASS：真实静默六声道电平、状态、协议版本/JSON/命令错误处理、无设备请求拒绝、过大客户端断开、shutdown 和 SIGTERM 清理。此测试使用独立 socket 和临时数据目录，不请求采集或输出。

最终打包产物 GUI 主界面和设置页实际启动 PASS；QML/动态库加载错误为 0。独立引擎 IPC PASS。签名 `codesign --verify --deep --strict` PASS。依赖闭包扫描 99 个 Mach-O 文件 PASS，所有非系统依赖均在包内存在。

证据：`build/package-macos.log`、`build/packaged-final-smoke.log`（无加载警告/错误）、`build/packaged-final-ipc.log`、`build/bundle-dependencies.log`。真实 GUI 自身渲染：`build/app-packaged-final.png` 与 `build/app-packaged-final.png.settings.png`。完整 App 文件清单：`build/packaged-file-list.txt`。

## 遇到的问题与处理

- Qt 6.8.3 与当前 Xcode SDK 的 AGL 链接不兼容：切换到实际构建通过的 Qt 6.10.3。
- 实时采集上下文过大：使用堆上预分配内存；回调内避免分配、日志及互斥锁。
- DTS 1.536 Mbps 载荷无法放入当前 2048 字节 IEC burst：使用已通过编码/封装/解码测试的 1.4112 Mbps。
- 设备删除和回调注销失败存在生命周期风险：串行清理、确认 IO 停止和注销；无法安全注销的致命情况终止引擎，避免释放仍被访问的上下文。
- Cocoa 磨砂背景最初触发私有窗口层级警告：改为公共 contentView 包装，不再修改私有 NSThemeFrame。
- UI 设备名溢出及映射控件拥挤：设备并列布局、文本省略、映射下拉与可滚动设置页。
- macdeployqt 自动部署的 ODBC/PostgreSQL/Mimer SQL 插件引用开发机上不存在的外部数据库客户端：应用不使用这些数据库，打包脚本移除这些可选插件、保留 SQLite，并增加全包依赖闭包校验。最终包不存在这些外部依赖。
- 设备输出能力不能按连接器名称猜测：必须实际枚举并匹配压缩 ASBD，拒绝任意 PCM fallback。

## 未验证与验收限制

本机仅发现 BlackHole 2ch 及内置 PCM 输出。没有可用于本次测试的 HDMI/S/PDIF 压缩输出设备，因此**真实六声道采集、功放锁定 AC-3/DTS、持续播放、拔插重连、硬件格式还原和端到端延迟均未实测**。实现支持这些路径不等于已完成硬件验收。

登录启动通过真实 macOS API 实现，但没有替用户启用登录项，也没有进行注销/重启验收。音频权限弹窗和实际权限授权后的采集仍需用户在目标机器验证。

AC-3 一帧 32 ms；当前 DTS 一帧约 10.67 ms，尚未计入采集、排队、输出和功放延迟。**不能实现或承诺端到端 10 ms 内**。

结论：macOS GUI 开发版与离线/IPC 自动验证已完成；真实 HDMI/S/PDIF 音频交付验收仍需目标设备。本阶段没有恢复 Windows 开发，也没有修改系统音频路由、安装驱动或开发 installer。
