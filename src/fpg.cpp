#include "gzip.h"
#include "fpg.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <utility>

static size_t pixelBytes(int bits, size_t width, size_t height) {
  return ((width * bits + 7) / 8) * height;
}

// Walk every physical record, including editor comments that do not
// appear in the sprite list.
static bool readRecord(const Bytes &data, int bits, size_t &pos, Sprite &s) {
  auto read = [&](size_t offset) {
    const auto p = data.data() + pos + offset;
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 |
           uint32_t(p[3]) << 24;
  };

  if (data.size() - pos < 64)
    return false;
  s = Sprite{read(0), read(52), read(56), pos, pos + 64};
  const auto points = read(60);
  if (points > (data.size() - s.pixels) / 4)
    return false;
  s.pixels += points * 4;
  // Legacy writers may omit the record length. Derive it from the payload.
  if (s.width > 8192 || s.height > 8192)
    return false;
  const size_t count = s.width * s.height;
  const size_t length = pixelBytes(bits, s.width, s.height);
  if (count > 16777216 || length > data.size() - s.pixels)
    return false;
  pos = s.pixels + length;
  return true;
}

bool Archive::open(Bytes data) {
  if (Gzip::detected(data))
    data = Gzip::unpack(data);
  if (data.size() < 8 || data.size() > maxBytes ||
      std::memcmp(data.data() + 3, "\x1a\r\n\0", 4))
    return false;
  const std::string magic(data.begin(), data.begin() + 3);
  int bits = 0;
  if (magic == "f01")
    bits = 1;
  else if (magic == "fpg")
    bits = 8;
  else if (magic == "f16" || magic == "c16")
    bits = 16;
  else if (magic == "f24")
    bits = 24;
  else if (magic == "f32")
    bits = 32;
  else
    return false;
  const bool pal = bits == 8;
  size_t pos = pal ? 8 + 768 + 576 : 8;
  if (pos > data.size())
    return false;
  std::vector<Sprite> parsed;
  while (pos < data.size()) {
    Sprite s;
    if (!readRecord(data, bits, pos, s))
      return false;
    if (s.code != 1001) {
      if (!s.width || !s.height || parsed.size() >= 999)
        return false;
      parsed.push_back(s);
    }
  }

  raw = std::move(data);
  entries = std::move(parsed);
  depth = bits;
  cdiv = magic == "c16";
  return true;
}

std::string Archive::name(size_t i) const {
  const char *p =
      reinterpret_cast<const char *>(raw.data() + entries[i].header + 8);
  return {p, std::find(p, p + 32, '\0')};
}

bool Archive::rename(size_t i, const std::string &text) {
  if (i >= entries.size() || text.empty() || text.size() > 31 ||
      text.find('\0') != text.npos)
    return false;
  auto out = raw.begin() + entries[i].header + 8;
  std::fill_n(out, 32, 0);
  std::copy(text.begin(), text.end(), out);
  return true;
}

Bytes Archive::palette() const {
  if (depth != 8)
    return {};
  Bytes colors(256 * 4, 255);
  for (int i = 0; i < 256; ++i)
    for (int c = 0; c < 3; ++c)
      colors[4 * i + c] = raw[8 + 3 * i + c] << 2;
  return colors;
}

Bytes Archive::rgba(size_t i) const { return decode(entries[i]); }

