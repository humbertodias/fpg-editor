// Desktop files retain absolute paths in tabs. Only the tree and entry selector
// use paths relative to the project root.
QTreeWidget *tree = new QTreeWidget;
QComboBox *mainFile = new QComboBox;
QLabel *projectName = new QLabel;
QStringList files;

QString localPath(QWidget *widget) const {
  if (auto p = dynamic_cast<PrgPage *>(widget))
    return p->path;
  if (auto a = dynamic_cast<AssetTab *>(widget))
    return a->path;
  return {};
}
// Only an explicit folder selection populates files. Other documents are
// listed by tab, including when two directories contain the same filename.
QHash<QString, QPointer<QWidget>> standaloneTabs;
QString projectPath(const QString &path) const {
  if (bennu->projectRoot.isEmpty() || !QDir::isAbsolutePath(path))
    return {};
  auto relative = QDir(bennu->projectRoot).relativeFilePath(path);
  if (QDir::isAbsolutePath(relative) || relative.startsWith("../"))
    return {};
  return relative;
}
void selectFile() {
  auto current = tabs->currentWidget();
  if (!current)
    return;
  auto name = standaloneTabs.key(current);
  if (name.isEmpty())
    name = projectPath(localPath(current));
  ProjectTree::select(tree, name);
}
void refreshTree() {
  auto names = files;
  auto previous = standaloneTabs.value(mainFile->currentText());
  standaloneTabs.clear();
  QStringList programs;
  for (int i = 0; i < tabs->count(); ++i) {
    auto w = tabs->widget(i);
    auto path = localPath(w);
    if (files.contains(projectPath(path)))
      continue;
    auto source = dynamic_cast<PrgPage *>(w);
    QString label = source ? source->filename : QFileInfo(path).fileName();
    auto unique = label;
    for (int n = 2; names.contains(unique); ++n)
      unique = QString("%1 (%2).%3")
                   .arg(QFileInfo(label).completeBaseName())
                   .arg(n)
                   .arg(QFileInfo(label).suffix());
    standaloneTabs.insert(unique, w);
    names << unique;
    if (source && label.endsWith(".prg", Qt::CaseInsensitive))
      programs << unique;
  }
  if (bennu->projectRoot.isEmpty()) {
    QSignalBlocker blocker(mainFile);
    mainFile->clear();
    mainFile->addItems(programs);
    auto selected = standaloneTabs.key(tabs->currentWidget());
    mainFile->setCurrentText(
        programs.contains(selected) ? selected : standaloneTabs.key(previous));
  }
  ProjectTree::populate(tree, names, mainFile->currentText(), {});
  for (QTreeWidgetItemIterator it(tree); *it; ++it) {
    auto w = standaloneTabs.value((*it)->data(0, Qt::UserRole).toString());
    if (w && !localPath(w).isEmpty())
      (*it)->setToolTip(0, localPath(w));
  }
  selectFile();
}
void openLocal(QString path) {
  if (path.isEmpty() || !ProjectTree::editable(path))
    return;
  path = QFileInfo(path).absoluteFilePath();
  for (int i = 0; i < tabs->count(); ++i)
    if (localPath(tabs->widget(i)) == path) {
      tabs->setCurrentIndex(i);
      return;
    }
  QFile file(path);
  bool code = ProjectTree::code(path);
  if (!file.open(QIODevice::ReadOnly) ||
      file.size() > (code ? 16 : 64) * 1024 * 1024) {
    error(loc("Cannot open file. Check encoding and size.") + " " + path);
    return;
  }
  auto data = file.readAll();
  if (file.error() != QFile::NoError) {
    error(file.errorString());
    return;
  }
  if (code) {
    add(path, data, path);
    return;
  }
  openAsset(path, data);
}
bool saveAsset(AssetTab *asset, bool as = false) {
  auto path = asset->path;
  if (as || asset->loose) {
    path = QFileDialog::getSaveFileName(this, loc("Save as"), path);
    if (path.isEmpty())
      return false;
    if (QFileInfo(path).suffix().isEmpty())
      path += "." + QFileInfo(asset->path).suffix();
    for (int i = 0; i < tabs->count(); ++i)
      if (tabs->widget(i) != asset && localPath(tabs->widget(i)) == path) {
        error(loc("Duplicate file name: %1").arg(path));
        return false;
      }
  } else if (!asset->dirty)
    return true;
  const auto data = asset->serialize();
  QSaveFile file(path);
  if (data.isEmpty() || !file.open(QIODevice::WriteOnly) ||
      file.write(data) != data.size() || !file.commit()) {
    error(loc("Project save failed.") + " " + asset->path);
    return false;
  }
  asset->path = path;
  asset->loose = false;
  asset->storedGzip = AssetBytes::compressed(data);
  tagCompression(tabs, asset, asset->storedGzip);
  tabs->setTabToolTip(tabs->indexOf(asset), path);
  asset->dirty = false;
  tabs->setTabText(tabs->indexOf(asset), QFileInfo(asset->path).fileName());
  includeSavedFile(path);
  return true;
}
void includeSavedFile(const QString &path) {
  auto relative = projectPath(path);
  if (!relative.isEmpty() && !files.contains(relative)) {
    files << relative;
    files.sort(Qt::CaseInsensitive);
    if (relative.endsWith(".prg", Qt::CaseInsensitive))
      mainFile->addItem(relative);
  }
  refreshTree();
}
void openFolder(QString root) {
  if (root.isEmpty())
    return;
  QDir dir(root);
  QStringList paths;
  QDirIterator it(
      root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
      QDirIterator::Subdirectories);
  while (it.hasNext()) {
    auto path = dir.relativeFilePath(it.next());
    paths << (it.fileInfo().isDir() ? path + "/" : path);
  }
  paths.sort(Qt::CaseInsensitive);
  auto programs = paths.filter(
      QRegularExpression("\\.prg$", QRegularExpression::CaseInsensitiveOption));
  if (paths.isEmpty()) {
    error(loc("No PRG file found."));
    return;
  }
  auto preferred = programs.value(0);
  for (const auto &name : programs)
    if (name.compare("main.prg", Qt::CaseInsensitive) == 0)
      preferred = name;
  bennu->projectRoot = root;
  files = paths;
  projectName->setText(dir.dirName());
  projectName->setToolTip(root);
  QSignalBlocker blocker(mainFile);
  mainFile->clear();
  mainFile->addItems(programs);
  mainFile->setCurrentText(preferred);
  refreshTree();
  if (!preferred.isEmpty())
    openLocal(dir.filePath(preferred));
}
PrgPage *program() {
  if (mainFile->currentText().isEmpty())
    return page();
  if (bennu->projectRoot.isEmpty())
    return dynamic_cast<PrgPage *>(
        standaloneTabs.value(mainFile->currentText()).data());
  const auto path = QDir(bennu->projectRoot).filePath(mainFile->currentText());
  auto find = [&]() -> PrgPage * {
    for (int i = 0; i < tabs->count(); ++i)
      if (localPath(tabs->widget(i)) == path)
        return dynamic_cast<PrgPage *>(tabs->widget(i));
    return nullptr;
  };
  if (!find())
    openLocal(path);
  auto main = find();
  if (!main)
    return nullptr;
  QList<QWidget *> dirty;
  QStringList names;
  for (int i = 0; i < tabs->count(); ++i) {
    auto w = tabs->widget(i);
    auto relative = QDir(bennu->projectRoot).relativeFilePath(localPath(w));
    if (w == main || !files.contains(relative))
      continue;
    auto asset = dynamic_cast<AssetTab *>(w);
    auto p = dynamic_cast<PrgPage *>(w);
    if ((asset && asset->dirty) || (p && p->document()->isModified())) {
      dirty << w;
      names << relative;
    }
  }
  if (!dirty.isEmpty()) {
    if (QMessageBox::question(
            this, loc("Save"), loc("Save") + "?\n" + names.join("\n"),
            QMessageBox::Save | QMessageBox::Cancel) != QMessageBox::Save)
      return nullptr;
    for (auto w : dirty) {
      if (auto asset = dynamic_cast<AssetTab *>(w)) {
        if (!saveAsset(asset))
          return nullptr;
      } else {
        auto p = static_cast<PrgPage *>(w);
        QByteArray data;
        QSaveFile file(p->path);
        if (!p->serialize(data) || !file.open(QIODevice::WriteOnly) ||
            file.write(data) != data.size() || !file.commit()) {
          error(loc("Project save failed.") + " " + p->path);
          return nullptr;
        }
        p->document()->setModified(false);
        tabs->setTabText(tabs->indexOf(p), p->filename);
      }
    }
  }
  return main;
}
void chooseProjectFolder() {
  if (bennu->busy())
    return;
  auto dialog =
      new QFileDialog(this, loc("Open folder as project…"), bennu->projectRoot);
  dialog->setFileMode(QFileDialog::Directory);
  dialog->setOption(QFileDialog::ShowDirsOnly);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(dialog, &QFileDialog::fileSelected, this,
          [this](const QString &path) {
            if (!bennu->busy())
              openFolder(path);
          });
  dialog->open();
}
void editProjectPath(QString command, QString path) {
  const auto root = bennu->projectRoot;
  QDir dir(root);
  ProjectFolder::edit(
      this, command, path, files, mainFile->currentText(),
      bennu->dirtyProjectPath(dir.filePath(path)),
      [this, root, dir, path](QString from, QString to) {
        if (bennu->busy() || root != bennu->projectRoot ||
            !files.contains(path))
          return;
        const auto source = dir.absoluteFilePath(from);
        const auto target = to.isEmpty() ? QString() : dir.absoluteFilePath(to);
        const auto canonical = dir.canonicalPath();
        QFileInfo info(source);
        const bool folder = path.endsWith('/');
        const auto main = mainFile->currentText();
        if (canonical.isEmpty() || info.isSymLink() || info.isDir() != folder ||
            info.canonicalFilePath() != QDir(canonical).filePath(from) ||
            (to.isEmpty() && ProjectFolder::contains(from, main))) {
          error(loc("Invalid path or duplicate name."));
          return;
        }
        if (!to.isEmpty()) {
          auto parent = QFileInfo(target).dir();
          if (ProjectFolder::contains(from, to) || QFileInfo::exists(target) ||
              QFileInfo(target).isSymLink() ||
              parent.canonicalPath() !=
                  QDir::cleanPath(
                      QDir(canonical).filePath(QFileInfo(to).path()))) {
            error(loc("Invalid path or duplicate name."));
            return;
          }
          if (!bennu->relocateDesktop(files, main, from, to))
            return;
        } else if (!(folder ? QDir(source).removeRecursively()
                            : QFile::remove(source))) {
          error(loc("Project save failed.") + " " + from);
          return;
        }
        auto moved = [&](const QString &name) {
          if (!ProjectFolder::contains(from, name))
            return name;
          return to.isEmpty() ? QString() : to + name.mid(from.size());
        };
        for (auto &name : files) {
          if (!ProjectFolder::contains(from, name))
            continue;
          const auto next = moved(name);
          if (ProjectTree::code(name))
            bennu->relocatePoints(dir.filePath(name), next.isEmpty()
                                                          ? QString()
                                                          : dir.filePath(next));
          name = next;
        }
        files.removeAll(QString());
        files.sort(Qt::CaseInsensitive);
        QSignalBlocker blocker(mainFile);
        mainFile->clear();
        mainFile->addItems(files.filter(QRegularExpression(
            "\\.prg$", QRegularExpression::CaseInsensitiveOption)));
        mainFile->setCurrentText(moved(main));
        bennu->updateProjectTabs(source, target);
        refreshTree();
        ProjectTree::select(tree, moved(path));
      });
}
void folderMenu(QPoint pos) {
  auto item = tree->itemAt(pos);
  auto folder = item ? item->data(0, Qt::UserRole).toString() : QString();
  auto root = bennu->projectRoot;
  if (root.isEmpty() || folder.isEmpty() || !files.contains(folder) ||
      bennu->busy())
    return;
  auto store = [this, root, folder](QString path, const QByteArray &data) {
    auto dest = QDir(root).filePath(path);
    auto parent = QFileInfo(dest).dir().canonicalPath();
    auto canonical = QDir(root).canonicalPath();
    if (root != bennu->projectRoot || canonical.isEmpty() || parent.isEmpty() ||
        parent != QDir::cleanPath(QDir(canonical).filePath(folder)))
      return false;
    QFile file(dest);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
      return false;
    if (file.write(data) == data.size() && file.flush())
      return true;
    file.remove();
    return false;
  };
  auto menu = new QMenu(tree);
  connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
  if (folder.endsWith('/')) {
    menu->addAction(loc("New file"), this, [=] {
      ProjectFolder::create(tree, folder,
                            [=](QString path, const QByteArray &bytes) {
                              if (!store(path, bytes))
                                return false;
                              auto dest = QDir(root).filePath(path);
                              includeSavedFile(dest);
                              openLocal(dest);
                              return true;
                            });
    });
    menu->addAction(loc("Import files…"), this, [=] {
      ProjectFolder::importFiles(tree, folder, store, [=](QStringList added) {
        for (const auto &path : added) {
          files << path;
          if (path.endsWith(".prg", Qt::CaseInsensitive))
            mainFile->addItem(path);
        }
        files.sort(Qt::CaseInsensitive);
        refreshTree();
        ProjectTree::select(tree, added.first());
      });
    });
    menu->addSeparator();
  }
  for (QString command : {"Rename", "Move", "Delete"})
    menu->addAction(loc(command), this, [this, command, folder] {
      editProjectPath(command, folder);
    });
  menu->popup(tree->viewport()->mapToGlobal(pos));
}
QWidget *desktopExplorer(QVBoxLayout *layout) {
  auto side = new QWidget;
  auto column = new QVBoxLayout(side);
  column->setContentsMargins(0, 0, 0, 0);
  side->setMinimumWidth(155);
  side->setMaximumWidth(380);
  projectName->setText(loc("Project"));
  Language::onChange(this, [this] {
    if (bennu->projectRoot.isEmpty())
      projectName->setText(loc("Project"));
  });
  projectName->setTextFormat(Qt::PlainText);
  projectName->setObjectName("paneTitle");
  projectName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  column->addWidget(projectName);
  column->addWidget(tree, 1);
  auto open = Language::text(new QPushButton, "Open folder");
  open->setAutoDefault(false);
  column->addWidget(open);
  connect(open, &QPushButton::clicked, this, &PrgEditor::chooseProjectFolder);
  tree->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(tree, &QTreeWidget::customContextMenuRequested, this,
          &PrgEditor::folderMenu);
  ProjectTree::setup(tree, [this](QString path) {
    if (auto w = standaloneTabs.value(path)) {
      tabs->setCurrentWidget(w);
      return;
    }
    if (files.contains(path))
      openLocal(QDir(bennu->projectRoot).filePath(path));
  });
  auto row = new QHBoxLayout;
  row->addWidget(Language::text(new QLabel, "Main program"));
  mainFile->setMinimumContentsLength(10);
  mainFile->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  row->addWidget(mainFile, 1);
  auto controls = tabs->cornerWidget();
  tabs->setCornerWidget(nullptr);
  row->addWidget(controls);
  controls->show();
  layout->insertLayout(1, row);
  connect(mainFile, &QComboBox::activated, this, [this] {
    if (bennu->projectRoot.isEmpty()) {
      if (auto w = standaloneTabs.value(mainFile->currentText()))
        tabs->setCurrentWidget(w);
    } else
      refreshTree();
  });
  connect(tabs, &QTabWidget::currentChanged, this, [this] { selectFile(); });
  bennu->mainPage = [this] { return program(); };
  refreshTree();
  return side;
}
