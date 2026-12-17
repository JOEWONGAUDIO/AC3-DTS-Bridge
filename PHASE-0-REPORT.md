# PHASE 0 REPORT — AC3-DTS Bridge

Date: 2026-10-07. Phase 0 source skeleton completed; **Windows compilation and runtime acceptance remain unverified**. Development stops at Phase 0.

## 1. Directory structure

```text
app/{gui,tray}
engine/{capture,output,device,engine_controller}
core/{audio,encoder,iec61937,ringbuffer,resampler,channel_mapper}
ipc/  config/  logging/  cmake/
installer/  resources/  third_party/licenses/  tests/  docs/
CMakeLists.txt  vcpkg.json  LICENSE  THIRD_PARTY_NOTICES.md
ARCHITECTURE.md  PHASE-0-REPORT.md  README.md
```

Empty future modules intentionally have .gitkeep, not fake implementations. The workspace root is the repository root; no redundant nested checkout is created.

## 2. Build environment

Required target: Windows 10/11 x64, VS2022 MSVC, Windows SDK, C++20, CMake >=3.24, Qt >=6.5 shared MSVC x64, LGPL shared FFmpeg, spdlog and doctest via vcpkg. Session host: macOS; CMake and Qt build tooling were not found on PATH. No Windows runtime, compiler or audio hardware was available. No macOS/Linux product target was developed.

## 3. Build method

Full configure/build/ctest/windeployqt commands and SDK layout are in docs/BUILD.md. Targets: AC3DTSBridge.exe, AC3DTSBridgeEngine.exe and bridge_tests. FFmpeg import libraries are engine-only, with required runtime DLLs copied after build. GUI QML is embedded by qt_add_qml_module. vcpkg resolves logging/test dependencies. Dependency versions are not locked yet.

## 4–6. Upstream modules, copied code and new code

Research revision: 3be5ba878f9689b0257c03ff4759d19cdf552cb5. docs/UPSTREAM-STUDY.md records capture, exclusive output, AC-3/spdif mux, ring, clock drift, devices/probe, config/startup/silence and installer analysis. **No upstream executable implementation was imported in Phase 0.** Upstream LICENSE is copied unchanged. All CMake, GUI, engine entry point, IPC, config/logging and encoder contract code is newly written. Future adaptation candidates are documented; no reference driver is reused.

## 7. Licenses

Project MIT license, preserved upstream MIT copyright/license, third-party notice table and redistribution gates are present. Intended dependencies are shared LGPL FFmpeg and shared Qt under appropriate module LGPL/commercial terms, MIT spdlog/doctest (and resolved fmt). Actual SDK build, corresponding source, module audit and final license bundle remain pending. VB-CABLE is excluded entirely.

## 8. Next phase plan (requires next instruction)

Phase 1 only: adapt Golden Reference AC-3 into IAudioEncoder plus separate IEC mux; implement exact-ID MMDevice enumeration/probe, VB-CABLE six-channel/48k input validation, capture, preallocated frame-safe ring, explicit channel mapping and exclusive output. Preserve output-master timing/safeFrames/trim. Add CLI endpoint/codec/bitrate flags, validate each speaker and run a real receiver for at least two hours. Do not develop DTS before the AC-3 milestone passes.

## 9. Current risks

Upstream realtime allocations/logging and FFmpeg allocator behavior need profiling. Back/side channel mapping, WASAPI alignment, exclusive-mode contention and silent carrier require hardware validation. Driver probe is not proof of receiver support. Fixed local IPC name must be checked across Windows sessions. Dependencies are externally supplied and currently unpinned. Windows compile/QML API/runtime DLL closure is unverified on this host.

## 10. Unresolved issues and validation

No Windows build/test run, no GUI visual run, no actual FFmpeg build selected, no compiled exe/installer, no live audio test. Static checks cover required directories/files, JSON parsing, CMake/module references, scope limits and no dependency binaries. Doctest source covers config endpoint-ID round trip and invalid schema/codec rejection, but is not executed here. Config persistence API exists; GUI settings editing is deferred. Tray, autostart, wizard, device recovery and speaker tests remain later phases. Engine status IPC requires launching --serve manually; GUI does not manage engine lifecycle yet.

No Windows audio settings, registry startup entries, drivers, Secure Boot or Test Mode were changed. DTS has only an unavailable GUI label and reserved config field; no DTS encoder exists. Phase 1 has not started.
