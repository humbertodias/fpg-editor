"""Exercise MAP import, ZIP downloads and clipboard undo in Qt WebAssembly."""
import zipfile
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
    page.context.grant_permissions(["clipboard-read", "clipboard-write"])
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files("samples/demo32.fpg")
    page.wait_for_timeout(500)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 698)
    picker.value.set_files(["samples/demo32.map", "samples/demo-f16.map"])
    page.wait_for_timeout(600)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(250)

    click(85, 145)
    page.keyboard.down("Shift")
    click(85, 280)
    page.keyboard.up("Shift")
    for index, ext in enumerate(["png", "bmp", "map", "cpt"]):
        click(180, 11)
        click(242, 146)
        for _ in range(index):
            page.keyboard.press("ArrowDown")
        page.screenshot(path="build-tools/transfer-dialog.png")
        with page.expect_download() as download:
            click(480, 385)
        with zipfile.ZipFile(download.value.path()) as archive:
            codes = [1, 2, 3, 4] if ext == "cpt" else [1, 2, 3, 4, 7]
            assert archive.namelist() == [f"{code}.{ext}" for code in codes]
            signature = {"png": b"\x89PNG", "bmp": b"BM", "map": b"m32", "cpt": b"CTRL-PTS\n"}
            assert all(archive.read(name).startswith(signature[ext]) for name in archive.namelist())
            assert archive.testzip() is None

    def save():
        with page.expect_download() as download:
            click(225, 47)
        return download.value.path().read_bytes()

    before = save()
    click(85, 145)
    click(180, 11)
    click(225, 173)
    click(180, 11)
    click(225, 200)
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/transfer-end.png")
    pasted = save()
    assert pasted.startswith(before) and b"Clipboard" in pasted[len(before):]
    click(325, 47)
    assert save() == before
    assert not errors, errors
    browser.close()

