#pragma once
#include <QtWidgets>
using ImportHandler = std::function<void(const QString &, const QByteArray &)>;
void chooseImages(QWidget *owner, ImportHandler receive,
                  std::function<void()> finish);
