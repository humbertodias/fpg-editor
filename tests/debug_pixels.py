"""Compare visual contacts with BennuGD's own collision scan."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from debug_protocol import field, run_debug

compiler, runtime = (Path(arg).resolve() for arg in sys.argv[1:])
source = """program contacts;
import "mod_video";
import "mod_map";
import "mod_draw";
import "mod_grproc";
global int other, result;
process target()
begin
    x = 100;
    y = 80;
    graph = map_new(16, 16, 32);
    map_clear(0, graph, 0);
    map_put_pixel(0, graph, 9, 8, -1);
    loop
        frame;
    end
end
begin
    set_mode(320, 200, 32);
    graph = map_new(16, 16, 32);
    map_clear(0, graph, 0);
    map_put_pixel(0, graph, 8, 8, -1);
    x = 100;
    y = 80;
    other = target();
    frame;
    result = collision(other);
    x = 101;
    result = collision(other);
    x = 200;
    result = collision(other);
    x = 201;
end
"""
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "main.prg").write_text(source)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    commands = "".join(f"c\t{source.splitlines().index(line)+1}:main.prg\t\n"
                       for line in ("    x = 101;", "    x = 200;", "    x = 201;"))
    output = run_debug(runtime, work, env, commands)
    stops = output.split("@dbg\tE\n")
    assert len(stops) >= 5, output[-500:]
    for i, sampled in enumerate(stops[1:4]):
        scene = sampled.rsplit("@dbg\tVBEGIN", 1)[-1]
        assert scene.count("@dbg\tVSPR\t") == 2, scene[-500:]
        expected = int(i == 1)
        assert f"@dbg\tV\tglobal\tRESULT\t{expected}\n" in scene, scene[-800:]
        assert scene.count("@dbg\tVHIT\t") == expected
        if expected:
            assert field(scene, "VHIT")[2:] == ["101", "80"]
    print("Pixel contacts match COLLISION for sparse masks and separated sprites")
