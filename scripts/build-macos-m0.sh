#!/bin/sh
# Read-only probe build; does not install drivers or change audio devices.
set -eu
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
project_dir=$(dirname -- "$script_dir")
cmake_bin=${CMAKE_BIN:-cmake}
build_dir=${BRIDGE_BUILD_DIR:-"$project_dir/build/macos-m0"}
"$cmake_bin" -S "$project_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
"$cmake_bin" --build "$build_dir" --parallel 4
"$cmake_bin" --build "$build_dir" --target test
"$build_dir/AC3DTSBridgeProbe" --probe > "$build_dir/device-probe.json"
printf 'Device diagnostics: %s\n' "$build_dir/device-probe.json"
