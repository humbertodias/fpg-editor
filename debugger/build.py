"""Relink a trusted BennuGD64 static Ninja build with the editor hook."""
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

here = Path(__file__).resolve().parent
root = here.parent
build = Path(sys.argv[1]).resolve()
src = build.parent
out = root / 'build-tools/bennu-debug'
out.mkdir(parents=True, exist_ok=True)
commands = subprocess.check_output(['ninja', '-C', build, '-t', 'commands', 'bgdi'], text=True).splitlines()
compile_line = next(x for x in commands if 'interpreter.c.o -c ' in x)
link_line = next(x for x in commands if ' -o core/bgdi/src/bgdi' in x)
web = 'emcc' in compile_line
target = out / ('bgdi-debug.js' if web else 'bgdi-debug')
obj = target.with_suffix('.wasm.o' if web else '.o')
original = src / 'core/bgdrtm/src/interpreter.c'
code = original.read_text()
marker = 'trace_sentence     = ptr[1];'
dispatch = 'switch ( *ptr )'
call = 'int result = ( *p->func )( r, r->stack_ptr ) ;'
if code.count(call) != 1 or code.count(marker) != 1 or code.count(dispatch) != 1:
    raise RuntimeError('Unsupported BennuGD interpreter')
copy = out / 'interpreter.c'
copy.write_text('/* Modified for FPG Editor debugging */\n' +
                code.replace('#include "interpreter_p.h"', '#include "interpreter_p.h"\n#include "hook.h"')
                .replace(call, 'int result = vm_syscall(r, p, ptr[1]);')
                .replace(dispatch, 'undo_before(r, *ptr);\n        ' + dispatch)
                .replace(marker, 'ptr = editor_sentence(r, ptr);\n                ' + marker))


def arguments(line):
    parts = iter(shlex.split(line.removeprefix(': && ').split(' && ')[0])[1:])
    flags = []
    for a in parts:
        if a in ('-isysroot', '-MT', '-MF', '-o', '-c', '--shell-file', '--preload-file'):
            next(parts)
        elif a not in ('-MD', '-Wl,-no_adhoc_codesign'):
            for prefix in ('', '-I', '-L'):
                if a.startswith(prefix + '/src/'):
                    a = a.replace('/src/', str(src) + '/', 1)
                    break
            flags.append(a)
    return flags


def run(flags):
    subprocess.run(['emcc' if web else 'clang', *flags], cwd=build, check=True)


run([*arguments(compile_line), '-I', here, '-I', original.parent, '-c', copy, '-o', obj])
# The compiler stores relative paths even for unsaved buffers. Keep the
# filename when the runtime cannot reopen the original source on disk.
reader = out / 'dcbr.c'
reader.write_text('/* Modified for FPG Editor debugging */\n' +
                  (original.parent / 'dcbr.c').read_text().replace(
                      'dcb.sourcefiles[n] = 0 ;', 'dcb.sourcefiles[n] = (uint8_t *)strdup(filename);'))
reader_obj = obj.with_name('dcbr' + obj.name)
reader_line = next(x for x in commands if 'dcbr.c.o -c ' in x)
run([*arguments(reader_line), '-I', original.parent, '-c', reader, '-o', reader_obj])
pool = out / 'strings.c'
pool.write_text((original.parent / 'strings.c').read_text() + '\n#include "pool.h"\n')
pool_obj = obj.with_name('strings' + obj.name)
pool_line = next(x for x in commands if 'bgdrtm.dir/strings.c.o -c ' in x)
run([*arguments(pool_line), '-I', here, '-I', original.parent, '-c', pool, '-o', pool_obj])
archive = 'core/bgdrtm/src/libbgdrtm.a'
local = target.with_suffix('.wasm.a' if web else '.a')
shutil.copyfile(build / archive, local)
subprocess.run(['emar' if web else 'ar', 'd', local, 'interpreter.c.o', 'dcbr.c.o', 'strings.c.o'], check=True)
run([obj, reader_obj, pool_obj, *(local if a == archive else a for a in arguments(link_line)), '-o', target])
