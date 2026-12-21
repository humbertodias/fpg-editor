// The log contains observations and consistency checks, never native handles
// to import. Recreate objects using the local program's own arguments.
#include "bundle.h"
#include "files.h"
#define VM_READINGS 32768
static struct {
  unsigned key, value;
} readings[VM_READINGS];
static unsigned supplied;

static unsigned vm_record(unsigned key, unsigned value, int substitute) {
  if (vm_blocked || vm.inputs == VM_READINGS) {
    vm_barrier();
    return value;
  }
  unsigned i = vm.inputs++;
  if (vm_target) {
    if (i >= supplied || readings[i].key != key ||
        (!substitute && readings[i].value != value))
      vm_barrier();
    return readings[i].value;
  }
  readings[i].key = key;
  readings[i].value = value;
  return value;
}

// The first redraw populates renderer-owned instance locals. A debugger
// pause changes wall time, so replay the skip counter before drawing.
int editor_frame_skip(int jump) {
  if (!vm.step || vm_blocked)
    return jump;
  unsigned key = vm.step ^ 0xd12a0000u;
  // Earlier recordings have no renderer entry.
  if (vm_target && (vm.inputs >= supplied || readings[vm.inputs].key != key))
    return jump;
  unsigned saved = vm_record(key, jump, 1);
  if (saved > 0x7fffffffu)
    vm_barrier();
  return (int)saved;
}

static unsigned vm_hash(unsigned h, const void *data, unsigned count) {
  const unsigned char *s = data;
  while (count--)
    h = (h ^ *s++) * 16777619u;
  return h;
}

// Use the engine's search paths, including the browser's virtual filesystem.
// Bound the extra work per asset. Never cache a path across two opens.
static void vm_asset(unsigned key, const char *path) {
  if (!path) {
    vm_barrier();
    return;
  }
  key = vm_hash(key, path, strlen(path));
  if (incoming)
    bundle_file(path);
  file *fp = file_open(path, "rb0");
  if (!fp) {
    vm_barrier();
    return;
  }
  unsigned char buf[8192];
  unsigned total = 0, hash = 2166136261u;
  int n;
  while ((n = file_read(fp, buf, sizeof buf)) > 0) {
    total += n;
    if (total > 64u * 1024 * 1024)
      break;
    if (!incoming) {
      if (assets + total + 4 > ASSET_MAX || !reserve_raw(assets + total + 12))
        break;
      memcpy(raw + 12 + assets + total - n, buf, n);
    }
    hash = vm_hash(hash, buf, n);
  }
  file_close(fp);
  if (!incoming && !n) {
    if (assets + total + 4 > ASSET_MAX || !reserve_raw(assets + total + 12))
      vm_barrier();
    else {
      memcpy(raw + 8 + assets, &total, 4);
      assets += total + 4;
    }
  }
  if (n != 0)
    vm_barrier();
  else
    vm_record(key ^ total, hash, 0);
}

static int vm_named(const char *list, const char *name) {
  size_t len = strlen(name);
  for (const char *p = list; *p;) {
    size_t n = strcspn(p, " ");
    if (n == len && !memcmp(p, name, n))
      return 1;
    p += n;
    if (*p)
      ++p;
  }
  return 0;
}

