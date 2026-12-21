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
    click(493,12)
    page.wait_for_timeout(280)
    click(543,37)
    page.wait_for_timeout(500)
    click(130,122)
    page.keyboard.type("set_mo")
    click(665,50)
    page.wait_for_timeout(350)
    page.screenshot(path="build-tools/prg-complete.png")
    page.keyboard.press("ArrowDown")
    page.keyboard.press("Enter")
    page.wait_for_timeout(350)
    click(268,51)
    page.wait_for_timeout(350)
    page.screenshot(path="build-tools/prg-as.png")
    page.mouse.click(440,329)
    page.keyboard.press("Home")
    page.keyboard.press("Shift+End")
    page.keyboard.type("sample")
    page.wait_for_timeout(200)
    page.screenshot(path="build-tools/prg-typed.png")
    with page.expect_download() as save:
        click(444,362)
    assert save.value.suggested_filename=="sample.prg"
    assert save.value.path().read_bytes()==b"set_mode"
    print("OK new PRG, completion and Save as")
    browser.close()
