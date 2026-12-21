# Browser projects

[Back to README](../README.md)

Set up the [BennuGD web runtime](bennugd.md#compile-and-run-bennugd64) before running a project.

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

## Project library and ZIP backups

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

## Explorer, editor tabs and session recovery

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
