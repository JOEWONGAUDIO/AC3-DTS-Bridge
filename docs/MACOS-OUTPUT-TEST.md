# macOS M0 experimental digital-output test

The native Core Audio playback path is implemented and compiled. **Successful hardware playback and real format restoration are not verified yet.** The current attached device inventory exposes PCM only. HDMI and S/PDIF remain separate pending receiver tests.

## Build

Use the same LGPL shared SDK as the offline fixture:

```sh
cmake -S . -B build/macos-m0 -DBRIDGE_BUILD_OFFLINE_FIXTURE=ON \
  -DFFMPEG_ROOT=/tmp/ac3bridge-ffmpeg-work/sdk
cmake --build build/macos-m0 --parallel 4
ctest --test-dir build/macos-m0 --output-on-failure
```

Without that option, the probe/output libraries and native tests build without FFmpeg; the two fixture-dependent command-line tools are omitted.

## Explicit playback command

```sh
build/macos-m0/AC3DTSBridgeProbe --probe
# Create a new fixture if one does not already exist:
build/macos-m0/AC3DTSBridgeFixture --generate build/macos-m0/speakers.spdif
# Select the exact UID from diagnostics, never a friendly-name substring:
build/macos-m0/AC3DTSBridgeOutputTest \
  --output-uid 'exact-UID' --fixture build/macos-m0/speakers.spdif --play
```

This command explicitly requests audible speaker-test tones and temporary exclusive ownership / stream format changes on the selected device. It does not change the system default output, device volume, buffer size, BlackHole installation or startup settings. `--play` is required; the tool is not launched by the GUI or during CTest.

## Current conservative supported profile

- Exactly one output stream; persistent UID must resolve uniquely and without incomplete device properties.
- Device alive, not already owned or running elsewhere, output buffer 1–8192 frames.
- An advertised 48 kHz `cac3` two-channel, 16-bit interleaved carrier, 4 bytes/frame. Packet geometry must be either 1 frame/4 bytes or 1536 frames/6144 bytes. Float, aligned-high and non-interleaved flags are rejected.
- A matching **compressed virtual format** must exist with identical ASBD fields (apart from selecting 48 kHz within the advertised range). No ordinary PCM/float virtual conversion is enabled. Some otherwise useful devices may therefore be rejected; broader device support needs measured bit-preservation evidence, not an implicit fallback.
- Physical/virtual formats and hog mode must be settable. If selecting 48 kHz changes the original device nominal rate, rate restoration must be available too.

Transport and friendly name are informational. No endpoint is excluded merely for being HDMI, DisplayPort, optical, coaxial, USB or built-in. Profile limitations are implementation limits, not declarations of receiver capability.

## Lifecycle and callback behavior

1. Read, structurally verify and decode-check the fixture before touching the device. Generate an encoded silence burst before starting IO.
2. Resolve exact UID, snapshot physical/virtual ASBDs and nominal rate, check ownership/access and paired format support.
3. Read then toggle hog mode; verify this process owns it. Core Audio ignores the supplied PID when toggling, so both acquisition and release are guarded by current-owner reads.
4. Set physical then virtual format and confirm each with a bounded polling loop (1.5 seconds). Confirm device clock is 48 kHz; register device/format listeners and create IOProc.
5. Recheck formats and start. The IOProc copies immutable preallocated carrier bytes, optionally swapping 16-bit words for a big-endian carrier. It has no property calls, encoding, allocation, logging or locks. Unexpected buffer shape, format/device notifications or disconnects abort the test.
6. Program content is 8 silent bursts, the 48-burst six-speaker fixture, then 32 silent bursts: 2.816 seconds total. This deliberate receiver-lock/drain padding belongs to the offline test and is not a claimed realtime pipeline latency. After program submission, the callback continues encoded silence until stopped.
7. Completion loop has an 8-second deadline. SIGINT/SIGTERM set a signal-safe cancellation flag; control code performs cleanup. Synchronous HAL API calls themselves are subject to OS behavior; polling deadlines do not guarantee recovery from a hung driver.
8. Stop IO, destroy IOProc, restore physical format, original nominal rate and virtual format, confirm restoration and release owned hog mode. Restoring the physical format may change the latter properties, hence this order. Exact device/stream identity is rechecked before restoration to avoid writing to a replacement device.

Every mutation is marked as attempted before the API call, so failures following partial/asynchronous changes still enter rollback. Restoration attempts continue after individual failures and are reported. If IOProc cannot be destroyed, formats and ownership are not changed underneath the callback; callback storage is retained until process termination and the command exits with a cleanup error. Failed listener removal likewise retains its context. This is a short-lived diagnostic executable, not a long-running service resource policy.

SIGKILL, process crash, power loss or disappearance of the device can prevent restoration. The tool reports cleanup failure and does not claim success. No hardware recovery guarantee has been established.

## Output and exit status

- 0: all carrier bytes submitted and cleanup succeeded. **Does not certify audible output or receiver decode.**
- 1: preparation/ownership/format/playback failure; inspect error text.
- 2: invalid arguments, fixture or pre-device file/codec error.
- 4: cleanup failure; inspect the device's current state before another test.

A successful receiver test still requires observing decoding and checking physical speakers. HDMI and S/PDIF must each be recorded independently. OutputTest intentionally bypasses BlackHole for the M0 transport check; later full-chain speaker acceptance must include BlackHole.

## Automated evidence

Native failure-injection tests model partial acquisition/configuration/IO creation/start, playback failure, cleanup failure and restoration ordering. Carrier tests cover arbitrary callback boundaries, word-endian conversion, malformed output sizes and continued encoded silence. They do not emulate a real driver or establish receiver compatibility. Real current PCM and missing-UID requests were rejected, with identical physical/virtual format inventories before and after.
