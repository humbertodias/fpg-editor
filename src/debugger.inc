#include "debugcontext.inc"
#include "debugexpression.h"
#include "debughistory.inc"
#include "debugmanager.inc"
#include "debugpoints.inc"
#include "debugreplay.inc"
#include "debugvm.inc"
#include "debugwatch.inc"
#include "debuglayout.inc"
void BennuPanel::setReason(QString key, QString suffix) {
  reasonKey = key;
  reasonSuffix = suffix;
  reason = loc(key) + (key == "Runtime exception" ? " • " + loc(suffix) : suffix);
}

// The debug runtime sends a snapshot between B and E, then blocks until resume.
void BennuPanel::initDebugger() {
  inspector = new QSplitter(Qt::Horizontal, this);
  inspector->setObjectName("Debug panes");
  inspector->setChildrenCollapsible(false);
  inspector->setHandleWidth(6);
  inspector->setMaximumHeight(175);
  auto tree = [&](QString label) {
    auto view = new QTreeWidget;
    view->setObjectName(label);
    view->setHeaderLabels({loc(label), ""});
    Language::onChange(view, [view, label] {
      view->headerItem()->setText(0, loc(label));
    });
    view->setRootIsDecorated(false);
    view->setMaximumHeight(175);
    view->setMinimumWidth(80);
    view->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    inspector->addWidget(view);
    return view;
  };
  stack = tree("Call stack");
  processes = tree("Active processes");
  variables = tree("Variables");
  Language::onChange(this, [this] {
    for (int i = 0; i < processes->topLevelItemCount(); ++i) {
      auto item = processes->topLevelItem(i);
      item->setText(1, loc(item->data(1, Qt::UserRole).toString()));
    }
    if (paused) {
      const auto title = loc("Variables") + " #" + selectedId;
      if (!reason.isEmpty())
        setReason(reasonKey, reasonSuffix);
      variables->headerItem()->setText(0, reason.isEmpty() ? title : reason);
      variables->headerItem()->setToolTip(0, title + " " + reason);
    }
  });
  variables->setRootIsDecorated(true);
  variables->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  connect(variables, &QTreeWidget::itemDoubleClicked, this,
          [this](QTreeWidgetItem *item, int) { editValue(item); });
  for (auto view : {stack, processes}) {
    connect(view, &QTreeWidget::itemClicked, this,
            [this, view](QTreeWidgetItem *item, int) {
              selectContext(view, item);
            });
    connect(view, &QTreeWidget::itemActivated, this,
            [this, view](QTreeWidgetItem *item, int) {
              selectContext(view, item);
            });
  }
  variables->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(variables, &QWidget::customContextMenuRequested, this,
          [this](QPoint pos) {
            auto item = variables->itemAt(pos);
            if (!paused || !item ||
                item->data(0, Qt::UserRole).toString().isEmpty())
              return;
            variables->setCurrentItem(item);
            auto menu = new QMenu(variables);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            auto action = menu->addAction(loc("Data breakpoint"), this, [this] {
              dataBreakpoint(variables->currentItem());
            });
            action->setCheckable(true);
            action->setChecked(item->data(1, Qt::UserRole).toBool());
            menu->popup(variables->viewport()->mapToGlobal(pos));
          });
  setupDebugLayout();
  layout()->addWidget(inspector);
  inspector->hide();
}

QString BennuPanel::runtimePath(PrgPage *page) const {
#ifdef Q_OS_WASM
  return entry.isEmpty() ? page->filename : page->path;
#else
  return page == source ? page->filename
                        : QDir(folder).relativeFilePath(page->path);
#endif
}

