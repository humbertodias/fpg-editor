#include "prgeditor.h"
#include "assetbytes.h"
#include "bennupanel.h"
#include "bitmapfont.h"
#include "compressiontag.h"
#include "fonteditor.h"
#include "idestyle.h"
#include "import.h"
#include "language.h"
#include "projectasset.h"
#include "projectfolder.h"
#include "projecttemplate.h"
#include "projecttree.h"

namespace {
class PrgEditor final : public QDialog {
  BennuPanel *bennu = nullptr;
  QTabWidget *tabs = new QTabWidget;
  QLineEdit *query = new QLineEdit, *replacement = new QLineEdit;
  QCheckBox *matchCase = Language::text(new QCheckBox, "Match case"),
            *whole = Language::text(new QCheckBox, "Whole words");
  QComboBox *input = new QComboBox, *output = new QComboBox;
  QLabel *position = new QLabel, *feedback = new QLabel;
  QWidget *search = new QWidget;
  int serial = 0;
  QPointer<PrgPage> starter;
  void removeStarter() {
    if (!starter || tabs->count() < 2 || starter == page())
      return;
    auto blank = starter.data();
    starter.clear();
    if (blank->path.isEmpty() && blank->document()->isEmpty() &&
        !blank->document()->isModified() && blank->breakpoints.isEmpty()) {
      tabs->removeTab(tabs->indexOf(blank));
      blank->deleteLater();
    }
  }
  PrgPage *page() const {
    return dynamic_cast<PrgPage *>(tabs->currentWidget());
  }
  void error(QString text) {
    auto box = new QMessageBox(QMessageBox::Warning, loc("PRG editor"), text,
                               QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
  }
  QString feedbackKey;
  int feedbackCount = 0;
  void setFeedback(QString key, int count = 0) {
    feedbackKey = key;
    feedbackCount = count;
    feedback->setText(key.contains("%1") ? loc(key).arg(count) : loc(key));
  }
  void updateStatus() {
    auto p = page();
    if (!p)
      return;
    auto c = p->textCursor();
    position->setText(loc("Line %1, column %2")
                          .arg(c.blockNumber() + 1)
                          .arg(c.positionInBlock() + 1) +
                      "  •  " + p->lineEnding());
    QSignalBlocker guard(output);
    output->setCurrentIndex(p->encoding);
    tabs->setTabText(tabs->currentIndex(),
                     p->filename + (p->document()->isModified() ? " *" : ""));
    tabs->setTabToolTip(tabs->currentIndex(),
                        p->path.isEmpty() ? p->filename : p->path);
  }
  void add(QString name = {}, QByteArray bytes = {}, QString path = {}) {
    auto p = new PrgPage;
    int encoding = input->currentIndex() - 1;
#ifdef Q_OS_WASM
    if (bennu && !path.isEmpty() && bennu->restoredEncoding() >= 0)
      encoding = bennu->restoredEncoding();
#endif
    if (!name.isEmpty() && !p->loadBytes(bytes, encoding)) {
      delete p;
      error(loc("Cannot open file. Check encoding and size."));
      return;
    }
    p->filename = name.isEmpty() ? QString("program%1.prg").arg(++serial)
                                 : QFileInfo(name).fileName();
    p->path = path;
#ifndef Q_OS_WASM
    if (path.isEmpty() && QFileInfo(name).isAbsolute() &&
        QFileInfo(name).isFile())
      p->path = name;
#endif
    connect(p, &QPlainTextEdit::cursorPositionChanged, this,
            [this] { updateStatus(); });
    connect(p, &QPlainTextEdit::modificationChanged, this,
            [this] { updateStatus(); });
#ifdef Q_OS_WASM
    if (bennu && !path.isEmpty())
      bennu->track(p);
#endif
    if (bennu)
      bennu->attachCode(p);
    tabs->addTab(p, p->filename);
    tabs->setCurrentWidget(p);
    p->setFocus();
    updateStatus();
  }
#ifndef Q_OS_WASM
#include "desktopproject.inc"
#endif
#include "idedocuments.inc"
  void openFiles() {
#ifdef Q_OS_WASM
    chooseFiles(this, FilePicker::Documents,
                [this](const QString &path, const QByteArray &bytes) {
                  openDocument(path, bytes);
                },
                []{});
#else
    for (auto path : QFileDialog::getOpenFileNames(
             this, loc("Open"), {},
             "BennuGD (*.prg *.PRG *.inc *.INC *.fpg *.FPG *.map *.MAP *.fnt "
             "*.FNT *.fnx *.FNX *.gz *.GZ)"))
      openDocument(path, {});
#endif
  }
  void save(bool as) {
    if (auto asset = dynamic_cast<AssetTab *>(tabs->currentWidget())) {
#ifdef Q_OS_WASM
      if (!asset->loose) {
        bennu->saveProject();
        return;
      }
#endif
      saveStandalone(asset, as);
      return;
    }
#ifdef Q_OS_WASM
    if (!page() && bennu) {
      bennu->saveProject();
      return;
    }
#endif
    auto p = page();
    if (!p)
      return;
    QByteArray bytes;
    if (!p->serialize(bytes)) {
      error(loc("Cannot save with this encoding. Use UTF-8."));
      return;
    }
#ifdef Q_OS_WASM
    if (bennu && !as && !p->path.isEmpty()) {
      bennu->saveProject();
      return;
    }
    auto send = [this, p, bytes](QString name) {
      name = QFileInfo(name.trimmed()).fileName();
      if (name.isEmpty())
        return;
      if (QFileInfo(name).suffix().isEmpty())
        name += ".prg";
      if (p->path.isEmpty())
        p->filename = name;
      updateStatus();
      QFileDialog::saveFileContent(bytes, name, this);
      // Qt cannot confirm a browser download. Retain the dirty marker.
      setFeedback("Download requested. Check the saved file.");
    };
    if (!as) {
      send(p->filename);
      return;
    }
    auto dialog = new QInputDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(loc("Save as"));
    dialog->setLabelText(loc("File name"));
    dialog->setTextValue(p->filename);
    dialog->setOkButtonText(loc("Save"));
    dialog->setCancelButtonText(loc("Cancel"));
    connect(dialog, &QInputDialog::textValueSelected, this, send);
    dialog->open();
    QTimer::singleShot(0, dialog, [dialog] {
      if (auto field = dialog->findChild<QLineEdit *>()) {
        field->setFocus();
        field->selectAll();
      }
    });
#else
    auto path = p->path;
    if (as || path.isEmpty())
      path = QFileDialog::getSaveFileName(this, loc("Save as"),
                                          path.isEmpty() ? p->filename : path,
                                          "BennuGD (*.prg *.inc)");
    if (path.isEmpty())
      return;
    if (QFileInfo(path).suffix().isEmpty())
      path += ".prg";
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
        !file.commit()) {
      error(file.errorString());
      return;
    }
    p->path = path;
    if (!p->breakpoints.isEmpty())
      p->updatePoints();
    p->filename = QFileInfo(path).fileName();
    p->document()->setModified(false);
    updateStatus();
    includeSavedFile(path);
#endif
  }
  void confirm(QString names, std::function<void()> action) {
    if (names.isEmpty()) {
      action();
      return;
    }
    auto box = new QMessageBox(QMessageBox::Question, loc("PRG editor"),
                               loc("Discard changes?") + "\n" + names,
                               QMessageBox::Yes | QMessageBox::Cancel, this);
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->button(QMessageBox::Yes)->setText(loc("Yes"));
    box->button(QMessageBox::Cancel)->setText(loc("Cancel"));
    box->setDefaultButton(QMessageBox::Cancel);
    connect(box, &QDialog::finished, this, [action](int result) {
      if (result == QMessageBox::Yes)
        action();
    });
    box->open();
  }
  // Name of an unsaved document tab, empty when saved. Tabs that are not
  // documents return a null string and are never closed.
  QString unsavedName(QWidget *widget) const {
    if (auto source = dynamic_cast<PrgPage *>(widget))
      return source->document()->isModified() ? source->filename : QString("");
    if (auto asset = dynamic_cast<AssetTab *>(widget))
      return asset->dirty ? asset->path : QString("");
    return {};
  }
  // Ask once for every unsaved tab, then close them all together.
  void closeTabs(const QList<QWidget *> &widgets) {
    QList<QPointer<QWidget>> closing;
    QStringList dirty;
    for (auto widget : widgets) {
      auto name = unsavedName(widget);
      if (name.isNull())
        continue;
      closing << widget;
      if (!name.isEmpty())
        dirty << name;
    }
    if (closing.isEmpty())
      return;
    confirm(dirty.join("\n"), [this, closing] {
      for (const auto &widget : closing) {
        if (!widget || tabs->indexOf(widget) < 0)
          continue;
        tabs->removeTab(tabs->indexOf(widget));
        widget->deleteLater();
      }
#ifndef Q_OS_WASM
      refreshTree();
#else
      if (bennu)
        bennu->scheduleSave();
#endif
    });
  }
  void closeTab(int i) {
    if (auto widget = tabs->widget(i))
      closeTabs({widget});
  }
  enum class Closing { Others, Right, Saved, All };
  QList<QWidget *> tabsToClose(int index, Closing which) const {
    QList<QWidget *> result;
    for (int i = 0; i < tabs->count(); ++i) {
      auto widget = tabs->widget(i);
      auto unsaved = unsavedName(widget);
      if (unsaved.isNull())
        continue;
      bool pick = which == Closing::All ||
                  (which == Closing::Others && i != index) ||
                  (which == Closing::Right && i > index) ||
                  (which == Closing::Saved && unsaved.isEmpty());
      if (pick)
        result << widget;
    }
    return result;
  }
  void tabMenu(QPoint position) {
    auto bar = tabs->tabBar();
    int index = bar->tabAt(position);
    if (index < 0)
      return;
    auto menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // The tabs can change while the menu is open: keep guarded pointers.
    auto item = [this, menu](QString label, QString name,
                             const QList<QWidget *> &widgets) {
      QList<QPointer<QWidget>> guarded(widgets.begin(), widgets.end());
      auto a = menu->addAction(loc(label), this, [this, guarded] {
        QList<QWidget *> alive;
        for (const auto &widget : guarded)
          if (widget)
            alive << widget;
        closeTabs(alive);
      });
      a->setObjectName(name);
      a->setEnabled(!widgets.isEmpty());
    };
    item("Close", "closeThisTab", {tabs->widget(index)});
    item("Close others", "closeOtherTabs", tabsToClose(index, Closing::Others));
    item("Close to the right", "closeTabsRight", tabsToClose(index, Closing::Right));
    menu->addSeparator();
    item("Close saved", "closeSavedTabs", tabsToClose(index, Closing::Saved));
    item("Close all", "closeAllTabs", tabsToClose(index, Closing::All));
    menu->popup(bar->mapToGlobal(position));
  }
  void reject() override {
    if (search->isVisible()) {
      search->hide();
      if (page())
        page()->setFocus();
      return;
    }
    QStringList names;
    for (int i = 0; i < tabs->count(); ++i) {
      auto p = dynamic_cast<PrgPage *>(tabs->widget(i));
      if (p && p->document()->isModified())
        names << p->filename;
      if (auto asset = dynamic_cast<AssetTab *>(tabs->widget(i));
          asset && asset->dirty)
        names << asset->path;
    }
    confirm(names.join("\n"), [this] { QDialog::reject(); });
  }
  QTextDocument::FindFlags flags() const {
    QTextDocument::FindFlags result;
    if (matchCase->isChecked())
      result |= QTextDocument::FindCaseSensitively;
    if (whole->isChecked())
      result |= QTextDocument::FindWholeWords;
    return result;
  }
  void showSearch(bool replace) {
    if (!page())
      return;
    auto selection = page()->textCursor().selectedText();
    if (!selection.isEmpty() && !selection.contains(QChar::ParagraphSeparator))
      query->setText(selection);
    search->show();
    auto focus = replace && !query->text().isEmpty() ? replacement : query;
    focus->setFocus();
    focus->selectAll();
  }
  void find(bool back) {
    if (!page())
      return;
    if (query->text().isEmpty()) {
      showSearch(false);
      return;
    }
    auto opts = flags();
    if (back)
      opts |= QTextDocument::FindBackward;
    setFeedback(page()->findText(query->text(), opts) ? QString() : "No match");
  }

public:
  PrgEditor(QWidget *parent, QString name, QByteArray bytes) : QDialog(parent) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle("div-ide");
    setObjectName("ide");
    setStyleSheet(ideStyle);
    tabs->setObjectName("documents");
    tabs->tabBar()->setObjectName("documentBar");
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(7, 6, 7, 6);
    auto menus = new QMenuBar(this);
    menus->setNativeMenuBar(QGuiApplication::platformName() == "cocoa");
    menus->setObjectName("mainMenus");
    layout->addWidget(menus);
    if (!menus->isNativeMenuBar())
      menus->show();
    auto menu = [menus](QString label) {
      auto popup = Language::menu(menus->addMenu(QString()), label);
      popup->setObjectName(label);
      return popup;
    };
    auto action = [this](QMenu *parent, QString label, QKeySequence key,
                         auto fn) {
      auto a = Language::text(parent->addAction(QString(), this, fn), label);
      a->setObjectName(label);
      if (!key.isEmpty()) {
        a->setShortcut(key);
        addAction(a);
      }
      return a;
    };
    auto file = menu("File");
    action(file, "Open files…", QKeySequence::Open, [this] { openFiles(); });
#ifndef NO_BENNU_WEB
    auto folderAction = action(file, "Open folder as project…", {}, [this] {
#ifdef Q_OS_WASM
      bennu->openProjectFolder();
#else
      chooseProjectFolder();
#endif
    });
    folderAction->setObjectName("openProjectFolder");
#endif
    file->addSeparator();
    setupDocuments(file);
    file->addSeparator();
    auto saveAction =
        action(file, "Save", QKeySequence::Save, [this] { save(false); });
    auto saveAs =
        action(file, "Save as", QKeySequence::SaveAs, [this] { save(true); });
    file->addSeparator();
    auto closeAction = action(file, "Close tab", QKeySequence::Close,
                              [this] { closeTab(tabs->currentIndex()); });
    auto closeAll = action(file, "Close all tabs", {}, [this] {
      closeTabs(tabsToClose(-1, Closing::All));
    });

