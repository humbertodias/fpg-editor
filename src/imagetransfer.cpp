#include "assetbytes.h"
#include "imagetransfer.h"
#include "language.h"

namespace Images {
static bool valid(QSize size) {
  return !size.isEmpty() && size.width() <= 8192 && size.height() <= 8192 &&
         size.width() * size.height() <= 16777216;
}
QImage decode(QByteArray bytes) {
  if (bytes.isEmpty() || bytes.size() > Archive::maxBytes)
    return {};
  QBuffer buffer(&bytes);
  buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);
  reader.setAutoTransform(true);
  if (!valid(reader.size()))
    return {};
  return reader.read();
}

static std::string internalName(const QString &base, QString ext) {
  if (ext == "jpeg")
    ext = "jpg";
  return (base.left(8) + "." + ext.left(3)).toLatin1().toStdString();
}

bool append(Archive &doc, const QString &path, QByteArray bytes) {
  QFileInfo file(AssetBytes::basePath(path));
  if (file.suffix().compare("map", Qt::CaseInsensitive) == 0)
    return !bytes.isEmpty() && bytes.size() <= Archive::maxBytes &&
           doc.appendMap(Bytes(bytes.begin(), bytes.end()),
                         internalName(file.completeBaseName(), "map"));
  return append(doc, path, decode(bytes));
}

bool append(Archive &doc, const QString &path, QImage img) {
  if (!valid(img.size()))
    return false;
  img = img.convertToFormat(QImage::Format_RGBA8888);
  if (img.isNull())
    return false;
  QFileInfo file(path);
  auto title = file.completeBaseName().trimmed().left(31);
  if (title.isEmpty())
    title = loc("Image");
  return doc.append(title.toLatin1().toStdString(), img.width(), img.height(),
                    Bytes(img.constBits(), img.constBits() + img.sizeInBytes()),
                    internalName(title, file.suffix().toLower()));
}

static QByteArray raster(QImage image, const QString &format) {
  QBuffer buffer;
  buffer.open(QIODevice::WriteOnly);
  if (!image.save(&buffer, format.toLatin1().constData()))
    return {};
  return buffer.data();
}

QByteArray encode(const Archive &doc, int row, const QString &format, bool gzip) {
  if (row < 0 || size_t(row) >= doc.sprites().size())
    return {};
  if (format == "map")
    return AssetBytes::encode(doc.exportMap(row), gzip);
  if (format == "cpt") {
    auto points = doc.points(row);
    if (points.empty())
      return {};
    QByteArray text =
        "CTRL-PTS\n" + QByteArray::number(int(points.size())) + '\n';
    for (auto point : points)
      text += QByteArray::number(point.x) + ' ' + QByteArray::number(point.y) +
              '\n';
    return text;
  }
  const auto &s = doc.sprites()[row];
  auto data = doc.rgba(row);
  QImage image(data.data(), s.width, s.height, QImage::Format_RGBA8888);
  if (format == "bmp")
    image = image.convertToFormat(QImage::Format_RGB32);
  return raster(image, format);
}

QString exportName(const Archive &doc, int row, int naming,
                   const QString &format) {
  const auto code = QString::number(doc.sprites()[row].code);
  if (format == "cpt" || naming == Code)
    return code + "." + format;
  auto name =
      naming == File || naming == CodeFile
          ? QFileInfo(QString::fromLatin1(doc.fileName(row))).completeBaseName()
          : QString::fromLatin1(doc.name(row));
  // Treat all archive strings as labels, never as paths or device names.
  static const QRegularExpression unsafe(R"([\x00-\x1f<>:"/\\|?*])");
  static const QRegularExpression device(
      R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$))",
      QRegularExpression::CaseInsensitiveOption);
  name = name.trimmed().replace(unsafe, "_");
  while (name.endsWith('.') || name.endsWith(' '))
    name.chop(1);
  if (name.isEmpty())
    name = code;
  if (device.match(name).hasMatch())
    name.prepend('_');
  if (naming == CodeName || naming == CodeFile)
    name = code + "(" + name + ")";
  return name + "." + format;
}

#ifdef Q_OS_WASM
using Completion = std::function<void(bool, QByteArray)>;
static QHash<unsigned, Completion> pending;
static unsigned request(Completion callback) {
  static unsigned id = 0;
  pending.insert(++id, std::move(callback));
  return id;
}
extern "C" EMSCRIPTEN_KEEPALIVE void
imageTransferDone(unsigned id, int ok, const char *data, int length) {
  auto done = pending.take(id);
  if (done)
    done(ok, QByteArray(data, length));
}

