[![Publish web editor](https://github.com/humbertodias/fpg-editor-qt/actions/workflows/pages.yml/badge.svg)](https://github.com/humbertodias/fpg-editor-qt/actions/workflows/pages.yml)
[![Desktop release](https://github.com/humbertodias/fpg-editor-qt/actions/workflows/release.yml/badge.svg)](https://github.com/humbertodias/fpg-editor-qt/actions/workflows/release.yml)
[![Ask DeepWiki](https://img.shields.io/badge/Ask-DeepWiki-blue?logo=bookstack)](https://deepwiki.com/humbertodias/fpg-editor-qt)
![GitHub all releases](https://img.shields.io/github/downloads/humbertodias/fpg-editor-qt/total)

# div-ide

div-ide is a C++17 and Qt 6 port of the Lazarus FPG Editor.
Edit graphics, bitmap fonts and BennuGD programs on desktop or in the
browser with WebAssembly. Both versions share the Qt Widgets interface
and process files locally.

Both open directly in the [BennuGD workspace](doc/projects.md). Use **File → New project** to start a game,
or **File → Open files…** to edit documents in tabs. Choose
**File → Open folder as project…** to load an entire project.

## Desktop quick start

Install CMake, a C++17 compiler and Qt Widgets 6.5 or later. If CMake
cannot find Qt6, see [Install Qt on macOS](doc/build.md#install-qt-on-macos).
The first build prepares the BennuGD player and debugger automatically.
See [desktop prerequisites](doc/build.md#desktop) for Git, Bash
and the platform tools. From the repository root, run

```sh
cmake -S . -B build
cmake --build build
./build/div-ide
```

Open [samples/demo32.fpg](samples/demo32.fpg), select an image and
export it as a PNG. English is the default. Choose **Language** to switch languages immediately without closing your tabs.

## Browser quick start

Follow the [WebAssembly setup guide](doc/build.md#qt-widgets-in-the-browser)
once. Then build and serve the editor from the repository root.

```sh
./scripts/build-qt-web.sh
python3 -m http.server 8175 --bind 127.0.0.1 --directory build-qt-web
```

Open [the editor](http://127.0.0.1:8175/editor.html) in your browser.

## Documentation

| Guide | Topics |
| --- | --- |
| [Build and deployment](doc/build.md) | Desktop, WebAssembly, Canvas, tests and translations |
| [FPG archives](doc/fpg.md) | Image formats, palettes, control points and animation previews |
| [MAP editor](doc/map.md) | Pixel editing and MAP export |
| [Bitmap fonts](doc/fonts.md) | FNT and FNX glyphs, metrics and export |
| [BennuGD editor](doc/bennugd.md) | PRG editing, navigation, compiler and runtime setup |
| [BennuGD workspace](doc/projects.md) | Code and asset tabs, integrated preview, ZIP backups and session recovery |
| [Debugger](doc/debugger.md) | Breakpoints, watches, reverse stepping, session replay and [live profiling](doc/debugger.md#live-profiler) |

## License

[GNU GPL v3](LICENSE)
