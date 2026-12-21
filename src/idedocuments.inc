// Standalone documents share the project editors, but never become part of
// an IndexedDB snapshot unless explicitly imported into the project.
bool activateLoose(const QString &name) {
  for (int i = 0; i < tabs->count(); ++i) {
    auto w = tabs->widget(i);
    auto p = dynamic_cast<PrgPage *>(w);
    auto a = dynamic_cast<AssetTab *>(w);
    if ((p && p->path.isEmpty() && p->filename == name) ||
        (a && a->loose && a->path == name)) {
      tabs->setCurrentIndex(i);
      return true;
    }
  }
  return false;
}
QString unusedName(QString ext) const {
  for (int n = 1;; ++n) {
    QString name = QString("untitled%1.%2").arg(n).arg(ext);
    bool used = false;
    for (int i = 0; i < tabs->count(); ++i)
      if (tabs->tabText(i).split(" *").first() == name)
        used = true;
#ifndef Q_OS_WASM
    used |= files.contains(name);
#endif
    if (!used)
      return name;
  }
}
void saveStandalone(AssetTab *asset, bool as = false) {
#ifdef Q_OS_WASM
  auto data = asset->serialize();
  if (data.isEmpty())
    return error(loc("Project save failed."));
  if (as) {
    auto dialog = new QInputDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(loc("Save as"));
    dialog->setLabelText(loc("File name"));
    dialog->setTextValue(asset->path);
    connect(dialog, &QInputDialog::textValueSelected, this,
            [this, data](QString name) {
              name = QFileInfo(name.trimmed()).fileName();
              if (!name.isEmpty())
                QFileDialog::saveFileContent(data, name, this);
            });
    dialog->open();
  } else
    QFileDialog::saveFileContent(data, asset->path, this);
  feedback->setText(loc("Download requested. Check the saved file."));
#else
  saveAsset(asset, as);
#endif
}
void openAsset(QString path, const QByteArray &bytes, bool fresh = false) {
  auto asset = new AssetTab;
  asset->path = path;
  asset->loose = fresh || !QFileInfo(path).isAbsolute();
  asset->onSave = [this, asset] { saveStandalone(asset); };
  asset->onChange = [this, asset] {
    tabs->setTabText(tabs->indexOf(asset),
                     QFileInfo(asset->path).fileName() + " *");
  };
  if (!asset->load(bytes)) {
    delete asset;
    return error(loc("Cannot open file. Check encoding and size.") + " " +
                 path);
  }
  for (auto b : asset->findChildren<QPushButton *>())
    b->setAutoDefault(false);
  auto i = tabs->addTab(asset, QFileInfo(path).fileName());
  tabs->setTabToolTip(i, path);
  tabs->setCurrentIndex(i);
  if (fresh)
    asset->changed();
}
void newDocument(QString ext) {
  auto name = unusedName(ext);
  if (ext == "prg" || ext == "inc") {
    add(name);
    return;
  }
  openAsset(name, ProjectFolder::blank(ext), true);
}
void openDocument(QString path, const QByteArray &bytes) {
  if (!ProjectTree::editable(path))
    return error(loc("Cannot open file. Check encoding and size.") + " " +
                 path);
#ifndef Q_OS_WASM
  openLocal(path);
#else
  if (activateLoose(path))
    return;
  if (ProjectTree::code(path))
    add(path, bytes);
  else
    openAsset(path, bytes);
#endif
}
#ifndef NO_BENNU_WEB
void newProject() {
  auto dialog = new QDialog(this);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("New project"));
  auto form = new QFormLayout(dialog);
  auto name = new QLineEdit;
  name->setObjectName("projectNameInput");
  name->setMinimumWidth(270);
  form->addRow(loc("Project name"), name);
#ifndef Q_OS_WASM
  auto location = new QLineEdit(QDir::homePath());
  location->setObjectName("projectParent");
  auto browse = new QPushButton(loc("Open folder"));
  browse->setAutoDefault(false);
  auto row = new QHBoxLayout;
  row->addWidget(location);
  row->addWidget(browse);
  form->addRow(loc("Parent folder"), row);
  connect(browse, &QPushButton::clicked, dialog, [=] {
    auto path = QFileDialog::getExistingDirectory(dialog, loc("Parent folder"),
                                                  location->text());
    if (!path.isEmpty())
      location->setText(path);
  });
#endif
  form->addRow(new QLabel("main.prg   ·   code/   ·   assets/"));
  auto message = new QLabel;
  form->addRow(message);
  auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Cancel)->setText(loc("Cancel"));
  buttons->addButton(loc("Create project"), QDialogButtonBox::AcceptRole)
      ->setDefault(true);
  form->addRow(buttons);
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    auto title = name->text().trimmed();
    if (title.isEmpty() || title.endsWith('.') ||
        title.contains(QRegularExpression(R"([/\\:*?"<>|\x00-\x1f])"))) {
      message->setText(loc("Invalid path or duplicate name."));
      return;
    }
#ifdef Q_OS_WASM
    bennu->createProject(title);
#else
    QDir parent(location->text());
    if (!parent.isAbsolute() || !parent.exists() || parent.exists(title)) {
      message->setText(loc("Invalid path or duplicate name."));
      return;
    }
    if (!ProjectTemplate::create(parent, title)) {
      message->setText(loc("Project save failed."));
      return;
    }
    openFolder(parent.filePath(title));
#endif
    dialog->accept();
  });
  dialog->open();
  name->setFocus();
}
#endif
void setupDocuments(QToolBar *tools) {
  auto create = new QToolButton;
  create->setText(loc("New"));
  create->setObjectName("newDocument");
  create->setPopupMode(QToolButton::InstantPopup);
  auto menu = new QMenu(create);
  for (QString ext : {"prg", "inc", "fpg", "map", "fnt", "fnx"})
    menu->addAction(ext.toUpper(), this, [this, ext] { newDocument(ext); });
  menu->addAction(loc("Generate font"), this, [this] {
    generateFont(this, [this](QByteArray data) {
      openAsset(unusedName("fnx"), data, true);
    });
  });
#ifndef NO_BENNU_WEB
  menu->addSeparator();
  auto project = menu->addAction(loc("New project"), this, [this] { newProject(); });
  project->setObjectName("newProject");
  connect(menu, &QMenu::aboutToShow, this,
          [this, project] { project->setEnabled(!bennu->busy()); });
#endif
  create->setMenu(menu);
  tools->addWidget(create);
  connect(new QShortcut(QKeySequence::New, this), &QShortcut::activated, this,
          [this] { newDocument("prg"); });
}
void installIdeDrops() {
  setAcceptDrops(true);
  installFileDrops(
      [guard = QPointer<PrgEditor>(this)](QPoint position) -> FileBatch {
        if (!guard || QApplication::activeModalWidget())
          return {};
        auto tabs = guard->tabs;
        auto bar = tabs->tabBar();
        int i = bar->tabAt(bar->mapFromGlobal(position));
        auto target = i >= 0 ? tabs->widget(i) : tabs->currentWidget();
        auto asset = dynamic_cast<AssetTab *>(target);
        FileBatch images;
        if (asset && asset->imageDrop && asset->widget()->isEnabled())
          images = asset->imageDrop();
        return {guard.data(),
                [guard, images](QString path, const QByteArray &bytes) {
                  if (guard && ProjectTree::editable(path))
                    guard->openDocument(path, bytes);
                  else if (images.owner)
                    images.receive(path, bytes);
                },
                [images] {
                  if (images.owner)
                    images.finish();
                }};
      });
}
