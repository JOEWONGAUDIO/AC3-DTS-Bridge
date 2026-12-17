# macOS M0 — guarded offline output implementation

Date: 2026-10-22. **Implementation compiled and automated tests passed; successful physical playback and format restoration remain unverified.** No M1 capture work or DTS implementation started. Windows work remains paused.

## Delivered

- `AC3DTSBridgeOutputTest`: explicit `--output-uid ... --fixture ... --play` command.
- Verified fixture library extracted from CLI so output uses the same structural/decoded six-speaker validation, and generates encoded silence before acquiring a device.
- Exact UID/stream identity, ownership, alive/in-use/access/buffer checks; paired physical + virtual compressed carrier selection with no PCM fallback.
- Snapshots of original physical/virtual ASBDs and device nominal rate. Checked hog-mode acquisition/release (HAL writes toggle ownership rather than obeying the supplied PID).
- Format set/confirmation, device/clock/format listeners, IOProc creation/start, bounded control waits, SIGINT/SIGTERM cancellation and explicit cleanup error reporting.
- Preallocated carrier cursor handles arbitrary callback boundaries, word byte-order conversion and continued encoded silence. IO callback performs no encoding, file IO, property queries, allocation, logging or blocking synchronization.
- Transaction controller marks attempted mutations before calling a backend and unwinds partial failures. Stop/detach precede restoration; physical, nominal-rate and virtual restoration are attempted in order, followed by a final complete snapshot comparison. Restoration refuses a replacement device/stream or missing ownership.
- If IO cannot be detached, the tool does not change formats beneath the callback. Its owned context remains allocated until process termination; the tool returns a critical cleanup error. Failed listener removal also retains its callback context. This limited diagnostic policy must be redesigned for a long-running service.
- Probe diagnostics now expose current physical/virtual ASBDs and available virtual formats in addition to physical formats.

The experimental backend currently requires one output stream and identical compressed physical/virtual profiles. A device accepting only integer PCM virtual buffers is deliberately unsupported until bit-preservation can be validated. This is not a claim of support for every digital output driver.

## Actual verification

Environment: macOS 15.7.9 (24G830), x86_64. Toolchain/dependency versions remain the previously recorded Xcode 26.3 / Apple Clang 17, CMake 3.31.6 and minimal LGPL shared FFmpeg 7.1.2 SDK. No new external dependency was added.

Commands executed:

```sh
/tmp/ac3bridge-cmake-venv/bin/cmake -S . -B build/macos-m0 \
  -DBRIDGE_BUILD_OFFLINE_FIXTURE=ON -DFFMPEG_ROOT=/tmp/ac3bridge-ffmpeg-work/sdk
/tmp/ac3bridge-cmake-venv/bin/cmake --build build/macos-m0 -j 4
/tmp/ac3bridge-cmake-venv/bin/ctest --test-dir build/macos-m0 \
  --output-on-failure --output-junit output-validation-results.xml
```

Configure/build PASS. **CTest 3/3 PASS**: probe contract, output lifecycle/carrier contract, offline AC-3 fixture. Final native output/fixture sources also passed `clang++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -fsyntax-only` with project and installed SDK include directories.

A separate clean `build/macos-probe-only` configuration with `BRIDGE_BUILD_OFFLINE_FIXTURE=OFF` configured/built successfully and passed its two native tests, confirming that probe/output code does not require FFmpeg to compile. The final full build passed after the additional ownership/final-snapshot and error-buffer-clearing checks.

Failure injection tests cover partial ownership, partial format change, partial IO registration/start, running failure, stop/detach/restore/release failure and rollback order. Failure to detach prevents restoration/release. Carrier tests check non-burst-sized IO buffers, crossing source boundaries, byte-order changes, invalid buffer sizes and silence continuation. These tests model lifecycle behavior; they are not driver emulation or successful hardware playback evidence.

Actual CLI tests:

- Valid fixture + current BlackHole 2ch UID + --play: refused with exit 1, no accepted compressed carrier.
- Missing exact UID + valid fixture + --play: refused with exit 1, no device substitution.
- Missing --play, unknown argument and missing fixture: exit 2.
- Real probe JSON before/after refused output tests matched, including physical and virtual formats and device rate/buffer properties. No format setter or audio start was reached in those rejected paths.
- `otool -L` confirms CoreAudio/CoreFoundation and FFmpeg shared libavcodec.61, libavformat.61, libavutil.59 imports. No FFmpeg static library is linked.

Build artifacts: AC3DTSBridgeOutputTest, AC3DTSBridgeFixture, AC3DTSBridgeProbe, macos_output_tests, macos_probe_tests, native/static application helper libraries and CTest XML under ignored build directories. Shared FFmpeg runtime remains in the existing local temporary SDK.

## Issues corrected during development

The fixture CLI/library split initially left its burst-size constant private to the former translation unit; this caused a compile failure and was corrected with a shared header constant. The final build/tests passed. Carrier profile validation was tightened to reject float/aligned-high layouts. Final restoration re-reads all original formats/rate so an implicit secondary format change cannot be reported as restoration success.

## Hardware acceptance still pending

No compatible compressed carrier appeared in the actual current inventory. Thus no real hog-mode acquisition, format change, IO callback delivery, signal interruption during playback, timeout during real IO, disconnect during real IO or physical restoration success was exercised. Mock success must not be represented as hardware success.

Next M0 acceptance requires an attached output exposing the conservative compressed physical/virtual profile. Run the explicit offline command for HDMI and S/PDIF separately, observe receiver decoding and physical speakers, and record restoration after success/interruption/disconnection. A successful exit only means byte submission and cleanup; software cannot certify receiver decoding.

The offline test includes 8 silence bursts before and 32 after its 48-burst fixture (2.816 seconds total). This is receiver-lock/drain test padding, not measured realtime latency. <=10 ms end-to-end is not promised. BlackHole is still 2ch; no full realtime 5.1 capture/encode chain is implemented. M0 remains incomplete at its hardware validation gate.
