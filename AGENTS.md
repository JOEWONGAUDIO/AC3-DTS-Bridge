# AGENTS.md — 开发与发布规范

本文件是 AC3-DTS Bridge 仓库的开发、构建、CI 与发布约束。所有后续开发与版本发布都必须遵守。

## 1. 版本号唯一来源

应用版本号唯一来源是 `CMakeLists.txt` 中：

```cmake
project(AC3DTSBridge VERSION x.y.z LANGUAGES CXX)
```

- 升级版本号时只修改这一处，并检查所有构建、测试、打包及 CI 配置都能自动跟随。
- 各脚本统一通过 `scripts/version.ps1` 的 `Get-BridgeVersion` / `Get-BridgeDistRelativePath` 读取版本与 `dist/windows/AC3-DTS Bridge <version>` 目录：
  - `scripts/build-windows.ps1` 生成对应版本目录，并向 GitHub Actions 输出 `version` 与 `app_directory`；
  - `scripts/validate-windows.ps1` 默认定位同一版本目录；
  - `scripts/build-installer.ps1` 通过 `/DAppVersion=<version>` 将版本传给 `installer/windows.iss`，`windows.iss` 禁止再写死版本号或 dist 路径；
  - `.github/workflows/windows-native.yml` 的 IPC 验证与产物上传必须使用 `${{ steps.build.outputs.app_directory }}`，禁止硬编码版本或固定目录；
  - `app/windows/native/app.manifest.in` 由 CMake `configure_file` 使用 `PROJECT_VERSION` 生成 `app.manifest`，引擎与 GUI 的 `BRIDGE_VERSION` 也来自 `PROJECT_VERSION`。
- 禁止在构建脚本、验证脚本、安装包脚本、CI 工作流、README/文档命令中重复硬编码版本号或 `dist/windows/AC3-DTS Bridge x.y.z` 路径。新增构建、打包或 CI 步骤时，一律从 `scripts/version.ps1` 或 CMake `PROJECT_VERSION` 读取版本。
- 升级版本号后至少检查以下文件/产物：`CMakeLists.txt`、`scripts/version.ps1`（及所有调用方）、`installer/windows.iss`、`.github/workflows/windows-native.yml`、README 版本徽章、`dependency-versions.json`（构建脚本生成）以及 `output/` 下发布文件名。可用 `rg "0\.2\.[0-9]+|AC3-DTS Bridge [0-9]"` 排查残留（排除 `build/`、`dist/`、`third_party/` 与历史文档/发布记录）。

## 2. 发布前必须执行完整 Windows CI

- 交付任何正式源码包或安装包前，必须在干净环境运行完整 Windows CI（`.github/workflows/windows-native.yml`，push 到 `main` 或 `workflow_dispatch`），并确认全部通过：
  1. `Compile WASAPI adapter against actual Windows SDK`
  2. `Run Windows PCM and speaker mapping contract`
  3. `Build hash-verified LGPL shared FFmpeg with MSVC`
  4. `Build and stage native GUI, engine and tests`（含 CMake 配置/构建、CTest、`GuiContract`）
  5. `Validate actual engine IPC without audio or GUI`
  6. `upload-artifact` 成功上传 `AC3-DTS-Bridge-Windows-x64-development`
- 任何测试、IPC 验证或产物上传失败时，都不得交付源码包或安装包。
- 本地可以用相同命令做预检，但本地预检不能替代 GitHub Actions 全绿结论；如果因环境限制只做了本地验证，交付说明必须明确写出 GitHub CI 尚未执行及原因。
- 推荐发布顺序：升级 `CMakeLists.txt` 版本号 → 本地预检（构建/CTest/GuiContract/IPC/依赖检查）→ 推送并等待 GitHub Actions 完整 Windows CI 全绿 → 运行 `scripts/build-installer.ps1` 生成安装包 → 生成 `output/AC3-DTS-Bridge-<version>-Source.zip` 与安装包及 SHA-256。

## 3. 保留 FFmpeg 补丁与音频回归测试

- 必须保留并确保正确应用以下 FFmpeg 7.1.2 补丁及其指纹校验（`scripts/build-windows-ffmpeg.sh`、`scripts/build-windows.ps1`、`third_party/patches/`）：
  - `ffmpeg-7.1.2-dca-lfe-history.patch`
  - `ffmpeg-7.1.2-dca-c2-lfe-analysis.patch`
  - `ffmpeg-7.1.2-dca-rate-consistency.patch`
- 不得删除、跳过、禁用或弱化音频回归测试，尤其是 `dts_core_rate_header_contract`、`windows_bass_and_lfe_contract`、`windows_codec_contract`、`ac3_encoder_event_contract` 及其字节级断言。C2 FIR 系数（`third_party/patches/dts-c2-fir.json`）和 `avcodec-61.dll` 的 SHA-256 校验必须保持有效。
- 修改 DTS/AC-3 编码、LFE、RATE、缓冲或 FFmpeg 相关代码时，必须同时运行完整 CTest 并保持全部通过。

## 4. 构建、打包与交付约束

- `scripts/build-windows.ps1` 负责编译、CTest、`GuiContract`、部署和 `dependency-versions.json` 生成；`scripts/build-installer.ps1` 负责读取同一版本来编译 `installer/windows.iss` 并写入 SHA-256。
- 安装包不得内置 VB-CABLE 驱动或自动安装驱动；驱动由用户自行安装。
- 交付说明必须列出版本号、安装包与源码包路径、SHA-256，并说明本次修改是否影响已发布的 EXE 安装包。
- 修改 CI/构建路径类问题且不影响运行逻辑时，可以保留当前版本号及已发布安装包；若重新构建了安装包，必须说明哈希变化及原因。
