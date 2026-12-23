#pragma once
#include <QAbstractButton>
#include <QtCore>
#include <type_traits>
#ifdef Q_OS_WASM
#include <emscripten.h>
#endif

namespace Language {
inline const QStringList names{"English",  "Português", "Español",
                               "Català",   "Deutsch",   "Euskara",
                               "Italiano", "Nederlands"};
inline QHash<QString, QStringList> table;
inline int active = 0;

inline QList<QByteArray> codes;
inline void updateDocumentLanguage() {
#ifdef Q_OS_WASM
  if (active >= 0 && active < codes.size())
    EM_ASM({ document.documentElement.lang = UTF8ToString($0); },
           codes.at(active).constData());
#endif
}

inline void init() {
  QFile file(":/languages/ui.tsv");
  if (!file.open(QIODevice::ReadOnly))
    return;
  codes = file.readLine().trimmed().split('\t');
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
  updateDocumentLanguage();
}
// Bind captions to their owning objects, including hidden tabs and floating
// windows. Never translate by matching displayed text against user data.
inline QMap<quint64, std::function<void()>> listeners;
inline void onChange(QObject *owner, std::function<void()> update) {
  static quint64 next = 0;
  const auto id = ++next;
  listeners.insert(id, std::move(update));
  QObject::connect(owner, &QObject::destroyed, [id] { listeners.remove(id); });
}

inline void apply(int value) {
  if (value < 0 || value >= names.size() || value == active)
    return;
  active = value;
  updateDocumentLanguage();
  // A callback can destroy another control or construct new ones.
  for (auto id : listeners.keys())
    if (auto update = listeners.value(id))
      update();
}

inline void choose(int value) {
  if (value < 0 || value >= names.size())
    return;
  apply(value);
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

namespace Language {
// QAbstractButton::setText can replace an explicit shortcut with a mnemonic.
inline void setButtonText(QAbstractButton *button, const QString &caption) {
  const auto shortcut = button->shortcut();
  button->setText(caption);
  if (!shortcut.isEmpty())
    button->setShortcut(shortcut);
}

template <class T> T *text(T *control, QString key, QString suffix = {}) {
  auto refresh = [control, key, suffix] {
    if constexpr (std::is_base_of_v<QAbstractButton, T>)
      setButtonText(control, loc(key) + suffix);
    else
      control->setText(loc(key) + suffix);
  };
  refresh();
  onChange(control, refresh);
  return control;
}

template <class T> void title(T *window, QString key, QString suffix = {}) {
  auto refresh = [window, key, suffix] {
    window->setWindowTitle(loc(key) + suffix);
  };
  refresh();
  onChange(window, refresh);
}

template <class T> T *menu(T *popup, QString key) {
  popup->setTitle(loc(key));
  onChange(popup, [popup, key] { popup->setTitle(loc(key)); });
  return popup;
}
} // namespace Language
