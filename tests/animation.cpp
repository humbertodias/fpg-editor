#include "animation.h"
#include "history.h"
#include "imagetransfer.h"
#include <iostream>
using namespace Animation;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << "\n";                      \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  Archive doc;
  CHECK(doc.create("f32"));
  Bytes red = {255, 0, 0, 128}, green = {0, 255, 0, 255};
  CHECK(doc.append("red", 1, 1, red));
  CHECK(doc.append("green", 1, 1, green));
  CHECK(doc.setCode(1, 72));
  CHECK(doc.append("wide", 3, 1, Bytes(12, 255)));
  Playback play{137, false, {1, 0, 1, 2}};
  CHECK(parse(doc, codes(doc, play.rows)) == play.rows);
  CHECK(parse(doc, "72, 1,72,2") == play.rows);
  CHECK(parse(doc, "1,999").isEmpty() && parse(doc, "1,").isEmpty());
  Grid grid{3, 1, 3, 4, 2, 1};
  auto img = sheet(doc, play, grid);
  CHECK(img.size() == QSize(15, 7));
  CHECK(img.pixelColor(3, 2) == QColor(0, 255, 0));
  CHECK(img.pixelColor(7, 2) == QColor(255, 0, 0, 128));
  CHECK(img.pixelColor(11, 2) == QColor(0, 255, 0));
  CHECK(img.pixelColor(2, 4) == QColor(Qt::white));
  CHECK(img.pixelColor(7, 4).alpha() == 0 && img.pixelColor(2, 2).alpha() == 0);
  QBuffer png;
  png.open(QIODevice::WriteOnly);
  CHECK(img.save(&png, "PNG"));
  auto decoded = Images::decode(png.data());
  Playback info;
  auto detected = detect(decoded, info);
  CHECK(info.ms == 137 && !info.loop && detected.count == 4 &&
        detected.size() == img.size());
  CHECK(sheet(doc, play, {1, 1, 999, 1, 8192, 8192}).isNull());
  CHECK(sheet(doc, {100, true, {77}}, grid).isNull());
  auto before = doc.data();
  CHECK(!split(doc, decoded, {4, 1, 3, 4, 2, 1}, "run") &&
        doc.data() == before);
  CHECK(split(doc, decoded, detected, "run"));
  CHECK(doc.sprites().size() == 7 && doc.name(3) == "run_001");
  CHECK(doc.rgba(3) == doc.rgba(5));
  CHECK(doc.rgba(4)[7] == 128);
  History history;
  history.record(before, 0, doc);
  history.restore(doc, 0, false);
  CHECK(doc.data() == before);
  history.restore(doc, 0, true);
  CHECK(doc.sprites().size() == 7);
  for (auto type : {"f01", "fpg", "f16", "c16", "f24", "f32"}) {
    Archive archive;
    CHECK(archive.create(type) && split(archive, img, grid, "walk"));
    CHECK(archive.sprites().size() == 4 && archive.rgba(3)[3] == 255);
    CHECK(archive.rgba(0)[3] == 0);
  }
  QImage external(20, 10, QImage::Format_RGBA8888);
  external.fill(Qt::transparent);
  CHECK(detect(external, info).count == 1);
  Archive many;
  CHECK(many.create("f32") && split(many, external, {1, 1, 20, 200}, "many"));
  Archive reopened;
  CHECK(reopened.open(many.data()) && reopened.sprites().size() == 200);
  CHECK(reopened.exportMap(199) == many.exportMap(199));
  QWidget parent;
  Playback applied;
  edit(&parent, doc, play, [&](Playback p) { applied = p; });
  auto player = parent.findChild<QDialog *>();
  CHECK(player);
  auto slider = player->findChild<QSlider *>();
  auto text =
      player->findChild<QLineEdit *>(QString(), Qt::FindDirectChildrenOnly);
  auto button = [&](QString name) -> QPushButton * {
    for (auto b : player->findChildren<QPushButton *>())
      if (b->text() == name)
        return b;
    return nullptr;
  };
  CHECK(slider && text && button("Play") && button("Apply"));
  text->setText("999");
  CHECK(!button("Play")->isEnabled() && !button("Apply")->isEnabled());
  text->setText("1,72,1");
  button("Next")->click();
  CHECK(slider->value() == 1);
  button("Stop")->click();
  CHECK(slider->value() == 0);
  player->findChild<QSpinBox *>()->setValue(10);
  button("Play")->click();
  QEventLoop wait;
  QTimer::singleShot(250, &wait, &QEventLoop::quit);
  wait.exec();
  CHECK(slider->value() == 2 && button("Play"));
  QCheckBox *loop = nullptr;
  for (auto box : player->findChildren<QCheckBox *>())
    if (box->text() == "Loop")
      loop = box;
  CHECK(loop);
  loop->click();
  button("Next")->click();
  CHECK(slider->value() == 0);
  button("Previous")->click();
  CHECK(slider->value() == 2);
  button("Play")->click();
  CHECK(button("Pause"));
  button("Pause")->click();
  CHECK(button("Play"));
  loop->click();
  button("Apply")->click();
  CHECK(applied.ms == 10 && !applied.loop &&
        codes(doc, applied.rows) == "1, 72, 1");
}