Bytes Archive::decode(const Sprite &s) const {
  const auto src = raw.data() + s.pixels;
  const auto colors = palette();
  Bytes result(s.width * s.height * 4);
  for (size_t n = 0; n < result.size() / 4; ++n) {
    auto p = result.data() + 4 * n;
    if (depth == 1) {
      size_t x = n % s.width, y = n / s.width;
      if (src[y * ((s.width + 7) / 8) + x / 8] & (128 >> (x % 8)))
        std::fill_n(p, 4, 255);
    } else if (depth == 8) {
      std::copy_n(colors.data() + 4 * src[n], 4, p);
      if (!src[n])
        p[3] = 0;
    } else if (depth == 16) {
      int v = src[2 * n] | (src[2 * n + 1] << 8);
      p[cdiv ? 2 : 0] = (v >> 8) & 248;
      p[1] = (v >> 3) & 252;
      p[cdiv ? 0 : 2] = (v & 31) << 3;
      p[3] = v == (cdiv ? 0xf81f : 0) ? 0 : 255;
    } else {
      auto b = src + n * (depth / 8);
      p[0] = b[2];
      p[1] = b[1];
      p[2] = b[0];
      p[3] = depth == 32 ? b[3] : (b[0] | b[1] | b[2]) ? 255 : 0;
    }
  }
  return result;
}

bool Archive::remove(size_t i) {
  if (i >= entries.size())
    return false;
  const auto s = entries[i];
  auto next = raw;
  next.erase(next.begin() + s.header,
             next.begin() + s.pixels + pixelBytes(depth, s.width, s.height));
  return open(std::move(next));
}

// Quantize opaque pixels against the existing palette, reserving index 0.
static int nearest(const Bytes &colors, const uint8_t *p) {
  int best = 1, dist = 3 * 256 * 256;
  for (int i = 1; i < 256; ++i) {
    int d = 0;
    for (int j = 0; j < 3; ++j) {
      int v = p[j] - colors[i * 4 + j];
      d += v * v;
    }
    if (d < dist) {
      best = i;
      dist = d;
      if (!d)
        break;
    }
  }
  return best;
}

static void write32(Bytes &data, size_t pos, uint32_t value) {
  for (int k = 0; k < 4; ++k)
    data[pos + k] = value >> (8 * k);
}

namespace {
struct Geometry {
  int w, h;
  double c = 1, s = 0;
  bool plan(const Sprite &src, const Transform &t) {
    w = src.width;
    h = src.height;
    switch (t.kind) {
    case Transform::Resize:
    case Transform::Crop:
      if (t.kind == Transform::Crop &&
          (t.x < 0 || t.y < 0 || t.x > w || t.y > h || t.width > w - t.x ||
           t.height > h - t.y))
        return false;
      w = t.width;
      h = t.height;
      break;
    case Transform::Rotate: {
      int angle = (t.degrees % 360 + 360) % 360;
      if (angle % 90 == 0) {
        constexpr int cosines[] = {1, 0, -1, 0};
        c = cosines[angle / 90];
        s = cosines[(angle / 90 + 3) % 4];
      } else {
        double radians = angle * std::acos(-1.0) / 180;
        c = std::cos(radians);
        s = std::sin(radians);
      }
      w = std::ceil(std::abs(c) * src.width + std::abs(s) * src.height);
      h = std::ceil(std::abs(s) * src.width + std::abs(c) * src.height);
      break;
    }
    case Transform::MirrorX:
    case Transform::MirrorY:
      break;
    default:
      return false;
    }
    return w > 0 && h > 0 && w <= 8192 && h <= 8192 && w * h <= 16777216;
  }
  // Both directions use pixel centers. Inverse sampling avoids holes.
  std::pair<int, int> map(int x, int y, const Sprite &src, const Transform &t,
                          bool inverse) const {
    int a = src.width, b = src.height, u = w, v = h;
    if (inverse) {
      std::swap(a, u);
      std::swap(b, v);
    }
    switch (t.kind) {
    case Transform::Resize:
      return {(2 * x + 1) * u / (2 * a), (2 * y + 1) * v / (2 * b)};
    case Transform::Crop:
      return {x + (inverse ? t.x : -t.x), y + (inverse ? t.y : -t.y)};
    case Transform::MirrorX:
      return {a - 1 - x, y};
    case Transform::MirrorY:
      return {x, b - 1 - y};
    case Transform::Rotate: {
      double dx = x + .5 - a * .5, dy = y + .5 - b * .5,
             sine = inverse ? -s : s;
      return {int(std::floor(c * dx - sine * dy + u * .5)),
              int(std::floor(sine * dx + c * dy + v * .5))};
    }
    }
    return {x, y};
  }
};
} // namespace

