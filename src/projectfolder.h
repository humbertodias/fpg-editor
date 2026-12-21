#pragma once
#include "bitmapfont.h"
#include "import.h"
#include "projecttree.h"

namespace ProjectFolder {
inline bool validName(const QString &name) {
  static const QRegularExpression invalid(R"([/\\:*?"<>|\x00-\x1f])");
  return !name.isEmpty() && !name.endsWith('.') && name == name.trimmed() &&
         !name.contains(invalid);
}

inline QByteArray blank(const QString &ext) {
  if (ext == "prg" || ext == "inc")
    return QByteArray("");
  Bytes bytes;
  if (ext == "map" || ext == "fpg") {
    Archive doc;
    doc.create("f32");
    if (ext == "map") {
      doc.append("sprite", 64, 64, Bytes(64 * 64 * 4));
      bytes = doc.exportMap(0);
    } else
      bytes = doc.data();
  } else if (ext == "fnt" || ext == "fnx")
    bytes = BitmapFont{}.save(ext == "fnt" ? 0 : 32);
  return QByteArray(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

inline void warning(QWidget *owner, const QString &text) {
  auto msg = new QMessageBox(QMessageBox::Warning, loc("Project"), text,
                             QMessageBox::Ok, owner);
  msg->setTextFormat(Qt::PlainText);
  msg->setAttribute(Qt::WA_DeleteOnClose);
  msg->open();
}

using Store = std::function<bool(QString, const QByteArray &)>;
inline void create(QWidget *owner, QString folder, Store store) {
  auto input = new QInputDialog(owner);
  input->setAttribute(Qt::WA_DeleteOnClose);
  input->setWindowTitle(loc("New file"));
  input->setLabelText(folder + " • PRG / INC / FPG / MAP / FNT / FNX");
  input->setTextValue(folder.startsWith("code/") ? "untitled.inc"
                                                 : "untitled.fpg");
  input->setOkButtonText(loc("Apply"));
  input->setCancelButtonText(loc("Cancel"));
  QObject::connect(input, &QInputDialog::textValueSelected, owner,
                   [=](QString name) {
                     name = name.trimmed();
                     auto ext = QFileInfo(name).suffix().toLower();
                     if (!validName(name) || !ProjectTree::editable(name) ||
                         ext == "gz" || !store(folder + name, blank(ext)))
                       warning(owner, loc("Invalid path or duplicate name."));
                   });
  input->open();
  if (auto edit = input->findChild<QLineEdit *>()) {
    edit->setFocus();
    edit->selectAll();
  }
}

inline void importFiles(QWidget *owner, QString folder, Store store,
                        std::function<void(QStringList)> finish) {
  struct Batch {
    QStringList added, failed;
  };
  auto batch = std::make_shared<Batch>();
  chooseFiles(
      owner, FilePicker::Project,
      [=](const QString &source, const QByteArray &bytes) {
        auto name = QFileInfo(source).fileName();
        auto path = folder + name;
        if (validName(name) && !bytes.isNull() && store(path, bytes))
          batch->added << path;
        else
          batch->failed << name;
      },
      [=] {
        if (!batch->added.isEmpty())
          finish(batch->added);
        if (!batch->failed.isEmpty())
          warning(owner, loc("Imported: %1    Failed: %2")
                                 .arg(batch->added.size())
                                 .arg(batch->failed.size()) +
                             "\n" + batch->failed.join("\n"));
      });
}
} // namespace ProjectFolder
