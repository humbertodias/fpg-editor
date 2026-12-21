#include "input.h"
#include "values.h"
#include "profiler.h"

// Resolve each saved watchpoint against the new instance's DCB. Ignore
// instances that do not yet exist when rewinding across process creation.
static char saved_points[24576];
static void rearm_points(INSTANCE *active) {
  char *list = saved_points;
  while (*list) {
    char *next = strchr(list, ';');
    if (next)
      *next++ = 0;
    char *scope = strchr(list, ':');
    if (!scope)
      break;
    *scope++ = 0;
    char *name = strchr(scope, ':');
    if (!name)
      break;
    *name++ = 0;
    unsigned pid = strtoul(list, NULL, 10);
    INSTANCE *owner = pid ? instance_get(pid) : active;
    if (owner && (!pid || LOCDWORD(owner, PROCESS_ID) == pid)) {
      char edit[560];
      int n = snprintf(edit, sizeof edit, "%s\t%s\t", scope, name);
      if (n > 0 && n < sizeof edit)
        editor_snapshot(owner, edit, 2, 0);
    }
    if (!next)
      break;
    list = next;
  }
  saved_points[0] = 0;
}

static int *editor_stop(INSTANCE *r, int *ip, const char *fault) {
  static char command[65536], input[VM_READINGS * 16 + 65536];
  static unsigned targets[128], count;
  unsigned current = LOCDWORD(r, PROCESS_ID);
  editor_register();
  unsigned shift = dcb.data.Version < 0x0710 ? 24 : 20;
  unsigned mask = (1u << shift) - 1;
  unsigned pc = fault ? locations[current & 65535] : ip[1];
  int arrived = 0;
  if (fault) {
    if (vm_target) {
      vm_barrier();
      return NULL;
    }
    profile_pause();
    undo_clear();
    vm_blocked = 1;
    printf("@dbg\tFAULT\t%s\n", fault);
  } else {
    unsigned file = pc >> shift, line = pc & mask;
    if (!line || file >= dcb.data.NSourceFiles || !dcb.sourcefiles[file])
      return ip;
    const char *path = (const char *)dcb.sourcefiles[file];
    vm_enter(r, ip);
    arrived = vm_target && vm.step == vm_target;
    if (vm_target && !arrived) {
      locations[current & 65535] = pc;
      if (editor_pause_requested())
        vm_barrier();
      return ip;
    }
    vm_target = 0;
    undo_checkpoint(r, ip);
    trace_statement(r, pc);
    locations[current & 65535] = pc;
    int step = arrived || !*command || *command == 's';
    for (unsigned j = 0; j < count; j++)
      if (targets[j] == current)
        step = 1;
    if (editor_pause_requested()) {
      puts("@dbg\tM");
      step = 1;
    }
    if (!arrived)
      visual_statement();
    if (visual_stop())
      step = 1;
    if (editor_changes())
      step = 1;
    if (!step) {
      char key[2048];
      if (snprintf(key, sizeof key, "\t%u:%s\t", line, path) >=
              (int)sizeof key ||
          !strstr(command, key))
        return ip;
      puts("@dbg\tH");
    }
    if (trace_gap) {
      trace_budget = TRACE_BURST;
      trace_statement(r, pc);
    }
    profile_pause();
    editor_freeze(1);
    if (arrived)
      bundle_restore();
    // Keep small pauses replayable without requiring an explicit pin.
    if (!arrived && !vm_blocked && dcb.data.SGlobal < 65536)
      vm_capture(r, ip, 65536);
  }
  INSTANCE *root = r, *selected = r;
  char *edit = NULL;
  int toggle = 0;
  for (;;) {
    if (arrived) {
      rearm_points(r);
      vm_capture(r, ip, 4194304);
      arrived = 0;
    }
    editor_scene(1);
    unsigned selected_id = LOCDWORD(selected, PROCESS_ID);
    unsigned pos = locations[selected_id & 65535];
    unsigned src = pos >> shift;
    printf("@dbg\tB\t%s\t%u\n",
           src < dcb.data.NSourceFiles && dcb.sourcefiles[src]
               ? (char *)dcb.sourcefiles[src]
               : "",
           pos & mask);
    printf("@dbg\tC\t%u\t%u\t%u\n", current, LOCDWORD(root, PROCESS_ID),
           selected_id);
    for (INSTANCE *i = first_instance; i; i = i->next)
      printf("@dbg\tP\t%s\t%d\t%d\n", i->proc->name, LOCDWORD(i, PROCESS_ID),
             LOCDWORD(i, STATUS));
    INSTANCE *i = root;
    for (int depth = 0; i && depth < 128 && instance_exists(i);
         ++depth, i = i->called_by) {
      unsigned at = locations[LOCDWORD(i, PROCESS_ID) & 65535];
      unsigned id = at >> shift;
      printf("@dbg\tF\t%s\t%d\t%s\t%u\n", i->proc->name,
             LOCDWORD(i, PROCESS_ID),
             id < dcb.data.NSourceFiles && dcb.sourcefiles[id]
                 ? (char *)dcb.sourcefiles[id]
                 : "",
             at & mask);
    }
    editor_snapshot(selected, edit, toggle, 0);
    if (edit && !toggle)
      trace_compare("edit", selected_id, selected->proc->name, pos);
    for (unsigned j = 0; j < point_count; j++)
      printf("@dbg\tPOINT\t%u:%s:%s\n", points[j].owner, points[j].scope,
             points[j].name);
    printf("@dbg\tK\t%u\t%d\n", undo_size, undo_pin);
    // One write per chunk keeps long recordings inexpensive on stdio pipes.
    static const char digits[] = "0123456789abcdef";
    unsigned j = 0;
    do {
      char chunk[4097];
      unsigned used = 0;
      const char *tag = j ? "MORE_READS" : "READS";
      while (j < vm.inputs && used < 4096) {
        uint64_t pair = ((uint64_t)readings[j].key << 32) | readings[j].value;
        for (int shift = 60; shift >= 0; shift -= 4)
          chunk[used++] = digits[(pair >> shift) & 15];
        ++j;
      }
      chunk[used] = 0;
      printf("@dbg\t%s\t%s\n", tag, chunk);
    } while (j < vm.inputs);
    printf("@dbg\tVM\t%u\t%016llx\t%016llx\n", vm_blocked ? 0 : vm.step,
           (unsigned long long)vm.path, (unsigned long long)vm.previous);
    puts("@dbg\tE");
    fflush(stdout);
    do {
#ifdef __EMSCRIPTEN__
      while (!editor_input(input, sizeof input))
        emscripten_sleep(20);
#else
      if (!fgets(input, sizeof input, stdin))
        exit(0);
#endif
      if (*input == 'x' && input[1] == ' ' && vm.step == 1)
        bundle_part(input + 2);
      else if (*input != 'p')
        break;
    } while (1);
    if (fault && *input != 'i' && *input != 'f') {
      if (strchr("edbjk", *input)) {
        puts("@dbg\tR\tblocked");
        continue;
      }
      exit(1);
    }
    edit = NULL;
    toggle = 0;
    if (*input == 'z' && vm.step == 1 && !vm_blocked) {
      extern int editor_clock(const char *);
      char *clock;
      unsigned target = strtoul(input + 1, &clock, 10);
      char *data = strchr(clock, '\t');
      if (data)
        *data++ = 0;
      char *rules = data ? strchr(data, '\t') : NULL;
      if (rules) {
        *rules++ = 0;
        rules[strcspn(rules, "\r\n")] = 0;
        if (strlen(rules) >= sizeof saved_points)
          exit(1);
        strcpy(saved_points, rules);
      }
      if ((data && !vm_inputs(data)) ||
          (*clock == ' ' && !editor_clock(clock + 1))) {
        puts("@dbg\tZ\tclock");
        fflush(stdout);
        exit(1);
      }
      if (target && target <= 1000000) {
        bundle_open();
        if (target == 1) {
          bundle_restore();
          arrived = 1;
          continue;
        }
        editor_freeze(0);
        vm_target = target;
        return ip;
      }
    }
    if (*input == 'k') {
      vm_capture(r, ip, 4194304);
      if (undo_size && undo_frame(undo_size - 1)->count)
        undo_checkpoint(r, ip);
      undo_pin = (int)undo_size - 1;
      puts("@dbg\tR\tsnapshot");
    } else if (*input == 'b' || *input == 'j') {
      int *restored =
          undo_restore(r, *input == 'b' ? (int)undo_size - 2 : undo_pin);
      if (!restored) {
        puts("@dbg\tR\tblocked");
        continue;
      }
      ip = restored;
      pc = ip[1];
      selected = root = r;
      count = 0;
      locations[current & 65535] = pc;
      trace_budget = TRACE_BURST;
      puts("@dbg\tR\treverse");
      trace_compare("restore", current, r->proc->name, pc);
      trace_statement(r, pc);
    } else if (*input == 'i' || *input == 'f') {
      unsigned id = strtoul(input + 2, NULL, 10);
      INSTANCE *candidate = instance_get(id);
      if (candidate && LOCDWORD(candidate, PROCESS_ID) == id) {
        selected = candidate;
        if (*input == 'i')
          root = candidate;
      }
    } else if (*input == 'e' || *input == 'd') {
      toggle = *input == 'd';
      if (!toggle)
        vm_barrier();
      edit = input + 2;
    } else
      break;
  }
  editor_freeze(0);
  profile_resume();
  // A rejected conditional breakpoint must preserve the pending step.
  if (*input == 'r')
    return ip;
  trace_budget = TRACE_BURST;
  if (strlen(input) >= sizeof command)
    exit(1);
  strcpy(command, input);
  visual_arm(command);
  count = 0;
  if (*command == 'o' || *command == 'u') {
    INSTANCE *frame = *command == 'o' ? r : r->called_by;
    while (frame && count < 128 && instance_exists(frame)) {
      targets[count++] = LOCDWORD(frame, PROCESS_ID);
      frame = frame->called_by;
    }
  }
  return ip;
}

static int *editor_sentence(INSTANCE *r, int *ip) {
  profile_tick();
  return editor_stop(r, ip, NULL);
}

static void editor_fault(INSTANCE *r, const char *detail) {
  editor_stop(r, NULL, detail);
  exit(1);
}
