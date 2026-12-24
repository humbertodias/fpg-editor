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
full_revision=$(git -C "$src" rev-parse "$commit^{commit}")
revision=$(git -C "$src" rev-parse --short "$commit")
out="$PWD/build-tools/bennu-$platform"
mkdir -p "$out"
case "$platform" in
  windows|linux)
    # BennuGD64 pins its tool versions in versions.env and passes them as
    # build args. Pass each ARG the Dockerfile declares that the file sets.
    dockerfile="$work/ports/$platform/Dockerfile"
    build_args=()
    if [[ -f "$work/versions.env" ]]; then
      while IFS= read -r name; do
        value=$(sed -n "s/^$name=//p" "$work/versions.env" | head -n 1)
        if [[ -n "$value" ]]; then build_args+=(--build-arg "$name=$value"); fi
      done < <(sed -n 's/^ARG[[:space:]]\{1,\}\([A-Za-z_][A-Za-z0-9_]*\).*/\1/p' "$dockerfile" | sort -u)
    fi
    docker build ${build_args[@]+"${build_args[@]}"} -t "editor-$platform" -f "$dockerfile" "$work/ports"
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
options=(-DBENNUGD_BUILD_DAP=ON -DBENNUGD_ENABLE_DEBUGGER=ON -DBENNUGD_ENABLE_EMBEDDED_PLAYER=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
if [[ -d deps ]]; then
  for name in sdl3 sdl3_mixer zlib libpng; do
    upper=$(echo "$name" | tr '[:lower:]' '[:upper:]')
    options+=("-DFETCHCONTENT_SOURCE_DIR_$upper=$PWD/deps/$name-src")
  done
fi
cmake --preset "$preset" "${options[@]}" -B build -DBENNUGD_VERSION="$2"
cmake --build build --parallel 4
# tools/bgdi-dap is a source directory in BennuGD64. bgdi runs games;
# bgdi-debug adds --embedded and --debug for Game Preview and bgdi-dap.
cmake --install build --prefix "$PWD/build/stage"
BUILD
ext=
if [[ "$platform" == windows ]]; then ext=.exe; fi
stage=build/stage
# Replace the files instead of writing over them. macOS kills an executable
# whose signed pages change in place (same inode) after it has run.
for tool in bgdc bgdi bgdi-debug bgdi-dap; do rm -f "$out/$tool$ext"; done
cp "$stage/bgdc$ext" "$stage/bgdi$ext" "$stage/bgdi-debug$ext" "$stage/bgdi-dap$ext" "$stage/BUILD_INFO.txt" "$stage"/LICENSE* "$out/"
cp LICENSE "$out/BennuGD64-LICENSE"
for dll in "$stage"/*.dll; do
  if [[ -f "$dll" ]]; then cp "$dll" "$out/"; fi
done
printf 'div-ide runtime %s\n' "$full_revision" >> "$out/BUILD_INFO.txt"
