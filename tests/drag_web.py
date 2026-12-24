"""Drop local files and drag selected records in the Qt WebAssembly UI."""
import base64
import gzip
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
    original = Path("samples/demo32.fpg").read_bytes()
    header = original[:8]

    def drop(x, y, files):
        payload = [(name, base64.b64encode(data).decode()) for name, data in files]
        accepted = page.evaluate("""([x,y,files]) => {
            const dt = new DataTransfer();
            for (const [name,data] of files)
                dt.items.add(new File([Uint8Array.from(atob(data), c => c.charCodeAt(0))], name));
            const target = document.elementFromPoint(x,y);
            for (const type of ['dragenter','dragover','drop']) {
                const event = new DragEvent(type, {dataTransfer: dt, bubbles: true,
                    cancelable: true, composed: true, clientX:x, clientY:y});
                target.dispatchEvent(event);
                if(!event.defaultPrevented) return false;
            }
            return true;
        }""", [x, y, payload])
        assert accepted
        page.wait_for_timeout(700)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(300)

    def save():
        with page.expect_download() as download:
            click(225, 47)
        return download.value.path().read_bytes()

    def drag(start, end, shift=False):
        page.mouse.move(*start)
        page.mouse.down()
        page.mouse.move(*end, steps=12)
        if shift:
            page.keyboard.down("Shift")
        page.wait_for_timeout(200)
        page.screenshot(path="build-tools/drag-indicator.png")
        page.mouse.up()
        if shift:
            page.keyboard.up("Shift")
        page.wait_for_timeout(350)

    drop(150, 200, [("target.fpg", gzip.compress(header)), ("source.fpg", original)])
    page.screenshot(path="build-tools/drag-open.png")
    assert save() == original
    size = 68 + 16*16*4
    first = original[8:8+size]
    drag((80, 150), (80, 260))
    page.screenshot(path="build-tools/drag-order.png")
    assert save() == header + original[8+size:] + first
    click(325, 47)
    assert save() == original
    click(75, 151)
    page.keyboard.press("Alt+ArrowDown")
    page.wait_for_timeout(350)
    assert save() == header + original[8+size:8+2*size] + first + original[8+2*size:]
    click(325, 47)
    assert save() == original
    click(75, 151)
    page.keyboard.down("Shift")
    click(75, 186)
    page.keyboard.up("Shift")
    drag((80, 151), (110, 744))
    page.screenshot(path="build-tools/drag-copy.png")
    page.keyboard.press("Enter")
    page.wait_for_timeout(400)
    assert gzip.decompress(save()) == original[:8+2*size]
    click(325, 47)
    click(320, 744)
    drag((80, 151), (110, 744), True)
    page.screenshot(path="build-tools/drag-move.png")
    page.keyboard.press("Enter")
    page.wait_for_timeout(400)
    assert gzip.decompress(save()) == original[:8+2*size]
    click(320, 744)
    assert save() == header + original[8+2*size:]
    click(325, 47)
    assert save() == original
    drop(110, 744, [("tile.map.gz", gzip.compress(Path("samples/demo32.map").read_bytes())),
                    ("invalid.png", b"invalid")])
    click(110, 744)
    imported = gzip.decompress(save())
    assert len(imported) == len(header) + size and imported[48:56] == b"tile.map"
    click(325, 47)
    assert gzip.decompress(save()) == header
    png = base64.b64decode(page.evaluate("""() => {
        const canvas = document.createElement("canvas");
        canvas.width = canvas.height = 1;
        const ctx = canvas.getContext("2d");
        ctx.fillStyle = "red";
        ctx.fillRect(0, 0, 1, 1);
        return canvas.toDataURL().split(",")[1];
    }"""))
    drop(120, 200, [("red.png", png), ("repeat.png", png)])
    imported = gzip.decompress(save())
    assert len(imported) == 8 + 2 * 68 and imported[48:55] == b"red.png", repr(imported[:180])
    click(325, 47)
    assert gzip.decompress(save()) == header
    assert not errors, errors
    browser.close()
