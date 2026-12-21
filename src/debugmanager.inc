void BennuPanel::editCursorPoint() {
  auto page = dynamic_cast<PrgPage *>(tabs->currentWidget());
  if (!page)
    return;
  auto path = key(page);
  int line = page->textCursor().blockNumber() + 1;
  editPoint(path, line, pointList().value(path).value(line));
}

QDialog *BennuPanel::editPoint(QString path, int line, Point point,
                               QDialog *manager) {
  auto dialog = new QDialog(manager ? manager : parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("Edit breakpoint") + " • " +
                         QFileInfo(path).fileName() + ":" +
                         QString::number(line));
  auto form = new QFormLayout(dialog);
  auto enabled = new QCheckBox(loc("Enabled"));
  enabled->setChecked(point.enabled);
  form->addRow(enabled);
  auto field = [&](QString label, QString value) {
    auto edit = new QLineEdit(value);
    edit->setObjectName(label);
    edit->setMinimumWidth(265);
    edit->setMaxLength(512);
    form->addRow(loc(label), edit);
    return edit;
  };
  auto filter = field("Process filter", point.process);
  filter->setPlaceholderText("MAIN, PLAYER, #65537");
  auto condition = field("Breakpoint condition", point.condition);
  condition->setPlaceholderText("score > 0");
  auto count = [&](QString label, int minimum, int value) {
    auto spin = new QSpinBox;
    spin->setObjectName(label);
    spin->setRange(minimum, INT_MAX);
    spin->setValue(value);
    form->addRow(loc(label), spin);
    return spin;
  };
  auto first = count("First hit", 1, point.first);
  auto every = count("Repeat every", 0, point.interval);
  every->setSpecialValueText(loc("Once"));
  auto logMessage = field("Log message", point.logMessage);
  logMessage->setPlaceholderText("{$process} [{$hit}] score = {score}");
  form->addRow(new QLabel(loc("Leave empty to pause instead of logging.")));
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  form->addRow(buttons);
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
  connect(dialog, &QDialog::accepted, this, [=] {
    Point next;
    next.enabled = enabled->isChecked();
    next.condition = condition->text().trimmed();
    next.process = filter->text().trimmed();
    next.first = first->value();
    next.interval = every->value();
    next.logMessage = logMessage->text().trimmed();
    changePoint(path, line, &next);
  });
  dialog->open();
  return dialog;
}

void BennuPanel::managePoints() {
  auto dialog = new QDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("Breakpoints"));
  auto layout = new QVBoxLayout(dialog);
  auto table = new QTreeWidget;
  table->setObjectName("Breakpoints");
  table->setRootIsDecorated(false);
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setHeaderLabels({loc("File"), loc("Line"), loc("Hits"),
                          loc("First hit"), loc("Repeat every"),
                          loc("Process filter"), loc("Breakpoint condition"),
                          loc("Log message")});
  table->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  layout->addWidget(table);
  auto refresh = [this, table] {
    QSignalBlocker guard(table);
    auto current = table->currentItem();
    QString selected =
        current ? current->data(0, Qt::UserRole).toString() : QString();
    auto number = current ? current->text(1) : QString();
    table->clear();
    auto list = pointList();
    for (auto file = list.cbegin(); file != list.cend(); ++file)
      for (auto it = file->cbegin(); it != file->cend(); ++it) {
        auto path = file.key();
        auto line = it.key();
        QString display = path;
        if (auto p = findPage(path))
          display = p->filename;
        auto row = new QTreeWidgetItem(
            table, {display, QString::number(line),
                    QString::number(hits.value(pointId(path, line))),
                    QString::number(it->first),
                    it->interval ? QString::number(it->interval) : loc("Once"),
                    it->process, it->condition, it->logMessage});
        row->setData(0, Qt::UserRole, path);
        row->setToolTip(0, path);
        row->setCheckState(0, it->enabled ? Qt::Checked : Qt::Unchecked);
        if (path == selected && number == row->text(1))
          table->setCurrentItem(row);
      }
    if (!table->currentItem())
      table->setCurrentItem(table->topLevelItem(0));
  };
  connect(table, &QTreeWidget::itemChanged, this,
          [this, table](QTreeWidgetItem *row, int col) {
            if (col != 0)
              return;
            auto path = row->data(0, Qt::UserRole).toString();
            int line = row->text(1).toInt();
            auto point = pointList().value(path).value(line);
            point.enabled = row->checkState(0) == Qt::Checked;
            changePoint(path, line, &point);
          });
  auto bar = new QHBoxLayout;
  layout->addLayout(bar);
  auto button = [&](QString label, auto action) {
    auto btn = new QPushButton(loc(label));
    btn->setObjectName(label);
    bar->addWidget(btn);
    connect(btn, &QPushButton::clicked, dialog, action);
  };
  auto edit = [this, dialog, refresh](QString path, int line) {
    auto editor =
        editPoint(path, line, pointList().value(path).value(line), dialog);
    connect(editor, &QDialog::accepted, dialog, refresh);
  };
  button("At cursor", [this, edit] {
    if (auto p = dynamic_cast<PrgPage *>(tabs->currentWidget()))
      edit(key(p), p->textCursor().blockNumber() + 1);
  });
  button("Edit", [table, edit] {
    if (auto row = table->currentItem())
      edit(row->data(0, Qt::UserRole).toString(), row->text(1).toInt());
  });
  auto jump = [this, dialog, table] {
    auto row = table->currentItem();
    if (!row)
      return;
    auto path = row->data(0, Qt::UserRole).toString();
    int line = row->text(1).toInt();
    dialog->accept();
    debugLocation(path, line);
  };
  button("Go to", jump);
  connect(table, &QTreeWidget::itemDoubleClicked, dialog, jump);
  for (auto action : {QString("Enable all"), QString("Disable all"),
                      QString("Delete"), QString("Reset hits")})
    button(action, [this, table, refresh, action] {
      if (action == "Reset hits")
        hits.clear();
      else if (action == "Delete") {
        for (auto row : table->selectedItems())
          changePoint(row->data(0, Qt::UserRole).toString(),
                      row->text(1).toInt(), nullptr);
      } else {
        auto list = pointList();
        for (auto file = list.begin(); file != list.end(); ++file)
          for (auto it = file->begin(); it != file->end(); ++it) {
            it->enabled = action == "Enable all";
            changePoint(file.key(), it.key(), &it.value());
          }
      }
      refresh();
    });
  button("Close", [dialog] { dialog->accept(); });
  refresh();
  auto timer = new QTimer(dialog);
  connect(timer, &QTimer::timeout, dialog, [this, table] {
    QSignalBlocker guard(table);
    for (int i = 0; i < table->topLevelItemCount(); ++i) {
      auto row = table->topLevelItem(i);
      auto id =
          pointId(row->data(0, Qt::UserRole).toString(), row->text(1).toInt());
      row->setText(2, QString::number(hits.value(id)));
    }
  });
  timer->start(250);
  dialog->resize(850, 380);
  dialog->open();
}
