#include "import.h"
#include "language.h"

#ifdef Q_OS_WASM
#include <emscripten.h>
// Each tab may have an asynchronous file read in progress.
static QHash<unsigned, FileBatch> pending;
static unsigned generation;

extern "C" EMSCRIPTEN_KEEPALIVE void
receiveImage(unsigned id, const char *name, const char *data, int length) {
  if (!name) {
    auto done = pending.take(id);
    if (done.owner)
      done.finish();
    return;
  }
  auto picker = pending.value(id);
  if (picker.owner)
    picker.receive(QString::fromUtf8(name),
                   data ? QByteArray::fromRawData(data, length) : QByteArray());
}

// QFileDialog::getOpenFileContent only returns one file. Read in picker order.
// clang-format off
EM_JS(void, chooseMultipleFiles, (unsigned id, int documents), {
  const picker = document.createElement('input');
  picker.type = 'file';
  picker.multiple = true;
  picker.accept = documents === 2 ? "" : documents ? '.fpg,.map,.fnt,.fnx,.gz,.prg,.inc'
                            : '.png,.bmp,.jpg,.jpeg,.gif,.ico,.map,.gz';
  picker.oncancel = function() { _receiveImage(id, 0, 0, 0); };
  picker.onchange = () => Module.readFpgFiles(id, Array.from(picker.files));
  picker.click();
});
static DropTarget dropTarget;
extern "C" EMSCRIPTEN_KEEPALIVE unsigned beginFileDrop(int x, int y) {
  auto batch = dropTarget({x, y});
  if (!batch.owner)
    return 0;
  unsigned id = ++generation;
  pending.insert(id, std::move(batch));
  return id;
}

// Qt's browser surface does not expose paths for files from the host system.
// Read each File while its owner is alive, using the same bridge as the picker.
EM_JS(void, listenForFiles, (), {
  Module.readFpgFiles = async(id, files) => {
    try {
      for (const file of files) {
        const encoded = new TextEncoder().encode(file.name);
        const name = _malloc(encoded.length + 1);
        if (!name)
          break;
        HEAPU8.set(encoded, name);
        HEAPU8[name + encoded.length] = 0;
        let ptr = 0;
        try {
          if (file.size > 67108864)
            throw Error();
          const bytes = new Uint8Array(await file.arrayBuffer());
          ptr = _malloc(bytes.length || 1);
          if (!ptr)
            throw Error();
          HEAPU8.set(bytes, ptr);
          _receiveImage(id, name, ptr, bytes.length);
        } catch (e) {
          _receiveImage(id, name, 0, 0);
        } finally {
          _free(ptr);
          _free(name);
        }
      }
    } finally {
      _receiveImage(id, 0, 0, 0);
    }
  };
  const screen = document.getElementById("screen") || document.body;
  const capture = event => {
    if (!event.dataTransfer ||
        !Array.from(event.dataTransfer.types).includes("Files"))
      return;
    event.preventDefault();
    event.stopImmediatePropagation();
    if (event.type !== "drop") {
      event.dataTransfer.dropEffect = "copy";
      return;
    }
    const bounds = screen.getBoundingClientRect();
    const id = _beginFileDrop(Math.round(event.clientX - bounds.left),
                              Math.round(event.clientY - bounds.top));
    if (id)
      Module.readFpgFiles(id, Array.from(event.dataTransfer.files));
  };
  for (const name of ["dragenter", "dragover", "drop"])
    screen.addEventListener(name, capture, true);
});

// clang-format on
void installFileDrops(DropTarget target) {
  dropTarget = std::move(target);
  listenForFiles();
}
#else
static QByteArray localBytes(const QString &path) {
  QFile file(path);
  if (!QFileInfo(path).isFile() || file.size() > 67108864 ||
      !file.open(QIODevice::ReadOnly))
    return {};
  const auto size = file.size();
  if (size == 0)
    return QByteArray("");
  auto data = file.read(size);
  return data.size() == size ? data : QByteArray();
}
class LocalDrops final : public QObject {
  DropTarget target;

public:
  LocalDrops(DropTarget handler) : QObject(qApp), target(std::move(handler)) {}
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (event->type() != QEvent::DragEnter &&
        event->type() != QEvent::DragMove && event->type() != QEvent::Drop)
      return false;
    auto widget = qobject_cast<QWidget *>(watched);
    auto drop = static_cast<QDropEvent *>(event);
    if (!widget || !drop->mimeData()->hasUrls() ||
        !drop->possibleActions().testFlag(Qt::CopyAction))
      return false;
    QStringList files;
    for (const auto &url : drop->mimeData()->urls())
      if (url.isLocalFile())
        files << url.toLocalFile();
    if (files.isEmpty())
      return false;
    auto batch = target(widget->mapToGlobal(drop->position().toPoint()));
    if (!batch.owner)
      return false;
    drop->setDropAction(Qt::CopyAction);
    drop->accept();
    if (event->type() == QEvent::Drop) {
      for (const auto &path : files) {
        if (!batch.owner)
          break;
        batch.receive(path, localBytes(path));
      }
      if (batch.owner)
        batch.finish();
    }
    return true;
  }
};
void installFileDrops(DropTarget target) {
  qApp->installEventFilter(new LocalDrops(std::move(target)));
}
#endif

void chooseFiles(QWidget *owner, FilePicker picker, ImportHandler receive,
                 std::function<void()> finish) {
#ifdef Q_OS_WASM
  unsigned id = ++generation;
  pending.insert(id, FileBatch{owner, std::move(receive), std::move(finish)});
  chooseMultipleFiles(id, static_cast<int>(picker));
#else
  const bool project = picker == FilePicker::Project;
  const bool documents = picker == FilePicker::Documents;
  auto dialog = new QFileDialog(
      owner,
      loc(project     ? "Import files…"
          : documents ? "Open"
                      : "Import images"),
      QString(),
      project ? QString("*")
      : documents
          ? QString(
                "FPG / MAP / FNT / FNX / PRG (*.fpg *.FPG *.map *.MAP *.fnt "
                "*.FNT *.fnx *.FNX *.gz *.GZ *.prg *.PRG *.inc *.INC)")
          : loc("Images") +
                " (*.png *.PNG *.bmp *.BMP *.jpg *.JPG *.jpeg *.JPEG *.gif "
                "*.GIF *.ico *.ICO *.map *.MAP *.gz *.GZ)");
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setFileMode(QFileDialog::ExistingFiles);
  QObject::connect(dialog, &QDialog::finished, owner, [=](int result) {
    if (result == QDialog::Accepted) {
      for (const auto &path : dialog->selectedFiles()) {
        receive(path, localBytes(path));
      }
    }
    finish();
  });
  dialog->open();
#endif
}
