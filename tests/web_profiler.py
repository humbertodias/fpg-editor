"""Run a game and verify live profiler telemetry in a browser."""
import sys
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
        page.wait_for_timeout(200)
        page.mouse.click(126, 84)
    visual = "--visual" in sys.argv
    if visual:
        picker.value.set_files({"name": "sprite.prg", "mimeType": "text/plain",
                                "buffer": b"""program sprite_test;
import "mod_video";
import "mod_grproc";
import "mod_map";
process obstacle()
begin
    graph = map_new(24, 24, 32);
    map_clear(0, graph, -1);
    x = 170;
    y = 100;
    loop
        frame;
    end
end
begin
    set_mode(320, 200, 32);
    graph = map_new(60, 40, 32);
    map_clear(0, graph, -16711681);
    x = 160;
    y = 100;
    z = -5;
    obstacle();
    frame;
    loop
        x = 70;
        xadvance(45000, 2);
        y = 100;
        size_y = 240;
        x = 270;
        size_y = 100;
        x = 160;
        angle += 1000;
        frame;
    end
end
"""})
    else:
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
    page.keyboard.press("Alt+Shift+v" if visual else "Alt+Shift+p")
    page.wait_for_timeout(400)
    prefix = "build-tools/visual" if visual else "build-tools/profiler"
    page.screenshot(path=prefix + "-first.png")
    if visual:
        page.mouse.click(485, 79)  # Curved interpolation
        page.mouse.click(452, 113)  # Break on contact
        page.keyboard.press("F5")
        page.wait_for_function(r"events.filter(s=>s==='@dbg\tE').length===2")
        page.wait_for_timeout(300)
        page.mouse.click(452, 113)  # Allow stepping through re-entry
        page.mouse.click(280, 113)  # Next frame
        page.wait_for_function(r"events.filter(s=>s==='@dbg\tE').length===3")
        stops = page.evaluate(r"events.filter(s=>s.startsWith('@dbg\tVSTOP\t'))")
        hit, step = [list(map(int, s.split("\t")[2:])) for s in stops]
        assert hit[1] and hit[2] and step == [hit[0]+1, 0, 0], stops
        page.wait_for_timeout(300)
    page.keyboard.press("F5")
    page.wait_for_function(r"events.filter(s=>s.startsWith('@dbg\tPERF\t')).length>=4")
    page.wait_for_timeout(500)
    page.screenshot(path=prefix + "-live.png")
    if visual:
        assert page.evaluate(r"events.some(s=>s.startsWith('@dbg\tVPOSE\t'))")
        assert page.evaluate(r"events.some(s=>s.startsWith('@dbg\tVSWEEP\t'))")
        assert page.evaluate(r"events.some(s=>s.startsWith('@dbg\tVNATIVE\t') && s.includes('\tXADVANCE\t'))")
        counts = page.evaluate(r"""() => ['VFAST','VHIT','PERF'].map(
            tag => events.filter(s=>s.split('\t')[1]===tag).length)""")
        print("Scene updates, contacts, profiler samples", counts)
        assert counts[0] > counts[2] and counts[1] > 0, counts
        transforms = page.evaluate(r"events.filter(s=>s.startsWith('@dbg\tVTRANS\t'))")
        assert any(row.split("\t")[4]=="240" for row in transforms)
        assert any(row.split("\t")[6]=="199" for row in transforms), transforms[-10:]
        assert page.evaluate(r"events.some(s=>s.startsWith('@dbg\tVSHAPE\t'))")
        sprites = page.evaluate(r"events.filter(s=>s.startsWith('@dbg\tVSPR\t'))")
        assert any("\t71\t100\t-5\t" in s for s in sprites), sprites[-5:]
        assert any("\t71\t99\t-5\t" in s for s in sprites), sprites[-5:]
        assert page.evaluate(r"events.includes('@dbg\tVDELTA')")
        rows = [s.split("\t") for s in sprites if "\t160\t100\t-5\t" in s]
        assert len({r[14] for r in rows}) >= 2, sprites
        assert len({tuple(r[9:13]) for r in rows}) >= 2, rows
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
    page.wait_for_function(r"n=>events.filter(s=>s==='@dbg\tE').length >= n",
                           arg=4 if visual else 2)
    if visual:
        page.wait_for_timeout(300)
        page.mouse.click(310, 358)
        page.wait_for_timeout(300)
        page.mouse.click(77, 458)
        page.wait_for_timeout(300)
        page.screenshot(path="build-tools/visual-history.png")
        page.mouse.click(654, 503)
        page.wait_for_timeout(450)
        page.screenshot(path="build-tools/visual-replay.png")
        page.mouse.click(460, 358)
        page.wait_for_timeout(300)
        page.screenshot(path="build-tools/visual-native.png")
        # The table choice and window geometry use the same storage key
        # as the paused inspector. Activate a sprite to return to its PRG.
        prefs = "JSON.parse(localStorage.getItem('debug/layout-v1') || '{}')"
        assert page.evaluate(prefs).get("table") == 4
        page.mouse.click(55, 358)
        page.wait_for_timeout(250)
        page.mouse.dblclick(103, 407, delay=60)
        page.wait_for_function(f"Boolean(({prefs})['Visual debugger'])")
        assert page.evaluate(prefs)["table"] == 0
        page.wait_for_timeout(300)
        page.screenshot(path="build-tools/debug-layout.png")
    player.wait_for(state="hidden")
    assert not errors, errors
    browser.close()