bool Archive::transform(std::vector<size_t> rows, const Transform &t) {
  if (rows.empty())
    return false;
  std::sort(rows.begin(), rows.end());
  rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
  if (rows.back() >= entries.size())
    return false;
  std::vector<Geometry> plans(rows.size());
  int64_t total = raw.size();
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto &src = entries[rows[i]];
    auto &g = plans[i];
    if (!g.plan(src, t))
      return false;
    total -= pixelBytes(depth, src.width, src.height);
    total += pixelBytes(depth, g.w, g.h);
  }
  if (total > int64_t(maxBytes))
    return false;
  Bytes out;
  out.reserve(total);
  size_t cursor = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto &src = entries[rows[i]];
    const auto &g = plans[i];
    if ((t.kind == Transform::Rotate && t.degrees % 360 == 0) ||
        ((t.kind == Transform::Resize || t.kind == Transform::Crop) &&
         g.w == int(src.width) && g.h == int(src.height)))
      continue; // Keep the original padding and length on unchanged records.
    const size_t header = out.size() + src.header - cursor;
    out.insert(out.end(), raw.begin() + cursor, raw.begin() + src.pixels);
    cursor = src.pixels + pixelBytes(depth, src.width, src.height);
    const auto start = out.size();
    out.resize(start + pixelBytes(depth, g.w, g.h));
    if (g.w != int(src.width) || g.h != int(src.height)) {
      write32(out, header + 4, out.size() - header);
      write32(out, header + 52, g.w);
      write32(out, header + 56, g.h);
    }
    size_t pos = header + 64;
    for (auto p : points(rows[i])) {
      // Preserve existing undefined points and external anchors.
      if (p.x < src.width && p.y < src.height) {
        auto [x, y] = g.map(p.x, p.y, src, t, false);
        if (x < 0 || y < 0 || x >= g.w || y >= g.h)
          x = y = 32767;
        write32(out, pos, uint32_t(x) | (uint32_t(y) << 16));
      }
      pos += 4;
    }
    const auto input = raw.data() + src.pixels;
    auto output = out.data() + start;
    for (int y = 0; y < g.h; ++y)
      for (int x = 0; x < g.w; ++x) {
        auto [u, v] = g.map(x, y, src, t, true);
        if (u < 0 || v < 0 || u >= int(src.width) || v >= int(src.height)) {
          if (cdiv) {
            output[2 * (y * g.w + x)] = 0x1f;
            output[2 * (y * g.w + x) + 1] = 0xf8;
          }
          continue;
        }
        if (depth == 1) {
          if (input[v * ((src.width + 7) / 8) + u / 8] & (128 >> (u % 8)))
            output[y * ((g.w + 7) / 8) + x / 8] |= 128 >> (x % 8);
        } else {
          auto bytes = depth / 8;
          std::memcpy(output + (y * g.w + x) * bytes,
                      input + (v * src.width + u) * bytes, bytes);
        }
      }
  }
  out.insert(out.end(), raw.begin() + cursor, raw.end());
  return open(std::move(out));
}

bool Archive::append(const std::string &text, uint32_t w, uint32_t h,
                     const Bytes &pixels, const std::string &sourceName) {
  if (!depth || entries.size() >= 999 || !w || !h || w > 8192 || h > 8192 ||
      w * h > 16777216 || pixels.size() != w * h * 4 || text.empty() ||
      text.size() > 31 || text.find('\0') != text.npos)
    return false;
  size_t length = 64 + pixelBytes(depth, w, h);
  if (length > maxBytes - raw.size())
    return false;
  Bytes record(length);
  write32(record, 4, length);
  write32(record, 52, w);
  write32(record, 56, h);
  std::copy(text.begin(), text.end(), record.begin() + 8);
  std::copy_n(sourceName.begin(), std::min<size_t>(12, sourceName.size()),
              record.begin() + 40);
  encode(record.data() + 64, w, h, pixels, {});
  return insertRecord(std::move(record), 0);
}

