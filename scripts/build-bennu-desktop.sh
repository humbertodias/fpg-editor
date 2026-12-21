#!/usr/bin/env bash
# Use the upstream static presets twice in an isolated copy. The second
# incremental build replaces only the runtime objects used by bgdi-debug.
set -euo pipefail
cd "$(dirname "$0")/.."
src=${1:?Expected a BennuGD64 checkout}
platform=${2:?Expected linux, windows or macos}
mkdir -p build-tools
work=$(mktemp -d "$PWD/build-tools/runtime.XXXXXXXX")
git -C "$src" archive HEAD | tar -xf - -C "$work"
python3 debugger/prepare.py "$work" "$work/instrumented"
python3 scripts/desktop-player.py "$work"
if [[ -n "${BENNUGD_DEPS_DIR:-}" ]]; then
  mkdir "$work/deps"
  cp -R "$BENNUGD_DEPS_DIR"/{sdl3,sdl3_mixer,zlib,libpng}-src "$work/deps/"
fi
revision=$(git -C "$src" rev-parse --short HEAD)
out="$PWD/build-tools/bennu-$platform"
mkdir -p "$out"
case "$platform" in
  windows|linux)
    docker build -t "editor-$platform" -f "$work/ports/$platform/Dockerfile" "$work/ports"
    runner=(docker run --rm -i -v "$work:/src" -w /src "editor-$platform" bash)
    ;;
  macos)
    runner=(bash)
    ;;
  *) echo "Unsupported platform" >&2; exit 1 ;;
esac
cd "$work"
"${runner[@]}" -s -- "$platform" "$revision" <<'BUILD'
set -euo pipefail
preset=static
ext=
if [[ "$1" == windows ]]; then preset=windows-static; ext=.exe; fi
options=(-DCMAKE_POLICY_VERSION_MINIMUM=3.5)
if [[ -d deps ]]; then
  for name in sdl3 sdl3_mixer zlib libpng; do
    upper=$(echo "$name" | tr '[:lower:]' '[:upper:]')
    options+=("-DFETCHCONTENT_SOURCE_DIR_$upper=$PWD/deps/$name-src")
  done
fi
cmake --preset "$preset" "${options[@]}" -B build -DBENNUGD_VERSION="$2"
cmake --build build --parallel 4
cmake --install build --prefix "$PWD/tools"
cp instrumented/main.c core/bgdi/src/
cp instrumented/{interpreter,dcbr,strings}.c instrumented/*.h core/bgdrtm/src/
cp instrumented/mod_map.c modules/mod_map/
cp instrumented/mod_flic.c modules/mod_flic/
cp instrumented/mod_wm.c modules/mod_wm/
cp instrumented/g_pal.c modules/libgrbase/
cp instrumented/mod_grproc.c modules/mod_grproc/
cp instrumented/{mod_sound.c,devices.h} modules/mod_sound/
cp instrumented/{g_instance.c,g_frame.c,sprites.h} modules/librender/
cp instrumented/{g_grlib.c,surfaces.h} modules/libgrbase/
cp instrumented/files.c core/common/
cmake --build build --target bgdi --parallel 4
cp "build/core/bgdi/src/bgdi$ext" "tools/bgdi-debug$ext"
BUILD
cp tools/bgdc* tools/bgdi* tools/BUILD_INFO.txt tools/LICENSE* "$out/"
cp LICENSE "$out/BennuGD64-LICENSE"
for dll in tools/*.dll; do
  if [[ -f "$dll" ]]; then cp "$dll" "$out/"; fi
done
printf 'bgdi includes the optional Qt preview bridge.\nbgdi-debug includes div-ide debugger modifications.\n' >> "$out/BUILD_INFO.txt"
