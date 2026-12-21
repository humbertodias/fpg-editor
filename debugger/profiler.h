// Runtime-side sampling. trace_clock is monotonic and measured in ms.
#if defined(__EMSCRIPTEN__)
#include <emscripten/heap.h>
#elif defined(_WIN32)
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif
#endif

static double profiler_cpu(void) {
#if defined(__EMSCRIPTEN__)
  return -1;
#elif defined(_WIN32)
  FILETIME create, exit_time, kernel, user;
  if (!GetProcessTimes(GetCurrentProcess(), &create, &exit_time, &kernel,
                       &user))
    return -1;
  ULARGE_INTEGER k, u;
  k.LowPart = kernel.dwLowDateTime;
  k.HighPart = kernel.dwHighDateTime;
  u.LowPart = user.dwLowDateTime;
  u.HighPart = user.dwHighDateTime;
  return (k.QuadPart + u.QuadPart) / 10000.0;
#else
  struct rusage r;
  if (getrusage(RUSAGE_SELF, &r))
    return -1;
  return (r.ru_utime.tv_sec + r.ru_stime.tv_sec) * 1000.0 +
         (r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1000.0;
#endif
}

static uint64_t profiler_memory(void) {
#if defined(__EMSCRIPTEN__)
  return emscripten_get_heap_size();
#elif defined(_WIN32)
  PROCESS_MEMORY_COUNTERS counters;
  typedef BOOL(WINAPI * MemoryQuery)(HANDLE, PROCESS_MEMORY_COUNTERS *, DWORD);
  MemoryQuery query = (MemoryQuery)GetProcAddress(
      GetModuleHandleA("kernel32.dll"), "K32GetProcessMemoryInfo");
  if (query && query(GetCurrentProcess(), &counters, sizeof counters))
    return counters.WorkingSetSize;
#elif defined(__APPLE__)
  mach_task_basic_info_data_t info;
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info,
                &count) == KERN_SUCCESS)
    return info.resident_size;
#elif defined(__linux__)
  FILE *fp = fopen("/proc/self/statm", "r");
  if (fp) {
    unsigned long pages = 0;
    int ok = fscanf(fp, "%*s %lu", &pages);
    fclose(fp);
    long size = sysconf(_SC_PAGESIZE);
    if (ok == 1 && size > 0)
      return (uint64_t)pages * size;
  }
#endif
  return 0;
}

// A slot belongs to a process instance or a function definition. PROCDEF
// lives for the DCB lifetime; never retain an INSTANCE after instance_go.
typedef struct {
  PROCDEF *proc;
  unsigned pid, runs;
  double ms;
} EditorCost;
#define EDITOR_COST_LIMIT 512
static EditorCost costs[EDITOR_COST_LIMIT + 1];
// Stable one-based slot indices, with at most 50% hash table occupancy.
// Keep costs[] addresses valid across nested calls and sample boundaries.
static unsigned short cost_index[EDITOR_COST_LIMIT * 2];
static unsigned cost_count, profile_frames;
static EditorCost *executing;
static double switched_at, sample_start, cpu_start;
static int profiling, profile_waiting;

static void profile_charge(double now) {
  if (executing && !profile_waiting)
    executing->ms += now - switched_at;
  switched_at = now;
}

static void profile_resume(void) {
  sample_start = switched_at = trace_clock();
  cpu_start = profiler_cpu();
  profiling = 1;
  profile_waiting = 0;
}

