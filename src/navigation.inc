// Shared by the desktop editor (open buffers) and the WebAssembly project.
QString BennuPanel::key(PrgPage *p) const {
  if (!p->path.isEmpty())
    return p->path;
  return QString("@%1/%2").arg(quintptr(p)).arg(p->filename);
}
PrgPage *BennuPanel::findPage(QString path) const {
  for (int i = 0; i < tabs->count(); ++i) {
    auto p = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (p && key(p) == path)
      return p;
  }
  return nullptr;
}
void BennuPanel::cacheSource(QString path, QByteArray bytes) {
  Stored value;
  if (value.format.decode(bytes, value.text))
    stored.insert(path, value);
}
void BennuPanel::refreshIndex() {
  QMap<QString, QString> sources;
  for (auto it = stored.cbegin(); it != stored.cend(); ++it)
    sources[it.key()] = it->text;
  auto current = dynamic_cast<PrgPage *>(tabs->currentWidget());
  for (int i = 0; i < tabs->count(); ++i) {
    auto p = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (!p)
      continue;
#ifdef Q_OS_WASM
    if (!entry.isEmpty() && p->path.isEmpty() && current != p)
      continue;
#endif
    sources[key(p)] = p->toPlainText();
  }
  for (auto it = index.files.begin(); it != index.files.end();)
    if (!sources.contains(it.key()))
      it = index.files.erase(it);
    else
      ++it;
  for (auto it = sources.cbegin(); it != sources.cend(); ++it)
    index.put(it.key(), it.value());
}
void BennuPanel::message(QString text) {
  auto box = new QMessageBox(QMessageBox::Information, loc("Code tools"), text,
                             QMessageBox::Ok, parentWidget());
  box->setTextFormat(Qt::PlainText);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->open();
}
void BennuPanel::navigate(Bennu::Location at, bool remember) {
  if (remember) {
    if (auto p = dynamic_cast<PrgPage *>(tabs->currentWidget())) {
      if (trail.size() >= 100)
        trail.removeFirst();
      trail.append({key(p), p->textCursor().position(), 0});
    }
  }
  auto page = findPage(at.path);
#ifdef Q_OS_WASM
  if (!page && stored.contains(at.path)) {
    const auto &file = stored[at.path];
    QByteArray bytes;
    if (file.format.encode(file.text, bytes)) {
      openSource(at.path, bytes);
      page = findPage(at.path);
    }
  }
#endif
  if (!page)
    return;
  tabs->setCurrentWidget(page);
  auto c = page->textCursor();
  int last = page->document()->characterCount() - 1;
  c.setPosition(qBound(0, at.pos, last));
  c.setPosition(qBound(0, at.pos + at.length, last), QTextCursor::KeepAnchor);
  page->setTextCursor(c);
  page->centerCursor();
  page->setFocus();
}
void BennuPanel::browse(QString mode, QList<Bennu::Location> hits) {
  refreshIndex();
  auto dialog = new QDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc(mode));
  auto layout = new QVBoxLayout(dialog);
  auto query = new QLineEdit;
  query->setPlaceholderText(loc("Find"));
  layout->addWidget(query);
  auto table = new QTreeWidget;
  table->setRootIsDecorated(false);
  table->setUniformRowHeights(true);
  table->setHeaderLabels({loc(mode == "Symbols" ? "Symbols" : "Search results"),
                          loc("File name"), loc("Line")});
  table->setColumnWidth(0, 305);
  table->setColumnWidth(1, 240);
  layout->addWidget(table);
  auto count = new QLabel;
  layout->addWidget(count);
  auto update = [this, query, table, count, hits, mode] {
    const auto term = query->text();
    table->clear();
    int total = 0;
    auto add = [&](Bennu::Location at, QString title, int line) {
      auto path =
          at.path.startsWith('@') ? QFileInfo(at.path).fileName() : at.path;
      auto item = new QTreeWidgetItem(
          table, {title.left(200), path, QString::number(line)});
      item->setData(0, Qt::UserRole, at.path);
      item->setData(1, Qt::UserRole, at.pos);
      item->setData(2, Qt::UserRole, at.length);
      item->setToolTip(0, title.left(500));
      item->setToolTip(1, path);
      ++total;
    };
    for (auto it = index.files.cbegin();
         it != index.files.cend() && total < 2000; ++it) {
      const auto &text = it->text;
      int offset = 0, line = 1;
      auto lineAt = [&](int pos) {
        while (offset < pos)
          if (text[offset++] == '\n')
            ++line;
        return line;
      };
      if (mode == "Symbols") {
        for (const auto &symbol : it->symbols) {
          if (symbol.kind != "process" && symbol.kind != "function" &&
              symbol.kind != "program")
            continue;
          QString title = symbol.kind + " " + symbol.name;
          if (title.contains(term, Qt::CaseInsensitive))
            add(symbol.at, title, lineAt(symbol.at.pos));
          if (total >= 2000)
            break;
        }
      } else if (mode == "Find references") {
        for (auto at : hits)
          if (at.path == it.key() && total < 2000) {
            int start = at.pos ? text.lastIndexOf('\n', at.pos - 1) + 1 : 0;
            auto title =
                text.mid(start, text.indexOf('\n', at.pos) - start).trimmed();
            if (title.contains(term, Qt::CaseInsensitive))
              add(at, title, lineAt(at.pos));
          }
      } else if (!term.isEmpty()) {
        int pos = 0;
        while (total < 2000 &&
               (pos = text.indexOf(term, pos, Qt::CaseInsensitive)) >= 0) {
          int start = pos ? text.lastIndexOf('\n', pos - 1) + 1 : 0;
          add({it.key(), pos, int(term.size())},
              text.mid(start, text.indexOf('\n', pos) - start).trimmed(),
              lineAt(pos));
          pos += term.size();
        }
      }
    }
    count->setText(loc("Search results") + " • " + QString::number(total) +
                   (total == 2000 ? "+" : ""));
    if (total)
      table->setCurrentItem(table->topLevelItem(0));
  };
  auto open = [this, dialog, table] {
    auto item = table->currentItem();
    if (!item)
      return;
    Bennu::Location target{item->data(0, Qt::UserRole).toString(),
                           item->data(1, Qt::UserRole).toInt(),
                           item->data(2, Qt::UserRole).toInt()};
    dialog->accept();
    navigate(target);
  };
  connect(query, &QLineEdit::textChanged, dialog, update);
  connect(query, &QLineEdit::returnPressed, dialog, open);
  connect(table, &QTreeWidget::itemActivated, dialog, open);
  if (mode == "Find in project")
    if (auto p = dynamic_cast<PrgPage *>(tabs->currentWidget()))
      query->setText(p->textCursor().selectedText());
  update();
  query->selectAll();
  dialog->resize(675, 410);
  dialog->open();
  query->setFocus();
}
bool BennuPanel::prepare(const Bennu::Changes &changes,
                         QMap<QString, QByteArray> &encoded) {
  for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
    auto page = findPage(it.key());
    auto text = index.files.value(it.key()).text;
    if (page && page->toPlainText() != text)
      return false;
    for (auto e = it->crbegin(); e != it->crend(); ++e)
      text.replace(e->start, e->length, e->text);
    auto format =
        page ? static_cast<SourceFormat>(*page) : stored.value(it.key()).format;
    if (!format.encode(text, encoded[it.key()])) {
      message(loc("Cannot save with this encoding. Use UTF-8."));
      return false;
    }
  }
  return true;
}
void BennuPanel::commit(const Bennu::Changes &changes,
                        const QMap<QString, QByteArray> &encoded) {
  for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
    if (auto p = findPage(it.key())) {
      auto c = p->textCursor();
      c.beginEditBlock();
      for (auto e = it->crbegin(); e != it->crend(); ++e) {
        c.setPosition(e->start);
        c.setPosition(e->start + e->length, QTextCursor::KeepAnchor);
        c.insertText(e->text);
      }
      c.endEditBlock();
    } else {
      auto &file = stored[it.key()];
      for (auto e = it->crbegin(); e != it->crend(); ++e)
        file.text.replace(e->start, e->length, e->text);
      rewritten[it.key()] = encoded.value(it.key());
    }
  }
}
void BennuPanel::remap(QString from, QString to) {
  auto inside = [&](QString p) {
    return p == from || p.startsWith(from + "/");
  };
  auto relocate = [&](auto &map) {
    for (auto path : map.keys())
      if (inside(path)) {
        auto data = map.take(path);
        if (!to.isEmpty())
          map.insert(to + path.mid(from.size()), data);
      }
  };
  relocate(stored);
  relocate(rewritten);
  for (int i = trail.size() - 1; i >= 0; --i)
    if (inside(trail[i].path)) {
      if (to.isEmpty())
        trail.removeAt(i);
      else
        trail[i].path = to + trail[i].path.mid(from.size());
    }
}
void BennuPanel::symbolCommand(QString command) {
  if (command == "Debug / Continue") {
    if (paused)
      resume('c');
    else if (!active) {
      debugging = true;
      start(true);
      if (!active)
        debugging = false;
    }
    return;
  }
  if (command == "Step back")
    return liveReverse('b');
  if (command == "Snapshot")
    return liveReverse('k');
  if (command == "Restore snapshot")
    return liveReverse('j');
  if (command == "Import session")
    return importSession();
  if (command == "Replay session") {
    if (session.events.isEmpty())
      return message(loc("No debug session."));
    return replayDialog({session.program, session.events});
  }
  if (command == "Visual debugger")
    return showDebugTool(visual);
  if (command == "Profiler")
    return showDebugTool(profiler);
  if (command == "Execution history")
    return historyDialog();
  if (command == "Export session")
    return exportSession();
  if (command == "Breakpoints")
    return managePoints();
  if (command == "Edit breakpoint")
    return editCursorPoint();
  if (command == "Pause")
    return pauseProgram();
  if (command == "Run to cursor")
    return runToCursor();
  if (command == "Data breakpoint")
    return dataBreakpoint(variables->currentItem());
  if (command == "Next frame")
    return resume('n');
  if (command == "Step into")
    return resume('s');
  if (command == "Step over")
    return resume('o');
  if (command == "Step out")
    return resume('u');
  if (command == "Watches")
    return watchDialog();
  if (command == "Breakpoint condition") {
    if (auto p = dynamic_cast<PrgPage *>(tabs->currentWidget()))
      conditionDialog(p);
    return;
  }
  if (command == "Toggle breakpoint") {
    if (auto p = dynamic_cast<PrgPage *>(tabs->currentWidget()))
      p->toggleBreakpoint(p->textCursor());
    return;
  }
  if (command == "Back") {
    while (!trail.isEmpty()) {
      auto at = trail.takeLast();
      if (findPage(at.path) || stored.contains(at.path)) {
        navigate(at, false);
        break;
      }
    }
    return;
  }
  if (command == "Symbols" || command == "Find in project") {
    browse(command);
    return;
  }
  auto p = dynamic_cast<PrgPage *>(tabs->currentWidget());
  if (!p)
    return;
  refreshIndex();
  auto cursor = p->textCursor();
  int position = cursor.selectionStart();
  auto path = key(p);
  auto tokens = index.files.value(path).tokens;
  for (int i = 0; i < tokens.size(); ++i) {
    const auto &token = tokens[i];
    if (token.start > position || token.end < position)
      continue;
    if (command == "Go to definition" && token.literal && i > 0 &&
        !tokens[i - 1].text.compare("include", Qt::CaseInsensitive)) {
      QString include =
          token.text.mid(1, token.text.size() - 2).replace('\\', '/');
      QStringList bases{QString(), path};
#ifdef Q_OS_WASM
      bases << entry;
#endif
      for (auto base : bases) {
        auto target =
            QDir::cleanPath(base.left(base.lastIndexOf('/') + 1) + include);
        if (index.files.contains(target)) {
          navigate({target, 0});
          return;
        }
      }
      break;
    }
    if (i && tokens[i - 1].text == ".")
      continue;
    if (token.literal || (!token.text[0].isLetter() && token.text[0] != '_'))
      continue;
    auto matches = index.definitions(token.text, {path, token.start});
    if (matches.size() != 1) {
      if (matches.size() > 1 && command == "Go to definition") {
        QList<Bennu::Location> list;
        for (auto s : matches)
          list << s.at;
        browse("Find references", list);
        return;
      }
      break;
    }
    auto symbol = matches.first();
    if (command == "Go to definition") {
      navigate(symbol.at);
      return;
    }
    auto sites = index.usages(symbol);
    if (command == "Find references") {
      browse(command, sites);
      return;
    }
    auto dialog = new QInputDialog(parentWidget());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(loc("Rename symbol"));
    dialog->setLabelText(symbol.name + " • " + loc("References") + ": " +
                         QString::number(sites.size()));
    dialog->setTextValue(symbol.name);
    dialog->setOkButtonText(loc("Rename"));
    dialog->setCancelButtonText(loc("Cancel"));
    connect(dialog, &QInputDialog::textValueSelected, this,
            [this, symbol, sites](QString value) {
              value = value.trimmed();
              if (value == symbol.name)
                return;
              static const QRegularExpression valid("^[A-Za-z_][A-Za-z0-9_]*$");
              bool conflict =
                  !valid.match(value).hasMatch() || PrgPage::reserved(value);
              if (value.compare(symbol.name, Qt::CaseInsensitive))
                for (const auto &source : index.files)
                  for (const auto &s : source.symbols)
                    if (!s.name.compare(value, Qt::CaseInsensitive))
                      conflict = true;
              if (conflict) {
                message(loc("Invalid or duplicate identifier."));
                return;
              }
              Bennu::Changes changes;
              for (auto at : sites)
                changes[at.path].append({at.pos, at.length, value});
              QMap<QString, QByteArray> encoded;
              if (!prepare(changes, encoded))
                return;
              commit(changes, encoded);
#ifdef Q_OS_WASM
              if (!entry.isEmpty())
                saveProject();
#endif
            });
    dialog->open();
    QTimer::singleShot(0, dialog, [dialog] {
      if (auto field = dialog->findChild<QLineEdit *>()) {
        field->setFocus();
        field->selectAll();
      }
    });
    return;
  }
  message(loc("No unique definition found."));
}
namespace {
const QList<QPair<QString, QString>> codeActions = {
    {"Go to definition", "F12"},
    {"Back", "Alt+Left"},
    {"Symbols", "Ctrl+Shift+P"},
    {"Find in project", "Ctrl+Shift+F"},
    {"Find references", "Shift+F12"},
    {"Rename symbol", "F2"},
    {"Debug / Continue", "F5"},
    {"Pause", "F6"},
    {"Step into", "F8"},
    {"Step over", "F10"},
    {"Step out", "Shift+F8"},
    {"Step back", "Alt+F8"},
    {"Run to cursor", "Ctrl+F10"},
    {"Toggle breakpoint", "Ctrl+B"},
    {"Breakpoint condition", "Ctrl+Shift+B"},
    {"Data breakpoint", "Alt+F9"},
    {"Edit breakpoint", "Alt+B"},
    {"Breakpoints", "Alt+Shift+B"},
    {"Snapshot", "F7"},
    {"Restore snapshot", "Shift+F7"},
    {"Import session", "Alt+Shift+I"},
    {"Replay session", "Alt+Shift+R"},
    {"Export session", "Alt+Shift+E"},
    {"Execution history", "Alt+Shift+H"},
    {"Watches", "Alt+Shift+W"},
    {"Visual debugger", "Alt+Shift+V"},
    {"Profiler", "Alt+Shift+P"}};
}
void BennuPanel::initNavigation(QMenu *code, QMenu *debug) {
#ifdef Q_OS_WASM
  auto attach = debug->addAction(loc("External debugger…"), this, [this] {
    if (!debugging || !running)
      return message(loc("Start debugging with F5 first."));
    const auto prompt = loc("Paste the pairing code from your IDE. Only pair with an IDE you trust.").toUtf8();
    const auto disconnect = loc("Disconnect the external debugger?").toUtf8();
    int result = EM_ASM_INT({
      const peer = globalThis.fpgBennu?.stop?.external;
      if (!peer) return 0;
      if (peer.connected()) {
        if (confirm(UTF8ToString($1))) {
          peer.detach();
          return 2;
        }
        return 1;
      }
      const code = window.prompt(UTF8ToString($0));
      if (!code) return 1;
      try { return peer.connect(code) ? 1 : 0; }
      catch { return 0; }
    }, prompt.constData(), disconnect.constData());
    if (!result) message(loc("External debugger unavailable."));
    if (result == 2) log(loc("External debugger disconnected."));
  });
  Language::text(attach, "External debugger…");
  attach->setShortcut(QKeySequence("Alt+Shift+D"));
  parentWidget()->addAction(attach);
  debug->addSeparator();
#endif
  auto target = code;
  for (auto pair : codeActions) {
    if (pair.first == "Debug / Continue")
      target = debug;
    if (pair.first == "Step into" || pair.first == "Toggle breakpoint")
      target->addSeparator();
    if (pair.first == "Breakpoint condition")
      target = Language::menu(debug->addMenu(QString()), "Breakpoints");
    if (pair.first == "Snapshot")
      target = Language::menu(debug->addMenu(QString()), "Snapshots and sessions");
    if (pair.first == "Execution history") {
      target = debug;
      target->addSeparator();
    }
    auto item = target->addAction(loc(pair.first), this,
                                  [this, pair] { symbolCommand(pair.first); });
    Language::text(item, pair.first);
    item->setShortcut(QKeySequence(pair.second));
    parentWidget()->addAction(item);
  }
}
QMenu *BennuPanel::codeMenu(QWidget *parent) {
  auto menu = new QMenu(parent);
  for (auto pair : codeActions)
    menu->addAction(
        loc(pair.first) + "\t" +
            QKeySequence(pair.second).toString(QKeySequence::NativeText),
        this, [this, pair] { symbolCommand(pair.first); });
  return menu;
}
void BennuPanel::attachCode(PrgPage *page) {
  trackPoints(page);
  page->goToDefinition = [this] { symbolCommand("Go to definition"); };
  page->contextWords = [this, page] {
    refreshIndex();
    auto c = page->textCursor();
    auto line = c.block().text().left(c.positionInBlock());
    static const QRegularExpression files(
        R"re((include|load_\w+)\s*\(?\s*["'][^"']*$)re",
        QRegularExpression::CaseInsensitiveOption);
    auto match = files.match(line);
    if (match.hasMatch()) {
      QStringList options;
#ifdef Q_OS_WASM
      for (auto path : paths) {
        if (path.endsWith('/'))
          continue;
        auto kind = match.captured(1).toLower();
        if (kind == "include"
                ? isSource(path)
                : path.endsWith("." + kind.mid(5), Qt::CaseInsensitive) ||
                      (kind == "load_fnt" &&
                       path.endsWith(".fnx", Qt::CaseInsensitive)))
          options << path;
      }
#endif
      return options;
    }
    return index.completions({key(page), c.position()});
  };
  page->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(page, &QWidget::customContextMenuRequested, this,
          [this, page](QPoint pos) {
            auto c = page->cursorForPosition(pos);
            auto current = page->textCursor();
            if (!current.hasSelection() ||
                c.position() < current.selectionStart() ||
                c.position() > current.selectionEnd())
              page->setTextCursor(c);
            auto menu = page->createStandardContextMenu();
            menu->setAttribute(Qt::WA_DeleteOnClose);
            auto sub = codeMenu(menu);
            sub->setTitle(loc("Code tools"));
            menu->addMenu(sub);
            menu->popup(page->viewport()->mapToGlobal(pos));
          });
}
