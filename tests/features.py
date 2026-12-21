"""Run against the Qt WebAssembly build served on port 8175."""
from pathlib import Path
from playwright.sync_api import sync_playwright

with sync_playwright() as playwright:
    browser = playwright.chromium.launch(channel="chrome", args=["--enable-unsafe-swiftshader"])
    page = browser.new_page(viewport={"width": 1000, "height": 760})
    page.set_default_timeout(8000)
    page.on("pageerror", lambda error: print(error))
    page.on("console", lambda msg: print(msg.text[:180]))
    page.add_init_script("localStorage.setItem('fpg.language','1'); delete window.showOpenFilePicker; delete window.showSaveFilePicker")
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

    import struct, zlib
    def solid(name, rgb):
        def chunk(tag, data):
            return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))
        header=struct.pack(">IIBBBBB",16,16,8,2,0,0,0)
        raw=(b"\0"+bytes(rgb)*16)*16
        png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",header)+chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b"")
        return {"name":name+".png","mimeType":"image/png","buffer":png}
    click=page.mouse.click
    page.screenshot(path="build-tools/empty.png")
    click(43,47)
    page.wait_for_timeout(500)
    upload(120,698,[solid("Red",(255,0,0)),solid("Blue",(0,0,255))])
    page.screenshot(path="build-tools/multi.png")
    raw=download(230,47)
    assert raw[:3]==b"f32" and b"Red\0" in raw and b"Blue\0" in raw
    assert raw[48:56]==b"Red.png\0"
    click(327,47)
    assert len(download(230,47))==8
    click(430,47)
    assert download(230,47)==raw
    click(320,12)
    page.wait_for_timeout(250)
    click(380,94)
    assert download(230,47)[48:56]==b"Blue.png"
    click(330,47)
    assert download(230,47)==raw
    click(110,150)
    click(450,600)
    page.keyboard.press("ArrowUp")
    page.keyboard.press("ArrowUp")
    click(610,600)
    click(745,600)
    click(600,275)
    page.wait_for_timeout(200)
    page.screenshot(path="build-tools/points.png")
    saved=download(230,47)
    print("code",struct.unpack_from("<I",saved,8),"point",struct.unpack_from("<IHH",saved,68))
    assert struct.unpack_from("<I",saved,8)==(3,)
    assert struct.unpack_from("<IHH",saved,68)==(1,3,2)
    upload(120,47,{"name":"test.fpg","mimeType":"application/octet-stream","buffer":saved})
    assert download(230,47)==saved
    click(90,665)
    images=set()
    for _ in range(8):
        page.wait_for_timeout(60)
        images.add(page.screenshot(clip={"x":620,"y":240,"width":40,"height":40}))
    assert len(images)==2,len(images)
    click(90,665)
    print("OK archive creation, batch import, code, control point and animation")
    browser.close()
