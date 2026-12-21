"""Check the IDE menu language without reloading and open Edit > Find."""
from playwright.sync_api import sync_playwright

with sync_playwright() as p:
    browser = p.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport=dict(width=1360, height=850))
    page.set_default_timeout(7000)
    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3300)
    assert page.locator("html").get_attribute("lang") == "en"
    page.keyboard.type("program language_test;")
    page.evaluate("window.liveLanguageTest = true")
    page.mouse.click(410, 50)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/menu-choices.png")
    page.mouse.click(446, 118)
    page.wait_for_function("localStorage.getItem('fpg.language') === '1'")
    assert page.locator("html").get_attribute("lang") == "pt"
    assert page.evaluate("window.liveLanguageTest")
    page.wait_for_timeout(300)
    page.mouse.click(52, 50)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/menu-arquivo.png")
    page.keyboard.press("Escape")
    page.mouse.click(142, 50)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/menu-editar.png")
    page.mouse.click(162, 282)
    page.wait_for_timeout(300)
    page.screenshot(path="build-tools/menu-buscar.png")
    page.keyboard.press("Escape")
    page.mouse.click(52, 50)
    page.wait_for_timeout(250)
    page.screenshot(path="build-tools/lang-save.png")
    with page.expect_download() as download:
        page.mouse.click(75, 222)
    assert download.value.path().read_bytes() == b"program language_test;"
    assert page.evaluate("window.liveLanguageTest")
    browser.close()
