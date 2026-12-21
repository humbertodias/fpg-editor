#pragma once
#include <QtWidgets>
using ImportHandler = std::function<void(const QString &, const QByteArray &)>;
enum class FilePicker { Images, Documents, Project };
void chooseFiles(QWidget *owner, FilePicker picker, ImportHandler receive,
                 std::function<void()> finish);

struct FileBatch {
  QPointer<QWidget> owner;
  ImportHandler receive;
  std::function<void()> finish;
};
using DropTarget = std::function<FileBatch(QPoint)>;
void installFileDrops(DropTarget target);
