#include "bennupanel.h"
#include "assetbytes.h"
#include "compressiontag.h"
#include "debugprofile.h"
#include "debugvisual.h"
#include "gameview.h"
#include "language.h"
#include "projecttree.h"
#include "projectasset.h"
#include "projectfolder.h"
#ifdef Q_OS_WASM
#include <emscripten.h>
#endif

namespace {
class Output final : public QPlainTextEdit {
  BennuPanel *owner;

public:
  Output(BennuPanel *p) : owner(p) {
    setReadOnly(true);
    setMaximumBlockCount(3000);
    setLineWrapMode(NoWrap);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setStyleSheet("QPlainTextEdit{background:#16202c;color:#dbe6ed;selection-"
                  "background-color:#285b89;}");
    setObjectName("console");
  }
  void mouseDoubleClickEvent(QMouseEvent *e) override {
    QPlainTextEdit::mouseDoubleClickEvent(e);
    owner->jump(cursorForPosition(e->pos()).block().text());
  }
};
const QRegularExpression
    diagnostic(R"(^(.+?):(\d+):(?:\d+:)?\s*(error|warning|fatal error)\b)",
               QRegularExpression::CaseInsensitiveOption);
} // namespace

BennuPanel::BennuPanel(QTabWidget *pages, QWidget *parent)
    : QWidget(parent), tabs(pages) {
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  console = new Output(this);
  console->setMinimumHeight(80);
  console->setMaximumHeight(168);
  layout->addWidget(console);
  profiler = new Bennu::DebugProfiler(this);
  visual = new Bennu::DebugVisual(this);
  for (auto button : profiler->findChildren<QPushButton *>() +
                         visual->findChildren<QPushButton *>())
    connect(button, &QPushButton::clicked, this,
            [this, button] { symbolCommand(button->objectName()); });
  initDebugger();
  hide();
  auto row = new QWidget;
  auto bar = new QHBoxLayout(row);
  bar->setContentsMargins(0, 0, 0, 0);
  bar->setSpacing(3);
  auto button = [&](QString key, auto fn) {
    auto b = new QPushButton(loc(key));
    Language::onChange(b, [b, key] {
      const bool pause = key == "Run" && b->property("pauseAction").toBool();
      Language::setButtonText(b, loc(pause ? "Pause" : key));
    });
    b->setObjectName(key);
    b->setAutoDefault(false);
    bar->addWidget(b);
    connect(b, &QPushButton::clicked, this, fn);
    return b;
  };
  compile = button("Compile", [this] { start(false); });
  run = button("Run", [this] {
    if (debugging)
      pauseProgram();
    else
      start(true);
  });
  cancel = button("Stop", [this] { stop(); });
  button("Console", [this] {
    if (game && maximizePreview->isChecked()) {
      maximizePreview->click();
      console->parentWidget()->show();
    } else if (game)
      console->parentWidget()->setVisible(console->parentWidget()->isHidden());
    else
      setVisible(isHidden());
  });
  save = button("Save DCB", [this] {
    QFileDialog::saveFileContent(dcb, filename + ".dcb", this);
  });
  compile->setShortcut(QKeySequence("Ctrl+F9"));
  run->setShortcut(Qt::Key_F9);
  compile->setToolTip(compile->shortcut().toString());
  run->setToolTip("F9");
#ifndef Q_OS_WASM
  tools = button("Tools", [this] { configure(); });
  QSettings settings("FPG Editor", "FPG Editor");
  compiler = settings.value("bgdc", "bgdc").toString();
  interpreter = settings.value("bgdi", "bgdi").toString();
  bindProcess(new QProcess(this));
#else
  tools = nullptr;
#endif
  tabs->setCornerWidget(row, Qt::TopRightCorner);
  trialTimeout.setSingleShot(true);
  connect(&trialTimeout, &QTimer::timeout, this, [this] {
    trial.failure = loc("Replay timed out after 30 seconds.");
    finishTrial(false);
  });
  controls(false);
}

