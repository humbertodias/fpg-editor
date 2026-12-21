#include "import.h"
#include "language.h"

#ifdef Q_OS_WASM
#include <emscripten.h>
// Each tab may have an asynchronous file read in progress.
struct PendingPicker {
  QPointer<QWidget> owner;
  ImportHandler receive;
  std::function<void()> finish;
};
static QHash<unsigned, PendingPicker> pending;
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
                   QByteArray::fromRawData(data, length));
}

// QFileDialog::getOpenFileContent only returns one file. Read in picker order.
EM_JS(void, chooseMultipleFiles, (unsigned id, int documents), {
  const picker = document.createElement('input');
  picker.type = 'file';
  picker.multiple = true;
  picker.accept = documents ? '.fpg,.map,.fnt,.fnx,.gz,.prg,.inc'
                            : '.png,.bmp,.jpg,.jpeg,.gif,.ico,.map,.gz';
  picker.oncancel = function() { _receiveImage(id, 0, 0, 0); };
  picker.onchange = async function() {
    try {
      for (const file of picker.files) {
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
          ptr = _malloc(bytes.length);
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
  picker.click();
});
#endif

void chooseFiles(QWidget *owner, FilePicker picker, ImportHandler receive,
                 std::function<void()> finish) {
#ifdef Q_OS_WASM
  unsigned id = ++generation;
  pending.insert(id,
                 PendingPicker{owner, std::move(receive), std::move(finish)});
  chooseMultipleFiles(id, picker == FilePicker::Documents);
#else
  const bool documents = picker == FilePicker::Documents;
  auto dialog = new QFileDialog(
      owner, loc(documents ? "Open" : "Import images"), QString(),
      documents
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
        QFile file(path);
        receive(path, file.size() <= 67108864 && file.open(QIODevice::ReadOnly)
                          ? file.readAll()
                          : QByteArray());
      }
    }
    finish();
  });
  dialog->open();
#endif
}
