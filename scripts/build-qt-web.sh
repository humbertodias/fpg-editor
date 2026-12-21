#!/bin/bash
set -e
cd "$(dirname "$0")/.."
kit="$PWD/build-tools/6.12.1"
BENNUGD_WEB_DIR="${BENNUGD_WEB_DIR:-$PWD/../BennuGD64/dist/web-wasm32-static}"
if [ -f "$BENNUGD_WEB_DIR/bgdc.wasm" ] && { [ ! -f web/bennu/node_modules/@bjorn3/browser_wasi_shim/dist/index.js ] || [ ! -f web/bennu/node_modules/@zip.js/zip.js/index.min.js ]; }; then
  npm ci --ignore-scripts --no-audit --no-fund --prefix web/bennu
fi
source "$PWD/build-tools/emsdk/emsdk_env.sh"
# Qt 6.12 parses the first quoted path literally, including the SDK's $CFGDIR.
# Give CMake a local view using a relative path, leaving the SDK intact.
export EM_CONFIG="$EMSDK/.emscripten"
mkdir -p build-tools/qt-sdk
ln -sfn "$EMSDK/upstream" build-tools/qt-sdk/upstream
export EMSDK="$PWD/build-tools/qt-sdk"
echo "EMSCRIPTEN_ROOT = 'upstream/emscripten'" > "$EMSDK/.emscripten"
sh "$kit/wasm_singlethread/bin/qt-cmake" -S . -B build-qt-web -G Ninja \
  -DBENNUGD_WEB_DIR="$BENNUGD_WEB_DIR" -DQT_HOST_PATH="${QT_HOST_PATH:-$kit/macos}" -DCMAKE_BUILD_TYPE=Release
cmake --build build-qt-web -j4
