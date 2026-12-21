#include "history.h"
#include <algorithm>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << "\n";                      \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main() {
  for (auto type : {"f01", "fpg", "f16", "c16", "f24", "f32"}) {
    Archive doc;
    CHECK(doc.create(type));
    Bytes pixels(9 * 3 * 4);
    for (int i = 0; i < 27; ++i) {
      pixels[4 * i] = i * 9;
      pixels[4 * i + 1] = i % 2 ? 255 : 0;
      pixels[4 * i + 2] = 110;
      pixels[4 * i + 3] = i % 3 ? 255 : 0;
    }
    CHECK(doc.append("first", 9, 3, pixels, "a.png"));
    CHECK(doc.append("middle", 1, 1, Bytes(4, 255), "b.png"));
    CHECK(doc.append("last", 9, 3, pixels, "c.png"));
    CHECK(doc.setPoints(0, {{2, 1}, {0, 0}, {32767, 32767}, {65535, 65535}}));
    auto before = doc.data();
    auto rgba = doc.rgba(0);
    auto mid = doc.exportMap(1);
    auto match = [&](int src, int dst) {
      auto output = doc.rgba(0);
      return std::equal(rgba.begin() + 4 * src, rgba.begin() + 4 * src + 4,
                        output.begin() + 4 * dst);
    };
    Transform turn{Transform::Rotate};
    CHECK(doc.transform({2, 0, 0}, turn));
    CHECK(doc.sprites()[0].width == 3 && doc.sprites()[2].height == 9);
    CHECK(doc.points(0)[0].x == 1 && doc.points(0)[0].y == 2);
    CHECK(doc.points(0)[2].x == 32767 && doc.points(0)[3].y == 65535);
    CHECK(doc.exportMap(1) == mid && doc.name(2) == "last" &&
          doc.fileName(0) == "a.png");
    for (int i = 0; i < 27; ++i)
      CHECK(match(i, (i % 9) * 3 + 2 - i / 9));
    auto rotated = doc.data();
    History history;
    history.record(before, 0, doc);
    history.restore(doc, 0, false);
    CHECK(doc.data() == before);
    history.restore(doc, 0, true);
    CHECK(doc.data() == rotated);
    turn.degrees = -90;
    CHECK(doc.transform({0, 2}, turn) && doc.data() == before);
    CHECK(doc.transform({0}, {Transform::MirrorX}));
    CHECK(doc.points(0)[0].x == 6 && match(1, 7));
    CHECK(doc.transform({0}, {Transform::MirrorY}));
    CHECK(doc.points(0)[1].y == 2 && match(1, 25));
    turn.degrees = 180;
    CHECK(doc.transform({0}, turn) && doc.data() == before);
    CHECK(!doc.transform({0, 1}, {Transform::Crop, 5, 2, 1, 1}) &&
          doc.data() == before);
    CHECK(!doc.transform({0}, {Transform::Resize, 8192, 8192}) &&
          doc.data() == before);
    CHECK(!doc.transform({0, 10}, turn) && doc.data() == before);
    CHECK(doc.transform({0}, {Transform::Crop, 5, 2, 1, 1}));
    CHECK(doc.points(0)[0].x == 1 && doc.points(0)[0].y == 0 && match(10, 0));
    CHECK(doc.points(0)[1].x == 32767 && doc.points(0).size() == 4);
    CHECK(doc.exportMap(1) == mid);
    Archive map;
    CHECK(map.openMap(doc.exportMap(0)) && map.rgba(0) == doc.rgba(0));
    CHECK(doc.transform({0}, {Transform::Resize, 10, 4}));
    CHECK(doc.points(0)[0].x == 3 && doc.points(0)[0].y == 1 && match(10, 11));
    turn.degrees = 45;
    CHECK(doc.transform({0}, turn));
    CHECK(doc.sprites()[0].width == 10 && doc.sprites()[0].height == 10);
    CHECK(doc.rgba(0)[3] == 0 && doc.exportMap(1) == mid);
  }
}
