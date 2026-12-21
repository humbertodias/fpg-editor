# FNT and FNX bitmap fonts

[Back to README](../README.md)

In the workspace, **File → Open files…** loads plain or
gzip-compressed FNT and FNX files without replacing the active FPG/MAP.
**Save with gzip** defaults to the input compression mode and applies to
font exports and project saves. See [gzip compatibility](fpg.md#gzip-compression).
Try samples/letters.fnt or
samples/letters32.fnx. Choose **File → New → FNT** or **File → New → FNX** to start with
256 blank slots.
**File → New → Generate font** rasterizes printable characters from a Qt font or a local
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
