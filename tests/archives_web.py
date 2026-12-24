"""Exercise multi-file opening, transfers and linked history in Qt WebAssembly."""
import gzip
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
    original = Path("samples/demo32.fpg").read_bytes()
    header = original[:8]
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    assert picker.value.is_multiple()
    picker.value.set_files([
        {"name": "target.fpg", "buffer": gzip.compress(header), "mimeType": "application/gzip"},
        {"name": "bad.fpg", "buffer": b"bad", "mimeType": "application/octet-stream"},
        {"name": "source.fpg", "buffer": original, "mimeType": "application/octet-stream"}
    ])
    page.wait_for_timeout(700)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(300)

    def save():
        with page.expect_download() as download:
            click(225, 47)
        return download.value.path().read_bytes()

    assert save() == original
    click(75, 151)
    page.keyboard.down("Shift")
    click(75, 186)
    page.keyboard.up("Shift")
    click(180, 11)
    page.screenshot(path="build-tools/archives-menu.png")
    click(255, 310)
    page.screenshot(path="build-tools/archives-copy.png")
    page.keyboard.press("Enter")
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/archives-result.png")
    records = 2 * (64 + 4 + 16 * 16 * 4)
    first_two = original[:8 + records]
    last = header + original[8 + records:]
    assert gzip.decompress(save()) == first_two
    click(325, 47)
    assert gzip.decompress(save()) == header
    click(320, 744)
    assert save() == original
    click(180, 11)
    click(242, 338)
    page.keyboard.press("Enter")
    page.wait_for_timeout(400)
    assert gzip.decompress(save()) == first_two
    click(320, 744)
    assert save() == last
    click(325, 47)
    assert save() == original
    click(110, 744)
    assert gzip.decompress(save()) == header
    click(378, 47)
    assert gzip.decompress(save()) == first_two
    click(320, 744)
    assert save() == last
    click(45, 47)
    assert save() == header
    page.screenshot(path="build-tools/archives-new.png")
    # Mark the new tab dirty, cancel its close request and verify it is still active.
    click(18, 11)
    click(78, 118)
    click(18, 11)
    click(78, 172)
    page.screenshot(path="build-tools/archives-confirm.png")
    page.keyboard.press("Escape")
    page.wait_for_timeout(400)
    assert gzip.decompress(save()) == header
    click(18, 11)
    click(78, 172)
    click(320, 744)
    assert save() == last
    assert not errors, errors
    browser.close()
