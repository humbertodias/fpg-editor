"""Stream a large game through the desktop debugger without buffering its trace."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import threading
import time


def run(args):
    # Each worker displays a sprite. Rotate a group of workers through
    # creation and destruction to exercise stale PID and scene cache handling.
    source = f"""program soak;
import "mod_video";
import "mod_grproc";
import "mod_map";
global int tile, i, ticks, active;
process worker(int n, int lifetime)
begin
    x = (n % 64)*5+2;
    y = (n / 64)*5+2;
    graph = tile;
    active++;
    repeat
        frame;
        lifetime--;
    until(lifetime == 0)
    active--;
end
begin
    set_mode(320, 200, 32);
    set_fps(60, 0);
    tile = map_new(3,3,32);
    map_clear(0,tile,-1);
    for(i=0;i<2048;i++)
        worker(i, {args.frames + 10});
    end
    repeat
        if (ticks % 30 == 0)
            for(i=2048;i<2112;i++)
                worker(i, 15);
            end
        end
        ticks++;
        frame;
    until(ticks >= {args.frames})
    ticks = -1;
end
"""
    stop = source.splitlines().index("    ticks = -1;") + 1
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        (work / "main.prg").write_text(source)
        subprocess.run([args.compiler.resolve(), "-g", "-o", "game.dcb", "main.prg"],
                       cwd=work, check=True, stdout=subprocess.DEVNULL, timeout=30)
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        start = time.monotonic()
        with subprocess.Popen([args.runtime.resolve(), "--debug", "game.dcb"], cwd=work, env=env,
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
            timer = threading.Timer(max(60, args.frames / 6), proc.kill)
            timer.start()
            pauses = frames = rows = traffic = active = partial = overflow = 0
            line = b""
            samples = []
            leak_check = None
            baseline = work / "startup.memgraph"
            try:
                for line in proc.stdout:
                    traffic += len(line)
                    fields = line.rstrip().split(b"\t")
                    if fields[0] != b"@dbg":
                        continue
                    kind = fields[1]
                    if kind == b"E":
                        pauses += 1
                        if pauses == 1:
                            if args.leaks:
                                # Capture startup allocations separately. Fail on new leaks
                                # during gameplay, independently of loader allocations.
                                report = subprocess.run(
                                    ["leaks", "-quiet", f"--outputGraph={baseline}", str(proc.pid)],
                                    timeout=30)
                                if report.returncode not in (0, 1) or not baseline.is_file():
                                    raise RuntimeError("Could not capture startup memory graph")
                            proc.stdin.write(f"c\t{stop}:main.prg\t\n".encode())
                            proc.stdin.flush()
                        else:
                            if args.leaks:
                                leak_check = subprocess.run(
                                    ["leaks", "-quiet", f"--diffFrom={baseline}", str(proc.pid)],
                                    timeout=30)
                            proc.stdin.close()
                    elif kind == b"VFRAME":
                        frames += 1
                    elif kind == b"VSPR":
                        rows += 1
                    elif kind == b"VLIMIT":
                        partial += 1
                    elif kind == b"COST" and fields[3] == b"O":
                        overflow += int(fields[4])
                    elif kind == b"PERF" and int(fields[4]) and int(fields[5]):
                        samples.append(int(fields[4]))
                    elif fields[1:4] == [b"V", b"global", b"ACTIVE"]:
                        active = int(fields[4])
                    elif kind == b"FAULT":
                        raise RuntimeError(line)
                assert proc.wait() == 0, (proc.returncode, pauses, frames, active, line[:120])
            finally:
                timer.cancel()
                if proc.poll() is None:
                    proc.kill()
    elapsed = time.monotonic() - start
    print(f"{frames} frames in {elapsed:.2f}s, {active} workers, {traffic} bytes, "
          f"{rows} sprite rows, {partial} partial scans, {overflow} overflow runs")
    # Startup can precede the first scheduler frame callback.
    assert pauses == 2 and frames >= args.frames - 1 and active >= 2048
    assert rows < frames * 32, "Full sprite tables sent on most frames"
    assert partial and overflow and rows >= 512
    assert len(samples) >= 6, samples
    # Exclude warm-up and compare windows to avoid spikes from a single frame.
    window = max(2, len(samples) // 4)
    growth = statistics.median(samples[-window:]) - statistics.median(samples[window:2*window])
    print(f"{len(samples)} samples, peak RSS {max(samples)/2**20:.1f} MiB, "
          f"median RSS growth {growth/2**20:.2f} MiB")
    if leak_check:
        leak_check.check_returncode()
    assert growth < 16 * 2**20, "Possible memory leak after warm-up"


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler", type=Path)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("--frames", type=int, default=360)
    parser.add_argument("--leaks", action="store_true", help="Check for new macOS leaks since startup")
    run(parser.parse_args())
