<p align="center">
  <img src="docs/assets/icon.png" width="112" alt="AC3-DTS Bridge icon" />
</p>

<h1 align="center">AC3-DTS Bridge</h1>

<p align="center"><strong>Real-time 5.1 AC-3 / DTS bitstream bridge for Windows 11</strong></p>

<p align="center">
  <a href="README.zh-CN.md">简体中文</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%2011%20x64-0078D6?logo=windows" alt="Platform: Windows 11 x64" />
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus" alt="C++20" />
  <img src="https://img.shields.io/badge/Version-0.2.7-blue" alt="Version 0.2.7" />
  <img src="https://img.shields.io/badge/License-MIT-green" alt="License: MIT" />
</p>

AC3-DTS Bridge captures multichannel PCM audio from a virtual input or a WASAPI loopback endpoint, encodes it to **AC-3 (Dolby Digital)** or **DTS Core** in real time, and sends the **IEC 61937** bitstream through an HDMI or S/PDIF exclusive output to an A/V receiver. It is built for low-latency 5.1 gaming and system audio, with a native Windows 11 interface.

**Chinese documentation:** [README.zh-CN.md](README.zh-CN.md)

## Screenshots

<p align="center">
  <img src="docs/assets/screenshot-main.png" width="860" alt="AC3-DTS Bridge main window" />
  <br />
  <sub>Main window: codec selection, audio routing, six-channel meters and streaming controls.</sub>
</p>

| Settings — language and startup | Settings — VB-CABLE and 5.1 input |
| :---: | :---: |
| <img src="docs/assets/screenshot-settings.png" width="420" alt="Settings dialog: interface language, startup, auto-start and low-latency options" /> | <img src="docs/assets/screenshot-vb-cable.png" width="420" alt="Settings dialog: VB-CABLE setup and three-step 5.1 input guidance" /> |
| Interface language, startup behavior, auto-start streaming and low-latency profile | VB-CABLE setup guidance, official download button (driver installed by the user) and Windows 5.1 configuration steps |

<sub>Screenshots use the English interface. The UI language is configurable in Settings (ten languages, system language by default).</sub>

## Features

- **Real-time encoding**
  - AC-3 at 640 kbps, 48 kHz, 5.1 channels (48 kHz PCM input).
  - DTS Core at 1.4112 Mbps, 48 kHz, 5.1 channels (Beta).
  - Fixed `FL FR C LFE SL SR` channel layout with explicit per-channel input mapping.
- **Flexible input**
  - Shared-mode WASAPI capture from recording endpoints or rendering-endpoint loopback.
  - Float32, PCM16, PCM24 and PCM32 input formats at 48 kHz.
  - True 5.1 operation requires an input endpoint with at least six channels; stereo input can be monitored only.
  - Saved device IDs are preserved; the app does not silently switch to another endpoint.
- **Exclusive digital output**
  - WASAPI exclusive output over HDMI or S/PDIF with IEC 61937 compressed passthrough.
  - Endpoint compressed-format support is probed before playback; no PCM fallback is used.
  - Supports both classic compressed `WAVEFORMATEX` and IEC 61937 extended formats.
- **Low-latency mode**
  - Event-driven encode scheduling, preallocated streaming queues and MMCSS Pro Audio worker threads.
  - Selectable **low-latency** and **stable** profiles for AC-3/DTS.
  - On supported hardware, measured capture-to-IEC-output latency is about 57 ms for AC-3 and around 50-60 ms for DTS in low-latency mode. Receiver and display latency are additional.
  - Login auto-start can automatically resume streaming and preserves the low-latency profile, with a single automatic retry if the audio device is still settling at sign-in.
- **Mixer and meters**
  - Six-channel gain from -12 dB to +12 dB, per-channel Solo, reset-to-0 dB on double-click.
  - Input and output level meters, output clip detection, and hold/clear controls.
- **Native Windows 11 interface**
  - C++20 / Win32 / Direct2D / DirectWrite / DWM / DirectComposition application.
  - Mica or Acrylic system backdrop with light/dark theme support and Per-Monitor V2 DPI scaling.
  - Tray minimize, single-instance restore, settings dialog and keyboard/mouse interaction.
- **Virtual audio driver notice**
  - The app does **not** bundle, copy or automatically install VB-CABLE.
  - The Settings page includes a button that opens the official VB-CABLE download page in your default browser. Install the driver yourself if you need a virtual audio device.

## Requirements

- Windows 11 x64 (build 22000 or newer).
- An HDMI or S/PDIF output connected to a receiver that supports AC-3 and/or DTS decoding.
- A 48 kHz input source with at least six channels, or a suitable loopback endpoint.
- Optional: a user-installed virtual audio driver (for example VB-CABLE) for routing application audio into the bridge.

## Installation

Download the latest Windows installer from the repository's **Releases** page and run it. The installer is per-user (`%LOCALAPPDATA%\Programs\AC3-DTS Bridge`) and does not install any audio driver.

