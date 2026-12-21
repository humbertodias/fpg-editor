#include "animation.h"
#include "imagetransfer.h"
#include "language.h"

namespace Animation {
QSize Grid::size() const {
  if (count < 1 || count > 999 || columns < 1 || columns > 999 || width < 1 ||
      height < 1 || width > 8192 || height > 8192 || gap < 0 || gap > 8192 ||
      margin < 0 || margin > 8192)
    return {};
  int rows = (count + columns - 1) / columns;
  int w = 2 * margin + columns * width + (columns - 1) * gap;
  int h = 2 * margin + rows * height + (rows - 1) * gap;
  if (w > 8192 || h > 8192 || w * h > 16777216)
    return {};
  return {w, h};
}
bool Grid::fits(QSize image) const {
  auto needed = size();
  return needed.isValid() && needed.width() <= image.width() &&
         needed.height() <= image.height();
}
QRect Grid::cell(int i) const {
  return {margin + (i % columns) * (width + gap),
          margin + (i / columns) * (height + gap), width, height};
}
QString codes(const Archive &doc, const QList<int> &rows) {
  QStringList result;
  for (int row : rows)
    result << QString::number(doc.sprites()[row].code);
  return result.join(", ");
}
QList<int> parse(const Archive &doc, QString text) {
  QHash<uint32_t, int> lookup;
  for (int i = 0; i < int(doc.sprites().size()); ++i)
    lookup.insert(doc.sprites()[i].code, i);
  QList<int> rows;
  for (auto token : text.split(',')) {
    bool ok;
    auto code = token.trimmed().toUInt(&ok);
    if (!ok || !lookup.contains(code) || rows.size() >= 999)
      return {};
    rows << lookup.value(code);
  }
  return rows;
}
static QImage sprite(const Archive &doc, int row) {
  auto s = doc.sprites()[row];
  auto pixels = doc.rgba(row);
  return QImage(pixels.data(), s.width, s.height, QImage::Format_RGBA8888)
      .copy();
}
static constexpr auto key = "FPG-Animation";
QImage sheet(const Archive &doc, const Playback &play, Grid g) {
  if (play.rows.isEmpty() || play.rows.size() > 999)
    return {};
  g.count = play.rows.size();
  g.width = g.height = 0;
  for (int row : play.rows) {
    if (row < 0 || size_t(row) >= doc.sprites().size())
      return {};
    auto s = doc.sprites()[row];
    g.width = qMax(g.width, int(s.width));
    g.height = qMax(g.height, int(s.height));
  }
  if (!g.size().isValid())
    return {};
  QImage out(g.size(), QImage::Format_RGBA8888);
  if (out.isNull())
    return {};
  out.fill(Qt::transparent);
  for (int i = 0; i < g.count; ++i) {
    auto img = sprite(doc, play.rows[i]);
    if (img.isNull())
      return {};
    auto rect = g.cell(i);
    int x = rect.x() + (g.width - img.width()) / 2,
        y = rect.y() + (g.height - img.height()) / 2;
    for (int j = 0; j < img.height(); ++j)
      std::copy_n(img.constScanLine(j), img.width() * 4,
                  out.scanLine(y + j) + 4 * x);
  }
  QJsonArray values{g.width,  g.height, g.columns, g.count,
                    g.margin, g.gap,    play.ms,   int(play.loop)};
  out.setText(key, QString::fromUtf8(
                       QJsonDocument(values).toJson(QJsonDocument::Compact)));
  return out;
}
Grid detect(const QImage &image, Playback &play) {
  // External sheets may have no metadata or may have been resized.
  auto a = QJsonDocument::fromJson(image.text(key).toUtf8()).array();
  if (a.size() == 8) {
    Grid g{a[0].toInt(), a[1].toInt(),   a[2].toInt(),
           a[3].toInt(), a[4].toInt(-1), a[5].toInt(-1)};
    int ms = a[6].toInt(), loop = a[7].toInt(-1);
    if (g.size() == image.size() && ms >= 1 && ms <= 60000 &&
        (loop == 0 || loop == 1)) {
      play.ms = ms;
      play.loop = loop;
      return g;
    }
  }
  return {image.width(), image.height()};
}
bool split(Archive &doc, const QImage &img, Grid grid, QString name) {
  if (!doc.bits() || !grid.fits(img.size()) ||
      doc.sprites().size() + grid.count > 999)
    return false;
  auto bytes = 64 + ((grid.width * doc.bits() + 7) / 8) * grid.height;
  if (size_t(bytes) > (Archive::maxBytes - doc.data().size()) / grid.count)
    return false;
  Archive next = doc;
  for (int i = 0; i < grid.count; ++i) {
    auto path =
        QString("%1_%2.png").arg(name.left(26)).arg(i + 1, 3, 10, QChar('0'));
    if (!Images::append(next, path, img.copy(grid.cell(i))))
      return false;
  }
  doc = std::move(next);
  return true;
}

static QSpinBox *spin(int min, int max, int value) {
  auto box = new QSpinBox;
  box->setRange(min, max);
  box->setValue(value);
  return box;
}
static QPushButton *button(QString key) {
  auto b = new QPushButton(loc(key));
  b->setAutoDefault(false);
  return b;
}
struct LayoutFields {
  QSpinBox *columns, *margin, *gap;
  LayoutFields(QFormLayout *form, Grid g) {
    columns = spin(1, 999, g.columns);
    margin = spin(0, 8192, g.margin);
    gap = spin(0, 8192, g.gap);
    form->addRow(loc("Columns"), columns);
    form->addRow(loc("Margin"), margin);
    form->addRow(loc("Spacing"), gap);
  }
  Grid grid() const {
    return {1, 1, columns->value(), 1, margin->value(), gap->value()};
  }
};

class Player : public QDialog {
  const Archive &doc;
  Playback state;
  QTimer timer;
  QLabel preview, caption;
  QSlider slider{Qt::Horizontal};
  QPushButton *play = button("Play");
  QCheckBox loop{loc("Loop")}, stretch{loc("Fit to window")};
  QLineEdit sequence;
  QSpinBox *ms;
  QDoubleSpinBox *fps;
  void pause() {
    timer.stop();
    play->setText(loc("Play"));
  }
  void showFrame() {
    if (state.rows.isEmpty())
      return;
    int i = slider.value(), row = state.rows[i];
    auto image = sprite(doc, row);
    if (stretch.isChecked() || image.width() > 320 || image.height() > 240)
      image =
          image.scaled(320, 240, Qt::KeepAspectRatio, Qt::FastTransformation);
    preview.setPixmap(QPixmap::fromImage(image));
    caption.setText(loc("Frame %1 of %2 • Code %3 • %4")
                        .arg(i + 1)
                        .arg(state.rows.size())
                        .arg(doc.sprites()[row].code)
                        .arg(QString::fromLatin1(doc.name(row))));
  }
  void step(int delta) {
    int next = slider.value() + delta;
    if (next < 0 || next >= state.rows.size()) {
      if (!loop.isChecked()) {
        pause();
        return;
      }
      next = next < 0 ? state.rows.size() - 1 : 0;
    }
    slider.setValue(next);
  }

public:
  Player(QWidget *parent, const Archive &archive, Playback initial,
         std::function<void(Playback)> apply)
      : QDialog(parent), doc(archive), state(initial) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(loc("Animation editor"));
    auto root = new QVBoxLayout(this);
    auto panes = new QHBoxLayout;
    root->addLayout(panes);
    auto left = new QVBoxLayout;
    panes->addLayout(left);
    preview.setFixedSize(320, 240);
    preview.setAlignment(Qt::AlignCenter);
    caption.setTextFormat(Qt::PlainText);
    caption.setFixedWidth(320);
    caption.setWordWrap(true);
    left->addWidget(&preview);
    left->addWidget(&caption);
    left->addWidget(&slider);
    auto controls = new QHBoxLayout;
    left->addLayout(controls);
    auto previous = button("Previous"), next = button("Next"),
         stop = button("Stop");
    for (auto b : {previous, play, stop, next})
      controls->addWidget(b);
    auto form = new QFormLayout;
    panes->addLayout(form);
    ms = spin(1, 60000, state.ms);
    ms->setSuffix(" ms");
    fps = new QDoubleSpinBox;
    fps->setKeyboardTracking(false);
    fps->setDecimals(3);
    fps->setRange(0.017, 1000);
    fps->setValue(1000.0 / state.ms);
    fps->setSuffix(" fps");
    form->addRow(loc("Frame time"), ms);
    form->addRow("FPS", fps);
    loop.setChecked(state.loop);
    stretch.setChecked(true);
    form->addRow(&loop);
    form->addRow(&stretch);
    auto group = new QGroupBox(loc("Export spritesheet"));
    auto fields = new QFormLayout(group);
    LayoutFields layout(fields,
                        {1, 1, qCeil(qSqrt(double(state.rows.size())))});
    auto save = button("Export PNG");
    fields->addRow(save);
    form->addRow(group);
    root->addWidget(
        new QLabel(loc("Frame codes in playback order (comma-separated)")));
    sequence.setMaxLength(12000);
    auto line = new QHBoxLayout;
    root->addLayout(line);
    line->addWidget(&sequence);
    auto reverse = button("Reverse"), reset = button("Reset");
    line->addWidget(reverse);
    line->addWidget(reset);
    auto buttons = new QDialogButtonBox;
    auto ok = buttons->addButton(loc("Apply"), QDialogButtonBox::AcceptRole);
    buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, apply] {
      pause();
      apply(state);
      accept();
    });
    connect(&sequence, &QLineEdit::textChanged, this, [=](QString text) {
      pause();
      state.rows = parse(doc, text);
      bool valid = !state.rows.isEmpty();
      for (auto b : {previous, play, stop, next, save, ok, reverse})
        b->setEnabled(valid);
      slider.setEnabled(valid);
      if (!valid) {
        caption.setText(loc("Enter valid image codes."));
        preview.clear();
        return;
      }
      slider.setRange(0, state.rows.size() - 1);
      slider.setValue(0);
      showFrame();
    });
    connect(reverse, &QPushButton::clicked, this, [this] {
      auto rows = state.rows;
      std::reverse(rows.begin(), rows.end());
      sequence.setText(codes(doc, rows));
    });
    connect(reset, &QPushButton::clicked, this,
            [this, initial] { sequence.setText(codes(doc, initial.rows)); });
    connect(&loop, &QCheckBox::toggled, this,
            [this](bool enabled) { state.loop = enabled; });
    connect(&stretch, &QCheckBox::toggled, this, [this] { showFrame(); });
    connect(&slider, &QSlider::valueChanged, this, [this] { showFrame(); });
    connect(&slider, &QSlider::sliderPressed, this, [this] { pause(); });
    connect(previous, &QPushButton::clicked, this, [this] {
      pause();
      step(-1);
    });
    connect(next, &QPushButton::clicked, this, [this] {
      pause();
      step(1);
    });
    connect(stop, &QPushButton::clicked, this, [this] {
      pause();
      slider.setValue(0);
    });
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer, &QTimer::timeout, this, [this] { step(1); });
    connect(play, &QPushButton::clicked, this, [this] {
      if (timer.isActive())
        return pause();
      if (slider.value() == slider.maximum())
        slider.setValue(0);
      timer.start(state.ms);
      play->setText(loc("Pause"));
    });
    connect(ms, &QSpinBox::valueChanged, this, [this](int value) {
      state.ms = value;
      timer.setInterval(value);
      QSignalBlocker guard(fps);
      fps->setValue(1000.0 / value);
    });
    connect(fps, &QDoubleSpinBox::valueChanged, this,
            [this](double value) { ms->setValue(qRound(1000.0 / value)); });
    connect(save, &QPushButton::clicked, this, [this, layout] {
      pause();
      auto image = sheet(doc, state, layout.grid());
      QBuffer data;
      data.open(QIODevice::WriteOnly);
      if (image.isNull() || !image.save(&data, "PNG") ||
          data.size() > Archive::maxBytes) {
        caption.setText(loc("Sheet too large. Adjust the grid."));
        return;
      }
      QFileDialog::saveFileContent(data.data(), "spritesheet.png", this);
    });
    sequence.setText(codes(doc, state.rows));
  }
};
void edit(QWidget *parent, const Archive &doc, Playback play,
          std::function<void(Playback)> apply) {
  (new Player(parent, doc, play, apply))->open();
}
void importSheet(QWidget *parent, Archive &doc,
                 std::function<void(Bytes, Playback)> imported) {
  QFileDialog::getOpenFileContent(
      loc("Images") +
          " (*.png *.bmp *.jpg *.jpeg *.gif *.PNG *.BMP *.JPG *.JPEG *.GIF)",
      [owner = QPointer<QWidget>(parent), &doc,
       imported](const QString &path, const QByteArray &bytes) {
        if (!owner || path.isEmpty())
          return;
        auto image = Images::decode(bytes);
        if (image.isNull()) {
          auto message = new QMessageBox(
              QMessageBox::Warning, loc("Import spritesheet"),
              loc("Image import failed."), QMessageBox::Ok, owner);
          message->setAttribute(Qt::WA_DeleteOnClose);
          message->open();
          return;
        }
        Playback play;
        auto g = detect(image, play);
        auto dialog = new QDialog(owner);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(loc("Import spritesheet"));
        auto root = new QVBoxLayout(dialog);
        auto preview = new QLabel;
        preview->setAlignment(Qt::AlignCenter);
        auto base =
            QPixmap::fromImage(image.scaled(350, 200, Qt::KeepAspectRatio));
        root->addWidget(preview);
        root->addWidget(new QLabel(
            QString("%1 × %2 px").arg(image.width()).arg(image.height())));
        auto form = new QFormLayout;
        root->addLayout(form);
        auto w = spin(1, image.width(), g.width),
             h = spin(1, image.height(), g.height),
             count = spin(1, 999, g.count);
        form->addRow(loc("Width"), w);
        form->addRow(loc("Height"), h);
        LayoutFields layout(form, g);
        form->addRow(loc("Frames"), count);
        auto error = new QLabel;
        root->addWidget(error);
        auto buttons = new QDialogButtonBox;
        auto ok =
            buttons->addButton(loc("Apply"), QDialogButtonBox::AcceptRole);
        buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
        root->addWidget(buttons);
        auto grid = [=] {
          Grid grid = layout.grid();
          grid.width = w->value();
          grid.height = h->value();
          grid.count = count->value();
          return grid;
        };
        auto update = [=, &doc] {
          auto cfg = grid();
          bool valid =
              cfg.fits(image.size()) && doc.sprites().size() + cfg.count <= 999;
          ok->setEnabled(valid);
          error->setText(valid ? QString()
                               : loc("Check grid and frame limits."));
          auto pix = base;
          if (valid) {
            QPainter p(&pix);
            p.scale(double(pix.width()) / image.width(),
                    double(pix.height()) / image.height());
            p.setPen(QPen(Qt::cyan, 0));
            for (int i = 0; i < cfg.count; ++i)
              p.drawRect(QRectF(cfg.cell(i)));
          }
          preview->setPixmap(pix);
        };
        for (auto box :
             {w, h, layout.columns, layout.margin, layout.gap, count})
          QObject::connect(box, &QSpinBox::valueChanged, dialog, [=](int) {
            auto cfg = grid();
            if (box != count) {
              int across = (image.width() - 2 * cfg.margin + cfg.gap) /
                           (cfg.width + cfg.gap);
              int down = (image.height() - 2 * cfg.margin + cfg.gap) /
                         (cfg.height + cfg.gap);
              QSignalBlocker block(layout.columns), frames(count);
              if (box != layout.columns)
                layout.columns->setValue(across);
              count->setValue(layout.columns->value() * down);
            }
            update();
          });
        update();
        QObject::connect(buttons, &QDialogButtonBox::rejected, dialog,
                         &QDialog::reject);
        QObject::connect(
            buttons, &QDialogButtonBox::accepted, dialog, [=, &doc]() mutable {
              int start = doc.sprites().size();
              auto before = doc.data();
              if (!split(doc, image, grid(),
                         QFileInfo(path).completeBaseName())) {
                error->setText(loc("Check grid and frame limits."));
                return;
              }
              for (int i = start; i < int(doc.sprites().size()); ++i)
                play.rows << i;
              imported(std::move(before), play);
              dialog->accept();
            });
        dialog->open();
      },
      parent);
}
} // namespace Animation
