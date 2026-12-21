"""Exercise the installed compiler and unified interpreter without relying on an installed SDK."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import threading
import time

tools = Path(sys.argv[1]).resolve()
suffix = '.exe' if (tools / 'bgdc.exe').exists() else ''
prefix = sys.argv[2:]  # Optional compatibility runner for cross-build checks.
env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')


def run(name, *args):
    path = tools / (name + suffix)
    if not path.is_file():
        raise FileNotFoundError(path)
    result = subprocess.run([*prefix, path, *args], cwd=work, env=env, stdin=subprocess.DEVNULL,
                            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            errors='replace', timeout=45)
    if result.returncode != 0:
        raise RuntimeError(f'{name} returned {result.returncode}\n{result.stdout[-2000:]}')
    return result.stdout


with tempfile.TemporaryDirectory(prefix='Bennu test ') as work:
    source = Path(work) / 'main.prg'
    source.write_text('program test_run;\nimport "mod_say";\nbegin\n say(42);\nend\n')
    run('bgdc', '-g', '-o', 'program.dcb', 'main.prg')
    output = run('bgdi', 'program.dcb')
    assert '42' in output.splitlines() and '@dbg' not in output
    assert '42' in run('bgdi', 'program.dcb', '--debug').splitlines()
    source.write_text('program fault_demo;\nglobal int divisor;\nbegin\n divisor=0;\n divisor=42/divisor;\nend\n')
    run('bgdc', '-g', '-o', 'program.dcb', 'main.prg')
    lines = []
    with subprocess.Popen([*prefix, tools / ('bgdi' + suffix), '--debug', 'program.dcb'],
                          cwd=work, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors='replace') as proc:
        timeout = threading.Timer(45, proc.kill)
        timeout.start()
        try:
            for line in proc.stdout:
                lines.append(line)
                if line.strip() == '@dbg\tE':
                    proc.stdin.write('c\n')
                    proc.stdin.flush()
            report = ''.join(lines)
            assert proc.wait() == 1, report[-1000:]
        finally:
            timeout.cancel()
    assert '@dbg\tFAULT\tDivision by zero' in report, report[-1000:]
    assert '@dbg\tB\tmain.prg\t5' in report, report[-1000:]
    assert '@dbg\tV\tglobal\tDIVISOR\t0' in report
    print('Compiler, runtime and debugger exception checks passed')

    # Interrupt a busy loop that never yields with FRAME. This exercises
    # both the Windows named-pipe and POSIX poll implementations.
    source.write_text("program busy_loop;\nglobal int n;\nbegin\n loop\n n++;\n end\nend\n")
    run("bgdc", "-g", "-o", "loop.dcb", "main.prg")
    with subprocess.Popen([*prefix, tools / ("bgdi" + suffix), "--debug", "loop.dcb"],
                          cwd=work, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace") as proc:
        timeout = threading.Timer(30, proc.kill)
        timeout.start()
        try:
            for line in proc.stdout:
                if line.strip() == "@dbg\tE":
                    proc.stdin.write("c\n")
                    proc.stdin.flush()
                    time.sleep(0.15)
                    proc.stdin.write("p\n")
                    proc.stdin.flush()
                    break
            assert any(line.strip() == "@dbg\tM" for line in proc.stdout), "Manual pause failed"
        finally:
            timeout.cancel()
            proc.terminate()
    print("Manual pause passed")
