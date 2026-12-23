# Integrated BennuGD debugger

[Back to README](../README.md)

See [Compile and run BennuGD64](bennugd.md#compile-and-run-bennugd64) for the compiler and interpreter prerequisites.

Under **Debug**, choose **Debug / Continue** (F5) to build with
`bgdc -g` and pause at the first executable statement. Click a line number
or use **Toggle breakpoint** (Ctrl+B, Command+B on macOS). Press F5 again
to run to the next breakpoint. **Step into** (F8) follows the next statement
executed by the scheduler, including calls and switches between processes.
**Stop** also works while paused. F9 runs the same interpreter with tracing disabled.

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

## Live profiler

Choose **Debug → Profiler** (Alt+Shift+P) and start a debug run
with F5. Continue with F5 and pause with F6 from the profiler. Closing
the window keeps the counters. Starting a new debug session resets them.
Normal F9 runs do not send telemetry.

The charts show the last 120 samples. The interpreter reports about every
500 ms while running, at debug stops and at normal termination. Short stops
can be noisy. A blocking native call can delay a sample. The debugger
excludes time waiting at the prompt and execution in a candidate VM while
it seeks a checkpoint. Reversing execution does not rewind the counters.

- **CPU** measures user and kernel time for the desktop interpreter process
  across all its threads. One busy logical core is 100%. **Resident memory**
  is the current working set in MiB. Both include runtime and debugger costs.
- **Wasm memory** is linear memory capacity in MiB, including unused space.
  The browser player reports mean frame time instead of process CPU usage,
  which is unavailable. A dash means a measurement is unavailable.
- **FPS** counts completed scheduler frames per active second.
  **VM activity** measures elapsed time in process and function execution
  as a percentage of active time. This includes synchronous module calls and
  tracing. Frame pacing and other work outside those routines can lower it.

Choose **Latest interval** to investigate a spike, or **Whole run** to find
sustained costs. The highlighted row has the highest exclusive elapsed time
for that selection. **Share** uses the sum of exclusive times in the selected
period. A high share alone does not imply high CPU usage. Compare it with
VM activity and FPS. **Self** and **Mean** use the entire run. **Latest**
shows the last interval. A run is a scheduler dispatch or a function entry,
so a process can have many runs. Functions are grouped by definition and
processes by name and ID. After 512 runtime entries, additional routines
share an **Other** row. The profiler is live and separate from session JSON.

Run `python3 tests/debug_profiler.py PATH_TO_BGDC PATH_TO_BGDI_DEBUG`
to verify nested timing, frame counts and pause exclusion. With the web
editor served on port 8175, run `build-tools/env/bin/python tests/web_profiler.py`
to exercise the charts during Catch Lights.

## Debugger layout and source navigation

While paused, drag the dividers between **Call stack**, **Active processes**
and **Variables**. The button on the left of the stepping controls shows
the file, line and selected PID. Click it to return to the paused statement
after browsing another routine. Its tooltip shows the full source path.

- Use **Code tools** on the pause toolbar to open **Profiler** or **Visual
  debugger** for the selected PID. The keyboard shortcuts still open these
  windows without changing their selection.
- In **Profile costs** or **Sprites**, activate a row with Enter or a
  double-click to open its PRG definition. **Back** (Alt+Left) returns to
  the previous cursor position. If there are multiple definitions, choose
  the intended source from the results.
- Use **Code tools** inside either window to find the same PID in the other
  window. Selecting a sprite pauses contact playback. Following a PID opens
  the Sprites tab on all layers. The current sample may omit a process
  that ended, has no renderer data or exceeded the inspection budget.
  Function totals in the profiler have no instance PID.
- Pane widths, the selected visual tab and the profiler interval are saved
  when changed. Window positions and sizes are saved when hidden. These
  preferences are shared across projects in desktop settings or browser
  local storage. Use **Code tools → Reset debugger layout** on the pause
  toolbar to restore defaults without changing watches or breakpoints.

## Runtime exceptions

During F5 debugging, a fatal interpreter error such as integer division by
zero pauses at the failing statement. The console identifies the source
file, line and PID. Double-click the diagnostic to return to that line. Inspect the stack, processes and
variables, then restore an earlier compatible snapshot with Shift+F7 or
choose **Restore VM** in a recording. The fault itself is read-only.
**Step back** (Alt+F8) at a fatal stop tries the most recent compatible
recorded pause, including its data breakpoints. This can skip multiple
statements. Successful recovery sets that pause as the restore point.
A failed attempt leaves the fault available for inspection.
Continuing from a fatal stop ends the program with a nonzero exit status.
**Stop** cancels the session. The history and JSON export retain the
exception, source location and stack even after a successful rollback.

An unexpected native interpreter crash is recorded as a failure. The
process may have already terminated before it can supply a stack.
F9 uses the normal interpreter and does not pause for inspection.

## Reviewing and exporting a debug session

Desktop releases include the instrumented runtime. For source builds,
follow the runtime instructions below to enable tracing between stops.
Use **Debug → Execution history** (Alt+Shift+H) during a pause or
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

## Stepping back and replaying sessions

Rebuild the debug runtime for each target before using the live controls.
Open `samples/reverse.prg`, press F5 and use the following **Debug**
commands while paused.

- **Step back** (Alt+F8) returns the running interpreter to the previous
  statement, including a call or return across processes. F8 runs it again.
- **Snapshot** (F7) marks the current statement for restoration. **Restore
  snapshot** (Shift+F7) returns to the latest live mark. For example, mark
  line 8, step twice to line 10 and step back once. SCORE changes from 28
  to 4. Restore the mark to return ITEMS[1] to 0.
- New execution replaces the abandoned future in the live undo buffer.
  The event history keeps both paths. Breakpoint counters, elapsed time and
  console output remain chronological.

### Restoring a VM

1. Open `samples/vm.prg`, press F5 and step into `twice` on line 7.
   The stack contains MAIN, DISPLAY and TWICE. Press F7 to pin a snapshot
   and use **Export session** (Alt+Shift+E).
2. Press F8 to return to DISPLAY. Use Alt+F8 to bring TWICE back, then
   Alt+F8 again to return to the call site. Shift+F7 restores the pin.
3. Continue to exit. Start the same program with F5 and leave it paused.
   Choose **Import session** (Alt+Shift+I), select the saved snapshot
   and click **Restore VM**. F8 returns to DISPLAY with RESULT equal to 42.
   The recorded TICK and ROLL values should match the first run.

Opening JSON only displays history. Restore requires a compatible paused
program on the same runtime and architecture. Use trusted programs and
recordings. Exported images can contain private memory, strings and input
values beyond the inspector previews. **Sessions also contain full copies of
files the program opened, including data that it never read.** Review
recordings before sharing them. Compression does not protect secrets.

### How deterministic replay works

The debugger starts a separate interpreter or hidden browser player with
the locally compiled DCB. It checks program identity, restores the original
compiler date and time, and replays the process and instruction sequence.
It records up to 32,768 entries shared by observations, frame changes,
asset checks and operation results. It checks each entry against the
current statement and call or frame field. Live input resumes at the target.
The reconstruction runs the game's own code, so use trusted projects.

- **Movement and graphics.** Replay supports ADVANCE, XADVANCE,
  GET_ANGLE, GET_DIST, MAP_INFO, MAP_CLONE, control point and center
  setters, GET_POINT, GET_REAL_POINT and RGB/RGBA component getters.
  Output pointers come from the running program. Replay checks scalar
  arguments and return values, then compares the reconstructed VM image.
  The first unsupported native call logs its name, parameter signature
  and statement number in the console and session history. The live game
  continues. Replay stops before executing that call.
- **Input and time.** Replay supplies recorded RAND, GET_TIMER, KEY,
  selected joystick queries and playback status. After the frame hooks
  run, it applies recorded changes to the ten timers, FPS, speed gauge,
  frame time, keyboard and window status, mouse coordinates, buttons
  and wheel flags. This records what the program can observe at those
  boundaries, not the entire OS event queue.
- **Embedded resources.** The JSON `bundle` field contains a compressed
  BRS1 stream. The debugger records the bytes of supported synchronous
  graphics and audio loads and read-only FOPEN (O_READ and O_ZREAD).
  Restore can reconstruct a snapshot even if those files have changed
  or disappeared. The desktop player uses a private temporary directory
  and the WebAssembly player uses its own virtual filesystem. Only local
  bytecode determines which resource to open. The archive supplies no
  extraction paths. After restore, reopening a captured path reads the
  latest archived copy. New paths still need their original resources.
  Legacy recordings without a bundle require the original files.
- **Open files.** Replaying FREAD, FGETS, FSEEK, FREWIND, FTELL, FLENGTH,
  FEOF and FCLOSE reconstructs the streams and cursors. Each open checks
  the recorded path, size and a 32-bit checksum. These checks detect
  changes but cannot authenticate an untrusted recording.
- **Graphics.** The player recreates the local graphics libraries, then
  restores the background, screen and registered map pixels row by row,
  including attached 8-bit palettes and color lookup tables. Map IDs,
  dimensions and pixel depth must agree. No GPU handles, native addresses
  or row padding are loaded.
- **Audio.** Debug stops pause active music and effect tracks. Each track
  retains its playing or paused state, remaining loops and SDL_mixer
  playback position in decoded sample frames. Restore seeks and reads the
  frame back before resuming. An unsupported seek rejects the candidate.
  This cannot recall audio already sent to the device or serialize a
  hardware output buffer. The second player may open a window or produce
  sound while re-executing the game.
- **Pending events.** The snapshot holds up to 1,024 ordered SDL events
  including keyboard, UTF-8 text and composition, mouse, touch, joystick,
  gamepad, window, display, audio-device and quit events. Text is copied
  separately (4 KiB per event including the terminator). Unknown events,
  drop payloads and user callbacks prevent a complete capture. The
  restored queue belongs to the player. Live OS input can arrive after
  the checkpoint.

A checkpoint includes global memory, every live process's local, private
and public data, process links, instruction positions, registers, operand
stacks and the string pool. The editor compares the reconstructed image
with the saved one before replacing the paused VM. It never loads executable
code or writes addresses from JSON. A mismatch or 30-second timeout leaves
the original player paused. The trace marks the switch as a gap. Snapshots store
data breakpoints by process ID, scope and variable name. Restoration
resolves them against the reconstructed program and resets their
baselines. Stepping back keeps the current rules for surviving instances.
Rules for processes that do not exist at the destination are skipped.

- Version 2 VM checkpoints include a SHA-256 checksum of the program ID,
  clock, statement, execution path, data breakpoints, readings, resource
  bundle and image. Import verifies expanded checkpoints after applying
  deltas. Restore verifies the checksum again before starting a candidate.
  This detects accidental corruption. It does not authenticate recordings.
  Legacy version 1 checkpoints still use replay comparison without a checksum.
- Small pauses capture images automatically (under 64 KiB). F7 allows
  images under 4 MiB. A separate bundle permits 64 MiB of asset records,
  96 MiB total before compression and 12 MiB compressed. Each open counts
  separately. The latest 64 captures share a 23 MiB budget for encoded
  images, bundles and input logs. Older records can still be viewed
  without restoration.
- Within one process a fast undo buffer holds 64 statements, 32 numeric
  writes per statement and 128 stack words. Outside that buffer the editor
  can reconstruct up to one million statements. For an uninterrupted stretch
  without a saved pause, step back checks the execution path only.
- Unrecorded system calls, manual variable edits and exceeding the input
  budget prevent replay past that point. The local undo buffer can still
  work within a later stretch. Writes, asynchronous loaders and unlisted
  module calls stop the candidate before it invokes the operation. Restoring
  an earlier checkpoint cannot undo effects of the original run.

The desktop release workflow runs `tests/debug_resources.py` with the
installed compiler and debugger. It checks a delayed restore with a map,
looping WAV, input, timers and a partially read file, compares both VM
images and removes the original files before replay. It also changes a
pixel, seeks a track to frame 4,321 and inserts text and quit events,
then checks the entire recaptured bundle. Invalid payloads and writable
opens must fail without changing project files.

### Incremental history

Each pause still captures a full runtime image. The editor stores those
images in groups of up to eight. The most recent snapshot in each group
is complete. For each older image, resource bundle and input log, the
editor keeps the changed middle plus the lengths of the unchanged prefix
and suffix when that saves space. The base is always newer, so removing
old events cannot invalidate the remaining snapshots. Restore follows
at most seven references.

Sessions containing differences use JSON version 2. Keep the entire file
when moving a recording between machines. The editor accepts version 1
files as well. Invalid references, excessive chain lengths and overlapping
ranges are rejected before a candidate starts. The runtime grows its
compression buffer as needed up to 12 MiB per player.

### Game replay checks

Run the following from the repository root after building the native tests
and debugger. The examples come from the BennuGD64 checkout used for the
runtime. The Linux release job checks out the same pinned revision.

```sh
python3 tests/debug_games.py build-tools/bennu-macos/bgdc build-tools/bennu-macos/bgdi-debug ../BennuGD64/ports/shared/assets/demos build/check_checkpoints
```

The test captures three successive frames in Tower of Hanoi, the Starfield
demo and `samples/catch.prg`. It compares the VM, input sequence and device
bundle after independent restores, then verifies every checkpoint after
incremental export and import. The reported sizes estimate encoded payload
storage, excluding UI metadata and heap overhead. Run `check_checkpoints`
without arguments for eviction, compatibility and malformed recording tests.

In Catch Lights, move with the arrow keys to catch falling lights. A miss
costs a life. Press Space after game over to restart or Escape to quit.

### Reviewing recordings

**Replay session** (Alt+Shift+R) opens a read-only copy of the current
history. **Import session** (Alt+Shift+I) opens a version 1 or 2 debug JSON file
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
Only records with compatible VM images offer live restoration.

## Managing line breakpoints and logpoints

Open **Debug → Breakpoints → Breakpoints** (Alt+Shift+B) to list line breakpoints,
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

## Building the debug runtime

For desktop releases see [Building a package with BennuGD64](build.md#building-a-package-with-bennugd64).
The editor checks `Contents/Helpers` on macOS and `bin/bennu` on Windows
and Linux before looking for external tools.

### One debug interpreter for both modes

The desktop CMake build uses the pinned BennuGD64 sources directly with
`BENNUGD_ENABLE_DEBUGGER` and `BENNUGD_ENABLE_EMBEDDED_PLAYER` enabled.
These options only affect `bgdi-debug`; `bgdi` has no IDE integrations.
Run starts `bgdi-debug --embedded program.dcb`. Desktop debugging starts
`bgdi-dap` (which starts `bgdi-debug`) over standard I/O and negotiates the `bennuStudio` profile.
The adapter owns the interpreter and its internal runtime protocol. The IDE
uses DAP for execution, source breakpoints, output and stopped events.
The optional profile streams profiler, visual and replay telemetry and
attaches the selected context to each stop. The IDE applies watch expressions,
logpoints, hit counts and process filters locally to preserve project rules.

Snapshot verification uses a second adapter and preview buffer. The original
session remains paused until the candidate matches. Use matching versions
of all three tools. An adapter without the profile cannot debug in div-ide.

For WebAssembly, rebuild the BennuGD64 web package before running
`scripts/build-qt-web.sh`. Run loads `bgdi.js` and `bgdi.wasm`; Debug
loads `bgdi-debug.js` and `bgdi-debug.wasm` and passes `--debug`. The
browser embeds the SDL canvas in both. Build the web runtime with
`BENNUGD_ENABLE_DEBUGGER=ON` (the static web default).

The browser uses the same Qt DAP client and `bennuStudio` profile as the
desktop. The adapter in `web/bennu/dap.js` runs inside each player iframe.
Same-origin `postMessage` carries one DAP object per message. Only the adapter
reads VM records or writes VM commands. No native executable, network
listener or external debugger connection is needed in the browser.
F9 skips the adapter. During replay the hidden player has its own DAP
sequence and receives resources in chunks. A failed comparison discards
that player and leaves the original game paused.

### Attach an external IDE to the web player

Start the game with F5 in the browser. Use the same sources locally.
In VS Code with the BennuGD64 extension 0.3.0 or later, open the game root,
run **BennuGD64: Attach to div-ide in Browser** from the command palette and
choose **Copy pairing code**. In div-ide select **Debug → External debugger…**
(Alt+Shift+D), paste the code and accept the browser's localhost permission
if prompted. Pair only with a trusted IDE. Each code works once for two minutes.

The connection pauses a running game. Continue, pause, step and inspect
threads, stack frames and variables from the external IDE. Line breakpoints
are combined with div-ide's own breakpoints. Editing them while running
requests a pause. Use div-ide for snapshot management, profiling and visual
inspection. Disconnect from either IDE to keep the browser game open.
F9 runs without debug hooks. Use F5 to start a debuggable session.

Other DAP clients can launch the Node.js bridge in BennuGD64's
`tools/vscode/web-attach.js` over stdio after `npm ci --ignore-scripts` in
that directory. Use an attach configuration with `webRoot` pointing to
the local game directory and read the pairing code from stderr. The
browser connects to one loopback WebSocket on the same machine. No
debugging service runs on the web host. Use HTTPS or a localhost server.

### Remote debugging controls

Use the **Variables** panel to change numeric values, strings, fields or
array elements. The selected frame determines the scope. VM locals are
read-only. Use **Watch** or the Debug Console for expressions such as
`global.items[score % 4] * (score + 2)`. The Qt evaluator supports
arithmetic, comparisons, logical operators and scope prefixes. It cannot
call functions or execute assignments. Expressions are limited to 512
characters.

- Enter `score >= 10 && lives > 0` as a breakpoint condition. Hit counts
  accept `5`, `==5`, `>=5` and `%5` (every fifth visit).
- Add a logpoint with `hit {$hit}, score {score}, next {score + 1}`.
  Literal braces use `{{` and `}}`. A separate matching breakpoint on
  the same line can still stop the game.
- In **Variables**, select **Break on Value Change** to watch a write.
  The VM compares values between statements and supports 32 data points
  shared with div-ide. Session-specific targets must be reselected after
  attaching again. Private targets expire with their process.
- **Step Back** reverses one statement of the active process. Manual edits
  made at that statement can be undone together with it. **Reverse Continue**
  searches up to 64 previous statements per request for an external source
  or data breakpoint. Repeat to search farther when VM history permits.
  Reverse traversal does not emit logpoints or increment hit counters.
  Numeric undo and verified VM replay have the same limits as local debugging.

### Integration tests

Run `build-tools/env/bin/python tests/web_attach.py` with a local server on
port 8175 and the bridge dependencies installed. An optional first argument
overrides the path to the bridge in the sibling BennuGD64 checkout.

Run CTest after building the desktop runtime. For the browser, serve
`build-qt-web` on port 8175 and run
`build-tools/env/bin/python tests/web_dap.py` to check the handshake,
source and data breakpoints, stepping, variable edits and exit. Run
`build-tools/env/bin/python tests/debug_context.py` to check context switching,
data breakpoints, running to the cursor and pausing a loop without FRAME.
Run `build-tools/env/bin/python tests/debug_fault.py` to test a fatal stop,
rollback and exported exception history.
Run `build-tools/env/bin/python tests/vm.py` to check cross-process reversal,
recorded inputs, rejection of an altered image and restoration after restart.
Run `build-tools/env/bin/python tests/reverse.py` to exercise live reversal,
snapshot restoration, JSON import and continued execution in Chrome.
Run `build-tools/env/bin/python tests/debug_history.py` to check statement
order, process lifetimes, variable changes and JSON downloads both during
a pause and after exit. Run `build-tools/env/bin/python tests/breakpoints.py` to exercise logpoints,
bulk changes and switching between projects.
Also run `build-tools/env/bin/python tests/debugger.py`. The test opens
`samples/navigation`, steps into a nested call, checks three stack frames
and resumes to inspect the return value at a breakpoint in an include.

## Visual debugger

Open **Debug → Visual debugger** (Alt+Shift+V). Press F5 to
start or continue and F6 to pause. The instrumented desktop and browser
runtimes capture sprites, contacts and audio on every completed game frame.
The panel redraws at most about 31 times per second. Map previews refresh
roughly twice per second. Every stop refreshes the whole scene, including
after resource restoration. Programs without FRAME use a slower fallback.
The panel keeps the last sample until a new debug run starts.

- **Sprites** lists process IDs, file/map IDs, resolution-adjusted X and Y,
  Z, bounding coordinates, coordinate type and rotation in degrees. Select
  a row to highlight the origin and bounds in amber. Use the layer selector
  to isolate one Z value. Crosses mark origins even without a graphic.
- The diagram uses screen coordinates (CTYPE 0). Rectangles come from
  the renderer's axis-aligned bounds and can include transparent pixels.
  Red outlines indicate pixel contact. The red dot marks the first common
  nonzero pixel for each pair. **Contact PIDs** identifies the other processes.
  The count covers all layers even when a single layer is selected.
  Scroll coordinates stay in the table. Directional XGRAPH pointers are
  skipped for bounds and contact tests.
- **Pixel collisions** compares sprites with the same CTYPE in 8, 16 and
  32-bit display modes. The debugger renders the intersection using BennuGD
  rotation, scaling and mirroring, following the engine's COLLISION test.
  Each sample checks up to 512 overlapping pairs and 1,048,576 intersection
  pixels. **Partial scan** warns when the instance or collision budget is
  exceeded or scratch space is unavailable. A partial scan can miss a
  contact or make a continuous contact appear to start again.
- **Maps** shows the background (0/0), library and map numbers, dimensions
  and bit depth. RGB thumbnails sample a 16 × 16 grid for the background
  and first 16 maps at 8, 16 or 32 bpp. The runtime sends up to 512 maps
  and visits up to 512 instances per sample.
- **Audio** lists active music and sound channels, playback state, position
  in decoded sample frames, gain and loop count. A debugger-induced pause
  preserves the game's playback state in this view.

### Collision breakpoints and frame inspection

1. Pause with F6. Enable **Break on contact**. Leave both fields at
   **Any PID** for all pairs, specify one process to follow it, or enter
   both PIDs in either order. Settings take effect when you resume.
2. Resume with F5 while the visual debugger is visible or a contact
   breakpoint is armed. The runtime checks sprite transforms at PRG
   statement boundaries and after each 32-bit integer store in an expression.
   It also checks both coordinate writes inside ADVANCE, XADVANCE and
   GET_REAL_POINT. This includes changes before the first FRAME. A new
   pixel contact schedules a pause at the next debuggable statement.
   The VM finishes evaluating the expression or native call first. If the
   sprites have already separated, select the earlier sample in **Contact
   history** to see the contact and the intermediate positions.
   A sustained overlap triggers once until the pair separates and rejoins.
3. **Next frame** runs to the first debuggable statement after the next
   completed frame. Other breakpoints can interrupt the advance. Disable
   **Break on contact** before advancing through repeated collisions.
4. Open **Contact history**. Each row identifies a sample, frame, PID pair
   and first shared pixel. For example, frame 12+3 is the third recorded
   change after 12 completed frames. Select a row to freeze the review
   timeline. Use **Sample** to inspect adjacent positions, including
   samples with no contact. **Live** returns to the running scene.

### Sprite trails and contact replay

**Trails** connects successive screen positions over the last 48 samples.
Select a sprite to isolate its path. The layer selector also filters trails.
A line connects positions. The **Contact type** column identifies which
contacts were observed directly and which were reconstructed during a sweep.

**Replay contacts** plays the retained scene samples from the selection or,
from Live, just before the earliest retained contact. Choose 2, 5, 10 or 20
samples per second. Pause, inspect a sample and resume as needed. The
contact table highlights the active sample. Review uses a frozen copy of
the timeline while live capture continues. Playback leaves the VM, variables
and sound mixer untouched. Audio rows show recorded channel state.

The rolling history keeps up to 120 frames, 480 samples or 12,000 sprite,
contact and audio rows, whichever limit is reached first. The table shows
the latest 512 contact rows. Map previews reuse the latest thumbnail.
For example, if X starts at 100, the expression `result = x++ + x--;`
can record a hit at 101 and a separation at 100 during the same statement.
To return to frame-only capture, clear **Break on contact**, close the
visual debugger and resume.

### Continuous collision detection

**Continuous** is enabled by default. Open the visual debugger before
resuming. For each translation the debugger checks the endpoint first.
If both endpoints are clear, it clips the relative movement to the time
range in which the sprite rectangles can overlap. Within that interval
it compares pixel masks at intervals of one pixel on the dominant axis.
This catches a fast sprite passing through a thin target, including
movement in reverse. **Break on contact** also applies to these crossings.
The debugger never writes interpolated positions to the game.

- **Observed** marks an overlap at an actual recorded position.
- **Interpolated** marks a pass-through. Select the row to inspect the
  estimated impact position. The percentage in **Frame** is the fraction
  of the interpolation interval toward the destination sample. It does
  not measure elapsed frame time.
- **Continuous** also animates the diagram between samples during replay.
  ADVANCE and XADVANCE use the diagonal between the call's entry and exit.
  Their internal X-only write remains available for inspection. Playback
  skips that intermediate write unless it contains a real contact.
- For teleports, uncheck **Continuous** before resuming. This also turns
  off interpolation during playback. Previously recorded hits are retained.

#### Curves, rotation and scale

Enable **Curves** with **Continuous** before resuming to estimate turns.
The debugger projects the previous movement direction onto the normal
of the next segment and uses it to bend a quadratic path. The maximum
deviation is one quarter of the segment length. The first movement and
collinear moves stay straight. Curves are off by default because two positions
alone cannot establish the actual route. Disable them for sharp corners.
The trail and contact replay use the recorded bend.

Continuous scans also interpolate the raw BennuGD angle in thousandths
of a degree and positive X and Y scale percentages. A change from 0 to
360000 represents a full turn. A change from 359000 to 1000 follows the
numeric difference. The runtime uses SIZE when both SIZE_X and SIZE_Y
are 100. The **Sprites** table shows effective scale on both axes. Select
a sprite to see its local axes in the diagram.

For these scans the debugger bounds the motion around the graphic's
pivot and chooses a probe count from the translation, bend, angular travel
and scale change. At each probe it recalculates bounds and renders pixel
masks using the engine. Select an interpolated hit to see the tested bounds,
position, angle and scale. Diagram frames between hits are visual estimates.
The scan assumes the same process, graphic, coordinate type and mirror flags.
It cannot reconstruct arbitrary shape changes or guarantee every subpixel
contact. Nonpositive scale transitions are unsupported.

The scan budget includes 8,192 intermediate
probes per scene, a maximum displacement of 1,000,000 pixels per axis
and up to 32 distinct impact fractions per transition. **Partial scan**
flags truncated results. Overlaps at a destination remain observed hits.
A pair already touching at the start is treated as a continuing contact
until it separates.

### Native calls

With motion tracking active, the **Native calls** tab accumulates counts,
elapsed milliseconds and visual samples by native function code for PRG
system functions and procedures. Totals refresh with profiler samples and
debugger stops. They cover the live run, including while reviewing history.
Time is elapsed dispatch time, including instrumentation inside the call.
The debugger displays up to 1,024 distinct codes.

The dispatcher checks sprite changes when each call returns. Map writes,
drawing primitives and control-point changes also request a fresh pixel
scan, even when the sprite stays still. **Function** in the contact history
identifies the originating native call when available.

The instrumented runtime also checks sprite state after individual output
writes in ADVANCE, XADVANCE, GET_REAL_POINT, GET_POINT, RGB and RGBA
component getters, GET_WINDOW_POS, GET_WINDOW_SIZE, GET_DESKTOP_SIZE
and FLI_GETINFO. For example, passing the same X variable to both outputs
of GET_POINT can briefly cause a collision before the second write restores
the original X. Inspect the earlier sample even if the pause shows clear
sprites. This records changes to tracked sprite state, not arbitrary native
memory. Other internal writes, direct buffer edits and asynchronous callbacks
may go unobserved. Instrumentation does not make unsupported
native calls safe to restore from a snapshot.

### Inspection performance

The runtime sorts sprite bounds by their left edge and skips disjoint
intervals before doing pixel tests. Dense stacks of overlapping sprites
can still exhaust the scan budget. Between full samples and pauses,
the runtime sends changed sprite rows and removed process IDs. The editor
reconstructs each sample before adding it to the review timeline.

Run `python3 tests/debug_crowd.py /path/to/bgdc /path/to/bgdi-debug` to
measure traffic and elapsed time with 200 stationary sprites and one moving
sprite. The regression test checks row counts and the final scene. Elapsed
time includes process startup and protocol collection, excluding compilation
and Qt rendering.

### Desktop stress and memory checks

Run a longer headless session from the repository root with the following command.

```sh
python3 tests/debug_soak.py /path/to/bgdc /path/to/bgdi-debug --frames 5400
```

The game keeps 2,048 workers with sprites alive and creates another 64
every 30 frames for 15 frames. It targets 60 FPS. The test streams the
protocol, checks that profiler overflow and partial scans are reported,
and limits the average number of sprite rows sent per frame. It exercises
the existing 512-instance inspection limit. Collisions outside the inspected
set can be missed. The desktop runtime polls for manual pause every 64
statements and on the first statement after a frame.

The test compares median resident memory in the second and last quarters
of the run. Growth of 16 MiB or more fails the check. This is a regression
signal and cannot rule out smaller leaks. On macOS add `--leaks` to compare
the final pause against a memory graph taken before the first game statement.
The comparison flags new leaks during play. It excludes allocations already
present at startup, including DCB metadata. The temporary graph is deleted
when the test exits. The desktop release workflow runs 360 iterations on
pushes and pull requests and 5,400 when manually dispatched, with the
additional leaks comparison on manual macOS runs. Increase `--frames` for
longer local runs.

### Redraws during replay

New recordings include the renderer's frame skip counter before each draw.
Replay uses that decision so the same frames populate the renderer's cached
instance fields, even when debugger pauses change elapsed time. Older logs
without this entry still use local timing and can diverge after a redraw.