bool Archive::insertRecord(Bytes record, uint32_t preferred) {
  if (!depth || entries.size() >= 999 || record.size() > maxBytes - raw.size())
    return false;
  bool used[1000] = {};
  size_t pos = depth == 8 ? 1352 : 8;
  for (auto s : entries) {
    if (s.code <= 999)
      used[s.code] = true;
    pos = s.pixels + pixelBytes(depth, s.width, s.height);
  }
  unsigned code =
      preferred && preferred <= 999 && !used[preferred] ? preferred : 1;
  while (used[code])
    ++code;
  write32(record, 0, code);
  // Avoid copying the growing archive for every tile in a spritesheet.
  if (pos == raw.size()) {
    size_t offset = 0;
    Sprite sprite;
    if (!readRecord(record, depth, offset, sprite) || offset != record.size())
      return false;
    sprite.header += pos;
    sprite.pixels += pos;
    raw.insert(raw.end(), record.begin(), record.end());
    entries.push_back(sprite);
    return true;
  }
  // Insert before trailing application metadata, keeping record order.
  Bytes next;
  next.reserve(raw.size() + record.size());
  next.insert(next.end(), raw.begin(), raw.begin() + pos);
  next.insert(next.end(), record.begin(), record.end());
  next.insert(next.end(), raw.begin() + pos, raw.end());
  return open(std::move(next));
}

bool Archive::transferTo(Archive &target, std::vector<size_t> rows, bool move) {
  if (&target == this || !target.depth || rows.empty())
    return false;
  std::sort(rows.begin(), rows.end());
  rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
  if (rows.back() >= entries.size() ||
      target.entries.size() + rows.size() > 999)
    return false;

  bool used[1000] = {};
  size_t insert = target.depth == 8 ? 1352 : 8;
  for (const auto &s : target.entries) {
    if (s.code <= 999)
      used[s.code] = true;
    insert = s.pixels + pixelBytes(target.depth, s.width, s.height);
  }
  // Reserve free original codes before assigning replacements for conflicts.
  std::vector<unsigned> codes;
  size_t size = target.raw.size();
  for (auto row : rows) {
    const auto &s = entries[row];
    const auto length =
        s.pixels - s.header + pixelBytes(target.depth, s.width, s.height);
    if (length > maxBytes - size)
      return false;
    size += length;
    const auto code = s.code <= 999 && !used[s.code] ? s.code : 0;
    codes.push_back(code);
    used[code] = true;
  }
  const bool compatible =
      magic() == target.magic() && (depth != 8 || rgb6() == target.rgb6());
  Bytes out, remaining;
  out.reserve(size);
  out.insert(out.end(), target.raw.begin(), target.raw.begin() + insert);
  unsigned next = 1;
  size_t cursor = 0;
  for (size_t n = 0; n < rows.size(); ++n) {
    const auto &s = entries[rows[n]];
    const auto end = s.pixels + pixelBytes(depth, s.width, s.height);
    const auto start = out.size();
    out.insert(out.end(), raw.begin() + s.header,
               raw.begin() + (compatible ? end : s.pixels));
    if (!compatible) {
      const auto offset = out.size();
      out.resize(offset + pixelBytes(target.depth, s.width, s.height));
      auto pixels = decode(s);
      if (target.depth == 1)
        for (size_t p = 0; p < pixels.size(); p += 4)
          std::fill_n(pixels.data() + p, 3, 255);
      target.encode(out.data() + offset, s.width, s.height, pixels, {});
      write32(out, start + 4, out.size() - start);
    }
    if (!codes[n]) {
      while (next <= 999 && used[next])
        ++next;
      if (next > 999)
        return false;
      write32(out, start, next++);
    }
    if (move) {
      remaining.insert(remaining.end(), raw.begin() + cursor,
                       raw.begin() + s.header);
      cursor = end;
    }
  }
  out.insert(out.end(), target.raw.begin() + insert, target.raw.end());
  Archive dest, source;
  if (!dest.open(std::move(out)))
    return false;
  if (move) {
    remaining.insert(remaining.end(), raw.begin() + cursor, raw.end());
    if (!source.open(std::move(remaining)))
      return false;
    *this = std::move(source);
  }
  target = std::move(dest);
  return true;
}

