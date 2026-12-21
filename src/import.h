#pragma once
#include <QtWidgets>
using ImportHandler = std::function<void(const QString &, const QByteArray &)>;
enum class FilePicker { Images, Documents };
void chooseFiles(QWidget *owner, FilePicker picker, ImportHandler receive,
                 std::function<void()> finish);
