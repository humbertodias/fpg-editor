"""Create, open and save standalone tabs from the default web workspace."""
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as p:
    browser = p.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport=dict(width=1360, height=850))
    errors = []
    page.on("pageerror", lambda e: errors.append(e.stack))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.set_default_timeout(7000)
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3200)

    def save():
        with page.expect_download() as saved:
            page.mouse.click(38, 50)
            page.wait_for_timeout(220)
            page.mouse.click(75, 222)
        return saved.value.path().read_bytes()

    for index, ext in enumerate(["fpg", "map", "fnt", "fnx"]):
        page.mouse.click(44, 52)
        page.wait_for_timeout(220)
        page.mouse.move(80, 153)
        page.wait_for_timeout(500)
        page.mouse.click(430, 214 + index * 29)
        page.wait_for_timeout(380)
        page.screenshot(path=f"build-tools/start-{ext}.png")
        data = save()
        assert data[:3] == [b"f32", b"m32", b"fnt", b"fnx"][index], data[:8]
        assert data[3:7] == b"\x1a\r\n\x00", data[:8]
    with page.expect_file_chooser() as picker:
        page.mouse.click(38, 50)
        page.wait_for_timeout(200)
        page.mouse.click(126, 84)
    picker.value.set_files(["samples/hello.prg", "samples/demo32.map", "samples/demo32.fpg"])
    page.wait_for_timeout(1100)
    page.screenshot(path="build-tools/start-assets.png")
    assert save() == Path("samples/demo32.fpg").read_bytes()
    assert not errors, errors
    browser.close()
