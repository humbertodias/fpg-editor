"""Run against the Qt WebAssembly build served on port 8175."""
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    page.on("pageerror", lambda error: print(error))
    page.on("console", lambda msg: print(msg.text[:180]))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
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

    click=page.mouse.click
    click(435,12)
    page.wait_for_timeout(300)
    click(462,64)
    page.wait_for_timeout(650)
    page.screenshot(path="build-tools/generate.png")
    import os
    if os.environ.get("TEST_TTF"):
        upload(648,229,os.environ["TEST_TTF"])
    click(368,263)
    click(652,451)
    page.wait_for_timeout(1200)
    page.screenshot(path="build-tools/generated.png")
    data=download(868,50)
    assert data.startswith(b"fnx\x1a\r\n\x00\x20")
    assert int.from_bytes(data[12+65*28:16+65*28],"little")>0
    page.keyboard.press("Escape")
    page.wait_for_timeout(300)
    upload(120,47,{"name":"generated.fnx","mimeType":"application/octet-stream","buffer":data})
    assert download(868,50)==data
    print("OK generated font",len(data))
    browser.close()