QWidget *BennuPanel::playerPane() {
  auto pane = new QSplitter(Qt::Vertical);
  pane->setChildrenCollapsible(false);
  auto box = [pane](QString title, QWidget *body) {
    auto view = new QWidget;
    auto column = new QVBoxLayout(view);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    auto label = Language::text(new QLabel, title);
    label->setObjectName("paneTitle");
    auto header = new QHBoxLayout;
    header->setSpacing(0);
    header->addWidget(label, 1);
    column->addLayout(header);
    column->addWidget(body, 1);
    pane->addWidget(view);
    return header;
  };
  game = new GameView;
  Language::onChange(game, [this] { game->update(); });
  auto header = box("Game preview", game);
  auto toggle = maximizePreview = new QToolButton;
  toggle->setObjectName("maximizePreview");
  toggle->setCheckable(true);
  toggle->setFocusPolicy(Qt::NoFocus);
  header->addWidget(toggle);
  auto describe = [toggle] {
    const bool expanded = toggle->isChecked();
    const auto text = loc(expanded ? "Restore preview" : "Maximize preview");
    toggle->setToolTip(text);
    toggle->setAccessibleName(text);
    QPixmap icon(16, 16);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setPen(QColor("#d8e3f5"));
    if (expanded) {
      painter.drawRect(5, 2, 9, 9);
      painter.setBrush(QColor("#20293b"));
      painter.drawRect(2, 5, 9, 9);
    } else {
      painter.drawRect(2, 2, 12, 12);
      painter.drawLine(2, 4, 14, 4);
    }
    painter.end();
    toggle->setIcon(icon);
  };
  describe();
  Language::onChange(toggle, describe);
  connect(toggle, &QToolButton::toggled, pane,
          [pane, describe, outer = QByteArray(), inner = QByteArray(),
           hidden = QList<QWidget *>()](bool expand) mutable {
    describe();
    auto workspace = qobject_cast<QSplitter *>(pane->parentWidget());
    if (!workspace)
      return;
    if (expand) {
      outer = workspace->saveState();
      inner = pane->saveState();
      for (int i = 0; i < workspace->count(); ++i) {
        auto child = workspace->widget(i);
        if (child != pane && !child->isHidden())
          hidden.append(child);
      }
      if (!pane->widget(1)->isHidden())
        hidden.append(pane->widget(1));
      for (auto child : hidden)
        child->hide();
    } else {
      for (auto child : hidden)
        child->show();
      hidden.clear();
      workspace->restoreState(outer);
      pane->restoreState(inner);
    }
  });
  console->setMaximumHeight(QWIDGETSIZE_MAX);
  console->setLineWrapMode(QPlainTextEdit::WidgetWidth);
  box("Console", console);
  pane->setSizes({400, 230});
  pane->setMinimumWidth(170);
  pane->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
  return pane;
}

