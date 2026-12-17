# macOS M0 offline AC-3 validation

The Probe and Fixture executables do not play audio. A subsequent experimental OutputTest executable now implements a guarded playback path; see [output testing](MACOS-OUTPUT-TEST.md). It adds complete physical-format diagnostics, exact-UID preflight and an offline fixture generator/verifier. It is not the realtime Ac3Encoder, and it does not start BlackHole capture or DTS development.

## Read-only output checks

```sh
build/macos-m0/AC3DTSBridgeProbe --probe
build/macos-m0/AC3DTSBridgeProbe --preflight 'exact-device-UID-from-probe'
```

Preflight accepts only a conservative advertised 48 kHz `cac3` IEC carrier profile: 2 interleaved carrier channels, 16 bits, 4 bytes/frame, packetization of either one carrier frame (4 bytes) or one AC-3 burst (1536 frames / 6144 bytes). It does not change formats or prove that a device can be opened or decoded by a receiver. Candidate status is distinct from support. PCM, raw AC-3, incomplete/ambiguous device properties, missing exact UID and invalid packetization fail closed. Device names are never used to select an output.

Exit codes: 0 candidate/read-only probe success, 1 missing/invalid UID or query failure, 2 invalid command, 3 no accepted carrier. The JSON lists full ASBD fields (including numeric format ID/flags), not just display FourCC and channel count.

## Build the offline fixture tool

Use a reviewed **shared LGPL FFmpeg SDK**. No binary is committed. The tested development build is recorded in resources/macos-offline-dependencies.json. It is a minimal fixture-only build; this does not select a production runtime version.

FFmpeg's own Make build requires source/build paths without spaces. Use a temporary source directory; the application's CMake build works in this repository's space-containing path.

```sh
curl -fL https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz -o /tmp/ffmpeg-7.1.2.tar.xz
# Compare SHA-256 with the recorded development archive before extraction.
shasum -a 256 /tmp/ffmpeg-7.1.2.tar.xz
tar -xf /tmp/ffmpeg-7.1.2.tar.xz -C /tmp
scripts/build-offline-ffmpeg.sh /tmp/ffmpeg-7.1.2
cmake -S . -B build/macos-m0 -DBRIDGE_BUILD_OFFLINE_FIXTURE=ON \
  -DFFMPEG_ROOT=/tmp/ac3bridge-ffmpeg-work/sdk
cmake --build build/macos-m0 --parallel 4
ctest --test-dir build/macos-m0 --output-on-failure
build/macos-m0/AC3DTSBridgeFixture --version
build/macos-m0/AC3DTSBridgeFixture --generate build/macos-m0/speakers.spdif
build/macos-m0/AC3DTSBridgeFixture --verify build/macos-m0/speakers.spdif
```

`--generate` refuses to overwrite an existing path. Delete or choose another fixture filename when repeating the command. A different SDK can be supplied through FFMPEG_ROOT; configuration requires dylibs. Runtime linkage must be inspected with `otool -L`. The generated binary relies on the supplied SDK location and is not a portable application bundle.

## Fixture contract

- 48 kHz, AC-3 640 kbps, 5.1 side layout FL FR FC LFE SL SR.
- 48 packets, 1536 samples/packet, 6144-byte IEC bursts: 294912 bytes / 1.536 seconds.
- Eight frames per speaker in order FL, Center, FR, SR, SL, LFE. Non-LFE tones 440 Hz, LFE 80 Hz; input peak 0.063 (-24 dBFS approximately).
- Verifier checks fixed length, IEC sync words, AC-3 data type, 20480-bit payload length, payload byte swapping and zero padding, then decodes the payload using FFmpeg's AC-3 decoder.
- Decoder must produce the expected sample rate, sample format, frame size, six named channel identities and packet count. Each speaker's decoded energy must dominate other channels; first frame after a transition is excluded for codec/filter history.
- Self-test rejects altered payload length and nonzero padding. This is a fixture-specific verifier, not a general SPDIF media player.

This verifies the encoded file and logical channel identities, not the physical speaker wiring or receiver latency. Nothing is sent to an audio device. Direct playback of the file as ordinary PCM is not part of this workflow.

## Remaining output transport work

After a compressed-capable output appears: select its exact UID and stream, check alive/hog/format-settable properties, save physical and virtual ASBDs, acquire ownership, request/confirm the supported format with a bounded listener-based wait, confirm callback buffer layout, then implement an allocation-free carrier callback. Stop IO before restoring virtual/physical formats and releasing ownership. A disconnect must stop the test and report any restoration failure. Never change the system default device, and never substitute another endpoint. Physical-format conversion behavior and receiver decode must be measured separately for HDMI and S/PDIF.

The subsequent experimental OutputTest command is implemented, compiled and mock-tested. Its successful hardware playback/format-restoration paths remain unverified against the current PCM-only inventory; see MACOS-OUTPUT-TEST.md for constraints and evidence.
