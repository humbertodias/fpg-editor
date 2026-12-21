"""Run a game and verify live profiler telemetry in a browser."""
from playwright.sync_api import sync_playwright

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1280, "height": 800})
    page.set_default_timeout(15000)
    errors = []
    page.on("pageerror", lambda err: errors.append(err.stack))
    page.add_init_script("delete window.showOpenFilePicker")
    page.goto("http://127.0.0.1:8175/editor.html")
    page.wait_for_timeout(3200)
    with page.expect_file_chooser() as picker:
        page.mouse.click(120, 47)
    picker.value.set_files("samples/catch.prg")
    page.wait_for_timeout(1000)
    page.evaluate(r"""() => {
      window.events=[];
      window.addEventListener('message',e=>{
        if (e.data?.text?.startsWith('@dbg\t')) events.push(e.data.text);
      });
    }""")
    page.keyboard.press("F5")
    page.wait_for_function(r"events.includes('@dbg\tE')")
    page.wait_for_timeout(300)
    page.keyboard.press("Alt+Shift+p")
    page.wait_for_timeout(400)
    page.screenshot(path="build-tools/profiler-first.png")
    page.keyboard.press("F5")
    page.wait_for_function(r"events.filter(s=>s.startsWith('@dbg\tPERF\t')).length>=4")
    page.wait_for_timeout(500)
    page.screenshot(path="build-tools/profiler-live.png")
    samples = page.evaluate(r"events.filter(s=>s.startsWith('@dbg\tPERF\t'))")
    print(samples[-3:])
    completed = 0
    for row in samples[1:]:
        wall, cpu, memory, frames = map(int, row.split("\t")[2:])
        assert wall > 0 and cpu == -1 and memory > 0 and frames >= 0, row
        completed += frames
    assert completed > 0
    player = page.locator('iframe[title="BennuGD"]')
    assert player.bounding_box()["width"] < 430
    page.keyboard.press("F6")
    page.wait_for_function(r"events.filter(s=>s==='@dbg\tE').length >= 2")
    player.wait_for(state="hidden")
    assert not errors, errors
    browser.close()