void BennuPanel::controls(bool busy) {
  if (game) {
    if (!maximizePreview->isChecked())
      console->parentWidget()->show();
    console->show();
#ifndef Q_OS_WASM
    if (!busy)
      game->closeBuffer();
#endif
  }
  active = busy;
  if (busy && debugging) {
    profiler->reset();
    visual->reset();
    machine = {};
    pinned = {};
    programId.clear();
    hits.clear();
    armed.clear();
    nextStatement = true;
    loadWatches();
    QString program = source ? source->filename : QString();
#ifdef Q_OS_WASM
    if (!entry.isEmpty())
      program = entry;
#endif
    session.begin(program, watches);
  }
  if (!busy) {
    if (!trial.target.isEmpty())
      finishTrial(false);
    session.end("stopped");
    faulted = false;
    reverseDepth = 0;
    canRestore = false;
    reverseEvent.clear();
    debugging = paused = hit = false;
    destination = nullptr;
    reason.clear();
    run->setProperty("pauseAction", false);
    run->setText(loc("Run"));
    run->setShortcut(Qt::Key_F9);
    run->setToolTip("F9");
    debugBar->hide();
    inspector->hide();
    console->show();
  }
  compile->setEnabled(!busy);
  run->setEnabled(!busy);
  cancel->setEnabled(busy);
  if (tools)
    tools->setEnabled(!busy);
  save->setEnabled(!dcb.isEmpty());
}
void BennuPanel::jump(QString text) {
  auto match = diagnostic.match(text);
  if (!match.hasMatch())
    return;
  int line = match.captured(2).toInt();
  const auto name = QFileInfo(match.captured(1).trimmed()).fileName();
#ifdef Q_OS_WASM
  auto path = QDir::cleanPath(match.captured(1).trimmed());
  while (path.startsWith('/'))
    path.remove(0, 1);
#endif
  for (int i = 0; i < tabs->count(); ++i) {
    auto p = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (!p)
      continue;
#ifdef Q_OS_WASM
    if (!entry.isEmpty() ? p->path != path : p->filename != name)
#else
    if (p->filename != name)
#endif
      continue;
    auto block = p->document()->findBlockByNumber(line - 1);
    if (!block.isValid())
      return;
    tabs->setCurrentWidget(p);
    p->setTextCursor(QTextCursor(block));
    p->centerCursor();
    p->setFocus();
    QTextEdit::ExtraSelection mark;
    mark.cursor = p->textCursor();
    mark.format.setBackground(QColor("#693436"));
    mark.format.setProperty(QTextFormat::FullWidthSelection, true);
    p->setExtraSelections({mark});
    return;
  }
#ifdef Q_OS_WASM
  if (paths.contains(path) && isSource(path))
    requestSource(path, text);
#endif
}
void BennuPanel::log(QString text) {
  text.remove('\r');
  if (text.size() > 8192)
    text = text.left(8192) + "…";
  if (session.recording && running && !text.startsWith("$ "))
    session.add("output", {{"detail", text}});
  auto m = diagnostic.match(text);
  QTextCharFormat f;
  if (m.hasMatch()) {
    f.setForeground(QColor("#ff9683"));
    if (firstError &&
        m.captured(3).compare("warning", Qt::CaseInsensitive) != 0) {
      firstError = false;
      jump(text);
    }
  }
  QTextCursor c(console->document());
  c.movePosition(QTextCursor::End);
  if (!console->document()->isEmpty())
    c.insertBlock();
  c.insertText(text, f);
  console->setTextCursor(c);
  console->horizontalScrollBar()->setValue(0);
}
void BennuPanel::finish(int code) {
#ifdef Q_OS_WASM
  if (game && running)
    game->captureFrame();
#endif
  if (faulted && !code)
    code = 1;
  if (!running && code != 0)
    log(loc("Compilation failed."));
  log(loc("Exit code: %1").arg(code));
  if (session.recording) {
    session.metadata["exitCode"] = code;
    session.add("exit", {{"code", code}});
    session.end(code ? "failed" : "completed");
  }
  controls(false);
}
void BennuPanel::compiled(QByteArray result) {
  if (result.isEmpty()) {
    finish(-1);
    return;
  }
  dcb = std::move(result);
  if (debugging) {
    auto identity = dcb;
    // DCB 7.10 stores OText at byte 88. Preserve the actual compile-time
    // constants separately so identical rebuilds can replay the original clock.
    if (identity.size() >= 92 &&
        qFromLittleEndian<quint32>(identity.constData() + 8) == 0x710) {
      qsizetype offset = qFromLittleEndian<quint32>(identity.constData() + 88);
      if (offset <= identity.size() - 21 && !identity[offset] &&
          !identity[offset + 11] && !identity[offset + 20]) {
        auto stamp = QString::fromLatin1(identity.mid(offset + 1, 10) + " " +
                                         identity.mid(offset + 12, 8));
        if (QDateTime::fromString(stamp, "yyyy/MM/dd HH:mm:ss").isValid()) {
          machine.buildClock = stamp;
          identity.replace(offset + 1, 19, QByteArray(19, 0));
        }
      }
    }
#ifndef Q_OS_WASM
    identity.replace(temp->path().toUtf8(), "<session>");
#endif
    programId = QString::fromLatin1(
        QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex());
  }
#ifdef Q_OS_WASM
  running = runRequested;
  if (game && running)
    game->clearFrame();
#endif
  save->setEnabled(true);
  log(loc("Compilation succeeded."));
}