void BennuPanel::debugLocation(QString path, int line) {
  if (line < 1)
    return;
  QString name = QDir::cleanPath(path);
#ifndef Q_OS_WASM
  if (source && temp && temp->filePath(source->filename) == name)
    name = key(source);
#endif
  for (int i = 0; i < tabs->count(); ++i) {
    auto page = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (page && runtimePath(page) == name) {
      name = key(page);
      break;
    }
  }
  navigate({name, 0, 0}, false);
  if (auto page = findPage(name)) {
    auto block = page->document()->findBlockByNumber(line - 1);
    if (!block.isValid())
      return;
    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    page->setTextCursor(cursor);
    page->centerCursor();
  }
}

bool BennuPanel::debugRecord(const QStringList &fields) {
  if (!debugging || !running)
    return false;
  auto type = fields.value(1);
  if (visual->read(fields))
    return true;
  if (type == "COST" || type == "PERF") {
    profiler->read(fields);
    return true;
  }
  if (machine.read(fields)) {
#ifndef Q_OS_WASM
    if (type == "MEND")
      machine.image.replace(temp->path().toUtf8(), "<session>");
#endif
    return true;
  }
  if (type == "VSTOP") {
    QString detail = " #" + fields.value(2);
    if (fields.value(3) != "0")
      detail += " • " + fields.value(3) + " / " + fields.value(4);
    setReason(fields.value(3) == "0" ? "Next frame" : "Break on contact", detail);
    log(reason);
    return true;
  }
  if (type == "BARRIER") {
    auto detail = loc("VM restore unavailable") + " • " + fields.value(3) +
                  "(" + fields.value(4) + ") #" + fields.value(2);
    log(detail);
    session.add("barrier", {{"detail", detail}});
    return true;
  }
  if (type == "FAULT") {
    faulted = true;
    destination = nullptr;
    setReason("Runtime exception", fields.value(2));
    return true;
  }
  if (type == "POINT") {
    machine.points.append(fields.value(2));
    return true;
  }
  if (type == "T") {
    session.trace(fields);
    return true;
  }
  if (type == "K") {
    reverseDepth = fields.value(2).toInt();
    canRestore = fields.value(3).toInt() >= 0;
    return true;
  }
  if (type == "R") {
    reverseEvent = fields.value(2);
    setReason(reverseEvent == "snapshot"  ? "Snapshot"
                 : reverseEvent == "reverse" ? "Step back"
                                             : "Reverse unavailable");
    return true;
  }
  if (type == "C") {
    currentId = fields.value(2);
    rootId = fields.value(3);
    selectedId = fields.value(4);
  } else if (type == "D") {
    auto detail = " • " + fields.value(3) + "." + fields.value(4);
    if (fields.value(2) != "0")
      detail += " #" + fields.value(2);
    setReason("Data breakpoint", detail);
    log(reason);
  } else if (type == "M")
    setReason("Pause");
  else if (type == "Y")
    message(loc("Data breakpoint limit reached"));
  else if (type == "W")
    dataPoints.insert(fields.value(2) + "." + fields.value(3));
  else if (type == "H")
    hit = true;
  else if (type == "B") {
    machine.points.clear();
    captured = {};
    capturedProcesses = {};
    partialSnapshot = false;
    dataPoints.clear();
    expanded.clear();
    for (auto i = groups.begin(); i != groups.end(); ++i)
      if (i.value()->isExpanded())
        expanded.insert(i.key());
    groups.clear();
    values.clear();
    stopPath = fields.value(2);
    stopLine = fields.value(3).toInt();
    for (auto view : {stack, processes, variables})
      view->clear();

  } else if (type == "F") {
    auto item = new QTreeWidgetItem(
        stack, {fields.value(2),
                QFileInfo(fields.value(4)).fileName() + ":" + fields.value(5)});
    item->setToolTip(0, fields.value(2) + " #" + fields.value(3));
    item->setToolTip(1, fields.value(4) + ":" + fields.value(5));
    item->setData(0, Qt::UserRole + 1, fields.value(3).toLatin1());
    if (fields.value(3) == selectedId)
      stack->setCurrentItem(item);
  } else if (type == "P") {
    int status = fields.value(4).toInt();
    if (capturedProcesses.size() < 256)
      capturedProcesses.append(QJsonObject{{"name", fields.value(2)},
                                           {"pid", fields.value(3).toInt()},
                                           {"status", status}});
    else
      partialSnapshot = true;
    static const QStringList states = {"Dead", "Killed", "Running", "Sleeping",
                                       "Frozen"};
    auto state = (status & 0x8000) ? QString("Waiting")
                                   : states.value(status, fields.value(4));
    auto item = new QTreeWidgetItem(
        processes, {fields.value(2) + " #" + fields.value(3), loc(state)});
    item->setData(1, Qt::UserRole, state);
    item->setData(0, Qt::UserRole + 1, fields.value(3).toLatin1());
    if (fields.value(3) == rootId)
      processes->setCurrentItem(item);
    if (fields.value(3) == currentId) {
      processName = fields.value(2);
      auto font = item->font(0);
      font.setBold(true);
      item->setFont(0, font);
    }
  } else if (type == "V") {
    if (captured.size() < 1024)
      captured[fields.value(2) + "." + fields.value(3)] = fields.value(4);
    else
      partialSnapshot = true;
    addValue(fields.value(2), fields.value(3), fields.value(4));
  } else if (type == "X")
    message(loc("Invalid value"));
  else if (type == "L") {
    partialSnapshot = true;
    new QTreeWidgetItem(variables, QStringList{"…"});
  } else if (type == "E") {
    paused = true;
    run->setEnabled(false);
    bool newStop = std::exchange(nextStatement, false);
    if (newStop && !faulted) {
      if (armed.isEmpty() && !hit)
        armPoints('s');
      bool lineHit = std::exchange(hit, false);
      auto rule = armed.value(QString::number(stopLine) + ":" + stopPath);
      bool skip = skipPoint(rule) && lineHit;
#ifdef Q_OS_WASM
      // Merge both clients before deciding to resume a filtered stop.
      skip = EM_ASM_INT({
        return globalThis.fpgBennu.stop.external.filter(Boolean($0), Boolean($1)) ? 1 : 0;
      }, int(skip), int(lineHit && !rule.key.isEmpty() && !skip));
#endif
      if (skip) {
        sendDebug("r\n");
        return true;
      }
    }
    if (destination) {
      bool sameFile = runtimePath(destination) == stopPath;
#ifndef Q_OS_WASM
      if (destination == source && temp)
        sameFile |= temp->filePath(destination->filename) == stopPath;
#endif
      if (!sameFile || destinationLine != stopLine) {
        resume('c');
        return true;
      }
      destination = nullptr;
    }
    variables->headerItem()->setText(0, loc("Variables") + " #" + selectedId);
    if (!reason.isEmpty())
      variables->headerItem()->setText(0, reason);
    variables->headerItem()->setToolTip(0, loc("Variables") + " #" +
                                               selectedId + " " + reason);
    for (const auto &prefix : std::as_const(expanded))
      if (auto node = groups.value(prefix))
        node->setExpanded(true);
    updateWatches();
    if (reverseEvent == "snapshot")
      pinned = machine.snapshot(programId);
    if (newStop)
      recordPause(faulted ? "exception" : "pause");
    if (reverseEvent == "snapshot" || reverseEvent == "reverse")
      recordPause(reverseEvent);
    reverseEvent.clear();
    const QString where = QFileInfo(stopPath).fileName() + ":" + QString::number(stopLine);
    locationButton->setText(where + "  #" + selectedId);
    locationButton->setToolTip(stopPath + ":" + QString::number(stopLine));
    if (faulted && newStop) {
      log(stopPath + ":" + QString::number(stopLine) + ": error • " +
          reason + " (#" + currentId + ")");
    }
    faultHint->setVisible(faulted);
    debugBar->show();
    debugLocation(stopPath, stopLine);
    console->hide();
    inspector->show();
    show();
  }
  return true;
}