bool Archive::appendMap(const Bytes &data, const std::string &sourceName) {
  Archive map;
  if (!depth || entries.size() >= 999 || !map.openMap(data))
    return false;
  const auto s = map.entries.front();
  const size_t headerSize = s.pixels - s.header;
  size_t length = headerSize + pixelBytes(depth, s.width, s.height);
  if (length > maxBytes - raw.size())
    return false;
  Bytes record(length);
  std::copy_n(map.raw.begin() + s.header, headerSize, record.begin());
  write32(record, 4, length);
  std::copy_n(sourceName.begin(), std::min<size_t>(12, sourceName.size()),
              record.begin() + 40);
  // Avoid changing palette indices or padding for compatible MAPs.
  if (magic() == map.magic() && (depth != 8 || rgb6() == map.rgb6()))
    std::copy(map.raw.begin() + s.pixels, map.raw.end(),
              record.begin() + headerSize);
  else {
    auto pixels = map.rgba(0);
    if (depth == 1)
      for (size_t n = 0; n < pixels.size(); n += 4)
        std::fill_n(pixels.data() + n, 3, 255);
    encode(record.data() + headerSize, s.width, s.height, pixels, {});
  }
  return insertRecord(std::move(record), s.code);
}

bool Archive::replacePixels(size_t i, const Bytes &pixels) {
  if (i >= entries.size())
    return false;
  auto s = entries[i];
  if (pixels.size() != s.width * s.height * 4)
    return false;
  // Preserve the exact packed representation of every unmodified pixel.
  encode(raw.data() + s.pixels, s.width, s.height, pixels, rgba(i));
  return true;
}

void Archive::encode(uint8_t *dst, uint32_t w, uint32_t h, const Bytes &pixels,
                     const Bytes &original) const {
  auto colors = palette();

  for (size_t n = 0; n < w * h; ++n) {
    const auto p = pixels.data() + n * 4;
    if (!original.empty() && std::equal(p, p + 4, original.data() + 4 * n))
      continue;
    bool opaque = p[3] >= 128;
    if (depth == 1) {
      dst[(n / w) * ((w + 7) / 8) + (n % w) / 8] &= ~(128 >> ((n % w) % 8));
      if (opaque && 299 * p[0] + 587 * p[1] + 114 * p[2] >= 128000)
        dst[(n / w) * ((w + 7) / 8) + (n % w) / 8] |= 128 >> ((n % w) % 8);
    } else if (depth == 8) {
      dst[n] = opaque ? nearest(colors, p) : 0;
    } else if (depth == 16) {
      int key = cdiv ? 0xf81f : 0;
      int v = ((p[cdiv ? 2 : 0] >> 3) << 11) | ((p[1] >> 2) << 5) |
              (p[cdiv ? 0 : 2] >> 3);
      if (!opaque)
        v = key;
      else if (v == key)
        v ^= 32;
      dst[2 * n] = v;
      dst[2 * n + 1] = v >> 8;
    } else if (depth == 24 && !opaque) {
      std::fill_n(dst + n * 3, 3, 0);
    } else {
      auto b = dst + n * (depth / 8);
      b[0] = p[2];
      b[1] = p[1];
      b[2] = p[0];
      if (depth == 32)
        b[3] = p[3];
      else if (!(p[0] | p[1] | p[2]))
        b[1] = 1;
    }
  }
}

