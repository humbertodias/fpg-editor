"""Run against the Qt WebAssembly build on port 8175."""
from playwright.sync_api import sync_playwright

source = b"""program context_demo; global int score_counter;
function int twice(int points)
begin
    return points * 2;
end
process show_score(int score)
private int result;
begin
    result = twice(score);
    result++;
end
begin
    show_score(21);
    loop
        score_counter++;
    end
end
"""

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(10000)
    errors = []
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.add_init_script("delete window.showOpenFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3100)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files({"name":"context.prg", "mimeType":"text/plain",
                            "buffer":source})
    page.wait_for_timeout(700)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text));
    }""")

    def snapshot(action, line=None):
        page.evaluate("events.length=0")
        if isinstance(action, str):
            page.keyboard.press(action)
        else:
            page.mouse.click(*action)
        try:
            page.wait_for_function(r"events.filter(e=>e==='@dbg\tE').length >= " +
                                   ("2" if action == "ControlOrMeta+F10" else "1"))
        except Exception:
            page.screenshot(path="build-tools/context-failed.png")
            print(page.evaluate("events.slice(0,8)"), errors)
            raise
        events = page.evaluate("events")
        if line:
            assert f"@dbg\tB\tcontext.prg\t{line}" in events
        page.wait_for_timeout(250)
        return events

    page.mouse.click(132, 176)
    snapshot("ControlOrMeta+F10", 4)
    caller = snapshot((155, 534), 9)
    assert "@dbg\tV\tprivate\tSCORE\t21" in caller
    assert "@dbg\tV\tprivate\tRESULT\t0" in caller
    page.mouse.click(774, 534)
    assert "@dbg\tW\tprivate\tRESULT" in snapshot("Alt+F9", 9)
    main = snapshot((448, 554), 13)
    assert not any(str(e).startswith("@dbg\tV\tprivate\t") for e in main)
    hit = snapshot("F5", 10)
    assert any(str(e).startswith("@dbg\tD\t") for e in hit)
    assert "@dbg\tV\tprivate\tRESULT\t42" in hit
    page.mouse.click(774, 534)
    assert "@dbg\tW\tprivate\tRESULT" not in snapshot("Alt+F9", 10)
    page.keyboard.press("F5")
    page.wait_for_timeout(500)
    assert "@dbg\tM" in snapshot((655, 93))
    page.mouse.click(735, 93)
    page.locator("iframe[title=BennuGD]").wait_for(state="detached")
    assert not errors, errors
    browser.close()
