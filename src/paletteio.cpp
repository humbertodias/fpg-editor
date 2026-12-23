#include "assetbytes.h"
#include "paletteio.h"
#include "imagetransfer.h"
#include <QtEndian>
#include <algorithm>

namespace Pal {
static const QByteArray header("pal\x1a\r\n\0\0", 8);
QByteArray encode(const Bytes &rgb, Format format) {
  if (rgb.size() != 768 || *std::max_element(rgb.begin(), rgb.end()) > 63)
    return {};
  if (format == Div)
    return header +
           QByteArray(reinterpret_cast<const char *>(rgb.data()), 768) +
           QByteArray(576, 0);
  if (format == Jasc) {
    QByteArray out = "JASC-PAL\r\n0100\r\n256\r\n";
    for (int i = 0; i < 768; ++i) {
      out += QByteArray::number(rgb[i] * 4);
      out += i % 3 == 2 ? "\r\n" : " ";
    }
    return out;
  }
  // Lazarus Save_MS_pal writes BGR entries and a trailing sentinel.
  QByteArray out =
      QByteArray::fromHex("524946461404000050414c20646174610804000000030001");
  for (int i = 0; i < 768; i += 3) {
    for (int c = 2; c >= 0; --c)
      out.append(char(rgb[i + c] * 4));
    out.append(char(0));
  }
  return out + QByteArray(4, char(255));
}
Bytes read(const QByteArray &data) {
  if (data.size() > 65536)
    return {};
  Bytes rgb(768);
  if (data.size() == 1352 && data.startsWith(header)) {
    std::copy_n(data.constData() + 8, 768, rgb.begin());
    if (*std::max_element(rgb.begin(), rgb.end()) > 63)
      return {};
  } else if (data.startsWith("JASC-PAL")) {
    const auto words = data.simplified().split(' ');
    if (words.size() != 771 || words[0] != "JASC-PAL" || words[1] != "0100" ||
        words[2] != "256")
      return {};
    for (int i = 0; i < 768; ++i) {
      bool ok;
      int value = words[i + 3].toInt(&ok);
      if (!ok || value < 0 || value > 255)
        return {};
      rgb[i] = value / 4;
    }
  } else if ((data.size() == 1052 || data.size() == 1048) &&
             data.startsWith("RIFF") && data.mid(8, 8) == "PAL data") {
    const bool legacy = data.size() == 1052;
    if (qFromLittleEndian<quint32>(data.constData() + 4) != data.size() - 8 ||
        qFromLittleEndian<quint32>(data.constData() + 16) != data.size() - 20 ||
        data.mid(20, 4) != QByteArray::fromHex("00030001"))
      return {};
    for (int i = 0; i < 256; ++i)
      for (int c = 0; c < 3; ++c)
        rgb[i * 3 + c] = uchar(data[24 + i * 4 + (legacy ? 2 - c : c)]) / 4;
  } else
    return {};
  return rgb;
}

Bytes fromImage(const QImage &image) {
  if (image.isNull())
    return {};
  Bytes rgb(768);
  if (image.colorCount() > 0 && image.colorCount() <= 256) {
    for (int i = 0; i < image.colorCount(); ++i) {
      QRgb p = image.color(i);
      rgb[i * 3] = qRed(p) / 4;
      rgb[i * 3 + 1] = qGreen(p) / 4;
      rgb[i * 3 + 2] = qBlue(p) / 4;
    }
    return rgb;
  }
  // Weighted median cut in the 6-bit channel space. Reserve slot zero.
  auto source = image.convertToFormat(QImage::Format_ARGB32);
  std::vector<int> counts(1 << 18);
  std::vector<int> keys;
  for (int y = 0; y < source.height(); ++y) {
    auto row = reinterpret_cast<const QRgb *>(source.constScanLine(y));
    for (int x = 0; x < source.width(); ++x) {
      auto p = row[x];
      if (qAlpha(p) < 128)
        continue;
      int key = (qRed(p) / 4 << 12) | (qGreen(p) / 4 << 6) | (qBlue(p) / 4);
      if (!counts[key]++)
        keys.push_back(key);
    }
  }
  if (keys.empty())
    return {};
  auto channel = [](int key, int c) { return (key >> (12 - 6 * c)) & 63; };
  struct Box {
    int start, end, axis = 0, range = 0, weight = 0;
  };
  auto box = [&](int start, int end) {
    Box b{start, end};
    for (int c = 0; c < 3; ++c) {
      int low = 63, high = 0;
      for (int i = start; i < end; ++i) {
        int v = channel(keys[i], c);
        low = std::min(low, v);
        high = std::max(high, v);
        if (!c)
          b.weight += counts[keys[i]];
      }
      if (high - low > b.range) {
        b.range = high - low;
        b.axis = c;
      }
    }
    return b;
  };
  std::vector<Box> boxes{box(0, int(keys.size()))};
  while (boxes.size() < 255) {
    auto it = std::max_element(
        boxes.begin(), boxes.end(), [](const Box &a, const Box &b) {
          return qint64(a.range) * a.weight < qint64(b.range) * b.weight;
        });
    if (!it->range)
      break;
    auto b = *it;
    std::sort(keys.begin() + b.start, keys.begin() + b.end, [&](int a, int d) {
      int diff = channel(a, b.axis) - channel(d, b.axis);
      return diff ? diff < 0 : a < d;
    });
    int mid = b.start, sum = 0;
    do {
      sum += counts[keys[mid++]];
    } while (mid < b.end - 1 && sum * 2 < b.weight);
    *it = box(b.start, mid);
    boxes.push_back(box(mid, b.end));
  }
  int pos = 3;
  for (auto b : boxes)
    for (int c = 0; c < 3; ++c) {
      qint64 sum = 0;
      for (int i = b.start; i < b.end; ++i)
        sum += qint64(channel(keys[i], c)) * counts[keys[i]];
      rgb[pos++] = (sum + b.weight / 2) / b.weight;
    }
  return rgb;
}
Bytes extract(const QByteArray &data) {
  if (data.isEmpty() || data.size() > Archive::maxBytes)
    return {};
  if (AssetBytes::compressed(data)) {
    const auto raw = Gzip::unpack(Bytes(data.begin(), data.end()));
    if (raw.empty())
      return {};
    return extract(QByteArray::fromRawData(
        reinterpret_cast<const char *>(raw.data()), raw.size()));
  }
  if (data.startsWith("fpg") || data.startsWith("map")) {
    Archive doc;
    Bytes bytes(data.begin(), data.end());
    if (data.startsWith("map") ? doc.openMap(bytes) : doc.open(bytes))
      return doc.rgb6();
    return {};
  }
  if (data.size() >= 897 && data.startsWith("\x0a\x05") && data[3] == 8 &&
      data[65] == 1 && uchar(data[data.size() - 769]) == 12) {
    Bytes rgb(768);
    for (int i = 0; i < 768; ++i)
      rgb[i] = uchar(data[data.size() - 768 + i]) / 4;
    return rgb;
  }
  return fromImage(Images::decode(data));
}
} // namespace Pal
