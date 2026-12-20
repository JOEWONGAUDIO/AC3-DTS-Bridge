# Third-party notices

Phase 0 contains newly written implementation code. No virtual-ac3-encoder implementation is copied; its design is studied and its MIT license is retained verbatim in [third_party/licenses/virtual-ac3-encoder-MIT.txt](third_party/licenses/virtual-ac3-encoder-MIT.txt).

| Dependency | Source / license | Current handling |
|---|---|---|
| virtual-ac3-encoder, strepto42 ©2026 | https://github.com/strepto42/virtual-ac3-encoder — MIT | Revision 3be5ba878f9689b0257c03ff4759d19cdf552cb5; reference only |
| FFmpeg | https://ffmpeg.org/legal.html — intended LGPL-2.1-or-later build | Shared SDK supplied externally; actual build/license/configuration not yet selected |
| Qt 6 | https://www.qt.io/licensing/ — intended LGPLv3 for used modules (or user's commercial license) | Shared SDK supplied externally; exact release and module licenses must be audited |
| spdlog | https://github.com/gabime/spdlog — MIT | vcpkg dependency; include upstream license in distribution |
| doctest | https://github.com/doctest/doctest — MIT | Test-only vcpkg dependency |
| fmt (if used by selected spdlog package) | https://github.com/fmtlib/fmt — MIT | Record actual resolved dependency and license |
| SoundPusher, Daniel Vollmer | https://codeberg.org/q-p/SoundPusher — MIT | Design lineage through upstream; no copied source |
| VB-CABLE, VB-Audio | https://vb-audio.com/Cable/ — proprietary | Separate user-installed dependency; no binaries distributed |

The project license does not replace dependency licenses. No DLL package exists yet. Before distributing: lock actual versions/hashes, retain all license texts, record complete transitive dependencies, provide corresponding FFmpeg/Qt source or compliant source access and required notices, permit applicable relinking/replacement, and review LGPL obligations. CMake runtime checks cannot certify the build's license flags. No Dolby or DTS logo or official encoding-program affiliation is claimed.

## macOS M0 additions (2026-10-22)

