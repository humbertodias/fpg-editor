#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(int, editor_input, (char *buf, int size), {
  if (!globalThis.debugInput)
    return 0;
  stringToUTF8(globalThis.debugInput, buf, size);
  globalThis.debugInput = '';
  return 1;
});
#endif

static void editor_vars(const char *scope, DCB_VAR *vars, unsigned count,
                        void *base) {
  if (!base || !vars)
    return;
  for (unsigned j = 0; j < count; ++j) {
    DCB_VAR v = vars[j];
    unsigned k = 0;
    while (k < dcb.data.NID && dcb.id[k].Code != v.ID)
      ++k;
    if (k == dcb.data.NID)
      continue;
    unsigned char *p = (unsigned char *)base + v.Offset;
    char value[256];
    int n;
    float f;
    switch (v.Type.BaseType[0]) {
    case TYPE_FLOAT:
      memcpy(&f, p, 4);
      snprintf(value, sizeof value, "%g", f);
      break;
    case TYPE_STRING: {
      memcpy(&n, p, 4);
      const char *s = (const char *)string_get(n);
      snprintf(value, sizeof value, "\"%.250s\"", s ? s : "");
      break;
    }
    case TYPE_INT:
      memcpy(&n, p, 4);
      snprintf(value, sizeof value, "%d", n);
      break;
    case TYPE_DWORD:
      memcpy(&n, p, 4);
      snprintf(value, sizeof value, "%u", (unsigned)n);
      break;
    case TYPE_SBYTE:
      snprintf(value, sizeof value, "%d", (signed char)*p);
      break;
    case TYPE_CHAR:
    case TYPE_BYTE:
      snprintf(value, sizeof value, "%u", *p);
      break;
    case TYPE_SHORT:
    case TYPE_WORD: {
      unsigned short w;
      memcpy(&w, p, 2);
      snprintf(value, sizeof value, "%d",
               v.Type.BaseType[0] == TYPE_SHORT ? (short)w : (int)w);
      break;
    }
    default:
      continue;
    }
    for (char *q = value; *q; ++q)
      if ((unsigned char)*q < 32)
        *q = ' ';
    printf("@dbg\tV\t%s\t%s\t%s\n", scope, dcb.id[k].Name, value);
  }
}

static void editor_sentence(INSTANCE *r, unsigned pc) {
  static char command[65536];
  static unsigned locations[65536];
  unsigned shift = dcb.data.Version < 0x0710 ? 24 : 20;
  unsigned mask = (1u << shift) - 1;
  unsigned file = pc >> shift, line = pc & mask;
  if (!line || file >= dcb.data.NSourceFiles || !dcb.sourcefiles[file])
    return;
  locations[LOCDWORD(r, PROCESS_ID) & 65535] = pc;
  const char *path = (const char *)dcb.sourcefiles[file];
  if (*command == 'c') {
    char key[2048];
    if (snprintf(key, sizeof key, "\t%u:%s\t", line, path) >= (int)sizeof key ||
        !strstr(command, key))
      return;
  }
  printf("@dbg\tB\t%s\t%u\n", path, line);
  for (INSTANCE *i = first_instance; i; i = i->next)
    printf("@dbg\tP\t%s\t%d\t%d\n", i->proc->name, LOCDWORD(i, PROCESS_ID),
           LOCDWORD(i, STATUS));
  INSTANCE *i = r;
  for (int depth = 0; i && depth < 128 && instance_exists(i);
       ++depth, i = i->called_by) {
    unsigned at = locations[LOCDWORD(i, PROCESS_ID) & 65535];
    unsigned id = at >> shift;
    printf("@dbg\tF\t%s\t%d\t%s\t%u\n", i->proc->name, LOCDWORD(i, PROCESS_ID),
           id < dcb.data.NSourceFiles && dcb.sourcefiles[id]
               ? (char *)dcb.sourcefiles[id]
               : "",
           at & mask);
  }
  int t = r->proc->type;
  editor_vars("private", dcb.proc[t].privar, dcb.proc[t].data.NPriVars,
              r->pridata);
  editor_vars("public", dcb.proc[t].pubvar, dcb.proc[t].data.NPubVars,
              r->pubdata);
  editor_vars("local", dcb.locvar, dcb.data.NLocVars, r->locdata);
  editor_vars("global", dcb.glovar, dcb.data.NGloVars, globaldata);
  puts("@dbg\tE");
  fflush(stdout);
#ifdef __EMSCRIPTEN__
  while (!editor_input(command, sizeof command))
    emscripten_sleep(20);
#else
  if (!fgets(command, sizeof command, stdin))
    exit(0);
#endif
}
