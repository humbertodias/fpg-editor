#include "vm.h"
// Live undo is private to this VM. Addresses are never serialized or accepted
// from the editor. Only journal writes to known, fixed-width numeric slots.
#define UNDO_DEPTH 64
#define UNDO_WRITES 32
#define UNDO_STACK 128
typedef struct {
  unsigned char *address;
  unsigned width;
  unsigned char bytes[4];
} UndoWrite;

typedef struct {
  VmCursor cursor;
  int *ip;
  int switchval, cased;
  intptr_t stack[UNDO_STACK];
  unsigned size, count;
  UndoWrite writes[UNDO_WRITES];
} UndoFrame;

static UndoFrame undo_frames[UNDO_DEPTH];
static unsigned undo_start, undo_size;
static int undo_pin = -1;
static INSTANCE *undo_owner;

static void undo_clear(void) {
  undo_start = undo_size = 0;
  undo_pin = -1;
  undo_owner = NULL;
}
static UndoFrame *undo_frame(unsigned index) {
  return &undo_frames[(undo_start + index) % UNDO_DEPTH];
}

static void undo_checkpoint(INSTANCE *r, int *ip) {
  if (undo_owner != r)
    undo_clear();
  size_t size = r->stack_ptr - r->stack;
  if (!size || size > UNDO_STACK) {
    undo_clear();
    return;
  }
  undo_owner = r;
  if (undo_size == UNDO_DEPTH) {
    undo_start = (undo_start + 1) % UNDO_DEPTH;
    --undo_size;
    if (undo_pin >= 0)
      --undo_pin;
  }
  UndoFrame *f = undo_frame(undo_size++);
  f->cursor = vm;
  f->ip = ip;
  f->switchval = r->switchval;
  f->cased = r->cased;
  f->size = size;
  f->count = 0;
  memcpy(f->stack, r->stack, size * sizeof(intptr_t));
}

static void undo_write(unsigned char *address, unsigned width) {
  if (!undo_size)
    return;
  UndoFrame *f = undo_frame(undo_size - 1);
  for (unsigned j = 0; j < f->count; j++)
    if (f->writes[j].address == address && f->writes[j].width == width)
      return;
  if (f->count < UNDO_WRITES) {
    for (unsigned j = 0; j < trace_count; j++) {
      TraceSlot *slot = &trace_slots[j];
      if (slot->address != address || slot->width != width ||
          slot->kind == TYPE_STRING)
        continue;
      UndoWrite *w = &f->writes[f->count++];
      w->address = address;
      w->width = width;
      memcpy(w->bytes, address, width);
      return;
    }
  }
  undo_clear();
}

static void undo_before(INSTANCE *r, int instruction) {
  unsigned op = instruction & MN_MASK;
  if (op == MN_SYSPROC || op == MN_SYSCALL || op == MN_FRAME)
    undo_clear();
  if (!undo_size)
    return;
  unsigned type = MN_TYPEOF(instruction) & ~MN_UNSIGNED;
  if (r != undo_owner || type == MN_STRING) {
    undo_clear();
    return;
  }
  unsigned base = op & 0x7f;
  if ((base >= (MN_POSTINC & 0x7f) && base <= (MN_VARROL & 0x7f)) ||
      op == MN_LETNP) {
    unsigned index = base <= (MN_DEC & 0x7f) && op != MN_LETNP ? 1 : 2;
    if (r->stack_ptr - r->stack <= index) {
      undo_clear();
      return;
    }
    undo_write((unsigned char *)r->stack_ptr[-(int)index], type == MN_BYTE ? 1
                                                           : type == MN_WORD
                                                               ? 2
                                                               : 4);
    return;
  }
  // Remaining allowed opcodes affect only operands, branches or numeric switch
  // state.
  if ((base >= 0x03 && base <= 0x08) || (base >= 0x10 && base <= 0x32) ||
      (base >= 0x48 && base <= 0x4b) || op == MN_SENTENCE || op == MN_TYPE ||
      op == MN_INT2FLOAT || op == MN_FLOAT2INT || op == MN_INT2WORD ||
      op == MN_INT2BYTE || op == MN_PUBLIC || op == MN_GET_PUBLIC ||
      op == MN_REMOTE_PUBLIC || op == MN_GET_REMOTE_PUBLIC)
    return;
  undo_clear();
}

static int *undo_restore(INSTANCE *r, int target) {
  if (undo_owner != r || target < 0 || (unsigned)target >= undo_size)
    return NULL;
  while (undo_size > (unsigned)target) {
    UndoFrame *frame = undo_frame(--undo_size);
    while (frame->count) {
      UndoWrite *w = &frame->writes[--frame->count];
      memcpy(w->address, w->bytes, w->width);
    }
  }
  UndoFrame *f = undo_frame(undo_size++);
  if (undo_pin > target)
    undo_pin = -1;
  r->switchval = f->switchval;
  r->cased = f->cased;
  memcpy(r->stack, f->stack, f->size * sizeof(intptr_t));
  r->stack_ptr = r->stack + f->size;
  for (unsigned i = 0; i < point_count; ++i)
    memcpy(points[i].previous, points[i].address, points[i].width);
  vm = f->cursor;
  return f->ip;
}