Core Audio/CoreFoundation are platform frameworks linked from the installed Apple SDK; no framework implementation is redistributed. BlackHole is an external, separately installed runtime dependency (https://github.com/ExistentialAudio/BlackHole), with GPLv3 and upstream branding/licensing terms; no source, driver, installer or binary is copied, linked or embedded here. Review upstream terms before any future redistribution or embedding. The read-only probe needs neither FFmpeg nor Qt at runtime.

## macOS M0 offline fixture FFmpeg development build

The optional offline tool uses FFmpeg 7.1.2 from the official source archive, built as LGPL-2.1-or-later shared libraries with GPL/nonfree/version3 disabled. Exact archive hash and configuration are in resources/macos-offline-dependencies.json. The LGPL text is preserved in third_party/licenses/FFmpeg-LGPL-2.1.txt. No FFmpeg source or binary is vendored other than the license text. The SDK/source remain local ignored build or temporary artifacts. This development-only selection does not certify a production release or select a Windows runtime. Source is available at the recorded archive URL; future binary redistribution still requires the applicable license, corresponding-source/relinking provisions and transitive-license review. No DTS encoder is enabled in this fixture build.

## macOS GUI development bundle (2026-10-23)

The GUI build uses Qt 6.10.3 shared frameworks (LGPLv3), FFmpeg 7.1.2 shared avcodec/avformat/avutil (LGPL-2.1-or-later, AC-3 and DCA enabled; GPL/nonfree/version3 disabled), and spdlog 1.15.3 shared (MIT) with bundled fmt (MIT). Exact versions/configuration and source access are documented in resources/macos-app-dependencies.json and docs/MACOS-SOURCE-ACCESS.md. License texts are copied into the app bundle. No BlackHole binary is redistributed. DTS is Beta; codec availability does not certify endpoint or receiver compatibility.

## VB-CABLE virtual audio driver (2026-12-17)

VB-CABLE is proprietary donationware by VB-Audio (https://vb-audio.com/Cable/). It is **not** bundled, copied, modified or automatically installed by this project; the application only opens the official VB-CABLE download page in the user's default browser upon request. Users install the driver themselves under VB-Audio's own license terms.

## Windows native frontend (2026-12-16)

The Windows frontend is a native C++20 executable (`app/windows/native`, CMake target `AC3DTSBridge`) using Windows SDK APIs only for presentation: Win32, Direct2D, DirectWrite, DWM system backdrops/rounded corners, DirectComposition/DXGI, WIC (PNG evidence) and BCrypt (SHA-256 user key derivation). It does not use WinUI, Windows App SDK, .NET, NuGet runtime packs or Qt Quick; the old WinUI C# source folder is retained only as historical reference and is not packaged. The C++ engine retains Qt Core/Network LGPL shared, FFmpeg LGPL shared, and spdlog/fmt dependencies. The build script records actual runtime configuration and resolved vcpkg package versions, preserves their notices, and stages the MSVC redistributable DLLs under the Visual Studio redistribution terms. No Microsoft, Dolby, DTS or audio driver source/binary is vendored into the project by this native UI implementation. The application icon is generated by the project and reused across macOS and Windows.

## Windows 0.1.2 FFmpeg DTS LFE correction (2026-10-25)

The Windows runtime uses LGPL-2.1-or-later FFmpeg 7.1.2 shared libraries with the DTS LFE history correction backported from Michael Niedermayer's upstream change: https://www.mail-archive.com/ffmpeg-devel@ffmpeg.org/msg190613.html (FFmpeg PR 24513). The base source is https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz, SHA-256 089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304. The complete local change is retained in third_party/patches/ffmpeg-7.1.2-dca-lfe-history.patch and distributed in licenses/. The build script applies it reproducibly. The base version remains 7.1.2; dependency-versions.json identifies the patch separately. No gain compensation or unrelated codec modification is included in this correction.

## Windows 0.1.3 LFE analysis filter (2026-10-25)

The historical local LGPL-2.1-or-later patch `third_party/patches/ffmpeg-7.1.2-dca-flat-lfe-analysis.patch` reconstructed the analysis FIR from FFmpeg's fixed-point synthesis coefficients. It is retained for provenance and build-tree migration, but is superseded by C2 in the current Windows source build.

## Windows C2 LFE analysis filter adoption (2026-10-25)

Following user hardware testing, the Windows source build adopts the C2 coefficients from the isolated FIR experiment. `third_party/patches/ffmpeg-7.1.2-dca-c2-lfe-analysis.patch` contains the complete 512-tap coefficient table and encoder changes under LGPL-2.1-or-later, including int64 accumulation and saturated int32 conversion. Coefficients and DSP operations match the C2 test build; experiment-only global telemetry is omitted. The separate LFE history correction is retained. AC3, full-band DTS processing and RATE header fields are unchanged by the C2 patch. This local change is not represented as an upstream FFmpeg fix, nor as a guarantee against high-level clipping in every decoder. Provenance and coefficient fingerprints are recorded in `third_party/patches/dts-c2-fir.json`. The Windows FFmpeg build script applies the history and C2 patches; the historical flat FIR patch is not stacked with C2. Base FFmpeg source version, archive hash and license remain as recorded above.

## Windows DTS Core RATE/frame budget consistency (local patch)

Local LGPL-2.1-or-later patch `third_party/patches/ffmpeg-7.1.2-dca-rate-consistency.patch`, applied by `scripts/build-windows-ffmpeg.sh` after the history and C2 patches. When 32-bit alignment of the requested DTS frame budget would exceed the selected header RATE field, the frame budget is rounded down to a 32-bit boundary within the declared RATE (ETSI TS 102 114 5.4.2 allows a target rate at or above the actual rate). AC3, the DTS LFE analysis filter, channel mapping, IEC 61937 muxing and WASAPI paths are unchanged. `third_party/patches/dts-c2-fir.json` records the patch name and SHA-256, and the Windows build script requires a rebuilt FFmpeg SDK containing it. This local patch is not represented as an upstream FFmpeg fix.
