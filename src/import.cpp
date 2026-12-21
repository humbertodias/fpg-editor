#include "language.h"
#include "import.h"

#ifdef Q_OS_WASM
#include <emscripten.h>
static ImportHandler acceptFile;
static std::function<void()> complete;
static unsigned generation;

extern "C" EMSCRIPTEN_KEEPALIVE void receivePng(unsigned id, const char *name,
                                                const char *data, int length) {
  if (id != generation)
    return;
  if (!name) {
    complete();
    return;
  }
  acceptFile(QString::fromUtf8(name), QByteArray::fromRawData(data, length));
}

// QFileDialog::getOpenFileContent only returns one file. Read in picker order.
EM_JS(void, choosePngs, (unsigned id), {
  const picker = document.createElement('input');
  picker.type = 'file';
  picker.multiple = true;
  picker.accept = 'image/png';
  picker.oncancel = function(){_receivePng(id,0,0,0);};
  picker.onchange = async function() {
    try {
      for (const file of picker.files) {
        const encoded = new TextEncoder().encode(file.name);
        const name = _malloc(encoded.length + 1);
        HEAPU8.set(encoded, name);
        HEAPU8[name + encoded.length] = 0;
        let ptr = 0;
        try {
          if (file.size > 67108864)
            throw Error();
          const bytes = new Uint8Array(await file.arrayBuffer());
          ptr = _malloc(bytes.length);
          HEAPU8.set(bytes, ptr);
          _receivePng(id, name, ptr, bytes.length);
        } catch (e) {
          _receivePng(id, name, 0, 0);
        } finally {
          _free(ptr);
          _free(name);
        }
      }
    } finally {
      _receivePng(id, 0, 0, 0);
    }
  };
  picker.click();
});
#endif

void chooseImages(QWidget *owner, ImportHandler receive,
                  std::function<void()> finish) {
#ifdef Q_OS_WASM
  Q_UNUSED(owner);
  acceptFile = std::move(receive);
  complete = std::move(finish);
  choosePngs(++generation);
#else
  auto dialog = new QFileDialog(owner, loc("Import images"), QString(),
                                "PNG (*.png *.PNG)");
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
