# FPG archives

[Back to README](../README.md)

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

## Creating archives and previewing animations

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
