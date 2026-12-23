"""Exercise palette exchange and remapping in Qt WebAssembly."""
from pathlib import Path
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
    original = Path("samples/demo8.fpg")
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files(str(original))
    page.wait_for_timeout(500)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(350)

    click(479, 47)
    page.screenshot(path="build-tools/pal-ui.png")

    def download(x, y):
        with page.expect_download() as saved:
            click(x, y)
        return saved.value.path().read_bytes()

    raw = original.read_bytes()
    pal = download(700, 505)
    assert pal == b"pal\x1a\r\n\0\0" + raw[8:776] + bytes(576)
    swapped = pal[:11] + pal[14:17] + pal[11:14] + pal[17:]

    def import_pal():
        with page.expect_file_chooser() as picker:
            click(270, 505)
        picker.value.set_files({"name": "swap.pal", "mimeType": "application/octet-stream",
                                "buffer": swapped})
        page.wait_for_timeout(450)
        assert download(700, 505) == swapped

    import_pal()
    with page.expect_file_chooser() as picker:
        click(413, 505)
    picker.value.set_files("samples/demo8.map")
    page.wait_for_timeout(450)
    assert download(700, 505)[8:776] == Path("samples/demo8.map").read_bytes()[48:816]
    click(712, 537)
    assert download(225, 47) == raw
    click(479, 47)
    import_pal()
    click(233, 537)
    click(627, 537)
    updated = download(225, 47)
    expected = bytearray(raw)
    expected[8:776] = swapped[8:776]
    offset = 1352
    for _ in range(3):
        points = int.from_bytes(raw[offset+60:offset+64], "little")
        offset += 64 + points * 4
        expected[offset:offset+256] = raw[offset:offset+256].translate(bytes.maketrans(b"\1\2", b"\2\1"))
        offset += 256
    assert updated == expected
    click(325, 47)
    assert download(225, 47) == raw
    click(378, 47)
    assert download(225, 47) == updated
    assert not errors, errors
    browser.close()
