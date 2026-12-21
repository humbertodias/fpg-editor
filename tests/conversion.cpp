#include "fpg.h"
#include "history.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " #x "\n";                            \
      return 1;                                                                \
    }                                                                          \
  } while (false)

int main(int argc, char **argv) {
  const std::string formats[] = {"f01", "fpg", "f16", "c16", "f24", "f32"};
  Archive base;
  CHECK(!base.convert("f32"));
  CHECK(base.create("f32"));
  Bytes pixels(9 * 2 * 4);
  const Bytes row{255, 0, 0,   255, 0,  255, 0,  255, 0,   0,   255, 255,
                  128, 0, 200, 0,   0,  0,   0,  255, 255, 0,   255, 255,
                  0,   0, 0,   127, 25, 52,  80, 128, 255, 255, 255, 255};
  std::copy(row.begin(), row.end(), pixels.begin());
  pixels[4 * 10 + 3] = 255;
  CHECK(base.append("Hero", 9, 2, pixels, "hero.map"));
  CHECK(base.setCode(0, 731) && base.setPoints(0, {{4, 1}, {65535, 65535}}));
  CHECK(base.append("Version", 1, 1, {0, 0, 0, 0}, "Editor"));
  CHECK(base.append("Other", 1, 1, {255, 255, 255, 255}, "other.map"));
  auto raw = base.data();
  auto meta = base.sprites()[1].header;
  raw[meta] = 233;
  raw[meta + 1] = 3;
  raw[7] = 7;
  raw[base.sprites()[0].header + 39] = 0xe9; // padding after the name
  CHECK(base.open(raw) && base.sprites().size() == 2);
  CHECK(!base.convert("bad") && base.data() == raw);
  int count = 0;
  for (auto from : formats) {
    auto source = base;
    CHECK(source.convert(from));
    for (auto to : formats) {
      auto doc = source;
      History history;
      CHECK(doc.convert(to));
      const auto result = doc.data();
      history.record(source.data(), 1, doc);
      CHECK(doc.open(result) && doc.magic() == to && result[7] == 7);
      CHECK(doc.sprites().size() == 2 && doc.sprites()[0].code == 731 &&
            doc.sprites()[1].code == 2);
      CHECK(doc.name(0) == "Hero" && doc.fileName(0) == "hero.map");
      const auto s = doc.sprites()[0];
      CHECK(s.width == 9 && s.height == 2 &&
            s.header == (to == "fpg" ? 1352 : 8));
      CHECK(std::equal(raw.begin() + 16, raw.begin() + 80,
                       result.begin() + s.header + 8));
      const size_t stride = (9 * doc.bits() + 7) / 8;
      const auto comment = s.pixels + stride * 2;
      CHECK(result[s.header + 4] == 72 + stride * 2);
      CHECK(std::equal(raw.begin() + meta + 8, raw.begin() + meta + 64,
                       result.begin() + comment + 8));
      CHECK(result[comment] == 233 && result[comment + 1] == 3);
      CHECK(doc.sprites()[1].header == comment + 64 + (doc.bits() + 7) / 8);
      const auto rgba = doc.rgba(0);
      for (size_t n = 3; n < pixels.size(); n += 4)
        CHECK(rgba[n] == (from == "f32" && to == "f32" ? pixels[n]
                          : pixels[n] >= 128           ? 255
                                                       : 0));
      if (to == "f01") {
        CHECK(result[s.pixels] == 0xed && result[s.pixels + 1] == 128 &&
              result[s.pixels + 2] == 64 && result[s.pixels + 3] == 0);
      } else if (from != "f01") {
        CHECK(rgba[0] >= 248 && rgba[1] == 0 && rgba[2] == 0 &&
              rgba[5] >= 248 && rgba[10] >= 248);
      }
      if (argc == 3 && std::string(argv[2]) == "--verify-lazarus") {
        std::ifstream file(std::string(argv[1]) + "/" + from + "-" + to +
                               ".fpg.pascal",
                           std::ios::binary);
        Bytes echoed(std::istreambuf_iterator<char>(file), {});
        Archive reopened;
        CHECK(reopened.open(echoed) && reopened.sprites().size() == 1);
        CHECK(echoed.size() == comment &&
              std::equal(echoed.begin(), echoed.end(), result.begin()));
        CHECK(reopened.rgba(0) == rgba);
      } else if (argc == 2) {
        std::ofstream f(std::string(argv[1]) + "/" + from + "-" + to + ".fpg",
                        std::ios::binary);
        CHECK(f.write(reinterpret_cast<const char *>(result.data()),
                      result.size()));
      }
      if (from == to) {
        CHECK(!history.canUndo() && source.data() == result);
      } else {
        CHECK(history.restore(doc, 0, false) == 1 &&
              doc.data() == source.data());
        CHECK(history.restore(doc, 1, true) == 0 && doc.data() == result);
      }
      ++count;
    }
  }
  Archive large;
  CHECK(large.create("f01"));
  auto packed = large.data();
  packed.resize(8 + 64 + 4096 * 512);
  packed[8] = 1;
  packed[8 + 53] = packed[8 + 57] = 16;
  CHECK(large.open(packed) && !large.convert("f32") && large.data() == packed);
  Archive many;
  Bytes gradient;
  for (int i = 0; i < 512; ++i)
    gradient.insert(gradient.end(),
                    {uint8_t(i * 4), uint8_t(i / 64 * 4), 0, 255});
  CHECK(many.create("f32") && many.append("Many", 512, 1, gradient) &&
        many.convert("fpg"));
  CHECK(std::find(many.data().begin() + many.sprites()[0].pixels,
                  many.data().end(), 0) == many.data().end());
  std::cout << count << " FPG conversion pairs passed\n";
}