#include "contacts.h"
#include "native.h"
extern void editor_maps(void);
extern void editor_channels(void);
extern void editor_sprite(INSTANCE *, unsigned, unsigned, int, int, int);
extern void editor_end_sprites(unsigned, int);
extern void editor_collisions(void);
static double scene_time, maps_time;
static int reading_scene;
static void editor_scene(int full) {
  reading_scene = 1;
  scene_time = trace_clock();
  if (full || scene_time - maps_time >= 500) {
    editor_maps();
    maps_time = scene_time;
  } else {
    puts("@dbg\tVFAST");
  }
  if (scanning_frame == 2)
    printf("@dbg\tVPOSE\t%u\t%u\n", visual_frame, ++pose_index);
  else if (scanning_frame)
    printf("@dbg\tVFRAME\t%u\n", visual_frame);
  // Full samples and pauses resynchronize the client. Intermediate
  // frames still run every collision check and send all contact records.
  int delta = scanning_frame != 0 && !full;
  if (delta)
    puts("@dbg\tVDELTA");
  if (native_active)
    printf("@dbg\tVSOURCE\t%.96s\n", native_active);
  if (native_axis == 1)
    puts("@dbg\tVAXIS");
  unsigned count = 0;
  INSTANCE *i = first_instance;
  for (; i && count < 512; i = i->next, ++count)
    editor_sprite(i, LOCDWORD(i, PROCESS_ID), count, delta,
                  scanning_frame && continuous ? native_axis + 1 : 0, curves);
  editor_end_sprites(count, delta);
  if (i)
    puts("@dbg\tVLIMIT");
  editor_collisions();
  editor_channels();
  if (full)
    native_flush();
  puts("@dbg\tVEND");
  reading_scene = 0;
}
static void profile_sample(int force) {
  if (!profiling || profile_waiting)
    return;
  double now = trace_clock(), elapsed = now - sample_start;
  if (!force && elapsed < 500)
    return;
  profile_charge(now);
  double cpu = profiler_cpu();
  long long used = cpu_start < 0 || cpu < cpu_start
                       ? -1
                       : (long long)((cpu - cpu_start) * 1000);
  for (unsigned i = 0; i <= cost_count; i++) {
    EditorCost *slot = &costs[i];
    if (!slot->runs && !slot->ms)
      continue;
    const char *name = slot->proc ? slot->proc->name : "";
    printf("@dbg\tCOST\t%u\t%c\t%u\t%llu\t%.255s\n", slot->pid,
           !slot->proc                           ? 'O'
           : (slot->proc->flags & PROC_FUNCTION) ? 'F'
                                                 : 'P',
           slot->runs, (unsigned long long)(slot->ms * 1000 + 0.5),
           name ? name : "");
    slot->ms = 0;
    slot->runs = 0;
  }
  printf("@dbg\tPERF\t%llu\t%lld\t%llu\t%u\n",
         (unsigned long long)(elapsed * 1000 + 0.5), used,
         (unsigned long long)profiler_memory(), profile_frames);

  native_flush();
  fflush(stdout);
  profile_frames = 0;
  profile_resume();
}
static void profile_pause(void) {
  profile_sample(1);
  profile_waiting = 1;
}
static void profile_tick(void) {
  static unsigned ticks;
  if ((++ticks & 255) == 0) {
    if (profiling && !profile_waiting && trace_clock() - scene_time >= 500)
      editor_scene(1);
    profile_sample(0);
  }
}
extern int editor_pose_changed(INSTANCE *, unsigned, unsigned);
static int visual_changed(void) {
  static unsigned previous;
  unsigned count = 0;
  int changed = 0;
  for (INSTANCE *i = first_instance; i && count < 512; i = i->next, ++count)
    changed |= editor_pose_changed(i, LOCDWORD(i, PROCESS_ID), count);
  changed |= previous > count;
  previous = count;
  return changed;
}
static void capture_transition(int kind) {
  bank = !bank;
  pair_counts[bank] = 0;
  scanning_frame = kind;
  editor_scene(0);
  scanning_frame = 0;
}
static void visual_statement(void) {
  if (track_motion && !profile_waiting && visual_changed())
    capture_transition(2);
}
// Capture intermediate poses only. Breakpoint delivery stays at the next
// safe PRG statement, outside native calls and partially evaluated operands.
void editor_native_move(void) {
  if (!native_axis) {
    visual_statement();
    return;
  }
  // Keep the actual X-only state for discrete contacts, then sweep the
  // whole native vector once, including horizontal moves with unchanged Y.
  int changed = visual_changed();
  if (changed || native_axis == 2)
    capture_transition(2);
  native_axis = native_axis == 1 && changed ? 2 : 0;
}
// Palette conversion is also used inside debugger previews. Only inspect
// direct native output arguments, never recurse into scene collection.
void editor_color_output(void) {
  if (!reading_scene && native_active &&
      vm_named("GET_RGB GET_RGBA RGB_GET RGBA_GET", native_active))
    visual_statement();
}
static void visual_store(INSTANCE *r, uintptr_t address) {
  if (!track_motion || profile_waiting)
    return;
  if (address - (uintptr_t)r->locdata < dcb.data.SLocal) {
    visual_statement();
    return;
  }
  // Remote writes use another instance's local block.
  if (address - (uintptr_t)globaldata < dcb.data.SGlobal ||
      address - (uintptr_t)r->pridata < r->private_size)
    return;
  for (INSTANCE *i = first_instance; i; i = i->next)
    if (address - (uintptr_t)i->locdata < dcb.data.SLocal) {
      visual_statement();
      return;
    }
}
static void profile_frame(void) {
  if (!profiling || profile_waiting)
    return;
  pause_ticks = 0;
  profile_frames++;
  // Even a one-frame contact must survive UI throttling.
  ++visual_frame;
  pose_index = 0;
  if (track_motion)
    visual_changed();
  capture_transition(1);
  if (frame_step)
    frame_pending = 1;
  fflush(stdout);
  profile_sample(0);
}
static EditorCost *profile_enter(INSTANCE *r) {
  if (!profiling)
    profile_resume();
  EditorCost *parent = executing;
  profile_charge(trace_clock());
  unsigned pid = (r->proc->flags & PROC_FUNCTION) ? 0 : LOCDWORD(r, PROCESS_ID);
  unsigned mask = EDITOR_COST_LIMIT * 2 - 1;
  unsigned key = (pid ^ (unsigned)((uintptr_t)r->proc >> 4)) & mask;
  unsigned i = cost_count;
  while (cost_index[key]) {
    unsigned slot = cost_index[key] - 1;
    if (costs[slot].pid == pid && costs[slot].proc == r->proc) {
      i = slot;
      break;
    }
    key = (key + 1) & mask;
  }
  if (i == cost_count && i < EDITOR_COST_LIMIT) {
    costs[i].proc = r->proc;
    costs[i].pid = pid;
    cost_index[key] = ++cost_count;
  }
  executing = &costs[i];
  if (!profile_waiting)
    executing->runs++;
  return parent;
}
static void profile_leave(EditorCost *parent) {
  profile_charge(trace_clock());
  executing = parent;
  if (!parent && (!first_instance || must_exit))
    profile_sample(1);
}
