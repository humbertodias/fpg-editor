#pragma once
#include "projectasset.h"
#include "language.h"
#include <QtWidgets>

// All edits stay private until Apply. The original image is never resampled.
class MapCanvas : public QWidget {
public:
  enum Tool {
    Pencil,
    Eraser,
    Line,
    Triangle,
    Rectangle,
    Ellipse,
    Picker,
    Fill
  };
  QImage pixels;
  QColor color = Qt::red;
  Tool tool = Pencil;
  int zoom = 1, thickness = 1;
  bool filled = false;
  std::function<void(QColor)> picked;
  std::function<void(QPoint)> moved;
  std::function<void()> changed;
  QList<QImage> past, future;
  explicit MapCanvas(QImage image) : pixels(std::move(image)) {
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
  }
  void scale(int factor) {
    zoom = factor;
    setFixedSize(pixels.size() * zoom);
    update();
  }
  void history(bool redo) {
    auto &from = redo ? future : past;
    auto &to = redo ? past : future;
    if (from.isEmpty() || drawing)
      return;
    to.append(pixels);
    pixels = from.takeLast();
    changed();
    update();
  }

private:
  bool drawing = false;
  QPoint origin, last;
  QImage before;
  QPoint position(QMouseEvent *event) const {
    auto p = event->position();
    return {qBound(0, int(p.x() / zoom), pixels.width() - 1),
            qBound(0, int(p.y() / zoom), pixels.height() - 1)};
  }
  void paintEvent(QPaintEvent *event) override {
    QPainter p(this);
    const QRect area = event->rect();
    p.fillRect(area, QColor("#eeeeee"));
    for (int y = area.top() / 10; y <= area.bottom() / 10; ++y)
      for (int x = area.left() / 10; x <= area.right() / 10; ++x)
        if ((x + y) % 2)
          p.fillRect(x * 10, y * 10, 10, 10, QColor("#cccccc"));
    p.drawImage(rect(), pixels);
    if (zoom >= 12) {
      p.setPen(QColor(90, 90, 90, 55));
      for (int x = area.left() / zoom * zoom; x <= area.right(); x += zoom)
        p.drawLine(x, area.top(), x, area.bottom());
      for (int y = area.top() / zoom * zoom; y <= area.bottom(); y += zoom)
        p.drawLine(area.left(), y, area.right(), y);
    }
  }
  void flood(QPoint start) {
    auto old = pixels.pixel(start);
    auto replacement = color.rgba();
    if (old == replacement)
      return;
    // Expand complete horizontal spans to avoid recursion on large maps.
    QList<QPoint> pending{start};
    while (!pending.isEmpty()) {
      auto seed = pending.takeLast();
      if (pixels.pixel(seed) != old)
        continue;
      int y = seed.y(), left = seed.x(), right = left;
      while (left > 0 && pixels.pixel(left - 1, y) == old)
        --left;
      while (right + 1 < pixels.width() && pixels.pixel(right + 1, y) == old)
        ++right;
      for (int x = left; x <= right; ++x)
        pixels.setPixel(x, y, replacement);
      for (int row : {y - 1, y + 1}) {
        if (row < 0 || row >= pixels.height())
          continue;
        bool span = false;
        for (int x = left; x <= right; ++x) {
          bool match = pixels.pixel(x, row) == old;
          if (match && !span)
            pending.append({x, row});
          span = match;
        }
      }
    }
  }
  void stroke(QPoint end) {
    if (tool == Fill || tool == Picker)
      return;
    if (tool != Pencil && tool != Eraser)
      pixels = before;
    // Rasterize coverage separately. Painting a translucent brush directly
    // would round its RGB channels through Qt's premultiplied representation.
    auto start = tool == Pencil || tool == Eraser ? last : origin;
    int pad = 2 * thickness + 1;
    QRect dirty = QRect(start, end)
                      .normalized()
                      .adjusted(-pad, -pad, pad, pad)
                      .intersected(pixels.rect());
    QImage mask(dirty.size(), QImage::Format_Alpha8);
    mask.fill(0);
    QPainter p(&mask);
    p.translate(-dirty.topLeft());
    p.setPen(QPen(Qt::white, thickness, Qt::SolidLine, Qt::SquareCap,
                  Qt::MiterJoin));
    if (filled)
      p.setBrush(Qt::white);
    QRect bounds = QRect(origin, end).normalized();
    if (tool == Pencil || tool == Eraser) {
      if (last == end)
        p.drawPoint(end);
      else
        p.drawLine(last, end);
    } else if (tool == Line)
      p.drawLine(origin, end);
    else if (tool == Triangle)
      p.drawPolygon(QPolygon({QPoint(bounds.center().x(), bounds.top()),
                              bounds.bottomLeft(), bounds.bottomRight()}));
    else if (tool == Rectangle)
      p.drawRect(bounds.adjusted(0, 0, -1, -1));
    else if (tool == Ellipse)
      p.drawEllipse(bounds.adjusted(0, 0, -1, -1));
    p.end();
    auto ink = tool == Eraser ? qRgba(0, 0, 0, 0) : color.rgba();
    for (int y = 0; y < mask.height(); ++y) {
      auto line = mask.constScanLine(y);
      for (int x = 0; x < mask.width(); ++x)
        if (line[x])
          pixels.setPixel(dirty.left() + x, dirty.top() + y, ink);
    }
    last = end;
    update();
  }
  void mousePressEvent(QMouseEvent *event) override {
    origin = last = position(event);
    if (tool == Picker || event->button() == Qt::RightButton) {
      picked(pixels.pixelColor(origin));
      return;
    }
    if (event->button() != Qt::LeftButton)
      return;
    drawing = true;
    before = pixels;
    if (tool == Fill) {
      flood(origin);
      update();
    } else
      stroke(origin);
  }
  void mouseMoveEvent(QMouseEvent *event) override {
    auto at = position(event);
    moved(at);
    if (drawing && at != last)
      stroke(at);
  }
  void mouseReleaseEvent(QMouseEvent *event) override {
    if (!drawing || event->button() != Qt::LeftButton)
      return;
    if (position(event) != last)
      stroke(position(event));
    drawing = false;
    if (before != pixels) {
      future.clear();
      past.append(before);
      while (past.size() > 50 ||
             (past.size() > 1 &&
              past.size() * pixels.sizeInBytes() > 64 * 1024 * 1024))
        past.removeFirst();
      changed();
    }
    before = QImage();
  }
};

