// Data breakpoints are resolved from the runtime's typed snapshot, never
// from addresses supplied by the client. Global storage outlives instances.
typedef struct {
  unsigned owner, width;
  const char *scope;
  char name[512];
  const unsigned char *address;
  unsigned char previous[4];
  char *string;
} DataPoint;
static DataPoint points[32];
static unsigned point_count;
static unsigned locations[65536];

static void editor_remove_point(unsigned index) {
  free(points[index].string);
  points[index] = points[--point_count];
  points[point_count] = (DataPoint){0};
}

// Drop addresses before BennuGD releases instance storage or reuses a PID.
static void undo_clear(void);
static void trace_created(INSTANCE *);
static void trace_destroyed(INSTANCE *);
static void editor_destroy(INSTANCE *instance) {
  undo_clear();
  trace_destroyed(instance);
  unsigned id = LOCDWORD(instance, PROCESS_ID);
  locations[id & 65535] = 0;
  for (unsigned j = point_count; j > 0; --j)
    if (points[j - 1].owner == id)
      editor_remove_point(j - 1);
}

static void editor_register(void) {
  static int registered;
  if (registered)
    return;
  if (instance_destroy_hook_count >= instance_destroy_hook_allocated) {
    int capacity = instance_destroy_hook_count + 1;
    INSTANCE_HOOK *hooks =
        realloc(instance_destroy_hook_list, capacity * sizeof(*hooks));
    if (!hooks)
      exit(1);
    instance_destroy_hook_list = hooks;
    instance_destroy_hook_allocated = capacity;
  }
  instance_destroy_hook_list[instance_destroy_hook_count++] = editor_destroy;
  if (instance_create_hook_count >= instance_create_hook_allocated) {
    int capacity = instance_create_hook_count + 1;
    INSTANCE_HOOK *hooks =
        realloc(instance_create_hook_list, capacity * sizeof(*hooks));
    if (!hooks)
      exit(1);
    instance_create_hook_list = hooks;
    instance_create_hook_allocated = capacity;
  }
  instance_create_hook_list[instance_create_hook_count++] = trace_created;
  registered = 1;
}

static int editor_changes(void) {
  int changed = 0;
  for (unsigned j = 0; j < point_count;) {
    DataPoint *point = &points[j];
    int different = memcmp(point->previous, point->address, point->width) != 0;
    if (different) {
      memcpy(point->previous, point->address, point->width);
      if (point->string) {
        unsigned id;
        memcpy(&id, point->previous, 4);
        const char *s = (const char *)string_get(id);
        if (!s)
          s = "";
        different = strcmp(s, point->string) != 0;
        free(point->string);
        point->string = strdup(s);
      }
      if (different) {
        printf("@dbg\tD\t%u\t%s\t%s\n", point->owner, point->scope,
               point->name);
        changed = 1;
      }
    }
    ++j;
  }
  return changed;
}

static void editor_point(INSTANCE *instance, const char *scope,
                         const char *name, unsigned char *address,
                         unsigned width, unsigned kind, int toggle) {
  unsigned owner =
      !strcmp(scope, "global") ? 0 : LOCDWORD(instance, PROCESS_ID);
  unsigned j = 0;
  while (j < point_count &&
         (points[j].owner != owner || points[j].address != address))
    ++j;
  if (toggle && j < point_count) {
    editor_remove_point(j);
    return;
  }
  if (j == point_count) {
    if (!toggle)
      return;
    if (j == sizeof points / sizeof points[0]) {
      puts("@dbg\tY");
      return;
    }
    ++point_count;
  }
  DataPoint *point = &points[j];
  *point = (DataPoint){.owner = owner,
                       .scope = scope,
                       .width = width,
                       .address = address,
                       .string = point->string};
  strcpy(point->name, name);
  memcpy(point->previous, address, width);
  if (kind == TYPE_STRING) {
    unsigned id;
    memcpy(&id, address, 4);
    const char *s = (const char *)string_get(id);
    free(point->string);
    point->string = strdup(s ? s : "");
  }
  printf("@dbg\tW\t%s\t%s\n", scope, name);
}
