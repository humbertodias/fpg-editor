"""Drive a debugger through its stdio protocol."""
import subprocess
import threading
import time


def run_debug(runtime, work, env, commands, payload=b""):
    with subprocess.Popen([runtime, "--debug", "game.dcb"], text=True, cwd=work, env=env,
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
