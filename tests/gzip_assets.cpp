#include "bitmapfont.h"
#include "gzip.h"
#include "imagetransfer.h"
#include "paletteio.h"
#include <iostream>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " #x "\n";                            \
      return 1;                                                                \
    }                                                                          \
  } while (false)
static Bytes sample(QString name) {
  QFile file("samples/" + name);
  if (!file.open(QIODevice::ReadOnly))
    return {};
  auto data = file.readAll();
  return Bytes(data.begin(), data.end());
}
static QByteArray array(const Bytes &v) {
  return QByteArray(reinterpret_cast<const char *>(v.data()), v.size());
}
int main() {
  for (QString suffix : {"-f01", "8", "-f16", "-c16", "-f24", "32"}) {
    auto raw = sample("demo" + suffix + ".fpg"),
         map = sample("demo" + suffix + ".map");
    auto packed = Gzip::pack(raw), packedMap = Gzip::pack(map);
    CHECK(Gzip::detected(packed) && Gzip::unpack(packed) == raw);
    CHECK(Gzip::pack(raw) == packed);
    Archive doc;
    CHECK(doc.open(packed) && doc.data() == raw);
    CHECK(doc.rename(0, "edited"));
    Archive read;
    CHECK(read.open(Gzip::pack(doc.data())) && read.name(0) == "edited");
    CHECK(read.openMap(packedMap) && read.exportMap(0) == map);
    CHECK(Images::encode(read, 0, "map", true) == array(packedMap));
    CHECK(Images::encode(read, 0, "map") == array(map));
    CHECK(Images::append(doc, "tile.map.gz", array(packedMap)));
    CHECK(doc.fileName(doc.sprites().size() - 1) == "tile.map");
    if (suffix == "8") {
      CHECK(Pal::extract(array(packedMap)) == read.rgb6());
      CHECK(Pal::extract(array(packed)) == doc.rgb6());
    }
    auto before = doc.data();
    for (auto index : {size_t(2), packed.size() - 8, packed.size() - 1}) {
      auto bad = packed;
      bad[index] ^= 1;
      CHECK(!doc.open(bad) && doc.data() == before);
    }
    packed.pop_back();
    CHECK(!doc.open(packed) && doc.data() == before);
    packedMap.push_back(0);
    CHECK(!doc.openMap(packedMap) && doc.data() == before);
  }
  for (auto fmt : BitmapFont::formats) {
    auto data = sample(fmt ? QString("letters%1.fnx").arg(fmt) : "letters.fnt");
    BitmapFont font;
    CHECK(font.open(Gzip::pack(data)) && font.save(fmt) == data);
    font.glyphs[65].offsetY = 3;
    BitmapFont copy;
    auto edited = font.save(fmt);
    CHECK(copy.open(Gzip::pack(edited)) && copy.save(fmt) == edited);
  }
  // Force multiple output chunks, including incompressible input.
  Bytes noise(125000);
  uint32_t seed = 23;
  for (auto &byte : noise) {
    seed = 1664525 * seed + 1013904223;
    byte = seed >> 24;
  }
  auto encoded = Gzip::pack(noise);
  CHECK(encoded.size() > noise.size() && Gzip::unpack(encoded) == noise);
  CHECK(Gzip::unpack(Gzip::pack(encoded)).empty());
  CHECK(Gzip::unpack({31, 139}).empty());
  CHECK(Gzip::pack({}).empty());
}
