#include "history.h"
#include <fstream>
#include <iostream>
#include <iterator>
#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::cerr << __LINE__ << " failed: " << #expr << "\n";                   \
      return 1;                                                                \
    }                                                                          \
  } while (false)
static Archive read(const std::string &suffix) {
  std::ifstream input("samples/demo" + suffix + ".fpg", std::ios::binary);
  Archive doc;
  doc.open(Bytes(std::istreambuf_iterator<char>(input), {}));
  return doc;
}
int main() {
  for (auto suffix : {"-f01", "8", "-f16", "-c16", "-f24", "32"}) {
    auto doc = read(suffix);
    CHECK(!doc.sprites().empty());
    CHECK(doc.setPoints(0, {{4, 3}, {32767, 32767}}));
    auto before = doc.data();
    for (auto target : {"f01", "fpg", "f16", "c16", "f24", "f32"}) {
      Archive dest;
      CHECK(dest.create(target));
      if (target == doc.magic() && doc.bits() == 8)
        CHECK(dest.setPalette(doc.rgb6()));
      CHECK(doc.transferTo(dest, {0}, false));
      CHECK(doc.data() == before && dest.sprites().size() == 1);
      CHECK(dest.name(0) == doc.name(0) && dest.fileName(0) == doc.fileName(0));
      CHECK(dest.sprites()[0].code == doc.sprites()[0].code &&
            dest.points(0).size() == 2);
      CHECK(dest.points(0)[1].x == 32767 && dest.points(0)[0].y == 3);
      if (doc.magic() == target)
        CHECK(doc.exportMap(0) == dest.exportMap(0));
      auto source = doc.rgba(0), converted = dest.rgba(0);
      CHECK(source.size() == converted.size());
      for (size_t i = 3; i < source.size(); i += 4)
        CHECK((source[i] >= 128) == (converted[i] >= 128));
    }
  }
  auto src = read("32");
  Archive dest;
  CHECK(dest.create("f32") && dest.append("taken", 1, 1, {1, 2, 3, 255}));
  // Preserve application metadata after the last sprite.
  auto original = src.data(), other = dest.data();
  other.resize(other.size() + 64);
  other[other.size() - 64] = 0xe9;
  other[other.size() - 63] = 3;
  CHECK(dest.open(other));
  CHECK(!src.transferTo(src, {0}, true));
  CHECK(!src.transferTo(dest, {0, 999}, true) && src.data() == original &&
        dest.data() == other);
  CHECK(src.transferTo(dest, {1, 0, 0}, true));
  CHECK(src.sprites().size() == 1 && src.sprites()[0].code == 3);
  CHECK(dest.sprites().size() == 3 && dest.sprites()[1].code == 3 &&
        dest.sprites()[2].code == 2);
  CHECK(dest.name(1) == "Ruby" && dest.name(2) == "Ocean");
  CHECK(std::equal(other.end() - 64, other.end(), dest.data().end() - 64));
  History a, b;
  auto link = std::make_shared<History::Move>();
  a.record(original, 0, src, link);
  b.record(other, 0, dest, link);
  CHECK(a.link(false) == b.link(false));
  auto moved = dest.data();
  CHECK(dest.rename(1, "renamed"));
  b.record(moved, 1, dest);
  CHECK(b.contains(a.link(false), false) && b.link(false) != a.link(false));
  b.restore(dest, 1, false);
  b.restore(dest, 1, false);
  a.restore(src, 0, false);
  CHECK(src.data() == original && dest.data() == other &&
        a.link(true) == b.link(true));
  CHECK(src.rename(1, "edited"));
  a.record(original, 1, src);
  CHECK(!a.canRedo() && !b.canRedo());
  Archive full;
  CHECK(full.create("f01"));
  for (int i = 0; i < 999; ++i)
    CHECK(full.append("tile", 1, 1, {255, 255, 255, 255}));
  auto snapshot = full.data(), source = src.data();
  CHECK(!src.transferTo(full, {0}, true) && full.data() == snapshot &&
        src.data() == source);
  // A 4096 x 4096 monochrome frame fits its source but exceeds the
  // destination limit once expanded to 32 bits plus the record header.
  Archive large;
  CHECK(large.create("f01"));
  auto packed = large.data();
  packed.resize(8 + 64 + 4096 * 512);
  packed[8] = 1;
  packed[8 + 53] = packed[8 + 57] = 16;
  CHECK(large.open(packed));
  CHECK(!large.transferTo(dest, {0}, true));
  CHECK(large.data() == packed && dest.data() == other);
  auto eight = read("8");
  Archive indexed;
  CHECK(indexed.create("fpg"));
  auto pal = eight.rgb6();
  std::swap_ranges(pal.begin() + 3, pal.begin() + 6, pal.begin() + 6);
  CHECK(indexed.setPalette(pal));
  auto pixels = eight.rgba(0);
  CHECK(eight.transferTo(indexed, {0}, false) && indexed.rgba(0) == pixels);
  CHECK(indexed.rgb6() == pal);
}