void BennuPanel::resume(char mode) {
  if (!paused)
    return;
  sendDebug(armPoints(mode));
}
QByteArray BennuPanel::armPoints(char mode) {
  QByteArray data(1, mode);
  dapArguments = visual->dapOptions();
  QJsonObject sources;
  armed.clear();
  auto append = [&](QString path, int line, Armed config) {
    if (path.isEmpty() || path.contains('\t') || path.contains('\n'))
      return;
    auto id = QString::number(line) + ":" + path;
    armed[id] = config;
    auto lines = sources.value(path).toArray();
    lines.append(QJsonObject{{"line", line}});
    sources[path] = lines;
  };
  const auto list = pointList();
  for (auto file = list.cbegin(); file != list.cend(); ++file) {
    auto page = findPage(file.key());
    for (auto it = file->cbegin(); it != file->cend(); ++it) {
      if (!it->enabled)
        continue;
      int line = it.key();
      Armed config{pointId(file.key(), line), it.value()};
      config.point.cursor = QTextCursor();
      append(page ? runtimePath(page) : file.key(), line, config);
#ifndef Q_OS_WASM
      if (page)
        append(page == source ? temp->filePath(page->filename) : page->path,
               line, config);
#endif
    }
  }
  if (destination && mode == 'c') {
    append(runtimePath(destination), destinationLine, {});
#ifndef Q_OS_WASM
    append(destination == source ? temp->filePath(destination->filename)
                                 : destination->path,
           destinationLine, {});
#endif
    destination = nullptr;
  }
  if (paused) {
    // DAP replaces the full list for one source. Clear removed sources
    // explicitly and avoid sending unchanged lists on every step.
    const auto previous = process->property("sources").toJsonObject();
    process->setProperty("sources", sources);
    for (auto it = previous.begin(); it != previous.end(); ++it)
      if (!sources.contains(it.key()))
        sources.insert(it.key(), QJsonArray{});
    for (auto it = sources.begin(); it != sources.end(); ++it)
      if (previous.value(it.key()) != it.value())
        dapRequest(process, "setBreakpoints",
                   {{"source", QJsonObject{{"path", it.key()}}},
                    {"breakpoints", it.value()}});
  }
  return data + "\n";
}

