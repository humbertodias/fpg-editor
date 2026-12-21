"""Run against the Qt WebAssembly build served on port 8175."""

from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    page.on("pageerror", lambda error: print(error))

    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3000)

    def upload(x, y, path):
        with page.expect_file_chooser() as picker:
            page.mouse.click(x, y)
        picker.value.set_files(path)
        page.wait_for_timeout(500)

    def download(x, y):
        with page.expect_download() as saved:
            page.mouse.click(x, y)
        return saved.value.path().read_bytes()

    page.evaluate("window.events=[]; window.addEventListener('message', e=>{if(e.data?.text || e.data?.code!==undefined) events.push(e.data)})")
    upload(120,47,"samples/hello.prg")
    page.keyboard.press("F9")
    page.wait_for_function("events.some(e=>e.code===0)")
    assert page.evaluate("events.some(e=>e.text==='Hello from BennuGD!')")
    page.wait_for_timeout(300)
    assert len(download(907,94)) > 100

    def run_source(name, source):
        upload(115, 49, {"name": name, "mimeType": "text/plain", "buffer": source.encode()})
        page.mouse.click(655,94)

    page.evaluate("events.length=0")
    run_source("broken.prg", "program broken;\nbegin\n bad_symbol;\nend")
    page.wait_for_timeout(1200)
    page.screenshot(path="build-tools/bennu-error.png")
    assert not page.evaluate("events.length")
    run_source("loop.prg", "program forever;\nbegin\n loop frame; end\nend")
    player = page.locator('iframe[title="BennuGD"]')
    player.wait_for(state="visible")
    page.wait_for_timeout(600)
    assert player.is_visible()
    page.mouse.click(740,94)
    player.wait_for(state="detached")
    browser.close()
