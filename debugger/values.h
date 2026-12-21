#include "data.h"
#include <errno.h>
#include <math.h>

// Only resolve names against the current stopped instance. Never accept an
// address or a type from the editor.
typedef struct {
  const char *scope;
  const char *target;
  const char *input;
  INSTANCE *instance;
  int toggle, changed, tracing;
  unsigned remaining;
} Inspection;

static unsigned editor_size(DCB_TYPEDEF type, unsigned level, unsigned depth) {
  if (level >= MAX_TYPECHUNKS || depth > 16)
    return 0;
  switch (type.BaseType[level]) {
  case TYPE_CHAR:
  case TYPE_SBYTE:
  case TYPE_BYTE:
    return 1;
  case TYPE_WORD:
  case TYPE_SHORT:
    return 2;
  case TYPE_ARRAY: {
    unsigned stride = editor_size(type, level + 1, depth + 1);
    return stride && type.Count[level] <= UINT32_MAX / stride
               ? stride * type.Count[level]
               : 0;
  }
  case TYPE_STRUCT: {
    unsigned id = type.Members, size = 0;
    if (id >= dcb.data.NVarSpaces)
      return 0;
    for (unsigned j = 0; j < dcb.varspace[id].NVars; j++) {
      DCB_VAR field = dcb.varspace_vars[id][j];
      unsigned bytes = editor_size(field.Type, 0, depth + 1);
      if (!bytes || field.Offset > UINT32_MAX - bytes)
        return 0;
      if (field.Offset + bytes > size)
        size = field.Offset + bytes;
    }
    return size;
  }
  case TYPE_POINTER:
  case TYPE_INT:
  case TYPE_STRING:
  case TYPE_DWORD:
  case TYPE_FLOAT:
    return 4;
  default:
    return 0;
  }
}

static int editor_write(unsigned char *p, unsigned type, const char *input) {
  char *end;
  errno = 0;
  if (type == TYPE_STRING) {
    int old;
    memcpy(&old, p, 4);
    int replacement = string_new(input);
    string_use(replacement);
    memcpy(p, &replacement, 4);
    string_discard(old);
    return 1;
  }
  if (type == TYPE_FLOAT) {
    float f = strtof(input, &end);
    if (errno || input == end || *end || !isfinite(f))
      return 0;
    memcpy(p, &f, 4);
    return 1;
  }
  long long value = strtoll(input, &end, 10);
  if (errno || input == end || *end)
    return 0;
  unsigned bits;
  switch (type) {
  case TYPE_CHAR:
  case TYPE_SBYTE:
  case TYPE_BYTE:
    bits = 8;
    break;
  case TYPE_SHORT:
  case TYPE_WORD:
    bits = 16;
    break;
  case TYPE_DWORD:
  case TYPE_INT:
    bits = 32;
    break;
  default:
    return 0;
  }
  int sign = type == TYPE_SBYTE || type == TYPE_SHORT || type == TYPE_INT;
  long long limit = 1LL << (bits - sign);
  if (value >= limit || value < (sign ? -limit : 0))
    return 0;
  if (bits == 8)
    *p = (uint8_t)value;
  else if (bits == 16) {
    uint16_t w = value;
    memcpy(p, &w, 2);
  } else {
    uint32_t n = value;
    memcpy(p, &n, 4);
  }
  return 1;
}

static void editor_format(unsigned kind, const unsigned char *p, char *value) {
  int n;
  float f;
  switch (kind) {
  case TYPE_FLOAT:
    memcpy(&f, p, 4);
    snprintf(value, 256, "%.9g", f);
    break;
  case TYPE_STRING: {
    memcpy(&n, p, 4);
    const char *s = (const char *)string_get(n);
    snprintf(value, 256, "\"%.250s\"", s ? s : "");
    break;
  }
  case TYPE_INT:
    memcpy(&n, p, 4);
    snprintf(value, 256, "%d", n);
    break;
  case TYPE_DWORD:
    memcpy(&n, p, 4);
    snprintf(value, 256, "%u", (unsigned)n);
    break;
  case TYPE_SBYTE:
    snprintf(value, 256, "%d", (signed char)*p);
    break;
  case TYPE_CHAR:
  case TYPE_BYTE:
    snprintf(value, 256, "%u", *p);
    break;
  case TYPE_SHORT:
  case TYPE_WORD: {
    unsigned short w;
    memcpy(&w, p, 2);
    snprintf(value, 256, "%d", kind == TYPE_SHORT ? (short)w : (int)w);
    break;
  }
  default:
    return;
  }
  for (char *q = value; *q; ++q)
    if ((unsigned char)*q < 32)
      *q = ' ';
}
static void editor_snapshot(INSTANCE *, char *, int, int);
#include "trace.h"

#include "reverse.h"

static void editor_vars(Inspection *, DCB_VAR *, unsigned, unsigned char *,
                        unsigned, const char *, unsigned);
