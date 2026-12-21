"""Run against the Qt WebAssembly build served on port 8175."""

from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    page.on("pageerror", lambda error: print(error))

    page.add_init_script("delete window.showOpenFilePicker; delete window.showSaveFilePicker")
    # Measure actual non-silent Web Audio samples sent by SDL.
    page.add_init_script("""
      const create = AudioContext.prototype.createScriptProcessor;
      AudioContext.prototype.createScriptProcessor = function(...args) {
        const node = create.apply(this,args);
        let heard = false;
        queueMicrotask(() => node.addEventListener('audioprocess', e => {
          if (!heard && e.outputBuffer.getChannelData(0).some(v => Math.abs(v)>0.001)) {
            heard = true;
            parent.postMessage({text:'PCM_OK'},location.origin);
          }
        }));
        return node;
      };
    """)
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3000)

    def upload(x, y, path):
        with page.expect_file_chooser() as picker:
            page.mouse.click(x, y)
        picker.value.set_files(path)
        page.wait_for_timeout(500)

    page.evaluate("window.events=[]; window.addEventListener('message', e=>{if(e.data?.text || e.data?.code!==undefined) events.push(e.data)})")
    upload(120,47,"samples/hello.prg")
    page.on("console", lambda m: print(m.text[:135]) if "wasi:" not in m.text else None)
    page.screenshot(path="build-tools/editor-prg.png")
    page.mouse.click(907,51)
    with page.expect_file_chooser() as picker:
        page.get_by_role("button", name="Open folder").click()
    picker.value.set_files("samples/pulse")
    page.wait_for_timeout(800)
    page.screenshot(path="build-tools/project.png")
    page.keyboard.press("Enter")
    page.wait_for_timeout(600)
    # F9 must still launch main.prg from the settings.inc tab.
    page.mouse.click(907,51)
    page.wait_for_timeout(350)
    page.mouse.dblclick(339,334)
    page.wait_for_timeout(600)
    page.keyboard.press("F9")
    page.wait_for_function("events.some(e=>e.text==='PULSE_PLAY_OK')")
    page.wait_for_timeout(900)
    page.screenshot(path="build-tools/pulse.png")
    print(str(page.evaluate("events"))[-600:])
    output = {event.get("text") for event in page.evaluate("events")}
    assert {"PULSE_MEDIA_OK","PULSE_PLAY_OK","PCM_OK"} <= output
    player = page.locator('iframe[title="BennuGD"]')
    first = player.screenshot()
    page.wait_for_timeout(250)
    assert first != player.screenshot(), "Expected rotation in the player"
    page.mouse.click(740,94)
    page.locator('iframe[title="BennuGD"]').wait_for(state="detached")
    browser.close()
