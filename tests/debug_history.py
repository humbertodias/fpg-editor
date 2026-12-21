"""Exercise uninterrupted tracing and JSON downloads from the Qt browser build."""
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
    picker.value.set_files("samples/hello.prg")
    page.wait_for_timeout(650)
    page.mouse.click(910,51)
    with page.expect_file_chooser() as picker:
        page.get_by_role("button", name="Open folder").click()
    picker.value.set_files("samples/navigation")
    page.wait_for_timeout(1100)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text));
    }""")

    def export():
        with page.expect_download() as saved:
            page.keyboard.press("Alt+Shift+e")
        assert saved.value.suggested_filename.endswith(".debug.json")
        return json.loads(saved.value.path().read_text())

    page.mouse.click(357,226)
    page.keyboard.press("F5")
    page.wait_for_function(r"events.includes('@dbg\tE')")
    partial = export()
    assert partial["status"] == "running"
    assert partial["events"][-1]["kind"] == "pause"
    page.keyboard.press("F5")
    page.wait_for_function("events.includes('42')")
    page.locator("iframe[title=BennuGD]").wait_for(state="detached")
    page.mouse.click(357,226)
    report = export()
    assert report["status"] == "completed" and report["exitCode"] == 0
    assert report["program"] == "main.prg" and report["traceGaps"] == 0
    events = report["events"]
    assert [e["seq"] for e in events] == list(range(1,len(events)+1))
    assert [e["line"] for e in events if e["kind"]=="statement"] == [5,10,3,11]
    assert [e["process"] for e in events if e["kind"]=="ended"] == ["DOUBLE_SCORE","SHOW_SCORE","MAIN"]
    change = next(e for e in events if e.get("variable")=="private.TOTAL_POINTS")
    assert (change["before"],change["after"],change["file"],change["line"]) == ("0","42","src/tasks.inc",10)
    page.keyboard.press("Alt+Shift+h")
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/session-history.png")
    page.mouse.click(302,145)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/session-changes.png")
    page.mouse.click(447,145)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/session-timeline.png")
    assert not errors, errors
    browser.close()
