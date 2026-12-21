"""Run against the Qt WebAssembly build served on port 8175."""
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    page.on("pageerror", lambda error: print(error))
    page.on("console", lambda msg: print(msg.text[:180]))
    page.add_init_script("localStorage.setItem('fpg.language','1'); delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3000)

    def upload(x, y, path):
        with page.expect_file_chooser() as picker:
            page.mouse.click(x, y)
        picker.value.set_files(path)
        page.wait_for_timeout(500)

    def download(x, y):
        with page.expect_download() as saved:
            page.mouse.click(x, y)
        return saved.value.path().read_bytes()

    upload(120, 47, "samples/demo8.fpg")
    page.screenshot(path="build-tools/open.png")
    png = download(782, 47)
    assert png.startswith(b"\x89PNG")
    for sample in sorted(Path("samples").glob("*.fpg")):
        upload(120, 47, sample)
        upload(130, 698, {"name":"Extra.png", "mimeType":"image/png", "buffer":png})
        data = download(230, 47)
        assert len(data) > sample.stat().st_size and b"Extra\0" in data
        upload(120, 47, {"name":"copy.fpg","mimeType":"application/octet-stream","buffer":data})
        page.mouse.click(110, 150)
        page.keyboard.press("End")
        page.wait_for_timeout(200)
        page.screenshot(path="build-tools/selected.png")
        page.mouse.click(540, 698)
        page.wait_for_timeout(200)
        page.screenshot(path="build-tools/removed.png")
        assert download(230, 47) == sample.read_bytes(), sample
        print("OK", sample)
    browser.close()
