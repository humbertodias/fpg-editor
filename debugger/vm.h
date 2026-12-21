// Recreate the native call chain by running the same bytecode in a second
// interpreter. No address or instruction from a recording is ever loaded.
typedef struct {
  unsigned step, inputs;
  uint64_t path, previous;
} VmCursor;
static VmCursor vm = {.path = 1469598103934665603ULL};
static unsigned vm_target;
static int vm_blocked;

static void vm_barrier(void) {
  vm_blocked = 1;
  if (vm_target) {
    puts("@dbg\tZ\tblocked");
    fflush(stdout);
    exit(1);
  }
}

// Only scalar observations with known signatures can be replayed. Never
// substitute a recorded handle, string identifier, pointer or general call.
#define VM_READINGS 256
static struct {
  unsigned key, value;
} readings[VM_READINGS];
static unsigned supplied;
extern char *sysproc_name(int code);
static int vm_syscall(INSTANCE *r, SYSPROC *p, int code) {
  intptr_t *args = r->stack_ptr;
  const char *name = sysproc_name(code);
  int random = name && !strcmp(name, "RAND") && p->params == 2;
  int key = name && !strcmp(name, "KEY") && p->params == 1;
  int timer = name && !strcmp(name, "GET_TIMER") && !p->params;
  if (vm_blocked || (!random && !key && !timer) || p->type != TYPE_INT ||
      vm.inputs >= VM_READINGS || !vm.step) {
    vm_barrier();
    return (*p->func)(r, args);
  }
  unsigned signature = (unsigned)code ^ vm.step;
  for (int i = 0; i < p->params; i++)
    signature = signature * 16777619u ^ (unsigned)args[i];
  unsigned index = vm.inputs++;
  if (vm_target) {
    if (index >= supplied || readings[index].key != signature)
      vm_barrier();
    int val = (int)readings[index].value;
    if (random &&
        ((val < args[0] && val < args[1]) || (val > args[0] && val > args[1])))
      vm_barrier();
    if (key && val != 0 && val != 1)
      vm_barrier();
    return val;
  }
  readings[index].key = signature;
  int val = (*p->func)(r, args);
  readings[index].value = (unsigned)val;
  return val;
}

static int vm_inputs(char *text) {
  supplied = 0;
  while (*text && *text != '\n' && *text != '\r') {
    if (supplied >= VM_READINGS || strspn(text, "0123456789abcdef") < 16)
      return 0;
    if (sscanf(text, "%8x%8x", &readings[supplied].key,
               &readings[supplied].value) != 2)
      return 0;
    supplied++;
    text += 16;
  }
  return 1;
}

static void vm_enter(INSTANCE *r, int *ip) {
  if (vm_blocked)
    return;
  if (vm.step >= 1000000) {
    vm_barrier();
    return;
  }
  vm.step++;
  vm.previous = vm.path;
  vm.path = (vm.path ^ LOCDWORD(r, PROCESS_ID)) * 1099511628211ULL;
  vm.path = (vm.path ^ (unsigned)r->proc->type) * 1099511628211ULL;
  vm.path = (vm.path ^ (unsigned)(ip - r->code)) * 1099511628211ULL;
}

// Length-prefixed logical VM image. Chunk the wire representation so that
// neither the console nor the browser needs a single giant line.
static char vm_hex[4097];
static unsigned vm_used, vm_total, vm_limit;
static void vm_flush(void) {
  if (!vm_used)
    return;
  vm_hex[vm_used] = 0;
  printf("@dbg\tMVM\t%s\n", vm_hex);
  vm_used = 0;
}
static void vm_bytes(const void *data, unsigned size) {
  static const char digits[] = "0123456789abcdef";
  const unsigned char *p = data;
  if (size > vm_limit - vm_total) {
    vm_total = vm_limit;
    return;
  }
  vm_total += size;
  while (size--) {
    vm_hex[vm_used++] = digits[*p >> 4];
    vm_hex[vm_used++] = digits[*p++ & 15];
    if (vm_used == 4096)
      vm_flush();
  }
}
static void vm_word(unsigned value) { vm_bytes(&value, sizeof value); }
static void vm_block(const void *data, unsigned size) {
  vm_word(size);
  vm_bytes(data, size);
}
extern void editor_strings(void (*word)(unsigned),
                           void (*block)(const void *, unsigned));
static unsigned vm_id(INSTANCE *i) { return i ? LOCDWORD(i, PROCESS_ID) : 0; }

static void vm_capture(INSTANCE *active, int *ip, unsigned limit) {
  vm_limit = limit;
  vm_total = vm_used = 0;
  vm_bytes("BVM1", 4);
  vm_word(sizeof(intptr_t));
  vm_word(vm_id(active));
  vm_word(vm.inputs);
  for (unsigned j = 0; j < vm.inputs; j++) {
    vm_word(readings[j].key);
    vm_word(readings[j].value);
  }
  vm_block(globaldata, dcb.data.SGlobal);
  for (INSTANCE *i = first_instance; i; i = i->next) {
    vm_word(vm_id(i));
    vm_word(i->proc->type);
    vm_word(vm_id(i->called_by));
    vm_word(vm_id(i->next_by_priority));
    vm_word(vm_id(i->next_by_type));
    vm_word(i->last_priority);
    vm_word(locations[vm_id(i) & 65535]);
    vm_word((i == active ? ip : i->codeptr) - i->code);
    vm_word(i->exitcode);
    vm_word(i->errorcode);
    vm_word(i->call_level);
    vm_word(i->first_run);
    vm_word(i->switchval);
    vm_word(i->switchval_string);
    vm_word(i->cased);
    vm_word(i->breakpoint);
    vm_block(i->locdata, dcb.data.SLocal);
    vm_block(i->pridata, i->private_size);
    vm_block(i->pubdata, i->public_size);
    unsigned n = i->stack_ptr - i->stack;
    // A waiting caller reserves an uninitialized slot for the return value.
    if (n > 1 && (LOCDWORD(i, STATUS) & STATUS_WAITING_MASK) &&
        (i->stack[0] & STACK_RETURN_VALUE))
      --n;
    vm_word(n);
    for (unsigned j = 0; j < n; j++) {
      uintptr_t value = i->stack[j];
      // Normalize operand addresses into block/owner/offset triples.
      unsigned owner = 0, kind = 0;
      for (INSTANCE *s = first_instance; s && !kind; s = s->next) {
        uintptr_t base[] = {(uintptr_t)globaldata, (uintptr_t)s->locdata,
                            (uintptr_t)s->pridata, (uintptr_t)s->pubdata};
        unsigned len[] = {dcb.data.SGlobal, dcb.data.SLocal, s->private_size,
                          s->public_size};
        for (unsigned k = 0; k < 4; k++)
          if (j && value - base[k] < len[k]) {
            value -= base[k];
            kind = k + 1;
            owner = k ? vm_id(s) : 0;
            break;
          }
      }
      vm_word(kind);
      vm_word(owner);
      vm_bytes(&value, sizeof value);
    }
  }
  vm_word(0);
  editor_strings(vm_word, vm_block);
  vm_flush();
  printf("@dbg\tMEND\t%u\n", vm_total < vm_limit ? vm_total : 0);
}
