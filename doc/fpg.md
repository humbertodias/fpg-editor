# FPG archives

[Back to README](../README.md)

## Usage and compatibility

Choose **File → New → FPG** to start a 32-bit archive in a workspace tab.
Use **Convert FPG** to change its depth. The standalone archive interface
is available in [classic mode](projects.md#classic-archive-mode).

Open an archive from `samples/` or another FPG (plain or gzip-compressed). Select a
thumbnail to rename, export or remove the image. Raster imports use the first
available code from 1 to 999. Removing an image updates the in-memory
archive immediately. You can add images to an empty archive. Save each changed archive before closing it.

| Signature | Bits | Raster import conversion |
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
## Converting an existing FPG

Open an FPG and choose **Edit → Convert FPG** or right-click the image list
and choose **Convert FPG**. Pick a destination and confirm. All records are
converted, including images outside the selection. The current format is
omitted. The two 16-bit formats use different channel orders and color keys.
Standalone MAP files do not use this command.

The conversion preserves the header version, order, codes, internal names,
filenames, dimensions, control points and code 1001 comments. Record lengths
are recalculated. The editor rejects results above 64 MiB before changing
the document. **Undo** restores the original bytes in one step, including
any original palette, gamut data and partial transparency. **Redo** restores
the converted bytes. Save a separate copy to keep both versions.

- Only 32-bit FPGs store partial alpha. Other targets use an alpha cutoff
  of 128. A 1-bit conversion makes all visible pixels white, preserving the
  silhouette of dark sprites. This differs from the raster import threshold.
- Indexed conversion reserves index 0 for transparency. Up to 255 distinct
  visible RGB colors at six bits per channel fit in the generated palette.
  Larger sets use the default palette and nearest-color matching.
- Lower depths can lose color precision. The 16-bit and 24-bit encoders
  nudge the green channel of opaque colors that would match a transparent
  key. Converting back cannot recover discarded precision.
- Only indexed files can store their palette and gamut block. Converting
  away from 8 bits uses the displayed colors in the destination.

### Compatibility checks

CTest's `conversion` test covers all 36 source/target pairs including
same-format no-ops, odd row widths, key colors, partial alpha, metadata
between sprites, size rejection, and byte-exact undo and redo. For a test
against the original Lazarus Qt6 units, build the desktop tests and run
the following commands from the Qt repository root with Docker available.

```sh
docker build -t fpg-lazarus-qt6 - < tests/lazarus.Dockerfile
bash tests/lazarus_fpg.sh ../fpg-editor build/check_conversion
```

The script mounts both source trees read-only. It compiles the original
`TFpg` and `TMAPGraphic` units and checks the 36 synthetic files with
`TFpg.LoadFromFile`. For each file, Lazarus writes the header and first
sprite using `SaveToStream`. The Qt reader reopens that result and checks
the bytes and pixels. The test does not exercise the Lazarus GUI save
dialog or every historical archive variant.

With the WebAssembly build served at port 8175, run
`build-tools/env/bin/python tests/convert_web.py` for the browser test.

## Working with multiple archives

In the Qt desktop and WebAssembly editors, use **File → Open** to select
several FPGs at once. **New FPG** opens another archive at the selected
color depth. When two or more documents are open, switch between them
using the tabs at the bottom. Drag the tabs to reorder them.

Each tab keeps its own selection, palette, animation settings, gzip mode
and history. **Save** writes the active document. An asterisk indicates
changes since opening or saving. Use the tab close button or **File → Close tab**.
The editor asks before discarding changes. In the browser, the asterisk
clears when a download is requested. Check that it finished before leaving
the page.

### Copying and moving images

1. Select one or more images with Shift or Ctrl/Cmd.
2. Choose **Images → Copy to FPG** or **Images → Move to FPG**. The same
   actions are available on the image list context menu.
3. Choose the destination tab and confirm. The editor selects the new
   images in that tab. Save both affected archives after a move.

Transfers also work between open FPG assets in the same project. Images
are appended in source order with their names, internal filenames and
control points. Free codes are reserved first. Conflicts receive the
lowest available codes. Matching formats and palettes preserve packed
pixels. Other transfers use the destination format and palette, which
can reduce color or alpha precision. The dialog warns before conversion.
If the selection exceeds 999 images or 64 MiB in the destination, neither
archive changes.

Undo a copy in the destination. A move links the two history entries.
While both tabs and checkpoints remain available, undo or redo in either
tab updates both. Resolve intervening edits in the other tab first.
Editing after a linked undo cancels the move's redo in both histories.

### Drag and drop in Qt desktop and WebAssembly

- Drag selected images within the list to the insertion line. The selection
  keeps its relative order and image codes. The new order is saved in the FPG.
  Press **Esc** to cancel a drag. For finer adjustments use **Alt+Up** or
  **Alt+Down** with the list focused, or **Images → Move up / Move down**.
- Drop the selection on another FPG tab to confirm a copy. To move it,
  hold **Shift** when releasing the mouse button.
- Drop local PNG, BMP, JPEG, GIF, ICO or MAP files (including .map.gz) on
  the editor or directly on a destination FPG tab. With no archive open,
  the first valid image creates an FPG at the selected depth. Invalid
  files are skipped. Undo removes the whole batch of imported images.
- Outside a project, drop .fpg or .fpg.gz files to open them in tabs.

## Creating archives and previewing animations

- Select the color depth next to **New FPG**. The initial 8-bit palette
  contains one transparent entry, a 216-color RGB cube and 39 shades of gray.
- **Import images** accepts PNG, BMP, JPEG, GIF, ICO and MAP in one selection.
  Only the first frame or icon is used. MAP imports retain names, control
  points and available codes in the range 1–999. A conflicting code is
  replaced with the first free code. Pixels use the destination format
  and palette. Invalid files do not discard successful imports. Undo
  reverses the whole batch.
- **Images → Export selection** saves PNG, BMP (without alpha), MAP or
  Lazarus control points. Select multiple rows with Shift or Ctrl.
  Choose a code, image name, internal file name or code and name together.
  Duplicate names get numeric suffixes. Control points always use
  `<code>.cpt` with a `CTRL-PTS` header, a point count and one `x y`
  pair per line. Images without points are skipped.
- On desktop, batch export writes to a folder and counts existing files
  as failures without overwriting them. In the browser it downloads
  `sprites.zip` (up to 256 MiB of encoded files before compression).
- **Images → Copy image** copies the current pixels without overlays.
  **Paste image** adds a sprite to the FPG. Standard copy and paste
  shortcuts apply when the list has focus. Browser clipboard access
  requires HTTPS or localhost and browser permission.
- Select an image and use **Apply code** to assign a unique code from 1 to 999.
- **+ Point** adds a control point at the center. Select its zero-based
  index and click the preview to move it, or enter X and Y coordinates
  from 0 to 65535 and click **Apply X/Y**. **Delete** removes the selected
  point and renumbers subsequent points. PNG exports omit the markers.
- **Animate** previews the list at the displayed speed. Select two or
  more images with Shift or Ctrl/Cmd to limit the sequence. **Stop**
  returns to the current image.
- The alternative Canvas interface supports one FPG at a time.

## Animation and spritesheets

Open **Images → Animation editor** or click **…** beside the FPS field.
With one sprite selected the editor starts with all images in archive
order. Enter image codes separated by commas to change the order or
repeat a frame. For example, try `1, 2, 3, 2` with `samples/demo32.fpg`.
**Reverse** flips the current sequence and **Reset** restores the sequence
that was active when the dialog opened.

Use **Play**, **Pause**, **Stop**, the slider or **Previous** and **Next**.
**Loop** wraps at the ends. With looping disabled the editor stops on the
last frame. Adjust FPS or set an interval of 1–60,000 ms per frame.
Intervals use whole milliseconds. Actual playback speed depends on rendering
and browser scheduling. **Apply** uses these settings for quick playback
with the same selection. Preview settings are local to the editor and
do not change the order or contents of the FPG.

### Export a PNG

In the animation editor choose the number of columns, outer margin and
spacing in pixels, then click **Export PNG**. The sheet follows playback
order from left to right and top to bottom, including repeated frames.
Cells use the widest and tallest frames. Smaller sprites are centered on
transparent padding without resizing. The PNG stores the grid, frame count,
interval and loop setting in its `FPG-Animation` text field. It does not
store original sprite codes, names, dimensions or control points.

### Import a sheet

Create or open an FPG, then choose **Images → Import spritesheet**.
PNG, BMP, JPEG and GIF are supported. For GIF the first image is used.
The editor reads its own PNG grid and playback settings automatically.
For external images or PNGs with metadata removed, set the cell width,
height, margin and spacing. Check the grid preview and adjust columns and
frame count to skip unused trailing cells. **Apply** imports each cell
as a new sprite with the next free code and selects the imported sequence.
Undo and redo affect the whole import.

Sheets are limited to 8192 pixels per side, 16,777,216 pixels total and
999 frames. The destination FPG must also fit its 999-image and 64 MiB limits.

## Qt interface and undo history

Qt embeds the button bitmaps in `icons/` from the original Lazarus form
`src/editors/fpg/ufpgeditor/ufrmfpgeditor.lfm`. The first toolbar contains
file and editing commands. The second switches between thumbnails, list
and details and provides import, export, removal and animation controls.
Right-click the image list to open the context menu.

**Sort** orders FPG records by code, internal filename or image name,
in ascending or descending order. Ties retain their previous order.
For imported images, the internal filename uses up to eight characters plus
a three-character extension. Sorting changes the animation order and the saved
archive while preserving image codes.

## Image transformations

Select one or more sprites and choose **Images → Transform images** or use
the image list context menu. A standalone MAP uses the same dialog.

- **Resize** sets the target width and height in pixels. For one sprite,
  **Keep aspect ratio** links the dimensions. A batch uses one target size.
- **Rotate** uses clockwise degrees around the image center. Use negative
  angles for counterclockwise rotation. The canvas expands to fit, with
  transparent corners.
- **Mirror horizontally** swaps left and right. **Mirror vertically** swaps
  top and bottom.
- **Crop** uses a zero-based top-left X and Y plus width and height. The
  rectangle must fit every selected sprite.

Nearest-neighbor sampling keeps the original pixel format and palette
indices. Control points follow pixel centers. Points excluded by a crop
become undefined (32767, 32767) to keep subsequent point numbers stable.
Existing undefined and out-of-bounds points are preserved. Names, codes,
file names and unselected sprites stay unchanged.

**Apply** commits the entire selection as one undoable change. If any
result exceeds 8192 pixels per side, 16,777,216 pixels per image or the
64 MiB archive limit, the whole operation is rejected.

## Gzip compression

Use **File → Save with gzip** to switch compression on or off for FPG
saves and MAP exports, including batch exports. The setting follows the
opened file. A new archive starts uncompressed. **File → Save without gzip**
turns compression off and saves in one step; later saves stay uncompressed.
The Canvas editor has a **gzip** checkbox for FPG files.

Each FPG, MAP and font tab shows **gzip** or **no gzip** next to its name.
The label describes the file as last opened or saved, not the pending
setting.

The editor detects gzip by its header. As in Lazarus, a compressed file
keeps its usual extension (`.fpg`, `.map`, `.fnt` or `.fnx`). You can also
open files with an extra `.gz` suffix. The editor writes one gzip member
at level 6 without embedding a file name or timestamp. The compressed bytes
may differ across encoders. Compare the decompressed data for compatibility.

The limit is 64 MiB both on disk and after decompression. Invalid checksums,
truncated data, nested gzip, extra members and trailing bytes are rejected.
Project tabs remember the compression mode when saving edits automatically.

## Palette editor

For an 8-bit FPG, choose **Edit → Edit palette** or click the palette.
Select a color in the grid or by index. RGB channels range from 0 to 63,
matching the file format. **Apply** updates all images that use the edited
indices. Index 0 remains transparent. **Cancel** discards the changes.

- **Import PAL** recognizes DIV2, JASC-PAL 0100 and Microsoft RIFF palettes
  with 256 colors. **Export PAL** saves the current grid, including pending
  changes. DIV2 writes six-bit RGB and 576 zero bytes. JASC writes text.
  MS (Lazarus) uses the original editor’s BGR layout and trailing marker.
  Standard RGB RIFF files can also be read.
- **Extract from image** accepts PNG, BMP, JPEG, GIF, ICO, indexed PCX and
  8-bit FPG or MAP. Indexed images retain their color table when available.
  Other images use weighted median cut on pixels with alpha of at least 128,
  producing up to 255 visible colors. Unused entries are black.
- Leave **Remap pixels to nearest colors** unchecked to recolor sprites
  without changing pixel indices. Enable it to match the original colors
  to the closest visible RGB entries in the new palette across all sprites.
  Exact matches keep their index when possible. Index zero stays transparent.
  Colors missing from the target palette can only be approximated.

**Apply** records the palette and any pixel changes as a single undo step.

## History

**Edit → Undo** and **Redo** cover transformations, depth conversion, sorting, palette edits, code and name
changes, control points, image removal and batch imports. Opening or
creating an FPG starts a separate history. Editing after undo clears the redo
stack. The editor keeps up to 50 states and drops the oldest states when
a new edit pushes history above 96 MiB. View changes stay outside the
undo history.
