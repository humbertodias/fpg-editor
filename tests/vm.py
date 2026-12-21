"""Replay across a return, then restore a snapshot in a fresh WebAssembly VM."""
import base64
import json
import zlib
from playwright.sync_api import sync_playwright

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(12000)
    errors = []
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3100)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
        page.wait_for_timeout(200)
        page.mouse.click(126, 84)
    picker.value.set_files("samples/vm.prg")
    page.wait_for_timeout(900)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text));
    }""")

    def stop(key, line, count=1):
        page.evaluate("events.length=0")
        page.keyboard.press(key)
        page.wait_for_function(r"n=>events.filter(s=>s==='@dbg\tE').length>=n", arg=count)
        page.wait_for_timeout(260)
        rows = page.evaluate("events.filter(s=>s)")
        assert [r for r in rows if r.startswith("@dbg\tB\t")][-1].endswith("\t"+str(line)), rows[-6:]
        return rows

    def finish():
        page.evaluate("events.length=0")
        page.keyboard.press("F5")
        page.locator('iframe[title="BennuGD"]').wait_for(state="detached")
        assert page.evaluate("events.filter(s=>s==='42').length") == 1
        page.wait_for_timeout(400)

    stop("F5", 23)
    stop("F8", 16)
    stop("F8", 17)
    stop("F8", 18)
    stop("F8", 19)
    stop("F8", 7)
    stop("F7", 7)
    with page.expect_download() as saved:
        page.keyboard.press("Alt+Shift+e")
    payload = saved.value.path().read_bytes()
    checkpoint = json.loads(payload)["events"][-1]["vm"]
    image = zlib.decompress(base64.b64decode(checkpoint["image"])[4:])
    assert image.startswith(b"BVM1") and b"total" in image
    bundle = zlib.decompress(base64.b64decode(checkpoint["bundle"]))
    assert bundle.startswith(b"BRS1") and b"DEV1" in bundle
    assert checkpoint["step"] == 6
    assert len(checkpoint["readings"]) == 32
    stop("F8", 20)
    stop("Alt+F8", 7, 2)
    assert page.locator('iframe[title="BennuGD"]').count() == 1
    stop("Alt+F8", 19, 2)
    stop("Shift+F7", 7, 2)
    finish()

    page.mouse.click(350, 221)
    stop("F5", 23)
    def restore(data):
        with page.expect_file_chooser() as picker:
            page.keyboard.press("Alt+Shift+i")
        picker.value.set_files({"name": "vm.debug.json", "mimeType": "application/json", "buffer": data})
        page.wait_for_timeout(600)
        page.screenshot(path="build-tools/vm-import.png")
        page.evaluate("events.length=0")
        page.mouse.click(490, 161)  # Restore VM
        page.wait_for_function(r"events.some(s=>s?.startsWith('@dbg\tVM\t6\t'))")
        page.wait_for_timeout(350)

    # A failed comparison must leave the original player usable.
    broken = json.loads(payload)
    # Exercise candidate comparison with a legacy, checksum-free checkpoint.
    target = broken["events"][-1]["vm"]
    assert target["version"] == 2 and len(target.pop("checksum")) == 64
    target["version"] = 1
    target["path"] = "0" * 16
    restore(json.dumps(broken).encode())
    page.keyboard.press("Escape")
    page.wait_for_timeout(300)
    stop("F8", 16)
    restore(payload)
    assert "@dbg\tV\tprivate\tRESULT\t42" in stop("F8", 20)
    finish()
    assert not errors, errors
    browser.close()
