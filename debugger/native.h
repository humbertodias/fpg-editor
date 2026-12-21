// Shared dispatch for all PRG system functions and procedures, including
// unsupported replay calls. Never retain arguments, return values or handles.
typedef struct {
  unsigned calls, changes;
  double ms;
  int code, dirty;
  char name[97];
} NativeCost;
static NativeCost native_costs[1024];
static const char *native_active;
static int native_overflow, native_axis;
static int visual_changed(void);
static void capture_transition(int);

static void native_flush(void) {
  for (unsigned i = 0; i < 1024; ++i) {
    NativeCost *stat = &native_costs[i];
    if (!stat->dirty)
      continue;
    printf("@dbg\tVNATIVE\t%d\t%s\t%u\t%llu\t%u\n", stat->code, stat->name,
           stat->calls, (unsigned long long)(stat->ms * 1000 + .5),
           stat->changes);
    stat->dirty = 0;
  }
  if (native_overflow) {
    puts("@dbg\tVNATIVE_LIMIT");
    native_overflow = 0;
  }
}

static int visual_native(INSTANCE *r, SYSPROC *p, int code, const char *name,
                         intptr_t *args) {
  if (!track_motion || profile_waiting || vm_target)
    return (*p->func)(r, args);
  const char *parent = native_active;
  native_active = name ? name : "?";
  int parent_axis = native_axis;
  native_axis =
      continuous && name && vm_named("ADVANCE XADVANCE", name) ? 1 : 0;
  unsigned before = pose_index;
  double start = trace_clock();
  int result = (*p->func)(r, args);
  double elapsed = trace_clock() - start;
  native_axis = parent_axis;
  // Pixel and control-point mutations need a fresh mask even with the same
  // pose.
  if (visual_changed() ||
      (name &&
       (vm_named(
            "MAP_PUT_PIXEL MAP_CLEAR MAP_PUT MAP_XPUT MAP_XPUTNP "
            "MAP_BLOCK_COPY "
            "MAP_DEL MAP_UNLOAD UNLOAD_MAP MAP_SET_CENTER SET_CENTER SET_POINT "
            "POINT_SET "
            "FPG_ADD FPG_DEL FPG_UNLOAD FPG_LOAD PUT_PIXEL PUT XPUT PUT_SCREEN "
            "CLEAR_SCREEN SET_MODE",
            name) ||
        !strncmp(name, "DRAW_", 5))))
    capture_transition(2);
  unsigned i = (unsigned)code % 1024;
  unsigned probes = 0;
  while (native_costs[i].calls && native_costs[i].code != code &&
         probes < 1024) {
    i = (i + 1) % 1024;
    ++probes;
  }
  if (probes < 1024) {
    NativeCost *stat = &native_costs[i];
    if (!stat->calls) {
      stat->code = code;
      snprintf(stat->name, sizeof stat->name, "%.96s", native_active);
    }
    stat->calls++;
    stat->ms += elapsed;
    stat->changes += pose_index - before;
    stat->dirty = 1;
  } else
    native_overflow = 1;
  native_active = parent;
  return result;
}