#ifndef Q_OS_WASM
namespace {
QString projectFolder(const PrgPage *, QString);
}
#endif
#include "dap.inc"
#include "debugger.inc"
static QString tabPath(QWidget *widget) {
  if (auto p = dynamic_cast<PrgPage *>(widget))
    return p->path;
  if (auto a = dynamic_cast<AssetTab *>(widget))
    return a->loose ? QString() : a->path;
  return {};
}

bool BennuPanel::dirtyProjectPath(QString path) const {
  if (path.endsWith('/'))
    path.chop(1);
  for (int i = 0; i < tabs->count(); ++i) {
    auto widget = tabs->widget(i);
    if (!ProjectFolder::contains(path, tabPath(widget)))
      continue;
    if (auto p = dynamic_cast<PrgPage *>(widget)) {
      if (p->document()->isModified())
        return true;
    } else if (auto asset = dynamic_cast<AssetTab *>(widget); asset && asset->dirty)
      return true;
  }
  return false;
}

void BennuPanel::relocatePoints(QString from, QString to) {
  auto points = readPoints(from);
  if (!to.isEmpty())
    writePoints(to, points);
  writePoints(from, {});
}

void BennuPanel::updateProjectTabs(QString from, QString to) {
  remap(from, to);
  for (int i = tabs->count() - 1; i >= 0; --i) {
    auto widget = tabs->widget(i);
    const auto path = tabPath(widget);
    if (!ProjectFolder::contains(from, path))
      continue;
    if (to.isEmpty()) {
      tabs->removeTab(i);
      widget->deleteLater();
      continue;
    }
    auto next = to + path.mid(from.size());
    auto title = QFileInfo(next).fileName();
    if (auto p = dynamic_cast<PrgPage *>(widget)) {
      p->path = next;
      p->filename = title;
      if (p->document()->isModified())
        title += " *";
    } else {
      auto asset = dynamic_cast<AssetTab *>(widget);
      asset->path = next;
      if (asset->dirty)
        title += " *";
    }
    tabs->setTabText(i, title);
    tabs->setTabToolTip(i, next);
  }
}