bool Archive::create(const std::string &magic) {
  if (magic.size() != 3)
    return false;
  Bytes data(magic.begin(), magic.end());
  data.insert(data.end(), {26, 13, 10, 0, 0});
  if (magic == "fpg") {
    data.resize(1352);
    // Keep index zero transparent. Include opaque black and a 6x6x6 cube.
    for (int i = 0; i < 216; i++) {
      data[11 + 3 * i] = (i / 36) * 63 / 5;
      data[12 + 3 * i] = (i / 6 % 6) * 63 / 5;
      data[13 + 3 * i] = (i % 6) * 63 / 5;
    }
    for (int i = 217; i < 256; ++i)
      std::fill_n(data.begin() + 8 + 3 * i, 3, (i - 216) * 63 / 40);
  }
  return open(std::move(data));
}

bool Archive::convert(const std::string &target) {
  Archive out;
  if (!depth || !out.create(target))
    return false;
  if (target == magic())
    return true;

  // Validate the entire expansion before allocating pixel buffers. A small
  // packed archive can exceed the file limit when expanded to BGRA.
  const size_t start = depth == 8 ? 1352 : 8;
  size_t total = out.raw.size();
  Sprite s;
  for (size_t pos = start; pos < raw.size();) {
    if (!readRecord(raw, depth, pos, s))
      return false;
    size_t length =
        s.pixels - s.header + pixelBytes(out.depth, s.width, s.height);
    if (length > maxBytes - total)
      return false;
    total += length;
  }
  out.raw.reserve(total);
  out.raw[7] = raw[7];

  // Keep all representable colors when they fit. Otherwise use the normal
  // default palette, caching the nearest match per six-bit RGB triple.
  Bytes lookup;
  auto colorKey = [](const uint8_t *p) {
    return ((p[0] >> 2) << 12) | ((p[1] >> 2) << 6) | (p[2] >> 2);
  };
  if (out.depth == 8) {
    lookup.resize(1 << 18);
    Bytes colors = out.rgb6();
    unsigned next = 1;
    for (size_t i = 0; i < entries.size() && next <= 256; ++i) {
      auto pixels = rgba(i);
      for (size_t n = 0; n < pixels.size(); n += 4) {
        auto p = pixels.data() + n;
        if (p[3] < 128 || lookup[colorKey(p)])
          continue;
        if (next == 256) {
          ++next;
          break;
        }
        for (int c = 0; c < 3; ++c)
          colors[next * 3 + c] = p[c] >> 2;
        lookup[colorKey(p)] = next++;
      }
    }
    if (next <= 256)
      out.setPalette(colors);
    else
      std::fill(lookup.begin(), lookup.end(), 0);
  }

  const auto colors = out.palette();
  for (size_t pos = start; pos < raw.size();) {
    if (!readRecord(raw, depth, pos, s))
      return false;
    size_t header = out.raw.size();
    out.raw.insert(out.raw.end(), raw.begin() + s.header,
                   raw.begin() + s.pixels);
    size_t offset = out.raw.size();
    out.raw.resize(offset + pixelBytes(out.depth, s.width, s.height));
    write32(out.raw, header + 4, out.raw.size() - header);
    if (!s.width || !s.height)
      continue;
    auto pixels = decode(s);
    auto dst = out.raw.data() + offset;
    if (out.depth == 8) {
      for (size_t n = 0; n < pixels.size() / 4; ++n) {
        auto p = pixels.data() + 4 * n;
        if (p[3] < 128)
          continue;
        auto &index = lookup[colorKey(p)];
        if (!index) {
          uint8_t rgb[] = {uint8_t(p[0] & 252), uint8_t(p[1] & 252),
                           uint8_t(p[2] & 252)};
          index = nearest(colors, rgb);
        }
        dst[n] = index;
      }
    } else {
      // One-bit FPGs store a white silhouette. Preserve the coverage
      // of dark sprites instead of applying the PNG luminance threshold.
      if (out.depth == 1)
        for (size_t n = 0; n < pixels.size(); n += 4)
          std::fill_n(pixels.data() + n, 3, 255);
      out.encode(dst, s.width, s.height, pixels, {});
    }
  }
  return open(std::move(out.raw));
}

