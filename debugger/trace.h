// Statement-boundary trace. Keep a bounded set of typed scalar addresses
// from the DCB, and discard each instance's entries before memory is freed.
#include <time.h>
#define TRACE_SLOTS 1024
#define TRACE_BURST 512
typedef struct {
  unsigned owner, width, kind;
  unsigned char *address;
  unsigned char raw[4];
  char path[528], text[256];
} TraceSlot;
static TraceSlot trace_slots[TRACE_SLOTS];
static unsigned trace_count, trace_actor, trace_pc, trace_budget = TRACE_BURST;
static unsigned char trace_known[65536];
static unsigned trace_states[65536];
static int trace_global, trace_full, trace_gap;
static char trace_name[256];

static double trace_clock(void) {
#ifdef __EMSCRIPTEN__
  return emscripten_get_now();
#elif defined(_WIN32)
  LARGE_INTEGER frequency, counter;
  QueryPerformanceFrequency(&frequency);
  QueryPerformanceCounter(&counter);
  return (double)counter.QuadPart * 1000.0 / frequency.QuadPart;
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
#endif
}

static void trace_event(const char *kind, unsigned id, const char *name,
                        unsigned pc, unsigned owner, const char *field,
                        const char *before, const char *after) {
  if (!trace_budget) {
    if (trace_gap)
      return;
    trace_gap = 1;
    kind = "gap";
    field = before = after = "";
  } else
    --trace_budget;
  unsigned shift = dcb.data.Version < 0x0710 ? 24 : 20;
  unsigned file = pc >> shift;
  const char *path = pc && file < dcb.data.NSourceFiles && dcb.sourcefiles[file]
                         ? (const char *)dcb.sourcefiles[file]
                         : "";
  printf("@dbg\tT\t%s\t%u\t%s\t%s\t%u\t%u\t%s\t%s\t%s\n", kind, id, name, path,
         pc & ((1u << shift) - 1), owner, field, before, after);
  fflush(stdout);
}

static void trace_bind(INSTANCE *instance, const char *scope, const char *name,
                       unsigned char *p, unsigned width, unsigned kind) {
  if (!width || width > 4)
    return;
  if (trace_count == TRACE_SLOTS) {
    if (!trace_full)
      trace_event("limit", trace_actor, trace_name, trace_pc, 0, "", "", "");
    trace_full = 1;
    return;
  }
  TraceSlot *slot = &trace_slots[trace_count++];
  slot->owner = strcmp(scope, "global") ? LOCDWORD(instance, PROCESS_ID) : 0;
  slot->address = p;
  slot->width = width;
  slot->kind = kind;
  snprintf(slot->path, sizeof slot->path, "%s.%s", scope, name);
  memcpy(slot->raw, p, width);
  editor_format(kind, p, slot->text);
}

static void trace_compare(const char *kind, unsigned actor, const char *name,
                          unsigned pc) {
  for (unsigned j = 0; j < trace_count; j++) {
    TraceSlot *slot = &trace_slots[j];
    if (!memcmp(slot->raw, slot->address, slot->width))
      continue;
    char text[256];
    editor_format(slot->kind, slot->address, text);
    if (strcmp(text, slot->text)) {
      // A return value can be assigned in the caller after the callee exits.
      INSTANCE *owner = slot->owner && slot->owner != actor
                            ? instance_get(slot->owner)
                            : NULL;
      if (owner)
        trace_event(kind, slot->owner, owner->proc->name,
                    locations[slot->owner & 65535], slot->owner, slot->path,
                    slot->text, text);
      else
        trace_event(kind, actor, name, pc, slot->owner, slot->path, slot->text,
                    text);
    }
    memcpy(slot->raw, slot->address, slot->width);
    strcpy(slot->text, text);
  }
}

static void trace_created(INSTANCE *i) {
  unsigned id = LOCDWORD(i, PROCESS_ID);
  trace_states[id & 65535] = LOCDWORD(i, STATUS);
  trace_event("created", id, i->proc->name, 0, LOCDWORD(i, FATHER), "", "", "");
}
static void trace_destroyed(INSTANCE *i) {
  unsigned id = LOCDWORD(i, PROCESS_ID);
  if (!trace_gap)
    trace_compare("change", trace_actor, trace_name, trace_pc);
  trace_event("ended", id, i->proc->name, locations[id & 65535], 0, "", "", "");
  for (unsigned j = trace_count; j > 0; --j)
    if (trace_slots[j - 1].owner == id)
      trace_slots[j - 1] = trace_slots[--trace_count];
  trace_known[id & 65535] = 0;
}

static void trace_statement(INSTANCE *r, unsigned pc) {
  static unsigned ticks;
  static double next;
  if (!trace_budget && (++ticks & 255) == 0 && trace_clock() >= next) {
    trace_budget = 128;
    next = trace_clock() + 1000;
  }
  if (!trace_budget) {
    if (!trace_gap)
      trace_event("gap", trace_actor, trace_name, trace_pc, 0, "", "", "");
    return;
  }
  if (!next)
    next = trace_clock() + 1000;
  unsigned id = LOCDWORD(r, PROCESS_ID);
  int recovering = trace_gap;
  if (trace_gap) {
    trace_gap = 0;
    trace_count = trace_global = trace_full = trace_actor = 0;
    memset(trace_known, 0, sizeof trace_known);
  }
  if (!trace_actor) {
    for (INSTANCE *i = first_instance; i; i = i->next) {
      if (!recovering)
        trace_created(i);
      else
        trace_event("observed", LOCDWORD(i, PROCESS_ID), i->proc->name,
                    locations[LOCDWORD(i, PROCESS_ID) & 65535],
                    LOCDWORD(i, FATHER), "", "", "");
    }
  } else
    trace_compare("change", trace_actor, trace_name, trace_pc);
  if (trace_actor != id) {
    trace_event("scheduled", id, r->proc->name, pc, 0, "", "", "");
  }
  trace_actor = id;
  trace_pc = pc;
  snprintf(trace_name, sizeof trace_name, "%s", r->proc->name);
  for (INSTANCE *i = first_instance; i; i = i->next) {
    unsigned pid = LOCDWORD(i, PROCESS_ID), state = LOCDWORD(i, STATUS);
    unsigned *previous = &trace_states[pid & 65535];
    if (state != *previous) {
      char old[16], current[16];
      snprintf(old, sizeof old, "%u", *previous);
      snprintf(current, sizeof current, "%u", state);
      trace_event("state", pid, i->proc->name, locations[pid & 65535], 0, "",
                  old, current);
      *previous = state;
    }
  }
  if (!trace_known[id & 65535]) {
    editor_snapshot(r, NULL, 0, 1);
    trace_global = 1;
    trace_known[id & 65535] = 1;
  }
  trace_event("statement", id, trace_name, pc, 0, "", "", "");
}
