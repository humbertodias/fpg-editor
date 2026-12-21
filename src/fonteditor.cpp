#include "assetbytes.h"
#include "fonteditor.h"
#include "bitmapfont.h"
#include "language.h"
#include "mapeditor.h"
#include <deque>

namespace {
QString characters(uint32_t charset) {
  QString chars;
  for (int n = 0; n < (charset == 1 ? 128 : 256); ++n)
    chars.append(QChar(n));
  if (charset == 1)
    chars += QStringLiteral(
        "ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜø£Ø×ƒáíóúñÑªº¿®¬½¼¡«»░▒▓│┤ÁÂÀ©╣║╗╝¢¥┐└┴┬├─┼"
        "ãÃ╚╔╩╦╠═╬¤ðÐÊËÈıÍÎÏ┘┌█▄¦Ì▀ÓßÔÒõÕµþÞÚÛÙýÝ¯´­±‗¾¶§÷¸°¨·¹³²■ ");
  return chars;
}
QImage glyphImage(const Glyph &g) {
  if (!g.bitmap)
    return {};
  auto rgba = g.rgba();
  return QImage(rgba.data(), g.width, g.height, QImage::Format_RGBA8888).copy();
}
void download(const Bytes &bytes, QString name, QWidget *owner) {
  QFileDialog::saveFileContent(
      QByteArray(reinterpret_cast<const char *>(bytes.data()), bytes.size()),
      name, owner);
}
void png(QImage img, const QString &name, QWidget *owner) {
  QBuffer buffer;
  buffer.open(QIODevice::WriteOnly);
  if (img.save(&buffer, "PNG"))
    QFileDialog::saveFileContent(buffer.data(), name + ".png", owner);
}
class FontEditor final : public QDialog {
  BitmapFont font;
  QString filename, chars;
  int slot = 65;
  QTableWidget *grid = new QTableWidget(16, 16);
  QLineEdit *sample = new QLineEdit;
  QLabel *glyphView = new QLabel, *preview = new QLabel, *message = new QLabel,
         *caption = new QLabel;
  QCheckBox *gzip = Language::text(new QCheckBox, "Save with gzip");
  QComboBox *charset = new QComboBox, *format = new QComboBox;
  QSpinBox *code = new QSpinBox, *w = new QSpinBox, *h = new QSpinBox;
  std::array<QSpinBox *, 4> metrics;
  QPushButton *undo = Language::text(new QPushButton, "Undo"),
              *redo = Language::text(new QPushButton, "Redo"),
              *erase = Language::text(new QPushButton, "Delete"),
              *exportPng = Language::text(new QPushButton, "Export PNG");
  QImage rendered;
  struct State {
    int index;
    Glyph glyph;
    uint32_t charset;
  };
  std::deque<State> past, future;
  AssetTab *asset = nullptr;
  bool modified = false, discard = false;
  State state() const { return {slot, font.glyphs[slot], font.charset}; }
  void remember(State old) {
    past.push_back(std::move(old));
    future.clear();
    modified = true;
    if (asset) asset->changed();
    size_t budget = 0;
    for (const auto &s : past)
      budget += size_t(s.glyph.width) * s.glyph.height;
    while (past.size() > 50 ||
           (past.size() > 1 && budget > BitmapFont::maxPixels)) {
      budget -= size_t(past.front().glyph.width) * past.front().glyph.height;
      past.pop_front();
    }
  }
  void history(bool forward) {
    auto &from = forward ? future : past;
    auto &to = forward ? past : future;
    if (from.empty())
      return;
    State s = from.back();
    from.pop_back();
    to.push_back({s.index, font.glyphs[s.index], font.charset});
    font.glyphs[s.index] = std::move(s.glyph);
    font.charset = s.charset;
    if (asset) asset->changed();
    updateCharset();
    cell(s.index);
    select(s.index);
  }
  void updateCharset() {
    QSignalBlocker block(charset);
    charset->setCurrentIndex(font.charset == 1 ? 1 : 0);
    chars = characters(font.charset);
    for (int i = 0; i < 256; ++i) {
      auto item = grid->item(i / 16, i % 16);
      item->setToolTip(QString("%1  •  %2").arg(i).arg(chars.at(i)));
      if (!font.glyphs[i].bitmap)
        item->setText(chars.at(i).isPrint() ? QString(chars.at(i)) : "");
    }
  }
  void cell(int n) {
    auto item = grid->item(n / 16, n % 16);
    const auto &g = font.glyphs[n];
    item->setText(!g.bitmap && chars.at(n).isPrint() ? QString(chars.at(n))
                                                     : "");
    item->setIcon(g.bitmap ? QIcon(QPixmap::fromImage(glyphImage(g).scaled(
                                 22, 22, Qt::KeepAspectRatio)))
                           : QIcon());
    item->setForeground(QColor("#8c96a2"));
    item->setBackground(g.bitmap ? QColor("#3f4954") : QColor("#edf0f4"));
  }
  void textPreview() {
    struct Run {
      int id;
      int x, y;
    };
    QList<Run> runs;
    int64_t pen = 0, left = 0, right = 0, top = 0, bottom = 1;
    int fallback = 4;
    for (const auto &g : font.glyphs)
      if (g.bitmap) {
        fallback = qMax(1, int(g.width / 2));
        break;
      }
    for (auto ch : sample->text()) {
      int id = chars.indexOf(ch);
      if (id < 0)
        continue;
      auto &g = font.glyphs[id];
      int64_t x = pen + g.offsetX, y = g.offsetY;
      if (g.bitmap) {
        left = std::min(left, x);
        top = std::min(top, y);
        right = std::max(right, x + g.width);
        bottom = std::max(bottom, y + g.height);
        if (right - left > 16384 || bottom - top > 8192) {
          runs.clear();
          break;
        }
        runs.append({id, int(x), int(y)});
      }
      pen += g.advanceX ? g.advanceX : (!g.bitmap && ch == ' ' ? fallback : 0);
      right = std::max(right, pen);
      bottom = std::max(bottom, int64_t(g.advanceY));
    }
    preview->clear();
    rendered = {};
    if (runs.empty() || right - left > 16384 || bottom - top > 8192 ||
        (right - left) * (bottom - top) > BitmapFont::maxPixels) {
      preview->setText("—");
      return;
    }
    rendered =
        QImage(int(right - left), int(bottom - top), QImage::Format_RGBA8888);
    rendered.fill(Qt::transparent);
    QPainter painter(&rendered);
    QHash<int, QImage> cache;
    for (auto r : runs) {
      if (!cache.contains(r.id))
        cache.insert(r.id, glyphImage(font.glyphs[r.id]));
      painter.drawImage(int(r.x - left), int(r.y - top), cache.value(r.id));
    }
    painter.end();
    preview->setPixmap(
        QPixmap::fromImage(rendered.scaled(720, 74, Qt::KeepAspectRatio)));
  }
  void select(int n) {
    if (n < 0 || n > 255)
      return;
    slot = n;
    QSignalBlocker a(grid), b(code);
    grid->setCurrentCell(n / 16, n % 16);
    code->setValue(n);
    auto &g = font.glyphs[n];
    caption->setText(
        QString("0x%1  •  %2")
            .arg(n, 2, 16, QChar('0'))
            .arg(chars.at(n).isPrint() ? QString(chars.at(n)) : "—"));
    glyphView->clear();
    if (g.bitmap)
      glyphView->setPixmap(QPixmap::fromImage(
          glyphImage(g).scaled(180, 106, Qt::KeepAspectRatio)));
    w->setValue(g.width ? int(g.width) : 16);
    h->setValue(g.height ? int(g.height) : 16);
    metrics[0]->setValue(g.advanceX);
    metrics[1]->setValue(g.advanceY);
    metrics[2]->setValue(g.offsetX);
    metrics[3]->setValue(g.offsetY);
    erase->setEnabled(g.bitmap || g.width || g.height || g.advanceX ||
                      g.advanceY || g.offsetX || g.offsetY);
    exportPng->setEnabled(bool(g.bitmap));
    undo->setEnabled(!past.empty());
    redo->setEnabled(!future.empty());
    textPreview();
  }
  void commit(Glyph glyph) {
    remember(state());
    font.glyphs[slot] = std::move(glyph);
    cell(slot);
    select(slot);
  }
  bool replace(const QImage &source) {
    if (source.isNull()) {
      message->setText(loc("Invalid or unsupported font."));
      return false;
    }
    auto img = source.convertToFormat(QImage::Format_RGBA8888);
    auto old = state();
    if (!font.setImage(
            slot, img.width(), img.height(),
            Bytes(img.constBits(), img.constBits() + img.sizeInBytes()))) {
      message->setText(loc("Point or size limit exceeded."));
      return false;
    }
    remember(old);
    cell(slot);
    select(slot);
    return true;
  }
  QImage resized() {
    if (w->value() * h->value() > int(BitmapFont::maxPixels)) {
      message->setText(loc("Point or size limit exceeded."));
      return {};
    }
    QImage img(w->value(), h->value(), QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(0, 0, glyphImage(font.glyphs[slot]));
    return img;
  }
  void editPixels() {
    auto img = resized();
    if (img.isNull())
      return;
    auto dialog = new MapEditor(img, font.depth(), this);
    dialog->setWindowTitle(loc("Character") + " " + QString::number(slot));
    connect(dialog, &QDialog::accepted, this,
            [this, dialog] { replace(dialog->resultImage()); });
    dialog->open();
  }
  void apply() {
    auto &g = font.glyphs[slot];
    auto old = state();
    int ax = metrics[0]->value(), ay = metrics[1]->value(),
        ox = metrics[2]->value(), oy = metrics[3]->value();
    if (g.bitmap &&
        (int(g.width) != w->value() || int(g.height) != h->value())) {
      auto img = resized();
      if (img.isNull())
        return;
      if (!font.setImage(
              slot, img.width(), img.height(),
              Bytes(img.constBits(), img.constBits() + img.sizeInBytes()))) {
        message->setText(loc("Point or size limit exceeded."));
        return;
      }
      if (ax == old.glyph.advanceX)
        ax = g.advanceX;
      if (ay == old.glyph.advanceY)
        ay = g.advanceY;
    }
    g.advanceX = ax;
    g.advanceY = ay;
    g.offsetX = ox;
    g.offsetY = oy;
    remember(old);
    select(slot);
  }
  void importPng() {
    QPointer<FontEditor> self(this);
    QFileDialog::getOpenFileContent(
        "PNG (*.png *.PNG)",
        [self, n = slot](QString path, QByteArray data) {
          if (!self || path.isEmpty())
            return;
          QBuffer buffer(&data);
          buffer.open(QIODevice::ReadOnly);
          QImageReader reader(&buffer, "PNG");
          auto size = reader.size();
          if (size.isEmpty() || size.width() > 8192 || size.height() > 8192 ||
              size.width() * size.height() > int(BitmapFont::maxPixels)) {
            self->message->setText(loc("Point or size limit exceeded."));
            return;
          }
          self->select(n);
          self->replace(reader.read());
        },
        this);
  }
  void save() {
    int target = format->currentData().toInt();
    auto data = font.save(target);
    if (gzip->isChecked())
      data = Gzip::pack(data);
    if (data.empty()) {
      message->setText(loc("Point or size limit exceeded."));
      return;
    }
    download(data, filename + (target ? ".fnx" : ".fnt"), this);
  }
  void reject() override {
    if (!modified || discard) {
      QDialog::reject();
      return;
    }
    auto box = new QMessageBox(QMessageBox::Question, loc("Font editor"),
                               loc("Discard font changes?"),
                               QMessageBox::Yes | QMessageBox::Cancel, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->button(QMessageBox::Yes)->setText(loc("Yes"));
    box->button(QMessageBox::Cancel)->setText(loc("Cancel"));
    connect(box, &QDialog::finished, this, [this](int answer) {
      if (answer == QMessageBox::Yes) {
        discard = true;
        reject();
      }
    });
    box->open();
  }

public:
  void embed(AssetTab *tab) {
    asset = tab;
    tab->serialize = [this] {
      return AssetBytes::encode(font.save(font.format), gzip->isChecked());
    };
    setAttribute(Qt::WA_DeleteOnClose, false);
    setWindowFlags(Qt::Widget);
  }
  FontEditor(QWidget *parent, BitmapFont value, const QString &name,
             bool embedded = false, bool compressed = false)
      : QDialog(parent), font(std::move(value)), filename(name) {
    setAttribute(Qt::WA_DeleteOnClose);
    Language::title(this, "Font editor", " • " + filename + " • " +
                   (font.format ? "FNX" : "FNT") + " " +
                   QString::number(font.depth()) + " bits");
    auto root = new QVBoxLayout(this);
    auto bar = new QHBoxLayout;
    root->addLayout(bar);
    charset->addItems({"ISO-8859-1", "CP850"});
    bar->addWidget(charset);
    bar->addWidget(undo);
    bar->addWidget(redo);
    bar->addStretch();
    for (int bits : BitmapFont::formats)
      format->addItem(
          bits ? QString("FNX • %1 bits").arg(bits) : "FNT • 8 bits", bits);
    format->setCurrentIndex(format->findData(font.format));
    bar->addWidget(format);
    gzip->setChecked(compressed);
    bar->addWidget(gzip);
    connect(gzip, &QCheckBox::toggled, this, [this] {
      if (asset)
        asset->changed();
    });
    auto saveBtn = Language::text(new QPushButton, "Export font");
    bar->addWidget(saveBtn);
    auto body = new QHBoxLayout;
    root->addLayout(body);
    grid->setIconSize({22, 22});
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (auto header : {grid->horizontalHeader(), grid->verticalHeader()}) {
      header->setMinimumSectionSize(18);
      header->setDefaultSectionSize(26);
      header->setSectionResizeMode(QHeaderView::Fixed);
    }
    for (int i = 0; i < 16; ++i) {
      auto hex = QString::number(i, 16).toUpper();
      grid->setHorizontalHeaderItem(i, new QTableWidgetItem(hex));
      grid->setVerticalHeaderItem(i, new QTableWidgetItem(hex + "0"));
      for (int j = 0; j < 16; ++j) {
        auto item = new QTableWidgetItem;
        item->setTextAlignment(Qt::AlignCenter);
        grid->setItem(i, j, item);
      }
    }
    if(embedded){
      grid->setMinimumSize(220,220);
      grid->setMaximumSize(458,454);
      grid->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
      grid->horizontalHeader()->setDefaultSectionSize(20);
      grid->verticalHeader()->setDefaultSectionSize(20);
      grid->setIconSize({16,16});
    } else grid->setFixedSize(458,454);
    body->addWidget(grid,embedded?1:0);
    auto side = new QGridLayout;
    body->addLayout(side, 1);
    code->setRange(0, 255);
    code->setPrefix(loc("Character") + " ");
    side->addWidget(code, 0, 0);
    side->addWidget(caption, 0, 1);
    glyphView->setAlignment(Qt::AlignCenter);
    glyphView->setMinimumHeight(112);
    for (auto label : {glyphView, preview})
      label->setStyleSheet(
          "background:#313a45;color:white;border:1px solid #888");
    side->addWidget(glyphView, 1, 0, 1, 2);
    auto edit = Language::text(new QPushButton, "Edit pixels"),
         import = Language::text(new QPushButton, "Import PNG");
    side->addWidget(edit, 2, 0);
    side->addWidget(erase, 2, 1);
    side->addWidget(import, 3, 0);
    side->addWidget(exportPng, 3, 1);
    for (auto spin : {w, h})
      spin->setRange(1, 8192);
    auto field = [&](int r, int c, QString key, QSpinBox *spin) {
      auto line = new QHBoxLayout;
      line->addWidget(Language::text(new QLabel, key));
      line->addWidget(spin, 1);
      side->addLayout(line, r, c);
    };
    field(4, 0, "Width", w);
    field(4, 1, "Height", h);
    QStringList keys = {"Advance X", "Advance Y", "Offset X", "Offset Y"};
    for (int i = 0; i < 4; ++i) {
      auto spin = metrics[i] = new QSpinBox;
      spin->setRange(INT_MIN, INT_MAX);
      spin->setMinimumWidth(60);
      spin->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
      field(5 + i / 2, i % 2, keys[i], spin);
    }
    auto applyBtn = Language::text(new QPushButton, "Apply");
    side->addWidget(applyBtn, 7, 0, 1, 2);
    auto line = new QHBoxLayout;
    root->addLayout(line);
    sample->setMaxLength(128);
    sample->setText("ABC abc 0123");
    line->addWidget(Language::text(new QLabel, "Text preview"));
    line->addWidget(sample);
    auto textPng = Language::text(new QPushButton, "Text PNG");
    line->addWidget(textPng);
    preview->setFixedHeight(78);
    preview->setAlignment(Qt::AlignCenter);
    root->addWidget(preview);
    root->addWidget(message);
    auto warn = [this] {
      message->setText(
          format->currentData().toInt() == 0
              ? loc("FNT keeps only the Y offset and uses 8-bit color.")
              : "");
    };
    connect(format, &QComboBox::currentIndexChanged, this, warn);
    Language::onChange(this, [this, warn] {
      code->setPrefix(loc("Character") + " ");
      warn();
    });
    warn();
    connect(saveBtn, &QPushButton::clicked, this, &FontEditor::save);
    connect(grid, &QTableWidget::currentCellChanged, this,
            [this](int r, int c) {
              if (r >= 0 && c >= 0)
                select(r * 16 + c);
            });
    connect(grid, &QTableWidget::cellDoubleClicked, this,
            [this] { editPixels(); });
    connect(code, &QSpinBox::valueChanged, this, &FontEditor::select);
    connect(undo, &QPushButton::clicked, this, [this] { history(false); });
    connect(redo, &QPushButton::clicked, this, [this] { history(true); });
    connect(charset, &QComboBox::currentIndexChanged, this, [this](int n) {
      remember(state());
      font.charset = n;
      updateCharset();
      select(slot);
    });
    connect(applyBtn, &QPushButton::clicked, this, &FontEditor::apply);
    connect(edit, &QPushButton::clicked, this, &FontEditor::editPixels);
    connect(erase, &QPushButton::clicked, this, [this] { commit({}); });
    connect(import, &QPushButton::clicked, this, &FontEditor::importPng);
    connect(exportPng, &QPushButton::clicked, this, [this] {
      png(glyphImage(font.glyphs[slot]), QString::number(slot), this);
    });
    connect(sample, &QLineEdit::textChanged, this, [this] { textPreview(); });
    connect(textPng, &QPushButton::clicked, this,
            [this] { png(rendered, "text", this); });
    for (auto button : findChildren<QPushButton *>())
      button->setAutoDefault(false);
    updateCharset();
    int initial = -1;
    for (int n = 0; n < 256; ++n) {
      cell(n);
      if (initial < 0 && font.glyphs[n].bitmap)
        initial = n;
    }
    select(initial < 0 ? 65 : initial);
    resize(900, 690);
  }
};
} // namespace
void showFontEditor(QWidget *parent, BitmapFont font, const QString &name, bool gzip) {
  (new FontEditor(parent, std::move(font), name, false, gzip))->open();
}

QWidget *fontTab(AssetTab *tab, BitmapFont font) {
  auto editor = new FontEditor(tab, std::move(font), tab->path, true, tab->gzip);
  editor->embed(tab);
  return editor;
}

void generateFont(QWidget *parent, std::function<void(QByteArray)> generated) {
  auto dialog = new QDialog(parent);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("Generate font"));
  auto layout = new QGridLayout(dialog);
  auto family = new QFontComboBox;
  auto load = Language::text(new QPushButton, "Open TTF / OTF");
  auto size = new QSpinBox;
  size->setRange(4, 128);
  size->setValue(24);
  size->setSuffix(" px");
  auto bold = Language::text(new QCheckBox, "Bold"), italic = Language::text(new QCheckBox, "Italic");
  auto charset = new QComboBox;
  charset->addItems({"ISO-8859-1", "CP850"});
  auto preview = new QLabel("ABC abc 0123");
  preview->setAlignment(Qt::AlignCenter);
  preview->setMinimumHeight(120);
  preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  auto generate = Language::text(new QPushButton, "Generate font");
  auto info = new QLabel;
  layout->addWidget(family, 0, 0, 1, 3);
  layout->addWidget(load, 0, 3);
  layout->addWidget(size, 1, 0);
  layout->addWidget(bold, 1, 1);
  layout->addWidget(italic, 1, 2);
  layout->addWidget(charset, 1, 3);
  layout->addWidget(preview, 2, 0, 1, 4);
  layout->addWidget(info, 3, 0, 1, 3);
  layout->addWidget(generate, 3, 3);
  auto selected = [=] {
    auto f = family->currentFont();
    f.setPixelSize(size->value());
    f.setBold(bold->isChecked());
    f.setItalic(italic->isChecked());
    return f;
  };
  auto update = [=] { preview->setFont(selected()); };
  QObject::connect(family, &QFontComboBox::currentFontChanged, dialog, update);
  QObject::connect(size, &QSpinBox::valueChanged, dialog, update);
  for (auto check : {bold, italic})
    QObject::connect(check, &QCheckBox::toggled, dialog, update);
  update();
  QObject::connect(load, &QPushButton::clicked, dialog, [=] {
    QFileDialog::getOpenFileContent(
        "TTF / OTF (*.ttf *.otf *.TTF *.OTF)",
        [=, guard = QPointer<QDialog>(dialog)](QString path, QByteArray bytes) {
          if (!guard || path.isEmpty())
            return;
          int id = bytes.size() <= 32 * 1024 * 1024
                       ? QFontDatabase::addApplicationFontFromData(bytes)
                       : -1;
          if (id < 0) {
            info->setText(loc("Invalid or unsupported font."));
            return;
          }
          QObject::connect(dialog, &QObject::destroyed,
                           [id] { QFontDatabase::removeApplicationFont(id); });
          auto families = QFontDatabase::applicationFontFamilies(id);
          if (!families.isEmpty()) {
            family->setCurrentFont(QFont(families.first()));
            info->clear();
            update();
          }
        },
        dialog);
  });
  QObject::connect(generate, &QPushButton::clicked, dialog, [=] {
    const QFont f = selected();
    QFontMetrics metrics(f);
    BitmapFont font;
    font.charset = charset->currentIndex();
    auto chars = characters(font.charset);
    for (int i = 0; i < 256; ++i) {
      auto ch = chars.at(i);
      if (!ch.isPrint() || !metrics.inFont(ch))
        continue;
      auto &g = font.glyphs[i];
      if (!ch.isSpace()) {
        auto box = metrics.tightBoundingRect(QString(ch));
        if (box.isEmpty())
          continue;
        if (box.width() > 1024 || box.height() > 1024) {
          info->setText(loc("Point or size limit exceeded."));
          return;
        }
        QImage img(box.size(), QImage::Format_RGBA8888);
        img.fill(Qt::transparent);
        QPainter painter(&img);
        painter.setFont(f);
        painter.setPen(Qt::white);
        painter.drawText(-box.topLeft(), QString(ch));
        painter.end();
        if (!font.setImage(
                i, img.width(), img.height(),
                Bytes(img.constBits(), img.constBits() + img.sizeInBytes()))) {
          info->setText(loc("Point or size limit exceeded."));
          return;
        }
        g.offsetX = box.left();
        g.offsetY = metrics.ascent() + box.top();
      }
      g.advanceX = metrics.horizontalAdvance(ch);
      g.advanceY = metrics.height();
    }
    dialog->accept();
    if (generated) {
      auto data=font.save(32);
      generated(QByteArray(reinterpret_cast<const char *>(data.data()),data.size()));
    } else
      showFontEditor(parent, std::move(font), f.family());
  });
  dialog->resize(510, 270);
  dialog->open();
}
