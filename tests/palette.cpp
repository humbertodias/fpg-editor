#include "history.h"
#include "paletteio.h"
#include <QtCore>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << "\n";                      \
      return 1;                                                                \
    }                                                                          \
  } while (false)
static QByteArray load(QString path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return {};
  return f.readAll();
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  Bytes rgb(768);
  rgb[3] = 63;
  rgb[7] = 63;
  for (auto type : {Pal::Div, Pal::Jasc, Pal::Microsoft}) {
    auto data = Pal::encode(rgb, type);
    CHECK(Pal::read(data) == rgb);
    CHECK(Pal::read(data.chopped(10)).empty());
    if (type == Pal::Div) {
      CHECK(data.size() == 1352 &&
            data.left(8) == QByteArray::fromHex("70616c1a0d0a0000"));
      data[8] = 64;
      CHECK(Pal::read(data).empty());
    }
    if (type == Pal::Microsoft) {
      CHECK(data.size() == 1052 &&
            data.mid(28, 4) == QByteArray::fromHex("0000fc00"));
      data.chop(4);
      data[4] = 16;
      data[16] = 4;
      data[28] = char(252);
      data[30] = 0;
      CHECK(Pal::read(data) == rgb);
    }
    if (type == Pal::Jasc) {
      CHECK(data.startsWith("JASC-PAL\r\n0100\r\n256\r\n0 0 0\r\n252 0 0"));
      CHECK(Pal::read(data.replace("252", "256")).empty());
    }
  }
  for (QString name : {"samples/demo8.fpg", "samples/demo8.map"}) {
    auto data = load(name);
    auto colors = Pal::extract(data);
    CHECK(colors.size() == 768);
    CHECK(Pal::encode(colors, Pal::Div).mid(8, 768) ==
          data.mid(name.endsWith("map") ? 48 : 8, 768));
  }
  CHECK(Pal::extract(load("samples/demo32.map")).empty());
  QImage indexed(1, 1, QImage::Format_Indexed8);
  indexed.setColorTable({qRgb(0, 0, 0), qRgb(255, 0, 0), qRgb(0, 255, 0)});
  indexed.fill(1);
  CHECK(Pal::fromImage(indexed) == rgb);
  QBuffer bmp;
  bmp.open(QIODevice::WriteOnly);
  CHECK(indexed.save(&bmp, "BMP"));
  CHECK(Pal::extract(bmp.data()) == rgb);
  QByteArray pcx(897, 0);
  pcx[0] = 10;
  pcx[1] = 5;
  pcx[3] = 8;
  pcx[65] = 1;
  pcx[128] = 12;
  pcx[132] = pcx[136] = char(252);
  CHECK(Pal::extract(pcx) == rgb);
  QImage photo(512, 1, QImage::Format_ARGB32);
  photo.fill(Qt::transparent);
  CHECK(Pal::fromImage(photo).empty());
  for (int i = 0; i < 512; i++)
    photo.setPixel(i, 0, qRgb((i % 64) * 4, i / 64 * 4, 255));
  auto quantized = Pal::fromImage(photo);
  CHECK(quantized.size() == 768 && quantized[0] == 0 &&
        quantized == Pal::fromImage(photo));
  Archive doc;
  CHECK(doc.create("fpg") && doc.setPalette(rgb));
  Bytes pixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 0, 0};
  CHECK(doc.append("one", 3, 1, pixels, "one.png"));
  CHECK(doc.append("two", 3, 1, pixels, "two.png"));
  CHECK(doc.setPoints(0, {{2, 0}}));
  auto original = doc.data();
  auto target = rgb;
  std::swap_ranges(target.begin() + 3, target.begin() + 6, target.begin() + 6);
  CHECK(doc.setPalette(target, true));
  auto expected = original;
  std::copy(target.begin(), target.end(), expected.begin() + 8);
  for (auto sprite : doc.sprites()) {
    expected[sprite.pixels] = 2;
    expected[sprite.pixels + 1] = 1;
  }
  CHECK(doc.data() == expected);
  History history;
  history.record(original, 1, doc);
  CHECK(history.restore(doc, 0, false) == 1 && doc.data() == original);
  history.restore(doc, 1, true);
  CHECK(doc.data() == expected);
  target[0] = 64;
  CHECK(!doc.setPalette(target, true) && doc.data() == expected);
}
