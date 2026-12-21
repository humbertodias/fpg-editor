#include "prgeditor.h"
#include "bennupanel.h"
#include "language.h"
#include "projectasset.h"

namespace {
class PrgEditor final : public QDialog {
  BennuPanel *bennu = nullptr;
  QTabWidget *tabs = new QTabWidget;
  QLineEdit *query = new QLineEdit, *replacement = new QLineEdit;
  QCheckBox *matchCase = new QCheckBox(loc("Match case")),
            *whole = new QCheckBox(loc("Whole words"));
  QComboBox *input = new QComboBox, *output = new QComboBox;
  QLabel *position = new QLabel, *feedback = new QLabel;
  QWidget *search = new QWidget;
  int serial = 0;
  PrgPage *page() const {
    return dynamic_cast<PrgPage *>(tabs->currentWidget());
  }
  void error(QString text) {
    auto box = new QMessageBox(QMessageBox::Warning, loc("PRG editor"), text,
                               QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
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
  void openFiles() {
#ifdef Q_OS_WASM
    QFileDialog::getOpenFileContent(
        "BennuGD (*.prg *.PRG *.inc *.INC)",
        [guard = QPointer<PrgEditor>(this)](QString name, QByteArray data) {
          if (guard && !name.isEmpty())
            guard->add(name, data);
        },
        this);
#else
    for (auto path : QFileDialog::getOpenFileNames(
             this, loc("Open PRG"), {}, "BennuGD (*.prg *.PRG *.inc *.INC)")) {
      QFile file(path);
      if (file.size() > 16 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
        error(loc("Cannot open file. Check encoding and size."));
        continue;
      }
      add(path, file.readAll(), path);
    }
#endif
  }
  void save(bool as) {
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
      feedback->setText(loc("Download requested. Check the saved file."));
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
  void closeTab(int i) {
    auto p = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (auto asset = dynamic_cast<AssetTab *>(tabs->widget(i))) {
      confirm(asset->dirty ? asset->path : QString(), [this, asset] {
        tabs->removeTab(tabs->indexOf(asset));
        asset->deleteLater();
#ifdef Q_OS_WASM
        if (bennu)
          bennu->scheduleSave();
#endif
        if (!tabs->count())
          add();
      });
      return;
    }
    if (!p)
      return;
    confirm(p->document()->isModified() ? p->filename : QString(), [this, p] {
      tabs->removeTab(tabs->indexOf(p));
      p->deleteLater();
#ifdef Q_OS_WASM
      if (bennu)
        bennu->scheduleSave();
#endif
      if (!tabs->count())
        add();
    });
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
    feedback->setText(page()->findText(query->text(), opts) ? QString()
                                                            : loc("No match"));
  }

public:
  PrgEditor(QWidget *parent, QString name, QByteArray bytes) : QDialog(parent) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(loc("PRG editor") + " • BennuGD");
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(7, 6, 7, 6);
    auto tools = new QToolBar;
    layout->addWidget(tools);
    auto action = [this, tools](QString label, QKeySequence key, auto fn) {
      auto a = tools->addAction(loc(label));
      a->setShortcut(key);
      connect(a, &QAction::triggered, this, fn);
      return a;
    };
    action("New", QKeySequence::New, [this] { add(); });
    action("Open", QKeySequence::Open, [this] { openFiles(); });
    action("Save", QKeySequence::Save, [this] { save(false); });
    QList<QAction *> textActions;
    const int firstText = tools->actions().size();
    action("Save as", QKeySequence::SaveAs, [this] { save(true); });
    tools->addSeparator();
    action("Undo", {}, [this] { page()->undo(); });
    action("Redo", {}, [this] { page()->redo(); });
    action("Toggle comment", QKeySequence("Ctrl+/"),
           [this] { page()->toggleComment(); });
    action("Complete", QKeySequence("Ctrl+Space"),
           [this] { page()->complete(); });
    tools->addSeparator();
    action("Find", QKeySequence::Find, [this] { showSearch(false); });
    action("Replace", QKeySequence("Ctrl+H"), [this] { showSearch(true); });
    textActions = tools->actions().mid(firstText);
    auto key = [this](QKeySequence seq, auto fn) {
      connect(new QShortcut(seq, this), &QShortcut::activated, this, fn);
    };
    key(Qt::Key_F3, [this] { find(false); });
    key(QKeySequence("Shift+F3"), [this] { find(true); });
    key(QKeySequence::Close, [this] { closeTab(tabs->currentIndex()); });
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
    bennu->initNavigation();
#ifndef Q_OS_WASM
    auto code = new QToolButton;
    code->setText(loc("Code tools"));
    code->setMenu(bennu->codeMenu(code));
    code->setPopupMode(QToolButton::InstantPopup);
    tools->addWidget(code);
#endif
#ifdef Q_OS_WASM
    workspace->insertWidget(0, bennu->explorer());
    workspace->setStretchFactor(1, 1);
    workspace->setSizes({210, 730});

    bennu->openSource = [this](QString path, QByteArray bytes) {
      add(path, bytes, path);
    };
    action("Project", QKeySequence("Ctrl+Shift+O"),
           [this] { bennu->projectDialog(); });
#endif
#endif
    connect(tabs, &QTabWidget::tabCloseRequested, this, &PrgEditor::closeTab);
    connect(tabs, &QTabWidget::currentChanged, this, [this, textActions] {
      for (auto a : textActions)
        a->setEnabled(page() != nullptr);
      if (!page()) {
        search->hide();
        position->clear();
      }
      output->setEnabled(page() != nullptr);
      feedback->clear();
      updateStatus();
    });
    auto panel = new QGridLayout(search);
    panel->setContentsMargins(0, 0, 0, 0);
    query->setPlaceholderText(loc("Find"));
    replacement->setPlaceholderText(loc("Replace"));
    panel->addWidget(query, 0, 0);
    panel->addWidget(replacement, 1, 0);
    panel->setColumnStretch(0, 1);
    auto button = [this, panel](int row, int col, QString title, auto fn) {
      auto b = new QPushButton(loc(title));
      b->setAutoDefault(false);
      panel->addWidget(b, row, col);
      connect(b, &QPushButton::clicked, this, fn);
    };
    button(0, 1, "Previous", [this] { find(true); });
    button(0, 2, "Next", [this] { find(false); });
    auto once = [this] {
      feedback->setText(
          page()->replaceOne(query->text(), replacement->text(), flags())
              ? QString()
              : loc("No match"));
    };
    button(1, 1, "Replace", once);
    button(1, 2, "Replace all", [this] {
      int count =
          page()->replaceAll(query->text(), replacement->text(), flags());
      feedback->setText(loc("Replacements: %1").arg(count));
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
    footer->addWidget(new QLabel(loc("Open as")));
    footer->addWidget(input);
    footer->addWidget(new QLabel(loc("Encoding")));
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
    resize(950, 670);
    QTimer::singleShot(0, this, [this] {
      if (page())
        page()->setFocus();
    });
  }
};
} // namespace
void showPrgEditor(QWidget *parent, const QString &name,
                   const QByteArray &data) {
  (new PrgEditor(parent, name, data))->open();
}
