// The debug runtime sends a snapshot between B and E, then blocks until resume.
void BennuPanel::initDebugger() {
  inspector = new QWidget(this);
  auto row = new QHBoxLayout(inspector);
  row->setContentsMargins(0, 0, 0, 0);
  auto buttons = new QVBoxLayout;
  row->addLayout(buttons);
  for (auto command : {QString("Continue"), QString("Step into")}) {
    auto button = new QPushButton(loc(command));
    button->setAutoDefault(false);
    buttons->addWidget(button);
    connect(button, &QPushButton::clicked, this,
            [this, command] { resume(command == "Step into"); });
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
  if (type == "B") {
    for (auto view : {stack, processes, variables})
      view->clear();
    debugLocation(fields.value(2), fields.value(3).toInt());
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
    auto item =
        new QTreeWidgetItem(variables, {fields.value(3), fields.value(4)});
    item->setToolTip(0, fields.value(2));
    item->setToolTip(1, fields.value(4));
  } else if (type == "E") {
    paused = true;
    console->hide();
    inspector->show();
    show();
  }
  return true;
}

void BennuPanel::resume(bool step) {
  if (!paused)
    return;
  QByteArray data = step ? "s\t" : "c\t";
  for (int i = 0; i < tabs->count(); ++i) {
    auto page = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (!page)
      continue;
    auto path = runtimePath(page).toUtf8();
    for (const auto &point : page->breakpoints) {
      auto prefix = QByteArray::number(point.blockNumber() + 1) + ":";
      data += prefix + path + "\t";
#ifndef Q_OS_WASM
      auto absolute =
          page == source ? temp->filePath(page->filename) : page->path;
      data += prefix + absolute.toUtf8() + "\t";
#endif
    }
  }
  data += '\n';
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
