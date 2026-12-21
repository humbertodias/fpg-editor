"""Verify fault inspection, rollback and unsuccessful exit in the web player."""
import json
from playwright.sync_api import sync_playwright

source = b"""program fault_demo;
global int divisor;
begin
 divisor=0;
 divisor=42/divisor;
end
"""
with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(20000)
    errors = []
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3100)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
        page.wait_for_timeout(200)
        page.mouse.click(126, 84)
    picker.value.set_files({"name": "fault.prg", "mimeType": "text/plain", "buffer": source})
    page.wait_for_timeout(900)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text));
    }""")

    def pause(key, count=1):
        page.evaluate("events.length=0")
        page.keyboard.press(key)
        page.wait_for_function(r"count=>events.filter(s=>s==='@dbg\tE').length>=count", arg=count)
        page.wait_for_timeout(300)
        return page.evaluate("events")

    assert "@dbg\tB\tfault.prg\t4" in pause("F5")
    pause("F7")
    for attempt in range(2):
        events = pause("F5")
        assert "@dbg\tFAULT\tDivision by zero" in events
        assert "@dbg\tB\tfault.prg\t5" in events
        assert "@dbg\tV\tglobal\tDIVISOR\t0" in events
        if not attempt:
            pause("Shift+F7", 2)
    page.keyboard.press("F5")
    page.locator('iframe[title="BennuGD"]').wait_for(state="detached")
    page.mouse.click(350, 220)
    with page.expect_download() as saved:
        page.keyboard.press("Alt+Shift+e")
    report = json.loads(saved.value.path().read_bytes())
    faults = [row for row in report["events"] if row["kind"] == "exception"]
    assert len(faults) == 2 and all(row["line"] == 5 and row["stack"] for row in faults)
    assert report["status"] == "failed" and report["exitCode"] != 0
    assert not errors, errors
    browser.close()
