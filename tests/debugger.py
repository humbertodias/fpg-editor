from playwright.sync_api import sync_playwright
with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width":1000,"height":760})
    page.set_default_timeout(9000)
    errors=[]
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.on("response", lambda res: errors.append(res.url)
            if res.status >= 400 and not res.url.endswith("/favicon.ico") else None)
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    def click(x,y):
        page.mouse.click(x,y)
        page.wait_for_timeout(380)
    def shot(name):
        page.screenshot(path="build-tools/nav-"+name+".png")
    def library():
        page.goto("http://127.0.0.1:8175/editor.html")
        page.wait_for_timeout(3100)
        with page.expect_file_chooser() as picker:
            page.mouse.click(120,47)
        picker.value.set_files("samples/hello.prg")
        page.wait_for_timeout(650)
        click(910,51)
        page.locator("dialog").wait_for(state="visible")
    # A condition on an array-of-structures example must skip two hits.
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3100)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120,47)
    picker.value.set_files("samples/inspect.prg")
    page.wait_for_timeout(700)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text));
    }""")
    page.mouse.click(35,338,button="right")
    page.wait_for_timeout(400)
    click(455,332)
    page.keyboard.type("rounds == 2")
    page.keyboard.press("Enter")
    page.wait_for_timeout(500)
    click(172,300)
    page.keyboard.press("F5")
    page.wait_for_function(r"events.includes('@dbg\tE')")
    page.keyboard.press("F5")
    page.wait_for_function(r"events.filter(e=>e==='@dbg\tE').length===4")
    events=page.evaluate("events")
    assert '10' in events and '11' in events and '12' not in events
    assert "@dbg\tV\tglobal\tTEAM[1].SCORES[2]\t10" in events
    shot("condition")
    click(733,88)
    library()
    with page.expect_file_chooser() as picker:
        page.get_by_role("button", name="Open folder").click()
    picker.value.set_files("samples/navigation")
    page.wait_for_timeout(1100)
    shot("start")
    def press(key):
        page.keyboard.press(key)
        page.wait_for_timeout(400)
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message", e=>events.push(e.data?.text || e.data?.code));
    }""")
    click(357,226)
    def pause(key, path, line):
        page.evaluate("events.length=0")
        press(key)
        page.wait_for_function(r"events.includes('@dbg\tE')")
        events = page.evaluate("events")
        assert f"@dbg\tB\t{path}\t{line}" in events, events[:6]
        return events

    pause("F5","main.prg",5)
    pause("F8","src/tasks.inc",10)
    click(249,335)  # Toggle line 11 in the gutter.
    events = pause("F8","src/tasks.inc",3)
    frames = [e.split("\t")[2] for e in events if str(e).startswith("@dbg\tF\t")]
    assert frames == ["DOUBLE_SCORE","SHOW_SCORE","MAIN"], frames
    assert len([e for e in events if str(e).startswith("@dbg\tP\t")]) == 3
    assert "@dbg\tV\tprivate\tPOINTS\t21" in events
    shot("stack")
    events = pause("F5","src/tasks.inc",11)
    assert "@dbg\tV\tprivate\tTOTAL_POINTS\t42" in events
    press("F5")
    page.wait_for_function("events.includes('42')")
    page.locator("iframe[title=BennuGD]").wait_for(state="detached")
    assert page.evaluate("""Object.keys(localStorage).some(k=>k.startsWith('debug/') &&
                         JSON.parse(localStorage[k])['11']==='')""")
    click(571,126)  # Close tasks.inc. Its breakpoint should still be armed.
    click(357,226)
    pause("F5","main.prg",5)
    pause("F5","src/tasks.inc",11)
    click(733,88)  # Stop
    click(249,335)  # Clear breakpoint
    click(340,318)
    pause("F5","main.prg",5)
    pause("F8","src/tasks.inc",10)
    pause("F8","src/tasks.inc",3)
    pause("Shift+F8","src/tasks.inc",11)
    click(733,88)
    click(340,318)
    pause("F5","main.prg",5)
    pause("F8","src/tasks.inc",10)
    events=pause("F10","src/tasks.inc",11)
    assert "@dbg\tV\tprivate\tTOTAL_POINTS\t42" in events
    page.evaluate("events.length=0")
    page.mouse.dblclick(763,534)
    page.wait_for_timeout(400)
    click(457,332)
    page.keyboard.press("Home")
    page.keyboard.press("Shift+End")
    page.keyboard.type("71")
    page.keyboard.press("Enter")
    page.wait_for_function(r"events.includes('@dbg\tV\tprivate\tTOTAL_POINTS\t71')")
    click(61,495)
    page.wait_for_function("events.includes('71')")
    assert not errors, errors
    browser.close()
