"""Round-trip real module state in a fresh debugger process."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import wave
import threading

compiler = Path(sys.argv[1]).resolve()
runtime = Path(sys.argv[2]).resolve()
env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
source = """program resources;
import "mod_map";
import "mod_sound";
import "mod_file";
import "mod_timers";
import "mod_time";
import "mod_key";
import "mod_mouse";
global
    int handle, sprite, sample_id, pos, elapsed, pressed, channel;
    byte initial;
    string first_line, next_line;
begin
    handle = fopen("data.txt", o_read);
    fread(handle, initial);
    frewind(handle);
    first_line = fgets(handle);
    sprite = map_new(16, 16, 32);
    map_clear(0, sprite, 255);
    sound_init();
    sample_id = load_wav("tone.wav");
    channel = play_wav(sample_id, -1);
    timer[0] = 42;
    frame;
    frame;
    repeat
        elapsed = get_timer();
        pos++;
    until(pos > 270)
    pressed = key(1);
    pos = ftell(handle);
    next_line = fgets(handle);
    fclose(handle);
    stop_wav(channel);
    unload_wav(sample_id);
    sound_close();
    map_unload(0, sprite);
end
"""


def debug(commands):
    with subprocess.Popen([runtime, "game.dcb"], text=True, cwd=work, env=env,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, errors="replace") as proc:
        timer = threading.Timer(30, proc.kill)
        timer.start()
        output = []
        commands = iter(commands.splitlines())
        try:
            for line in proc.stdout:
                output.append(line)
                if line.strip() == "@dbg\tE":
                    cmd = next(commands, None)
                    if cmd is None:
                        proc.stdin.close()
                    else:
                        if cmd.startswith("z "):
                            time.sleep(0.2)
                        proc.stdin.write(cmd + "\n")
                        proc.stdin.flush()
        finally:
            timer.cancel()
            proc.kill()
        return "".join(output)


def field(stop, name):
    return next(line.split("\t")[2:] for line in stop.splitlines()
                if line.startswith("@dbg\t" + name + "\t"))


with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    data = work / "data.txt"
    data.write_bytes(b"first\nsecond\n")
    with wave.open(str(work / "tone.wav"), "wb") as wav:
        wav.setparams((1, 2, 22050, 0, "NONE", ""))
        wav.writeframes(bytes(44100))
    (work / "main.prg").write_text(source)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True)
    target = source.splitlines().index("    next_line = fgets(handle);") + 1
    recording = debug(f"c\t{target}:main.prg\t\ns\n")
    stops = recording.split("@dbg\tE\n")
    assert len(stops) >= 4, recording[-1500:]
    saved = stops[1]
    values = {line.split("\t")[3]: line.split("\t")[4] for line in saved.splitlines()
              if line.startswith("@dbg\tV\tglobal\t")}
    assert int(values["INITIAL"]) == ord("f"), values
    assert int(values["SPRITE"]) > 0 and int(values["SAMPLE_ID"]) > 0, values
    assert int(values["CHANNEL"]) >= 0 and int(values["POS"]) == 6, values
    assert int(values["TIMER[0]"]) >= 42, values
    step, path, _ = field(saved, "VM")
    assert int(step) > 1, saved[-1000:]
    reads = "".join(line.split("\t")[2] for line in saved.splitlines()
                    if line.startswith(("@dbg\tREADS\t", "@dbg\tMORE_READS\t")))
    assert len(reads) > 4096
    command = f"z {step} \t{reads}\t\ns\n"
    replay = debug(command)
    restored = replay.split("@dbg\tE\n")
    assert len(restored) >= 4, replay[-1500:]
    assert field(restored[1], "VM")[:2] == [step, path]
    assert 'NEXT_LINE\t"second' in restored[2], restored[2][-1200:]
    def image(stop):
        return bytes.fromhex("".join(line.split("\t")[2] for line in stop.splitlines()
                                    if line.startswith("@dbg\tMVM\t")))
    a, b = image(saved), image(restored[1])
    assert a and a == b, [(i,x,y) for i,(x,y) in enumerate(zip(a,b)) if x != y][:20]
    tone = work / "tone.wav"
    tone.write_bytes(tone.read_bytes()[:-1] + b"\x01")
    assert "@dbg\tZ\tblocked" in debug(command)
    data.write_bytes(b"first\nedited\n")
    assert "@dbg\tZ\tblocked" in debug(command)
    # A failed candidate must not truncate an existing save.
    unsafe = source.replace("o_read", "o_write")
    (work / "main.prg").write_text(unsafe)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True)
    assert "@dbg\tZ\tblocked" in debug(command)
    assert data.read_bytes() == b"first\nedited\n"
    print("Resource replay and changed-file rejection passed")
