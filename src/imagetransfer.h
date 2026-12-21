#pragma once
#include "fpg.h"
#include <QtWidgets>

namespace Images {
QImage decode(QByteArray bytes);
enum Naming { Code, Name, CodeName, File, CodeFile };
bool append(Archive &doc, const QString &path, QByteArray bytes);
bool append(Archive &doc, const QString &path, QImage image);
QByteArray encode(const Archive &doc, int row, const QString &format, bool gzip = false);
QString exportName(const Archive &doc, int row, int naming,
                   const QString &format);
void exportSelection(QWidget *owner, QLabel *status, const Archive &doc,
                     QList<int> rows, QString format, int naming, bool gzip = false);
void copy(QLabel *status, const QImage &image);
void paste(QWidget *owner, std::function<void(QImage)> receive);
} // namespace Images
