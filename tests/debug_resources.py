"""Round-trip real module state in a fresh debugger process."""
import os
from pathlib import Path
import subprocess
import struct
import sys
import tempfile
import time
import wave
import zlib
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
    handle = fopen("data.txt", o_read);
    next_line = fgets(handle);
    fclose(handle);
    stop_wav(channel);
    unload_wav(sample_id);
    sound_close();
    map_unload(0, sprite);
end
"""


def debug(commands, payload=b""):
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
                            for i in range(0, len(payload), 16384):
                                proc.stdin.write("x " + payload[i:i+16384].hex() + "\n")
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
    env["FPG_REPLAY_DIR"] = folder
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
    def bundle(stop):
        stream = bytes.fromhex("".join(line.split("\t")[2] for line in stop.splitlines()
                                      if line.startswith("@dbg\tPART\t")))
        assert len(stream) == int(field(stop, "BUNDLE")[1]) > 0, field(stop, "BUNDLE")
        return stream

    payload = bundle(saved)
    raw = zlib.decompress(payload)
    assert raw.startswith(b"BRS1") and b"first\nsecond\n" in raw and b"RIFF" in raw
    tone = work / "tone.wav"
    tone.write_bytes(tone.read_bytes()[:-1] + b"\x01")
    assert "@dbg\tZ\tblocked" in debug(command)
    data.write_bytes(b"first\nedited\n")
    assert "@dbg\tZ\tblocked" in debug(command)
    tone.unlink()
    data.unlink()
    result = debug(command + "s\ns\ns\n", payload)
    stops = result.split("@dbg\tE\n")
    assert len(stops) >= 4, result[-400:]
    assert image(stops[1]) == a
    assert zlib.decompress(bundle(stops[1])) == raw
    assert 'NEXT_LINE\t"second' in stops[2]
    assert 'NEXT_LINE\t"first' in stops[5], stops[5][-800:]
    # Exercise restoration independently of what re-execution would produce.
    # Seek the first looping track to an odd sample frame, alter one pixel,
    # and enqueue two timestamped SDL_QUIT records after any pending events.
    changed = bytearray(raw)
    offset = 8 + struct.unpack_from("<I", raw, 4)[0]
    assert raw[offset:offset+4] == b"DEV1"
    assert struct.unpack_from("<I", raw, offset+12)[0] == 0  # No music.
    track = offset + 16 + int(values["CHANNEL"]) * 4
    assert struct.unpack_from("<I", raw, track)[0] == 1
    struct.pack_into("<q", changed, track+4, 4321)
    pixels = raw.index(bytes([255, 0, 0, 0]) * 256, offset)
    changed[pixels:pixels+4] = bytes([3, 2, 1, 0])
    q = pixels + 1024 + 4
    assert struct.unpack_from("<I", raw, q+4)[0] == 1
    count = struct.unpack_from("<I", raw, q+8)[0]
    struct.pack_into("<I", changed, q+8, count+3)
    changed.extend(struct.pack("<IQII", 0x303, 123455, 1, 4) + b"abc" + bytes(1))
    for timestamp in (123456, 123457):
        changed.extend(struct.pack("<IIIIQ", 0x100, 16, 0x100, 0, timestamp))
    altered = debug(command, zlib.compress(changed))
    parts = altered.split("@dbg\tE\n")
    assert len(parts) >= 3, altered[-300:]
    assert zlib.decompress(bundle(parts[1])) == changed
    # A pointer-bearing SDL event is never accepted from an import.
    struct.pack_into("<I", changed, len(changed)-24, 0x1000)
    assert "@dbg\tZ\tbundle" in debug(command, zlib.compress(changed))
    assert not data.exists() and not tone.exists()
    assert "@dbg\tZ\tbundle" in debug(command, payload[:-1])
    data.write_bytes(b"first\nedited\n")
    # A failed candidate must not truncate an existing save.
    unsafe = source.replace("o_read", "o_write")
    (work / "main.prg").write_text(unsafe)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True)
    assert "@dbg\tZ\tblocked" in debug(command)
    assert data.read_bytes() == b"first\nedited\n"
    print("Resource replay and changed-file rejection passed")
