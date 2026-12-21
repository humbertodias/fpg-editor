QString BennuPanel::watchKey() const {
  auto page =
      active ? source.data() : dynamic_cast<PrgPage *>(tabs->currentWidget());
#ifdef Q_OS_WASM
  auto project = root.isEmpty()
                     ? QString("file/") + (page ? page->filename : QString())
                     : "project/" + root;
#else
  auto project = page ? projectFolder(page, QString()) : QString();
#endif
  return project.isEmpty()
             ? QString()
             : "debug-watches/" + QString::fromLatin1(project.toUtf8().toHex());
}
void BennuPanel::loadWatches() {
  auto id = watchKey();
  if (id == watchProject)
    return;
  watchProject = id;
  watches.clear();
  if (!id.isEmpty()) {
    auto expressions = readDebugSettings(id).value("expressions").toArray();
    for (auto expression : expressions)
      watches.append(expression.toString());
  }
}
void BennuPanel::watchDialog() {
  loadWatches();
  auto dialog = new QInputDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setLabelText(loc("Watches") + " " + loc("(one per line)"));
  dialog->setOption(QInputDialog::UsePlainTextEditForTextInput);
  dialog->setTextValue(watches.join('\n'));
  connect(dialog, &QInputDialog::textValueSelected, this, [this](QString text) {
    watches.clear();
    for (auto line : text.split('\n'))
      if (!line.trimmed().isEmpty())
        watches << line.trimmed();
    if (!watchProject.isEmpty()) {
      QJsonObject settings;
      if (!watches.isEmpty())
        settings["expressions"] = QJsonArray::fromStringList(watches);
      writeDebugSettings(watchProject, settings);
    }
    if (session.recording)
      session.metadata["watches"] = QJsonArray::fromStringList(watches);
    if (paused)
      updateWatches();
  });
  dialog->open();
}

void BennuPanel::updateWatches() {
  while (variables->topLevelItemCount() &&
         variables->topLevelItem(0)->data(0, Qt::UserRole + 1).toBool())
    delete variables->takeTopLevelItem(0);
  int row = 0;
  for (auto expression : watches) {
    auto value = Bennu::DebugExpression(values, expression).evaluate();
    auto item = new QTreeWidgetItem(
        QStringList{expression, value.isValid() ? value.toString() : "?"});
    item->setData(0, Qt::UserRole + 1, true);
    item->setForeground(0, QColor("#2866b8"));
    variables->insertTopLevelItem(row++, item);
  }
  variables->scrollToTop();
}

void BennuPanel::editValue(QTreeWidgetItem *item) {
  auto name = item->data(0, Qt::UserRole).toString();
  auto scope = item->toolTip(0);
  if (!paused || name.isEmpty() || scope == "local")
    return;
  auto dialog = new QInputDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setLabelText(loc("Edit value") + " • " + scope + "." + name);
  auto text = item->text(1);
  if (text.startsWith('"'))
    text = text.mid(1, text.size() - 2);
  dialog->setTextValue(text);
  connect(dialog, &QInputDialog::textValueSelected, this,
          [this, name, scope](QString value) {
            if (!paused)
              return;
            if (value.contains('\n') || value.contains('\r') ||
                value.toUtf8().size() > 250) {
              message(loc("Invalid value"));
              return;
            }
#ifndef Q_OS_WASM
            dapArguments = {{"scope",scope},{"name",name},{"value",value}};
            sendDebug("e");
#else
            sendDebug("e\t" + scope.toUtf8() + "\t" + name.toUtf8() + "\t" +
                      value.toUtf8() + "\n");
#endif
          });
  dialog->open();
}

void BennuPanel::addValue(QString scope, QString name, QString text) {
  auto key = scope.toUpper() + "." + name;
  values[key] = text;
  if (!values.contains(name))
    values[name] = text;
  QTreeWidgetItem *parent = variables->invisibleRootItem();
  static const QRegularExpression part(R"([^.\[]+|\[\d+\])");
  auto parts = part.globalMatch(name);
  while (parts.hasNext()) {
    auto m = parts.next();
    if (!parts.hasNext()) {
      auto item = new QTreeWidgetItem(parent, {m.captured(), text});
      item->setToolTip(0, scope);
      item->setToolTip(1, text);
      item->setData(0, Qt::UserRole, name);
      if (dataPoints.contains(scope + "." + name)) {
        item->setData(1, Qt::UserRole, true);
        item->setForeground(0, QColor("#b43360"));
        item->setToolTip(1, loc("Data breakpoint") + " • " + text);
      }
      return;
    }
    auto prefix = scope + "." + name.left(m.capturedEnd());
    if (!groups.contains(prefix)) {
      auto node = new QTreeWidgetItem(parent, QStringList{m.captured()});
      node->setToolTip(0, scope);
      groups[prefix] = node;
    }
    parent = groups[prefix];
  }
}
