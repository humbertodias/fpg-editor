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

    upload(120,47,"samples/letters32.fnx")
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/font.png")
    from struct import unpack_from
    click = page.mouse.click
    raw=Path("samples/letters32.fnx").read_bytes()
    assert download(868,50)==raw
    click(116,210)  # 0x41
    assert download(795,376).startswith(b"\x89PNG")
    assert download(882,541).startswith(b"\x89PNG")
    click(705,438)
    click(710,507)
    edited=download(868,50)
    entry=12+65*28
    assert unpack_from("<7i",edited,entry)[:6]==(5,7,7,8,-1,0)
    click(220,51)
    assert download(868,50)==raw
    click(305,51)
    assert download(868,50)==edited
    click(608,343)
    page.wait_for_timeout(600)
    page.screenshot(path="build-tools/font-pixels.png")
    click(427,234)
    click(726,611)
    page.wait_for_timeout(300)
    changed=download(868,50)
    assert changed!=edited
    pos=unpack_from("<I",edited,entry+24)[0]
    assert changed[:pos]==edited[:pos] and changed[pos+140:]==edited[pos+140:]
    print("OK metrics, undo, redo, pixels and PNG")
    for path in sorted(Path("samples").glob("letters.fn*"))+sorted(Path("samples").glob("letters*.fnx")):
        page.reload()
        page.wait_for_timeout(3000)
        upload(120,47,str(path))
        assert download(868,50)==path.read_bytes(), path
        print("OK",path)
    browser.close()
