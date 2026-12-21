"""Run against the Qt WebAssembly build served on port 8175."""
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    page.on("pageerror", lambda error: print(error))
    page.on("console", lambda msg: print(msg.text[:180]))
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

    upload(120,47,"samples/demo8.fpg")
    page.screenshot(path="build-tools/english.png")
    page.mouse.click(303,12)
    page.wait_for_timeout(250)
    page.screenshot(path="build-tools/languages.png")
    page.mouse.click(340,64)
    page.wait_for_timeout(400)
    assert page.evaluate("localStorage.getItem('fpg.language')")=="1"
    assert download(225,47)==Path("samples/demo8.fpg").read_bytes()
    page.reload()
    page.wait_for_timeout(3000)
    page.screenshot(path="build-tools/portuguese.png")
    page.goto("http://127.0.0.1:8174")
    page.wait_for_selector("#demo:enabled")
    assert page.inner_text("#open")=="Open"
    page.click("#demo")
    page.wait_for_selector("#list button")
    for i, lang in enumerate(("en","pt","es","ca","de","eu","it","nl")):
        page.select_option("#language",index=i)
        assert page.get_attribute("html","lang")==lang
        assert page.locator("#list button").count()==3
    page.reload()
    page.wait_for_selector("#demo:enabled")
    assert page.inner_text("#open")=="Openen"
    browser.close()
    print("OK language")
