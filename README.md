# FPG Editor Qt

FPG Editor Qt is a progressive port of the Lazarus FPG Editor to C++17
and Qt Widgets. Desktop and WebAssembly builds share the interface in
`src/main.cpp` and the core in `src/fpg.cpp`. The alternative Canvas interface
uses the same core through `web/api.cpp`. All file processing happens locally.
See [LICENSE](LICENSE) for the GNU GPL v3 license.

## Desktop

Install CMake, a C++17 compiler and Qt Widgets 6.5 or later. Run these
commands from the repository root.

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./build/editor

## Qt Widgets in the browser

On macOS, install CMake and Ninja and complete the toolchain setup below.
Build and serve the editor from the repository root.

    ./scripts/build-qt-web.sh
    python3 -m http.server 8175 --bind 127.0.0.1 --directory build-qt-web

Open [the editor](http://127.0.0.1:8175/editor.html). To run the Chrome
tests, open a second terminal at the repository root.

    build-tools/env/bin/python tests/browser.py
    build-tools/env/bin/python tests/features.py
    build-tools/env/bin/python tests/menus.py

The tests use a 1000 × 760 viewport and Qt’s HTML file picker.
`browser.py` exports a PNG, imports it, saves and reopens the archive,
removes the image and compares the resulting bytes with the original.
`features.py` creates a 32-bit FPG, imports two PNGs, edits a code and a
control point, reopens the archive and checks that the animation advances.
`menus.py` checks palette edits, sorting and history.

To deploy the editor, publish `editor.html`, `editor.js`, `editor.wasm`,
`qtloader.js`, `qtlogo.svg` and the `bennu/` directory when available.
Serve WebAssembly files with the `application/wasm` MIME type.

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

## Usage and compatibility

Open an archive from `samples/` or another uncompressed FPG. Select a
thumbnail to rename, export or remove the image. PNG imports use the first
available code from 1 to 999. Removing an image updates the in-memory
archive immediately. You can add images to an empty archive. Save a copy
before switching files or closing the editor.

| Signature | Bits | PNG import conversion |
| --- | --- | --- |
| f01 | 1 | White or transparent at a luminance threshold of 128, with byte-aligned rows |
| fpg | 8 | Nearest RGB color in the existing palette, with index 0 reserved for transparency |
| f16 | 16 | RGB565 with transparent zero |
| c16 | 16 | BGR565 with transparent magenta |
| f24 | 24 | BGR with transparent black |
| f32 | 32 | BGRA with an alpha channel |

At depths below 32 bits, pixels with alpha below 128 become transparent.
For 16-bit and 24-bit formats, the editor adjusts the green channel of
opaque pixels that match the transparency key.

Edited names use up to 31 Latin-1 bytes. Each FPG supports up to 64 MiB
and 999 images. Each image supports up to 8192 pixels per dimension and
16,777,216 pixels in total. Edits preserve existing control points and
metadata stored under code 1001.

Run `python3 tests/fixtures.py` to regenerate the six synthetic examples.
Compatibility with real archives from different Lazarus versions still
needs verification.

## Alternative Canvas interface

With Emscripten 7.0.5 active, run the following commands.

    emcmake cmake -S . -B build-web -DWEB_CANVAS=ON
    cmake --build build-web
    python3 -m http.server 8174 --bind 127.0.0.1 --directory build-web

Open [the Canvas editor](http://127.0.0.1:8174) and click **Demo**.

## Creating archives, editing properties and previewing animations in Qt

- Select the color depth next to **New FPG**. The initial 8-bit palette
  contains one transparent entry, a 216-color RGB cube and 39 shades of gray.
- **Import PNGs** accepts multiple files in the order returned by the file
  picker. Each successful import receives the lowest available code.
  If one import fails, the other images remain in the archive.
- Select an image and use **Apply code** to assign a unique code from 1 to 999.
- **+ Point** adds a control point at the center. Select its zero-based
  index and click the preview to move it, or enter X and Y coordinates
  from 0 to 65535 and click **Apply X/Y**. **Delete** removes the selected
  point and renumbers subsequent points. PNG exports omit the markers.
- **Animate** loops through the list at 1–60 frames per second. Select two
  or more images with Shift or Ctrl/Cmd to limit the sequence. **Stop**
  returns to the current image. The sequence and speed affect only the preview.
- Use **Save** before opening another archive. The alternative Canvas
  interface supports a smaller set of editing features.

## Qt interface and undo history

Qt embeds the button bitmaps in `icons/` from the original Lazarus form
`src/editors/fpg/ufpgeditor/ufrmfpgeditor.lfm`. The first toolbar contains
file and editing commands. The second switches between thumbnails, list
and details and provides import, export, removal and animation controls.
Right-click the image list to open the context menu.

**Sort** orders FPG records by code, internal filename or image name,
in ascending or descending order. Ties retain their previous order.
For imported PNGs, the internal filename uses up to eight characters plus
the `.png` extension. Sorting changes the animation order and the saved
archive while preserving image codes.

For an 8-bit FPG, choose **Edit → Edit palette** or click the palette.
Select a color in the grid or by index. RGB channels range from 0 to 63,
matching the file format. **Apply** updates all images that use the edited
indices. Index 0 remains transparent. **Cancel** discards the changes.

**Edit → Undo** and **Redo** cover sorting, palette edits, code and name
changes, control points, image removal and batch imports. Opening or
creating an FPG clears the history. Editing after undo clears the redo
stack. The editor keeps up to 50 states and drops the oldest states when
a new edit pushes history above 96 MiB. View changes stay outside the
undo history.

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

## MAP editor in Qt Widgets

Use **MAP → Open MAP** or **File → Open** to edit an uncompressed .map file.
The pixel editor opens immediately. **Apply** updates the in-memory image.
**Cancel** discards the current drawing session. Back in the main window,
adjust the name, code and control points, or edit the palette of an indexed MAP.
Use **Save** to write a copy as MAP. Save your work before opening another file.

For an image in a graphics archive, double-click the image or choose
**MAP → Edit MAP**. After applying changes, **Save** writes the full FPG.
**MAP → Export MAP** writes only the selected image. The same actions are
available from the image context menu. PNG export remains available.

- Use the pencil or eraser for freehand strokes. Drag to draw a line, triangle,
  rectangle or ellipse. **Filled** applies to closed shapes.
- Choose RGBA channels (0–255). Right-click a pixel to sample its color, or
  select the color picker. Flood fill replaces connected pixels of equal RGBA.
- Zoom ranges from 1× to 32×. The pixel grid appears at 12× and above.
- Undo and redo operate on strokes inside the dialog. Applying a drawing
  session creates one undo step in the main document.
- The editor shows RGBA while drawing. Apply converts changed pixels to the
  original depth. 8-bit MAPs use their existing palette. Unchanged pixels
  retain their original packed bytes, including duplicate palette indices.
- The supported signatures are m01, map, m16, c16, m24 and m32. The standalone
  header uses little-endian 16-bit dimensions and point count, a 32-bit code,
  a 32-byte name and, for indexed images, the palette and 576-byte gamut block.
  The single-image archive used internally reserves code 1001 for metadata.
  The same size restrictions as the FPG editor apply.

The sample MAPs are synthetic. Regenerate them with python3 tests/fixtures.py.
Native tests use Qt Test with the offscreen platform. With the Qt WebAssembly
server running on port 8175, run the Chrome test from the repository root

    build-tools/env/bin/python tests/maps.py

## FNT and FNX bitmap fonts

In Qt Widgets, **Fonts → Open font** or **File → Open** loads an uncompressed
.fnt or .fnx without replacing the active FPG/MAP. Try samples/letters.fnt or
samples/letters32.fnx. **New font** starts with 256 blank slots in FNX 32-bit.
**Generate font** rasterizes printable characters from a Qt font or a local
TTF/OTF. You can choose the size, bold, italic and character set. In the
browser, Qt's built-in fonts and fonts loaded from files are available.

- The grid uses hexadecimal row and column labels. The number field uses a
  decimal byte index from 0 to 255. ISO-8859-1 and CP850 change how the same
  slots map to characters. Empty slots show the character in gray.
- Double-click a slot or choose **Edit pixels**. Set the canvas width and height
  before drawing a new character. Use **Import PNG** to replace a bitmap.
  **Delete** removes the glyph and its metrics. Undo and redo are local to the
  font dialog.
- **Apply** commits dimensions and metrics before switching slots. Resizing
  crops or extends the bitmap on the right and bottom. X and Y offsets move
  the glyph relative to its origin. Advance X controls the next pen position.
  Advance Y contributes to the line height. A space may have an advance without
  pixels. Signed offsets are preserved.
- Type up to 128 characters in **Text preview**. **Text PNG** saves the rendered
  line at its original resolution. **Export PNG** saves the selected glyph.
- Select the target above the grid and use **Export font**. FNX supports
  1, 8, 16, 24 and 32 bits. Classic FNT is indexed 8-bit and only stores
  width, height and vertical offset. Use FNX to keep extended metrics.
  Exporting to a different depth converts a copy. Existing indexed palettes
  and gamut data are retained for indexed output. Other depths use the
  editor's default palette when exporting to 8 bits. Export does not close
  the document or confirm that the browser saved the download.

The editor accepts up to 64 MiB per font, 8192 pixels per dimension and
16,777,216 pixels across all slots. Export rebuilds the absolute offset table
in slot order. Padding and private trailing data are not retained. Font
generation is limited to basic rasterization without outlines or shadows.

Regenerate synthetic fixtures with python3 tests/font_fixtures.py. The native
fonts test checks all 36 source and target combinations. With the WebAssembly
server running on port 8175, run the following browser test

    build-tools/env/bin/python tests/fonts.py

Test generation, export and reopening with the built-in Qt font or set
TEST_TTF to a local path to exercise the TTF/OTF file picker.

    build-tools/env/bin/python tests/generate_font.py
    TEST_TTF=/path/to/font.ttf build-tools/env/bin/python tests/generate_font.py

## BennuGD PRG editor

Choose **PRG → New PRG** or **PRG → Open PRG**, or use **File → Open** with a
.prg or .inc file. The PRG window keeps the FPG/MAP document open in the
background. Try samples/FPGsTester.prg from the original Lazarus project.

- Use the PRG toolbar to open additional tabs, create, save and save as.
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
shortcuts. Use toolbar buttons and tab close controls in those cases.

Native CTest covers highlighting, encoding round trips, indentation, comments,
search and undo. For Chrome with the Qt WebAssembly server on port 8175, run

    build-tools/env/bin/python tests/prg.py
    build-tools/env/bin/python tests/prg_save_as.py

### Navigation and refactoring

Open **Code tools** on the toolbar or right-click the source editor. In a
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

Try **Project → Open folder** with `samples/navigation`. Place the cursor on
`show_score` in the main program and press F12 to visit its declaration in
`src/tasks.inc`. F9 prints 42. With Chrome and port 8175, run
`build-tools/env/bin/python tests/navigation.py` to exercise this workflow.

### Compile and run BennuGD64

Open `samples/hello.prg` and press **Run** (F9). The console should show
`Hello from BennuGD!` and exit code 0. **Compile** (Ctrl+F9) builds only.
Run always compiles the current buffer first. **Save DCB** exports the last
successful build. **Stop** interrupts compilation or execution. Double-click
a diagnostic to visit its line in an open tab.

On desktop install matching bgdc and bgdi binaries on PATH or choose their
paths under **Tools**. The editor compiles a temporary copy of the active
tab. Save included files to disk first. The working directory defaults to
the source folder. For a relative include the editor searches ancestors
for the first folder containing it. Unsaved new files use a temporary folder.
Run trusted programs only. Desktop programs have your local permissions.
CTest adds a real integration test when both tools are available at configure time.

For Qt WebAssembly, set `BENNUGD_WEB_DIR` to a BennuGD64 web-wasm32-static
distribution containing bgdc.wasm, bgdi.js, bgdi.wasm, bgdi.data and BUILD_INFO.txt.
The default is `../BennuGD64/dist/web-wasm32-static`. Without bgdc.wasm
the build keeps the source editor and omits the execution controls.
Run `scripts/build-qt-web.sh` with npm installed. It installs the locked
WASI shim and zip.js locally and stages the runtime in `build-qt-web/bennu/`.
Serve that directory alongside editor.html, preserving the directory structure.
Run `build-tools/env/bin/python tests/bennu.py` against port 8175.

### Integrated BennuGD debugger

Under **Code tools**, choose **Debug / Continue** (F5) to build with
`bgdc -g` and pause at the first executable statement. Click a line number
or use **Toggle breakpoint** (Ctrl+B, Command+B on macOS). Press F5 again
to run to the next breakpoint. **Step into** (F8) follows the next statement
executed by the scheduler, including calls and switches between processes.
**Stop** also works while paused. F9 still uses the regular runtime.

**Step over** (F10) runs to the next statement of the current instance
or a caller. **Step out** (Shift+F8) waits for a caller to resume. Both
honor breakpoints inside nested calls. If there is no live caller, stepping
out runs until a breakpoint or program exit. The runtime follows up to
128 live callers.

**Pause** (F6) requests a stop at the next source statement. The Run button
becomes Pause while debugging. In the browser the game also accepts F6.
The debugger cannot interrupt a blocking native call until it returns to
BennuGD. **Run to cursor** (Ctrl+F10, Command+F10 on macOS) starts or
continues debugging with a temporary destination at the current line.
Choose an executable statement. Other breakpoints can stop execution first.
The destination is discarded when execution stops, without changing saved
breakpoints.

Click an **Active processes** row to display that instance's stack. Click a
**Call stack** row to inspect the corresponding caller. The source follows
its last known statement when available. Variables, watches and edits use
the selected frame. The process in bold owns the actual stop. Continue and
step commands always resume from that stop.

Right-click a scalar in **Variables** and choose **Data breakpoint**, or
select it and press Alt+F9. Repeat to remove it. Marked values appear in
red. The runtime compares values at source statement boundaries, including
array elements and structure fields. A change stops at the next statement,
which can belong to another process. The console records the variable and
its owner. Intermediate writes that cancel out between statements and
changes after the last statement are invisible. Editing a value while
paused resets its baseline.

Up to 32 data breakpoints can be active in a debug session. Global values
are tracked across processes. Other values are bound to one instance and
removed when it exits. Rebuild both debug runtimes after updating the
debugger protocol.

#### Reviewing and exporting a debug session

Rebuild the optional debug runtime below to enable tracing between stops.
Use **Code tools → Execution history** (Alt+Shift+H) during a pause or
after a run. The dialog shows the current recording when opened. Search
for a file, variable or value, or select a process. Double-click an event
with a source location to visit that line. Reviewing history does not
rewind the program or change the live debugger context.

- **Execution history** lists statements, process events, pauses, console
  output and changes in sequence order. The ms column measures elapsed
  time at the editor when each event arrives, including compilation,
  pauses and transport delays. Use the sequence numbers for ordering.
- **Variable changes** shows the previous and new values at statement
  boundaries. In the complete history, **Edit value** distinguishes
  debugger edits from program changes. Changes are attributed to the
  previous observed statement, or to the owning caller on a return.
  Writes that cancel out between observations are invisible.
- **Process timeline** uses one lane per instance and event numbers on
  the horizontal axis. Blue bars show scheduling, green points mark
  creation, amber marks pauses and red marks termination. Dashed lines
  indicate trace gaps. Filtering keeps the original sequence positions.
  The table below includes observed state transitions. The chart is
  useful for understanding execution order, not measuring CPU usage.

**Export session** (Alt+Shift+E) saves the full retained history to
`<program>.debug.json` regardless of the current filters. The versioned
JSON includes the program name, UTC start, session status, exit code
when available, watches, ordered events, and stack frames and evaluated
watches at pauses. Inspect the file before sharing it. Paths, console
output, expressions and variable values can contain sensitive data.
The editor keeps just the latest debug session in memory until the
next debug run or the editor closes. A regular F9 run preserves it.

The editor keeps up to 4,096 recent events and reports older evictions
in `droppedEvents`. To keep tight loops responsive, the runtime allows
a burst of 512 trace events, replenishes up to 128 events per second
after exhaustion, and restores the burst on manual resume. The history
marks gaps and the export includes `traceGaps`. Change tracking covers
up to 1,024 scalar locations across live instances and globals, including
array elements and structure fields. The export flags saturation with
`variableLimitReached`. String comparisons use the same bounded preview
as the variables panel. Force-stopping a program can leave processes
without an end event.

#### Stepping back and replaying sessions

Rebuild the debug runtime for each target before using the live controls.
Open `samples/reverse.prg`, press F5 and use the following **Code tools**
commands while paused.

- **Step back** (Alt+F8) returns the running interpreter to the previous
  recorded statement in the executing process. F8 runs it again.
- **Snapshot** (F7) marks the current statement for restoration. **Restore
  snapshot** (Shift+F7) returns to the latest live mark. For example, mark
  line 8, step twice to line 10 and step back once. SCORE changes from 28
  to 4. Restore the mark to return ITEMS[1] to 0.
- New execution replaces the abandoned future in the live undo buffer.
  The event history keeps both paths. Breakpoint counters, elapsed time and
  console output remain chronological.

Live reversal restores the instruction pointer, operand stack, numeric
switch state and tracked numeric writes. It keeps 64 statement entries,
up to 32 distinct writes per entry and 128 stack words. Process changes,
calls, FRAME, string operations, unsupported instructions, untracked writes
and exceeding the write or stack limits clear the buffer. A mark expires
when its entry leaves the buffer. External effects such as audio and file
writes cannot be undone.

**Replay session** (Alt+Shift+R) opens a read-only copy of the current
history. **Import session** (Alt+Shift+I) opens a version 1 debug JSON file
(up to 32 MiB) in the same viewer. Neither action executes code or replaces
a live session. Use **Play** with **Reverse** on or off to advance every
300 ms, step manually, drag the slider or jump to a recorded pause or
snapshot. The two event numbers select the comparison points. **Set
baseline** copies the current position into the first field. Filter by
variable name or enable **Changes only**. Process IDs distinguish local
values belonging to different instances.

The last 64 captures retain up to 1,024 inspected values each. Pauses
also record up to 256 processes, stack frames and watches. Replay combines
snapshots with recorded changes, including changes from live reversal.
Earlier version 1 files support comparison using available changes alone.
A dash indicates an unknown or absent value. Trace gaps interrupt inference.
Exported sessions contain observations only and cannot resume a VM.

#### Managing line breakpoints and logpoints

Open **Code tools → Breakpoints** (Alt+Shift+B) to list line breakpoints,
their settings and live hit counts. Use the checkboxes to enable individual
rows, or enable or disable all rows. Select multiple rows to delete them
together. Double-click a row to navigate to the line. **At cursor** opens
the rule editor for the current line. The list includes open desktop
sources and all sources in the active web project, even closed tabs.

Choose **Edit breakpoint** (Alt+B) at an executable line to set any of
the following options.

- **Process filter** accepts comma-separated, case-insensitive names and
  numeric instance IDs, for example `MAIN, player, #65537`. Leave it blank
  to match all instances. IDs can change between runs.
- **First hit** determines the first matching visit to act on.
  **Repeat every** sets the interval. With 2 and 3, the rule fires on
  visits 2, 5, 8 and so on. Use 0 (**Once**) for a single visit.
- **Breakpoint condition** is evaluated after the process and hit filters.
  Right-click a line number or use Ctrl+Shift+B to edit only the condition.
  An invalid condition pauses execution and displays the expression.
- **Log message** turns a breakpoint into a logpoint. It writes to the
  console and automatically continues. Insert watch expressions inside
  braces, or use `{$hit}`, `{$process}` and `{$pid}`. An unavailable
  expression displays `?`. Clear the message to pause again.

Hits count visits by matching processes, including visits rejected by the
condition. They reset on each debug run or with **Reset hits**. Switching
frames or editing variables does not add hits. An explicit step, entry
pause, manual pause or data breakpoint remains visible. A temporary
run-to-cursor destination takes priority over a saved rule on that line.
Rules use runtime snapshots, so a frequently visited logpoint can slow
execution.

The gutter uses red dots for ordinary breakpoints, purple dots for
filtered breakpoints, teal squares for logpoints and gray for disabled
rules. For example, set a logpoint on line 13 of `samples/inspect.prg`
with filter `MAIN`, first hit 1, interval 2 and message
`visit {$hit} total={team[1].scores[2] + rounds}`. Continue from the
entry pause to log totals 10 and 12 without stopping in the loop.

Desktop uses QSettings keyed by file path. Keep desktop includes open and
saved. Browser projects use localStorage keyed by project folder name
and relative path, including closed sources. Standalone browser files use
their filename. Projects with identical folder names share these settings
on the same origin. Changes to breakpoints take effect on resume. Restart
debugging after source edits.

Expand arrays and structures under **Variables**. Hover over a name for
its scope. Double-click a private, public or global scalar to change the
running program, including a parameter, array element or structure field.
Enter a literal value, with no quotes for strings. Local process fields are
read-only. Pointers are omitted. Inspection is bounded to 2,048 nodes per
scope, 16 levels of nesting and 250 bytes per string preview or edit.

Use **Watches** (Alt+Shift+W) to edit one expression per line. The editor
saves expressions separately for each desktop project folder and each
browser project name. Standalone browser files use their filename. The
settings stay in the local user profile or browser origin and are excluded
from ZIP exports. Empty the list and confirm to remove the saved watches.
Results in blue update on
each pause and variable edit. A question mark indicates an unavailable
value or invalid expression. Watches and conditions use the same read-only
expression subset, with case-insensitive names, optional scope qualifiers,
field access, indexing, parentheses, double-quoted strings, numeric
arithmetic, comparisons, `!`, `&&` and `||`. Function calls and assignments
are unsupported. Expressions are limited to 512 characters.

Try `samples/inspect.prg`. Set a breakpoint on the `say` line with condition
`rounds == 2` and watch `team[1].scores[2] + rounds`. Start with F5 and
continue with F5. Change `team[1].scores[2]` from 10 to 40. The watch should
change from 12 to 42 before execution resumes.

#### Building the optional debug runtime

Use a trusted, already built static BennuGD64 Ninja tree matching the
compiler. Tested with BennuGD64 revision `fb276d7`, Apple Silicon and
Emscripten. The helper reads the original compile and link commands and
rebuilds two runtime objects in `build-tools/bennu-debug`. It leaves the
original interpreter and sources untouched. Run from the editor repository
with Python 3.9+, Ninja and Clang available.

```sh
python3 debugger/build.py ../BennuGD64/build-macos-arm64-static
source build-tools/emsdk/emsdk_env.sh
python3 debugger/build.py ../BennuGD64/build-wasm-package
scripts/build-qt-web.sh
```

Desktop looks for `bgdi-debug` on PATH, beside the executable or in
`../build-tools/bennu-debug` relative to the executable. The Qt web build
copies `bgdi-debug.js` and `bgdi-debug.wasm` when present. Rebuild after
changing the hook or upgrading BennuGD64. The helper depends on the
interpreter source layout and static build flags.

Run CTest after building the desktop runtime. For the browser, serve
`build-qt-web` on port 8175 and run
`build-tools/env/bin/python tests/debug_context.py` to check context switching,
data breakpoints, running to the cursor and pausing a loop without FRAME.
Run `build-tools/env/bin/python tests/reverse.py` to exercise live reversal,
snapshot restoration, JSON import and continued execution in Chrome.
Run `build-tools/env/bin/python tests/debug_history.py` to check statement
order, process lifetimes, variable changes and JSON downloads both during
a pause and after exit. Run `build-tools/env/bin/python tests/breakpoints.py` to exercise logpoints,
bulk changes and switching between projects.
Also run `build-tools/env/bin/python tests/debugger.py`. The test opens
`samples/navigation`, steps into a nested call, checks three stack frames
and resumes to inspect the return value at a breakpoint in an include.

### Browser projects

1. Open the PRG editor and click **Project** (Ctrl+Shift+O). Choose **Open folder**
   and select a project folder, for example `samples/pulse`, and confirm the browser picker.
2. Select **Main program**. The default is the root `main.prg`, or the first
   PRG in filename order. Double-click a PRG or INC in the tree to edit it.
3. Press **F9**. The selected program runs even when editing an include.
   Pulse displays a rotating icon and plays a short chord sequence.
   Use **Stop** to return to editing.
4. Use **Project → Projects** to import another copy or reopen a saved project.
   **Close project** returns to compiling the active tab and sibling tabs by
   filename. Switching or closing projects detaches the source tabs and
   closes the resource tabs.

The selected folder is the working directory. Paths are case-sensitive.
The editor preserves nested directories, skips dot-prefixed entries on folder import and
reserves `program.dcb` in the root. Select only files you trust the program
to read. The browser keeps files locally. Each build mounts the folder in
the compiler worker and overlays edits from project tabs. Unrelated tabs are
excluded. Each run creates a fresh in-memory filesystem for the interpreter.
The complete folder must fit in memory. Save DCB exports only bytecode.

The console warns about missing literal includes and common literal media
loads in reachable PRG/INC files. These checks cannot resolve generated names,
macros or conditional branches. The compiler and runtime determine the actual
dependencies. A diagnostic can open the corresponding source in the tree.

### Project library and ZIP backups

Choose **Project → New project** for a starter with `main.prg`, or import
a folder or ZIP containing a PRG. Each import creates an independent local
copy. After reloading, open the PRG editor and select **Project**, then
choose the saved entry by name, main file and timestamp. IndexedDB is local
to the browser profile and site origin, including its port. Clearing site
data removes these copies. Keep ZIP backups of important work.

- **New folder** and **New file** accept paths relative to the project root.
  Selecting a directory supplies its prefix. Supported new files are PRG,
  INC, FPG, MAP, FNT and FNX. New MAPs start at 64 × 64 pixels.
- **Save project** or **Save** on a project tab writes the project to
  IndexedDB. **Save as** downloads a separate source copy. The imported
  disk folder stays unchanged.
- Font saves preserve the original format. **Export font** converts a copy.
- **Export ZIP** includes current project sources, resources and empty
  directories. The archive comment records the main program. Exporting
  leaves unsaved tabs marked. Imports support up to 256 MiB of uncompressed
  data and 10,000 ZIP entries. Encrypted archives are unsupported.
- Runtime writes last for one run. Changes in unsaved tabs are lost on reload.

### Explorer, editor tabs and session recovery

In the Qt WebAssembly build the explorer stays beside the open project.
Drag the divider to change its width. Double-click an editable file or select
it and press Enter. PRG, INC, FPG, MAP, FNT and FNX share one tab strip.
Opening the same file again selects its tab. Drag tabs to reorder them.

Use the buttons below the tree or right-click a file or directory.
**Rename** keeps the extension of editable files. **Move** offers project
directories, including the root. Both operations update the paths of open
tabs and the main program. The editor also rewrites matching literal
paths in includes, load_ calls and direct assignments across project PRG
and INC files. Check dynamically built paths, macros and string concatenations
manually. Export a ZIP before large refactors to keep a project-wide backup. **Delete** asks for confirmation and removes the selected item
and its contents from the project copy. Select another main program before
deleting the current one or a folder containing it.

After 650 ms of inactivity, the editor saves project edits and session state
to IndexedDB. Finish pending actions such as **Rename** for an image name
or **Apply** for glyph metrics. Wait for **Project saved.** in the status
bar before reloading. Reopen the saved project from **Project** to restore
the main program, tab order, active tab, source encodings and cursor positions.
Standalone tabs, undo history, running programs and console output are
outside the saved session. ZIP backups contain the files and entry point.

Run `node tests/workspace.mjs` to check directory moves and collisions.
With the web server on port 8175, run `build-tools/env/bin/python tests/project.py`
to check folder import, compilation, graphics and audio. Run
`build-tools/env/bin/python tests/library.py` for IndexedDB, ZIP and resource editors.
Run `build-tools/env/bin/python tests/explorer.py` for file operations and cursor recovery.
