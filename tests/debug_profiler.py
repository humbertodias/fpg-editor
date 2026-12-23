"""Verify live runtime counters, nested self time and debugger wait exclusion."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

compiler, runtime = (Path(arg).resolve() for arg in sys.argv[1:])
game = """program perf_test;
import "mod_video";
global int n;
function int twice(int v)
begin
    return v*2;
end
process worker()
begin
    repeat
        n = twice(n+1);
        frame;
    until (n > 100000)
end
begin
    set_fps(20,0);
    worker();
end
"""
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "main.prg").write_text(game)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                   stdout=subprocess.DEVNULL, check=True, timeout=30)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    with subprocess.Popen([runtime, "--debug", "game.dcb"], cwd=work, env=env,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace") as proc:
        timer = threading.Timer(20, proc.kill)
        timer.start()
        paused = False
        elapsed = 0
        total_frames = 0
        own = 0
        calls = 0
        samples = []
        worker = False
        try:
            for line in proc.stdout:
                fields = line.rstrip("\r\n").split("\t")
                if fields[:2] == ["@dbg", "E"]:
                    assert not paused
                    paused = True
                    time.sleep(1)
                    start = time.monotonic()
                    proc.stdin.write("c\n")
                    proc.stdin.flush()
                elif fields[:2] == ["@dbg", "COST"]:
                    own += int(fields[5])
                    if fields[6] == "TWICE":
                        assert fields[3] == "F"
                        calls += int(fields[4])
                    if fields[6] == "WORKER":
                        worker = fields[3] == "P" and int(fields[2]) > 0
                elif fields[:2] == ["@dbg", "PERF"]:
                    us, cpu, resident, frames = map(int, fields[2:])
                    assert cpu >= 0 and resident > 0, fields
                    assert own <= us + 4, (own, us)
                    own = 0
                    if paused:
                        samples.append((us, cpu, resident, frames))
                        elapsed += us
                        total_frames += frames
            assert proc.wait() == 0
        finally:
            timer.cancel()
            proc.kill()
    assert paused and worker and calls == 16, (worker, calls, samples)
    assert len(samples) >= 2 and total_frames == 16, samples
    assert elapsed < (time.monotonic() - start + 0.25) * 1e6, samples
    print("Profiler samples", samples)
