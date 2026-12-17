# Architecture

Current Windows 11 work (2026-12-16): `app/windows/native` owns the C++20 / Win32 / Direct2D / DirectWrite / DWM / DirectComposition presentation, settings and tray; `engine/windows/main.cpp` extends the existing Qt Core/Network + spdlog C++ engine with SID-isolated v2 named-pipe control. `platform/windows/audio_backend.*` owns WASAPI capture/loopback and exclusive IEC output. Shared `core/encoder/live_encoder.*`, `core/streaming/ring.h` and `burst_cursor.h` provide the codecs and bounded data plane. Native audio threads do not depend on the GUI or Qt event loop. The old `app/windows/AC3DTSBridge.WinUI` folder is retained only as historical reference and is no longer built or packaged; see docs/WINDOWS-NATIVE-APP.md.

macOS implementation and artifacts are retained separately. Windows settings use `windows-settings.json` schema 2 and do not overwrite historical Phase 0 configuration.

# Historical Windows Phase 0 design

## Scope and processes

Phase 0 establishes native Windows x64 C++20 / Qt 6 application boundaries. `AC3DTSBridge.exe` owns QML presentation and configuration. `AC3DTSBridgeEngine.exe` has its own process lifetime and QCoreApplication control loop. Qt is used only for control-plane JSON/IPC; future real-time audio threads must remain independent of Qt events and GUI lifetime.

Current engine only serves status. It reports STOPPED and audioAvailable=false. Start/Stop controls, tray, launch supervision and autostart are later milestones, not simulated successes. Current GUI close exits the shell; tray close behavior will be added in Phase 2.

## Future data plane (Phase 1)

CABLE Output shared WASAPI capture → preallocated SPSC ring → channel mapper/resampler → IAudioEncoder (Ac3Encoder) → separate FFmpeg spdif muxer → WASAPI exclusive digital output. Output clock is master. Capture and output own separate MMCSS threads. Allocation, file IO, synchronous formatting and blocking locks are prohibited in application real-time paths; FFmpeg internal allocations need profiling and an explicitly documented strategy.

Canonical logical layout is FL FR FC LFE SL SR. WASAPI masks and FFmpeg side/back layouts must be mapped explicitly and validated with six isolated speaker signals. Upstream prefers 5.1 back, while this product uses logical surround side labels; that distinction must not be ignored.

## Module ownership

- app/gui: QML shell. app/tray: reserved Phase 2.
- engine/capture, output, device: WASAPI and MMDevice adapters reserved Phase 1.
- engine/engine_controller: future STOPPED/STARTING/RUNNING/RECOVERING/ERROR coordinator.
- core: audio contracts, encoder abstraction and future IEC/ring/resampler/mapper components. No codec implementation yet.
- ipc: protocol version, bounded newline JSON. QLocalServer uses UserAccessOption on Windows. One status response per connection; 4096-byte bound and five-second server timeout. Fixed per-user control name; multi-session namespace and authentication need validation before start/stop commands are added.
- config: JSON defaults, schema check, exact endpoint strings, atomic save. Missing endpoints must never trigger automatic substitution. Unknown optional fields currently are not retained across saves; migration policy is pending.
- logging: async spdlog queue with rotating files, separate GUI/engine log files to avoid cross-process rotating sink contention. Future real-time telemetry uses counters/error records drained by a control thread; async spdlog alone does not guarantee allocation-free producer behavior.

## Dependency boundaries

FFmpeg is linked by import libraries and staged as DLLs only in the engine. Qt is shared. spdlog/doctest are resolved by vcpkg. No vendor installers, audio binaries, proprietary codec branding or drivers are stored. The future installer uses Inno Setup and packages license/source-access obligations alongside runtimes.

Config: `%LOCALAPPDATA%/AC3-DTS Bridge/config.json`. App log: `logs/AC3DTSBridge.log`; engine log: `logs/AC3DTSBridgeEngine.log`. Autostart flags and HKCU Run integration remain Phase 2. No startup settings are modified now.

## Recovery and silence plan

Phase 1 preserves output-clock-master timing, safeFrames=1536 and observed-minimum 64-cycle latency trimming. Later recovery uses exact stored endpoint IDs and reopens without guessing. Silence must be encoded audio in the compressed carrier, not a switch to PCM. Physical receiver support and continuity require hardware tests; format acceptance alone proves only driver-reported support.
