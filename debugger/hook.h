#include "input.h"
#include "values.h"

static void editor_sentence(INSTANCE *r, unsigned pc) {
  static char command[65536], input[65536];
  static unsigned targets[128], count;
  unsigned current = LOCDWORD(r, PROCESS_ID);
  static unsigned locations[65536];
  unsigned shift = dcb.data.Version < 0x0710 ? 24 : 20;
  unsigned mask = (1u << shift) - 1;
  unsigned file = pc >> shift, line = pc & mask;
  if (!line || file >= dcb.data.NSourceFiles || !dcb.sourcefiles[file])
    return;
  locations[LOCDWORD(r, PROCESS_ID) & 65535] = pc;
  const char *path = (const char *)dcb.sourcefiles[file];
  int step = !*command || *command == 's';
  for (unsigned j = 0; j < count; j++)
    if (targets[j] == current)
      step = 1;
  if (!step) {
    char key[2048];
    if (snprintf(key, sizeof key, "\t%u:%s\t", line, path) >= (int)sizeof key ||
        !strstr(command, key))
      return;
    puts("@dbg\tH");
  }
  char *edit = NULL;
  for (;;) {
    printf("@dbg\tB\t%s\t%u\n", path, line);
    for (INSTANCE *i = first_instance; i; i = i->next)
      printf("@dbg\tP\t%s\t%d\t%d\n", i->proc->name, LOCDWORD(i, PROCESS_ID),
             LOCDWORD(i, STATUS));
    INSTANCE *i = r;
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
    editor_snapshot(r, edit);
    puts("@dbg\tE");
    fflush(stdout);
#ifdef __EMSCRIPTEN__
    while (!editor_input(input, sizeof input))
      emscripten_sleep(20);
#else
    if (!fgets(input, sizeof input, stdin))
      exit(0);
#endif
    if (*input != 'e')
      break;
    edit = input + 2;
  }
  // A rejected conditional breakpoint must preserve the pending step.
  if (*input == 'r')
    return;
  strcpy(command, input);
  count = 0;
  if (*command == 'o' || *command == 'u') {
    INSTANCE *frame = *command == 'o' ? r : r->called_by;
    while (frame && count < 128 && instance_exists(frame)) {
      targets[count++] = LOCDWORD(frame, PROCESS_ID);
      frame = frame->called_by;
    }
  }
}
