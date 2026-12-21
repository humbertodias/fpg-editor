"""Breakpoint management and project watches in Qt WebAssembly on port 8175."""
from pathlib import Path
from tempfile import TemporaryDirectory
from playwright.sync_api import sync_playwright

with TemporaryDirectory() as tmp, sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    errors = []
    page.set_default_timeout(10000)
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")

    def press(key):
        page.keyboard.press(key)
        page.wait_for_timeout(400)

    def click(x, y):
        page.mouse.click(x, y)
        page.wait_for_timeout(350)

    def project(name):
        folder = Path(tmp) / name
        folder.mkdir(exist_ok=True)
        (folder/"main.prg").write_bytes(Path("samples/inspect.prg").read_bytes())
        page.goto("http://127.0.0.1:8175/editor.html")
        page.wait_for_timeout(3100)
        with page.expect_file_chooser() as picker:
            page.mouse.click(120,47)
        picker.value.set_files("samples/hello.prg")
        page.wait_for_timeout(650)
        click(910,51)
        with page.expect_file_chooser() as picker:
            page.get_by_role("button", name="Open folder").click()
        picker.value.set_files(folder)
        page.wait_for_timeout(1100)
        click(335,370)

    def settings(prefix):
        return page.evaluate("""prefix=>Object.keys(localStorage)
            .filter(k=>k.startsWith(prefix+'/')).map(k=>JSON.parse(localStorage[k]))""", prefix)

    project("alpha")
    press("Alt+b")
    click(470,255)
    page.keyboard.type("MAIN")
    click(468,355)
    press("ArrowUp")
    click(480,390)
    page.keyboard.type("round {rounds}")
    click(577,445)
    point = settings("debug")[0]["13"]
    assert point["interval"] == 2 and point["log"] == "round {rounds}", point
    press("Alt+Shift+w")
    click(430,262)
    page.keyboard.type("rounds + 10")
    click(486,445)
    assert settings("debug-watches") == [{"expressions":["rounds + 10"]}]
    project("beta")
    press("Alt+Shift+w")
    click(430,262)
    page.keyboard.type("rounds + 20")
    click(486,445)
    assert sorted(x["expressions"][0] for x in settings("debug-watches")) == ["rounds + 10","rounds + 20"]
    project("alpha")
    page.evaluate("""() => {
        window.events=[];
        window.addEventListener("message",e=>events.push(e.data?.text));
    }""")
    press("F5")
    page.wait_for_function(r"events.includes('@dbg\tE')")
    page.screenshot(path="build-tools/breakpoint-watches.png")
    press("F5")
    page.wait_for_function("events.includes('12')")
    page.locator("iframe[title=BennuGD]").wait_for(state="detached")
    page.screenshot(path="build-tools/breakpoint-output.png")
    click(340,370)
    press("Alt+Shift+b")
    page.screenshot(path="build-tools/breakpoint-list.png")
    click(540,500)
    assert settings("debug")[0]["13"]["enabled"] is False
    click(427,500)
    assert settings("debug")[0]["13"]["enabled"] is True
    click(643,500)
    assert not settings("debug")
    assert not errors, errors
    browser.close()
