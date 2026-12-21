"""Chrome integration test for path changes and session recovery on port 8175."""
from pathlib import Path
from zipfile import ZipFile
from playwright.sync_api import sync_playwright

assets = ["demo32.fpg","demo32.map","letters.fnt","letters32.fnx"]
archive = Path("build-tools/explorer.zip")
with ZipFile(archive,"w") as z:
    z.writestr("main.prg", "program demo;\nbegin\n frame;\nend\n")
    z.writestr("empty/", b"")
    for name in assets:
        z.write(Path("samples")/name, "assets/"+name)

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width":1000,"height":760})
    page.set_default_timeout(9000)
    errors=[]
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.on("console", lambda msg: print(msg.text[:180]) if msg.type=="error" else None)
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    def click(x,y):
        page.mouse.click(x,y)
        page.wait_for_timeout(380)
    def shot(name):
        page.screenshot(path="build-tools/lib-"+name+".png")
    def library():
        page.goto("http://127.0.0.1:8175/editor.html")
        page.wait_for_timeout(3100)
        with page.expect_file_chooser() as picker:
            page.mouse.click(120,47)
        picker.value.set_files("samples/hello.prg")
        page.wait_for_timeout(650)
        click(910,51)
        page.locator("dialog").wait_for(state="visible")
    library()
    with page.expect_file_chooser() as picker:
        page.get_by_role("button", name="Import ZIP").click()
    picker.value.set_files(archive)
    page.wait_for_timeout(1000)
    click(245,155)
    def debug_keys():
        return page.evaluate("Object.keys(localStorage).filter(k=>k.startsWith('debug/'))")
    original=debug_keys()
    assert len(original)==1, original
    click(72,614)
    shot("rename")
    click(470,332)
    page.keyboard.press("Home")
    page.keyboard.press("Shift+End")
    page.keyboard.type("game.prg")
    page.keyboard.press("Enter")
    page.wait_for_timeout(600)
    shot("renamed")
    renamed=debug_keys()
    assert len(renamed)==1 and renamed!=original, renamed
    click(170,614)
    shot("move")
    click(565,330)
    page.keyboard.press("End")
    page.keyboard.press("Enter")
    click(445,365)
    page.wait_for_timeout(600)
    shot("moved")
    assert len(debug_keys())==1 and debug_keys()!=renamed
    click(110,178)
    click(65,645)
    shot("confirm")
    assert page.evaluate("bennuFiles.has('empty/game.prg') && !bennuFiles.has('main.prg')")
    click(563,362)
    assert page.evaluate("bennuFiles.has('assets/demo32.fpg')")
    click(65,645)
    click(479,362)
    page.wait_for_function("!bennuFiles.has('assets/demo32.fpg')")
    click(314,224)
    page.keyboard.type("// recovered")
    page.wait_for_timeout(1300)
    library()
    page.get_by_role("button",name="explorer",exact=False).first.click()
    page.wait_for_timeout(1200)
    shot("reopened")
    assert page.evaluate("!bennuFiles.has('assets/demo32.fpg')")
    assert "// recovered" in page.evaluate("bennuFiles.get('empty/game.prg').text()")
    page.keyboard.type("!")
    page.wait_for_timeout(1200)
    assert "// recovered!" in page.evaluate("bennuFiles.get('empty/game.prg').text()")
    with page.expect_download() as downloaded:
        click(175,644)
    with ZipFile(downloaded.value.path()) as z:
        assert z.comment==b"BennuGD:empty/game.prg"
        assert "assets/demo32.fpg" not in z.namelist()
        assert "main.prg" not in z.namelist()
    assert not errors,errors
    browser.close()
