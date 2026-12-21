#pragma once
#include "language.h"
#include <QtWidgets>

namespace Bennu {
class DebugVisual final : public QDialog {
  struct Scene {
    int frame = 0, pose = 0, serial = 0;
    QString source;
    bool axis = false;
    double fraction = 0;
    QString stamp() const {
      return QString::number(frame) +
             (pose ? "+" + QString::number(pose) : QString()) +
             (fraction ? " · " + QString::number(100 * fraction, 'g', 4) + "%"
                       : QString());
    }
    QSize size;
    QHash<QString, QStringList> contacts;
    QList<QStringList> hits;
    bool limited = false;
    QList<QStringList> sprites, maps, audio;
  } pending, scene, latest, beforeAxis;
  QList<Scene> frames, review;
  int serial = 0;
  QTimer replay;
  QElapsedTimer segment;
  int interval = 200;
  QCheckBox *continuous = Language::text(new QCheckBox, "Continuous");
  QCheckBox *curves = Language::text(new QCheckBox, "Curves");
  QStringList transform;
  QMap<double, QHash<QString, QStringList>> shapes;
  QTreeWidget *native;
  QHash<QString, QTreeWidgetItem *> nativeRows;
  QMap<double, QList<QStringList>> impacts;
  static Scene between(const Scene &from, const Scene &to, double t) {
    Scene result = to;
    result.hits.clear();
    result.contacts.clear();
    result.fraction = t;
    if (from.size != to.size)
      return result;
    QHash<QString, const QStringList *> start;
    for (const auto &row : from.sprites)
      start.insert(row[2], &row);
    for (auto &row : result.sprites) {
      const auto *old = start.value(row[2]);
      if (!old || (*old)[3] != row[3] || (*old)[4] != row[4] ||
          (*old)[5] != row[5] || (*old)[13] != row[13])
        continue;
      // A subsegment of a quadratic has its bend scaled by the squared
      // parameter span. This keeps replay aligned with stored impacts.
      const bool moving = (*old)[6] != row[6] || (*old)[7] != row[7];
      double span = (to.fraction ? to.fraction : 1) - from.fraction;
      for (int column : {6, 7, 9, 10, 11, 12, 14, 15, 16}) {
        if (column >= row.size() || column >= old->size())
          continue;
        double a = (*old)[column].toDouble(), b = row[column].toDouble();
        double bend = 0;
        if (column < 14 && moving) {
          int axis = column < 9 ? column - 6 : (column - 9) % 2;
          bend = row.value(17 + axis).toDouble() * span * span;
        }
        if (a != b || bend != 0)
          row[column] =
              QString::number(qRound64(a + (b - a) * t + t * (1 - t) * bend));
      }
    }
    return result;
  }
  void appendSample(Scene &s) {
    s.serial = ++serial;
    frames.append(s);
    rows += weight(s);
    while (frames.size() > 480 || rows > 12000 ||
           s.frame - frames.first().frame >= 120) {
      rows -= weight(frames.first());
      frames.removeFirst();
    }
    if (review.isEmpty())
      historyDirty = true;
  }
  QToolButton *play = new QToolButton;
  QCheckBox *trails = Language::text(new QCheckBox, "Trails");
  QLabel *stamp = new QLabel;
  const QList<Scene> &timeline() const {
    return review.isEmpty() ? frames : review;
  }
  void stopReplay() {
    replay.stop();
    if (isVisible())
      draw();
    play->setText(loc("Replay contacts"));
  }
  int rows = 0;
  QElapsedTimer refresh;
  QCheckBox *live = Language::text(new QCheckBox, "Live");
  QCheckBox *stopContact = Language::text(new QCheckBox, "Break on contact");
  QSpinBox *number = new QSpinBox;
  QSpinBox *first = new QSpinBox, *second = new QSpinBox;
  QTreeWidget *history;
  bool historyDirty = false;
  void inspect(int id) {
    if (frames.isEmpty())
      return;
    if (review.isEmpty())
      review = frames;
    int i = id - review.first().serial;
    if (i < 0 || i >= review.size())
      return;
    QSignalBlocker lock(live);
    live->setChecked(false);
    scene = review.at(i);
    mapsDirty = true;
    render();
  }
  void advanceReplay() {
    if (review.isEmpty() || scene.serial >= review.last().serial) {
      stopReplay();
      return;
    }
    double t = double(segment.elapsed()) / interval;
    int i = scene.serial - review.first().serial;
    int next = i + 1;
    // Axis writes remain available when stepping. During linear playback,
    // skip an internal X-only sample unless it contains an observed hit.
    if (continuous->isChecked() && next + 1 < review.size() &&
        review.at(next).axis && review.at(next).hits.isEmpty())
      ++next;
    if (t < 1) {
      if (continuous->isChecked() && i >= 0 && next < review.size()) {
        // Interpolate just the diagram. Tables keep the recorded sample.
        Scene saved = scene;
        scene = between(review.at(i), review.at(next), t);
        scene.serial = saved.serial;
        draw();
        scene = std::move(saved);
      }
      return;
    }
    segment.restart();
    inspect(review.at(next).serial);
    if (scene.serial == review.last().serial)
      stopReplay();
  }
  static int weight(const Scene &s) {
    return s.sprites.size() + s.hits.size() + s.audio.size();
  }
  bool delta = false;
  QSet<QString> removed;
  void acceptScene() {
    // The runtime always sends complete contact and audio sets. Sprite
    // updates between frames only replace the specified process rows.
    if (delta && pending.sprites.isEmpty() && removed.isEmpty()) {
      pending.sprites = latest.sprites;
    } else if (delta) {
      auto changes = std::move(pending.sprites);
      pending.sprites = latest.sprites;
      if (!removed.isEmpty())
        pending.sprites.removeIf(
            [this](const auto &r) { return removed.contains(r[2]); });
      QHash<QString, int> byPid;
      for (int i = 0; i < pending.sprites.size(); ++i)
        byPid.insert(pending.sprites.at(i)[2], i);
      for (const auto &row : std::as_const(changes)) {
        int i = byPid.value(row[2], -1);
        if (i >= 0)
          pending.sprites[i] = row;
        else if (pending.sprites.size() < 512)
          pending.sprites.append(row);
      }
    }
    auto above = [](const auto &a, const auto &b) {
      return a[8].toInt() > b[8].toInt();
    };
    if (!std::is_sorted(pending.sprites.cbegin(), pending.sprites.cend(),
                        above))
      std::stable_sort(pending.sprites.begin(), pending.sprites.end(), above);
    if (pending.frame || pending.pose) {
      for (auto it = impacts.cbegin(); it != impacts.cend(); ++it) {
        Scene impact =
            between(latest.axis ? beforeAxis : latest, pending, it.key());
        const auto geometry = shapes.value(it.key());
        for (auto &row : impact.sprites) {
          auto found = geometry.constFind(row[2]);
          if (found == geometry.cend())
            continue;
          const auto &v = found.value();
          int index = 5;
          for (int col : {6, 7, 14, 15, 16, 9, 10, 11, 12})
            row[col] = v[index++];
        }
        impact.hits = it.value();
        for (const auto &hit : std::as_const(impact.hits)) {
          impact.contacts[hit[2]].append(hit[3]);
          impact.contacts[hit[3]].append(hit[2]);
        }
        appendSample(impact);
      }
      appendSample(pending);
    }
    if (pending.axis)
      beforeAxis = latest;
    else
      beforeAxis = {};
    latest = std::move(pending);
    if (!review.isEmpty())
      return;
    if (latest.serial && refresh.isValid() && refresh.elapsed() < 32)
      return;
    refresh.start();
    if (live->isChecked())
      scene = latest;
    render();
  }
  void updateHistory() {
    QSignalBlocker lock(number);
    const auto &samples = timeline();
    number->setRange(samples.isEmpty() ? 0 : samples.first().serial,
                     samples.isEmpty() ? 0 : samples.last().serial);
    number->setValue(scene.serial ? scene.serial : number->maximum());
    stamp->setText(loc("Frame") + " " +
                   (scene.serial || samples.isEmpty()
                        ? scene.stamp()
                        : samples.last().stamp()));
    play->setEnabled(!samples.isEmpty());
    if (!history->isVisible())
      return;
    if (historyDirty)
      rebuildHistory(samples);
    if (review.isEmpty())
      return;
    const auto matches =
        history->findItems(QString::number(scene.serial), Qt::MatchExactly, 0);
    history->clearSelection();
    for (auto *item : matches)
      item->setSelected(true);
    if (!matches.isEmpty())
      history->scrollToItem(matches.first());
  }
  void rebuildHistory(const QList<Scene> &samples) {
    if (!historyDirty)
      return;
    historyDirty = false;
    history->clear();
    for (auto it = samples.crbegin(); it != samples.crend(); ++it)
      for (const auto &hit : it->hits) {
        new QTreeWidgetItem(
            history,
            {QString::number(it->serial), it->stamp(), hit[2], hit[3], hit[4],
             hit[5], it->fraction ? loc("Interpolated") : loc("Observed"),
             it->source});
        if (history->topLevelItemCount() >= 512)
          return;
      }
  }
  bool mapsDirty = true;
  QLabel *summary = new QLabel;
  QLabel *canvas = new QLabel;
  QComboBox *layers = new QComboBox;
  QTreeWidget *sprites, *maps, *audio;
  bool receiving = false;
  static QString key(const QStringList &row, int column) {
    return row.value(column) + "/" + row.value(column + 1);
  }
  void drawTrails(QPainter &p, const QString &selected) {
    if (!trails->isChecked())
      return;
    QHash<QString, QPointF> previous;
    const auto &samples = timeline();
    double previousFraction = 0;
    int end = scene.serial ? scene.serial : serial;
    for (const auto &sample : samples) {
      if (sample.axis && sample.serial != end)
        continue;
      if (sample.serial > end)
        break;
      if (sample.serial <= end - 48 || sample.size != scene.size)
        continue;
      QHash<QString, QPointF> current;
      for (const auto &r : sample.sprites) {
        const auto &id = r[2];
        if ((!selected.isEmpty() && id != selected) || r[13] != "0" ||
            (layers->currentIndex() > 0 && r[8] != layers->currentText()))
          continue;
        QPointF at(r[6].toInt(), r[7].toInt());
        current.insert(id, at);
        if (!previous.contains(id) || previous.value(id) == at)
          continue;
        QColor tint =
            selected.isEmpty() ? QColor("#78aeff") : QColor("#ffca66");
        tint.setAlpha(240 - 4 * (end - sample.serial));
        QPen pen(tint, 2);
        pen.setCosmetic(true);
        p.setPen(pen);
        double span =
            (sample.fraction ? sample.fraction : 1) - previousFraction;
        QPointF bend(r.value(17).toDouble(), r.value(18).toDouble());
        if (bend.isNull())
          p.drawLine(previous.value(id), at);
        else {
          QPainterPath path(previous.value(id));
          path.quadTo((previous.value(id) + at + bend * span * span) * 0.5, at);
          p.drawPath(path);
        }
        pen.setWidth(4);
        p.setPen(pen);
        p.drawPoint(at);
      }
      previous.swap(current);
      previousFraction = sample.fraction;
    }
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
      drawTrails(p, selected ? selected->text(0) : QString());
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
        if (focus) {
          p.save();
          p.translate(at);
          p.rotate(-row[14].toDouble() / 1000);
          p.drawLine(QPointF(),
                     QPointF(10 * row.value(15).toDouble() / 100, 0));
          p.drawLine(QPointF(),
                     QPointF(0, 10 * row.value(16).toDouble() / 100));
          p.restore();
        }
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
    updateHistory();
    QHash<QTreeWidget *, int> offsets;
    for (auto tree : {sprites, maps, audio})
      offsets.insert(tree, tree->verticalScrollBar()->value());
    auto previous = sprites->currentItem();
    QString pid = previous ? previous->text(0) : QString();
    QSignalBlocker block(sprites), filter(layers);
    auto z = layers->currentText();

    // Preserve the item under the pointer between press and activation.
    // Replacing the entire tree on every frame breaks double-clicks.
    int row = 0;
    QTreeWidgetItem *selected = nullptr;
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
      QStringList cells{r[2], r[3], key(r, 4), r[6], r[7], r[8],
                        scene.contacts.value(r[2]).join(", "), bounds, r[13],
                        QString::number(r[14].toDouble() / 1000), r.value(15) + "%",
                        r.value(16) + "%"};
      auto item = sprites->topLevelItem(row);
      if (item && item->text(0) != r[2]) {
        delete sprites->takeTopLevelItem(row);
        item = nullptr;
      }
      if (!item) {
        item = new QTreeWidgetItem(cells);
        sprites->insertTopLevelItem(row, item);
        item->setData(0, Qt::UserRole + 1, r[2]);
      } else {
        for (int i = 0; i < cells.size(); ++i)
          if (item->text(i) != cells[i])
            item->setText(i, cells[i]);
      }
      item->setData(0, Qt::UserRole + 2, r[3]);
      if (r[2] == pid)
        selected = item;
      ++row;
    }
    while (sprites->topLevelItemCount() > row)
      delete sprites->takeTopLevelItem(row);
    if (sprites->currentItem() != selected)
      sprites->setCurrentItem(selected);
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
  QJsonObject dapOptions() const {
    QJsonObject options;
    if (stopContact->isChecked())
      options["contact"] = QJsonArray{first->value(), second->value()};
    if (isVisible() || stopContact->isChecked()) {
      options["visual"] = true;
      options["continuous"] = continuous->isChecked();
      options["curves"] = continuous->isChecked() && curves->isChecked();
    }
    return options;
  }
  QByteArray options() const {
    QByteArray motion = continuous->isChecked() ? "~^" : "~";
    if (continuous->isChecked() && curves->isChecked())
      motion += "*";
    if (!stopContact->isChecked())
      return isVisible() ? motion : QByteArray();
    return QByteArray("!") + QByteArray::number(first->value()) + "," +
           QByteArray::number(second->value()) + motion;
  }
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
    continuous->setChecked(true);
    continuous->setObjectName("Continuous");
    bar->addWidget(continuous);
    curves->setObjectName("Curves");
    bar->addWidget(curves);
    connect(continuous, &QCheckBox::toggled, curves, &QWidget::setEnabled);
    bar->addStretch();
    for (auto key : {QString("Debug / Continue"), QString("Pause")}) {
      auto button =
          Language::text(new QPushButton, key, key == "Pause" ? " (F6)" : " (F5)");
      button->setObjectName(key);
      button->setAutoDefault(false);
      button->setShortcut(
          QKeySequence(key == "Pause" ? Qt::Key_F6 : Qt::Key_F5));
      bar->addWidget(button);
    }
    auto controls = new QHBoxLayout;
    layout->addLayout(controls);
    live->setChecked(true);
    controls->addWidget(live);
    controls->addWidget(Language::text(new QLabel, "Sample"));
    number->setObjectName("Visual frame");
    number->setKeyboardTracking(false);
    number->setMinimumWidth(85);
    controls->addWidget(number);
    auto advance = Language::text(new QPushButton, "Next frame");
    advance->setObjectName("Next frame");
    advance->setAutoDefault(false);
    controls->addWidget(advance);
    controls->addStretch();
    stopContact->setObjectName("Break on contact");
    controls->addWidget(stopContact);
    for (auto pid : {first, second}) {
      pid->setRange(0, INT_MAX);
      pid->setSpecialValueText(loc("Any PID"));
      pid->setMinimumWidth(94);
      pid->setEnabled(false);
      connect(stopContact, &QCheckBox::toggled, pid, &QWidget::setEnabled);
      controls->addWidget(pid);
    }
    connect(number, &QSpinBox::valueChanged, this, [this](int id) {
      stopReplay();
      inspect(id);
    });
    connect(live, &QCheckBox::toggled, this, [this](bool on) {
      if (on) {
        stopReplay();
        review.clear();
        historyDirty = true;
        scene = latest;
        mapsDirty = true;
        render();
      } else if (!frames.isEmpty())
        inspect(number->value());
    });
    canvas->setObjectName("Trajectory canvas");
    canvas->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    canvas->setMinimumHeight(120);
    layout->addWidget(canvas, 3);
    auto tabs = new QTabWidget;
    tabs->setObjectName("Visual tables");
    auto links = new QToolButton;
    links->setObjectName("Sprite links");
    tabs->setCornerWidget(links);
    layout->addWidget(tabs, 2);
    auto table = [&](QString name, QStringList headers) {
      auto tree = new QTreeWidget;
      tree->setObjectName(name);
      tree->setRootIsDecorated(false);
      tree->setAlternatingRowColors(true);
      auto captions = [tree, headers] {
        QStringList labels;
        for (const auto &key : headers)
          labels << loc(key);
        tree->setHeaderLabels(labels);
      };
      captions();
      tabs->addTab(tree, loc(name));
      Language::onChange(tree, [tree, tabs, name, captions] {
        captions();
        tabs->setTabText(tabs->indexOf(tree), loc(name));
      });
      return tree;
    };
    sprites = table("Sprites", {"PID", "Process", "File/Map", "X",
                                "Y", "Z", "Contact PIDs", "X1, Y1, X2, Y2",
                                "CTYPE", "°", "Scale X", "Scale Y"});
    maps = table("Maps", {"File/Map", "W", "H", "bpp"});
    maps->setIconSize({40, 40});
    audio = table("Audio", {"Channel", "State", "Sample frame",
                            "Gain", "Loops"});
    history = table("Contact history",
                    {"Sample", "Frame", "PID A", "PID B", "X", "Y",
                     "Contact type", "Function"});
    native = table("Native calls",
                   {"Function", "Calls", "ms", "Samples"});
    for (int column : {0, 1, 2, 3, 4, 5, 6})
      history->header()->setSectionResizeMode(column,
                                              QHeaderView::ResizeToContents);
    history->header()->setResizeContentsPrecision(30);
    native->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    history->setSelectionMode(QAbstractItemView::ExtendedSelection);
    auto playback = new QHBoxLayout;
    layout->addLayout(playback);
    playback->addWidget(stamp);
    playback->addStretch();
    trails->setObjectName("Trails");
    trails->setChecked(true);
    playback->addWidget(trails);
    connect(trails, &QCheckBox::toggled, this, [this] { draw(); });
    play->setObjectName("Replay contacts");
    stopReplay();
    Language::onChange(this, [this] {
      setWindowTitle(loc("Visual debugger"));
      play->setText(loc(replay.isActive() ? "Pause" : "Replay contacts"));
      for (auto pid : {first, second})
        pid->setSpecialValueText(loc("Any PID"));
      historyDirty = true;
      render();
    });
    playback->addWidget(play);
    auto rate = new QComboBox;
    for (int hz : {2, 5, 10, 20})
      rate->addItem(QString::number(hz) + " Hz", 1000 / hz);
    rate->setCurrentIndex(1);
    replay.setInterval(16);
    playback->addWidget(rate);
    connect(rate, &QComboBox::currentIndexChanged, this,
            [this, rate] { interval = rate->currentData().toInt(); });
    connect(&replay, &QTimer::timeout, this, [this] { advanceReplay(); });
    connect(play, &QToolButton::clicked, this, [this] {
      if (replay.isActive()) {
        stopReplay();
        return;
      }
      if (frames.isEmpty())
        return;
      if (review.isEmpty())
        review = frames;
      int start = scene.serial;
      if (live->isChecked() || start >= review.last().serial) {
        start = review.first().serial;
        for (const auto &s : std::as_const(review))
          if (!s.hits.isEmpty()) {
            start = qMax(start, s.serial - 4);
            break;
          }
      }
      inspect(start);
      play->setText(loc("Pause"));
      segment.start();
      replay.start();
    });
    connect(tabs, &QTabWidget::currentChanged, this,
            [this] { updateHistory(); });
    connect(history, &QTreeWidget::itemClicked, this,
            [this](QTreeWidgetItem *item, int) {
              stopReplay();
              inspect(item->text(0).toInt());
            });
    connect(layers, &QComboBox::currentIndexChanged, this,
            [this] { render(); });
    connect(sprites, &QTreeWidget::itemPressed, this, [this] { stopReplay(); });
    connect(sprites, &QTreeWidget::itemSelectionChanged, this,
            [this] { draw(); });
  }
  void resizeEvent(QResizeEvent *e) override {
    QDialog::resizeEvent(e);
    draw();
  }
  void showSprites() {
    findChild<QTabWidget *>("Visual tables")->setCurrentIndex(0);
    layers->setCurrentIndex(0);
    render();
  }
  void showEvent(QShowEvent *e) override {
    QDialog::showEvent(e);
#ifdef Q_OS_WASM
    resize(qBound(550, screen()->availableGeometry().width() * 64 / 100, 860),
           475);
    move(10, 55);
    EM_ASM({
      document.documentElement.style.setProperty("--bennu-visual-width",
                                                 "27vw");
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
    stopReplay();
    QDialog::hideEvent(e);
  }
  void reset() {
    mapsDirty = true;
    scene = {};
    latest = {};
    beforeAxis = {};
    stopReplay();
    review.clear();
    serial = 0;
    nativeRows.clear();
    native->clear();
    impacts.clear();
    frames.clear();
    history->clear();
    rows = 0;
    refresh.invalidate();
    live->setChecked(true);
    pending = {};
    receiving = false;
    render();
  }
  bool read(const QStringList &f) {
    const auto t = f.value(1);
    if (t == "VBEGIN" || t == "VFAST") {
      delta = false;
      removed.clear();
      impacts.clear();
      shapes.clear();
      transform.clear();
    }
    if (t == "VNATIVE") {
      if (f.size() == 7) {
        auto *item = nativeRows.value(f[2]);
        if (!item && nativeRows.size() < 1024) {
          item = new QTreeWidgetItem(native);
          nativeRows.insert(f[2], item);
        }
        if (item) {
          item->setText(0, f[3]);
          item->setText(1, f[4]);
          item->setText(2, QString::number(f[5].toDouble() / 1000, 'f', 3));
          item->setText(3, f[6]);
        }
      }
    } else if (t == "VNATIVE_LIMIT") {
      if (!nativeRows.contains("limit"))
        nativeRows.insert("limit",
                          new QTreeWidgetItem(native, {loc("Partial scan")}));
    } else if (t == "VSOURCE") {
      if (receiving)
        pending.source = f.value(2);
    } else if (t == "VTRANS") {
      if (receiving && f.size() == 7)
        transform = f;
    } else if (t == "VSHAPE") {
      if (receiving && f.size() == 14 && f[3].toInt() > 0) {
        double tHit = double(f[2].toInt()) / f[3].toInt();
        if (impacts.contains(tHit) && shapes[tHit].size() < 512)
          shapes[tHit].insert(f[4], f);
      }
    } else if (t == "VSWEEP") {
      if (receiving && f.size() == 8) {
        int k = f[6].toInt(), n = f[7].toInt();
        if (k > 0 && k < n) {
          double fraction = double(k) / n;
          if ((impacts.contains(fraction) || impacts.size() < 32) &&
              impacts[fraction].size() < 512)
            impacts[fraction].append(f);
          else
            pending.limited = true;
        }
      }
    } else if (t == "VDELTA") {
      if (receiving)
        delta = true;
    } else if (t == "VDROP") {
      if (receiving && delta && removed.size() < 512)
        removed.insert(f.value(2));
    } else if (t == "VFAST") {
      pending = {};
      pending.size = latest.size;
      pending.maps = latest.maps;
      receiving = true;
    } else if (t == "VAXIS") {
      if (receiving)
        pending.axis = true;
    } else if (t == "VPOSE") {
      if (receiving) {
        pending.frame = f.value(2).toInt();
        pending.pose = f.value(3).toInt();
      }
    } else if (t == "VFRAME") {
      if (receiving)
        pending.frame = f.value(2).toInt();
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
        acceptScene();
      }
    } else if (t == "VSPR") {
      if (receiving && f.size() == 15 && pending.sprites.size() < 512) {
        auto row = f;
        if (transform.size() == 7 && transform[2] == f[2])
          row.append(transform.mid(3));
        else
          row.append(QStringList{"100", "100", "0", "0"});
        pending.sprites.append(row);
        transform.clear();
      }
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
