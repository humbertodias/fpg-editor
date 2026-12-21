"""Replay successive frames from the pinned BennuGD64 examples and a playable game."""
import base64
import json
import os
import zlib
from pathlib import Path
import subprocess
import sys
import tempfile
from debug_protocol import field, run_debug

compiler, runtime, demos, checker = (Path(p).resolve() for p in sys.argv[1:])


def data(stop, *tags):
    return bytes.fromhex("".join(line.split("\t")[2] for line in stop.splitlines()
                                 if line.startswith(tuple("@dbg\t"+tag+"\t" for tag in tags))))


def exercise(source, frame, skip=0):
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        env = dict(os.environ, FPG_REPLAY_DIR=folder, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        (work / "main.prg").write_bytes(source.read_bytes())
        subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True,
                       stdout=subprocess.DEVNULL, timeout=20)
        advance = f"c\t{frame}:main.prg\t\n"
        trace = run_debug(runtime, work, env, advance * skip + (advance + "k\n") * 3)
        stops = trace.split("@dbg\tE\n")
        assert len(stops) == 8 + skip, trace[-500:]
        frames = []
        previous = 0
        for saved in stops[skip+2:skip+7:2]:
            if skip:
                assert "@dbg\tV\tglobal\tSCORE\t1" in saved
            step, path, _ = field(saved, "VM")
            assert int(step) > previous, saved[-300:]
            previous = int(step)
            reads = data(saved, "READS", "MORE_READS").hex()
            bundle = data(saved, "PART")
            image = data(saved, "MVM")
            assert image and bundle, saved[-300:]
            frames.append(dict(version=1, program="a"*64, clock="", step=int(step),
                               path=path, readings=reads,
                               bundle=base64.b64encode(bundle).decode(),
                               image=base64.b64encode(len(image).to_bytes(4, "big") +
                                                      zlib.compress(image)).decode()))
            result = run_debug(runtime, work, env, f"z {step} \t{reads}\t\n", bundle)
            parts = result.split("@dbg\tE\n")
            assert len(parts) == 3, result[-500:]
            restored = parts[1]
            assert field(restored, "VM")[:2] == [step, path]
            assert data(restored, "MVM") == image, (source, step, "VM")
            assert data(restored, "PART") == bundle, (source, step, "devices")
        session = work / "frames.json"
        session.write_text(json.dumps(frames))
        subprocess.run([checker, session], check=True, timeout=10)
        print(source.name, "3 restores passed through statement", previous, flush=True)


exercise(demos / "hanoi.prg", 92)
exercise(demos / "starfield.prg", 281)
game = Path(__file__).resolve().parents[1] / "samples/catch.prg"
exercise(game, game.read_text().splitlines().index("        frame;") + 1, skip=49)
