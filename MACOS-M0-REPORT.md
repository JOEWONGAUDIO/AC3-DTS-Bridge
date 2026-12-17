# macOS M0 development report

Date: 2026-10-22. **Read-only discovery milestone built and tested. Full M0 output feasibility acceptance remains pending.** Windows development is paused; no Windows acceptance status was changed.

## Latest output-test increment

The guarded output backend and explicit OutputTest CLI are implemented. Full build and CTest 3/3 passed; successful playback/restoration still needs hardware. See [output implementation report](MACOS-M0-OUTPUT-REPORT.md).

## Subsequent offline validation

The next M0 increment is implemented and tested: full physical ASBD diagnostics, exact-UID preflight and optional shared-FFmpeg AC-3 fixture generation/decoding. Configure/build and CTest 2/2 passed. See [offline validation report](MACOS-M0-OFFLINE-REPORT.md) for dependency versions, commands, artifacts and remaining hardware gate. Earlier discovery-only results below are retained as the initial milestone record.

## Implemented

- macOS CMake branch with AC3DTSBridgeProbe and macos_probe_tests; Windows target definitions retained.
- Public Core Audio HAL device enumeration by UID; all output streams queried without HDMI/SPDIF name filtering.
- 48 kHz AC-3 carrier advertisement classification, physical format/rate inventory and explicit unverified DTS/receiver status.
- BlackHole UID candidate hint plus input channel/rate candidate check.
- Buffer, safety-offset and device/stream-latency diagnostics; bounded array-read retries and property error reporting.
- JSON stdout with proper escaping; unknown CLI options fail; no format setters, IO start calls, playback or driver installation.
- Reproducible build helper and macOS architecture/latency/next-validation notes.

## Actual environment

macOS 15.7.9, build 24G830; x86_64. Xcode 26.3 (17C529). Apple Clang 17.0.0 (clang-1700.6.4.2). CMake 3.31.6 installed in a temporary private Python venv at /tmp/ac3bridge-cmake-venv; Python is only a tooling bootstrap, not the application implementation. Runtime is native C++20 + system CoreAudio/CoreFoundation frameworks. No Qt or FFmpeg was installed or linked for this discovery milestone.

## Verification

Executed configure, build and CTest using `/tmp/ac3bridge-cmake-venv/bin/cmake` / `ctest` and `build/macos-m0`. Configure PASS, build PASS, CTest 1/1 PASS. Final source also passed a direct Apple Clang build with -Wall -Wextra -Wpedantic -Werror; CMake builds use -Wall -Wextra -Wpedantic. Contract cases reject PCM/raw AC-3 and wrong rates, accept a 48 kHz IEC carrier candidate and check quote/control/UTF-8 JSON handling. The probe was executed against real Core Audio and its JSON parsed successfully.

Generated files (ignored build directory): AC3DTSBridgeProbe, macos_probe_tests, libbridge_macos_probe.a, CMake/CTest build files and device-probe.json. No installer or full application bundle is produced.

## Actual device observations

- Built-in microphone: 2 input channels, 44.1 kHz.
- Built-in output: 2 output channels, 44.1 kHz, PCM formats only.
- BlackHole 2ch: 2 input/output channels, 48 kHz; insufficient for independent six-channel capture.
- Current device buffers: 512 frames. These are reported values only; no buffer was changed.
- No 48 kHz compressed AC-3 carrier candidate appeared; no device property errors were reported in this run.

This describes the current enumeration, not a conclusion that the hardware can never support digital output. HDMI/optical availability can change with connections and device state. No receiver model is required for enumeration or development.

## Pending acceptance

HDMI actual compressed output, S/PDIF actual compressed output, receiver decode, complete ASBD/carrier validation, BlackHole multichannel capture, six-channel mapping, GUI migration, realtime AC-3/DTS encoding and end-to-end latency measurement have not been implemented/verified. Temporary offline playback testing is not attempted against the currently PCM-only inventory. M0 is not declared fully accepted.

Next step stays within M0: make a compressed-capable output visible to Core Audio, inspect its full format descriptors, then implement the guarded offline AC-3 transport test with exact UID selection and state restoration. HDMI and S/PDIF get independent results. Full realtime BlackHole capture starts only after that transport gate. Keep both codec goals but do not claim <=10 ms latency.
