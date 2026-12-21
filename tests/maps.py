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

    upload(120,47,"samples/demo32.map")
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/map.png")
    click=page.mouse.click
    click(310,143)
    click(543,69)
    click(670,69)
    click(724,611)
    page.wait_for_timeout(300)
    source=Path("samples/demo32.map").read_bytes()
    edited=download(215,47)
    assert edited==source[:54]+bytes([0,0,255,255])+source[58:], "Unexpected pixel data"
    click(308,47)
    assert download(215,47)==source
    click(380,47)
    assert download(215,47)==edited
    upload(120,47,{"name":"saved.map","mimeType":"application/octet-stream","buffer":edited})
    click(812,611)
    assert download(215,47)==edited
    print("OK pencil, undo, redo, MAP download and reopen")
    for path in sorted(Path("samples").glob("*.map")):
        page.reload()
        page.wait_for_timeout(3000)
        upload(120,47,str(path))
        page.keyboard.press("Escape")
        page.wait_for_timeout(300)
        assert download(215,47)==path.read_bytes(), path
        page.wait_for_timeout(350)
        upload(120,47,str(path.with_suffix(".fpg")))
        click(380,12)
        page.wait_for_timeout(250)
        assert download(415,92)==path.read_bytes(), path
        print("OK",path)
    browser.close()
