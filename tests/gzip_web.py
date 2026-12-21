"""Exchange compressed assets with Python gzip in Qt WebAssembly."""
import gzip
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html?classic=1")
    page.wait_for_timeout(3000)

    def upload(x, y, path):
        page.wait_for_timeout(350)
        with page.expect_file_chooser() as picker:
            page.mouse.click(x, y)
        picker.value.set_files(path)
        page.wait_for_timeout(500)

    def download(x, y):
        with page.expect_download() as saved:
            page.mouse.click(x, y)
        return saved.value.path().read_bytes()

    def compressed(name):
        raw = Path("samples", name).read_bytes()
        upload(120, 47, {"name": name, "mimeType": "application/octet-stream",
                         "buffer": gzip.compress(raw, compresslevel=6, mtime=0)})
        return raw

    raw = compressed("demo32.fpg")
    assert gzip.decompress(download(225, 47)) == raw
    page.mouse.click(18, 11)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/gzip-menu.png")
    page.mouse.click(72, 118)
    page.wait_for_timeout(300)
    assert download(225, 47) == raw
    corrupt = gzip.compress(raw)[:-4]
    upload(120, 47, {"name": "broken.fpg", "mimeType": "application/octet-stream",
                     "buffer": corrupt})
    assert download(225, 47) == raw
    page.mouse.click(18, 11)
    page.wait_for_timeout(300)
    page.mouse.click(72, 118)
    page.wait_for_timeout(300)
    assert gzip.decompress(download(225, 47)) == raw
    raw = compressed("demo32.map")
    page.keyboard.press("Escape")
    page.wait_for_timeout(400)
    assert gzip.decompress(download(225, 47)) == raw
    raw = compressed("letters.fnt")
    page.screenshot(path="build-tools/gzip-font.png")
    assert gzip.decompress(download(868, 50)) == raw
    assert not errors, errors
    browser.close()
