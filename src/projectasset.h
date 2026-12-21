#pragma once
#include <QtWidgets>
class AssetTab final : public QScrollArea {
public:
  QString path;
  int revision = 0;
  bool dirty = false;
  bool gzip = false;
  std::function<QByteArray()> serialize;
  std::function<void()> onChange, onSave;
  void changed() {
    ++revision;
    dirty = true;
    if (onChange)
      onChange();
  }
  bool load(const QByteArray &data);
};
