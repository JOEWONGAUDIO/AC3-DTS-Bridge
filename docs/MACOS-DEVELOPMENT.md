# macOS development — M0

Windows development is paused by user direction on 2026-10-22. Existing Windows Phase 0 files/reports are retained. macOS is a newly authorized platform; prior Windows-only scope restrictions no longer apply to this work.

## Current implementation

A native C++20 `AC3DTSBridgeProbe` executable uses Core Audio HAL read-only queries to enumerate every device and output stream. It reports persistent UID/model UID, name, transport, input/output channel counts, nominal sample rate, buffer size/range, device and stream latency/safety offsets and available physical formats. Property errors are preserved as diagnostics, not silently treated as support.

`ac3Carrier48kAdvertised` means the driver advertises `kAudioFormat60958AC3` with a rate range containing 48 kHz. It is a candidate indication, **not** a receiver compatibility certification. Raw `ac-3` and stereo `lpcm` do not qualify. No device is filtered by HDMI/SPDIF naming. An optical output can have a built-in or USB transport; transport labels are informational only. DTS support stays `unverified`; an AC-3 carrier flag does not certify DTS support.

BlackHole UID/model prefixes are reported as a **candidate identity hint**, not an authenticated driver identity. `multichannelCaptureAt48kCandidate` is a channel-count/rate check on any input device, not proof of correct 5.1 routing. BlackHole 16ch is the intended separately installed source; its explicit six-channel routing/layout must be validated before capture starts. No BlackHole source, installer or binary is embedded.

The macOS CMake branch builds native discovery/output libraries and contract tests. With BRIDGE_BUILD_OFFLINE_FIXTURE enabled it also builds the shared-FFmpeg Fixture and experimental OutputTest executables. Existing Qt GUI, JSON config and Engine are Windows Phase 0 code and are intentionally not built or claimed portable on macOS yet. Future GUI work will use Application Support and persistent device UIDs rather than LOCALAPPDATA and WASAPI IDs.

## Build and run

Requires Xcode Command Line Tools / macOS SDK, C++20 compiler, CMake >=3.24 and Make. No Qt, FFmpeg, spdlog or BlackHole installation is required for the read-only probe.

```sh
cmake -S . -B build/macos-m0 -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/macos-m0 --parallel 4
ctest --test-dir build/macos-m0 --output-on-failure
build/macos-m0/AC3DTSBridgeProbe --probe > build/macos-m0/device-probe.json
```

Or run `scripts/build-macos-m0.sh`. `CMAKE_BIN` can point to a private CMake executable. Paths containing spaces are supported. Diagnostics remain in ignored build output; they contain device names and UIDs and should be reviewed before sharing. No upload occurs.

## Offline validation extension

Exact-UID preflight, optional shared-FFmpeg fixture generation/decoding and an experimental output-test path are now available; see [offline test workflow](MACOS-OFFLINE-TEST.md). Probe and Fixture remain non-playing tools; OutputTest requires --play and performs strict preflight before ownership/format changes. The probe reports full physical ASBD fields.

## Guarded output implementation

See [output test guide](MACOS-OUTPUT-TEST.md) and [implementation report](../MACOS-M0-OUTPUT-REPORT.md) for the new experimental command, exact physical/virtual profile and mocked/real refusal evidence. Successful hardware playback is still pending.

## Output validation gate

M0 hardware output validation remains pending; the guarded implementation is described in MACOS-OUTPUT-TEST.md: current host exposes no advertised compressed carrier. An output-test implementation must select an exact UID, validate the full physical ASBD/carrier structure, acquire required stream/device control, restore state on every exit and monitor device changes. It must fail closed when the driver offers only PCM. Never feed compressed bytes into an unvalidated ordinary PCM output.

Once a suitable connected output is visible, build the temporary offline AC-3/IEC output fixture and validate HDMI and S/PDIF separately. This is an M0 transport check, not the later full BlackHole-chain speaker acceptance test. Do not claim M0 fully accepted until actual receiver decode results exist. No audio settings have been modified by the current probe.

## Latency policy

AC-3 and DTS remain product goals. <=10 ms end-to-end latency is not promised. At 48 kHz, 1536-sample AC-3 frames cover 32 ms and 512-sample FFmpeg DTS frames cover about 10.67 ms. Frame duration, encoder processing time, queue age, IO buffering and receiver decode latency are different measurements. Device-reported latency properties are not an end-to-end measurement. Do not sum both frame size and corresponding carrier duration blindly into an asserted latency bound.

Future real-time design: output device clock is master, capture callback only copies complete PCM frames into preallocated SPSC storage, encoding runs outside the callback, minimum stable output queue, telemetry counters drained by a control thread, no upmix and no unexplained safety buffer. Measure first, then tune; discontinuities and underruns must be recorded.

## References

- Apple available physical formats: https://developer.apple.com/documentation/coreaudio/kaudiostreampropertyavailablephysicalformats
- Apple format identifiers: https://developer.apple.com/documentation/coreaudiotypes/audio-format-identifiers
- Local Xcode SDK: CoreAudio AudioHardwareBase.h and CoreAudioTypes CoreAudioBaseTypes.h.
- BlackHole upstream: https://github.com/ExistentialAudio/BlackHole

All new probe source is original code, using the public Apple SDK. No SoundPusher, Kodi, BlackHole or virtual-ac3-encoder implementation was copied into this macOS backend.