static void editor_value(Inspection *view, DCB_TYPEDEF type, unsigned level,
                         unsigned char *p, unsigned bytes, const char *name,
                         unsigned depth) {
  if (!view->remaining || depth > 16 || level >= MAX_TYPECHUNKS)
    return;
  view->remaining--;
  unsigned kind = type.BaseType[level];
  if (kind == TYPE_ARRAY) {
    unsigned stride = editor_size(type, level + 1, depth + 1);
    if (!stride)
      return;
    for (unsigned k = 0;
         k < type.Count[level] && k < bytes / stride && view->remaining; k++) {
      char path[512];
      if (snprintf(path, sizeof path, "%s[%u]", name, k) >= (int)sizeof path)
        break;
      editor_value(view, type, level + 1, p + k * stride, stride, path,
                   depth + 1);
    }
    return;
  }
  if (kind == TYPE_STRUCT) {
    unsigned id = type.Members;
    if (id < dcb.data.NVarSpaces)
      editor_vars(view, dcb.varspace_vars[id], dcb.varspace[id].NVars, p, bytes,
                  name, depth + 1);
    return;
  }
  if (editor_size(type, level, depth) > bytes || kind == TYPE_POINTER)
    return;
  if (view->tracing) {
    trace_bind(view->instance, view->scope, name, p,
               editor_size(type, level, depth), kind);
    return;
  }
  int selected = view->target && !view->changed && !strcmp(view->target, name);
  if (selected && view->toggle)
    view->changed = 1;
  if (selected && !view->toggle &&
      (!strcmp(view->scope, "private") || !strcmp(view->scope, "public") ||
       !strcmp(view->scope, "global"))) {
    if (kind == TYPE_STRING)
      undo_clear();
    else
      undo_write(p, editor_size(type, level, depth));
    view->changed = editor_write(p, kind, view->input);
  }
  if (view->toggle == 2 && !selected)
    return;
  if (point_count || (selected && view->toggle))
    editor_point(view->instance, view->scope, name, p,
                 editor_size(type, level, depth), kind,
                 selected && view->toggle);
  if (view->toggle == 2)
    return;
  char value[256] = {0};
  editor_format(kind, p, value);
  printf("@dbg\tV\t%s\t%s\t%s\n", view->scope, name, value);
}

static void editor_vars(Inspection *view, DCB_VAR *vars, unsigned count,
                        unsigned char *base, unsigned bytes, const char *parent,
                        unsigned depth) {
  if (!base || !vars)
    return;
  for (unsigned j = 0; j < count && view->remaining; ++j) {
    DCB_VAR v = vars[j];
    unsigned k = 0;
    while (k < dcb.data.NID && dcb.id[k].Code != v.ID)
      ++k;
    if (k == dcb.data.NID || v.Offset >= bytes)
      continue;
    char path[512];
    if (snprintf(path, sizeof path, "%s%s%s", parent, *parent ? "." : "",
                 dcb.id[k].Name) >= (int)sizeof path)
      continue;
    editor_value(view, v.Type, 0, base + v.Offset, bytes - v.Offset, path,
                 depth);
  }
}

static void editor_snapshot(INSTANCE *r, char *edit, int toggle, int tracing) {
  char *scope = edit, *name = NULL, *input = NULL;
  if (edit && (name = strchr(edit, '\t')) && (input = strchr(name + 1, '\t'))) {
    *name++ = 0;
    *input++ = 0;
    input[strcspn(input, "\r\n")] = 0;
  } else
    scope = NULL;
  int t = r->proc->type;
  Inspection view = {.instance = r, .toggle = toggle, .tracing = tracing};
#define INSPECT(label, vars, count, base, size)                                \
  do {                                                                         \
    view.scope = label;                                                        \
    view.remaining = 2048;                                                     \
    view.target = scope && !strcmp(scope, label) ? name : NULL;                \
    view.input = input;                                                        \
    editor_vars(&view, vars, count, (unsigned char *)base, size, "", 0);       \
    if (!tracing && !view.remaining)                                           \
      puts("@dbg\tL");                                                         \
  } while (0)
  INSPECT("private", dcb.proc[t].privar, dcb.proc[t].data.NPriVars, r->pridata,
          dcb.proc[t].data.SPrivate);
  INSPECT("public", dcb.proc[t].pubvar, dcb.proc[t].data.NPubVars, r->pubdata,
          dcb.proc[t].data.SPublic);
  INSPECT("local", dcb.locvar, dcb.data.NLocVars, r->locdata, dcb.data.SLocal);
  if (!tracing || !trace_global)
    INSPECT("global", dcb.glovar, dcb.data.NGloVars, globaldata,
            dcb.data.SGlobal);
#undef INSPECT
  if (edit && toggle != 2 && !view.changed)
    puts("@dbg\tX");
}