// clang-format off
EM_JS(void, clipboardImage, (unsigned id,const char *data,int length), {
  (async function(){
    let ptr=0;
    try {
      if(data) {
        const png=new Blob([HEAPU8.subarray(data,data+length)],{type:"image/png"});
        await navigator.clipboard.write([new ClipboardItem({"image/png":png})]);
        _imageTransferDone(id,1,0,0);
        return;
      }
      const items=await navigator.clipboard.read();
      for(const item of items) {
        if(!item.types.includes('image/png')) continue;
        const blob=await item.getType('image/png');
        if(blob.size>67108864) break;
        const bytes=new Uint8Array(await blob.arrayBuffer());
        ptr=_malloc(bytes.length);
        if(!ptr) break;
        HEAPU8.set(bytes,ptr);
        _imageTransferDone(id,1,ptr,bytes.length);
        return;
      }
      _imageTransferDone(id,0,0,0);
    } catch(e) {
      _imageTransferDone(id,0,0,0);
    } finally {
      if(ptr) _free(ptr);
    }
  })();
});
EM_JS(void, addExportFile,(const char *name,const char *data,int length), {
  if(!Module.fpgFiles) Module.fpgFiles=[];
  Module.fpgFiles.push([UTF8ToString(name),new Blob([HEAPU8.subarray(data,data+length)])]);
});
EM_JS(void, downloadSelection,(unsigned id), {
  const files=Module.fpgFiles;
  Module.fpgFiles=null;
  if(!id) return;
  import('./bennu/zip.js').then(async function(zip){
    zip.configure({useWebWorkers:false});
    const writer=new zip.ZipWriter(new zip.BlobWriter("application/zip"));
    for(const file of files)
      await writer.add(file[0], new zip.BlobReader(file[1]));
    const url=URL.createObjectURL(await writer.close());
    const link=document.createElement('a');
    link.href=url;
    link.download='sprites.zip';
    link.click();
    setTimeout(function(){URL.revokeObjectURL(url);},30000);
    _imageTransferDone(id,1,0,0);
  }).catch(function(){_imageTransferDone(id,0,0,0);});
});
// clang-format on
#endif

void copy(QLabel *status, const QImage &image) {
  if (image.isNull())
    return;
#ifdef Q_OS_WASM
  auto data = raster(image, "png");
  if (data.isEmpty())
    return status->setText(loc("PNG export failed."));
  auto id = request([label = QPointer<QLabel>(status)](bool ok, QByteArray) {
    if (label)
      label->setText(loc(ok ? "Image copied." : "Clipboard unavailable."));
  });
  clipboardImage(id, data.constData(), data.size());
#else
  QApplication::clipboard()->setImage(image);
  status->setText(loc("Image copied."));
#endif
}

void paste(QWidget *owner, std::function<void(QImage)> receive) {
#ifdef Q_OS_WASM
  auto id = request(
      [guard = QPointer<QWidget>(owner), receive](bool ok, QByteArray bytes) {
        if (guard)
          receive(ok ? decode(bytes) : QImage());
      });
  clipboardImage(id, nullptr, 0);
#else
  Q_UNUSED(owner);
  receive(QApplication::clipboard()->image());
#endif
}

static void writeFiles(QLabel *status, const Archive &doc,
                       const QList<int> &rows, const QString &format,
                       int naming, bool gzip, const QDir &folder) {
  QSet<QString> used;
  int written = 0, failed = 0;
#ifdef Q_OS_WASM
  Q_UNUSED(folder);
  qint64 total = 0;
#endif
  for (int row : rows) {
    if (format == "cpt" && doc.points(row).empty())
      continue;
    auto bytes = encode(doc, row, format, gzip);
    if (bytes.isEmpty()) {
      ++failed;
      continue;
    }
    auto name = exportName(doc, row, naming, format);
    const auto base = QFileInfo(name).completeBaseName();
    for (int n = 2; used.contains(name.toCaseFolded()); ++n)
      name = base + "-" + QString::number(n) + "." + format;
    used.insert(name.toCaseFolded());
#ifdef Q_OS_WASM
    total += bytes.size();
    if (total > 256 * 1024 * 1024) {
      downloadSelection(0);
      return status->setText(loc("Export exceeds 256 MiB."));
    }
    addExportFile(name.toUtf8().constData(), bytes.constData(), bytes.size());
#else
    QFile file(folder.filePath(name));
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
      ++failed;
      continue;
    }
    if (file.write(bytes) != bytes.size() || !file.flush()) {
      file.remove();
      ++failed;
      continue;
    }
#endif
    ++written;
  }
  const auto result =
      loc("Exported: %1    Failed: %2").arg(written).arg(failed);
  if (!written && !failed)
    return status->setText(loc("No control points selected."));
#ifdef Q_OS_WASM
  if (written) {
    downloadSelection(request(
        [label = QPointer<QLabel>(status), result](bool ok, QByteArray) {
          if (label)
            label->setText(ok ? result : loc("ZIP export failed."));
        }));
    return;
  }
#endif
  status->setText(result);
}

void exportSelection(QWidget *owner, QLabel *status, const Archive &doc,
                     QList<int> rows, QString format, int naming, bool gzip) {
  if (rows.isEmpty())
    return;
  if (rows.size() == 1) {
    auto bytes = encode(doc, rows.first(), format, gzip);
    if (bytes.isEmpty())
      return status->setText(loc(format == "cpt" ? "No control points selected."
                                                 : "Export failed."));
    QFileDialog::saveFileContent(
        bytes, exportName(doc, rows.first(), naming, format), owner);
    return;
  }
#ifdef Q_OS_WASM
  writeFiles(status, doc, rows, format, naming, gzip, {});
#else
  auto dialog = new QFileDialog(owner, loc("Export selection"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setFileMode(QFileDialog::Directory);
  dialog->setOption(QFileDialog::ShowDirsOnly);
  QObject::connect(dialog, &QFileDialog::fileSelected, owner,
                   [=, &doc](const QString &path) {
                     writeFiles(status, doc, rows, format, naming, gzip, QDir(path));
                   });
  dialog->open();
#endif
}
} // namespace Images
