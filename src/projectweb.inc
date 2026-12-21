// Keep binary assets as browser File handles until the player needs them.
namespace {
QPointer<BennuPanel> projectOwner;
int projectGeneration = 0;
} // namespace

// clang-format off
EM_JS(void, clearProjectFiles, (), { globalThis.bennuFiles = null; });
EM_JS(void, chooseProject, (int token), {
  const picker = document.createElement('input');
  picker.type='file';
  picker.webkitdirectory=true;
  picker.multiple=true;
  picker.onchange=function(){
    const files=new Map();
    let root="";
    for(const file of picker.files){
      const parts=file.webkitRelativePath.split('/');
      root=parts.shift();
      if(!parts.length || parts.some(function(p){return !p || p.startsWith('.') || p.includes(String.fromCharCode(92));})) continue;
      const path=parts.join('/');
      if(path.toLowerCase()==='program.dcb')continue;
      files.set(path,file);
    }
    const json=JSON.stringify([root,Array.from(files.keys()).sort()]);
    const bytes=new TextEncoder().encode(json);
    const ptr=_malloc(bytes.length+1);
    HEAPU8.set(bytes,ptr);
    HEAPU8[ptr+bytes.length]=0;
    if(_projectChosen(token,ptr))globalThis.bennuFiles=files;
    _free(ptr);
  };
  picker.click();
});
EM_JS(void, readProjectSource, (int token,const char *name), {
  const path=UTF8ToString(name);
  const file=globalThis.bennuFiles.get(path);
  file.arrayBuffer().then(function(buffer){
    const ptr=_malloc(buffer.byteLength+1);
    HEAPU8.set(new Uint8Array(buffer),ptr);
    _projectRead(token,ptr,buffer.byteLength);
    _free(ptr);
  }).catch(function(){_projectRead(token,0,-1);});
});

// clang-format on
extern "C" EMSCRIPTEN_KEEPALIVE int projectChosen(int token, const char *json) {
  if (token != projectGeneration || !projectOwner || projectOwner->busy())
    return 0;
  auto data = QJsonDocument::fromJson(json).array();
  return projectOwner->importFolder(data.at(0).toString(),
                                    data.at(1).toVariant().toStringList());
}
extern "C" EMSCRIPTEN_KEEPALIVE void projectRead(int token, const char *ptr,
                                                 int size) {
  if (token == projectGeneration && projectOwner)
    projectOwner->readSource(ptr, size);
}

void BennuPanel::detachProject() {
  for (int i = 0; i < tabs->count(); ++i) {
    auto p = static_cast<PrgPage *>(tabs->widget(i));
    p->path.clear();
    tabs->setTabToolTip(i, p->filename);
  }
  dcb.clear();
  controls(false);
  paths.clear();
  entry.clear();
  root.clear();
  clearProjectFiles();
  ++projectGeneration;
}
bool BennuPanel::importFolder(QString folder, QStringList names) {
  auto main = names.filter(
      QRegularExpression("\\.prg$", QRegularExpression::CaseInsensitiveOption));
  if (main.isEmpty()) {
    show();
    log(loc("No PRG file found."));
    return false;
  }
  detachProject();
  root = folder;
  paths = names;
  entry = main.first();
  for (auto name : main)
    if (name.compare("main.prg", Qt::CaseInsensitive) == 0)
      entry = name;
  QTimer::singleShot(0, this, [this] { projectDialog(); });
  return true;
}
bool BennuPanel::isSource(const QString &path) {
  return path.endsWith(".prg", Qt::CaseInsensitive) ||
         path.endsWith(".inc", Qt::CaseInsensitive);
}
void BennuPanel::requestSource(QString path, QString diagnostic) {
  pendingPath = path;
  pendingDiagnostic = diagnostic;
  readProjectSource(++projectGeneration, path.toUtf8().constData());
}
void BennuPanel::readSource(const char *ptr, int size) {
  if (size < 0) {
    show();
    log(loc("Cannot open file. Check encoding and size."));
    return;
  }
  int count = tabs->count();
  openSource(pendingPath, QByteArray(ptr, size));
  if (tabs->count() > count && !pendingDiagnostic.isEmpty())
    jump(pendingDiagnostic);
}
void BennuPanel::projectDialog() {
  if (active)
    return;
  projectOwner = this;
  ++projectGeneration;
  if (paths.isEmpty()) {
    chooseProject(projectGeneration);
    return;
  }
  auto dialog = new QDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("Project") + " • " + root);
  dialog->resize(540, 420);
  auto layout = new QVBoxLayout(dialog);
  auto main = new QComboBox;
  main->addItems(paths.filter(QRegularExpression(
      "\\.prg$", QRegularExpression::CaseInsensitiveOption)));
  main->setCurrentText(entry);
  layout->addWidget(new QLabel(loc("Main program")));
  layout->addWidget(main);
  connect(main, &QComboBox::currentTextChanged, this,
          [this](QString value) { entry = value; });
  auto tree = new QTreeWidget;
  tree->setHeaderLabel(loc("Project files") + " (" +
                       QString::number(paths.size()) + ")");
  layout->addWidget(tree);
  QHash<QString, QTreeWidgetItem *> dirs;
  dirs.insert("", tree->invisibleRootItem());
  for (const auto &path : paths) {
    auto parts = path.split('/');
    QString prefix;
    auto parent = dirs.value("");
    for (int i = 0; i < parts.size(); ++i) {
      prefix += parts[i] + "/";
      if (!dirs.contains(prefix)) {
        auto item = new QTreeWidgetItem(parent, {parts[i]});
        bool file = i == parts.size() - 1;
        item->setIcon(0, style()->standardIcon(file ? QStyle::SP_FileIcon
                                                    : QStyle::SP_DirIcon));
        if (file)
          item->setData(0, Qt::UserRole, path);
        dirs.insert(prefix, item);
      }
      parent = dirs.value(prefix);
    }
    if (path == entry)
      tree->setCurrentItem(parent);
  }
  tree->expandToDepth(0);
  auto buttons = new QHBoxLayout;
  layout->addLayout(buttons);
  auto button = [&](QString key, auto fn) {
    auto b = new QPushButton(loc(key));
    buttons->addWidget(b);
    connect(b, &QPushButton::clicked, dialog, fn);
    return b;
  };
  button("Open folder", [this, dialog] {
    dialog->accept();
    chooseProject(++projectGeneration);
  });
  button("Close project", [this, dialog] {
    detachProject();
    dialog->accept();
  });
  auto open = [this, tree, dialog] {
    auto item = tree->currentItem();
    if (!item)
      return;
    auto path = item->data(0, Qt::UserRole).toString();
    if (!isSource(path))
      return;
    dialog->accept();
    for (int i = 0; i < tabs->count(); ++i)
      if (static_cast<PrgPage *>(tabs->widget(i))->path == path) {
        tabs->setCurrentIndex(i);
        return;
      }
    requestSource(path);
  };
  auto openButton = button("Open", open);
  openButton->setDefault(true);
  auto updateButton = [tree, openButton] {
    auto item = tree->currentItem();
    openButton->setEnabled(item &&
                           isSource(item->data(0, Qt::UserRole).toString()));
  };
  connect(tree, &QTreeWidget::currentItemChanged, dialog, updateButton);
  updateButton();
  connect(tree, &QTreeWidget::itemDoubleClicked, dialog, open);
  button("Close", [dialog] { dialog->accept(); });
  dialog->open();
}
