"""Check live undo, JSON round-trip and detached replay in Chrome."""
import json
from playwright.sync_api import sync_playwright

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width":1000,"height":760})
    page.set_default_timeout(12000)
    errors = []
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3100)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120,47)
    picker.value.set_files("samples/reverse.prg")
    page.wait_for_timeout(900)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text));
    }""")

    def step(key):
        page.evaluate("events.length=0")
        page.keyboard.press(key)
        page.wait_for_function(r"events.includes('@dbg\tE')")
        page.wait_for_timeout(140)
        return [s for s in page.evaluate("events") if s and "SCORE" in s]

    step("F5")
    step("F8")
    step("F7")
    step("F8")
    assert any(s.endswith("\t28") for s in step("F8"))
    assert any(s.endswith("\t4") for s in step("Alt+F8"))
    step("Shift+F7")
    with page.expect_download() as saved:
        page.keyboard.press("Alt+Shift+e")
    payload = saved.value.path().read_bytes()
    rows = json.loads(payload)["events"]
    assert rows[-1]["kind"] == "reverse" and rows[-1]["line"] == 8
    assert rows[-1]["variables"]["global.ITEMS[1]"] == "0"
    assert any(e["kind"] == "snapshot" for e in rows)
    assert any(e["kind"] == "restore" for e in rows)
    with page.expect_file_chooser() as picker:
        page.keyboard.press("Alt+Shift+i")
    picker.value.set_files({"name":"test.debug.json","mimeType":"application/json","buffer":payload})
    page.wait_for_timeout(700)
    page.screenshot(path="build-tools/replay.png")
    page.keyboard.press("Escape")
    page.wait_for_timeout(300)
    step("F8")
    assert any(s.endswith("\t28") for s in step("F8"))
    assert not errors, errors
    browser.close()
