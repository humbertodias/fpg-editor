#include "gzip.h"
#include "bitmapfont.h"
#include <algorithm>
#include <cstring>

namespace {
uint32_t read32(const Bytes &b, size_t p) {
  return uint32_t(b[p]) | uint32_t(b[p + 1]) << 8 | uint32_t(b[p + 2]) << 16 |
         uint32_t(b[p + 3]) << 24;
}
void put(Bytes &b, size_t p, uint32_t v) {
  for (int n = 0; n < 4; ++n)
    b[p + n] = v >> (8 * n);
}
bool supported(int depth) {
  return std::find(std::begin(BitmapFont::formats),
                   std::end(BitmapFont::formats),
                   depth) != std::end(BitmapFont::formats);
}
std::string signature(int bits) {
  if (bits == 8)
    return "fpg";
  if (bits == 1)
    return "f01";
  return "f" + std::to_string(bits);
}
size_t packedBytes(const Glyph &g, int bits) {
  return ((size_t(g.width) * bits + 7) / 8) * g.height;
}
Archive base(int bits, const Bytes &palette) {
  Archive a;
  a.create(signature(bits));
  if (bits == 8 && !palette.empty()) {
    Bytes data = a.data();
    std::copy(palette.begin(), palette.end(), data.begin() + 8);
    a.open(std::move(data));
  }
  return a;
}
} // namespace

bool BitmapFont::open(const Bytes &data) {
  if (Gzip::detected(data))
    return open(Gzip::unpack(data));
  if (data.size() < 12 || data.size() > Archive::maxBytes ||
      std::memcmp(data.data() + 3, "\x1a\r\n\0", 4))
    return false;
  BitmapFont font;
  font.version = data[7];
  if (!std::memcmp(data.data(), "fnt", 3))
    font.format = 0;
  else if (!std::memcmp(data.data(), "fnx", 3) && data[7] && supported(data[7]))
    font.format = data[7];
  else
    return false;
  const auto bits = font.depth();
  const size_t table = bits == 8 ? 1356 : 12;
  const size_t stride = font.format ? 28 : 16;
  const size_t start = table + 256 * stride;
  if (data.size() < start)
    return false;
  if (bits == 8)
    font.palette.assign(data.begin() + 8, data.begin() + 1352);
  font.charset = read32(data, table - 4);
  const auto empty = base(bits, font.palette);
  size_t total = 0;
  for (size_t n = 0; n < 256; ++n) {
    size_t pos = table + stride * n;
    auto &g = font.glyphs[n];
    g.width = read32(data, pos);
    g.height = read32(data, pos + 4);
    if (g.width > 8192 || g.height > 8192 ||
        g.width * g.height > maxPixels - total)
      return false;
    total += g.width * g.height;
    g.advanceX =
        font.format ? int32_t(read32(data, pos + 8)) : int32_t(g.width);
    g.advanceY =
        font.format ? int32_t(read32(data, pos + 12)) : int32_t(g.height);
    g.offsetX = font.format ? int32_t(read32(data, pos + 16)) : 0;
    g.offsetY = int32_t(read32(data, pos + stride - 8));
    const auto offset = read32(data, pos + stride - 4);
    if (!g.width || !g.height || !offset)
      continue; // Space and other metrics-only slots.
    const auto size = packedBytes(g, bits);
    if (offset < start || offset > data.size() || size > data.size() - offset)
      return false;
    // Wrap the original bytes in a single sprite. Never requantize on load.
    Bytes record = empty.data();
    auto header = record.size();
    record.resize(header + 64);
    put(record, header, n + 1);
    put(record, header + 4, 64 + size);
    put(record, header + 52, g.width);
    put(record, header + 56, g.height);
    record.insert(record.end(), data.begin() + offset,
                  data.begin() + offset + size);
    auto image = std::make_shared<Archive>();
    if (!image->open(std::move(record)))
      return false;
    g.bitmap = image;
  }
  *this = std::move(font);
  return true;
}

bool BitmapFont::setImage(uint8_t slot, uint32_t w, uint32_t h,
                          const Bytes &pixels) {
  if (!w || !h || w > 8192 || h > 8192 || w * h > maxPixels ||
      pixels.size() != w * h * 4)
    return false;
  size_t total = w * h;
  for (int n = 0; n < 256; ++n)
    if (n != slot)
      total += glyphs[n].width * glyphs[n].height;
  if (total > maxPixels)
    return false;
  auto &g = glyphs[slot];
  auto image = std::make_shared<Archive>();
  if (g.bitmap && w == g.width && h == g.height) {
    *image = *g.bitmap;
    if (!image->replacePixels(0, pixels))
      return false;
  } else {
    *image = base(depth(), palette);
    if (!image->append("glyph", w, h, pixels))
      return false;
  }
  if (g.advanceX == int32_t(g.width))
    g.advanceX = w;
  if (g.advanceY == int32_t(g.height))
    g.advanceY = h;
  g.width = w;
  g.height = h;
  g.bitmap = image;
  return true;
}

Bytes BitmapFont::save(int target) const {
  if (!supported(target))
    return {};
  const int bits = target ? target : 8;
  const auto empty = base(bits, palette);
  Bytes result = empty.data();
  result[1] = 'n';
  result[2] = target ? 'x' : 't';
  result[7] = target ? target : (format == 0 ? version : 0);
  const size_t table = result.size() + 4, stride = target ? 28 : 16;
  result.resize(table + stride * 256);
  put(result, table - 4, charset);
  for (size_t n = 0; n < 256; ++n) {
    const auto &g = glyphs[n];
    auto pos = table + n * stride;
    put(result, pos, g.width);
    put(result, pos + 4, g.height);
    if (target) {
      put(result, pos + 8, g.advanceX);
      put(result, pos + 12, g.advanceY);
      put(result, pos + 16, g.offsetX);
    }
    put(result, pos + stride - 8, g.offsetY);
    if (!g.bitmap)
      continue;
    Archive converted;
    auto src = g.bitmap.get();
    if (bits != depth()) {
      converted = empty;
      if (!converted.append("glyph", g.width, g.height, g.rgba()))
        return {};
      src = &converted;
    }
    const auto bytes = packedBytes(g, bits);
    if (bytes > Archive::maxBytes - result.size())
      return {};
    put(result, pos + stride - 4, result.size());
    auto begin = src->data().begin() + src->sprites()[0].pixels;
    result.insert(result.end(), begin, begin + bytes);
  }
  return result;
}
