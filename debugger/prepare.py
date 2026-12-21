"""Generate the instrumented runtime sources without editing BennuGD64."""
from pathlib import Path
import re
import shutil
import sys


def prepare(src, out):
    runtime = src / "core/bgdrtm/src"
    code = (runtime / "interpreter.c").read_text()
    changes = {
        '#include "interpreter_p.h"': '#include "interpreter_p.h"\n#include "hook.h"',
        'int result = ( *p->func )( r, r->stack_ptr ) ;': 'int result = vm_syscall(r, p, ptr[1]);',
        '( *p->func )( r, r->stack_ptr ) ;\n                ptr += 2': 'vm_syscall(r, p, ptr[1]);\n                ptr += 2',
        'handler_hook_list[n].hook();\n            }\n            /* Hook */': 'handler_hook_list[n].hook();\n                vm_frame();\n            }\n            /* Hook */',
        'switch ( *ptr )': 'undo_before(r, *ptr);\n        switch ( *ptr )',
        'trace_sentence     = ptr[1];': 'ptr = editor_sentence(r, ptr);\n                trace_sentence     = ptr[1];',
    }
    for marker, replacement in changes.items():
        if code.count(marker) != 1:
            raise RuntimeError(f"Unsupported BennuGD interpreter at {marker}")
        code = code.replace(marker, replacement)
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
    pool = (runtime / "strings.c").read_text() + '\n#include "pool.h"\n'
    out.mkdir(parents=True, exist_ok=True)
    for name, data in [('interpreter', code), ('dcbr', reader), ('strings', pool)]:
        (out / (name + '.c')).write_text('/* Modified for FPG Editor debugging */\n' + data)


if __name__ == '__main__':
    source, output = map(Path, sys.argv[1:])
    prepare(source, output)
    for header in Path(__file__).parent.glob('*.h'):
        shutil.copyfile(header, output / header.name)
