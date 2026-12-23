# Building and deploying the editor

[Back to README](../README.md)

## Desktop

Install CMake, a C++17 compiler, Qt Widgets 6.5 or later and zlib development
files (for example `zlib1g-dev` on Debian). If CMake cannot locate zlib,
pass `-DZLIB_ROOT=<prefix>` when configuring. The Windows release workflow
uses the vcpkg package `zlib:x64-windows-static-md`. Run these
commands from the repository root.

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./build/div-ide

### Install Qt on macOS

CMake stops with `Could not find a package configuration file provided by
"Qt6"` when Qt is not installed or not on its search path. Install Qt with
Homebrew and pass its prefix:

    brew install qt
    cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"

To use the same Qt 6.12.1 kit as CI, install it with aqtinstall into
`build-tools/` as described in [Set up a new macOS
environment](#set-up-a-new-macos-environment), then pass the folder that
contains `lib/cmake/Qt6`:

    cmake -S . -B build -DCMAKE_PREFIX_PATH="$PWD/build-tools/6.12.1/macos"

If you are unsure of that folder, run `find build-tools -name Qt6Config.cmake`
and use the path two levels above `lib/cmake/Qt6`. A `build/` folder
configured before Qt was installed keeps `Qt6_DIR-NOTFOUND` in its cache. If
the error remains, add `--fresh` to the configure command or delete `build/`.

The cache also keeps the zlib paths of the SDK that was active when `build/`
was first configured. After Xcode is moved, removed or replaced by the
Command Line Tools, CMake reports `Imported target "ZLIB::ZLIB" includes
non-existent path` with the old SDK's `usr/include`. Check the active SDK with
`xcrun --show-sdk-path`, then reconfigure from scratch:

    cmake --fresh -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"

### BennuGD toolchain

The first desktop build automatically builds any missing BennuGD toolchain
in `build-tools/bennu-<platform>`. Run `./build/div-ide samples/catch.prg`
and use F9 for Game Preview or F5 for debugging. Later builds reuse the
compiler and interpreter. A missing executable or a change to the pinned
runtime revision triggers a new build.

Install Git and Bash for automatic builds. macOS also needs
Ninja and Xcode Command Line Tools. Linux and Windows use Docker with Linux
containers. On Windows use Git Bash. The build uses the release revision
of BennuGD64 from `build-tools/BennuGD64` or `../BennuGD64` if available.
Otherwise it fetches the pinned commit from GitHub. The first build may
also download dependencies. The build compiles an unmodified archive of that revision.

Pass `-DBENNUGD_TOOLS_DIR=/path/to/tools` to use a prebuilt set of
`bgdc`, `bgdi`, `bgdi-debug` (with both IDE modes) and `bgdi-dap` (with the div-ide DAP profile). To skip automatic downloads and compilation,
use `-DBENNUGD_AUTO_BUILD=OFF`. A standalone interpreter may lack the
Game Preview and debugger extensions. WebAssembly uses its own build below.

## Qt Widgets in the browser

On macOS, install CMake and Ninja. For BennuGD execution, also follow the [runtime setup](bennugd.md#compile-and-run-bennugd64).

### Set up a new macOS environment

Git ignores the local toolchain in `build-tools/`. The Qt 6.12.1 kit uses
Emscripten 5.0.5. With Python and Git installed, run these commands in a
fresh clone.

    mkdir -p build-tools
    cd build-tools
    python3 -m venv env
    env/bin/pip install aqtinstall==3.3.0 playwright
    env/bin/aqt install-qt mac desktop 6.12.1 clang_64 --archives qtbase
    env/bin/aqt install-qt all_os wasm 6.12.1 wasm_singlethread --archives qtbase
    git clone https://github.com/emscripten-core/emsdk.git
    ./emsdk/emsdk install 5.0.5
    ./emsdk/emsdk activate 5.0.5
    cd ..

### Build and serve

Build and serve the editor from the repository root.

    ./scripts/build-qt-web.sh
    python3 -m http.server 8175 --bind 127.0.0.1 --directory build-qt-web

Open [the editor](http://127.0.0.1:8175/editor.html).

### Browser tests

To run the Chrome tests, open a second terminal at the repository root.

    build-tools/env/bin/python tests/startup_web.py
    build-tools/env/bin/python tests/ide_web.py
    build-tools/env/bin/python tests/web_dap.py
    build-tools/env/bin/python tests/browser.py
    build-tools/env/bin/python tests/features.py
    build-tools/env/bin/python tests/menus.py

The tests use a 1000 × 760 viewport and Qt’s HTML file picker.
`browser.py` exports a PNG, imports it, saves and reopens the archive,
removes the image and compares the resulting bytes with the original.
`features.py` creates a 32-bit FPG, imports two PNGs, edits a code and a
control point, reopens the archive and checks that the animation advances.
`menus.py` checks palette edits, sorting and history.

### Deployment

To deploy the editor, publish `editor.html`, `editor.js`, `editor.wasm`,
`qtloader.js`, `qtlogo.svg` and the `bennu/` directory when available.
Serve WebAssembly files with the `application/wasm` MIME type.

## Alternative Canvas interface

With Emscripten 7.0.5 active, run the following commands. The Canvas build
uses the Emscripten zlib port, downloaded on first use. The Qt WebAssembly
kit provides its own bundled zlib.

    emcmake cmake -S . -B build-web -DWEB_CANVAS=ON
    cmake --build build-web
    python3 -m http.server 8174 --bind 127.0.0.1 --directory build-web

Open [the Canvas editor](http://127.0.0.1:8174) and click **Demo**.

## Languages

English is the default on a fresh installation. Use **Language** to switch
between English, Portuguese, Spanish, Catalan, German, Basque, Italian and Dutch
without closing the document. Desktop uses QSettings. Web builds store the
selection in localStorage for the current origin. Native file pickers use the
language of the operating system or browser.

The UTF-8 tab-separated catalog in languages/ui.tsv is embedded in Qt. Each
entry uses the English label as its key, followed by translations in the column
order of the header. The Canvas build also uses languages/canvas.tsv. Include
ui.tsv and canvas.tsv alongside the Canvas page when deploying it.

With both local servers running, verify switching and persistence with

    build-tools/env/bin/python tests/languages.py

## GitHub Pages

In **Settings → Pages → Build and deployment**, select **GitHub Actions**
as the source. The [Pages workflow](../.github/workflows/pages.yml) runs
on pushes to `main`. To publish manually, choose **Actions → Publish web
editor → Run workflow** on `main`.

The workflow builds the Qt editor, the BennuGD64 compiler and the unified
WebAssembly interpreter. It tests VM recovery and runtime exceptions in Chrome before
uploading the site. The deployment summary links to the site. Both the site root
and `editor.html` open the editor.

## Desktop releases

[Desktop release](../.github/workflows/release.yml) builds and tests all
three packages on pull requests, pushes to `main` and manual runs.
The matrix runs CTest and exercises the installed compiler, normal player
and debugger on each target OS. Only version tags publish releases. Pushing a version
tag such as `v1.0.0` publishes a GitHub release after all builds and tests
pass. Tags containing a hyphen, such as `v1.0.0-rc.1`, create prereleases.
Each release includes `SHA256SUMS` for the three downloads.

| Target | Archive | Launch after extraction |
| --- | --- | --- |
| Windows x64 | ZIP | `bin/div-ide.exe` |
| Linux x64 (Ubuntu 24.04 build) | tar.gz | `bin/div-ide` |
| macOS Apple Silicon | ZIP | `div-ide.app` |

Keep the extracted files together. Packages include Qt, examples,
documentation and the matching BennuGD64 tools. The Windows build is
unsigned. The macOS app uses an ad hoc signature and is not notarized.

### Building a package with BennuGD64

Use a trusted checkout of BennuGD64. CI pins revision
`2fed590f9c96b54eca0e4d5adea34eadcb576970`. The script reads the checkout's
committed HEAD and builds an isolated copy under `build-tools/`.
Linux and Windows builds use Docker on Linux x64 and the upstream Linux
and MinGW-w64 images. For Apple Silicon, use macOS with CMake, Ninja and
Xcode Command Line Tools. The test scripts require Python 3.9 or later.

```sh
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DPACKAGE_DESKTOP=ON \
  -DCMAKE_INSTALL_PREFIX=package
cmake --build build-release
ctest --test-dir build-release --output-on-failure
cmake --install build-release
python3 tests/desktop_tools.py package/div-ide.app/Contents/Helpers
```

For Linux or Windows replace `macos` with `linux` or `windows` in the
script argument and output directory. Build the Qt editor on the target
OS using that directory. The installed tools are in `package/bin/bennu`.
The smoke test runs the installed programs directly, including a deliberate
division by zero that must identify its source line and exit unsuccessfully.
The ordinary development build still supports external tools.
