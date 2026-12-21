#include "history.h"
#include "imagetransfer.h"
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " #x "\n";                            \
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
  QApplication app(argc, argv);
  QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QWidget owner;
  QLabel status;
  for (QString suffix : {"-f01", "8", "-f16", "-c16", "-f24", "32"}) {
    const auto bytes = load("samples/demo" + suffix + ".map");
    Archive src;
    CHECK(src.openMap(Bytes(bytes.begin(), bytes.end())));
    for (auto magic : {"f01", "fpg", "f16", "c16", "f24", "f32"}) {
      Archive doc;
      CHECK(doc.create(magic));
      if (src.bits() == 8 && doc.bits() == 8)
        CHECK(doc.setPalette(src.rgb6()));
      CHECK(Images::append(doc, "demo.MAP", bytes));
      CHECK(doc.name(0) == src.name(0) && doc.fileName(0) == "demo.map");
      CHECK(doc.sprites()[0].code == src.sprites()[0].code);
      CHECK(Images::encode(doc, 0, "cpt") == Images::encode(src, 0, "cpt"));
      if (src.magic() == doc.magic())
        CHECK(Images::encode(doc, 0, "map") == bytes);
      CHECK(Images::append(doc, "other.map", bytes));
      CHECK(doc.sprites()[1].code != doc.sprites()[0].code);
      auto before = doc.data();
      CHECK(!Images::append(doc, "bad.map", bytes.chopped(1)) &&
            doc.data() == before);
    }
  }
  Archive doc;
  CHECK(doc.create("f32"));
  auto empty = doc.data();
  QImage src(7, 3, QImage::Format_RGBA8888);
  src.fill(QColor(190, 80, 39, 100));
  for (QString type : {"png", "bmp", "jpeg", "ico"}) {
    QBuffer bytes;
    bytes.open(QIODevice::WriteOnly);
    CHECK(src.save(&bytes, type.toLatin1().constData()));
    CHECK(Images::append(doc, "duplicate." + type, bytes.data()));
  }
  CHECK(doc.fileName(2) == "duplicat.jpg");
  CHECK(
      Images::append(doc, "test.gif",
                     QByteArray::fromBase64(
                         "R0lGODlhAQABAIAAAAAAAP///ywAAAAAAQABAAACAUwAOw==")));
  CHECK(!Images::append(doc, "bad.png", QByteArray("invalid")));
  CHECK(QImage::fromData(Images::encode(doc, 0, "png")) ==
        src.convertToFormat(QImage::Format_ARGB32));
  CHECK(QImage::fromData(Images::encode(doc, 1, "bmp")).size() == src.size());
  CHECK(doc.setPoints(0, {{1, 2}, {65535, 65535}}));
  CHECK(Images::encode(doc, 0, "cpt") == "CTRL-PTS\n2\n1 2\n65535 65535\n");
  CHECK(Images::encode(doc, 1, "cpt").isEmpty());
  CHECK(Images::exportName(doc, 0, Images::Name, "cpt") == "1.cpt");
  CHECK(Images::exportName(doc, 1, Images::CodeFile, "bmp") ==
        "2(duplicat).bmp");
  CHECK(doc.rename(2, "../unsafe:dir"));
  CHECK(!Images::exportName(doc, 2, Images::Name, "png").contains('/'));
  QTemporaryDir dir;
  CHECK(dir.isValid());
  auto save = [&]() {
    Images::exportSelection(&owner, &status, doc, {0, 1}, "png", Images::Name);
    auto dialog = owner.findChild<QFileDialog *>();
    if (!dialog)
      return false;
    dialog->fileSelected(dir.path());
    delete dialog;
    return true;
  };
  CHECK(save());
  CHECK(load(dir.filePath("duplicate.png")) == Images::encode(doc, 0, "png"));
  CHECK(load(dir.filePath("duplicate-2.png")) == Images::encode(doc, 1, "png"));
  CHECK(save() && status.text().endsWith("Failed: 2"));
  History history;
  history.record(empty, 0, doc);
  auto before = doc.data();
  CHECK(app.platformName() == "offscreen");
  Images::copy(&status, src);
  Images::paste(&owner, [&](QImage image) {
    Images::append(doc, "Clipboard.png", image);
  });
  CHECK(doc.sprites().size() == 6 && doc.rgba(5) == doc.rgba(0));
  history.record(before, 0, doc);
  history.restore(doc, 5, false);
  CHECK(doc.data() == before);
  history.restore(doc, 0, false);
  CHECK(doc.data() == empty);
  history.restore(doc, 0, true);
  CHECK(doc.data() == before);
}
