#include "bitmapfont.h"
#include "projectasset.h"
#include "projectfolder.h"
#include "projecttemplate.h"

namespace {
QPointer<BennuPanel> projectOwner;
int projectGeneration = 0;
int saveSerial = 0;
struct ProjectSave {
  QPointer<BennuPanel> owner;
  QList<QPair<QPointer<PrgPage>, int>> revisions;
  QList<QPair<QPointer<AssetTab>, int>> assets;
  QPointer<QTabWidget> tabs;
};
QHash<int, ProjectSave> saves;
using ProjectTree::editable;
} // namespace

// clang-format off
EM_JS(void, clearProjectFiles, (), {
  if(globalThis.bennuLibrary) globalThis.bennuLibrary.closeProject();
});
EM_JS(void, projectLibrary, (int token,const char *strings,int folderOnly), {
  const labels=JSON.parse(UTF8ToString(strings));
  const load = files => import('./bennu/projects.js').then(function(lib){
    globalThis.bennuLibrary=lib;
    lib.library(labels,function(project,sources){
      const bytes=new TextEncoder().encode(JSON.stringify(project));
      const ptr=_malloc(bytes.length+1);
      HEAPU8.set(bytes,ptr);
      HEAPU8[ptr+bytes.length]=0;
      const ok=_projectChosen(token,ptr);
      _free(ptr);
      if(ok) sources.forEach(function(data,path){
        const name=new TextEncoder().encode(path);
        const buf=_malloc(name.length+1+data.length);
        HEAPU8.set(name,buf);
        HEAPU8[buf+name.length]=0;
        const start=buf+name.length+1;
        HEAPU8.set(data,start);
        _cacheSource(buf,start,data.length);
        _free(buf);
      });
      return ok;
    },files);
  }).catch(function(error){alert(String(error));});
  if (!folderOnly) return load(null);
  // Keep the picker in the original click, before any asynchronous import.
  const input=document.createElement('input');
  input.type='file';
  input.webkitdirectory=true;
  input.onchange=()=>{if(input.files.length)load(Array.from(input.files));};
  input.click();
});
EM_JS(void, beginSnapshot, (), {globalThis.projectChanges=new Map();});
EM_JS(void, changeFile, (const char *path,const char *data,int size), {
  globalThis.projectChanges.set(UTF8ToString(path),new Blob([HEAPU8.slice(data,data+size)]));
});
EM_JS(int, relocateFile, (const char *source,const char *target,const char *main), {
  try {
    globalThis.bennuLibrary.relocate(UTF8ToString(source),UTF8ToString(target),UTF8ToString(main));
    return 1;
  } catch(error){return 0;}
});
EM_JS(void, commitSnapshot, (int id,const char *entry,int download,const char *state), {
  const files=globalThis.projectChanges;
  globalThis.projectChanges=null;
  globalThis.bennuLibrary.update(files,UTF8ToString(entry),download,JSON.parse(UTF8ToString(state)))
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
extern "C" EMSCRIPTEN_KEEPALIVE void
cacheSource(const char *path, const char *bytes, int length) {
  if (projectOwner)
    projectOwner->cacheSource(QString::fromUtf8(path),
                              QByteArray(bytes, length));
}
extern "C" EMSCRIPTEN_KEEPALIVE int projectChosen(int token, const char *json) {
  if (token != projectGeneration || !projectOwner || projectOwner->busy())
    return 0;
  auto data = QJsonDocument::fromJson(json).array();
  return projectOwner->importFolder(
      data.at(0).toString(), data.at(1).toVariant().toStringList(),
      data.at(2).toString(), data.at(3).toObject());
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
  if (result == 1) {
    for (auto item : save.assets)
      if (item.first && item.first->revision == item.second) {
        item.first->dirty = false;
        item.first->storedGzip = item.first->pendingGzip;
        auto tabs = save.tabs;
        if (tabs) {
          tabs->setTabText(tabs->indexOf(item.first),
                           QFileInfo(item.first->path).fileName());
          tagCompression(tabs, item.first, item.first->storedGzip);
        }
      }
  }
  if (result != 2) {
    const auto message =
        loc(result ? "Project saved." : "Project save failed.");
    save.owner->saveStatus->setProperty("statusKey", result ? "Project saved." : "Project save failed.");
    save.owner->saveStatus->setText(message);
    if (!result) {
      save.owner->show();
      save.owner->log(message);
    }
  }
}
void BennuPanel::scheduleSave() {
  if (entry.isEmpty() || restoring)
    return;
  saveStatus->clear();
  autosave.start(650);
}
void BennuPanel::track(PrgPage *p) {
  connect(p, &QPlainTextEdit::textChanged, this, &BennuPanel::scheduleSave);
  connect(p, &QPlainTextEdit::cursorPositionChanged, this,
          &BennuPanel::scheduleSave);
  connect(p, &QPlainTextEdit::modificationChanged, this, [this, p](bool dirty) {
    int i = tabs->indexOf(p);
    if (i >= 0)
      tabs->setTabText(i, p->filename + (dirty ? " *" : ""));
    if (dirty)
      scheduleSave();
  });
}
bool BennuPanel::saveProject(bool download) {
  if (entry.isEmpty() || restoring)
    return false;
  if (!download)
    autosave.stop();
  ProjectSave state{this, {}, {}, tabs};
  beginSnapshot();
  for (auto it = rewritten.cbegin(); it != rewritten.cend(); ++it)
    changeFile(it.key().toUtf8().constData(), it->constData(), it->size());
  QMap<QString, Stored> updates;
  QJsonArray list;
  for (int i = 0; i < tabs->count(); ++i) {
    auto widget = tabs->widget(i);
    QString path = tabPath(widget);
    if (path.isEmpty())
      continue;
    QByteArray bytes;
    if (auto p = dynamic_cast<PrgPage *>(widget)) {
      list.append(QJsonObject{{"path", path},
                              {"cursor", p->textCursor().position()},
                              {"encoding", int(p->encoding)}});
      if (!p->document()->isModified())
        continue;
      if (!p->serialize(bytes)) {
        show();
        log(loc("Cannot save with this encoding. Use UTF-8."));
        return false;
      }
      updates[path] = {p->toPlainText(), *p};
      state.revisions.append({p, p->document()->revision()});
    } else {
      auto asset = dynamic_cast<AssetTab *>(widget);
      list.append(QJsonObject{{"path", path}});
      if (!asset || !asset->dirty)
        continue;
      bytes = asset->serialize();
      if (bytes.isEmpty()) {
        show();
        log(loc("Project save failed."));
        return false;
      }
      asset->pendingGzip = AssetBytes::compressed(bytes);
      state.assets.append({asset, asset->revision});
    }
    changeFile(path.toUtf8().constData(), bytes.constData(), bytes.size());
  }
  QJsonObject session{{"tabs", list},
                      {"active", tabPath(tabs->currentWidget())}};
  if (!download) {
    stored.insert(updates);
    rewritten.clear();
  }
  saves.insert(++saveSerial, state);
  commitSnapshot(
      saveSerial, entry.toUtf8().constData(), download,
      QJsonDocument(session).toJson(QJsonDocument::Compact).constData());
  return true;
}
void BennuPanel::openProjectFolder() {
  if (active || restoring) return;
  projectOwner = this;
  library(true);
}
void BennuPanel::createProject(const QString &name) {
  if (active || restoring) return;
  projectOwner = this;
  library(false, name);
}
void BennuPanel::library(bool folderOnly, QString name) {
  if (!entry.isEmpty() && !saveProject())
    return;
  QJsonObject labels{{"projects", loc("Projects")},
                     {"folder", loc("Open folder")},
                     {"zip", loc("Import ZIP")},
                     {"newProject", loc("New project")},
                     {"createName", name},
                     {"directories", QJsonArray::fromStringList(ProjectTemplate::directories)},
                     {"mainSource", QString::fromUtf8(ProjectTemplate::mainSource)},
                     {"close", loc("Close")},
                     {"noPrg", loc("No PRG file found.")},
                     {"saveError", loc("Project save failed.")}};
  projectLibrary(
      ++projectGeneration,
      QJsonDocument(labels).toJson(QJsonDocument::Compact).constData(), folderOnly);
}
void BennuPanel::newItem(QDialog *dialog, QString prefix, bool folder) {
  auto input = new QInputDialog(dialog ? static_cast<QWidget *>(dialog)
                                       : parentWidget());
  input->setAttribute(Qt::WA_DeleteOnClose);
  input->setWindowTitle(loc(folder ? "New folder" : "New file"));
  input->setLabelText(loc("File name") +
                      (folder ? "" : " • PRG / INC / FPG / MAP / FNT / FNX"));
  input->setTextValue(prefix);
  input->setOkButtonText(loc("Apply"));
  input->setCancelButtonText(loc("Cancel"));
  connect(
      input, &QInputDialog::textValueSelected, this,
      [this, dialog, folder](QString name) {
        name = name.trimmed();
        auto ext = QFileInfo(name).suffix().toLower();
        auto data = folder ? QByteArray() : ProjectFolder::blank(ext);
        if (paths.contains(name + "/") || (!folder && (!editable(name) || ext == "gz")) ||
            !createItem(name.toUtf8().constData(), data.constData(),
                        data.size(), folder)) {
          auto msg = new QMessageBox(QMessageBox::Warning, loc("Project"),
                                     loc("Invalid path or duplicate name."),
                                     QMessageBox::Ok, parentWidget());
          msg->setAttribute(Qt::WA_DeleteOnClose);
          msg->open();
          return;
        }
        paths.append(name + (folder ? "/" : ""));
        paths.sort();
        if (dialog)
          dialog->accept();
        rebuild();
        if (!folder)
          openPath(name);
        scheduleSave();
      });
  input->open();
  QTimer::singleShot(0, input, [input] {
    if (auto field = input->findChild<QLineEdit *>()) {
      field->setFocus();
      field->end(false);
    }
  });
}

void BennuPanel::detachProject() {
  restoring = true;
  saveStatus->clear();
  autosave.stop();
  for (int i = tabs->count() - 1; i >= 0; --i) {
    auto w = tabs->widget(i);
    if (tabPath(w).isEmpty())
      continue;
    if (auto p = dynamic_cast<PrgPage *>(w)) {
      p->path.clear();
      tabs->setTabToolTip(i, p->filename);
    } else {
      tabs->removeTab(i);
      w->deleteLater();
    }
  }
  restoring = false;
  dcb.clear();
  controls(false);
  stored.clear();
  rewritten.clear();
  index.files.clear();
  trail.clear();
  paths.clear();
  entry.clear();
  root.clear();
  rebuild();
  clearProjectFiles();
  ++projectGeneration;
}
bool BennuPanel::importFolder(QString folder, QStringList names,
                              QString selected, QJsonObject session) {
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
  restoring = true;
  rebuild();
  restoreState = session;
  reopen = session.value("tabs").toArray();
  if (reopen.isEmpty() && !session.contains("tabs"))
    reopen.append(QJsonObject{{"path", entry}});
  QTimer::singleShot(0, this, &BennuPanel::nextTab);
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
  const auto path = pendingPath;
  int count = tabs->count();
  if (size >= 0 && isSource(path)) {
    openSource(path, QByteArray(ptr, size));
    if (tabs->count() > count && !pendingDiagnostic.isEmpty())
      jump(pendingDiagnostic);
  } else if (size >= 0) {
    auto asset = new AssetTab;
    asset->path = path;
    asset->onChange = [this, asset] {
      auto index = tabs->indexOf(asset);
      if (index >= 0)
        tabs->setTabText(index, QFileInfo(asset->path).fileName() + " *");
      scheduleSave();
    };
    asset->onSave = [this] { saveProject(); };
    if (asset->load(QByteArray(ptr, size))) {
      for (auto b : asset->findChildren<QPushButton *>()) {
        b->setAutoDefault(false);
        b->setDefault(false);
      }
      int index = tabs->addTab(asset, QFileInfo(path).fileName());
      tabs->setTabToolTip(index, path);
      tagCompression(tabs, asset, asset->storedGzip);
      tabs->setCurrentIndex(index);
    } else
      delete asset;
  }
  if (tabs->count() == count) {
    show();
    log(loc("Cannot open file. Check encoding and size.") + " " + path);
  }
  if (restoring) {
    if (tabs->count() > count) {
      if (auto p = dynamic_cast<PrgPage *>(tabs->currentWidget())) {
        auto cursor = p->textCursor();
        cursor.setPosition(qBound(0, restoreState["cursor"].toInt(),
                                  p->document()->characterCount() - 1));
        p->setTextCursor(cursor);
      }
    }
    QTimer::singleShot(0, this, &BennuPanel::nextTab);
  }
}
void BennuPanel::nextTab() {
  while (!reopen.isEmpty()) {
    const auto item = reopen.takeAt(0).toObject();
    QString path = item["path"].toString();
    if (!paths.contains(path) || !editable(path))
      continue;
    restoreState["cursor"] = item["cursor"];
    restoreState["encoding"] = item.value("encoding");
    requestSource(path);
    return;
  }
  for (int i = 0; i < tabs->count(); ++i)
    if (tabPath(tabs->widget(i)) == restoreState["active"].toString() &&
        !tabPath(tabs->widget(i)).isEmpty())
      tabs->setCurrentIndex(i);
  restoring = false;
  scheduleSave();
}
#include "explorer.inc"
void BennuPanel::projectDialog() {
  if (active || restoring)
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
  connect(main, &QComboBox::currentTextChanged, this, [this](QString value) {
    entry = value;
    rebuild();
    scheduleSave();
  });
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
    if (!saveProject())
      return;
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
      if (tabPath(tabs->widget(i)) == path) {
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
