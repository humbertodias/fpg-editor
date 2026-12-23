"""Exercise the bundled desktop player's video mailbox and keyboard input."""
import mmap
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

tools = Path(sys.argv[1]).resolve()
suffix = ".exe" if (tools / "bgdi.exe").exists() else ""
with tempfile.TemporaryDirectory() as folder:
    path = Path(folder) / "frame.bin"
    source = Path(folder) / "main.prg"
    source.write_text('''program preview_test;
import "mod_video";
import "mod_key";
import "mod_draw";
import "mod_screen";
import "mod_map";
begin
    set_mode(320, 240, 16);
    drawing_map(0, 0);
    while (!key(_esc))
        drawing_color(rgb(255, 0, 0));
        draw_box(0, 0, 319, 239);
        frame;
    end
end
''')
    subprocess.run([tools / ("bgdc" + suffix), "-o", "main.dcb", source],
                   cwd=folder, check=True, timeout=20)
    with path.open("w+b") as file:
        file.truncate(536 + 4096 * 2160 * 4)
        with mmap.mmap(file.fileno(), 0) as data:
            env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_VIDEO_DRIVER="dummy",
                       SDL_AUDIO_DRIVER="dummy", FPG_PLAYER_FILE=str(path))
            player = subprocess.Popen([tools / ("bgdi-debug" + suffix), "--embedded", "main.dcb"], cwd=folder, env=env)
            try:
                for _ in range(500):
                    if data[0]:
                        if data[538] > 200:
                            assert struct.unpack_from("iii", data) == (1, 320, 240)
                            break
                        data[0] = 0
                    assert player.poll() is None
                    time.sleep(.02)
                else:
                    raise AssertionError("No red frame")
                data[24 + 41] = 1
                assert player.wait(timeout=5) == 0
            finally:
                if player.poll() is None:
                    player.kill()
                    player.wait()
