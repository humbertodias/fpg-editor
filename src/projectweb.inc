#include "bitmapfont.h"
#include "projectasset.h"

namespace {
QPointer<BennuPanel> projectOwner;
int projectGeneration = 0;
int saveSerial = 0;
struct ProjectSave {
  QPointer<BennuPanel> owner;
  QList<QPair<QPointer<PrgPage>, int>> revisions;
};
QHash<int, ProjectSave> saves;
bool editable(const QString &path) {
  static const QRegularExpression pattern(
      "\\.(prg|inc|map|fpg|fnt|fnx)$",
      QRegularExpression::CaseInsensitiveOption);
  return path.contains(pattern);
}
} // namespace

// clang-format off
EM_JS(void, clearProjectFiles, (), {
  if(globalThis.bennuLibrary) globalThis.bennuLibrary.closeProject();
});
EM_JS(void, projectLibrary, (int token,const char *strings), {
  const labels=JSON.parse(UTF8ToString(strings));
  import('./bennu/projects.js').then(function(lib){
    globalThis.bennuLibrary=lib;
    lib.library(labels,function(project){
      const bytes=new TextEncoder().encode(JSON.stringify(project));
      const ptr=_malloc(bytes.length+1);
      HEAPU8.set(bytes,ptr);
      HEAPU8[ptr+bytes.length]=0;
      const ok=_projectChosen(token,ptr);
      _free(ptr);
      return ok;
    });
  }).catch(function(error){alert(String(error));});
});
EM_JS(void, beginSnapshot, (), {globalThis.projectChanges=new Map();});
EM_JS(void, changeFile, (const char *path,const char *data,int size), {
  globalThis.projectChanges.set(UTF8ToString(path),new Blob([HEAPU8.slice(data,data+size)]));
});
EM_JS(void, commitSnapshot, (int id,const char *entry,int download), {
  const files=globalThis.projectChanges;
  globalThis.projectChanges=null;
  globalThis.bennuLibrary.update(files,UTF8ToString(entry),download)
    .then(function(){_projectSaved(id,download?2:1);})
    .catch(function(error){console.error(error);_projectSaved(id,0);});
});
EM_JS(int, createItem, (const char *name,const char *data,int size,int folder), {
  try{
    const blob=folder?null:new Blob([HEAPU8.slice(data,data+size)]);
    globalThis.bennuLibrary.create(UTF8ToString(name),blob).catch(function(error){alert(String(error));});
    return 1;
  }catch(error){return 0;}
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
                                    data.at(1).toVariant().toStringList(),
                                    data.at(2).toString());
}
extern "C" EMSCRIPTEN_KEEPALIVE void projectRead(int token, const char *ptr,
                                                 int size) {
  if (token == projectGeneration && projectOwner)
    projectOwner->readSource(ptr, size);
}

