#!/usr/bin/env bash
# Run inside MSYS2 with VS 2022 x64 developer environment inherited.
# FFMPEG_WINDOWS_WORK_ROOT must be an MSYS2 path without spaces.
set -euo pipefail
export VSLANG=1033
script_root=$(cd -- "$(dirname -- "$0")" && pwd)
work_root=${FFMPEG_WINDOWS_WORK_ROOT:-/tmp/ac3bridge-ffmpeg-windows}
case "$work_root" in *' '*) echo 'FFmpeg build paths must not contain spaces.' >&2; exit 2;; esac
compiler_path=$(command -v cl.exe) || { echo 'MSVC cl.exe missing; inherit an x64 developer environment.' >&2; exit 2; }
# MSYS coreutils also provides link.exe; prefer the MSVC linker without renaming system tools.
export PATH="$(dirname "$compiler_path"):$PATH"
mkdir -p "$work_root"
cd "$work_root"
archive=ffmpeg-7.1.2.tar.xz
if [ ! -f "$archive" ]; then curl -fL --retry 3 "https://ffmpeg.org/releases/$archive" -o "$archive"; fi
printf '%s  %s\n' 089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304 "$archive" | sha256sum -c -
if [ ! -d ffmpeg-7.1.2 ]; then tar -xf "$archive"; fi
patches_dir="$script_root/../third_party/patches"
normalized_dir="$work_root/normalized-patches"
mkdir -p "$normalized_dir"
# Windows Git checkouts can convert text files to CRLF. Normalize patch copies
# so git apply matches the LF line endings of the verified FFmpeg source tree.
normalize_patch() {
 local name=$1
 local dst="$normalized_dir/$name"
 sed 's/\r$//' "$patches_dir/$name" > "$dst"
 printf '%s\n' "$dst"
}
# git apply resolves diff --git paths relative to the repository root when the
# FFmpeg tree is inside a Git worktree, silently skipping files in this subdir.
# Stop repository discovery at work_root so patches apply relative to ffmpeg-7.1.2.
git_apply_ffmpeg() {
 GIT_CEILING_DIRECTORIES="$work_root" git -C ffmpeg-7.1.2 apply "$@"
}
for name in ffmpeg-7.1.2-dca-lfe-history.patch; do
 lfe_patch=$(normalize_patch "$name")
 if git_apply_ffmpeg --check "$lfe_patch" 2>/dev/null; then
  git_apply_ffmpeg "$lfe_patch"
 elif ! git_apply_ffmpeg --reverse --check "$lfe_patch" 2>/dev/null; then
  echo "Cannot apply or verify FFmpeg patch: $name" >&2; exit 2
 fi
done
# C2 replaces B-current. Support both a clean tree and an existing B build,
# and make repeated builds idempotent without silently stacking FIR patches.
c2_patch=$(normalize_patch ffmpeg-7.1.2-dca-c2-lfe-analysis.patch)
gaming_patch=$(normalize_patch ffmpeg-7.1.2-dca-p1024-gaming.patch)
if git_apply_ffmpeg --reverse --check "$gaming_patch" 2>/dev/null; then
 git_apply_ffmpeg --reverse "$gaming_patch"
fi
if ! git_apply_ffmpeg --reverse --check "$c2_patch" 2>/dev/null; then
 old_patch=$(normalize_patch ffmpeg-7.1.2-dca-flat-lfe-analysis.patch)
 if git_apply_ffmpeg --reverse --check "$old_patch" 2>/dev/null; then git_apply_ffmpeg --reverse "$old_patch"; fi
 git_apply_ffmpeg --check "$c2_patch"
 git_apply_ffmpeg "$c2_patch"
fi
rate_patch=$(normalize_patch ffmpeg-7.1.2-dca-rate-consistency.patch)
if ! git_apply_ffmpeg --reverse --check "$rate_patch" 2>/dev/null; then
 git_apply_ffmpeg --check "$rate_patch"
 git_apply_ffmpeg "$rate_patch"
fi
dcaenc=ffmpeg-7.1.2/libavcodec/dcaenc.c
if [ -z "$(sed -n '/const int chi = ch < c->fullband_channels ? c->channel_order_tab\[ch\]/p' "$dcaenc")" ] ||
   [ -z "$(sed -n '/bridge_lfe_fir_c2/p' "$dcaenc")" ] ||
   [ -z "$(sed -n '/declared_bits/p' "$dcaenc")" ] ||
   [ ! -f ffmpeg-7.1.2/libavcodec/bridge_lfe_fir_c2.h ]; then
 echo 'FFmpeg source verification failed: required DTS LFE/RATE patches are not applied.' >&2; exit 2
fi
mkdir -p build sdk
prefix=$(cd sdk && pwd)
cd build
../ffmpeg-7.1.2/configure --prefix="$prefix" --toolchain=msvc --target-os=win64 --arch=x86_64 \
 --disable-all --disable-autodetect --disable-programs --disable-doc --disable-debug --disable-network \
 --disable-x86asm --disable-gpl --disable-nonfree --disable-version3 --enable-shared --disable-static \
 --enable-avcodec --enable-avformat --enable-avutil --enable-swresample \
 --enable-encoder=ac3,dca --enable-decoder=ac3,eac3,dca --enable-muxer=spdif
# Windows rc.exe interprets a localized UTF-8 compiler banner using the ANSI
# code page. Keep the generated metadata ASCII even on Chinese MSVC installs.
sed -i 's/^#define CC_IDENT .*/#define CC_IDENT "Microsoft MSVC x64"/' config.h
make -j 4
make install
for component in avcodec avformat avutil swresample; do
 cp "lib$component/$component.lib" "$prefix/lib/"
done
mkdir -p "$prefix/share/licenses/ffmpeg"
cp ../ffmpeg-7.1.2/COPYING.LGPLv2.1 "$prefix/share/licenses/ffmpeg/"
mkdir -p "$prefix/share/bridge"
cp "$script_root/../third_party/patches/dts-c2-fir.json" "$prefix/share/bridge/"
cp "$c2_patch" "$prefix/share/licenses/ffmpeg/"
cp "$rate_patch" "$prefix/share/licenses/ffmpeg/"
cp "$lfe_patch" "$prefix/share/licenses/ffmpeg/"
sha256sum "$prefix/bin/avcodec-61.dll" | cut -d ' ' -f 1 > "$prefix/share/bridge/avcodec-61.sha256"
printf 'LGPL shared FFmpeg SDK: %s\n' "$(cygpath -m "$prefix")"
