QWidget *BennuPanel::explorer() {
  buildRow = tabs->cornerWidget();
  projectBar = new QWidget;
  projectBar->setObjectName("projectBar");
  auto bar = new QHBoxLayout(projectBar);
  bar->setContentsMargins(0, 0, 0, 0);
  bar->addWidget(Language::text(new QLabel, "Main program"));
  mainChoice = new QComboBox;
  mainChoice->setMinimumContentsLength(10);
  mainChoice->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  bar->addWidget(mainChoice, 1);
  connect(mainChoice, &QComboBox::activated, this, [this](int index) {
    if (entry.isEmpty())
      return;
    entry = mainChoice->itemText(index);
    rebuild();
    scheduleSave();
  });
  static_cast<QVBoxLayout *>(parentWidget()->layout())
      ->insertWidget(1, projectBar);
  tabs->setCornerWidget(nullptr);
  bar->addWidget(buildRow);
  buildRow->show();
  sidebar = new QWidget;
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
  // Let the layout grow the sidebar when translated buttons need more space.
  treeView->setMinimumWidth(175);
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
  auto openAction = menu->addAction(loc("Open"), this,
                                    [this, selected] { openPath(selected()); });
  auto folderAction = [this, menu](bool importing) {
    const auto folder = menu->property("folder").toString();
    if (restoring || active || entry.isEmpty() || !folder.endsWith('/'))
      return;
    auto store = [this, token = projectGeneration](QString path,
                                                   const QByteArray &data) {
      if (token != projectGeneration || projectOwner != this || restoring ||
          paths.contains(path + "/") ||
          !createItem(path.toUtf8().constData(), data.constData(), data.size(),
                      false))
        return false;
      if (isSource(path))
        cacheSource(path, data);
      paths << path;
      return true;
    };
    if (importing) {
      ProjectFolder::importFiles(treeView, folder, store,
                                 [this](QStringList added) {
                                   paths.sort();
                                   rebuild();
                                   ProjectTree::select(treeView, added.first());
                                   scheduleSave();
                                 });
    } else {
      ProjectFolder::create(
          treeView, folder,
          [this, store](QString path, const QByteArray &bytes) {
            if (!store(path, bytes))
              return false;
            paths.sort();
            rebuild();
            openPath(path);
            scheduleSave();
            return true;
          });
    }
  };
  auto newFile = menu->addAction(loc("New file"), this,
                                 [folderAction] { folderAction(false); });
  auto importFiles = menu->addAction(loc("Import files…"), this,
                                     [folderAction] { folderAction(true); });
  Language::text(openAction, "Open");
  Language::text(newFile, "New file");
  Language::text(importFiles, "Import files…");
  menu->addSeparator();
  auto button = [&](QString key, int index, auto fn) {
    auto b = Language::text(new QPushButton, key);
    b->setAutoDefault(false);
    row->addWidget(b, index / 2, index % 2);
    b->setEnabled(false);
    connect(b, &QPushButton::clicked, this, fn);
    return Language::text(menu->addAction(QString(), this, fn), key);
  };
  auto create = [this, selected](bool folder) {
    const auto path = selected();
    if (restoring)
      return;
    newItem(nullptr, path.endsWith('/') ? path : QString(), folder);
  };
  auto rootFile = button("New file", 0, [create] { create(false); });
  button("New folder", 1, [create] { create(true); });
  button("Rename", 2, [this] { editPath("Rename"); });
  button("Move", 3, [this] { editPath("Move"); });
  button("Delete", 4, [this] { editPath("Delete"); });
  button("Export ZIP", 5, [this] { saveProject(true); });
  connect(treeView, &QTreeWidget::customContextMenuRequested, this,
          [=](QPoint pos) {
            if (entry.isEmpty())
              return;
            treeView->setCurrentItem(treeView->itemAt(pos));
            auto path = selected();
            if (path.isEmpty() || active || restoring)
              return;
            bool folder = path.endsWith('/');
            menu->setProperty("folder", path);
            newFile->setVisible(folder);
            importFiles->setVisible(folder);
            newFile->setEnabled(!active && !restoring);
            importFiles->setEnabled(!active && !restoring);
            openAction->setVisible(!folder);
            rootFile->setVisible(!folder);
            menu->popup(treeView->viewport()->mapToGlobal(pos));
          });
  ProjectTree::setup(treeView, [this](QString path) { openPath(path); });
  saveStatus = new QLabel;
  saveStatus->setStyleSheet("color:#72d2ab");
  autosave.setSingleShot(true);
  connect(&autosave, &QTimer::timeout, this, [this] { saveProject(); });
  connect(tabs, &QTabWidget::currentChanged, this, [this] {
    scheduleSave();
    if (entry.isEmpty()) {
      QTimer::singleShot(0, this, [this] {
        if (entry.isEmpty())
          rebuild();
      });
      return;
    }
    ProjectTree::select(treeView, tabPath(tabs->currentWidget()));
  });
  connect(tabs->tabBar(), &QTabBar::tabMoved, this, &BennuPanel::scheduleSave);
  Language::onChange(this, [this] {
    if (entry.isEmpty())
      heading->setText(loc("Project"));
    if (!saveStatus->text().isEmpty())
      saveStatus->setText(loc(saveStatus->property("statusKey").toString()));
  });
  heading->setText(loc("Project"));
  ProjectTree::populate(treeView, {}, {}, {});
  return sidebar;
}
void BennuPanel::rebuild() {
  auto previous = mainChoice->currentText();
  mainChoice->clear();
  for (auto button : sidebar->findChildren<QPushButton *>())
    button->setVisible(!entry.isEmpty());
  mainChoice->setEnabled(!entry.isEmpty());
  if (entry.isEmpty()) {
    QStringList names;
    for (int i = 0; i < tabs->count(); ++i)
      if (auto p = dynamic_cast<PrgPage *>(tabs->widget(i)))
        names << p->filename;
      else if (auto asset = dynamic_cast<AssetTab *>(tabs->widget(i)))
        names << asset->path;
    auto current = dynamic_cast<PrgPage *>(tabs->currentWidget());
    auto asset = dynamic_cast<AssetTab *>(tabs->currentWidget());
    auto name = current ? current->filename : asset ? asset->path : QString();
    for (const auto &file : names)
      if (file.endsWith(".prg", Qt::CaseInsensitive))
        mainChoice->addItem(file);
    mainChoice->setEnabled(mainChoice->count() > 1);
    mainChoice->setCurrentText(
        current && name.endsWith(".prg", Qt::CaseInsensitive) ? name
                                                              : previous);
    ProjectTree::populate(treeView, names, mainChoice->currentText(), name);
    heading->setText(loc("Project"));
    heading->setToolTip({});
    return;
  }
  mainChoice->addItems(paths.filter(QRegularExpression(
      "\\.prg$", QRegularExpression::CaseInsensitiveOption)));
  mainChoice->setCurrentText(entry);
  heading->setText(root);
  heading->setToolTip(root + " • " + entry);
  ProjectTree::populate(treeView, paths, entry, tabPath(tabs->currentWidget()));
  sidebar->show();
}
void BennuPanel::openPath(QString path) {
  if (restoring || !editable(path))
    return;
  for (int i = 0; i < tabs->count(); ++i) {
    auto page = dynamic_cast<PrgPage *>(tabs->widget(i));
    auto asset = dynamic_cast<AssetTab *>(tabs->widget(i));
    if (entry.isEmpty()
            ? (page && page->filename == path) || (asset && asset->path == path)
            : tabPath(tabs->widget(i)) == path) {
      tabs->setCurrentIndex(i);
      return;
    }
  }
  if (!entry.isEmpty())
    requestSource(path);
}
void BennuPanel::editPath(QString command) {
  if (active || restoring || entry.isEmpty() || !treeView->currentItem())
    return;
  auto path = treeView->currentItem()->data(0, Qt::UserRole).toString();
  ProjectFolder::edit(parentWidget(), command, path, paths, entry,
                      dirtyProjectPath(path), [this](QString from, QString to) {
    if (!active && !restoring)
      applyPath(from, to);
  });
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
  ++projectGeneration;
  if (inside(entry))
    entry = to + entry.mid(from.size());
  for (auto &path : paths)
    if (inside(path)) {
      auto next = to.isEmpty() ? QString() : to + path.mid(from.size());
      if (isSource(path))
        relocatePoints(path, next);
      path = next;
    }
  paths.removeAll(QString());
  paths.sort();
  updateProjectTabs(from, to);
  rebuild();
  saveProject();
}
