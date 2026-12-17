# macOS M0 — offline AC-3 and output preflight

Date: 2026-10-22. Status: **offline tools implemented and verified; M0 hardware output acceptance remains incomplete.** Windows work remains paused.

## Changes

- Physical-format diagnostics now include the complete named ASBD fields: numeric format ID/flags, sample rate, packet bytes/frames, bytes/frame, bits/channel, carrier channel count and available rate range. Reserved ASBD storage is not serialized.
- `AC3DTSBridgeProbe --preflight <exact UID>` rejects missing/duplicate UIDs, input-only devices, incomplete properties, PCM/raw-AC3 and unsupported carrier storage. It never selects another device or changes a setting. A successful preflight means an advertised format candidate only.
- Optional `AC3DTSBridgeFixture` generates and independently parses/decodes a six-speaker AC-3/IEC 61937 fixture. It is offline test tooling, not the realtime encoder implementation.
- Added minimal shared LGPL FFmpeg build script, dependency/configuration manifest, preserved license text and reproducible test instructions.

## Actual build environment and dependency

macOS 15.7.9 x86_64; Xcode 26.3 (17C529), Apple Clang 17.0.0 (clang-1700.6.4.2), CMake 3.31.6.

FFmpeg 7.1.2 source downloaded from https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz. Archive SHA-256: `089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304`. Source archive/hash/configuration are recorded for this fixture-only development build, not selected as a production runtime.

Actual configuration (prefix replaced by local SDK path):

```text
--prefix=/tmp/ac3bridge-ffmpeg-work/sdk
--disable-all --disable-autodetect --disable-programs --disable-doc
--disable-debug --disable-network --disable-x86asm
--disable-gpl --disable-nonfree --disable-version3
--enable-shared --disable-static --enable-avcodec --enable-avformat --enable-avutil
--enable-encoder=ac3 --enable-decoder=ac3 --enable-muxer=spdif --cc=clang
```

Runtime reports `LGPL version 2.1 or later`. `otool -L` confirmed dynamic imports of libavcodec.61.dylib (61.19.101), libavformat.61.dylib (61.7.100), and libavutil.59.dylib (59.39.100), plus system C++/system libraries. No FFmpeg static archive is linked. No DTS encoder or audio-device output backend is enabled in this SDK.

## Commands executed

```sh
scripts/build-offline-ffmpeg.sh /tmp/ac3bridge-ffmpeg-work/ffmpeg-7.1.2
/tmp/ac3bridge-cmake-venv/bin/cmake -S . -B build/macos-m0 \
  -DCMAKE_BUILD_TYPE=Debug -DBRIDGE_BUILD_OFFLINE_FIXTURE=ON \
  -DFFMPEG_ROOT=/tmp/ac3bridge-ffmpeg-work/sdk
/tmp/ac3bridge-cmake-venv/bin/cmake --build build/macos-m0 -j 4
/tmp/ac3bridge-cmake-venv/bin/ctest --test-dir build/macos-m0 \
  --output-on-failure --output-junit validation-results.xml
build/macos-m0/AC3DTSBridgeFixture --generate build/macos-m0/fixture-validation-othssa4p/speakers.spdif
build/macos-m0/AC3DTSBridgeFixture --verify build/macos-m0/fixture-validation-othssa4p/speakers.spdif
build/macos-m0/AC3DTSBridgeFixture --version
otool -L build/macos-m0/AC3DTSBridgeFixture
```

## Results

- Configure/build: PASS.
- CTest: **2/2 PASS** — probe format/UID contract and offline encode/IEC/decode contract.
- Fixture file generation + separate verification: PASS; 294912 bytes, 48 bursts, 1.536 seconds, 48 kHz AC-3 640 kbps.
- Speaker sequence FL → Center → FR → SR → SL → LFE; decoded channel identities and isolated energy checked. This is logical codec mapping, not physical speaker acceptance.
- Corrupt payload-length field and nonzero burst padding: rejected by self-test.
- Invalid fixture file: rejected. Existing fixture overwrite: rejected without changing the file.
- Real BlackHole 2ch UID preflight: refused with exit 3 (no accepted compressed carrier).
- Missing/empty UID: refused with exit 1; unknown option: exit 2.
- Real device JSON parsed successfully with full ASBD fields. No compressed output candidate currently exposed.

Artifacts are in ignored build/macos-m0: probe, native tests, fixture executable, test fixture, device JSON, ffmpeg-runtime.txt and CTest XML. Source SDK/build lives under /tmp/ac3bridge-ffmpeg-work; archive/build log lives under ignored build/deps. No library binary or source tree is committed; only the LGPL text is retained.

## Issues handled

FFmpeg's Make build must use source/build paths without spaces; the helper validates this and uses a /tmp work root. The application CMake build works in the current repository path containing spaces. A preliminary syntax-only check against the raw FFmpeg source include root collided with its `version` file and the C++ `<version>` header on this filesystem; using system-header-last search for that diagnostic succeeded, and the actual application build uses the installed SDK include directory without the collision. The helper enables shared libraries only; CMake requires dylibs and actual imports were inspected. This SDK does not require pkg-config external dependency discovery.

## Remaining gate

No IOProc playback, hog-mode acquisition, physical/virtual format switching or restoration code has been enabled. Such behavior cannot be validated against the current PCM-only device inventory. The playback lifecycle/checklist is documented in docs/MACOS-OFFLINE-TEST.md; implement and validate it when a compressed-capable output is present. HDMI and S/PDIF still require separate real receiver-decode results.

BlackHole currently remains 2ch. No multichannel capture, full-chain speaker test, realtime AC-3/DTS, GUI migration or latency measurement was started. No audio device/default format was modified. <=10 ms end-to-end latency is not promised. M0 is **not** declared fully accepted and development has not moved to M1.
