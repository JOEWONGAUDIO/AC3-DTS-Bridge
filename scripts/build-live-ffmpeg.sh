#!/bin/sh
# Build a LGPL shared SDK for the macOS live engine, outside tracked sources.
# Usage: scripts/build-live-ffmpeg.sh /path/to/extracted/ffmpeg-7.1.2
set -eu
[ "$#" -eq 1 ] || { echo 'Expected extracted FFmpeg source directory' >&2; exit 2; }
source_dir=$(CDPATH= cd -- "$1" && pwd)
work_root=${FFMPEG_WORK_ROOT:-/tmp/ac3bridge-ffmpeg-live}
mkdir -p "$work_root"
work_root=$(CDPATH= cd -- "$work_root" && pwd)
case "$source_dir:$work_root" in *" "*) echo 'FFmpeg make requires source/work paths without spaces; extract source under /tmp.' >&2; exit 2;; esac
build_dir="$work_root/build"
prefix="$work_root/sdk"
mkdir -p "$build_dir"
cd "$build_dir"
"$source_dir/configure" --prefix="$prefix" --disable-all --disable-autodetect \
 --disable-programs --disable-doc --disable-debug --disable-network --disable-x86asm \
 --disable-gpl --disable-nonfree --disable-version3 \
 --enable-shared --disable-static --enable-avcodec --enable-avformat --enable-avutil \
 --enable-encoder=ac3,dca --enable-decoder=ac3,dca --enable-muxer=spdif --cc=clang --extra-cflags=-mmacosx-version-min=15.0 --extra-ldflags=-mmacosx-version-min=15.0
make -j 4
make install
mkdir -p "$prefix/share/licenses/ffmpeg"
cp "$source_dir/COPYING.LGPLv2.1" "$prefix/share/licenses/ffmpeg/"
printf 'FFmpeg SDK: %s\n' "$prefix"
