#pragma once
#include "language.h"
#include <QtWidgets>

namespace Bennu {
class DebugVisual final : public QDialog {
  struct Scene {
    QSize size;
    QHash<QString, QStringList> contacts;
    QList<QStringList> hits;
    bool limited = false;
    QList<QStringList> sprites, maps, audio;
  } pending, scene;
  bool mapsDirty = true;
  QLabel *summary = new QLabel;
  QLabel *canvas = new QLabel;
  QComboBox *layers = new QComboBox;
  QTreeWidget *sprites, *maps, *audio;
  bool receiving = false;
  static QString key(const QStringList &row, int column) {
    return row.value(column) + "/" + row.value(column + 1);
  }
  void draw() {
    QPixmap frame(canvas->size());
    frame.fill(QColor("#152234"));
    QPainter p(&frame);
    if (scene.size.isValid() && !scene.size.isEmpty()) {
      QSize size = scene.size.scaled(frame.size(), Qt::KeepAspectRatio);
      p.translate((frame.width() - size.width()) / 2,
                  (frame.height() - size.height()) / 2);
      p.fillRect(QRect(QPoint(), size), QColor("#253950"));
      p.setClipRect(QRect(QPoint(), size));
      p.scale(double(size.width()) / scene.size.width(),
              double(size.height()) / scene.size.height());
      auto selected = sprites->currentItem();
      QSet<QString> shown;
      for (const auto &row : scene.sprites) {
        if (layers->currentIndex() > 0 && row[8] != layers->currentText())
          continue;
        if (row[13].toInt() != 0)
          continue;
        shown.insert(row[2]);
        bool focus = selected && selected->text(0) == row[2];
        QPen pen(focus ? QColor("#ffca66") : QColor("#59dbcf"));
        if (scene.contacts.contains(row[2]) && !focus)
          pen.setColor(QColor("#ff7272"));
        pen.setCosmetic(true);
        pen.setWidth(focus ? 2 : 1);
        p.setPen(pen);
        QRectF box(QPointF(row[9].toInt(), row[10].toInt()),
                   QPointF(row[11].toInt(), row[12].toInt()));
        if (box.isValid())
          p.drawRect(box);
        QPointF at(row[6].toInt(), row[7].toInt());
        p.drawLine(at - QPointF(3, 0), at + QPointF(3, 0));
        p.drawLine(at - QPointF(0, 3), at + QPointF(0, 3));
      }
      p.setPen(Qt::NoPen);
      p.setBrush(QColor("#ff5353"));
      for (const auto &hit : scene.hits)
        if (shown.contains(hit[2]) || shown.contains(hit[3])) {
          QPointF at(hit[4].toInt() + 0.5, hit[5].toInt() + 0.5);
          p.drawEllipse(at, 3 / p.transform().m11(), 3 / p.transform().m22());
        }
    }
    p.end();
    canvas->setPixmap(frame);
  }
  void render() {
    if (!isVisible())
      return;
    QHash<QTreeWidget *, int> offsets;
    for (auto tree : {sprites, maps, audio})
      offsets.insert(tree, tree->verticalScrollBar()->value());
    auto previous = sprites->currentItem();
    QString pid = previous ? previous->text(0) : QString();
    QSignalBlocker block(sprites), filter(layers);
    auto z = layers->currentText();

    sprites->clear();
    summary->setText(loc("Pixel collisions") + "  " +
                     QString::number(scene.hits.size()) +
                     (scene.limited ? " · " + loc("Partial scan") : QString()));
    if (mapsDirty)
      maps->clear();
    audio->clear();
    QStringList options{loc("All layers")};
    for (const auto &r : scene.sprites)
      if (options.last() != r[8])
        options.append(r[8]);
    if (!layers->view()->isVisible()) {
      layers->clear();
      layers->addItems(options);
      layers->setCurrentIndex(qMax(0, layers->findText(z)));
    }
    for (const auto &r : scene.sprites) {
      if (layers->currentIndex() > 0 && r[8] != layers->currentText())
        continue;
      auto bounds =
          r[11].toInt() < r[9].toInt() ? QString("—") : r.mid(9, 4).join(", ");
      auto item = new QTreeWidgetItem(
          sprites, {r[2], r[3], key(r, 4), r[6], r[7], r[8],
                    scene.contacts.value(r[2]).join(", "), bounds, r[13],
                    QString::number(r[14].toDouble() / 1000)});
      if (r[2] == pid)
        sprites->setCurrentItem(item);
    }
    if (mapsDirty)
      for (const auto &r : scene.maps) {
        auto item = new QTreeWidgetItem(maps, {key(r, 2), r[4], r[5], r[6]});
        if (r.value(7).size() == 1536) {
          QByteArray bytes = QByteArray::fromHex(r[7].toLatin1());
          if (bytes.size() == 768)
            item->setIcon(
                0, QPixmap::fromImage(QImage(reinterpret_cast<const uchar *>(
                                                 bytes.constData()),
                                             16, 16, QImage::Format_RGB888)
                                          .scaled(40, 40)));
        }
      }
    mapsDirty = false;
    for (const auto &r : scene.audio)
      new QTreeWidgetItem(audio, {r[2] == "-1" ? loc("Music") : r[2],
                                  loc(r[3] == "1" ? "Paused" : "Playing"), r[4],
                                  r[5] + "%", r[6]});
    for (auto tree : {sprites, maps, audio}) {
      for (int i = 0; i < tree->columnCount(); ++i)
        tree->resizeColumnToContents(i);
      tree->verticalScrollBar()->setValue(offsets.value(tree));
    }
    draw();
  }

public:
  explicit DebugVisual(QWidget *parent) : QDialog(parent) {
    setObjectName("Visual debugger");
    setWindowTitle(loc("Visual debugger"));
    resize(800, 520);
    auto layout = new QVBoxLayout(this);
    auto bar = new QHBoxLayout;
    layout->addLayout(bar);
    layers->setMinimumContentsLength(14);
    bar->addWidget(layers);
    bar->addWidget(summary);
    bar->addStretch();
    for (auto key : {QString("Debug / Continue"), QString("Pause")}) {
      auto button =
          new QPushButton(loc(key) + (key == "Pause" ? " (F6)" : " (F5)"));
      button->setObjectName(key);
      button->setAutoDefault(false);
      button->setShortcut(
          QKeySequence(key == "Pause" ? Qt::Key_F6 : Qt::Key_F5));
      bar->addWidget(button);
    }
    canvas->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    canvas->setMinimumHeight(120);
    layout->addWidget(canvas, 3);
    auto tabs = new QTabWidget;
    layout->addWidget(tabs, 2);
    auto table = [&](QString name, QStringList headers) {
      auto tree = new QTreeWidget;
      tree->setObjectName(name);
      tree->setRootIsDecorated(false);
      tree->setAlternatingRowColors(true);
      tree->setHeaderLabels(headers);
      tabs->addTab(tree, loc(name));
      return tree;
    };
    sprites =
        table("Sprites", {"PID", loc("Process"), loc("File/Map"), "X", "Y", "Z",
                          loc("Contact PIDs"), "X1, Y1, X2, Y2", "CTYPE", "°"});
    maps = table("Maps", {loc("File/Map"), "W", "H", "bpp"});
    maps->setIconSize({40, 40});
    audio = table("Audio", {loc("Channel"), loc("State"), loc("Sample frame"),
                            loc("Gain"), loc("Loops")});
    connect(layers, &QComboBox::currentIndexChanged, this,
            [this] { render(); });
    connect(sprites, &QTreeWidget::itemSelectionChanged, this,
            [this] { draw(); });
  }
  void resizeEvent(QResizeEvent *e) override {
    QDialog::resizeEvent(e);
    draw();
  }
  void showEvent(QShowEvent *e) override {
    QDialog::showEvent(e);
#ifdef Q_OS_WASM
    resize(qBound(550, screen()->availableGeometry().width() * 64 / 100, 860),
           475);
    move(10, 55);
    EM_ASM({
      document.documentElement.style.setProperty("--bennu-visual-width",
                                                 "30vw");
    });
#endif
    render();
  }
  void hideEvent(QHideEvent *e) override {
#ifdef Q_OS_WASM
    EM_ASM({
      document.documentElement.style.removeProperty("--bennu-visual-width");
    });
#endif
    QDialog::hideEvent(e);
  }
  void reset() {
    mapsDirty = true;
    scene = {};
    pending = {};
    receiving = false;
    render();
  }
  bool read(const QStringList &f) {
    const auto t = f.value(1);
    if (t == "VFAST") {
      pending = {};
      pending.size = scene.size;
      pending.maps = scene.maps;
      receiving = true;
    } else if (t == "VHIT") {
      if (receiving && f.size() == 6 && pending.hits.size() < 512) {
        pending.hits.append(f);
        pending.contacts[f[2]].append(f[3]);
        pending.contacts[f[3]].append(f[2]);
      }
    } else if (t == "VLIMIT") {
      if (receiving)
        pending.limited = true;
    } else if (t == "VBEGIN") {
      mapsDirty = true;
      pending = {};
      pending.size = QSize(f.value(2).toInt(), f.value(3).toInt());
      receiving = true;
    } else if (t == "VEND") {
      if (receiving) {
        receiving = false;
        scene = std::move(pending);
        std::stable_sort(scene.sprites.begin(), scene.sprites.end(),
                         [](const auto &a, const auto &b) {
                           return a[8].toInt() > b[8].toInt();
                         });
        render();
      }
    } else if (t == "VSPR") {
      if (receiving && f.size() == 15 && pending.sprites.size() < 512)
        pending.sprites.append(f);
    } else if (t == "VMAP") {
      if (receiving && f.size() >= 7 && pending.maps.size() < 513)
        pending.maps.append(f);
    } else if (t == "VAUD") {
      if (receiving && f.size() == 7 && pending.audio.size() < 512)
        pending.audio.append(f);
    } else
      return false;
    return true;
  }
};
} // namespace Bennu
