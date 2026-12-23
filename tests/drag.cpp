#include "import.h"
#include "spritelist.h"
#include <QtTest>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << "\n";                      \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  CHECK(SpriteList::order(5, {1, 3}, 5) ==
        std::vector<size_t>({0, 2, 4, 1, 3}));
  CHECK(SpriteList::order(4, {2, 3}, 0) == std::vector<size_t>({2, 3, 0, 1}));
  CHECK(SpriteList::order(4, {0, 1}, 1) == std::vector<size_t>({0, 1, 2, 3}));
  CHECK(SpriteList::order(3, {3}, 2).empty());
  CHECK(SpriteList::order(3, {0, 0}, 2).empty());
  QWidget parent;
  parent.setAcceptDrops(true);
  parent.resize(410, 370);
  SpriteList list;
  list.setParent(&parent);
  list.resize(300, 240);
  list.addItems({"A", "B", "C", "D"});
  list.setSelectionMode(QAbstractItemView::ExtendedSelection);
  list.canDrag = [] { return true; };
  int slot = -1;
  list.reorderAt = [&](int v) { slot = v; };
  bool sent = false, move = false;
  list.target = [&](QPoint p) -> QPair<QWidget *, QRect> {
    if (parent.mapFromGlobal(p).y() >= 250)
      return {&parent, QRect(0, 250, 300, 35)};
    return {};
  };
  list.send = [&](QPoint, bool shift) {
    sent = true;
    move = shift;
  };
  parent.show();
  app.processEvents();
  auto vp = list.viewport();
  auto first = list.visualItemRect(list.item(0)).center();
  auto last = list.visualItemRect(list.item(3)).bottomLeft() + QPoint(6, -1);
  list.item(0)->setSelected(true);
  list.item(2)->setSelected(true);
  QTest::mousePress(vp, Qt::LeftButton, {}, first);
  QTest::mouseMove(vp, last);
  QTest::mouseRelease(vp, Qt::LeftButton, {}, last);
  CHECK(slot == 4 && list.selectedItems().size() == 2);
  slot = -1;
  QTest::mousePress(vp, Qt::LeftButton, {}, first);
  QTest::mouseMove(vp, last);
  QTest::keyClick(&list, Qt::Key_Escape);
  QTest::mouseRelease(vp, Qt::LeftButton, {}, last);
  CHECK(slot == -1 && !sent);
  for (bool shift : {false, true}) {
    sent = false;
    QTest::mousePress(vp, Qt::LeftButton, {}, first);
    QTest::mouseMove(vp, {30, 270});
    QTest::mouseRelease(vp, Qt::LeftButton,
                        shift ? Qt::ShiftModifier : Qt::NoModifier, {30, 270});
    CHECK(sent && shift == move);
  }
  QTemporaryDir temp;
  QFile file(temp.filePath("file with spaces.map"));
  CHECK(file.open(QIODevice::WriteOnly) && file.write("test") == 4);
  file.close();
  QByteArray bytes;
  int finished = 0;
  installFileDrops([&](QPoint) {
    return FileBatch{&parent, [&](QString, QByteArray data) { bytes += data; },
                     [&] { ++finished; }};
  });
  QMimeData mime;
  mime.setUrls({QUrl::fromLocalFile(file.fileName()),
                QUrl("https://example.invalid/ignored.png")});
#if QT_VERSION >= QT_VERSION_CHECK(6, 16, 0)
  const QPointF position(305, 20);
#else
  const QPoint position(305, 20);
#endif
  QDragEnterEvent enter(position, Qt::CopyAction, &mime, Qt::LeftButton, {});
  QApplication::sendEvent(&parent, &enter);
  CHECK(enter.isAccepted() && bytes.isEmpty());
  QDropEvent drop({305, 20}, Qt::CopyAction, &mime, Qt::LeftButton, {});
  QApplication::sendEvent(&parent, &drop);
  CHECK(drop.isAccepted() && bytes == "test" && finished == 1);
}