bool Archive::setCode(size_t i, uint32_t value) {
  if (i >= entries.size() || !value || value > 999)
    return false;
  for (size_t j = 0; j < entries.size(); ++j)
    if (i != j && entries[j].code == value)
      return false;
  write32(raw, entries[i].header, value);
  entries[i].code = value;
  return true;
}

std::vector<Point> Archive::points(size_t i) const {
  std::vector<Point> out;
  if (i >= entries.size())
    return out;
  auto word = [&](size_t pos) {
    return uint16_t(raw[pos] | (raw[pos + 1] << 8));
  };
  for (size_t pos = entries[i].header + 64; pos < entries[i].pixels; pos += 4)
    out.push_back({word(pos), word(pos + 2)});
  return out;
}

bool Archive::setPoints(size_t i, const std::vector<Point> &points) {
  if (i >= entries.size() || points.size() > 65535)
    return false;
  const auto s = entries[i];
  const auto start = s.header + 64;
  if (raw.size() - (s.pixels - start) + 4 * points.size() > maxBytes)
    return false;
  Bytes next(raw.begin(), raw.begin() + start);
  write32(next, s.header + 60, points.size());
  write32(next, s.header + 4,
          64 + 4 * points.size() + pixelBytes(depth, s.width, s.height));
  for (auto p : points) {
    for (auto v : {p.x, p.y}) {
      next.push_back(v);
      next.push_back(v >> 8);
    }
  }
  next.insert(next.end(), raw.begin() + s.pixels, raw.end());
  return open(std::move(next));
}

std::string Archive::fileName(size_t i) const {
  const char *p =
      reinterpret_cast<const char *>(raw.data() + entries[i].header + 40);
  return {p, std::find(p, p + 12, '\0')};
}

Bytes Archive::rgb6() const {
  if (depth != 8)
    return {};
  return Bytes(raw.begin() + 8, raw.begin() + 776);
}

bool Archive::setPalette(const Bytes &colors, bool remap) {
  if (depth != 8 || colors.size() != 768 ||
      *std::max_element(colors.begin(), colors.end()) > 63)
    return false;
  const auto old = remap ? palette() : Bytes{};
  std::copy(colors.begin(), colors.end(), raw.begin() + 8);
  if (remap) {
    const auto target = palette();
    uint8_t lookup[256] = {};
    for (int i = 1; i < 256; ++i) {
      // Prefer the original index when duplicate colors exist.
      const auto rgb = old.data() + 4 * i;
      lookup[i] = std::equal(rgb, rgb + 3, target.data() + 4 * i)
                      ? i : nearest(target, rgb);
    }
    for (const auto &sprite : entries) {
      auto pixels = raw.data() + sprite.pixels;
      for (size_t n = 0; n < size_t(sprite.width) * sprite.height; ++n)
        pixels[n] = lookup[pixels[n]];
    }
  }
  return true;
}

bool Archive::reorder(const std::vector<size_t> &order) {
  if (order.size() != entries.size() || order.empty())
    return false;
  std::vector<bool> used(entries.size());
  Bytes out;
  out.reserve(raw.size());
  auto end = [&](const Sprite &s) {
    return s.pixels + pixelBytes(depth, s.width, s.height);
  };
  // Copy non-image records and the FPG header unchanged, including metadata
  // between sprites written by older applications.
  size_t pos = 0;
  for (size_t i = 0; i < order.size(); ++i) {
    auto j = order[i];
    if (j >= entries.size() || used[j])
      return false;
    used[j] = true;
    out.insert(out.end(), raw.begin() + pos, raw.begin() + entries[i].header);
    out.insert(out.end(), raw.begin() + entries[j].header,
               raw.begin() + end(entries[j]));
    pos = end(entries[i]);
  }
  out.insert(out.end(), raw.begin() + pos, raw.end());
  return open(std::move(out));
}

