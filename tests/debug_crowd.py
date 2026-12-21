"""Measure debugger traffic and elapsed time with 200 separated sprites."""
from pathlib import Path
import os
import sys
import subprocess
import tempfile
import time
from debug_protocol import run_debug

source = """program crowd;
import "mod_video";
import "mod_grproc";
import "mod_map";
global int tile, i;
process worker(int n)
begin
    x = (n % 20)*14+5;
    y = (n / 20)*14+5;
    graph = tile;
    loop
        frame;
    end
end
begin
    set_mode(320, 200, 32);
    tile = map_new(4,4,32);
    map_clear(0,tile,-1);
    for(i=0;i<200;i++)
        worker(i);
    end
    y = 170;
    graph = tile;
    frame;
    for(i=0;i<200;i++)
        x++;
    end
    x = 300;
end
"""
compiler, runtime = (Path(p).resolve() for p in sys.argv[1:])
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "main.prg").write_text(source)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                   check=True, stdout=subprocess.DEVNULL)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    stop = source.splitlines().index("    x = 300;")+1
    start = time.monotonic()
    data = run_debug(runtime, work, env, f"c~\t{stop}:main.prg\t\n")
    elapsed = time.monotonic()-start
    rows = data.count("@dbg\tVSPR\t")
    print(f"{elapsed:.3f}s, {rows} sprite rows, {len(data)} bytes")
    assert data.count("@dbg\tE\n") == 2, data[-300:]
    assert data.count("@dbg\tVPOSE\t") >= 200
    assert "@dbg\tVHIT\t" not in data
    assert rows < 2000
    assert data.count("@dbg\tVDELTA\n") >= 200
    assert data.split("@dbg\tVBEGIN")[-1].count("@dbg\tVSPR\t") == 201
