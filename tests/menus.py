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
    click=page.mouse.click
    def capture(key):
        page.wait_for_timeout(350)
        page.screenshot(path="build-tools/"+key+".png")
    click(320,12)
    capture("sort")
    page.keyboard.press("Escape")
    click(541,47)
    capture("palette")
    original=Path("samples/demo8.fpg").read_bytes()
    click(665,299)
    page.keyboard.press("ArrowUp")
    click(638,537)
    page.wait_for_timeout(400)
    saved=download(225,47)
    expected=bytearray(original)
    expected[11]+=1
    assert saved==expected, "palette edit changed unexpected bytes"
    click(330,47)
    assert download(225,47)==original
    click(430,47)
    assert download(225,47)==saved
    click(320,12)
    page.wait_for_timeout(300)
    click(387,150)
    page.wait_for_timeout(300)
    ordered=download(225,47)
    assert ordered[1360:1365]==b"Ocean" and ordered[11]==expected[11]
    click(330,47)
    assert download(225,47)==saved
    click(330,47)
    assert download(225,47)==original
    click(430,47)
    click(430,47)
    assert download(225,47)==ordered
    click(704,47)
    capture("details")
    click(635,47)
    capture("icons")
    print("OK palette, sorting and history")
    browser.close()
