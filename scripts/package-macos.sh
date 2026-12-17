#!/bin/sh
# Produces a self-contained, ad-hoc signed development app (not notarized).
set -eu
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
project_dir=$(dirname -- "$script_dir")
qt_root=${BRIDGE_QT_ROOT:-/tmp/ac3bridge-qt/6.10.3/macos}
ffmpeg_root=${BRIDGE_FFMPEG_ROOT:-/tmp/ac3bridge-ffmpeg-live/sdk}
cmake_bin=${CMAKE_BIN:-/tmp/ac3bridge-cmake-venv/bin/cmake}
build_dir=${BRIDGE_BUILD_DIR:-"$project_dir/build/macos-app-release"}
dist_dir="$project_dir/dist"
app="$dist_dir/AC3-DTS Bridge.app"
"$cmake_bin" -S "$project_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release \
 -DBRIDGE_BUILD_MAC_APP=ON -DBRIDGE_BUILD_OFFLINE_FIXTURE=ON \
 -DCMAKE_PREFIX_PATH="$qt_root" -DFFMPEG_ROOT="$ffmpeg_root" -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
"$cmake_bin" --build "$build_dir" --parallel 4
# Build target test runs the configured CTest suite without assuming ctest is on PATH.
"$cmake_bin" --build "$build_dir" --target test
mkdir -p "$dist_dir"
# Never merge a deployment into an old signed bundle. Preserve the previous artifact.
if [ -d "$app" ]; then mv "$app" "$dist_dir/AC3-DTS Bridge.previous.$(date +%s).app"; fi
ditto "$build_dir/AC3DTSBridge.app" "$app"
"$qt_root/bin/macdeployqt" "$app" -qmldir="$project_dir/app/macos/qml" \
 -executable="$app/Contents/MacOS/AC3DTSBridgeEngine" -always-overwrite -verbose=1
# Qt deploys every SQL driver, including drivers with optional external DB clients.
# This app does not use external databases; retain only the self-contained SQLite plugin.
if [ -d "$app/Contents/PlugIns/sqldrivers" ]; then
 find "$app/Contents/PlugIns/sqldrivers" -type f ! -name libqsqlite.dylib -delete
fi
python3 "$project_dir/tools/tests/bundle_dependencies.py" "$app"
mkdir -p "$app/Contents/Resources/licenses"
cp "$project_dir/LICENSE" "$app/Contents/Resources/licenses/AC3-DTS-Bridge-MIT.txt"
cp "$project_dir/THIRD_PARTY_NOTICES.md" "$app/Contents/Resources/licenses/"
cp "$project_dir/third_party/licenses/"*.txt "$app/Contents/Resources/licenses/"
cp "$project_dir/docs/MACOS-SOURCE-ACCESS.md" "$app/Contents/Resources/licenses/"
cp "$project_dir/resources/macos-app-dependencies.json" "$app/Contents/Resources/licenses/"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
printf 'Development app: %s\n' "$app"
