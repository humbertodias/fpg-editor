#pragma once
#include <QtCore>
#ifdef Q_OS_WASM
#include <emscripten.h>
#endif

namespace Language {
inline const QStringList names{"English",  "Português", "Español",
                               "Català",   "Deutsch",   "Euskara",
                               "Italiano", "Nederlands"};
inline QHash<QString, QStringList> table;
inline int active = 0;

inline void init() {
  QFile file(":/languages/ui.tsv");
  if (!file.open(QIODevice::ReadOnly))
    return;
  file.readLine();
  while (!file.atEnd()) {
    auto row = QString::fromUtf8(file.readLine()).trimmed().split('\t');
    if (row.size() == names.size())
      table.insert(row.first(), row);
  }
#ifdef Q_OS_WASM
  active = EM_ASM_INT({
    try {
      return Number(localStorage.getItem('fpg.language')) | 0;
    } catch (e) {
      return 0;
    }
  });
#else
  active = QSettings("FPG Editor", "FPG Editor").value("language", 0).toInt();
#endif
  if (active < 0 || active >= names.size())
    active = 0;
}
inline void choose(int value) {
  active = value;
#ifdef Q_OS_WASM
  EM_ASM(
      {
        try {
          localStorage.setItem('fpg.language', $0);
        } catch (e) {
        }
      },
      value);
#else
  QSettings("FPG Editor", "FPG Editor").setValue("language", value);
#endif
}
} // namespace Language
inline QString loc(const QString &key) {
  auto item = Language::table.constFind(key);
  return item == Language::table.cend() ? key
                                        : item.value().at(Language::active);
}
