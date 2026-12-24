#pragma once
#include "import.h"
class AssetTab final : public QScrollArea {
public:
  QString path;
  int revision = 0;
  bool dirty = false;
  bool loose = false;
  std::function<FileBatch()> imageDrop;
  bool gzip = false;
  // Compression of the bytes last read from or written to storage.
  bool storedGzip = false, pendingGzip = false;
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
