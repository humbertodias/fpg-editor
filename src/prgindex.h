#pragma once
#include <QtCore>

namespace Bennu {
struct Location {
  QString path;
  int pos = 0, length = 0;
};
struct Symbol {
  QString name, kind;
  Location at;
  int scope = 0;
};
struct Edit {
  int start, length;
  QString text;
};
using Changes = QMap<QString, QList<Edit>>;
struct Token {
  int start, end;
  QString text;
  bool literal = false;
  int scope = 0;
};
struct Source {
  QString text;
  QList<Token> tokens;
  QList<Symbol> symbols;
  explicit Source(const QString &code = {});
  int scopeAt(int pos) const;
};
class Index {
public:
  QMap<QString, Source> files;
  void put(const QString &path, const QString &text);
  QList<Symbol> definitions(QString name, const Location &use) const;
  QList<Location> usages(const Symbol &symbol) const;
  QStringList completions(const Location &use) const;
  Changes relocated(const QStringList &paths, QString entry, QString from,
                    QString to) const;
};
} // namespace Bennu