extern "C" EMSCRIPTEN_KEEPALIVE void projectSaved(int id, int result) {
  const auto save = saves.take(id);
  if (!save.owner)
    return;
  if (result == 1)
    for (const auto &item : save.revisions)
      if (item.first && !item.first->path.isEmpty() &&
          item.first->document()->revision() == item.second)
        item.first->document()->setModified(false);
  if (result != 2) {
    save.owner->show();
    save.owner->log(loc(result ? "Project saved." : "Project save failed."));
  }
}
void BennuPanel::saveProject(bool download, QString asset, QByteArray data) {
  if (entry.isEmpty())
    return;
  ProjectSave state{this, {}};
  beginSnapshot();
  if (!asset.isEmpty()) {
    changeFile(asset.toUtf8().constData(), data.constData(), data.size());
  } else {
    for (int i = 0; i < tabs->count(); ++i) {
      auto p = static_cast<PrgPage *>(tabs->widget(i));
      if (p->path.isEmpty() || !p->document()->isModified())
        continue;
      QByteArray bytes;
      if (!p->serialize(bytes)) {
        show();
        log(loc("Cannot save with this encoding. Use UTF-8."));
        return;
      }
      changeFile(p->path.toUtf8().constData(), bytes.constData(), bytes.size());
      state.revisions.append({p, p->document()->revision()});
    }
  }
  saves.insert(++saveSerial, state);
  commitSnapshot(saveSerial, entry.toUtf8().constData(), download);
}
void BennuPanel::library() {
  QJsonObject labels{{"projects", loc("Projects")},
                     {"folder", loc("Open folder")},
                     {"zip", loc("Import ZIP")},
                     {"newProject", loc("New project")},
                     {"close", loc("Close")},
                     {"noPrg", loc("No PRG file found.")},
                     {"saveError", loc("Project save failed.")}};
  projectLibrary(
      ++projectGeneration,
      QJsonDocument(labels).toJson(QJsonDocument::Compact).constData());
}
void BennuPanel::newItem(QDialog *dialog, QString prefix, bool folder) {
  auto input = new QInputDialog(dialog);
  input->setAttribute(Qt::WA_DeleteOnClose);
  input->setWindowTitle(loc(folder ? "New folder" : "New file"));
  input->setLabelText(loc("File name") +
                      (folder ? "" : " • PRG / INC / FPG / MAP / FNT / FNX"));
  input->setTextValue(prefix);
  input->setOkButtonText(loc("Apply"));
  input->setCancelButtonText(loc("Cancel"));
  connect(
      input, &QInputDialog::textValueSelected, dialog,
      [this, dialog, folder](QString name) {
        name = name.trimmed();
        auto ext = QFileInfo(name).suffix().toLower();
        QByteArray data;
        if (!folder) {
          if (ext == "map" || ext == "fpg") {
            Archive archive;
            archive.create("f32");
            if (ext == "map")
              archive.append("sprite", 64, 64, Bytes(64 * 64 * 4));
            auto content = ext == "map" ? archive.exportMap(0) : archive.data();
            data = QByteArray(reinterpret_cast<const char *>(content.data()),
                              content.size());
          } else if (ext == "fnt" || ext == "fnx") {
            auto content = BitmapFont{}.save(ext == "fnt" ? 0 : 32);
            data = QByteArray(reinterpret_cast<const char *>(content.data()),
                              content.size());
          }
        }
        if (paths.contains(name + "/") || (!folder && !editable(name)) ||
            !createItem(name.toUtf8().constData(), data.constData(),
                        data.size(), folder)) {
          auto msg = new QMessageBox(QMessageBox::Warning, loc("Project"),
                                     loc("Invalid path or duplicate name."),
                                     QMessageBox::Ok, dialog);
          msg->setAttribute(Qt::WA_DeleteOnClose);
          msg->open();
          return;
        }
        paths.append(name + (folder ? "/" : ""));
        paths.sort();
        dialog->accept();
        if (folder)
          projectDialog();
        else
          requestSource(name);
      });
  input->open();
  QTimer::singleShot(0,input,[input] {
    if (auto field = input->findChild<QLineEdit *>()) {
      field->setFocus();
      field->end(false);
    }
  });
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
bool BennuPanel::importFolder(QString folder, QStringList names,
                              QString selected) {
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
  if (main.contains(selected))
    entry = selected;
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
  if (!isSource(pendingPath)) {
    if (!editProjectAsset(parentWidget(), pendingPath, QByteArray(ptr, size),
                          [this, path = pendingPath](const QByteArray &bytes) {
                            saveProject(false, path, bytes);
                          })) {
      show();
      log(loc("Cannot open file. Check encoding and size."));
    }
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
    library();
    return;
  }
  auto dialog = new QDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("Project") + " • " + root);
  dialog->resize(590, 460);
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
    auto parts = path.split('/', Qt::SkipEmptyParts);
    QString prefix;
    auto parent = dirs.value("");
    for (int i = 0; i < parts.size(); ++i) {
      prefix += parts[i] + "/";
      if (!dirs.contains(prefix)) {
        auto item = new QTreeWidgetItem(parent, {parts[i]});
        bool file = i == parts.size() - 1 && !path.endsWith('/');
        item->setData(0, Qt::UserRole + 1, prefix);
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
  auto create = [this, tree, dialog](bool folder) {
    auto item = tree->currentItem();
    auto prefix = item && !item->data(0, Qt::UserRole).isValid()
                      ? item->data(0, Qt::UserRole + 1).toString()
                      : QString();
    newItem(dialog, prefix, folder);
  };
  button("New file", [create] { create(false); });
  button("New folder", [create] { create(true); });
  button("Save project", [this, dialog] {
    saveProject();
    dialog->accept();
  });
  button("Export ZIP", [this] { saveProject(true); });
  buttons = new QHBoxLayout;
  layout->addLayout(buttons);
  button("Projects", [this, dialog] {
    dialog->accept();
    library();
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
    if (!editable(path))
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
                           editable(item->data(0, Qt::UserRole).toString()));
  };
  connect(tree, &QTreeWidget::currentItemChanged, dialog, updateButton);
  updateButton();
  connect(tree, &QTreeWidget::itemDoubleClicked, dialog, open);
  button("Close", [dialog] { dialog->accept(); });
  dialog->open();
}
