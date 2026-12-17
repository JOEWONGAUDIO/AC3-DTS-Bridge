# Upstream study and provenance

Source: https://github.com/strepto42/virtual-ac3-encoder
Reviewed revision: `3be5ba878f9689b0257c03ff4759d19cdf552cb5` (2026-10-07).
The checkout used for research is outside this repository (`/tmp/ac3-bridge-upstream`). No upstream implementation files are included or linked in Phase 0. The upstream MIT LICENSE is preserved verbatim under third_party/licenses.

Reviewed README.md, CLAUDE.md, NOTICE.md, engine CMake, capture/output/encoder/ring/device/config/main implementations; inspected scripts and installer assets. Upstream CLAUDE instructions describe that repository and do not govern this independent project.

| Area | Upstream behavior | Product decision |
|---|---|---|
| Capture | Shared IAudioClient, GetMixFormat, channel mask, normal capture events, optional loopback polling | VB-CABLE capture only; check both endpoints 6ch/48k before starting |
| Output | Exclusive event callback, activate before probe, extended/plain AC-3 format fallback, alignment reactivation | Keep as Golden Reference; HDMI and S/PDIF treated equally |
| AC-3 | AVChannelLayout, FLTP, avcodec_send_frame/receive_packet, 640k; 1536 samples | Adapt behind IAudioEncoder in Phase 1 |
| IEC | avformat spdif muxer, custom AVIO, 6144-byte burst | Separate codec packets from muxing |
| Ring | Power-of-two byte buffer; atomic head/tail with acquire/release; overflow drops partial bytes | Validate frame alignment and capacity before adaptation |
| Drift | Output master, safeFrames, min availability across 64 cycles; discard excess | Preserve timing baseline and measure on hardware |
| Silence | Capture writes zero PCM; output underrun encodes preallocated zero PCM | Preserve carrier; fix capture vector resize in realtime path |
| Probe | IsFormatSupported exclusive at 48k/44.1k without Initialize/Start | Non-audible capability probe; no name/form-factor exclusion |
| Enumeration | MMDevice IDs and names, mix property, SPDIF form factor; optional substring/auto SPDIF | IDs persisted; no output fallback or guessing |
| Config | key=value next to executable; CLI precedence | LocalAppData JSON with schema and atomic write |
| Startup | Startup-folder VBS supervisor; hidden console, stdout redirection | Do not copy; future HKCU Run launches GUI |
| Upmix | Defaults surround; <=2ch filter graph/FIFO with dynamic frame creation | Preserve Stereo default; upmix deferred |
| Packaging | Per-user Inno; DLLs, supervisor and PowerShell stop routine | Skeleton directory only; installer deferred to Phase 5 |

scripts/fetch-ffmpeg.ps1 selects a rolling BtbN shared LGPL asset (prefers n7.1); this is not a locked reproducible dependency. scripts/setup-autostart.ps1 stages binaries/runtime/config and writes VBS; remove-autostart removes it. Driver install/uninstall scripts touch test signing and devcon/pnputil, and are excluded. make-test-wav generates speaker fixtures useful for future tests. Installer includes a VBS restart loop, default.conf with auto-SPDIF and upmix, quickstart and a process-termination script; none is copied.

Risks found in source: silence vector can grow on capture thread; fprintf/HrStr in realtime failure paths; FFmpeg send/receive/mux may allocate internally; mux write callback reports full consumption after truncation; output errors/timeouts lack a complete recovering state; byte-ring partial writes can lose PCM frame boundaries; 5.1 back versus side layout requires explicit tests. A non-burst-multiple exclusive buffer is zero-stuffed upstream and needs receiver validation. Upstream reports working AC-3 hardware playback; this repository has no corresponding verification yet.

Planned Phase 1 reuse candidates: SpdifEncoder AC-3 and AVIO routines, RingBuffer, WasapiCapture, WasapiPassthrough, DeviceEnum and COM helpers. Every copied/adapted file must retain strepto42 attribution, reference this revision and be listed in a provenance manifest. No driver, VBS, upmix or GPL reference code is planned for import.
