#!/usr/bin/env bash
# Run from the Qt repository root. Both source trees are read-only in Docker.
set -euo pipefail
original=$(cd "${1:-../fpg-editor}" && pwd)
test_bin=${2:-build/check_conversion}
mkdir -p build-tools
data=$(mktemp -d "$PWD/build-tools/interop.XXXXXXXX")
"$test_bin" "$data"
docker run --rm --network none -v "$PWD:/qt:ro" -v "$original:/original:ro" \
  -v "$data:/data" fpg-lazarus-qt6 bash -ec '
    export LANG=C.UTF-8
    cd /tmp
    cp /original/src/formats/uFPG/uFPG.pas ufpg.pas
    cp /original/src/editors/map/uMap/umapgraphic.pas .
    laz=$(echo /usr/lib/lazarus/*)
    cpu=$(fpc -iTP)-linux
    qt=$laz/lcl/interfaces/qt6
    fpc -dLCL -dLCLqt6 -Fu$qt -Fi$qt/qt56 -Fu$qt/qt56 -Fi$laz/lcl/include \
        -Fi$qt -Fu$qt/cbindings -Fu$qt/qt6 -Fu$laz/lcl/units/$cpu \
        -Fu$laz/components/lazutils/lib/$cpu -Fu$laz/packager/units/$cpu \
        -Fu/tmp -FU/tmp -FE/tmp /qt/tests/lazarus_fpg.pas
    timeout 30 xvfb-run -a ./lazarus_fpg /data'
"$test_bin" "$data" --verify-lazarus
echo "Interoperability files: $data"
