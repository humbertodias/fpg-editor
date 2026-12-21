// The byte stream is consumed only by the candidate. It contains no host
// filenames. All device layouts must match the locally rebuilt objects.
#include <zlib.h>
#define PACK_MAX (12u * 1024 * 1024)
#define RAW_MAX (96u * 1024 * 1024)
#define ASSET_MAX (64u * 1024 * 1024)
static unsigned char *raw, *packed;
static unsigned capacity, cursor, end, assets, incoming, next_asset;
static int restoring;
extern int editor_surfaces(void), editor_audio(int), editor_events(int);
extern void editor_freeze(int);
// Map only paths actually requested by local bytecode. After the target,
// reopening a captured resource uses its most recent embedded version.
typedef struct ArchivedFile {
  struct ArchivedFile *previous;
  char *name, *backing;
} ArchivedFile;
static ArchivedFile *archive_files;
const char *editor_resource(const char *name) {
  for (ArchivedFile *f = archive_files; f; f = f->previous)
    if (!strcmp(name, f->name))
      return f->backing;
  return NULL;
}

static int reserve_raw(unsigned n) {
  if (n > RAW_MAX)
    return 0;
  if (n <= capacity)
    return 1;
  unsigned size = n > RAW_MAX / 2 ? RAW_MAX : n * 2 + 4096;
  if (size > RAW_MAX)
    size = RAW_MAX;
  void *p = realloc(raw, size);
  if (!p)
    return 0;
  raw = p;
  capacity = size;
  return 1;
}
int editor_transfer(void *p, size_t n) {
  if (cursor > end || n > end - cursor)
    return 0;
  if (restoring)
    memcpy(p, raw + cursor, n);
  else {
    if (!reserve_raw(cursor + n))
      return 0;
    memcpy(raw + cursor, p, n);
  }
  cursor += n;
  return 1;
}
int editor_match(uint32_t value) {
  uint32_t actual = value;
  return editor_transfer(&actual, 4) && actual == value;
}
static int devices(int read) {
  restoring = read;
  cursor = 8 + assets;
  return editor_match(0x31564544) && editor_audio(read) && editor_surfaces() &&
         editor_events(read);
}

// Most pauses contain only a few KiB. Grow the output buffer on demand
// instead of reserving 12 MiB per player, including the trial player.
static unsigned packed_capacity;
static int reserve_packed(unsigned needed) {
  if (needed > PACK_MAX)
    return 0;
  if (needed <= packed_capacity)
    return 1;
  unsigned size = packed_capacity ? packed_capacity : 4096;
  while (size < needed)
    size = size > PACK_MAX / 2 ? PACK_MAX : size * 2;
  void *p = realloc(packed, size);
  if (!p)
    return 0;
  packed = p;
  packed_capacity = size;
  return 1;
}

static void bundle_capture(void) {
  end = RAW_MAX;
  if (!devices(0))
    goto reject;
  memcpy(raw, "BRS1", 4);
  memcpy(raw + 4, &assets, 4);
  uLongf size = compressBound(cursor);
  if (size > PACK_MAX)
    size = PACK_MAX;
  if (!reserve_packed(size) || compress2(packed, &size, raw, cursor, 1) != Z_OK)
    goto reject;
  printf("@dbg\tBUNDLE\t%u\t%lu\n", cursor, (unsigned long)size);
  static const char hex[] = "0123456789abcdef";
  for (unsigned pos = 0; pos < size;) {
    char buf[4097];
    unsigned n = 0;
    while (pos < size && n < 4096) {
      unsigned b = packed[pos++];
      buf[n++] = hex[b >> 4];
      buf[n++] = hex[b & 15];
    }
    buf[n] = 0;
    printf("@dbg\tPART\t%s\n", buf);
  }
  return;
reject:
  puts("@dbg\tBUNDLE\t0\t0");
}

static void bundle_fail(void) {
  puts("@dbg\tZ\tbundle");
  fflush(stdout);
  exit(1);
}
static void bundle_part(const char *s) {
  size_t len = strcspn(s, "\r\n");
  if (!len || len % 2 || len / 2 > PACK_MAX - incoming ||
      strspn(s, "0123456789abcdef") != len ||
      !reserve_packed(incoming + len / 2))
    bundle_fail();
  for (size_t i = 0; i < len; i += 2) {
    unsigned a = s[i], b = s[i + 1];
    packed[incoming++] = ((a >= 'a' ? a - 'a' + 10 : a - '0') << 4) |
                         (b >= 'a' ? b - 'a' + 10 : b - '0');
  }
}
static void bundle_open(void) {
  if (!incoming)
    return;
  z_stream z = {0};
  z.next_in = packed;
  z.avail_in = incoming;
  if (inflateInit(&z) != Z_OK)
    bundle_fail();
  int rc;
  do {
    if (z.total_out == RAW_MAX || !reserve_raw(z.total_out + 1))
      bundle_fail();
    z.next_out = raw + z.total_out;
    z.avail_out = capacity - z.total_out;
    rc = inflate(&z, Z_NO_FLUSH);
  } while (rc == Z_OK);
  end = z.total_out;
  int ok = rc == Z_STREAM_END && !z.avail_in;
  inflateEnd(&z);
  if (!ok || end < 12 || memcmp(raw, "BRS1", 4))
    bundle_fail();
  memcpy(&assets, raw + 4, 4);
  if (assets > ASSET_MAX || assets > end - 8)
    bundle_fail();
}
static void bundle_restore(void) {
  if (!incoming)
    return;
  if (next_asset != assets || !devices(1) || cursor != end)
    bundle_fail();
  incoming = 0;
}

// Only a private directory allocated by the editor can receive extracted
// bytes. Each stream gets a separate backing file for lazy reads and seeking.
static void bundle_file(const char *name) {
  static char path[__MAX_PATH];
#ifdef __EMSCRIPTEN__
  const char *root = "/tmp";
#else
  const char *root = getenv("FPG_REPLAY_DIR");
#endif
  if (!root || !*root || assets - next_asset < 4)
    bundle_fail();
  unsigned n;
  memcpy(&n, raw + 8 + next_asset, 4);
  if (n > assets - next_asset - 4)
    bundle_fail();
  int len = snprintf(path, sizeof path, "%s/asset-%u", root, next_asset);
  if (len < 0 || len >= (int)sizeof path)
    bundle_fail();
  FILE *fp = fopen(path, "wb");
  if (!fp || fwrite(raw + 12 + next_asset, 1, n, fp) != n || fclose(fp))
    bundle_fail();
  next_asset += 4 + n;
  ArchivedFile *entry = malloc(sizeof *entry);
  if (!entry || !(entry->name = strdup(name)) ||
      !(entry->backing = strdup(path)))
    bundle_fail();
  for (char *p = entry->name; *p; p++)
    if (*p == 92)
      *p = '/';
  entry->previous = archive_files;
  archive_files = entry;
}
