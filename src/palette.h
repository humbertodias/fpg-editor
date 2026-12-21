#include "language.h"
#pragma once
#include "paletteio.h"
#include <QtWidgets>

class PaletteDialog : public QDialog {
  QTableWidget grid{16, 16};
  QSpinBox index, red, green, blue;
  QLabel swatch, info;
  bool loading = false;
  void select(int n) {
    loading = true;
    index.setValue(n);
    grid.setCurrentCell(n / 16, n % 16);
    red.setValue(colors[n * 3]);
    green.setValue(colors[n * 3 + 1]);
    blue.setValue(colors[n * 3 + 2]);
    loading = false;
    paintColor(n);
  }
  void paintColor(int n) {
    QColor c(colors[3 * n] * 4, colors[3 * n + 1] * 4, colors[3 * n + 2] * 4);
    grid.item(n / 16, n % 16)->setBackground(c);
    swatch.setStyleSheet("background:" + c.name() + ";border:1px solid #777");
    info.setText(c.name().toUpper() +
                 (n == 0 ? " • " + loc("transparent") : ""));
  }
  void edit() {
    if (loading)
      return;
    int n = index.value();
    colors[3 * n] = red.value();
    colors[3 * n + 1] = green.value();
    colors[3 * n + 2] = blue.value();
    paintColor(n);
  }

  QComboBox format;
  void load(bool extract) {
    auto filter =
        extract
            ? loc("Images") +
                  " (*.png *.bmp *.jpg *.jpeg *.gif *.ico *.pcx *.fpg *.map "
                  "*.PNG *.BMP *.JPG *.JPEG *.GIF *.ICO *.PCX *.FPG *.MAP)"
            : QString("PAL (*.pal *.PAL)");
    QFileDialog::getOpenFileContent(
        filter,
        [self = QPointer<PaletteDialog>(this),
         extract](const QString &path, const QByteArray &data) {
          if (!self || path.isEmpty())
            return;
          auto rgb = extract ? Pal::extract(data) : Pal::read(data);
          if (rgb.empty()) {
            auto error = new QMessageBox(
                QMessageBox::Warning, self->windowTitle(),
                loc("Invalid palette or image."), QMessageBox::Ok, self);
            error->setAttribute(Qt::WA_DeleteOnClose);
            error->open();
            return;
          }
          self->colors = std::move(rgb);
          for (int i = 0; i < 256; ++i)
            self->paintColor(i);
          self->select(self->index.value());
        },
        this);
  }

public:
  QCheckBox remap;
  Bytes colors;
  PaletteDialog(Bytes rgb, QWidget *parent)
      : QDialog(parent), colors(std::move(rgb)) {
    setWindowTitle(loc("Palette editor • 8 bits"));
    setWindowModality(Qt::WindowModal);
    setAttribute(Qt::WA_DeleteOnClose);
    auto layout = new QGridLayout(this);
    grid.verticalHeader()->hide();
    grid.horizontalHeader()->hide();
    for (auto h : {grid.horizontalHeader(), grid.verticalHeader()}) {
      h->setMinimumSectionSize(18);
      h->setDefaultSectionSize(22);
      h->setSectionResizeMode(QHeaderView::Fixed);
    }
    grid.setFixedSize(356, 356);
    grid.setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid.setSelectionMode(QAbstractItemView::NoSelection);
    grid.setShowGrid(false);
    grid.setFocusPolicy(Qt::NoFocus);
    layout->addWidget(&grid, 0, 0, 8, 1);
    auto side = new QVBoxLayout;
    layout->addLayout(side, 0, 1, 8, 1);
    index.setRange(0, 255);
    index.setPrefix(loc("Index") + " ");
    side->addWidget(&index);
    swatch.setFixedSize(164, 66);
    side->addWidget(&swatch);
    side->addWidget(&info);
    side->addWidget(new QLabel(loc("RGB • 0 to 63")));
    red.setPrefix("R  ");
    green.setPrefix("G  ");
    blue.setPrefix("B  ");
    for (auto spin : {&red, &green, &blue}) {
      spin->setRange(0, 63);
      side->addWidget(spin);
      connect(spin, &QSpinBox::valueChanged, this, [this] { edit(); });
    }
    side->addStretch();
    auto buttons = new QDialogButtonBox;
    buttons->addButton(loc("Apply"), QDialogButtonBox::AcceptRole);
    buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
    auto tools = new QHBoxLayout;
    auto openPal = new QPushButton(loc("Import PAL"));
    auto image = new QPushButton(loc("Extract from image"));
    auto savePal = new QPushButton(loc("Export PAL"));
    for (auto button : {openPal, image, savePal})
      button->setAutoDefault(false);
    tools->addWidget(openPal);
    tools->addWidget(image);
    format.addItems({"DIV2", "JASC", "MS (Lazarus)"});
    tools->addWidget(&format);
    tools->addWidget(savePal);
    layout->addLayout(tools, 8, 0, 1, 2);
    connect(openPal, &QPushButton::clicked, this, [this] { load(false); });
    connect(image, &QPushButton::clicked, this, [this] { load(true); });
    connect(savePal, &QPushButton::clicked, this, [this] {
      auto bytes =
          Pal::encode(colors, static_cast<Pal::Format>(format.currentIndex()));
      QFileDialog::saveFileContent(bytes, "palette.pal", this);
    });
    remap.setText(loc("Remap pixels to nearest colors"));
    layout->addWidget(&remap, 9, 0);
    layout->addWidget(buttons, 9, 1);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    for (int n = 0; n < 256; ++n) {
      grid.setItem(n / 16, n % 16, new QTableWidgetItem);
      paintColor(n);
    }
    connect(&grid, &QTableWidget::cellClicked, this,
            [this](int r, int c) { select(16 * r + c); });
    connect(&index, &QSpinBox::valueChanged, this, [this](int n) {
      if (!loading)
        select(n);
    });
    select(1);
  }
};
