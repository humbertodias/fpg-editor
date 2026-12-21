#pragma once
#include <QtWidgets>
using ProjectWriter = std::function<void(const QByteArray &)>;
bool editProjectAsset(QWidget *parent, const QString &path,
                      const QByteArray &data, ProjectWriter write);
