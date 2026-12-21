"""Convert the open FPG in Qt WebAssembly and verify the saved undo states."""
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
    original = Path("samples/demo-f16.fpg")
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files(str(original))
    page.wait_for_timeout(500)

    def save():
        with page.expect_download() as download:
            page.mouse.click(225, 47)
        return download.value.path().read_bytes()

    page.mouse.click(65, 11)
    page.wait_for_timeout(250)
    page.mouse.click(120, 173)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/convert-dialog.png")
    page.keyboard.press("Escape")
    assert save() == original.read_bytes()
    page.mouse.click(65, 11)
    page.wait_for_timeout(250)
    page.mouse.click(120, 173)
    page.wait_for_timeout(250)
    page.keyboard.press("ArrowDown")
    page.keyboard.press("ArrowDown")
    page.keyboard.press("Enter")
    page.wait_for_timeout(400)
    converted = save()
    assert converted[:3] == b"c16", converted[:8]
    assert converted[8:72] == original.read_bytes()[8:72]
    assert converted[72:80] == bytes.fromhex("1f00 e007 00f8 1ff8")
    assert b"Editor" in converted
    page.mouse.click(325, 47)
    assert save() == original.read_bytes()
    page.mouse.click(378, 47)
    assert save() == converted
    assert not errors, errors
    browser.close()