    auto edit = menu("Edit");
    action(edit, "Undo", QKeySequence::Undo, [this] { page()->undo(); });
    action(edit, "Redo", QKeySequence::Redo, [this] { page()->redo(); });
    edit->addSeparator();
    action(edit, "Cut", QKeySequence::Cut, [this] { page()->cut(); });
    action(edit, "Copy", QKeySequence::Copy, [this] { page()->copy(); });
    action(edit, "Paste", QKeySequence::Paste, [this] { page()->paste(); });
    action(edit, "Select all", QKeySequence::SelectAll,
           [this] { page()->selectAll(); });
    edit->addSeparator();
    action(edit, "Find", QKeySequence::Find, [this] { showSearch(false); });
    action(edit, "Replace", QKeySequence("Ctrl+H"),
           [this] { showSearch(true); });
    action(edit, "Find next", Qt::Key_F3, [this] { find(false); });
    action(edit, "Find previous", QKeySequence("Shift+F3"),
           [this] { find(true); });
    auto textActions = edit->actions();

    auto code = menu("Code");
    textActions << action(code, "Toggle comment", QKeySequence("Ctrl+/"),
                          [this] { page()->toggleComment(); });
    textActions << action(code, "Complete", QKeySequence("Ctrl+Space"),
                          [this] { page()->complete(); });
    tabs->setTabsClosable(true);
    tabs->setMovable(true);
    tabs->setElideMode(Qt::ElideNone);
    tabs->setUsesScrollButtons(true);
    tabs->setDocumentMode(true);
    auto workspace = new QSplitter;
    workspace->setChildrenCollapsible(false);
    workspace->addWidget(tabs);
    layout->addWidget(workspace, 1);
#ifndef NO_BENNU_WEB
    bennu = new BennuPanel(tabs, this);
    layout->addWidget(bennu);
    auto project = menu("Project");
    auto buildRow = tabs->cornerWidget();
#ifdef Q_OS_WASM
    action(project, "Projects", QKeySequence("Ctrl+Shift+O"),
           [this] { bennu->projectDialog(); });
    workspace->insertWidget(0, bennu->explorer());
    bennu->openSource = [this](QString path, QByteArray bytes) {
      add(path, bytes, path);
    };
#else
    workspace->insertWidget(0, desktopExplorer(layout));
#endif
    auto createProject = file->findChild<QAction *>("newProject");
    project->addAction(createProject);
    project->addAction(folderAction);
    for (auto popup : {file, project})
      connect(popup, &QMenu::aboutToShow, this,
              [this, createProject, folderAction] {
                createProject->setEnabled(!bennu->busy());
                folderAction->setEnabled(!bennu->busy());
              });
    project->addSeparator();
    for (auto button : buildRow->findChildren<QPushButton *>()) {
      auto item =
          project->addAction(button->text(), button, &QPushButton::click);
      auto sync = [item, button] {
        auto text = button->text();
        if (!button->shortcut().isEmpty())
          text += "\t" + button->shortcut().toString(QKeySequence::NativeText);
        item->setText(text);
        item->setEnabled(button->isEnabled());
      };
      connect(project, &QMenu::aboutToShow, item, sync);
      Language::onChange(item, sync);
    }
    code->addSeparator();
    bennu->initNavigation(code, menu("Debug"));
    workspace->addWidget(bennu->playerPane());
    workspace->setStretchFactor(1, 1);
    workspace->setHandleWidth(4);
    workspace->setSizes({208, 625, 385});
#endif
    auto choices = menu("Language");
    auto group = new QActionGroup(choices);
    for (int i = 0; i < Language::names.size(); ++i) {
      auto choice = choices->addAction(Language::names[i], this, [i] { Language::choose(i); });
      group->addAction(choice);
      choice->setCheckable(true);
      choice->setChecked(Language::active == i);
      Language::onChange(choice, [choice, i] { choice->setChecked(Language::active == i); });
    }
    connect(tabs, &QTabWidget::tabCloseRequested, this, &PrgEditor::closeTab);
    tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabs->tabBar(), &QWidget::customContextMenuRequested, this,
            &PrgEditor::tabMenu);
    connect(tabs, &QTabWidget::currentChanged, this,
            [this, textActions, saveAs, saveAction, closeAction, closeAll] {
              closeAction->setEnabled(tabs->currentWidget() != nullptr);
              closeAll->setEnabled(tabs->currentWidget() != nullptr);
              saveAction->setEnabled(tabs->currentWidget() != nullptr);
              if (starter)
                QTimer::singleShot(0, this, [this] { removeStarter(); });
              auto asset = dynamic_cast<AssetTab *>(tabs->currentWidget());
              saveAs->setEnabled(
                  page() || (asset && (asset->loose ||
                                       QFileInfo(asset->path).isAbsolute())));
#ifndef Q_OS_WASM
              QTimer::singleShot(0, this, [this] { refreshTree(); });
#endif
              for (auto a : textActions)
                a->setEnabled(page() != nullptr);
              if (!page()) {
                search->hide();
                position->clear();
              }
              output->setEnabled(page() != nullptr);
              setFeedback({});
              updateStatus();
            });
    search->setObjectName("sourceSearch");
    auto panel = new QGridLayout(search);
    panel->setContentsMargins(0, 0, 0, 0);
    Language::onChange(this, [this] {
      query->setPlaceholderText(loc("Find"));
      replacement->setPlaceholderText(loc("Replace"));
      setFeedback(feedbackKey, feedbackCount);
      updateStatus();
    });
    query->setPlaceholderText(loc("Find"));
    replacement->setPlaceholderText(loc("Replace"));
    panel->addWidget(query, 0, 0);
    panel->addWidget(replacement, 1, 0);
    panel->setColumnStretch(0, 1);
    auto button = [this, panel](int row, int col, QString title, auto fn) {
      auto b = Language::text(new QPushButton, title);
      b->setAutoDefault(false);
      panel->addWidget(b, row, col);
      connect(b, &QPushButton::clicked, this, fn);
    };
    button(0, 1, "Previous", [this] { find(true); });
    button(0, 2, "Next", [this] { find(false); });
    auto once = [this] {
      setFeedback(
          page()->replaceOne(query->text(), replacement->text(), flags())
              ? QString()
              : "No match");
    };
    button(1, 1, "Replace", once);
    button(1, 2, "Replace all", [this] {
      int count =
          page()->replaceAll(query->text(), replacement->text(), flags());
      setFeedback("Replacements: %1", count);
    });
    panel->addWidget(matchCase, 0, 3);
    panel->addWidget(whole, 1, 3);
    button(0, 4, "Close", [this] {
      search->hide();
      page()->setFocus();
    });
    connect(query, &QLineEdit::returnPressed, this, [this] { find(false); });
    connect(replacement, &QLineEdit::returnPressed, this, once);
    layout->addWidget(search);
    search->hide();
    auto footer = new QHBoxLayout;
    layout->addLayout(footer);
    QStringList encodings = {"UTF-8", "CP850", "ISO-8859-1", "ISO-8859-15"};
    input->addItem("Auto");
    input->addItems(encodings);
    output->addItems(encodings);
    footer->addWidget(position);
#ifdef Q_OS_WASM
    if (bennu)
      footer->addWidget(bennu->saveStatus);
#endif
    feedback->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footer->addWidget(feedback, 1);
    footer->addWidget(Language::text(new QLabel, "Open as"));
    footer->addWidget(input);
    footer->addWidget(Language::text(new QLabel, "Encoding"));
    footer->addWidget(output);
    connect(output, &QComboBox::activated, this, [this](int index) {
      if (page() && page()->encoding != index) {
        page()->encoding = PrgPage::Encoding(index);
        page()->document()->setModified(true);
      }
    });
    add(name, bytes);
    if (!page())
      add();
    resize(
        QSize(1380, 890).boundedTo(screen()->availableSize() - QSize(24, 48)));
    QTimer::singleShot(0, this, [this] {
      if (page())
        page()->setFocus();
    });
  }
  void launch(const QStringList &paths) {
    starter = page();
    if (starter)
      connect(starter, &QPlainTextEdit::textChanged, this,
              [this] { starter.clear(); });
    setWindowFlags(Qt::Window);
    installIdeDrops();
    showMaximized();
#ifndef Q_OS_WASM
    for (auto path : paths) {
      auto info = QFileInfo(path);
      if (info.isDir())
        openFolder(info.absoluteFilePath());
      else
        openDocument(info.absoluteFilePath(), {});
    }
#endif
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (!parentWidget() && event->key() == Qt::Key_Escape &&
        !search->isVisible()) {
      event->accept();
      return;
    }
    QDialog::keyPressEvent(event);
  }
};
} // namespace
void showPrgEditor(QWidget *parent, const QString &name,
                   const QByteArray &data) {
  (new PrgEditor(parent, name, data))->open();
}

QDialog *openIde(const QStringList &paths) {
  auto ide = new PrgEditor(nullptr, {}, {});
  ide->launch(paths);
  return ide;
}