extern char *sysproc_name(int code);
static int visual_native(INSTANCE *, SYSPROC *, int, const char *, intptr_t *);
static int vm_syscall(INSTANCE *r, SYSPROC *p, int code) {
  intptr_t *args = r->stack_ptr;
  const char *name = sysproc_name(code);
  const char *types = p->paramtypes;
  if (vm_blocked)
    return visual_native(r, p, code, name, args);
  if (!name || !types || !vm.step)
    goto unsupported;
  int random = !strcmp(name, "RAND") && !strcmp(types, "II");
  int key = !strcmp(name, "KEY") && !strcmp(types, "I");
  int scalar = strspn(types, "IB") == strlen(types);
  int observe =
      scalar && p->type == TYPE_INT &&
      (random || key ||
       vm_named(
           "GET_TIMER JOY_GETBUTTON JOY_GETAXIS JOY_GETPOSITION JOY_GETHAT "
           "JOY_NUMBER JOY_NUMJOYSTICKS IS_PLAYING_WAV IS_PLAYING_SONG",
           name));
  int asset =
      (!strcmp(types, "S") &&
       vm_named(
           "LOAD_MAP MAP_LOAD LOAD_FPG FPG_LOAD LOAD_PNG PNG_LOAD LOAD_PCX "
           "PCX_LOAD LOAD_PAL PAL_LOAD LOAD_FNT FNT_LOAD LOAD_WAV LOAD_SONG",
           name)) ||
      (!strcmp(name, "FOPEN") && !strcmp(types, "SI") &&
       (args[1] == 0 || args[1] == 3));
  int rebuild =
      scalar &&
      vm_named("ADVANCE XADVANCE GET_ANGLE GET_DIST MAP_INFO MAP_CLONE "
               "SET_POINT POINT_SET MAP_SET_CENTER SET_CENTER "
               "SET_MODE SET_FPS MAP_NEW MAP_CLEAR MAP_PUT MAP_XPUT MAP_UNLOAD "
               "UNLOAD_MAP UNLOAD_FPG FPG_UNLOAD UNLOAD_FNT FNT_UNLOAD PUT "
               "XPUT PUT_SCREEN CLEAR_SCREEN PUT_PIXEL GET_PIXEL MAP_GET_PIXEL "
               "MAP_PUT_PIXEL RGB RGBA NEW_MAP SET_TEXT_COLOR DELETE_TEXT "
               "DRAWING_MAP DRAWING_COLOR DRAW_BOX DRAW_RECT DRAW_LINE "
               "DRAW_CIRCLE DRAW_FCIRCLE DELETE_DRAW "
               "SOUND_INIT SOUND_CLOSE PLAY_SONG STOP_SONG PAUSE_SONG "
               "RESUME_SONG SET_SONG_VOLUME PLAY_WAV STOP_WAV PAUSE_WAV "
               "RESUME_WAV SET_WAV_VOLUME UNLOAD_SONG UNLOAD_WAV "
               "FCLOSE FSEEK FREWIND FTELL FLENGTH FGETS FEOF",
               name);
  // FREAD receives pointers belonging to this VM. Compare only scalar
  // arguments. The destination is checked in the reconstructed image.
  int binary = !strcmp(name, "FREAD") &&
               (!strcmp(types, "IV++") || !strcmp(types, "PII"));
  // Output addresses belong to the new process. Only allow known
  // synchronous getters that write through the program's own pointers.
  int output =
      (vm_named("GET_POINT POINT_GET", name) && !strcmp(types, "IIIPP")) ||
      (!strcmp(name, "GET_REAL_POINT") && !strcmp(types, "IPP")) ||
      (vm_named("GET_RGB RGB_GET", name) &&
       vm_named("IPPP IPPPI IIIPPP", types)) ||
      (vm_named("GET_RGBA RGBA_GET", name) &&
       vm_named("IPPPP IPPPPI IIIPPPP", types));
  int label = !strcmp(name, "WRITE") &&
              (!strcmp(types, "IIIIS") || !strcmp(types, "IIIIIS"));
  if (!observe && !asset && !rebuild && !binary && !output && !label)
    goto unsupported;
  unsigned signature = (unsigned)code ^ vm.step;
  for (int i = 0; i < p->params; i++)
    if ((!binary && !output) || types[i] == 'I')
      signature = signature * 16777619u ^ (unsigned)args[i];
  if (asset)
    vm_asset(signature, string_get(args[0]));
  if (observe && vm_target) {
    int val = (int)vm_record(signature, 0, 1);
    if (random &&
        ((val < args[0] && val < args[1]) || (val > args[0] && val > args[1])))
      vm_barrier();
    if (key && val != 0 && val != 1)
      vm_barrier();
    return val;
  }
  int result = visual_native(r, p, code, name, args);
  vm_record(signature, result, 0);
  return result;
unsupported:
  printf("@dbg\tBARRIER\t%u\t%.96s\t%.32s\n", vm.step,
         name ? name : "?", types ? types : "?");
  fflush(stdout);
  vm_barrier();
  return visual_native(r, p, code, name, args);
}

// Resolve only numeric engine globals. Never use offsets from a recording.
static const char *vm_name(DCB_VAR v) {
  for (unsigned k = 0; k < dcb.data.NID; k++)
    if (dcb.id[k].Code == v.ID)
      return (const char *)dcb.id[k].Name;
  return "";
}
static unsigned frame_offsets[32], frame_count, frame_last[32];
static void vm_field(unsigned offset) {
  if (offset <= dcb.data.SGlobal && dcb.data.SGlobal - offset >= 4 &&
      frame_count < 32)
    frame_offsets[frame_count++] = offset;
}
static void vm_fields(void) {
  for (unsigned j = 0; j < dcb.data.NGloVars; j++) {
    DCB_VAR v = dcb.glovar[j];
    const char *name = vm_name(v);
    if (v.Type.BaseType[0] == TYPE_INT &&
        vm_named("ASCII SCAN_CODE SHIFT_STATUS EXIT_STATUS WINDOW_STATUS "
                 "FOCUS_STATUS FPS SPEED_GAUGE",
                 name))
      vm_field(v.Offset);
    if (v.Type.BaseType[0] == TYPE_FLOAT && !strcmp(name, "FRAME_TIME"))
      vm_field(v.Offset);
    if (!strcmp(name, "TIMER") && v.Type.BaseType[0] == TYPE_ARRAY &&
        v.Type.BaseType[1] == TYPE_INT && v.Type.Count[0] == 10)
      for (unsigned k = 0; k < 10; k++)
        vm_field(v.Offset + 4 * k);
    if (!strcmp(name, "MOUSE") && v.Type.BaseType[0] == TYPE_STRUCT &&
        v.Type.Members < dcb.data.NVarSpaces) {
      unsigned id = v.Type.Members;
      for (unsigned k = 0; k < dcb.varspace[id].NVars; k++) {
        DCB_VAR m = dcb.varspace_vars[id][k];
        if (m.Type.BaseType[0] == TYPE_INT &&
            vm_named("X Y LEFT MIDDLE RIGHT WHEELUP WHEELDOWN", vm_name(m)))
          vm_field(v.Offset + m.Offset);
      }
    }
  }
}

static void vm_frame(void) {
  static int initialized;
  if (!vm.step || vm_blocked)
    return;
  if (!initialized) {
    vm_fields();
    initialized = 1;
  }
  if (!frame_count)
    return;
  unsigned mask = 0, current[32];
  for (unsigned i = 0; i < frame_count; i++) {
    memcpy(&current[i], (unsigned char *)globaldata + frame_offsets[i], 4);
    if (current[i] != frame_last[i])
      mask |= 1u << i;
  }
  unsigned key = vm.step ^ 0xf35a0000u;
  mask = vm_record(key, mask, 1);
  if (frame_count < 32 && (mask >> frame_count))
    vm_barrier();
  for (unsigned i = 0; i < frame_count; i++) {
    if (mask & (1u << i))
      frame_last[i] = vm_record(key ^ (frame_offsets[i] + 1), current[i], 1);
    if (vm_target)
      memcpy((unsigned char *)globaldata + frame_offsets[i], &frame_last[i], 4);
  }
}
