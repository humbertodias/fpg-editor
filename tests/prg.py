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

    upload(120,47,"samples/FPGsTester.prg")
    page.wait_for_timeout(400)
    page.screenshot(path="build-tools/prg.png")
    page.mouse.click(825,51)
    page.wait_for_timeout(400)
    page.screenshot(path="build-tools/prgsearch.png")
    original=Path("samples/FPGsTester.prg").read_bytes()
    assert download(185,51)==original
    click=page.mouse.click
    click(120,610)
    page.keyboard.type("depth")
    click(120,644)
    page.keyboard.type("color_depth")
    click(687,612)
    page.wait_for_timeout(250)
    page.screenshot(path="build-tools/prg-search.png")
    click(690,642)
    assert download(185,51)==original.replace(b"depth",b"color_depth")
    click(350,51)
    assert download(185,51)==original
    click(410,51)
    assert download(185,51)==original.replace(b"depth",b"color_depth")
    print("OK search, replace all, undo and redo")
    click(916,610)
    click(52,50)
    page.wait_for_timeout(300)
    page.keyboard.type("PROGRAM test;")
    assert download(185,51)==b"PROGRAM test;"
    click(505,50)
    assert download(185,51)==b"//PROGRAM test;"
    click(75,92)
    assert download(185,51)==original.replace(b"depth",b"color_depth")
    legacy=b"// caf\x82\r\nBEGIN\r\nEND\r\n"
    page.wait_for_timeout(650)
    page.screenshot(path="build-tools/prg-tabs.png")
    upload(115,51,{"name":"legacy.prg","mimeType":"application/octet-stream","buffer":legacy})
    assert download(185,51)==legacy
    print("OK tabs, comment, CP850 and CRLF")
    browser.close()
