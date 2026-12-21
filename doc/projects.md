# BennuGD workspace and projects

[Back to README](../README.md)

The Qt editor opens directly in the workspace on desktop and WebAssembly.
Use **File** for documents, **Edit** for text editing and search, and **Code**
for navigation and symbol tools. **Project** includes build and run commands.
**Debug** groups stepping, breakpoints, snapshots, sessions and inspection.
Choose **Language** to update the interface immediately. The choice is saved
for future sessions. Tabs, unsaved changes and the running game stay open.
Native file pickers use the system or browser language.

Choose **File → New project**, enter a project name and select **Create project**.
On desktop, choose a parent folder. The IDE creates a new subfolder and
refuses to overwrite an existing one. In the browser, the project is stored
locally in IndexedDB. Export a ZIP to take it to another device.

Both versions open `main.prg` at the project root, with empty `code/` and
`assets/` folders for additional sources and resources. Press **F9** to run
the greeting in Game Preview and **Stop** to end it.

Use **Maximize preview** in the Game Preview header to fill the workspace
while keeping the run controls visible. **Restore preview** brings back the
previous panel layout. When the game exits or you press **Stop**, the last
frame stays visible until the next run. You can also enlarge this still image.

Right-click a project file or folder to **Rename**, **Move** or **Delete** it.
Choose `/` to move an item to the project root. The explorer updates open tabs
and the main program path, preserving unsaved edits during moves and renames.
Choose another main program before deleting the current one or its parent.
On desktop, confirming deletion permanently removes the item from disk,
including the entire contents of a folder. In the browser, deletion affects
the local project copy.

On both platforms, moving or renaming a file or folder updates matching literal
paths in PRG and INC files, including relative includes, `load_*` calls and
direct assignments. Review paths constructed with macros or concatenation
manually. On desktop the IDE updates the saved sources and open buffers
separately. Unrelated unsaved edits stay in their tabs. If a replacement cannot
be encoded in a source file, the operation stops before the move.

Right-click a folder such as `code/` or `assets/` in the explorer.
**New file** creates a PRG, INC, FPG, MAP, FNT or FNX in that folder and opens
it in a tab. **Import files…** copies one or more files (up to 64 MiB each)
into the folder, including images, sounds and other game resources. Existing
files are skipped and reported. Close the last tab to leave the workspace
empty. Click a supported file in the explorer to reopen it.

Use **File → New** to create PRG, INC, FPG, MAP, FNT or FNX files. **Generate font**
also opens its result in a tab. **File → Open files…** accepts multiple documents (Ctrl+O or Cmd+O).
**File → Open folder as project…** opens the directory picker directly. You can
also drop files onto the workspace. An untouched starter tab closes when
the first document opens. Use **Save** for the selected document. Standalone
browser files download separately and stay outside the saved project.

The left pane
groups PRG and INC files under **Code** and resources under **Assets**.
The grouping keeps original paths intact. A folder containing both kinds of
files appears in both groups. Click a file once to open its editor or return
to its existing tab. FPG, MAP, FNT and FNX use their respective asset editors,
including gzip variants. Other browser resources remain available to the game.

Choose **Main program** and press **F9** to run it from any project tab.
The right pane shows the game above the console. Click the game for input,
drag either divider to resize the panes, and use **Stop** to end execution.
Double-click a compiler error to navigate to its source.

## Desktop

**Open files…** lists only the files you select. Saving a standalone document or
dropping files into the workspace also leaves neighboring files untouched.
Choose **Open folder** to list files and subdirectories, including empty
folders. Hidden entries and symbolic links are omitted. The main PRG opens automatically if one exists. One or more documents or a project directory can be supplied on the
command line, for example `./build/div-ide samples/catch.prg`.
**Save** writes the active file to disk. If other project tabs have unsaved
changes, compiling prompts before writing them. The main source is compiled
from a temporary copy. The project root is the working directory.

The integrated preview needs [the matching desktop runtime](build.md#desktop).
The bundled player shares a frame buffer with Qt and accepts common keyboard
and mouse controls. The buffer holds up to 4096 × 2160 pixels. Both
**Run** (F9) and **Debug / Continue** (F5) use **Game preview**. F5 pauses
at the first statement. Press F5 again to continue. Replay uses a separate
buffer until the restored state has been verified. Only run trusted desktop projects.

## Browser projects

Set up the [BennuGD web runtime](bennugd.md#compile-and-run-bennugd64) before running a project.

1. Choose **File → Open folder as project…**
   and select a project folder, for example `samples/pulse`, and confirm the browser picker.
2. Select **Main program**. The default is the root `main.prg`, or the first
   PRG in filename order. Click a PRG or INC in the tree to edit it.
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

## Project library and ZIP backups

Choose **Project → New project** for a starter with `main.prg`, or import
a folder or ZIP containing a PRG. Each import creates an independent local
copy. After reloading, select **Project → Projects**, then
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

## Explorer, editor tabs and session recovery

In the Qt WebAssembly build the explorer stays beside the open project.
Drag the divider to change its width. Click an editable file or select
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
bar before reloading. Reopen the saved project from **Project → Projects** to restore
the main program, tab order, active tab, source encodings and cursor positions.
Standalone tabs, undo history, running programs and console output are
outside the saved session. ZIP backups contain the files and entry point.

Run `node tests/workspace.mjs` to check directory moves and collisions.
With the web server on port 8175, run `build-tools/env/bin/python tests/project.py`
to check folder import, compilation, graphics and audio. Run
`build-tools/env/bin/python tests/library.py` for IndexedDB, ZIP and resource editors.
Run `build-tools/env/bin/python tests/explorer.py` for file operations and cursor recovery.


## Classic archive mode

To start with the standalone archive editor, use `./build/div-ide --classic`
on desktop or append `?classic=1` to the Qt WebAssembly URL. The default
workspace opens archives and other documents in the same tab strip.