Quick start:

1. Connect the HDMI or S/PDIF output to a compatible A/V receiver.
2. If you need a virtual device, open **Settings → Virtual audio driver (VB-CABLE)** and click the button to download VB-CABLE from the official site. Install it with administrator rights and reboot.
3. Select the 5.1 input endpoint and the digital output in the main window.
4. Choose **AC-3** or **DTS Core**, then click **Start**.
5. For gaming, select the low-latency profile in Settings. Use the stable profile if your receiver or driver needs more buffering.

If you use VB-CABLE, route the application or system playback device to `CABLE Input (VB-Audio Virtual Cable)` and select `CABLE Output (VB-Audio Virtual Cable)` as the input in AC3-DTS Bridge.

## Building from source

### Prerequisites

- Windows 11 x64 with Visual Studio 2022 (Desktop development with C++ / MSVC v143 / Windows SDK).
- CMake 3.24 or newer.
- Qt 6.10.3 MSVC x64 shared libraries (Core and Network).
- FFmpeg 7.1.2 LGPL shared SDK with the project's DCA LFE patches applied, including `avcodec`, `avformat`, `avutil` and `swresample`.
- vcpkg dependencies: `spdlog`, `doctest` (the repository includes `vcpkg.json`).
- .NET 8 SDK for the optional GUI contract tests.
- Inno Setup 6 for building the installer.

See [Windows native app guide](docs/WINDOWS-NATIVE-APP.md), [build notes](docs/BUILD.md) and [scripts/build-windows.ps1](scripts/build-windows.ps1) for the complete build and deployment flow.

Typical build and validation command:

```powershell
./scripts/build-windows.ps1 `
  -QtRoot C:/Qt/6.10.3/msvc2022_64 `
  -FFmpegRoot C:/sdk/ffmpeg-lgpl-shared `
  -VcpkgRoot C:/src/vcpkg

./scripts/validate-windows.ps1
./scripts/build-installer.ps1 -ISCC 'C:/Program Files (x86)/Inno Setup 6/ISCC.exe'
```

The version and `dist/windows/AC3-DTS Bridge <version>` directory name are read from the `project(... VERSION ...)` line in [CMakeLists.txt](CMakeLists.txt) by [scripts/version.ps1](scripts/version.ps1). Do not hardcode them in build, validation, installer or CI commands; the workflow receives the staged directory through `build-windows.ps1` GitHub Actions outputs.

The FFmpeg C2 patched shared SDK can be prepared with [scripts/build-windows-ffmpeg.sh](scripts/build-windows-ffmpeg.sh) from the FFmpeg 7.1.2 source archive; exact patch and coefficient fingerprints are checked during the build.

### Tests

The native engine test suite is registered with CTest. GUI contract tests use a mock engine pipe and do not require audio hardware.

```powershell
ctest --test-dir build/windows-native-ui -C Release --output-on-failure
dotnet run --project tests/windows/GuiContract/GuiContract.csproj -c Release -- `
  build/windows-native-ui/Release/AC3DTSBridge.exe build/windows-native-ui/gui-contract
```

`scripts/validate-windows.ps1` additionally verifies the real IPC protocol, malformed message handling, silent meters, engine shutdown and a GUI smoke capture.

## Project structure

```text
app/windows/native/      Native Win32/Direct2D frontend (C++20)
engine/windows/          Engine entry point and IPC server
platform/windows/        WASAPI capture, exclusive output and encoder scheduling
core/                    Encoder abstraction, IEC 61937 framing, buffering and channel mix
config/                  Settings schema and persistence
tests/                   Native, Windows and GUI contract tests
docs/                    Architecture, build and Windows-specific documentation
scripts/                 FFmpeg build, Windows build and validation scripts
installer/               Inno Setup installer definition
third_party/             License texts, FFmpeg patches and provenance metadata
```

Older macOS/Qt frontend sources and the historical WinUI folder remain in the tree for reference; the shipping Windows frontend is `app/windows/native`.

## License and third-party notices

This project is released under the [MIT License](LICENSE).

Third-party components and their license terms are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md):

- FFmpeg 7.1.2 shared libraries under LGPL-2.1-or-later, with local DCA LFE/C2 patches documented in `third_party/patches`.
- Qt 6 Core/Network under LGPLv3 (or a commercial license).
- spdlog and fmt under MIT.
- VB-CABLE is proprietary donationware from VB-Audio and is not bundled or redistributed by this project.

## Disclaimer

AC3-DTS Bridge is an independent project and is not affiliated with, endorsed by, or sponsored by Dolby Laboratories, DTS, Inc., VB-Audio or any A/V hardware manufacturer. AC-3 and DTS are trademarks of their respective owners. DTS Core encoding is marked Beta, and receiver compatibility varies by device. Use the software only with audio content you have the right to process and comply with the laws and license terms applicable in your jurisdiction.
