#include "bitmapfont.h"
#include <fstream>
#include <iostream>
#include <iterator>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << '\n';                      \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main() {
  for (int fmt : BitmapFont::formats) {
    std::ifstream f("samples/letters" +
                        (fmt ? std::to_string(fmt) + ".fnx" : ".fnt"),
                    std::ios::binary);
    Bytes data(std::istreambuf_iterator<char>(f), {});
    BitmapFont font;
    CHECK(font.open(data) && font.format == fmt);
    CHECK(font.save(fmt) == data);
    CHECK(font.charset == unsigned(fmt == 8));
    CHECK(font.glyphs[255].bitmap && !font.glyphs[0].bitmap);
    CHECK(font.glyphs[66].offsetY == -1 &&
          font.glyphs[65].offsetX == (fmt ? -1 : 0));
    CHECK(font.glyphs[32].advanceX == (fmt ? 4 : 0));
    auto rgba = font.glyphs[65].rgba();
    CHECK(rgba.size() == 140 && rgba[3] == 0 && rgba[7] == 255);
    CHECK(font.setImage(65, 5, 7, rgba) && font.save(fmt) == data);
    std::fill_n(rgba.begin(), 4, 255);
    CHECK(font.setImage(65, 5, 7, rgba));
    font.glyphs[65].advanceX = 11;
    font.glyphs[65].offsetY = -7;
    font.glyphs[65].advanceY = 14;
    font.glyphs[65].offsetX = -2;
    font.glyphs[67] = {};
    CHECK(font.setImage(0, 2, 1, {255, 255, 255, 255, 0, 0, 0, 0}));
    for (int out : BitmapFont::formats) {
      BitmapFont read;
      auto saved = font.save(out);
      CHECK(read.open(saved) && read.save(out) == saved);
      auto &glyph = read.glyphs[65];
      CHECK(glyph.rgba()[3] == 255 && glyph.offsetY == -7);
      CHECK(glyph.advanceX == (out ? 11 : 5) &&
            glyph.offsetX == (out ? -2 : 0) &&
            glyph.advanceY == (out ? 14 : 7));
      CHECK(read.glyphs[0].width == 2 && !read.glyphs[67].bitmap &&
            read.glyphs[255].bitmap);
    }
    auto before = font.save(fmt);
    data.pop_back();
    CHECK(!font.open(data) && font.save(fmt) == before);
    auto first = (font.depth() == 8 ? 1356 : 12) + 65 * (fmt ? 28 : 16);
    std::fill_n(data.begin() + first + (fmt ? 24 : 12), 4, 255);
    CHECK(!font.open(data));
    CHECK(!font.open({1, 2, 3}));
  }
}
