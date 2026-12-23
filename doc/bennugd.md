# BennuGD PRG editor

[Back to README](../README.md)

Use **File → New → PRG** or **File → New → INC**, or select **File → Open files…** to load existing
sources alongside graphics and font tabs. Try `samples/FPGsTester.prg`
from the original Lazarus project.

- Use the **File** menu to open additional tabs, create, save and save as.
  Drag tabs to reorder them. An asterisk marks modified files. Closing a
  modified tab or the editor asks before discarding changes.
- Desktop saves use QSaveFile. On the web **Save** writes project tabs to IndexedDB.
  For standalone tabs it requests a download, and
  Save as prompts for its name. The browser does not confirm completion to
  Qt, so edited tabs keep their asterisk. Verify your downloads before
  closing the tab or reloading the web page.
- Open as defaults to Auto (valid UTF-8, otherwise CP850). Select the input
  encoding before opening legacy files. Encoding controls the active tab's
  output. UTF-8, CP850, ISO-8859-1 and ISO-8859-15 are supported. Saving stops
  if characters cannot be represented. UTF-8 BOMs and uniform LF, CRLF or CR
  endings are preserved. Mixed endings are normalized, preferring CRLF then CR.
  Input is limited to 16 MiB per file. Binary files containing NUL are rejected.
- Syntax highlighting uses the reserved words, locals, constants and function
  names from usynprghl.pas, ubennugdwords.pas and ubennugddocs.inc.
  Use **Complete** for identifier suggestions. Comment toggling applies to
  selected lines. Pressing Enter carries over the indentation.
- Find and replace operate on literal text in the current tab, with optional
  case and whole-word matching. Previous and Next wrap at the ends. Replace
  all is a single undo step. Escape dismisses the search panel.
- Right-click a tab to close it, the other tabs, the tabs to its right, every
  saved tab or all tabs. **File → Close all tabs** closes every document. One
  confirmation lists all the unsaved documents that would be closed; Cancel
  keeps every tab open.

| Command | Shortcut |
| --- | --- |
| New, open, save, save as | Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S |
| Find, replace | Ctrl+F, Ctrl+H |
| Next, previous | F3, Shift+F3 |
| Comment, complete | Ctrl+/, Ctrl+Space |
| Close tab | Ctrl+W |
| Go to definition | F12 or Ctrl+click |
| Back | Alt+Left |
| Symbols | Ctrl+Shift+P |
| Find in project | Ctrl+Shift+F |
| Find references | Shift+F12 |
| Rename symbol | F2 |

Qt uses platform shortcuts, including Command on macOS. Browsers can reserve
shortcuts. Use menu commands and tab close controls in those cases.

Native CTest covers highlighting, encoding round trips, indentation, comments,
search and undo. For Chrome with the Qt WebAssembly server on port 8175, run

    build-tools/env/bin/python tests/prg.py
    build-tools/env/bin/python tests/prg_save_as.py

## Navigation and refactoring

Open the **Code** menu or right-click the source editor. In a
browser project the index includes readable PRG and INC files, including
closed files. Unsaved text in open project tabs takes precedence. Desktop
and standalone editing use open source tabs. Save modified desktop tabs
before compiling or closing the editor.

- **Symbols** lists programs, processes and functions with file and line
  numbers. Type to filter and press Enter or double-click a result to jump.
- **Go to definition** follows an identifier or a quoted include path.
  **Back** returns to the previous source position.
- **Find in project** searches literal text without regard to case, including
  comments and strings. It starts with the selection. Each result list
  displays up to 2,000 matches.
- **Find references** lists the declaration and matching identifier uses.
  **Rename symbol** shows the reference count and changes the definition
  and its uses together. The editor checks for conflicting names and
  encoding errors first. Undo operates separately in each open tab.
- **Complete** prioritizes parameters and local declarations in the current
  routine, followed by project symbols and the built-in vocabulary. Inside
  a quoted include or media loader argument, it suggests matching paths.

The index recognizes common BennuGD declarations and block scopes. It
does not expand macros or evaluate conditional compilation. Member access
through a dot is excluded from symbol renames. Review references before
renaming, especially in projects with conditional or generated declarations.

Try **Project → Open folder as project…** with `samples/navigation`. Place the cursor on
`show_score` in the main program and press F12 to visit its declaration in
`src/tasks.inc`. F9 prints 42. With Chrome and port 8175, run
`build-tools/env/bin/python tests/navigation.py` to exercise this workflow.

## Compile and run BennuGD64

Open `samples/hello.prg` and press **Run** (F9). The console should show
`Hello from BennuGD!` and exit code 0. **Compile** (Ctrl+F9) builds only.
Run compiles the selected main program or the active standalone source. **Save DCB** exports the last
successful build. **Stop** interrupts compilation or execution. Double-click
a diagnostic to visit its line in an open tab.

Desktop packages include `bgdc`, `bgdi`, `bgdi-debug` and `bgdi-dap`. `bgdi`
runs games without the IDE integrations, so Run uses `bgdi-debug --embedded`.
Debug compiles with `bgdc -g` and launches the DCB through `bgdi-dap`, which
starts `bgdi-debug`. Both modes share the Game Preview buffer. The editor looks
for `bgdi-debug` and the adapter next to the selected interpreter first, then
in the bundled tools and PATH.
The editor prefers its bundled tools. Use **Tools** to override the compiler
or interpreter with an absolute path. If the selected interpreter
lacks preview support, the editor tries the bundled player and reports the
choice in the console. A standalone installation of BennuGD may lack this
feature. [Build the matching runtime](build.md#desktop) for local development. See the [project workspace](projects.md) for preview support and how to select the working directory. Unsaved new files use a temporary folder.
Run trusted programs only. Desktop programs have your local permissions.
The default desktop build includes CTest integration tests for the player and debugger.

For Qt WebAssembly, set `BENNUGD_WEB_DIR` to a BennuGD64 web-wasm32-static
distribution containing bgdc.wasm, bgdi.js, bgdi.wasm, bgdi.data, bgdi-debug.js,
bgdi-debug.wasm, bgdi-debug.data and BUILD_INFO.txt.
The default is `../BennuGD64/dist/web-wasm32-static`. Without bgdc.wasm
the build keeps the source editor and omits the execution controls.
Run `scripts/build-qt-web.sh` with npm installed. It installs the locked
WASI shim and zip.js locally and stages the runtime in `build-qt-web/bennu/`.
Serve that directory alongside editor.html, preserving the directory structure.
Run `build-tools/env/bin/python tests/bennu.py` against port 8175.

See also [Browser projects](projects.md) and the [BennuGD debugger](debugger.md).
