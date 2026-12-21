#!/usr/bin/env bash
# Build the unmodified BennuGD64 static toolchain in an isolated checkout.
set -euo pipefail
cd "$(dirname "$0")/.."
src=${1:?Expected a BennuGD64 checkout}
platform=${2:?Expected linux, windows or macos}
commit=${3:-HEAD}
mkdir -p build-tools
work=$(mktemp -d "$PWD/build-tools/runtime.XXXXXXXX")
git -C "$src" archive "$commit" | tar -xf - -C "$work"
if [[ -n "${BENNUGD_DEPS_DIR:-}" ]]; then
  mkdir "$work/deps"
  cp -R "$BENNUGD_DEPS_DIR"/{sdl3,sdl3_mixer,zlib,libpng}-src "$work/deps/"
fi
revision=$(git -C "$src" rev-parse --short "$commit")
out="$PWD/build-tools/bennu-$platform"
mkdir -p "$out"
case "$platform" in
  windows|linux)
    docker build -t "editor-$platform" -f "$work/ports/$platform/Dockerfile" "$work/ports"
    mount=$work
    if [[ "$OSTYPE" == msys* ]]; then
      mount=$(cygpath -m "$work")
      export MSYS_NO_PATHCONV=1
    fi
    runner=(docker run --rm -i -v "$mount:/src" -w /src "editor-$platform" bash)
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
if [[ "$1" == windows ]]; then preset=windows-static; fi
options=(-DBENNUGD_ENABLE_DEBUGGER=ON -DBENNUGD_ENABLE_EMBEDDED_PLAYER=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
if [[ -d deps ]]; then
  for name in sdl3 sdl3_mixer zlib libpng; do
    upper=$(echo "$name" | tr '[:lower:]' '[:upper:]')
    options+=("-DFETCHCONTENT_SOURCE_DIR_$upper=$PWD/deps/$name-src")
  done
fi
cmake --preset "$preset" "${options[@]}" -B build -DBENNUGD_VERSION="$2"
cmake --build build --parallel 4
cmake --install build --prefix "$PWD/tools"
BUILD
ext=
if [[ "$platform" == windows ]]; then ext=.exe; fi
cp "tools/bgdc$ext" "tools/bgdi$ext" tools/BUILD_INFO.txt tools/LICENSE* "$out/"
cp LICENSE "$out/BennuGD64-LICENSE"
for dll in tools/*.dll; do
  if [[ -f "$dll" ]]; then cp "$dll" "$out/"; fi
done
printf 'bgdi --embedded --debug\n' >> "$out/BUILD_INFO.txt"
