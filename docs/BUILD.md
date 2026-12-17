# Windows build and validation

## Required environment

Windows 10/11 x64, Visual Studio 2022 Desktop development with C++, Windows SDK, CMake >=3.24, Qt >=6.5 **MSVC x64** SDK with Quick/Quick Controls/QML/Network, and vcpkg for spdlog + doctest. Use `x64-windows` (dynamic runtime). This repository intentionally rejects other platforms and compilers.

Supply a reviewed Windows x64 **LGPL shared** FFmpeg SDK with modern AVChannelLayout APIs (FFmpeg 7.1/8.x recommended). Layout: `third_party/ffmpeg/include`, `lib/avcodec.lib`, `lib/avformat.lib`, `lib/avutil.lib`, `lib/swresample.lib`, and corresponding versioned DLLs in `bin`. Import libraries must reference those DLLs; a renamed static archive does not satisfy the licensing/linkage contract. CMake checks for runtime DLLs, and final binary inspection remains mandatory. Do not reuse an arbitrary GPL or nonfree build.

Record the exact SDK version, download URL, archive SHA-256, `ffmpeg -buildconf`, license text and corresponding source before distribution. No archive is downloaded automatically by this project.

From a VS2022 developer PowerShell (replace paths):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" `
  -DCMAKE_TOOLCHAIN_FILE="C:/vcpkg/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows `
  -DFFMPEG_ROOT="C:/SDK/ffmpeg-lgpl-shared"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
& C:/Qt/6.8.3/msvc2022_64/bin/windeployqt.exe --qmldir app/gui build/Release/AC3DTSBridge.exe
& C:/Qt/6.8.3/msvc2022_64/bin/windeployqt.exe build/Release/AC3DTSBridgeEngine.exe
build/Release/AC3DTSBridgeEngine.exe --version
build/Release/AC3DTSBridgeEngine.exe --serve
# In another terminal:
build/Release/AC3DTSBridge.exe
```

Qt path is illustrative, not a pinned dependency selection. Include required spdlog/fmt/MSVC runtime DLLs when staging; inspect with `dumpbin /dependents` and test on a clean Windows machine. FFmpeg DLLs are copied next to the engine after build. Verify all four FFmpeg DLL imports with dumpbin. Qt runtime deployment is explicit; no installer is produced during Phase 0.

## Phase 0 manual checks on Windows

- GUI opens with AC-3 selected, DTS unavailable, Start disabled and no claimed device support.
- Engine --serve responds to newline-delimited version-1 JSON status and rejects start/version mismatches.
- Engine remains alive when GUI exits; second engine instance fails without replacing the first server.
- Logs appear under `%LOCALAPPDATA%/AC3-DTS Bridge/logs`; malformed config exits with error and leaves the file intact.
- Configuration round trip retains endpoint IDs; save uses QSaveFile atomic replacement.
- Neither executable changes audio defaults, speaker layout, startup registry or installs drivers.

These checks have not been run on Windows in this development session.
