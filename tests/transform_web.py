"""Exercise transforms and undo on a multi-selection in Qt WebAssembly."""
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(10000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html?classic=1")
    page.wait_for_timeout(3100)
    original = Path("samples/demo8.fpg")
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files(str(original))
    page.wait_for_timeout(500)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(350)

    click(85, 148)
    page.keyboard.down("Shift")
    click(85, 185)
    page.keyboard.up("Shift")
    click(180, 11)
    click(245, 226)
    page.screenshot(path="build-tools/transform-resize.png")
    page.keyboard.press("ArrowDown")
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/transform-rotate.png")
    page.keyboard.press("Enter")
    page.wait_for_timeout(400)
    page.screenshot(path="build-tools/transform-end.png")

    def save():
        with page.expect_download() as download:
            click(225, 47)
        return download.value.path().read_bytes()

    raw = original.read_bytes()
    expected = bytearray(raw)
    for offset in (1352, 1352 + 324):
        assert raw[offset+64:offset+68] == b"\x08\0\x08\0"
        expected[offset+64] = 7
        start = offset + 68
        for y in range(16):
            for x in range(16):
                expected[start + x*16 + 15-y] = raw[start + y*16 + x]
    assert save() == expected
    click(325, 47)
    assert save() == raw
    click(378, 47)
    assert save() == expected
    assert not errors, errors
    browser.close()
