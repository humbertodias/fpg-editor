#include "assetbytes.h"
#include "compressiontag.h"
#include "animation.h"
#include "bitmapfont.h"
#include "fonteditor.h"
#include "fpg.h"
#include "history.h"
#include "import.h"
#include "spritelist.h"
#include "imagetransfer.h"
#include "language.h"
#include "mapeditor.h"
#include "palette.h"
#include "transformdialog.h"
#include "prgeditor.h"
#include <QtWidgets>
#include <numeric>

static QImage image(const Bytes &bytes, int w, int h) {
  return QImage(bytes.data(), w, h, QImage::Format_RGBA8888).copy();
}

class Editor : public QWidget {
  friend class Workspace;
  friend class AssetTab;
  Archive doc;
  AssetTab *projectWriter;
  bool standalone = false;
  QGroupBox *group;
  QAction *gzipAction, *plainAction;
  QAction *transformAction, *animationAction, *importSheetAction;
  QPushButton animationButton{"…"};
  QString customCodes, selectionCodes;
  int interval = 125;
  bool looping = true;
  QAction *mapEdit, *mapSave, *convertAction, *batchExport, *copyImage, *pasteAction;
  inline static const QStringList formats{
      "32 bits", "24 bits", "16 bits Fenix", "16 bits CDIV", "8 bits", "1 bit"};
  inline static const QStringList signatures{"f32", "f24", "f16",
                                             "c16", "fpg", "f01"};
  QString depthLabel() const {
    return formats.value(
        signatures.indexOf(QString::fromStdString(doc.magic())));
  }
  void convertFpg() {
    if (standalone || doc.data().empty())
      return;
    stop();
    auto dialog = new QDialog(this);
    dialog->setWindowTitle(loc("Convert FPG"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto layout = new QVBoxLayout(dialog);
    auto title = new QLabel(filename + "  •  " + depthLabel());
    title->setTextFormat(Qt::PlainText);
    layout->addWidget(title);
    auto target = new QComboBox;
    for (int i = 0; i < formats.size(); ++i)
      if (formats[i] != depthLabel())
        target->addItem(formats[i], signatures[i]);
    layout->addWidget(target);
    auto note = new QLabel;
    note->setWordWrap(true);
    note->setMinimumWidth(330);
    layout->addWidget(note);
    auto update = [target, note] {
      const auto id = target->currentData().toString();
      QString text = loc("All images will be converted.");
      if (id != "f32")
        text += " " +
                loc("Colors may change. Alpha below 128 becomes transparent.");
      if (id == "f01")
        text += " " + loc("Visible pixels become white.");
      note->setText(text);
    };
    connect(target, &QComboBox::currentIndexChanged, dialog, update);
    update();
    auto buttons = new QDialogButtonBox;
    buttons->addButton(loc("Convert FPG"), QDialogButtonBox::AcceptRole);
    buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(
        buttons, &QDialogButtonBox::accepted, dialog, [this, target, dialog] {
          auto before = doc.data();
          if (!doc.convert(target->currentData().toString().toStdString())) {
            status.setText(loc("Conversion failed. The FPG limit is 64 MiB."));
            dialog->reject();
            return;
          }
          const int row = list.currentRow();
          remember(std::move(before));
          refresh(std::max(0, row));
          dialog->accept();
        });
    dialog->open();
  }
  void editMap() {
    int row = list.currentRow();
    if (row < 0)
      return;
    stop();
    auto dialog = new MapEditor(current, doc.bits(), this);
    connect(dialog, &QDialog::accepted, this, [this, dialog, row] {
      auto img = dialog->resultImage();
      auto before = doc.data();
      if (doc.replacePixels(row, Bytes(img.constBits(),
                                       img.constBits() + img.sizeInBytes()))) {
        remember(std::move(before));
        refresh(row);
      }
    });
    dialog->open();
  }
  void saveDocument(const QByteArray &bytes, const QString &hint) {
    auto saved = [this, revision = history.revision(),
                  gzip = gzipAction->isChecked()] {
      savedRevision = revision;
      savedGzip = gzip;
      updateTitle();
    };
#ifdef Q_OS_WASM
    QFileDialog::saveFileContent(bytes, hint, this);
    saved();
    status.setText(loc("Download requested. Check the saved file."));
#else
    auto dialog = new QFileDialog(this, loc("Save as"), hint);
    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QFileDialog::fileSelected, this,
            [this, saved, bytes](const QString &path) {
              QSaveFile file(path);
              if (!file.open(QIODevice::WriteOnly) ||
                  file.write(bytes) != bytes.size() || !file.commit())
                return status.setText(loc("Export failed."));
              saved();
            });
    dialog->open();
#endif
  }
  void saveMap() {
    stop();
    auto rows = selectedRows();
    if (rows.size() > 1)
      return Images::exportSelection(this, &status, doc, rows, "map",
                                     Images::Code, gzipAction->isChecked());
    int row = list.currentRow();
    auto data = AssetBytes::encode(doc.exportMap(row), gzipAction->isChecked());
    if (data.isEmpty()) {
      status.setText(loc("MAP export failed."));
      return;
    }
    auto hint = standalone ? "edited-" + filename
                           : QString::number(doc.sprites()[row].code) + ".map";
    if (standalone)
      saveDocument(data, hint);
    else
      QFileDialog::saveFileContent(data, hint, this);
  }
  void loadFont(const QString &path, const QByteArray &bytes,
                bool gzip = false) {
    BitmapFont font;
    if (bytes.size() > Archive::maxBytes ||
        !font.open(Bytes(bytes.begin(), bytes.end()))) {
      status.setText(loc("Invalid or unsupported font."));
      return;
    }
    stop();
    showFontEditor(this, std::move(font),
                   QFileInfo(AssetBytes::basePath(path)).completeBaseName(),
                   gzip || AssetBytes::compressed(bytes));
  }
  void chooseFile(bool onlyMap) {
    auto failures = std::make_shared<QStringList>();
    auto receive = [this, onlyMap, failures](const QString &path,
                                             const QByteArray &bytes) {
      auto report = [this, failures, path](const QString &reason) {
        failures->append(QFileInfo(path).fileName() + " — " + reason);
        status.setText(failures->last());
      };
      if (path.isEmpty())
        return;
      if (!onlyMap && (path.endsWith(".prg", Qt::CaseInsensitive) ||
                       path.endsWith(".inc", Qt::CaseInsensitive))) {
        stop();
        showPrgEditor(this, path, bytes);
        return;
      }
      const auto name = AssetBytes::basePath(path);
      const auto ext = QFileInfo(name).suffix().toLower();
      const bool gzip = AssetBytes::compressed(bytes);
      if (bytes.size() > Archive::maxBytes)
        return report(loc("64 MiB limit per file."));
      Bytes decoded;
      QByteArray content = bytes;
      if (gzip) {
        decoded = Gzip::unpack(Bytes(bytes.begin(), bytes.end()));
        if (decoded.empty())
          return report(loc("Invalid or oversized gzip file."));
        content = QByteArray::fromRawData(
            reinterpret_cast<const char *>(decoded.data()), decoded.size());
      }
      if (!onlyMap &&
          (ext == "fnt" || ext == "fnx" || content.startsWith("fnt") ||
           content.startsWith("fnx"))) {
        loadFont(name, content, gzip);
        return;
      }
      bool map = onlyMap || ext == "map" || content.startsWith('m');
      Archive incoming;
      Bytes raw(content.begin(), content.end());
      if (!(map ? incoming.openMap(raw) : incoming.open(std::move(raw))))
        return report(loc(map ? "Invalid or unsupported MAP."
                              : "Invalid or unsupported FPG."));
      installDocument(std::move(incoming), QFileInfo(name).fileName(), map,
                      gzip);
    };
    if (onlyMap) {
      QFileDialog::getOpenFileContent("MAP (*.map *.MAP *.gz *.GZ)", receive,
                                      this);
    } else {
      chooseFiles(this, FilePicker::Documents, receive, [this, failures] {
        if (workspace && !failures->isEmpty()) {
          auto current = at(workspace, workspace->currentIndex());
          if (current)
            current->status.setText(failures->join(" • "));
        }
      });
    }
  }

  History history;
  QTabWidget *workspace = nullptr;
  QAction *copyTo, *moveTo;
  uint64_t savedRevision = 0;
  bool savedGzip = false;

  bool modified() const {
    return history.revision() != savedRevision ||
           gzipAction->isChecked() != savedGzip;
  }
  void updateTitle() {
    if (!workspace)
      return;
    int i = workspace->indexOf(this);
    if (i < 0)
      return;
    auto title = filename.isEmpty() ? QString("div-ide") : filename;
    workspace->setTabText(i, title.replace("&", "&&") + (modified() ? " *" : ""));
    workspace->setTabToolTip(i, filename + " • " + depthLabel());
    if (!doc.data().empty())
      tagCompression(workspace, this, savedGzip);
    if (workspace->currentWidget() == this)
      workspace->setWindowTitle(
          (filename.isEmpty() ? QString()
                              : filename + (modified() ? " *" : "") + " — ") +
          "div-ide");
  }
  QTabWidget *tabs() const {
    if (workspace)
      return workspace;
    for (auto parent = parentWidget(); parent; parent = parent->parentWidget())
      if (auto tab = qobject_cast<QTabWidget *>(parent))
        return tab;
    return nullptr;
  }
  static Editor *at(QTabWidget *tabs, int i) {
    auto widget = tabs->widget(i);
    if (auto tab = dynamic_cast<AssetTab *>(widget))
      widget = tab->widget();
    return dynamic_cast<Editor *>(widget);
  }
  QList<Editor *> others() const {
    QList<Editor *> result;
    if (auto group = tabs()) {
      for (int i = 0; i < group->count(); ++i) {
        auto other = at(group, i);
        if (other && other != this && !other->standalone && other->doc.bits())
          result << other;
      }
    }
    return result;
  }

  void reorderSelection(int slot) {
    if (standalone || !isEnabled())
      return;
    auto rows = selectedRows();
    auto order = SpriteList::order(list.count(), rows, slot);
    if (order.empty() || std::is_sorted(order.begin(), order.end()))
      return;
    stop();
    auto before = doc.data();
    if (!doc.reorder(order))
      return;
    remember(std::move(before));
    int first = std::find(order.begin(), order.end(), size_t(rows.first())) -
                order.begin();
    refresh(first);
    for (int i = first; i < first + rows.size(); ++i)
      list.item(i)->setSelected(true);
    list.scrollToItem(list.item(first));
  }
  Editor *tabTarget(QPoint global) const {
    auto group = tabs();
    if (!group)
      return nullptr;
    auto bar = group->tabBar();
    if (!bar->isVisible())
      return nullptr;
    int index = bar->tabAt(bar->mapFromGlobal(global));
    auto target = index < 0 ? nullptr : at(group, index);
    if (!target || target == this || !target->isEnabled() || target->standalone ||
        !target->doc.bits())
      return nullptr;
    return target;
  }
  void setupDragging() {
    list.canDrag = [this] { return !standalone && list.count() > 0; };
    list.reorderAt = [this](int slot) { reorderSelection(slot); };
    list.target = [this](QPoint global) -> QPair<QWidget *, QRect> {
      if (!tabTarget(global))
        return {};
      auto bar = tabs()->tabBar();
      return {bar, bar->tabRect(bar->tabAt(bar->mapFromGlobal(global)))};
    };
    list.send = [this](QPoint global, bool move) {
      if (auto other = tabTarget(global))
        transfer(move, other);
    };
    setAcceptDrops(true);
  }

  void beginImport() {
    stop();
    setEnabled(false);
    batchStart = doc.data();
    imported = failed = 0;
  }
  void appendImage(const QString &path, const QByteArray &bytes) {
    if (Images::append(doc, path, bytes))
      ++imported;
    else
      ++failed;
  }
  void endImport() {
    setEnabled(true);
    if (imported) {
      remember(std::move(batchStart));
      refresh(int(doc.sprites().size()) - 1);
    } else
      batchStart = {};
    if (imported || failed)
      status.setText(loc("Imported: %1    Failed: %2").arg(imported).arg(failed));
  }
  FileBatch droppedFiles() {
    // Resolve the target once. Switching tabs while a browser File is being
    // read must not redirect the remainder of a batch to another document.
    auto started = std::make_shared<bool>(false);
    auto errors = std::make_shared<QStringList>();
    return {
        this,
        [this, started, errors](const QString &path, const QByteArray &bytes) {
          const auto name = QFileInfo(AssetBytes::basePath(path)).fileName();
          if (name.endsWith(".fpg", Qt::CaseInsensitive)) {
            Archive archive;
            if (!workspace || !archive.open(Bytes(bytes.begin(), bytes.end()))) {
              errors->append(name);
              return;
            }
            installDocument(std::move(archive), name, false,
                            AssetBytes::compressed(bytes));
            return;
          }
          if (standalone) {
            errors->append(name);
            return;
          }
          if (!*started) {
            if (!isEnabled()) {
              errors->append(name);
              return;
            }
            if (!doc.bits()) {
              Archive blank;
              blank.create(signatures[format.currentIndex()].toStdString());
              auto empty = blank.data();
              if (!Images::append(blank, path, bytes)) {
                errors->append(name);
                return;
              }
              installDocument(std::move(blank), "new.fpg", false, false);
              beginImport();
              batchStart = std::move(empty);
              imported = 1;
              *started = true;
              return;
            }
            beginImport();
            *started = true;
          }
          appendImage(path, bytes);
        },
        [this, started, errors] {
          if (*started)
            endImport();
          if (!errors->isEmpty()) {
            auto active =
                workspace ? at(workspace, workspace->currentIndex()) : this;
            if (active)
              active->status.setText(
                  loc("Cannot import: %1").arg(errors->join(", ")));
          }
        }};
  }
  void transfer(bool move, Editor *preferred = nullptr) {
    stop();
    auto rows = selectedRows();
    if (rows.isEmpty())
      return;
    auto targets = preferred ? QList<Editor *>{preferred} : others();
    targets.removeIf([](Editor *target){ return !target->isEnabled(); });
    if (targets.isEmpty()) {
      status.setText(loc("Open or create another FPG first."));
      return;
    }
    auto dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(loc(move ? "Move to FPG" : "Copy to FPG"));
    auto layout = new QVBoxLayout(dialog);
    auto destination = new QComboBox;
    for (auto target : targets) {
      auto tab = target->projectWriter
                     ? static_cast<QWidget *>(target->projectWriter)
                     : target;
      destination->addItem(QString("%1. %2 • %3")
                               .arg(tabs()->indexOf(tab) + 1)
                               .arg(target->filename, target->depthLabel()));
    }
    layout->addWidget(
        new QLabel(loc("Images") + " (" + QString::number(rows.size()) + ") →"));
    layout->addWidget(destination);
    auto note = new QLabel;
    note->setWordWrap(true);
    note->setMinimumWidth(340);
    layout->addWidget(note);
    auto buttons = new QDialogButtonBox;
    auto ok = buttons->addButton(loc(move ? "Move" : "Copy"),
                                 QDialogButtonBox::AcceptRole);
    buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    auto update = [=](int index) {
      auto target = targets[index];
      QStringList notes;
      if (doc.magic() != target->doc.magic() || doc.rgb6() != target->doc.rgb6())
        notes << loc(
            "Colors will be converted to the destination format and palette.");
      QSet<uint32_t> used;
      for (auto &sprite : target->doc.sprites())
        used.insert(sprite.code);
      for (auto row : rows)
        if (used.contains(doc.sprites()[row].code)) {
          notes << loc("Conflicting codes will be reassigned.");
          break;
        }
      bool room = target->list.count() + rows.size() <= 999;
      if (!room)
        notes << loc("Transfer exceeds the FPG limits.");
      ok->setEnabled(room);
      note->setText(notes.join("\n"));
      dialog->adjustSize();
    };
    connect(destination, &QComboBox::currentIndexChanged, dialog, update);
    update(0);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      auto target = targets[destination->currentIndex()];
      auto first = target->list.count();
      auto from = move ? doc.data() : Bytes{};
      auto to = target->doc.data();
      if (!doc.transferTo(target->doc,
                          std::vector<size_t>(rows.begin(), rows.end()), move)) {
        note->setText(loc("Transfer exceeds the FPG limits."));
        return;
      }
      auto link = move ? std::make_shared<History::Move>() : nullptr;
      if (move) {
        remember(std::move(from), link);
        refresh(rows.first());
      }
      target->remember(std::move(to), link);
      target->refresh(first);
      for (int i = first; i < target->list.count(); ++i)
        target->list.item(i)->setSelected(true);
      dialog->accept();
      auto tab = target->projectWriter
                     ? static_cast<QWidget *>(target->projectWriter)
                     : target;
      tabs()->setCurrentWidget(tab);
      target->list.setFocus();
    });
    dialog->open();
  }

  void installDocument(Archive archive, QString name, bool map, bool gzip) {
    if (workspace && doc.bits()) {
      auto editor = new Editor(nullptr, workspace);
      workspace->addTab(editor, name);
      workspace->setCurrentWidget(editor);
      editor->installDocument(std::move(archive), name, map, gzip);
      return;
    }
    doc = std::move(archive);
    filename = name;
    standalone = map;
    savedGzip = gzip;
    gzipAction->setChecked(gzip);
    refresh(0);
    if (map)
      editMap();
  }

  QAction *undoAction, *redoAction, *paletteAction;
  QMenu *sortMenu;
  QList<QPair<QAction *, QPushButton *>> bindings;
  int viewMode = 1;
  Bytes batchStart;
  void syncActions() {
    updateTitle();
    copyTo->setEnabled(!standalone && list.count() > 0);
    moveTo->setEnabled(copyTo->isEnabled());
    gzipAction->setEnabled(!doc.data().empty());
    plainAction->setEnabled(gzipAction->isEnabled());
    animationAction->setEnabled(!standalone && list.count() > 0);
    animationButton.setEnabled(animationAction->isEnabled());
    importSheetAction->setEnabled(!standalone && !doc.data().empty() && list.count() < 999);
    transformAction->setEnabled(list.count() > 0);
    batchExport->setEnabled(list.count()>0);
    copyImage->setEnabled(list.count()>0);
    pasteAction->setEnabled(!standalone && !doc.data().empty());
    mapEdit->setEnabled(list.count() > 0);
    mapSave->setEnabled(list.count() > 0);
    group->setTitle(standalone ? loc("MAP editor")
                               : loc("FPG • Graphics archive"));
    undoAction->setEnabled(history.canUndo());
    redoAction->setEnabled(history.canRedo());
    convertAction->setEnabled(!standalone && !doc.data().empty());
    paletteAction->setEnabled(doc.bits() == 8);
    sortMenu->setEnabled(list.count() > 1);
    for (auto pair : bindings)
      pair.first->setEnabled(pair.second->isEnabled());
  }
  void remember(Bytes before, History::Link link = {}) {
    if (projectWriter)
      projectWriter->changed();
    history.record(std::move(before), list.currentRow(), doc, std::move(link));
    syncActions();
  }
  void restore(bool redo) {
    if (redo ? !history.canRedo() : !history.canUndo())
      return;
    if (auto id = history.link(redo)) {
      for (auto other : others()) {
        if (!other->history.contains(id, redo))
          continue;
        if (!other->isEnabled() || other->history.link(redo) != id) {
          status.setText(loc("Undo or redo newer changes in %1 first.")
                             .arg(other->filename));
          return;
        }
        other->restoreOne(redo);
        break;
      }
    }
    restoreOne(redo);
  }
  void restoreOne(bool redo) {
    if (projectWriter)
      projectWriter->changed();
    int row = history.restore(doc, list.currentRow(), redo);
    refresh(std::max(0, row));
    status.setText(redo ? loc("Change redone.") : loc("Change undone."));
  }
  QString label(int i) const {
    const auto s = doc.sprites()[i];
    auto text =
        QString::number(s.code) + "   " + QString::fromLatin1(doc.name(i));
    if (viewMode == 2)
      text += (QString("\n%1 × %2 px  •  ") + loc("%3 points") + "  %4")
                  .arg(s.width)
                  .arg(s.height)
                  .arg((s.pixels - s.header - 64) / 4)
                  .arg(QString::fromLatin1(doc.fileName(i)));
    return text;
  }
  void changeView(int mode) {
    viewMode = mode;
    list.setViewMode(mode == 0 ? QListView::IconMode : QListView::ListMode);
    list.setMovement(QListView::Static);
    list.setResizeMode(QListView::Adjust);
    list.setGridSize(mode == 0 ? QSize(104, 94) : QSize());
    list.setIconSize(mode == 0   ? QSize(60, 60)
                     : mode == 1 ? QSize(32, 32)
                                 : QSize(48, 48));
    for (int i = 0; i < list.count(); ++i)
      list.item(i)->setText(label(i));
  }
  void sortBy(int key, bool descending) {
    const auto &sprites = doc.sprites();
    std::vector<size_t> order(sprites.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
      if (descending)
        std::swap(a, b);
      if (key == 0)
        return sprites[a].code < sprites[b].code;
      auto text = [&](size_t i) {
        return QString::fromLatin1(key == 1 ? doc.fileName(i) : doc.name(i));
      };
      return QString::compare(text(a), text(b), Qt::CaseInsensitive) < 0;
    });
    int row = std::find(order.begin(), order.end(), size_t(list.currentRow())) -
              order.begin();
    auto before = doc.data();
    if (doc.reorder(order)) {
      remember(std::move(before));
      refresh(row);
    }
  }
  void editPalette() {
    if (doc.bits() != 8)
      return;
    stop();
    auto dialog = new PaletteDialog(doc.rgb6(), this);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
      auto before = doc.data();
      if (doc.setPalette(dialog->colors, dialog->remap.isChecked())) {
        remember(std::move(before));
        refresh(list.currentRow());
      }
    });
    dialog->open();
  }
  QIcon glyph(QString id) {
    QPixmap p(":/icons/" + id + ".bmp");
    if (!p.isNull())
      p.setMask(p.createMaskFromColor(QColor(255, 0, 255), Qt::MaskInColor));
    return QIcon(p);
  }
  std::vector<std::function<void()>> captions;
  void translateUi() {
    for (auto &update : captions)
      update();
    code.setPrefix(loc("Code") + " ");
    point.setPrefix(loc("Point") + " ");
    play.setText(timer.isActive() ? loc("Stop") : loc("Animate"));
    for (int i = 0; i < list.count(); ++i)
      list.item(i)->setText(label(i));
    if (doc.data().empty())
      status.setText(loc("Open a 1, 8, 16, 24 or 32-bit FPG."));
    else if (list.count() == 0)
      status.setText(filename + " • " + loc("Import images"));
    else
      status.setText(filename + " • " + depthLabel());
  }
  void commands(QVBoxLayout *root) {
    auto bar = new QMenuBar;
    bar->setNativeMenuBar(false);
    root->setMenuBar(bar);
    auto file = bar->addMenu("File");
    auto edit = bar->addMenu("Edit");
    auto view = bar->addMenu("View");
    auto images = bar->addMenu("Images");
    sortMenu = bar->addMenu("Sort");
    auto languages = bar->addMenu("Language");
    auto maps = bar->addMenu("MAP");
    auto fonts = bar->addMenu("Fonts");
    auto prg = bar->addMenu("PRG");
    if (projectWriter) {
      for (auto menu : {prg, fonts, maps, languages})
        menu->menuAction()->setVisible(false);
    }
    connect(prg->addAction("New PRG"), &QAction::triggered, this, [this] {
      stop();
      showPrgEditor(this);
    });
    connect(prg->addAction("Open PRG"), &QAction::triggered, this, [this] {
      QFileDialog::getOpenFileContent(
          "BennuGD (*.prg *.PRG *.inc *.INC)",
          [this](const QString &name, const QByteArray &bytes) {
            if (!name.isEmpty()) {
              stop();
              showPrgEditor(this, name, bytes);
            }
          },
          this);
    });
    connect(fonts->addAction("New font"), &QAction::triggered, this, [this] {
      stop();
      showFontEditor(this, BitmapFont{}, "font");
    });
    connect(fonts->addAction("Generate font"), &QAction::triggered, this,
            [this] {
              stop();
              generateFont(this);
            });
    connect(fonts->addAction("Open font"), &QAction::triggered, this, [this] {
      QFileDialog::getOpenFileContent(
          "FNT / FNX (*.fnt *.FNT *.fnx *.FNX *.gz *.GZ)",
          [this](const QString &path, const QByteArray &bytes) {
            if (!path.isEmpty())
              loadFont(path, bytes);
          },
          this);
    });
    auto mapOpen = maps->addAction("Open MAP");
    mapEdit = maps->addAction("Edit MAP");
    mapSave = maps->addAction("Export MAP");
    connect(mapOpen, &QAction::triggered, this, [this] { chooseFile(true); });
    connect(mapEdit, &QAction::triggered, this, &Editor::editMap);
    connect(mapSave, &QAction::triggered, this, &Editor::saveMap);
    connect(&list, &QListWidget::itemDoubleClicked, this,
            [this] { editMap(); });
    auto choices = new QActionGroup(this);
    for (int i = 0; i < Language::names.size(); ++i) {
      auto a = languages->addAction(Language::names[i]);
      captions.push_back([a,i]{ a->setChecked(Language::active == i); });
      choices->addAction(a);
      a->setCheckable(true);
      a->setChecked(i == Language::active);
      connect(a, &QAction::triggered, this, [i] { Language::choose(i); });
    }
    auto tools = new QHBoxLayout;
    root->addLayout(tools);
    auto files = new QToolBar;
    auto visuals = new QToolBar;
    for (auto tool : {files, visuals}) {
      tool->setIconSize({18, 18});
      tools->addWidget(tool);
    }
    files->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tools->addStretch();
    auto bind = [&](QMenu *menu, QToolBar *tool, QString icon, QString title,
                    QPushButton *button, QKeySequence shortcut = {}) {
      auto a = menu->addAction(glyph(icon), title);
      a->setShortcut(shortcut);
      connect(a, &QAction::triggered, button, &QPushButton::click);
      tool->addAction(a);
      bindings.append({a, button});
      return a;
    };
    bind(file, files, "New", "New", &create, QKeySequence::New);
    bind(file, files, "Open", "Open", &browse, QKeySequence::Open);
    bind(file, files, "Save", "Save", &save, projectWriter ? QKeySequence() : QKeySequence::Save);
    gzipAction = file->addAction("Save with gzip");
    gzipAction->setCheckable(true);
    connect(gzipAction, &QAction::triggered, this, [this] {
      if (projectWriter)
        projectWriter->changed();
      updateTitle();
    });
    // Turns compression off for this and later saves of the document.
    plainAction = file->addAction("Save without gzip");
    connect(plainAction, &QAction::triggered, this, [this] {
      if (gzipAction->isChecked()) {
        gzipAction->setChecked(false);
        if (projectWriter)
          projectWriter->changed();
        updateTitle();
      }
      save.click();
    });
    if (workspace) {
      auto close = file->addAction("Close tab");
      close->setShortcut(QKeySequence::Close);
      connect(close,&QAction::triggered,this,[this] {
        workspace->tabCloseRequested(workspace->indexOf(this));
      });
    }
    files->addSeparator();
    undoAction = edit->addAction("Undo");
    redoAction = edit->addAction("Redo");
    undoAction->setShortcuts(QKeySequence::Undo);
    redoAction->setShortcuts(QKeySequence::Redo);
    connect(undoAction, &QAction::triggered, this, [this] { restore(false); });
    connect(redoAction, &QAction::triggered, this, [this] { restore(true); });
    files->addAction(undoAction);
    files->addAction(redoAction);
    edit->addSeparator();
    auto all = edit->addAction("Select all");
    connect(all, &QAction::triggered, &list, &QListWidget::selectAll);
    auto invert = edit->addAction("Invert selection");
    connect(invert, &QAction::triggered, this, [this] {
      for (int i = 0; i < list.count(); ++i)
        list.item(i)->setSelected(!list.item(i)->isSelected());
    });
    auto views = new QActionGroup(this);
    QStringList names{"Thumbnails", "List", "Details"},
        icons{"Icon", "List", "Report"};
    for (int i = 0; i < 3; ++i) {
      auto a = view->addAction(glyph(icons[i]), names[i]);
      views->addAction(a);
      a->setCheckable(true);
      a->setChecked(i == viewMode);
      visuals->addAction(a);
      connect(a, &QAction::triggered, this, [this, i] { changeView(i); });
    }
    visuals->addSeparator();
    bind(images, visuals, "Add", "Import images", &add);
    bind(images, visuals, "Export", "Export PNG", &png);
    bind(images, visuals, "Remove", "Remove image", &del);
    bind(images, visuals, "Animate", "Play or stop", &play);
    if (!projectWriter) {
      visuals->addSeparator();
      auto ide = visuals->addAction("BennuGD");
      connect(ide, &QAction::triggered, this, [this] {
        stop();
        showPrgEditor(this);
      });
    }
    images->addSeparator();
    batchExport = images->addAction("Export selection");
    connect(batchExport, &QAction::triggered, this, &Editor::exportDialog);
    copyImage = images->addAction("Copy image");
    pasteAction = images->addAction("Paste image");
    copyImage->setShortcuts(QKeySequence::Copy);
    pasteAction->setShortcuts(QKeySequence::Paste);
    for (auto action : {copyImage, pasteAction}) {
      action->setShortcutContext(Qt::WidgetShortcut);
      list.addAction(action);
    }
    connect(copyImage, &QAction::triggered, this, [this] {
      stop();
      Images::copy(&status, current);
    });
    connect(pasteAction, &QAction::triggered, this, &Editor::pasteImage);
    transformAction = images->addAction("Transform images");
    connect(transformAction, &QAction::triggered, this, &Editor::transformImages);
    animationAction = images->addAction("Animation editor");
    animationAction->setEnabled(false);
    connect(animationAction, &QAction::triggered, this, &Editor::editAnimation);
    connect(&animationButton, &QPushButton::clicked, animationAction, &QAction::trigger);
    importSheetAction = images->addAction("Import spritesheet");
    importSheetAction->setEnabled(false);
    connect(importSheetAction, &QAction::triggered, this, [this] {
      stop();
      Animation::importSheet(this, doc, [this](Bytes before, Animation::Playback state) {
        remember(std::move(before));
        refresh(state.rows.first());
        for (int row : state.rows)
          list.item(row)->setSelected(true);
        applyAnimation(state);
      });
    });
    images->addSeparator();
    copyTo = images->addAction("Copy to FPG");
    moveTo = images->addAction("Move to FPG");
    connect(copyTo,&QAction::triggered,this,[this]{transfer(false);});
    connect(moveTo,&QAction::triggered,this,[this]{transfer(true);});
    for (bool down : {false, true}) {
      auto action = images->addAction(down ? "Move down" : "Move up");
      action->setShortcut(QKeySequence(down ? "Alt+Down" : "Alt+Up"));
      action->setShortcutContext(Qt::WidgetShortcut);
      list.addAction(action);
      connect(action, &QAction::triggered, this, [this, down] {
        auto rows = selectedRows();
        if (!standalone && !rows.isEmpty())
          reorderSelection(down ? rows.last()+2 : rows.first()-1);
      });
    }
    paletteAction = edit->addAction("Edit palette…");
    connect(paletteAction, &QAction::triggered, this, &Editor::editPalette);
    paletteAction->setShortcut(QKeySequence("Ctrl+Shift+P"));
    files->addSeparator();
    files->addAction(paletteAction);
    convertAction = edit->addAction("Convert FPG");
    convertAction->setShortcut(QKeySequence("Ctrl+Alt+C"));
    connect(convertAction, &QAction::triggered, this, &Editor::convertFpg);
    QStringList keys{"Code", "File name", "Image name"};
    for (int i = 0; i < keys.size(); ++i) {
      if (i)
        sortMenu->addSeparator();
      for (bool desc : {false, true}) {
        auto a = sortMenu->addAction(keys[i] + (desc ? "  ↓" : "  ↑"));
        connect(a, &QAction::triggered, this,
                [this, i, desc] { sortBy(i, desc); });
      }
    }
    for (auto menu :
         {file, edit, view, images, sortMenu, languages, maps, fonts, prg}) {
      captions.push_back(
          [menu, key = menu->title()] { menu->setTitle(loc(key)); });
      if (menu == languages)
        continue;
      for (auto action : menu->actions()) {
        if (action->isSeparator())
          continue;
        auto text = action->text();
        auto key = menu == sortMenu ? text.chopped(3) : text;
        captions.push_back([action, key, suffix = text.mid(key.size())] {
          action->setText(loc(key) + suffix);
        });
      }
    }
    auto popup = new QMenu(&list);
    popup->addAction(mapEdit);
    popup->addAction(mapSave);
    popup->addActions(images->actions());
    popup->addSeparator();
    popup->addMenu(sortMenu);
    popup->addAction(convertAction);
    list.setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&list, &QListWidget::customContextMenuRequested, this,
            [this, popup](QPoint p) {
              popup->popup(list.viewport()->mapToGlobal(p));
            });
    palette.installEventFilter(this);
    palette.setCursor(Qt::PointingHandCursor);
    palette.setToolTip(loc("Click to edit the palette"));
  }

  // As a parent of member controls, details must outlive its children.
  QWidget details;
  SpriteList list;
  QLabel preview, palette, status;
  QLineEdit name;
  QString filename;
  QPushButton save{"Save FPG"}, png{"Export PNG"}, apply{"Rename"},
      browse{"Open FPG"}, add{"Import images"}, del{"Remove image"};
  QImage current;
  int imported = 0, failed = 0;
  QComboBox format;
  QPushButton create{"New FPG"}, codeButton{"Apply code"}, plus{"+ Point"},
      minus{"Delete"}, updatePoint{"Apply X/Y"}, play{"Animate"};
  QSpinBox code, point, x, y;
  QDoubleSpinBox fps;
  QTimer timer;
  QList<int> frames;
  int frame = 0;
  QList<int> selectedRows() const {
    QList<int> rows;
    for (int i = 0; i < list.count(); ++i)
      if (list.item(i)->isSelected())
        rows.append(i);
    if (rows.isEmpty() && list.currentRow() >= 0)
      rows.append(list.currentRow());
    return rows;
  }

  void transformImages() {
    stop();
    const auto rows = selectedRows();
    if (rows.isEmpty())
      return;
    int row = rows.contains(list.currentRow()) ? list.currentRow() : rows.first();
    auto dialog = new TransformDialog(doc.sprites()[row], rows.size(), this);
    dialog->apply = [this, rows, row](Transform operation) {
      auto before = doc.data();
      if (!doc.transform(std::vector<size_t>(rows.begin(), rows.end()), operation))
        return false;
      if (before != doc.data()) {
        remember(std::move(before));
        refresh(row);
        for (int i : rows)
          list.item(i)->setSelected(true);
      }
      return true;
    };
    dialog->open();
  }

  void exportDialog() {
    stop();
    auto rows = selectedRows();
    if (rows.isEmpty())
      return;
    auto dialog = new QDialog(this);
    dialog->setWindowTitle(loc("Export selection"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto form = new QFormLayout(dialog);
    auto type = new QComboBox;
    for (QString extension : {"png", "bmp", "map", "cpt"})
      type->addItem(extension == "cpt" ? loc("Control points") + " (.cpt)"
                                       : extension.toUpper(),
                    extension);
    auto naming = new QComboBox;
    naming->addItems({loc("Code"), loc("Image name"),
                      loc("Code") + " (" + loc("Image name") + ")",
                      loc("File name"),
                      loc("Code") + " (" + loc("File name") + ")"});
    form->addRow(loc("Images") + " (" + QString::number(rows.size()) + ")",
                 type);
    form->addRow(loc("File name"), naming);
    auto hint = new QLabel;
    hint->setWordWrap(true);
    hint->setMinimumWidth(300);
    form->addRow(hint);
    auto update = [=] {
      auto format = type->currentData().toString();
      naming->setEnabled(format != "cpt");
      QStringList notes;
      if (format == "bmp")
        notes << loc("BMP does not preserve transparency.");
      if (format == "cpt")
        notes << loc("Images without points are skipped.");
      if (rows.size() > 1) {
#ifdef Q_OS_WASM
        notes << loc("Downloads as sprites.zip.");
#else
        notes << loc("Existing files will be skipped.");
#endif
      }
      hint->setText(notes.join(" "));
    };
    connect(type, &QComboBox::currentIndexChanged, dialog, update);
    update();
    auto buttons = new QDialogButtonBox;
    buttons->addButton(loc("Export selection"), QDialogButtonBox::AcceptRole);
    buttons->addButton(loc("Cancel"), QDialogButtonBox::RejectRole);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog,
            [this, dialog, rows, type, naming] {
              auto format = type->currentData().toString();
              int choice = naming->currentIndex();
              dialog->accept();
              Images::exportSelection(this, &status, doc, rows, format, choice, gzipAction->isChecked());
            });
    dialog->open();
  }

  void pasteImage() {
    stop();
    setEnabled(false);
    Images::paste(this, [this](QImage img) {
      setEnabled(true);
      if (img.isNull())
        return status.setText(
            loc("No clipboard image. Check clipboard access."));
      auto before = doc.data();
      if (!Images::append(doc, "Clipboard.png", img))
        return status.setText(loc("Image import failed."));
      remember(std::move(before));
      refresh(int(doc.sprites().size()) - 1);
    });
  }

  void hideEvent(QHideEvent *event) override {
    if (timer.isActive())
      stop();
    QWidget::hideEvent(event);
  }
  void stop() {
    timer.stop();
    play.setText(loc("Animate"));
    if (list.currentRow() >= 0)
      select(list.currentRow());
  }
  void applyAnimation(const Animation::Playback &state) {
    selectionCodes = Animation::codes(doc, selectedRows());
    customCodes = Animation::codes(doc, state.rows);
    looping = state.loop;
    interval = state.ms;
    QSignalBlocker guard(fps);
    fps.setValue(1000.0 / interval);
    play.setEnabled(!state.rows.isEmpty());
  }
  QList<int> playbackRows() const {
    auto rows = selectedRows();
    if (!customCodes.isEmpty() && selectionCodes == Animation::codes(doc, rows)) {
      auto custom = Animation::parse(doc, customCodes);
      if (!custom.isEmpty())
        return custom;
    }
    if (rows.size() < 2) {
      rows.clear();
      for (int i = 0; i < list.count(); ++i)
        rows.append(i);
    }
    return rows;
  }
  void editAnimation() {
    stop();
    Animation::edit(this, doc, {interval, looping, playbackRows()},
                    [this](Animation::Playback state) { applyAnimation(state); });
  }
  void animate() {
    if (timer.isActive())
      return stop();
    frames = playbackRows();
    if (frames.isEmpty())
      return;
    frame = 0;
    play.setText(loc("Stop"));
    timer.start(interval);
    advance();
  }
  void advance() {
    if (frame == frames.size()) {
      if (!looping)
        return stop();
      frame = 0;
    }
    int i = frames[frame];
    auto s = doc.sprites()[i];
    preview.setPixmap(
        QPixmap::fromImage(image(doc.rgba(i), s.width, s.height)
                               .scaled(360, 260, Qt::KeepAspectRatio)));
    status.setText(QString(loc("Frame %1 of %2 • Code %3 • %4"))
                       .arg(frame + 1)
                       .arg(frames.size())
                       .arg(s.code)
                       .arg(QString::fromLatin1(doc.name(i))));
    ++frame;
  }
  void showPoints() {
    if (list.currentRow() < 0)
      return;
    auto pts = doc.points(list.currentRow());
    QSignalBlocker block(point);
    point.setRange(0, std::max(0, int(pts.size()) - 1));
    point.setSuffix(QString(" / %1").arg(pts.size()));
    for (QWidget *w : QList<QWidget *>{&minus, &point, &updatePoint, &x, &y})
      w->setEnabled(!pts.empty());
    auto pix =
        QPixmap::fromImage(current.scaled(360, 260, Qt::KeepAspectRatio));
    if (!pts.empty()) {
      auto pt = pts[point.value()];
      x.setValue(pt.x);
      y.setValue(pt.y);
      QPainter painter(&pix);
      for (int i = 0; i < int(pts.size()); ++i) {
        auto p = pts[i];
        if (p.x >= current.width() || p.y >= current.height())
          continue;
        QPoint center((p.x + .5) * pix.width() / current.width(),
                      (p.y + .5) * pix.height() / current.height());
        painter.setPen(QPen(Qt::black, 4));
        painter.drawEllipse(center, 4, 4);
        painter.setPen(QPen(i == point.value() ? Qt::yellow : Qt::cyan, 2));
        painter.drawEllipse(center, 4, 4);
      }
    } else {
      x.setValue(0);
      y.setValue(0);
    }
    preview.setPixmap(pix);
  }
  void changePoint(int op, Point value = {}) {
    int row = list.currentRow();
    auto pts = doc.points(row);
    int n = point.value();
    if (op > 0) {
      n = pts.size();
      pts.push_back(value);
    } else if (pts.empty())
      return;
    else if (op < 0)
      pts.erase(pts.begin() + n);
    else
      pts[n] = value;
    auto before = doc.data();
    if (!doc.setPoints(row, pts)) {
      status.setText(loc("Point or size limit exceeded."));
      return;
    }
    remember(std::move(before));
    list.currentItem()->setText(label(row));
    showPoints();
    point.setValue(n);
  }
  bool eventFilter(QObject *obj, QEvent *e) override {
    if (obj == &palette && e->type() == QEvent::MouseButtonPress) {
      editPalette();
      return true;
    }
    if (obj == &preview && e->type() == QEvent::MouseButtonPress &&
        !current.isNull() && !timer.isActive()) {
      auto pos = static_cast<QMouseEvent *>(e)->position();
      auto sz = preview.pixmap().size();
      pos -= QPointF((preview.width() - sz.width()) / 2,
                     (preview.height() - sz.height()) / 2);
      if (pos.x() >= 0 && pos.y() >= 0 && pos.x() < sz.width() &&
          pos.y() < sz.height()) {
        changePoint(doc.points(list.currentRow()).empty() ? 1 : 0,
                    {uint16_t(pos.x() * current.width() / sz.width()),
                     uint16_t(pos.y() * current.height() / sz.height())});
      }
    }
    return QWidget::eventFilter(obj, e);
  }
  void select(int i) {
    timer.stop();
    play.setText(loc("Animate"));
    if (i < 0)
      return;
    const auto s = doc.sprites()[i];
    current = image(doc.rgba(i), s.width, s.height);
    code.setValue(s.code);
    showPoints();
    name.setText(QString::fromLatin1(doc.name(i)));
    status.setText(
        (QString("%1   •   %2 × %3 px   •   ") + loc("%4 images"))
            .arg(filename + " • " + depthLabel())
            .arg(s.width)
            .arg(s.height)
            .arg(doc.sprites().size()));
  }
  void refresh(int row) {
    timer.stop();
    play.setText(loc("Animate"));
    list.clear();
    auto colors = doc.palette();
    palette.clear();
    palette.setVisible(!colors.empty());
    if (!colors.empty())
      palette.setPixmap(
          QPixmap::fromImage(image(colors, 16, 16).scaled(96, 96)));
    for (size_t i = 0; i < doc.sprites().size(); ++i) {
      const auto s = doc.sprites()[i];
      auto icon = image(doc.rgba(i), s.width, s.height)
                      .scaled(56, 56, Qt::KeepAspectRatio);
      list.addItem(
          new QListWidgetItem(QIcon(QPixmap::fromImage(icon)), label(i)));
    }
    bool any = list.count() > 0;
    details.setEnabled(any);
    play.setEnabled(list.count() > 1);
    save.setEnabled(true);
    add.setEnabled(!standalone);
    if (any)
      list.setCurrentRow(std::min(row, list.count() - 1));
    else {
      name.clear();
      preview.clear();
      current = QImage();
      status.setText(filename + " • " + loc("Import images"));
    }
    for (auto b : {&png, &apply, &del})
      b->setEnabled(any);
    del.setEnabled(any && !standalone);
    syncActions();
  }

public:
  void openArchive(Archive archive, const QString &path) {
    doc = std::move(archive);
    gzipAction->setChecked(projectWriter && projectWriter->gzip);
    filename = path;
    create.setEnabled(false);
    browse.setEnabled(false);
    refresh(0);
  }
  explicit Editor(AssetTab *writer = nullptr, QTabWidget *host = nullptr)
      : projectWriter(writer), workspace(host) {
    if (writer)
      writer->serialize = [this] {
        return AssetBytes::encode(doc.data(), gzipAction->isChecked());
      };
    setWindowTitle("div-ide");
    auto root = new QVBoxLayout(this);
    root->setContentsMargins(6, 4, 6, 4);
    root->setSpacing(4);
    commands(root);
    group = new QGroupBox("FPG • Graphics archive");
    root->addWidget(group, 1);
    auto layout = new QGridLayout(group);
    layout->setContentsMargins(8, 16, 8, 8);
    auto title = new QLabel("Images");
    layout->addWidget(title, 0, 0);
    auto previewTitle = new QLabel("Preview and control points");
    layout->addWidget(previewTitle, 0, 1, 1, 2);
    captions.push_back([this, title, previewTitle] {
      title->setText(loc("Images"));
      previewTitle->setText(loc("Preview and control points"));
      group->setTitle(standalone ? loc("MAP editor")
                                 : loc("FPG • Graphics archive"));
    });
    setStyleSheet(
        "QToolBar { spacing: 3px; border: 1px solid #a1a6ac; padding: 2px; } "
        "QToolButton { padding: 4px; } QToolButton:hover { background: "
        "#c6e1fc; color: #16283a; } QGroupBox {font-weight: bold;} QListWidget "
        "{border: 1px solid #88919a;} ");
    layout->addWidget(&list, 1, 0);
    auto left = new QVBoxLayout;
    layout->addLayout(left, 2, 0, 2, 1);
    auto row = [](std::initializer_list<QWidget *> widgets) {
      auto box = new QHBoxLayout;
      for (auto w : widgets)
        box->addWidget(w);
      return box;
    };
    format.addItems(formats);
    left->addLayout(row({&format, &create}));
    timer.setTimerType(Qt::PreciseTimer);
    fps.setKeyboardTracking(false);
    fps.setDecimals(3);
    fps.setRange(0.017, 1000);
    fps.setValue(8);
    fps.setSuffix(" fps");
    animationButton.setFixedWidth(36);
    animationButton.setEnabled(false);
    left->addLayout(row({&play, &fps, &animationButton}));
    play.setToolTip(loc("Select multiple images with Shift or Ctrl. A single "
                        "selection plays all."));
    play.setEnabled(false);
    list.setSelectionMode(QAbstractItemView::ExtendedSelection);
    setupDragging();
    preview.installEventFilter(this);
    preview.setAlignment(Qt::AlignCenter);
    preview.setToolTip(loc("Click to place the active point."));
    auto panel = new QVBoxLayout(&details);
    panel->setContentsMargins(0, 0, 0, 0);
    code.setRange(1, 999);

    x.setRange(0, 65535);
    y.setRange(0, 65535);
    x.setPrefix("X ");
    y.setPrefix("Y ");
    panel->addLayout(row({&code, &codeButton, &plus, &minus}));
    panel->addLayout(row({&point, &x, &y, &updatePoint}));
    details.setEnabled(false);
    layout->addWidget(&details, 2, 1, 1, 2);
    connect(&create, &QPushButton::clicked, this, [this] {
      Archive incoming;
      if (projectWriter || !incoming.create(signatures[format.currentIndex()].toStdString()))
        return;
      QSet<QString> names;
      for (int i = 0; workspace && i < workspace->count(); ++i)
        names.insert(at(workspace, i)->filename.toCaseFolded());
      QString title = "new.fpg";
      for (int n = 2; names.contains(title); ++n)
        title = QString("new-%1.fpg").arg(n);
      installDocument(std::move(incoming), title, false, false);
    });
    connect(&codeButton, &QPushButton::clicked, this, [this] {
      int i = list.currentRow();
      auto before = doc.data();
      if (!doc.setCode(i, code.value())) {
        status.setText(
            loc("Code already in use. Choose another from 1 to 999."));
        return;
      }
      remember(std::move(before));
      list.currentItem()->setText(label(i));
      status.setText(loc("Code updated."));
    });
    connect(&point, &QSpinBox::valueChanged, this, [this] { showPoints(); });
    connect(&plus, &QPushButton::clicked, this, [this] {
      changePoint(
          1, {uint16_t(current.width() / 2), uint16_t(current.height() / 2)});
    });
    connect(&minus, &QPushButton::clicked, this, [this] { changePoint(-1); });
    connect(&updatePoint, &QPushButton::clicked, this, [this] {
      changePoint(0, {uint16_t(x.value()), uint16_t(y.value())});
    });
    connect(&play, &QPushButton::clicked, this, &Editor::animate);
    connect(&timer, &QTimer::timeout, this, &Editor::advance);
    connect(&fps, &QDoubleSpinBox::valueChanged, this, [this](double v) {
      interval = qRound(1000.0 / v);
      timer.setInterval(interval);
    });
    layout->addWidget(&preview, 1, 1, 1, 2, Qt::AlignCenter);
    left->insertWidget(0, &palette, 0, Qt::AlignCenter);
    layout->addWidget(&name, 3, 1);
    layout->addWidget(&apply, 3, 2);
    layout->addWidget(&add, 4, 0);
    layout->addWidget(&del, 4, 1, 1, 2);
    root->addWidget(&status);
    status.setFrameStyle(QFrame::Panel | QFrame::Sunken);
    status.setMargin(3);
    layout->setRowStretch(1, 1);
    layout->setColumnStretch(0, 2);
    layout->setColumnStretch(1, 3);
    status.setText(loc("Open a 1, 8, 16, 24 or 32-bit FPG."));
    changeView(1);
    name.setMaxLength(31);
    for (auto b : {&save, &png, &apply, &add, &del})
      b->setEnabled(false);
    syncActions();
    connect(&add, &QPushButton::clicked, this, [this] {
      beginImport();
      chooseFiles(this, FilePicker::Images,
                  [this](const QString &path, const QByteArray &bytes) {appendImage(path,bytes);},
                  [this]{endImport();});
    });
    connect(&del, &QPushButton::clicked, this, [this] {
      int i = list.currentRow();
      auto before = doc.data();
      if (doc.remove(i)) {
        remember(std::move(before));
        refresh(i);
      }
    });
    connect(&browse, &QPushButton::clicked, this,
            [this] { chooseFile(false); });
    connect(&list, &QListWidget::currentRowChanged, this, &Editor::select);
    connect(&apply, &QPushButton::clicked, this, [this] {
      auto text = name.text().trimmed();
      int i = list.currentRow();
      auto before = doc.data();
      if (QString::fromLatin1(text.toLatin1()) != text ||
          !doc.rename(i, text.toLatin1().toStdString())) {
        status.setText(loc("Use 1 to 31 Latin-1 characters."));
        return;
      }
      remember(std::move(before));
      list.currentItem()->setText(label(i));
      status.setText(loc("Name changed. Save a copy of the FPG."));
    });
    connect(&save, &QPushButton::clicked, this, [this] {
      if (projectWriter) {
        projectWriter->onSave();
        return;
      }
      if (standalone) {
        saveMap();
        return;
      }
      auto bytes = AssetBytes::encode(doc.data(), gzipAction->isChecked());
      if (bytes.isEmpty())
        return status.setText(loc("Export failed."));
      saveDocument(bytes, "edited-" + filename);
    });
    connect(&png, &QPushButton::clicked, this, [this] {
      stop();
      Images::exportSelection(this,&status,doc,selectedRows(),"png",Images::Code);
    });
    for (auto button : {&create, &apply, &add, &del, &codeButton, &plus, &minus,
                        &updatePoint}) {
      captions.push_back(
          [button, key = button->text()] { button->setText(loc(key)); });
    }
    captions.push_back([this] {
      list.setToolTip(loc("Drag to reorder or drop on another FPG tab. Hold Shift to move."));
      animationButton.setToolTip(loc("Animation editor"));
      play.setToolTip(loc("Select multiple images with Shift or Ctrl. A single "
                          "selection plays all."));
      preview.setToolTip(loc("Click to place the active point."));
      palette.setToolTip(loc("Click to edit the palette"));
    });
    Language::onChange(this, [this] { translateUi(); });
    translateUi();
    resize(950, 720);
  }
};
class Workspace final : public QTabWidget {
  bool exiting = false;
  void blank() { addTab(new Editor(nullptr, this), "div-ide"); }
  void confirm(QString title, std::function<void()> discard) {
    auto box =
        new QMessageBox(QMessageBox::Warning, title, loc("Discard changes?"),
                        QMessageBox::Yes | QMessageBox::Cancel, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setDefaultButton(QMessageBox::Cancel);
    box->button(QMessageBox::Yes)->setText(loc("Yes"));
    box->button(QMessageBox::Cancel)->setText(loc("Cancel"));
    connect(box, &QDialog::finished, this, [discard](int result) {
      if (result == QMessageBox::Yes)
        discard();
    });
    box->open();
  }
  void closeTab(int i) {
    if (i < 0)
      return;
    auto page = static_cast<Editor *>(widget(i));
    if (!page || !page->isEnabled())
      return;
    auto discard = [this, page = QPointer<Editor>(page)] {
      if (!page || indexOf(page) < 0)
        return;
      removeTab(indexOf(page));
      page->deleteLater();
      if (!count())
        blank();
    };
    if (page->modified())
      confirm(page->filename, discard);
    else
      discard();
  }
  void closeEvent(QCloseEvent *event) override {
    if (!exiting) {
      QStringList changed;
      for (int i = 0; i < count(); ++i) {
        auto editor = static_cast<Editor *>(widget(i));
        if (editor->modified())
          changed << editor->filename;
      }
      if (!changed.isEmpty()) {
        event->ignore();
        confirm(changed.join(", "), [this] {
          exiting = true;
          close();
        });
        return;
      }
    }
    event->accept();
  }

public:
  Workspace() {
    setAcceptDrops(true);
    installFileDrops([this](QPoint global) -> FileBatch {
      auto root = QApplication::activeModalWidget();
      if (!root)
        root = this;
      auto hit = root->childAt(root->mapFromGlobal(global));
      for (auto widget = hit; widget; widget = widget->parentWidget()) {
        if (auto editor = dynamic_cast<Editor *>(widget))
          return editor->isEnabled() ? editor->droppedFiles() : FileBatch{};
        if (auto bar = qobject_cast<QTabBar *>(widget)) {
          auto group = qobject_cast<QTabWidget *>(bar->parentWidget());
          int i = bar->tabAt(bar->mapFromGlobal(global));
          if (!group || i < 0)
            return {};
          auto editor = Editor::at(group, i);
          return editor && editor->isEnabled() ? editor->droppedFiles() : FileBatch{};
        }
        if (widget == root)
          break;
      }
      return {};
    });
    setDocumentMode(true);
    setTabPosition(South);
    setMovable(true);
    setTabsClosable(true);
    setTabBarAutoHide(true);
    connect(this, &QTabWidget::tabCloseRequested, this, &Workspace::closeTab);
    connect(this, &QTabWidget::currentChanged, this, [this](int i) {
      if (i < 0)
        return;
      auto editor = static_cast<Editor *>(widget(i));
      editor->syncActions();
    });
    blank();
    resize(950, 720);
  }
};

bool AssetTab::load(const QByteArray &data) {
  if (data.size() > Archive::maxBytes)
    return false;
  gzip = storedGzip = AssetBytes::compressed(data);
  const auto ext = QFileInfo(AssetBytes::basePath(path)).suffix().toLower();
  Bytes bytes(data.begin(), data.end());
  setObjectName("projectAsset");
  setWidgetResizable(true);
  setFrameShape(QFrame::NoFrame);
  if (ext == "fnt" || ext == "fnx") {
    BitmapFont font;
    if (!font.open(bytes))
      return false;
    setWidget(fontTab(this, std::move(font)));
  } else if (ext == "map") {
    auto doc = std::make_shared<Archive>();
    if (!doc->openMap(bytes) || doc->sprites().empty())
      return false;
    const auto sprite = doc->sprites().front();
    auto editor =
        new MapEditor(image(doc->rgba(0), sprite.width, sprite.height),
                      doc->bits(), this, this);
    editor->projectChanged = [this] { changed(); };
    serialize = [this, doc, editor]() -> QByteArray {
      auto img = editor->resultImage();
      if (!doc->replacePixels(
              0, Bytes(img.constBits(), img.constBits() + img.sizeInBytes())))
        return {};
      return AssetBytes::encode(doc->exportMap(0), gzip);
    };
    setWidget(editor);
  } else {
    Archive doc;
    if (ext != "fpg" || !doc.open(std::move(bytes)))
      return false;
    auto editor = new Editor(this);
    imageDrop = [editor]{return editor->droppedFiles();};
    editor->openArchive(std::move(doc), path);
    setWidget(editor);
  }
  widget()->setObjectName("assetBody");
  return true;
}

int runEditor(int argc, char **argv) {
  QApplication app(argc, argv);
  QCoreApplication::setApplicationName("div-ide");
  QGuiApplication::setApplicationDisplayName("div-ide");
#ifdef Q_OS_WASM
  EM_ASM({ document.title = 'div-ide'; });
#endif
  Language::init();
#ifdef Q_OS_WASM
  const bool classic = EM_ASM_INT({
    return new URLSearchParams(location.search).get('classic') === '1' ? 1 : 0;
  });
  QStringList paths;
#else
  auto paths = app.arguments().mid(1);
  const bool classic = paths.removeAll("--classic") > 0;
#endif
  if (classic) {
    Workspace editor;
    editor.show();
    return app.exec();
  }
  openIde(paths);
  return app.exec();
}
