#include "fpg.h"
#include "history.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#define CHECK(x)                                                               \
  if (!(x)) {                                                                  \
    std::cerr << #x << " failed\n";                                            \
    return 1;                                                                  \
  }
int main() {
  for (bool indexed : {true, false}) {
    std::ifstream file(indexed ? "samples/demo8.fpg" : "samples/demo32.fpg",
                       std::ios::binary);
    Bytes original(std::istreambuf_iterator<char>(file), {});
    Archive doc;
    CHECK(doc.open(original) && doc.sprites().size() == 3);
    CHECK(doc.name(0) == "Ruby" &&
          doc.palette().size() == (indexed ? 1024 : 0));
    auto pixels = doc.rgba(0);
    CHECK(pixels[3] == 0 && pixels[4 * 68] == 36 && pixels[4 * 69] == 200 &&
          pixels[4 * 69 + 2] == 128);
    CHECK(!doc.rename(0, std::string(32, 'a')));
    CHECK(doc.rename(1, "Blue"));
    auto offset = doc.sprites()[1].header + 8;
    std::fill_n(original.begin() + offset, 32, 0);
    std::copy_n("Blue", 4, original.begin() + offset);
    CHECK(original == doc.data() && doc.open(original) &&
          doc.name(1) == "Blue");
    original.pop_back();
    CHECK(!doc.open(original) && doc.name(1) == "Blue");
    original[doc.sprites()[0].header + 63] = 255;
    CHECK(!doc.open(original));
  }

  for (auto magic : {"f01", "f16", "c16", "f24", "8", "32"}) {
    std::string id = magic;
    std::ifstream f("samples/demo" + (id.size() == 3 ? "-" + id : id) + ".fpg",
                    std::ios::binary);
    Bytes raw(std::istreambuf_iterator<char>(f), {});
    Archive d;
    CHECK(d.open(raw));
    auto rgba = d.rgba(0);
    if (id == "f01") {
      CHECK(rgba[3] == 255 && rgba[7] == 0 && rgba[35] == 255 &&
            rgba[39] == 0 && rgba[43] == 255);
    } else if (id.size() == 3) {
      CHECK(rgba[0] >= 248 && !rgba[2] && rgba[5] >= 252 && rgba[10] >= 248 &&
            !rgba[15]);
    }
    auto n = d.sprites().size();
    CHECK(!d.append("Invalid", 2, 2, {}));
    CHECK(d.append("Copy", d.sprites()[0].width, d.sprites()[0].height, rgba));
    CHECK(d.open(d.data()) && d.name(n) == "Copy" && d.rgba(n) == rgba);
    CHECK(d.remove(n) && d.data() == raw);
    CHECK(!d.remove(n));
    while (!d.sprites().empty()) {
      CHECK(d.remove(0));
    }
    CHECK(d.open(d.data()) && d.sprites().empty());
    CHECK(d.append("New", 1, 1, {255, 255, 255, 255}) &&
          d.sprites()[0].code == 1);
  }

  for (auto magic : {"f01", "fpg", "f16", "c16", "f24", "f32"}) {
    Archive a;
    CHECK(a.create(magic) && a.sprites().empty());
    CHECK(a.append("A", 2, 1, {255, 255, 255, 255, 0, 0, 0, 0}));
    CHECK(a.append("B", 1, 1, {0, 0, 0, 0}));
    CHECK(!a.setCode(0, 2) && !a.setCode(0, 0) && !a.setCode(1, 1000));
    CHECK(a.setCode(0, 999));
    const auto old = a.data();
    const auto first = a.rgba(0);
    CHECK(a.setPoints(0, {{1, 0}, {65535, 32768}}));
    CHECK(a.open(a.data()) && a.sprites()[0].code == 999);
    CHECK(a.points(0).size() == 2 && a.points(0)[1].y == 32768 &&
          a.points(0)[1].x == 65535);
    CHECK(a.rgba(0) == first && a.name(1) == "B");
    const auto original = a.data();
    CHECK(!a.reorder({0, 0}) && !a.reorder({0, 2}) && !a.reorder({0}));
    CHECK(a.reorder({1, 0}) && a.name(0) == "B" && a.points(1)[0].x == 1);
    CHECK(a.reorder({1, 0}) && a.data() == original);
    CHECK(a.setPoints(0, {{0, 1}}) && a.points(0)[0].y == 1);
    CHECK(a.setPoints(0, {}) && a.data() == old);
    CHECK(!a.create("bad") && a.data() == old);
  }

  Archive d;
  History history;
  CHECK(d.create("fpg") && d.append("White", 1, 1, {252, 252, 252, 255}));
  auto base = d.data();
  int index = base.back();
  auto colors = d.rgb6();
  CHECK(index != 0);
  colors[index * 3] = 0;
  CHECK(d.setPalette(colors) && d.rgba(0)[0] == 0 && d.data().back() == index);
  history.record(base, 0, d);
  auto changed = d.data();
  CHECK(!d.setPalette(Bytes(768, 64)) && !d.setPalette({}) &&
        d.data() == changed);
  CHECK(history.restore(d, 0, false) == 0 && d.data() == base);
  CHECK(history.canRedo() && !history.canUndo());
  CHECK(history.restore(d, 0, true) == 0 && d.data() == changed);
  history.restore(d, 0, false);
  CHECK(d.rename(0, "Test"));
  history.record(base, 0, d);
  CHECK(!history.canRedo());
  history.clear();
  CHECK(!history.canUndo() && d.create("f32") && !d.setPalette(colors));

  for (auto suffix : {"-f01", "8", "-f16", "-c16", "-f24", "32"}) {
    const auto path = std::string("samples/demo") + suffix;
    std::ifstream input(path + ".map", std::ios::binary),
        fpg(path + ".fpg", std::ios::binary);
    Bytes original(std::istreambuf_iterator<char>(input), {}),
        archive(std::istreambuf_iterator<char>(fpg), {});
    Archive a;
    CHECK(a.open(archive) && a.exportMap(0) == original);
    auto pixels = a.rgba(0);
    CHECK(a.openMap(original) && a.exportMap(0) == original &&
          a.rgba(0) == pixels);
    CHECK(a.replacePixels(0, pixels) && a.exportMap(0) == original);
    CHECK(!a.replacePixels(0, {}));
    if (pixels[3])
      std::fill_n(pixels.begin(), 4, 0);
    else
      std::fill_n(pixels.begin(), 4, 255);
    CHECK(a.replacePixels(0, pixels));
    auto edited = a.exportMap(0);
    CHECK(edited != original && a.openMap(edited) && a.rgba(0)[3] == pixels[3]);
    auto rgba = a.rgba(0);
    CHECK(std::equal(rgba.begin() + 4, rgba.end(), pixels.begin() + 4));
    CHECK(a.rename(0, "Sprite") && a.setCode(0, 42) &&
          a.setPoints(0, {{6, 1}, {7, 0}}));
    CHECK(a.openMap(a.exportMap(0)) && a.name(0) == "Sprite" &&
          a.sprites()[0].code == 42 && a.points(0)[1].x == 7);
    auto before = a.data();
    original.pop_back();
    CHECK(!a.openMap(original) && a.data() == before);
    original[8] = original[9] = 0;
    CHECK(!a.openMap(original));
  }
}
