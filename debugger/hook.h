#include "input.h"
#include "values.h"

static int *editor_sentence(INSTANCE *r, int *ip) {
  unsigned pc = ip[1];
  static char command[65536], input[65536];
  static unsigned targets[128], count;
  unsigned current = LOCDWORD(r, PROCESS_ID);
  editor_register();
  unsigned shift = dcb.data.Version < 0x0710 ? 24 : 20;
  unsigned mask = (1u << shift) - 1;
  unsigned file = pc >> shift, line = pc & mask;
  if (!line || file >= dcb.data.NSourceFiles || !dcb.sourcefiles[file])
    return ip;
  const char *path = (const char *)dcb.sourcefiles[file];
  undo_checkpoint(r, ip);
  trace_statement(r, pc);
  locations[current & 65535] = pc;
  int step = !*command || *command == 's';
  for (unsigned j = 0; j < count; j++)
    if (targets[j] == current)
      step = 1;
  if (editor_pause_requested()) {
    puts("@dbg\tM");
    step = 1;
  }
  if (editor_changes())
    step = 1;
  if (!step) {
    char key[2048];
    if (snprintf(key, sizeof key, "\t%u:%s\t", line, path) >= (int)sizeof key ||
        !strstr(command, key))
      return ip;
    puts("@dbg\tH");
  }
  if (trace_gap) {
    trace_budget = TRACE_BURST;
    trace_statement(r, pc);
  }
  INSTANCE *root = r, *selected = r;
  char *edit = NULL;
  int toggle = 0;
  for (;;) {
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
    printf("@dbg\tK\t%u\t%d\n", undo_size, undo_pin);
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
    } while (*input == 'p');
    edit = NULL;
    toggle = 0;
    if (*input == 'k') {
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
      edit = input + 2;
    } else
      break;
  }
  // A rejected conditional breakpoint must preserve the pending step.
  if (*input == 'r')
    return ip;
  trace_budget = TRACE_BURST;
  strcpy(command, input);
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
