"""Generate the instrumented runtime sources without editing BennuGD64."""
from pathlib import Path
import re
import shutil
import sys


def prepare(src, out):
    runtime = src / "core/bgdrtm/src"
    code = (runtime / "interpreter.c").read_text()
    # Wrap all returns, including a suspended caller and recursive ONEXIT.
    wrapper = """static int editor_execute(INSTANCE *r);
int instance_go(INSTANCE *r) {
    if (!r) return 0;
    EditorCost *parent = profile_enter(r);
    int result = editor_execute(r);
    profile_leave(parent);
    return result;
}
static int editor_execute(INSTANCE *r)"""
    changes = {
        'int instance_go( INSTANCE * r )': wrapper,
        '#include "interpreter_p.h"': '#include "interpreter_p.h"\n#include "hook.h"',
        'int result = ( *p->func )( r, r->stack_ptr ) ;': 'int result = vm_syscall(r, p, ptr[1]);',
        '( *p->func )( r, r->stack_ptr ) ;\n                ptr += 2': 'vm_syscall(r, p, ptr[1]);\n                ptr += 2',
        'handler_hook_list[n].hook();\n            }\n            /* Hook */': 'handler_hook_list[n].hook();\n                vm_frame();\n            }\n            profile_frame();\n            /* Hook */',
        'switch ( *ptr )': 'undo_before(r, *ptr);\n        switch ( *ptr )',
        'trace_sentence     = ptr[1];': 'ptr = editor_sentence(r, ptr);\n                trace_sentence     = ptr[1];',
    }
    for marker, replacement in changes.items():
        if code.count(marker) != 1:
            raise RuntimeError(f"Unsupported BennuGD interpreter at {marker}")
        code = code.replace(marker, replacement)
    # A PRG expression may mutate the same sprite several times. Observe
    # each completed store before a post-increment overwrites its operand.
    start = code.index('Direct operations with variables DWORD type')
    end = code.index('Direct operations with variables WORD type', start)
    stores, count = re.subn(
        r'(?m)^ +[^\n]*int32_t [^\n]*stack_ptr\[(-[12])\][^\n]*= [^\n]*;',
        r'\g<0>\n                visual_store(r, (uintptr_t)r->stack_ptr[\1]);',
        code[start:end])
    if count != 18:
        raise RuntimeError('Unsupported BennuGD DWORD stores')
    code = code[:start] + stores + code[end:]
    # The upstream runtime prints fatal diagnostics and exits with status 0.
    # Keep the diagnostic, stop for inspection and report failure on continue.
    code, count = re.subn(
        r'(fprintf\( stderr, "ERROR: Runtime error in %s\(%d\) - ([^"\\%]+)[^\n]*\n\s*)exit\( 0 \);',
        lambda m: m[1] + 'editor_fault(r, "' + m[2].split(' (')[0].strip() + '");',
        code)
    for prefix, message in [('Process','Process not active'), ('Mnemonic 0x','Unsupported instruction'),
                            ('Critical Stack Problem StackBase=', 'Invalid operand stack')]:
        code = code.replace(f'editor_fault(r, "{prefix}")', f'editor_fault(r, "{message}")')
    if not count or count != code.count('ERROR: Runtime error in'):
        raise RuntimeError("Unsupported runtime diagnostics")
    reader = (runtime / "dcbr.c").read_text().replace(
        'dcb.sourcefiles[n] = 0 ;', 'dcb.sourcefiles[n] = (uint8_t *)strdup(filename);')
    # Embedded files retain the underlying FILE*. Standalone bytecode
    # without embedded assets no longer needs its stream after loading.
    reader = reader.replace('return dcb_load_from( fp, filename, 0 );',
        """int loaded = dcb_load_from(fp, filename, 0);
    if (!loaded || !dcb.data.NFiles) file_close(fp);
    return loaded;""")
    main = (src / 'core/bgdi/src/main.c').read_text()
    marker = 'if ( !appexefullpath ) appexefullpath = strdup( "" );'
    if main.count(marker) != 1:
        raise RuntimeError('Unsupported runtime executable path setup')
    main = main.replace(marker, 'free(arg0);\n    ' + marker)
    pool = (runtime / "strings.c").read_text() + '\n#include "pool.h"\n'
    out.mkdir(parents=True, exist_ok=True)
    for module, unit, header in [('librender','g_instance','sprites'), ('mod_sound','mod_sound','devices'), ('libgrbase','g_grlib','surfaces')]:
        body = (src / 'modules' / module / (unit + '.c')).read_text()
        (out / (unit + '.c')).write_text('/* Modified for FPG Editor debugging */\n' + body +
            f'\n#include "{header}.h"\n')
    # ADVANCE and XADVANCE update the two axes separately. Record both
    # actual positions without stopping the VM inside native code.
    motion = (src / 'modules/mod_grproc/mod_grproc.c').read_text()
    motion, count = re.subn(
        r'(?m)^ +LOCINT32\( mod_grproc, my, COORD[XY] \) [+-]= .*?;',
        r'\g<0>\n    editor_native_move();', motion)
    if count != 4:
        raise RuntimeError('Unsupported BennuGD native movement')
    # Output arguments may alias X and Y of any live instance.
    motion, count = re.subn(
        r'(?m)^ +\*\( int \* \)params\[[12]\] = r[xy] ;',
        r'\g<0>\n    editor_native_move();', motion)
    if count != 2:
        raise RuntimeError('Unsupported GET_REAL_POINT outputs')
    (out / 'mod_grproc.c').write_text(
        '/* Modified for FPG Editor debugging */\nextern void editor_native_move(void);\n' + motion)
    # Observe individual native output stores, including aliased output
    # pointers. Keep conditional writes inside their original guards.
    for unit, expected in [('mod_map',4), ('mod_wm',8), ('mod_flic',9)]:
        body = (src / 'modules' / unit / (unit + '.c')).read_text()
        pattern = (r'(?m)^([ \t]*)(\*\( int32_t \* \)bgd_ptr\( params\[\d\] \) = [^;\n]+;)'
                   if unit == 'mod_map' else
                   r'(?m)^([ \t]*if \(.*? )(\*\(\( int \* \).*?params\[.*? = [^;\n]+;)')
        body, count = re.subn(pattern, r'\1{ \2 editor_native_move(); }', body)
        if count != expected:
            raise RuntimeError(f"Unsupported {unit} outputs: {count}")
        (out / (unit + '.c')).write_text(
            '/* Modified for FPG Editor debugging */\nextern void editor_native_move(void);\n' + body)
    palette = (src / 'modules/libgrbase/g_pal.c').read_text()
    start = palette.index('void _get_rgba(')
    end = palette.index('void _get_rgb(',start)
    colors,count = re.subn(r'(?m)^([ \t]*)(\( \*[rgb] \) = [^;\n]+;)',
                           r'\1\2 editor_color_output();',palette[start:end])
    if count != 6:
        raise RuntimeError("Unsupported color outputs")
    (out / 'g_pal.c').write_text('/* Modified for FPG Editor debugging */\n'
        'extern void editor_color_output(void);\n' + palette[:start] + colors + palette[end:])
    frame = (src / 'modules/librender/g_frame.c').read_text()
    skip = 'if ( jump ) return ;'
    if frame.count(skip) != 1:
        raise RuntimeError("Unsupported renderer frame skip")
    frame = frame.replace(skip, """extern int editor_frame_skip(int);
    jump = editor_frame_skip(jump);
    if ( jump ) return ;""")
    (out / 'g_frame.c').write_text('/* Modified for FPG Editor debugging */\n' + frame)
    files = (src / 'core/common/files.c').read_text()
    marker = '    if ( open_raw( f, filename, mode ) )'
    if files.count(marker) != 1:
        raise RuntimeError('Unsupported file open implementation')
    files = files.replace(marker, '''    extern const char *editor_resource(const char *);
    const char *asset = mode[0]=='r' && !strchr(mode,'+') ? editor_resource(filename) : NULL;
    if (asset) {
        if (!open_raw(f, asset, mode)) { free(f); return NULL; }
        opened_files++;
        return f;
    }
''' + marker)
    (out / 'files.c').write_text('/* Modified for FPG Editor debugging */\n' + files)
    for name, data in [('main', main), ('interpreter', code), ('dcbr', reader), ('strings', pool)]:
        (out / (name + '.c')).write_text('/* Modified for FPG Editor debugging */\n' + data)


if __name__ == '__main__':
    source, output = map(Path, sys.argv[1:])
    prepare(source, output)
    for header in Path(__file__).parent.glob('*.h'):
        shutil.copyfile(header, output / header.name)