// MAP stores a single sprite, with a 16-bit point count and no filename.
// Represent it as a one-record archive to share editing and history.
bool Archive::openMap(const Bytes &data) {
  if (Gzip::detected(data))
    return openMap(Gzip::unpack(data));
  if (data.size() < 50 || data.size() > maxBytes ||
      std::memcmp(data.data() + 3, "\x1a\r\n\0", 4))
    return false;
  std::string magic(data.begin(), data.begin() + 3);
  int bpp = 0;
  if (magic == "map") {
    bpp = 8;
    magic = "fpg";
  } else if (magic == "m01") {
    bpp = 1;
    magic = "f01";
  } else if (magic == "m16") {
    bpp = 16;
    magic = "f16";
  } else if (magic == "c16")
    bpp = 16;
  else if (magic == "m24") {
    bpp = 24;
    magic = "f24";
  } else if (magic == "m32") {
    bpp = 32;
    magic = "f32";
  } else
    return false;
  auto word = [&](size_t off) {
    return uint32_t(data[off]) | (uint32_t(data[off + 1]) << 8);
  };
  const auto w = word(8), h = word(10);
  size_t paletteSize = bpp == 8 ? 1344 : 0;
  if (!w || !h || w > 8192 || h > 8192 || w * h > 16777216 ||
      data.size() < 50 + paletteSize)
    return false;
  auto count = word(48 + paletteSize);
  auto length = 4 * count + pixelBytes(bpp, w, h);
  if (data.size() != 50 + paletteSize + length ||
      72 + paletteSize + length > maxBytes)
    return false;
  Bytes next(data.begin(), data.begin() + 8);
  std::copy(magic.begin(), magic.end(), next.begin());
  next.insert(next.end(), data.begin() + 48, data.begin() + 48 + paletteSize);
  auto pos = next.size();
  next.resize(pos + 64);
  std::copy_n(data.begin() + 12, 4, next.begin() + pos);
  write32(next, pos + 4, 64 + length);
  std::copy_n(data.begin() + 16, 32, next.begin() + pos + 8);
  write32(next, pos + 52, w);
  write32(next, pos + 56, h);
  write32(next, pos + 60, count);
  next.insert(next.end(), data.begin() + 50 + paletteSize, data.end());
  Archive temp;
  if (!temp.open(std::move(next)) || temp.sprites().size() != 1)
    return false;
  *this = std::move(temp);
  return true;
}

Bytes Archive::exportMap(size_t i) const {
  if (i >= entries.size())
    return {};
  auto s = entries[i];
  auto count = (s.pixels - s.header - 64) / 4;
  if (count > 65535)
    return {};
  Bytes out(raw.begin(), raw.begin() + 8);
  if (depth == 8) {
    out[0] = 'm';
    out[1] = 'a';
    out[2] = 'p';
  } else if (!cdiv)
    out[0] = 'm';
  auto word = [&](uint32_t v) {
    out.push_back(v);
    out.push_back(v >> 8);
  };
  word(s.width);
  word(s.height);
  auto copy = [&](size_t off, size_t len) {
    out.insert(out.end(), raw.begin() + off, raw.begin() + off + len);
  };
  copy(s.header, 4);
  copy(s.header + 8, 32);
  if (depth == 8)
    copy(8, 1344);
  word(count);
  copy(s.header + 64, count * 4 + pixelBytes(depth, s.width, s.height));
  return out;
}
