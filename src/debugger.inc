#include "debugexpression.h"
#include "debugpoints.inc"
#include "debugwatch.inc"
// The debug runtime sends a snapshot between B and E, then blocks until resume.
void BennuPanel::initDebugger() {
  inspector = new QWidget(this);
  auto row = new QHBoxLayout(inspector);
  row->setContentsMargins(0, 0, 0, 0);
  auto buttons = new QVBoxLayout;
  row->addLayout(buttons);
  for (auto command :
       {QString("Continue"), QString("Step into"), QString("Step over"),
        QString("Step out"), QString("Watches")}) {
    auto button = new QPushButton(loc(command));
    button->setAutoDefault(false);
    buttons->addWidget(button);
    connect(button, &QPushButton::clicked, this, [this, command] {
      symbolCommand(command == "Continue" ? "Debug / Continue" : command);
    });
  }
  buttons->addStretch();
  auto tree = [&](QString label) {
    auto view = new QTreeWidget;
    view->setObjectName(label);
    view->setHeaderLabels({loc(label), ""});
    view->setRootIsDecorated(false);
    view->setMaximumHeight(175);
    view->setMinimumWidth(80);
    view->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    row->addWidget(view);
    return view;
  };
  stack = tree("Call stack");
  processes = tree("Active processes");
  variables = tree("Variables");
  variables->setRootIsDecorated(true);
  variables->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  connect(variables, &QTreeWidget::itemDoubleClicked, this,
          [this](QTreeWidgetItem *item, int) { editValue(item); });
  connect(stack, &QTreeWidget::itemActivated, this,
          [this](QTreeWidgetItem *item, int) {
            debugLocation(item->data(0, Qt::UserRole).toString(),
                          item->data(1, Qt::UserRole).toInt());
          });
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

bool BennuPanel::debugEvent(const QString &text) {
  if (!debugging || !running || !text.startsWith("@dbg\t"))
    return false;
  auto fields = text.split('\t');
  auto type = fields.value(1);
  if (type == "H")
    hit = true;
  else if (type == "B") {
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
    item->setData(0, Qt::UserRole, fields.value(4));
    item->setData(1, Qt::UserRole, fields.value(5));
  } else if (type == "P") {
    int status = fields.value(4).toInt();
    static const QStringList states = {"Dead", "Killed", "Running", "Sleeping",
                                       "Frozen"};
    auto state = (status & 0x8000) ? loc("Waiting")
                                   : loc(states.value(status, fields.value(4)));
    new QTreeWidgetItem(processes,
                        {fields.value(2) + " #" + fields.value(3), state});
  } else if (type == "V") {
    addValue(fields.value(2), fields.value(3), fields.value(4));
  } else if (type == "X")
    message(loc("Invalid value"));
  else if (type == "L")
    new QTreeWidgetItem(variables, QStringList{"…"});
  else if (type == "E") {
    paused = true;
    auto expr = conditions.value(QString::number(stopLine) + ":" + stopPath);
    if (std::exchange(hit, false) && !expr.isEmpty()) {
      auto value = Bennu::DebugExpression(values, expr).evaluate();
      if (value.isValid() && value.typeId() == QMetaType::Double) {
        if (value.toDouble() == 0) {
          sendDebug("r\n");
          return true;
        }
      } else
        message(loc("Invalid condition") + " • " + expr);
    }
    for (const auto &prefix : std::as_const(expanded))
      if (auto node = groups.value(prefix))
        node->setExpanded(true);
    updateWatches();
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
  QByteArray data(1, mode);
  data += '\t';
  conditions.clear();
  auto append = [&](QString path, int line, QString condition) {
    if (path.isEmpty() || path.contains('\t') || path.contains('\n'))
      return;
    auto id = QString::number(line) + ":" + path;
    conditions[id] = condition;
    data += id.toUtf8() + "\t";
  };
  for (int i = 0; i < tabs->count(); ++i) {
    auto page = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (!page)
      continue;
    for (auto &point : page->breakpoints) {
      int line = point.cursor.blockNumber() + 1;
      append(runtimePath(page), line, point.condition);
#ifndef Q_OS_WASM
      append(page == source ? temp->filePath(page->filename) : page->path, line,
             point.condition);
#endif
    }
  }
#ifdef Q_OS_WASM
  for (auto path : paths)
    if (isSource(path) && !findPage(path)) {
      auto points = readPoints(path);
      for (auto it = points.begin(); it != points.end(); ++it)
        append(path, it.key().toInt(), it.value().toString());
    }
#endif
  sendDebug(data + "\n");
}

void BennuPanel::sendDebug(QByteArray data) {
  if (data.size() >= 65536) {
    message(loc("Too many breakpoints."));
    return;
  }
  paused = false;
  inspector->hide();
  console->show();
#ifdef Q_OS_WASM
  EM_ASM(
      { globalThis.fpgBennu.stop.resume(UTF8ToString($0)); }, data.constData());
#else
  process.write(data);
#endif
}
