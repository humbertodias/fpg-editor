"""Test animation sequences and spritesheet round trips in Qt WebAssembly."""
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
    original = Path("samples/demo32.fpg")
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files(str(original))
    page.wait_for_timeout(500)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(350)

    click(180, 11)
    page.screenshot(path="build-tools/anim-menu.png")
    click(242, 254)
    page.screenshot(path="build-tools/anim-player.png")
    click(655, 499)
    click(370, 499)
    page.keyboard.press("End")
    page.keyboard.type(", 2")
    click(548, 215)
    click(772, 144)
    click(327, 440)
    page.wait_for_timeout(500)
    with page.expect_download() as saved:
        click(654, 414)
    sheet = saved.value.path().read_bytes()
    assert sheet.startswith(b"\x89PNG") and b"FPG-Animation" in sheet
    click(650, 532)
    click(180, 11)
    with page.expect_file_chooser() as chooser:
        click(235, 280)
    chooser.value.set_files({"name": "walk.png", "mimeType": "image/png", "buffer": sheet})
    page.wait_for_timeout(650)
    page.screenshot(path="build-tools/anim-import.png")
    click(465, 571)

    def save():
        with page.expect_download() as download:
            click(225, 47)
        return download.value.path().read_bytes()

    raw = original.read_bytes()
    updated = save()
    assert updated.startswith(raw) and len(updated) == len(raw) + 4 * (64 + 1024)
    for i, source in enumerate([2, 1, 0, 1]):
        start = len(raw) + i * (64 + 1024)
        assert updated[start + 8:start + 16] == f"walk_{i + 1:03}".encode()
        offset = 8 + source * (68 + 1024) + 68
        assert updated[start + 64:start + 1088] == raw[offset:offset + 1024]
    click(325, 47)
    assert save() == raw
    click(378, 47)
    assert save() == updated
    assert not errors, errors
    browser.close()
