#include "mapeditor.h"
#include <QTest>
#include <iostream>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << #x << " failed on line " << __LINE__ << '\n';               \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QImage image(16, 16, QImage::Format_RGBA8888);
  image.fill(Qt::transparent);
  MapCanvas canvas(image);
  QColor picked;
  canvas.picked = [&](QColor c) { picked = c; };
  canvas.moved = [](QPoint) {};
  canvas.changed = [] {};
  canvas.scale(8);
  canvas.show();
  auto draw = [&](MapCanvas::Tool tool, QPoint first, QPoint last) {
    canvas.tool = tool;
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier,
                      first * 8 + QPoint(4, 4));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier,
                        last * 8 + QPoint(4, 4));
  };
  for (auto tool : {MapCanvas::Pencil, MapCanvas::Line, MapCanvas::Triangle,
                    MapCanvas::Rectangle, MapCanvas::Ellipse}) {
    draw(tool, {2, 2}, {12, 12});
    CHECK(canvas.pixels != image);
    auto drawn = canvas.pixels;
    canvas.history(false);
    CHECK(canvas.pixels == image);
    canvas.history(true);
    CHECK(canvas.pixels == drawn);
    canvas.history(false);
  }
  canvas.color = QColor(51, 178, 90, 128);
  draw(MapCanvas::Rectangle, {2, 2}, {12, 12});
  draw(MapCanvas::Fill, {3, 3}, {3, 3});
  CHECK(canvas.pixels.pixelColor(9, 9) == canvas.color);
  CHECK(canvas.pixels.pixelColor(1, 1).alpha() == 0);
  draw(MapCanvas::Picker, {9, 9}, {9, 9});
  CHECK(picked == canvas.color);
  draw(MapCanvas::Eraser, {9, 9}, {9, 9});
  CHECK(canvas.pixels.pixelColor(9, 9).alpha() == 0);
  CHECK(canvas.pixels.pixelColor(8, 9) == canvas.color);
  canvas.filled = true;
  draw(MapCanvas::Ellipse, {1, 1}, {13, 13});
  CHECK(canvas.pixels.pixelColor(9, 9) == canvas.color);
}
