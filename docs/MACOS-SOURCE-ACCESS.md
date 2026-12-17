# Dependency source access and replacement

This development build dynamically links Qt 6.10.3, FFmpeg 7.1.2 and spdlog 1.15.3. No vendor audio driver is included. All project source remains in the surrounding AC3-DTS Bridge workspace under MIT. The new macOS implementation does not copy upstream encoder/driver implementation code.

Exact upstream source:

- Qt 6.10.3 source modules: https://download.qt.io/archive/qt/6.10/6.10.3/submodules/ (qtbase, qtdeclarative, qtsvg and qtshadertools; Qt translations/plugins correspond to these modules). The full source distribution is available from https://download.qt.io/archive/qt/6.10/6.10.3/single/ . Used application modules are available under LGPLv3; full LGPLv3 and GPLv3 texts accompany this bundle. Qt development tools are not included as app executables.
- FFmpeg 7.1.2: https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz . Source SHA-256: 089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304. Built without GPL, nonfree or version3 components, with shared avcodec/avformat/avutil; AC-3 and DCA encoders/decoders and SPDIF muxer enabled. See resources/macos-app-dependencies.json and scripts/build-live-ffmpeg.sh in the project for exact configuration.
- spdlog 1.15.3: https://github.com/gabime/spdlog/tree/v1.15.3 (MIT), including its bundled fmt dependency and corresponding MIT license. Built shared.

Libraries are deployed in Contents/Frameworks. Users may rebuild or replace the LGPL libraries with compatible versions and inspect/modify this application for that purpose. The local bundle uses ad-hoc signing, without hardened library-validation restrictions. After modifying a local bundle, re-sign it with `codesign --force --deep --sign - 'AC3-DTS Bridge.app'` so macOS recognizes the modified resource seal. There is no restriction on reverse engineering for debugging modifications to these libraries.

This is a local development artifact, not a notarized public release or an offer of commercial support. Before redistribution, retain complete notices, corresponding source/build access and all actual transitive dependency notices. The project license does not replace dependency licenses. The app's BlackHole detection and capture use the standard device API; it does not embed or link BlackHole source/binaries.
