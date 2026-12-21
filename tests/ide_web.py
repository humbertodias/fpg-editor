"""Open project editors with one click and run from the FPG tab in Chrome."""
from zipfile import ZipFile
from playwright.sync_api import sync_playwright

archive = "build-tools/qt-project.zip"
with ZipFile(archive, "w") as z:
    z.write("samples/catch.prg", "main.prg")
    z.writestr("lib/utils.inc", "// helper")
    for name in ["demo32.fpg", "demo32.map", "letters.fnt", "letters32.fnx"]:
        z.write("samples/" + name, "assets/" + name)

with sync_playwright() as p:
    browser = p.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport=dict(width=1360, height=850))
    errors = []
    page.on("pageerror", lambda error: errors.append(error.stack))
    page.set_default_timeout(10000)
    page.add_init_script("delete window.showOpenFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3100)
    assert page.title() == "div-ide"
    page.screenshot(path="build-tools/qt-start.png")
    page.mouse.click(237, 52)
    page.wait_for_timeout(250)
    page.mouse.click(267, 87)
    with page.expect_file_chooser() as picker:
        page.get_by_role("button", name="Import ZIP").click()
    picker.value.set_files(archive)
    page.wait_for_timeout(1450)
    page.screenshot(path="build-tools/qt-project.png")
    for y in [224, 401, 428, 371, 341, 371, 341]:
        page.mouse.click(105, y)
        page.wait_for_timeout(450)
    page.keyboard.press("F9")
    player = page.locator('iframe[title="BennuGD"]')
    player.wait_for(state="visible")
    page.wait_for_timeout(1700)
    box = player.bounding_box()
    assert box["x"] > 850 and box["width"] > 200 and box["y"] > 90, box
    assert player.evaluate("f=>f.contentDocument.querySelector('canvas').width") == 320
    page.screenshot(path="build-tools/qt-asset-run.png")
    # Switch with all editors open and verify the game instance survives.
    page.evaluate("window.previousPlayer = document.querySelector('iframe[title=BennuGD]')")
    page.mouse.click(410, 50)
    page.wait_for_timeout(300)
    page.mouse.click(446, 118)
    page.wait_for_function("document.documentElement.lang === 'pt'")
    page.wait_for_timeout(400)
    page.screenshot(path="build-tools/lang-project.png")
    assert player.evaluate("frame => frame === window.previousPlayer")
    page.mouse.click(490, 50)
    page.wait_for_timeout(300)
    page.mouse.click(500, 89)
    page.wait_for_function("document.documentElement.lang === 'en'")
    session = page.evaluate("""() => new Promise(resolve => {
        const db = indexedDB.open('fpg-editor-projects');
        db.onsuccess = () => {
            const req = db.result.transaction('projects').objectStore('projects').getAll();
            req.onsuccess = () => resolve(req.result[0].session);
        };
    })""")
    assert session["active"] == "assets/demo32.fpg", session
    assert sorted(tab["path"] for tab in session["tabs"]) == [
        "assets/demo32.fpg", "assets/demo32.map", "assets/letters.fnt",
        "assets/letters32.fnx", "lib/utils.inc", "main.prg"], session
    page.mouse.click(100, 255)
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/qt-run.png")
    page.mouse.click(1136, 94)
    player.wait_for(state="detached")
    assert not errors, errors
    browser.close()
