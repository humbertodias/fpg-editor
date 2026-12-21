#pragma once
#include "fpg.h"
#include <array>
#include <memory>

struct Glyph {
  uint32_t width = 0, height = 0;
  int32_t advanceX = 0, advanceY = 0, offsetX = 0, offsetY = 0;
  std::shared_ptr<const Archive> bitmap;
  Bytes rgba() const { return bitmap ? bitmap->rgba(0) : Bytes{}; }
};

class BitmapFont {
public:
  // Zero selects classic FNT. Positive values select the FNX bit depth.
  static constexpr int formats[] = {0, 1, 8, 16, 24, 32};
  static constexpr size_t maxPixels = 16 * 1024 * 1024;
  std::array<Glyph, 256> glyphs;
  uint32_t charset = 0;
  int format = 32;
  int depth() const { return format ? format : 8; }
  bool open(const Bytes &data);
  Bytes save(int target) const;
  bool setImage(uint8_t slot, uint32_t width, uint32_t height,
                const Bytes &pixels);

private:
  Bytes palette;
  uint8_t version = 0;
};
