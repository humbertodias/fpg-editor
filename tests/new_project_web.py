"""Create a starter project, check IndexedDB and run it in Game Preview."""
from base64 import b64encode
from playwright.sync_api import sync_playwright

with sync_playwright() as p:
    browser = p.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport=dict(width=1360, height=850))
    page.set_default_timeout(10000)
    page.on("pageerror", lambda error: print(error.stack))
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3200)
    page.mouse.click(44, 52)
    page.wait_for_timeout(250)
    page.mouse.click(76, 184)
    page.wait_for_timeout(400)
    page.keyboard.type("My Game")
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/new-dialog.png")
    page.keyboard.press("Enter")
    page.wait_for_function("globalThis.bennuFiles?.has('main.prg')")
    assert page.evaluate("[...bennuDirs].sort()") == ["assets", "code"]
    page.wait_for_timeout(1100)
    saved = page.evaluate("""() => new Promise(resolve => {
        const db = indexedDB.open('fpg-editor-projects');
        db.onsuccess = () => {
            const req = db.result.transaction('projects').objectStore('projects').getAll();
            req.onsuccess = () => {
                const project = req.result[0];
                resolve([project.root, project.entry, [...project.dirs].sort()]);
            };
        };
    })""")
    assert saved == ["My Game", "main.prg", ["assets", "code"]], saved
    # Check placement from insertion, before Qt's next preview timer tick.
    page.evaluate("""() => {
        window.firstPlayerBox = null;
        const observer = new MutationObserver(() => {
            const player = document.querySelector('iframe[title="BennuGD"]');
            if (!player || !player.checkVisibility({opacityProperty: true, visibilityProperty: true})) return;
            window.firstPlayerBox = player.getBoundingClientRect().toJSON();
            observer.disconnect();
        });
        observer.observe(document.body, {childList: true, subtree: true, attributes: true, attributeFilter: ['style']});
    }""")
    page.keyboard.press("F9")
    player = page.locator('iframe[title="BennuGD"]')
    player.wait_for(state="visible")
    page.wait_for_function("window.firstPlayerBox !== null")
    first = page.evaluate("window.firstPlayerBox")
    assert first["x"] > 850 and first["width"] > 200 and first["y"] > 90, first
    page.wait_for_timeout(1700)
    page.screenshot(path="build-tools/new-project.png")
    assert player.evaluate("f=>f.contentDocument.querySelector('canvas').width") == 320
    normal = player.bounding_box()
    page.mouse.click(1336, 136)
    page.wait_for_function("document.querySelector('iframe[title=BennuGD]').offsetWidth > 1100")
    page.wait_for_timeout(350)
    expanded = player.bounding_box()
    page.screenshot(path="build-tools/max-live.png")
    assert player.evaluate("f=>f.contentDocument.querySelector('canvas').width") == 320
    player.content_frame.locator("canvas").click()
    page.keyboard.press("Escape", delay=250)
    player.wait_for(state="detached")
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/preview-max.png")

    # Check for the starter program's light text, not the idle F9 hint.
    def check_frame(box):
        png = b64encode(page.screenshot(clip=box)).decode()
        assert page.evaluate("""async png => {
            const img = new Image();
            img.src = 'data:image/png;base64,' + png;
            await img.decode();
            const canvas = document.createElement('canvas');
            canvas.width = img.width;
            canvas.height = img.height;
            const ctx = canvas.getContext('2d');
            ctx.drawImage(img, 0, 0);
            const pixels = ctx.getImageData(0, 0, img.width, img.height).data;
            return pixels.some((v,i) => i % 4 === 0 && v > 210 && pixels[i+1] > 220);
        }""", png)

    check_frame(expanded)
    page.mouse.click(1336, 136)
    page.wait_for_timeout(500)
    check_frame(normal)
    page.keyboard.press("F9")
    player.wait_for(state="visible")
    page.wait_for_timeout(1200)
    page.mouse.click(1136, 94)
    player.wait_for(state="detached")
    page.wait_for_timeout(400)
    page.mouse.click(80, 198, button="right")
    page.wait_for_timeout(350)
    page.screenshot(path="build-tools/folder-menu.png")
    page.mouse.click(125, 211)
    page.wait_for_timeout(350)
    page.keyboard.type("helper.inc")
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/folder-create.png")
    page.keyboard.press("Enter")
    page.wait_for_function("bennuFiles.has('code/helper.inc')")
    page.wait_for_timeout(600)
    page.mouse.click(80, 311, button="right")
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/folder-import.png")
    with page.expect_file_chooser() as picker:
        page.mouse.click(130, 351)
    picker.value.set_files(["samples/demo32.map", "samples/demo32.fpg"])
    page.wait_for_function("bennuFiles.has('assets/demo32.map') && bennuFiles.has('assets/demo32.fpg')")
    page.wait_for_timeout(1000)
    page.screenshot(path="build-tools/folder-result.png")
    page.mouse.click(451, 136)
    page.wait_for_timeout(300)
    page.mouse.click(328, 136)
    page.wait_for_timeout(1200)
    page.screenshot(path="build-tools/folder-closed.png")

    def project_state():
        return page.evaluate("""() => new Promise(resolve => {
            const db = indexedDB.open('fpg-editor-projects');
            db.onsuccess = () => {
                const req = db.result.transaction('projects').objectStore('projects').getAll();
                req.onsuccess = () => {
                    const p = req.result[0];
                    resolve([p.session, [...p.files.keys()].sort()]);
                };
            };
        })""")

    session, files = project_state()
    assert not session["tabs"] and not session["active"], session
    assert files == ["assets/demo32.fpg", "assets/demo32.map", "code/helper.inc", "main.prg"]
    page.mouse.click(80, 255)
    page.wait_for_timeout(1200)
    assert project_state()[0]["active"] == "main.prg"

    def context(y, offset):
        page.mouse.click(80, y, button="right")
        page.wait_for_timeout(250)
        page.mouse.click(130, y + offset)
        page.wait_for_timeout(350)

    context(225, 95)
    page.keyboard.type("tools.inc", delay=50)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/path-rename.png")
    page.keyboard.press("Enter")
    page.wait_for_timeout(450)
    page.screenshot(path="build-tools/path-after.png")
    page.wait_for_function("bennuFiles.has('code/tools.inc')")
    context(225, 122)
    page.mouse.click(755, 404)
    page.wait_for_timeout(300)
    page.keyboard.press("Home")
    page.keyboard.press("Enter")
    page.wait_for_timeout(200)
    page.screenshot(path="build-tools/path-move.png")
    page.wait_for_function("bennuFiles.has('tools.inc')")
    context(198, 149)
    page.screenshot(path="build-tools/path-delete.png")
    page.keyboard.press("Escape")
    page.wait_for_timeout(350)
    assert page.evaluate("bennuDirs.has('code')")
    context(198, 149)
    page.mouse.click(676, 436)
    page.wait_for_function("!bennuDirs.has('code')")
    page.wait_for_timeout(900)
    assert project_state()[1] == ["assets/demo32.fpg", "assets/demo32.map", "main.prg", "tools.inc"]
    browser.close()
