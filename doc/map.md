# MAP editor in Qt Widgets

[Back to README](../README.md)

Choose **File → New → MAP** for a blank 64 × 64 image or use **File → Open files…** to edit
a plain or gzip-compressed MAP in a tab. Toggle **Save with gzip** before
saving. See [gzip compatibility](fpg.md#gzip-compression).

In [classic archive mode](projects.md#classic-archive-mode), use **MAP → Open MAP**.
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