class MapEditor : public QDialog {
  MapCanvas *canvas;

public:
  std::function<void()> projectChanged;
  QImage resultImage() const { return canvas->pixels; }
  MapEditor(const QImage &image, int bits, QWidget *parent,
            AssetTab *tab = nullptr)
      : QDialog(parent) {
    Language::title(this, "MAP editor", QString(" • %1 × %2 • %3 bits")
                                           .arg(image.width())
                                           .arg(image.height())
                                           .arg(bits));
    setAttribute(Qt::WA_DeleteOnClose);
    auto root = new QVBoxLayout(this);
    auto bar = new QHBoxLayout;
    root->addLayout(bar);
    auto tools = new QComboBox;
    for (auto key : {"Pencil", "Eraser", "Line", "Triangle", "Rectangle",
                     "Ellipse", "Color picker", "Flood fill"}) {
      int index = tools->count();
      tools->addItem(loc(key));
      Language::onChange(tools, [tools, index, key] {
        tools->setItemText(index, loc(key));
      });
    }
    auto width = new QSpinBox;
    width->setRange(1, 64);
    width->setSuffix(" px");
    auto fill = Language::text(new QCheckBox, "Filled");
    auto undo = Language::text(new QPushButton, "Undo"),
         redo = Language::text(new QPushButton, "Redo");
    undo->setShortcut(QKeySequence::Undo);
    redo->setShortcut(QKeySequence::Redo);
    auto zoom = new QComboBox;
    for (auto factor : {1, 2, 4, 8, 12, 16, 24, 32})
      zoom->addItem(QString::number(factor) + "×", factor);
    for (auto w : QList<QWidget *>{tools, width, fill, undo, redo, zoom})
      bar->addWidget(w);
    auto area = new QScrollArea;
    area->setAlignment(Qt::AlignCenter);
    canvas = new MapCanvas(image);
    area->setWidget(canvas);
    root->addWidget(area, 1);
    auto controls = new QHBoxLayout;
    root->addLayout(controls);
    auto swatch = new QLabel;
    swatch->setFixedSize(38, 26);
    controls->addWidget(swatch);
    QList<QSpinBox *> channels;
    for (auto key : {"R ", "G ", "B ", "A "}) {
      auto spin = new QSpinBox;
      spin->setRange(0, 255);
      spin->setPrefix(key);
      controls->addWidget(spin);
      channels.append(spin);
    }
    auto position = new QLabel("X 0   Y 0");
    controls->addWidget(position);
    auto buttons = new QDialogButtonBox;
    auto key = tab ? (tab->loose ? "Save" : "Save to project") : "Apply";
    Language::text(buttons->addButton(QString(), QDialogButtonBox::AcceptRole), key);
    if (!tab)
      Language::text(buttons->addButton(QString(), QDialogButtonBox::RejectRole), "Cancel");
    root->addWidget(buttons);
    if (tab) {
      auto gzip = Language::text(new QCheckBox, "Save with gzip");
      gzip->setChecked(tab->gzip);
      bar->addWidget(gzip);
      connect(gzip, &QCheckBox::toggled, this, [tab](bool checked) {
        tab->gzip = checked;
        tab->changed();
      });
      setAttribute(Qt::WA_DeleteOnClose, false);
      setWindowFlags(Qt::Widget);
      connect(buttons, &QDialogButtonBox::accepted, this,
              [tab] { tab->onSave(); });
    } else
      connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    for (auto spin : channels)
      connect(spin, &QSpinBox::valueChanged, this, [this, channels, swatch] {
        canvas->color = QColor(channels[0]->value(), channels[1]->value(),
                               channels[2]->value(), channels[3]->value());
        swatch->setStyleSheet("border:1px solid gray;background:" +
                              canvas->color.name(QColor::HexArgb));
      });
    canvas->picked = [channels](QColor c) {
      channels[0]->setValue(c.red());
      channels[1]->setValue(c.green());
      channels[2]->setValue(c.blue());
      channels[3]->setValue(c.alpha());
    };
    canvas->picked(bits == 1 ? Qt::white : Qt::red);
    canvas->moved = [position](QPoint p) {
      position->setText(QString("X %1   Y %2").arg(p.x()).arg(p.y()));
    };
    canvas->changed = [this, undo, redo] {
      if (projectChanged) projectChanged();
      undo->setEnabled(!canvas->past.empty());
      redo->setEnabled(!canvas->future.empty());
    };
    canvas->changed();
    connect(undo, &QPushButton::clicked, this,
            [this] { canvas->history(false); });
    connect(redo, &QPushButton::clicked, this,
            [this] { canvas->history(true); });
    connect(width, &QSpinBox::valueChanged, this,
            [this](int v) { canvas->thickness = v; });
    connect(tools, &QComboBox::currentIndexChanged, this,
            [this](int v) { canvas->tool = MapCanvas::Tool(v); });
    connect(fill, &QCheckBox::toggled, this,
            [this](bool on) { canvas->filled = on; });
    connect(zoom, &QComboBox::currentIndexChanged, this,
            [this, zoom] { canvas->scale(zoom->currentData().toInt()); });
    canvas->scale(1);
    for (int i = zoom->count() - 1; i >= 0; --i)
      if (zoom->itemData(i).toInt() * qMax(image.width(), image.height()) <=
          410) {
        zoom->setCurrentIndex(i);
        break;
      }
    resize(760, 590);
  }
};