#include "navigation.inc"
#ifndef Q_OS_WASM
#include "desktopreferences.inc"
namespace {
// Existing BennuGD builds do not expose a capability command. Their usage
// text names the IDE mode: "bgdi-debug --embedded --debug" since bgdi lost
// the IDE integrations, "bgdi --embedded --debug" in older unified runtimes.
bool supportsPreview(const QString &binary) {
  QFile file(binary);
  if (!file.open(QIODevice::ReadOnly))
    return false;
  const QByteArray key(" --embedded --debug");
  const QByteArray names[] = {"bgdi-debug", "bgdi"};
  const qsizetype keep = key.size() + qsizetype(qstrlen("bgdi-debug")) - 1;
  QByteArray chunk;
  while (!file.atEnd()) {
    auto next = file.read(256 * 1024);
    if (next.isEmpty())
      break;
    chunk.append(next);
    for (const auto &name : names)
      if (chunk.contains(name + key))
        return true;
    chunk = chunk.right(keep);
  }
  return false;
}
QString resolve(QString tool) {
  if (QFileInfo(tool).isAbsolute())
    return tool;
  auto app = QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
  auto bundled = app + "/../Helpers";
#else
  auto bundled = app + "/bennu";
#endif
  auto path = QStandardPaths::findExecutable(tool, {bundled});
#ifdef DIV_IDE_TOOLS_DIR
  if (path.isEmpty())
    path = QStandardPaths::findExecutable(
        tool, {QString::fromUtf8(DIV_IDE_TOOLS_DIR)});
#endif
  if (path.isEmpty())
    path = QStandardPaths::findExecutable(tool);
  if (path.isEmpty())
    path = QStandardPaths::findExecutable(
        tool, {QCoreApplication::applicationDirPath(), "/opt/homebrew/bin",
               "/usr/local/bin"});
  return path.isEmpty() ? tool : path;
}
QString projectFolder(const PrgPage *page, QString fallback) {
  if (page->path.isEmpty())
    return fallback;
  QDir dir = QFileInfo(page->path).absoluteDir();
  auto base = dir.absolutePath();
  static const QRegularExpression include(
      R"re(^\s*include\s*["']([^"']+)["'])re",
      QRegularExpression::CaseInsensitiveOption |
          QRegularExpression::MultilineOption);
  auto match = include.match(page->toPlainText());
  if (match.hasMatch() && QDir::isRelativePath(match.captured(1))) {
    do {
      if (QFileInfo(dir.filePath(match.captured(1))).isFile())
        return dir.absolutePath();
    } while (dir.cdUp());
  }
  return base;
}
} // namespace
void BennuPanel::configure() {
  auto dialog = new QDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle("BennuGD");
  auto form = new QFormLayout(dialog);
  auto field = [&](QString key, QString value) {
    auto layout = new QHBoxLayout;
    auto edit = new QLineEdit(value);
    auto pick = new QPushButton("…");
    edit->setMinimumWidth(330);
    layout->addWidget(edit);
    layout->addWidget(pick);
    form->addRow(key, layout);
    connect(pick, &QPushButton::clicked, dialog, [=] {
      auto file = QFileDialog::getOpenFileName(dialog, key);
      if (!file.isEmpty())
        edit->setText(file);
    });
    return edit;
  };
  auto c = field("bgdc", compiler), i = field("bgdi", interpreter);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  form->addRow(buttons);
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [this, c, i, dialog] {
    compiler = c->text().trimmed();
    interpreter = i->text().trimmed();
    if (compiler.isEmpty())
      compiler = "bgdc";
    if (interpreter.isEmpty())
      interpreter = "bgdi";
    QSettings settings("FPG Editor", "FPG Editor");
    settings.setValue("bgdc", compiler);
    settings.setValue("bgdi", interpreter);
    dialog->accept();
  });
  dialog->open();
}
void BennuPanel::bindProcess(QProcess *child) {
  process = child;
  connect(process, &QProcess::readyReadStandardError, this, [this] {
    if (active) log(QString::fromUtf8(process->readAllStandardError()));
  });
  connect(process, &QProcess::readyReadStandardOutput, this,
          [this] { drain(false); });
  connect(process, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError err) {
            if (!active)
              return;
            log(process->program() + " • " + process->errorString());
            if (err == QProcess::FailedToStart) {
              log(loc("Check the executable path in Tools."));
              finish(-1);
            }
          });
  connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
          this, [this](int code, QProcess::ExitStatus status) {
            drain(true);
            if (!active)
              return;
            if (process->property("dap").toBool())
              code = process->property("dapExit").toInt();
            if (status == QProcess::CrashExit) {
              if (running) {
                log(loc("Interpreter crashed."));
                if (session.recording)
                  session.add("exception",
                              {{"detail", loc("Interpreter crashed.")}});
              }
              code = -1;
            }
            if (faulted && !code)
              code = 1;
            if (running || code) {
              finish(code);
              return;
            }
            QFile file(temp->filePath("program.dcb"));
            if (!file.open(QIODevice::ReadOnly) || !file.size()) {
              finish(-1);
              return;
            }
            compiled(file.readAll());
            if (!active)
              return;
            if (runRequested)
              launch(true);
            else
              finish(0);
          });
}
void BennuPanel::drain(bool flush) {
  if (process->property("dap").toBool())
    return readAdapter(process, pending);
  pending += process->readAllStandardOutput();
  while (!pending.isEmpty()) {
    int end = pending.indexOf('\n');
    if (end < 0 && !flush && pending.size() < 8192)
      break;
    if (end < 0)
      end = pending.size();
    auto part = pending.left(end);
    pending.remove(0, end + 1);
    if (active)
      log(part.isValidUtf8() ? QString::fromUtf8(part)
                             : QString::fromLatin1(part));
  }
}
void BennuPanel::launch(bool execute) {
  running = execute;
  pending.clear();
  auto binary = resolve(execute ? interpreter : compiler);
  const auto output = temp->filePath("program.dcb");
  QStringList args;
  if (!execute) {
    if (debugging)
      args << "-g";
    if (source->encoding == PrgPage::CP850)
      args << "-c";
    args << "-i" << folder;
    if (!source->path.isEmpty())
      args << "-i" << QFileInfo(source->path).absolutePath();
    args << "-o" << output << temp->filePath(source->filename);
  } else {
    if (game)
      args << "--embedded";
    args << output;
  }
  // bgdi only runs games. Game preview (--embedded) and the debugger need
  // bgdi-debug, preferably from the same folder as the configured bgdi.
  if (execute && (game || debugging) && !supportsPreview(binary)) {
    QString sibling;
    if (QFileInfo(binary).isAbsolute())
      sibling = QStandardPaths::findExecutable(
          "bgdi-debug", {QFileInfo(binary).absolutePath()});
    // An older absolute path can survive an upgrade in Tools preferences.
    auto bundled = resolve("bgdi-debug");
    if (!sibling.isEmpty() && supportsPreview(sibling)) {
      binary = sibling;
    } else if (supportsPreview(bundled)) {
      log(loc("Using the bundled player for Game preview."));
      binary = bundled;
    } else {
      log(loc("Game preview requires the div-ide runtime. Check Tools.") + " " +
          binary);
      finish(-1);
      return;
    }
  }
  const bool adapter = execute && debugging;
  QString dap;
  if (adapter) {
    if (QFileInfo(binary).isAbsolute())
      dap = QStandardPaths::findExecutable("bgdi-dap", {QFileInfo(binary).absolutePath()});
    if (dap.isEmpty())
      dap = resolve("bgdi-dap");
  }
  log("$ " + (adapter ? dap : binary + " " + args.join(" ")));
  process->setWorkingDirectory(folder);
  if (execute && game) {
    auto env = process->processEnvironment();
    if (!game->prepare(temp->filePath("player.bin"), env)) {
      log(loc("Cannot initialize the game preview."));
      finish(-1);
      return;
    }
    game->activate(!debugging);
    process->setProcessEnvironment(env);
  }
  if (adapter)
    return startAdapter(process, dap, binary);
  process->setProperty("dap", false);
  process->setProperty("closing", false);
  process->setProcessChannelMode(QProcess::MergedChannels);
  process->start(binary, args);
}
void BennuPanel::start(bool runAfter) {
  if (active || process->state() != QProcess::NotRunning)
    return;
  source =
      mainPage ? mainPage() : dynamic_cast<PrgPage *>(tabs->currentWidget());
  if (!source)
    return;
  show();
  console->clear();
  firstError = true;
  running = false;
  dcb.clear();
  controls(true);
  filename = QFileInfo(source->filename).completeBaseName();
  replayDir.reset();
  process->setProcessEnvironment(QProcessEnvironment::systemEnvironment());
  temp = std::make_unique<QTemporaryDir>();
  if (!temp->isValid()) {
    log(temp->errorString());
    finish(-1);
    return;
  }
  folder =
      projectRoot.isEmpty() ? projectFolder(source, temp->path()) : projectRoot;
  QByteArray data;
  if (!source->serialize(data)) {
    log(loc("Cannot save with this encoding. Use UTF-8."));
    finish(-1);
    return;
  }
  QFile file(temp->filePath(source->filename));
  if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() ||
      !file.flush()) {
    log(file.errorString());
    finish(-1);
    return;
  }
  file.close();
  runRequested = runAfter;
  launch(false);
}
void BennuPanel::stop() {
  if (!active)
    return;
  controls(false);
  log(loc("Stopped."));
  closeAdapter(process);
}
BennuPanel::~BennuPanel() {
  if (candidate) {
    candidate->disconnect(this);
    closeAdapter(candidate);
    candidate->waitForFinished(1500);
  }
  disconnect(process, nullptr, this, nullptr);
  if (process->state() != QProcess::NotRunning) {
    closeAdapter(process);
    process->waitForFinished(1500);
  }
}
#else
#include "bennuweb.inc"
#endif
