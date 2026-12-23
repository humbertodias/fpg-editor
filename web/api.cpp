#include "gzip.h"
#include "fpg.h"
#include <emscripten.h>
static Archive doc;
static Bytes buffer;
extern "C" {
EMSCRIPTEN_KEEPALIVE int bits() { return doc.bits(); }
EMSCRIPTEN_KEEPALIVE int fileSize() { return doc.data().size(); }
EMSCRIPTEN_KEEPALIVE size_t compressArchive() {
  buffer = Gzip::pack(doc.data());
  return buffer.size();
}
EMSCRIPTEN_KEEPALIVE const uint8_t *compressedData() { return buffer.data(); }
EMSCRIPTEN_KEEPALIVE int removeImage(size_t i) {
  return doc.remove(i) ? int(doc.sprites().size()) : -1;
}
EMSCRIPTEN_KEEPALIVE int addImage(const char *title, int w, int h, uint8_t *p) {
  if (w < 1 || h < 1 || w > 8192 || h > 8192 || w * h > 16777216)
    return -1;
  return doc.append(title, w, h, Bytes(p, p + w * h * 4))
             ? int(doc.sprites().size())
             : -1;
}
EMSCRIPTEN_KEEPALIVE int archiveOpen(uint8_t *p, size_t size) {
  return size <= Archive::maxBytes && doc.open(Bytes(p, p + size))
             ? int(doc.sprites().size())
             : -1;
}
EMSCRIPTEN_KEEPALIVE const uint8_t *archiveData() { return doc.data().data(); }
EMSCRIPTEN_KEEPALIVE int spriteInfo(size_t i, int field) {
  if (i >= doc.sprites().size())
    return -1;
  const auto &s = doc.sprites()[i];
  switch (field) {
  case 0:
    return s.code;
  case 1:
    return s.width;
  case 2:
    return s.height;
  default:
    return s.header + 8;
  }
}
EMSCRIPTEN_KEEPALIVE const uint8_t *render(int i) {
  if (i >= 0 && size_t(i) >= doc.sprites().size())
    return nullptr;
  buffer = i < 0 ? doc.palette() : doc.rgba(i);
  return buffer.empty() ? nullptr : buffer.data();
}
EMSCRIPTEN_KEEPALIVE bool setName(size_t i, const char *p) {
  return doc.rename(i, p);
}
}
