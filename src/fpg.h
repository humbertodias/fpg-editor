#pragma once
#include <cstdint>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;
struct Sprite {
  uint32_t code, width, height;
  size_t header, pixels;
};

struct Point {
  uint16_t x, y;
};
struct Transform {
  enum Kind { Resize, Rotate, MirrorX, MirrorY, Crop } kind;
  int width = 0, height = 0, x = 0, y = 0, degrees = 90;
};

class Archive {
public:
  static constexpr size_t maxBytes = 64 * 1024 * 1024;
  bool create(const std::string &magic);
  std::string magic() const {
    return raw.empty() ? std::string()
                       : std::string(raw.begin(), raw.begin() + 3);
  }
  bool transform(std::vector<size_t> rows, const Transform &operation);
  bool convert(const std::string &target);
  bool setCode(size_t i, uint32_t value);
  std::vector<Point> points(size_t i) const;
  bool setPoints(size_t i, const std::vector<Point> &points);
  bool open(Bytes data);
  bool openMap(const Bytes &data);
  bool appendMap(const Bytes &data, const std::string &sourceName);
  Bytes exportMap(size_t index) const;
  bool replacePixels(size_t index, const Bytes &pixels);
  const Bytes &data() const { return raw; }
  const std::vector<Sprite> &sprites() const { return entries; }
  std::string name(size_t index) const;
  bool rename(size_t index, const std::string &latin1);
  Bytes rgba(size_t index) const;
  Bytes palette() const;
  std::string fileName(size_t index) const;
  bool reorder(const std::vector<size_t> &order);
  bool setPalette(const Bytes &rgb6, bool remap = false);
  Bytes rgb6() const;
  int bits() const { return depth; }
  bool remove(size_t index);
  bool transferTo(Archive &target, std::vector<size_t> rows, bool move);
  bool append(const std::string &name, uint32_t width, uint32_t height,
              const Bytes &pixels, const std::string &sourceName = {});

private:
  bool insertRecord(Bytes record, uint32_t preferred);
  Bytes decode(const Sprite &s) const;
  void encode(uint8_t *dst, uint32_t w, uint32_t h, const Bytes &pixels,
              const Bytes &original) const;
  Bytes raw;
  std::vector<Sprite> entries;
  int depth = 0;
  bool cdiv = false;
};
