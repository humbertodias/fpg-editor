"""Chrome integration test for the project library on port 8175."""
from pathlib import Path
from zipfile import ZipFile
from playwright.sync_api import sync_playwright

assets = ["demo32.fpg","demo32.map","letters.fnt","letters32.fnx"]
archive = Path("build-tools/library.zip")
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
    shot("tree")

    page.wait_for_function("window.bennuFiles?.size===5")
    def export():
        with page.expect_download() as downloaded:
            click(700,507)
        return ZipFile(downloaded.value.path())
    with export() as z:
        for name in assets:
            assert z.read("assets/"+name)==(Path("samples")/name).read_bytes()
        assert "empty/" in z.namelist()
        assert z.comment==b"BennuGD:main.prg"
    click(412,507)
    click(463,305)
    page.keyboard.type("scripts")
    page.wait_for_timeout(300)
    shot("typed")
    page.keyboard.press("Enter")
    page.wait_for_timeout(600)
    shot("folder")
    click(270,507)
    click(463,305)
    page.keyboard.type("scripts/game.inc")
    page.keyboard.press("Enter")
    page.wait_for_timeout(700)
    shot("new")
    page.keyboard.type("// persisted")
    click(184,52)
    page.wait_for_timeout(700)
    shot("saved")
    library()
    page.get_by_role("button",name="library",exact=False).first.wait_for()
    shot("library")
    page.get_by_role("button",name="library",exact=False).first.click()
    page.wait_for_timeout(700)
    shot("restored")
    assert page.evaluate("bennuFiles.get('scripts/game.inc')?.text()")=="// persisted"
    click(310,229)
    click(556,542)
    page.wait_for_timeout(600)
    shot("fpg")
    click(515,603)
    page.keyboard.press("End")
    page.keyboard.type("2")
    click(902,605)
    click(228,72)
    click(909,51)
    click(310,251)
    click(556,542)
    page.wait_for_timeout(650)
    shot("map")
    click(311,143)
    click(729,608)
    page.wait_for_timeout(500)
    click(909,51)
    click(310,270)
    click(556,542)
    page.wait_for_timeout(650)
    shot("font")
    assert not errors, errors
    click(914,472)
    click(710,510)
    click(850,49)
    click(909,51)
    click(310,291)
    click(556,542)
    click(914,472)
    click(710,510)
    click(850,49)
    click(909,51)
    with export() as z:
        assert b"Ruby2" in z.read("assets/demo32.fpg")
        for name in assets[1:]:
            assert z.read("assets/"+name)!=(Path("samples")/name).read_bytes(), name
        assert z.read("scripts/game.inc")==b"// persisted"
    assert not errors, errors
    library()
    page.once("dialog",lambda d: d.accept("Blank"))
    page.get_by_role("button",name="New project").click()
    page.wait_for_function("window.bennuFiles?.has('main.prg')")
    assert "program main;" in page.evaluate("bennuFiles.get('main.prg').text()")
    assert not errors, errors
    browser.close()
