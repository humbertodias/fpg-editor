QWidget *BennuPanel::explorer() {
  buildRow = tabs->cornerWidget();
  projectBar = new QWidget;
  auto bar = new QHBoxLayout(projectBar);
  bar->setContentsMargins(0, 0, 0, 0);
  bar->addWidget(new QLabel(loc("Main program")));
  mainChoice = new QComboBox;
  mainChoice->setMinimumContentsLength(10);
  mainChoice->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  bar->addWidget(mainChoice, 1);
  auto code = new QToolButton;
  code->setText(loc("Code tools"));
  code->setFixedHeight(mainChoice->sizeHint().height());
  code->setMenu(codeMenu(code));
  code->setPopupMode(QToolButton::InstantPopup);
  bar->addWidget(code);
  connect(mainChoice, &QComboBox::activated, this, [this](int index) {
    entry = mainChoice->itemText(index);
    rebuild();
    scheduleSave();
  });
  static_cast<QVBoxLayout *>(parentWidget()->layout())
      ->insertWidget(1, projectBar);
  projectBar->hide();
  sidebar = new QWidget;
  sidebar->setMinimumWidth(175);
  sidebar->setMaximumWidth(380);
  sidebar->resize(220, 500);
  auto layout = new QVBoxLayout(sidebar);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(4);
  heading = new QLabel;
  heading->setTextFormat(Qt::PlainText);
  heading->setStyleSheet(
      "background:#26374a;color:white;font-weight:bold;padding:7px;");
  heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  layout->addWidget(heading);
  treeView = new QTreeWidget;
  treeView->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
  treeView->setUniformRowHeights(true);
  treeView->setIndentation(14);
  treeView->setHeaderHidden(true);
  treeView->setExpandsOnDoubleClick(true);
  treeView->setContextMenuPolicy(Qt::CustomContextMenu);
  layout->addWidget(treeView, 1);
  auto row = new QGridLayout;
  row->setSpacing(3);
  layout->addLayout(row);
  auto selected = [this] {
    auto item = treeView->currentItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
  };
  auto menu = new QMenu(treeView);
  menu->addAction(loc("Open"), this,
                  [this, selected] { openPath(selected()); });
  menu->addSeparator();
  auto button = [&](QString key, int index, auto fn) {
    auto b = new QPushButton(loc(key));
    b->setAutoDefault(false);
    row->addWidget(b, index / 2, index % 2);
    connect(b, &QPushButton::clicked, this, fn);
    menu->addAction(loc(key), this, fn);
  };
  auto create = [this, selected](bool folder) {
    const auto path = selected();
    if (restoring)
      return;
    newItem(nullptr, path.endsWith('/') ? path : QString(), folder);
  };
  button("New file", 0, [create] { create(false); });
  button("New folder", 1, [create] { create(true); });
  button("Rename", 2, [this] { editPath("Rename"); });
  button("Move", 3, [this] { editPath("Move"); });
  button("Delete", 4, [this] { editPath("Delete"); });
  button("Export ZIP", 5, [this] { saveProject(true); });
  connect(treeView, &QTreeWidget::customContextMenuRequested, this,
          [this, menu](QPoint pos) {
            treeView->setCurrentItem(treeView->itemAt(pos));
            menu->popup(treeView->viewport()->mapToGlobal(pos));
          });
  connect(treeView, &QTreeWidget::itemActivated, this,
          [this, selected] { openPath(selected()); });
  saveStatus = new QLabel;
  saveStatus->setStyleSheet("color:#256351");
  autosave.setSingleShot(true);
  connect(&autosave, &QTimer::timeout, this, [this] { saveProject(); });
  connect(tabs, &QTabWidget::currentChanged, this, [this] {
    scheduleSave();
    const auto path = tabPath(tabs->currentWidget());
    if (path.isEmpty())
      return;
    for (QTreeWidgetItemIterator it(treeView); *it; ++it)
      if ((*it)->data(0, Qt::UserRole).toString() == path) {
        treeView->setCurrentItem(*it);
        break;
      }
  });
  connect(tabs->tabBar(), &QTabBar::tabMoved, this, &BennuPanel::scheduleSave);
  sidebar->hide();
  return sidebar;
}
void BennuPanel::rebuild() {
  if (projectBar->isHidden()) {
    tabs->setCornerWidget(nullptr);
    projectBar->layout()->addWidget(buildRow);
    buildRow->show();
    projectBar->show();
  }
  mainChoice->clear();
  mainChoice->addItems(paths.filter(QRegularExpression(
      "\\.prg$", QRegularExpression::CaseInsensitiveOption)));
  mainChoice->setCurrentText(entry);
  heading->setText(root);
  heading->setToolTip(root + " • " + entry);
  treeView->clear();
  QHash<QString, QTreeWidgetItem *> dirs;
  dirs.insert("", treeView->invisibleRootItem());
  for (const auto &path : paths) {
    QString prefix;
    auto parts = path.split('/', Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
      auto parent = dirs.value(prefix);
      bool folder = i + 1 < parts.size() || path.endsWith('/');
      prefix += parts[i] + (folder ? "/" : "");
      if (dirs.contains(prefix))
        continue;
      auto item = new QTreeWidgetItem(parent, {parts[i]});
      dirs.insert(prefix, item);
      item->setData(0, Qt::UserRole, prefix);
      item->setToolTip(0, prefix);
      item->setIcon(0, style()->standardIcon(folder ? QStyle::SP_DirIcon
                                             : prefix == entry
                                                 ? QStyle::SP_MediaPlay
                                                 : QStyle::SP_FileIcon));
      if (prefix == entry) {
        auto font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
      }
      if (prefix == tabPath(tabs->currentWidget()))
        treeView->setCurrentItem(item);
    }
  }
  treeView->expandToDepth(0);
  sidebar->show();
}
void BennuPanel::openPath(QString path) {
  if (restoring || !editable(path))
    return;
  for (int i = 0; i < tabs->count(); ++i) {
    if (tabPath(tabs->widget(i)) == path) {
      tabs->setCurrentIndex(i);
      return;
    }
  }
  requestSource(path);
}
void BennuPanel::editPath(QString command) {
  if (restoring || !treeView->currentItem())
    return;
  auto from = treeView->currentItem()->data(0, Qt::UserRole).toString();
  if (from.endsWith('/'))
    from.chop(1);
  if (from.isEmpty())
    return;
  if (command == "Delete") {
    if (entry == from || entry.startsWith(from + "/")) {
      show();
      log(loc("Select another main program first."));
      return;
    }
    auto box =
        new QMessageBox(QMessageBox::Warning, loc("Delete"),
                        loc("Delete from project?") + "\n" + from,
                        QMessageBox::Yes | QMessageBox::Cancel, parentWidget());
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setTextFormat(Qt::PlainText);
    box->button(QMessageBox::Yes)->setText(loc("Delete"));
    box->button(QMessageBox::Cancel)->setText(loc("Cancel"));
    box->setDefaultButton(QMessageBox::Cancel);
    connect(box, &QDialog::finished, this, [this, from](int choice) {
      if (choice == QMessageBox::Yes)
        applyPath(from, {});
    });
    box->open();
    return;
  }
  const auto name = QFileInfo(from).fileName();
  auto input = new QInputDialog(parentWidget());
  input->setAttribute(Qt::WA_DeleteOnClose);
  input->setWindowTitle(loc(command));
  input->setOkButtonText(loc("Apply"));
  input->setCancelButtonText(loc("Cancel"));
  const auto base = from.left(from.size() - name.size());
  if (command == "Move") {
    input->setLabelText(loc("Destination folder"));
    QStringList dirs{"/"};
    for (auto path : paths)
      if (path.endsWith('/') && !path.startsWith(from + "/"))
        dirs.append("/" + path);
    input->setComboBoxItems(dirs);
    input->setTextValue("/" + base);
  } else {
    input->setLabelText(loc("File name"));
    input->setTextValue(name);
  }
  connect(input, &QInputDialog::textValueSelected, this,
          [this, from, name, base, command](QString value) {
            if (command == "Move") {
              applyPath(from, value.mid(1) + name);
              return;
            }
            value = value.trimmed();
            if (value.isEmpty() || value.contains('/') ||
                (editable(from) &&
                 QFileInfo(from).suffix().compare(QFileInfo(value).suffix(),
                                                  Qt::CaseInsensitive))) {
              show();
              log(loc("Invalid path or duplicate name."));
              return;
            }
            applyPath(from, base + value);
          });
  input->open();
}
void BennuPanel::applyPath(QString from, QString to) {
  if (from == to)
    return;
  auto inside = [&](const QString &p) {
    return p == from || p.startsWith(from + "/");
  };
  refreshIndex();
  const auto edits = index.relocated(paths, entry, from, to);
  QMap<QString, QByteArray> encoded;
  if (!prepare(edits, encoded))
    return;
  if (!relocateFile(from.toUtf8().constData(), to.toUtf8().constData(),
                    entry.toUtf8().constData())) {
    show();
    log(loc("Invalid path or duplicate name."));
    return;
  }
  commit(edits, encoded);
  remap(from, to);
  ++projectGeneration;
  if (inside(entry))
    entry = to + entry.mid(from.size());
  for (auto &path : paths)
    if (inside(path)) {
      auto next = to.isEmpty() ? QString() : to + path.mid(from.size());
      if (isSource(path)) {
        auto points = readPoints(path);
        if (!next.isEmpty())
          writePoints(next, points);
        writePoints(path, {});
      }
      path = next;
    }
  paths.removeAll(QString());
  paths.sort();
  for (int i = tabs->count() - 1; i >= 0; --i) {
    auto widget = tabs->widget(i);
    const auto path = tabPath(widget);
    if (!inside(path))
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
  if (!tabs->count())
    openSource({}, {});
  rebuild();
  saveProject();
}