void BennuPanel::sendDebug(QByteArray data) {
  if (faulted && !data.isEmpty() && QByteArray("edbjk").contains(data.at(0))) {
    message(loc("Restore a snapshot or stop the program."));
    return;
  }
  if (data.size() >= 65536) {
    message(loc("Too many breakpoints."));
    return;
  }
  machine.image.clear();
  machine.complete = false;
  paused = false;
  if (!QByteArray("ifedbjk").contains(data.at(0))) {
    nextStatement = true;
    reason.clear();
    debugBar->hide();
    inspector->hide();
    console->show();
    run->setProperty("pauseAction", true);
    run->setText(loc("Pause"));
    run->setShortcut(QKeySequence());
    run->setToolTip("F6");
    run->setEnabled(true);
  }
  static const QMap<char, QString> commands = {
      {'c', "continue"},
      {'r', "continue"},
      {'s', "stepIn"},
      {'o', "next"},
      {'u', "stepOut"},
      {'b', "stepBack"},
      {'n', "bennu/nextFrame"},
      {'k', "bennu/saveSnapshot"},
      {'j', "bennu/restoreSnapshot"},
      {'i', "bennu/selectProcess"},
      {'f', "bennu/selectFrame"},
      {'d', "bennu/toggleDataBreakpoint"},
      {'e', "bennu/editVariable"}};
  auto args = std::exchange(dapArguments, QJsonObject{});
  args["threadId"] = currentId.toInt();
  if (data.front() == 'r')
    args["preserveStep"] = true;
  dapRequest(process, commands.value(data.front()), args);
}
