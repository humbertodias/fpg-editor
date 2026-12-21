"""Relink a trusted BennuGD64 static Ninja build with the editor hook."""
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

from prepare import prepare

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
prepare(src, out)
copy = out / 'interpreter.c'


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
reader_obj = obj.with_name('dcbr' + obj.name)
reader_line = next(x for x in commands if 'dcbr.c.o -c ' in x)
run([*arguments(reader_line), '-I', original.parent, '-c', reader, '-o', reader_obj])
pool = out / 'strings.c'
pool_obj = obj.with_name('strings' + obj.name)
pool_line = next(x for x in commands if 'bgdrtm.dir/strings.c.o -c ' in x)
run([*arguments(pool_line), '-I', here, '-I', original.parent, '-c', pool, '-o', pool_obj])
extra = []
for module, name in [('modules/mod_map','mod_map'), ('modules/mod_flic','mod_flic'),
                     ('modules/mod_wm','mod_wm'), ('modules/libgrbase','g_pal'),
                     ('modules/mod_grproc','mod_grproc'), ('modules/librender','g_frame'), ('modules/librender','g_instance'), ('modules/mod_sound','mod_sound'), ('modules/libgrbase','g_grlib'), ('core/common','files')]:
    line = next(x for x in commands if f'/{name}.c.o -c ' in x)
    unit = obj.with_name(name + obj.name)
    run([*arguments(line), '-I', here, '-I', src / module, '-c', out / (name + '.c'), '-o', unit])
    extra.append(unit)
main_obj = obj.with_name('main' + obj.name)
main_line = next(x for x in commands if 'bgdi.dir/main.c.o -c ' in x)
run([*arguments(main_line), '-I', src / 'core/bgdi/src', '-c', out / 'main.c', '-o', main_obj])
replacements = {'core/bgdi/src/CMakeFiles/bgdi.dir/main.c.o': main_obj}
for archive, members in {
    'core/bgdrtm/src/libbgdrtm.a': ['interpreter', 'dcbr', 'strings'],
    'modules/libgrbase/libgrbase.a': ['g_pal', 'g_grlib'],
}.items():
    local = out / (('wasm-' if web else '') + Path(archive).name)
    shutil.copyfile(build / archive, local)
    subprocess.run(['emar' if web else 'ar', 'd', local,
                    *(name + '.c.o' for name in members)], check=True)
    replacements[archive] = local
run([obj, reader_obj, pool_obj, *extra,
     *(replacements.get(a, a) for a in arguments(link_line)), '-o', target])
