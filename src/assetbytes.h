#pragma once
#include "gzip.h"
#include <QByteArray>
#include <QString>

namespace AssetBytes {
inline bool compressed(const QByteArray &bytes) {
  return bytes.startsWith("\x1f\x8b");
}
inline QString basePath(QString path) {
  if (path.endsWith(".gz", Qt::CaseInsensitive))
    path.chop(3);
  return path;
}
inline QByteArray encode(const Bytes &raw, bool gzip) {
  if (gzip)
    return encode(Gzip::pack(raw), false);
  return QByteArray(reinterpret_cast<const char *>(raw.data()), raw.size());
}
} // namespace AssetBytes
