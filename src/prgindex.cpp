#include "prgindex.h"

namespace Bennu {
namespace {
bool identifier(QChar ch) { return ch == '_' || ch.isLetter(); }
bool equal(const QString &a, const QString &b) {
  return !a.compare(b, Qt::CaseInsensitive);
}
QString directory(QString path) { return path.left(path.lastIndexOf('/') + 1); }
QString relative(QString base, QString target) {
  QStringList a = base.split('/', Qt::SkipEmptyParts),
              b = target.split('/', Qt::SkipEmptyParts);
  while (!a.isEmpty() && !b.isEmpty() && a.first() == b.first()) {
    a.removeFirst();
    b.removeFirst();
  }
  return QString("../").repeated(a.size()) + b.join('/');
}
} // namespace
Source::Source(const QString &code) : text(code) {
  // Offsets are UTF-16 positions, matching QTextCursor.
  for (int i = 0; i < code.size();) {
    int start = i;
    const auto c = code.at(i++);
    if (c.isSpace())
      continue;
    if (c == '/' && i < code.size() && code[i] == '/') {
      i = code.indexOf('\n', i);
      if (i < 0)
        break;
      continue;
    }
    if (c == '/' && i < code.size() && code[i] == '*') {
      i = code.indexOf("*/", i + 1);
      if (i < 0)
        break;
      i += 2;
      continue;
    }
    bool quote = c == '"' || c == '\'';
    if (quote) {
      while (i < code.size() && code[i] != '\n') {
        if (code[i++] == c)
          break;
        if (code[i - 1] == '\\' && i < code.size())
          ++i;
      }
    } else if (identifier(c) || c.isDigit()) {
      while (i < code.size() && (identifier(code[i]) || code[i].isDigit()))
        ++i;
    }
    tokens.append({start, i, code.mid(start, i - start), quote});
  }
  static const QSet<QString> blocks = {"begin", "if",    "while",  "for",
                                       "from",  "loop",  "switch", "case",
                                       "clone", "repeat"};
  static const QSet<QString> sections = {"private", "public", "global", "local",
                                         "const"};
  static const QSet<QString> types = {"int",    "word",     "short",   "byte",
                                      "float",  "string",   "pointer", "dword",
                                      "double", "unsigned", "signed",  "long"};
  int scope = 0, depth = 0, params = 0, nesting = 0;
  QString section;
  bool first = false;
  auto word = [&](int i) {
    return i >= 0 && i < tokens.size() ? tokens.at(i).text.toLower()
                                       : QString();
  };
  for (int i = 0; i < tokens.size(); ++i) {
    auto &t = tokens[i];
    t.scope = scope;
    const auto w = word(i);
    if (t.literal)
      continue;
    auto define = [&](int j, QString kind, int owner) {
      const auto &name = tokens.at(j);
      symbols.append(
          {name.text, kind, {{}, name.start, name.end - name.start}, owner});
    };
    if (w == "process" || w == "function" || w == "program") {
      int j = i + 1;
      if (w != "program")
        while (j < tokens.size() && word(j + 1) != "(" && j < i + 5)
          ++j;
      if (j >= tokens.size() || !identifier(tokens[j].text[0]) ||
          (w != "program" && word(j + 1) != "("))
        continue;
      if (word(i - 1) == "declare")
        continue;
      define(j, w, 0);
      scope = t.start + 1;
      depth = 0;
      section.clear();
      params = 0;
      first = false;
      i = j;
      continue;
    }
    if (!depth && scope && w == "(" && word(i - 1) != "=" &&
        section.isEmpty()) {
      ++params;
      first = true;
      continue;
    }
    if (params) {
      if (w == ")") {
        --params;
        first = false;
      } else if (w == ",")
        first = true;
      else if (first && identifier(t.text[0]) && !types.contains(w)) {
        define(i, "parameter", scope);
        first = false;
      }
      continue;
    }
    if (blocks.contains(w)) {
      ++depth;
      section.clear();
      first = false;
      continue;
    }
    if (w == "end" || w == "until") {
      if (depth) {
        if (!--depth)
          scope = 0;
      }
      section.clear();
      first = false;
      continue;
    }
    if (!depth && sections.contains(w)) {
      section = w;
      nesting = 0;
      first = true;
      continue;
    }
    if (!section.isEmpty()) {
      if (w == "(" || w == "[")
        ++nesting;
      if ((w == ")" || w == "]") && nesting)
        --nesting;
      if (nesting)
        continue;
      if (w == ";" || w == ",") {
        first = true;
        continue;
      }
      if (first && identifier(t.text[0]) && !types.contains(w)) {
        define(i, section,
               section == "private" || section == "public" ? scope : 0);
        first = false;
      }
    }
  }
}
int Source::scopeAt(int pos) const {
  auto it = std::upper_bound(tokens.cbegin(), tokens.cend(), pos,
                             [](int p, const Token &t) { return p < t.start; });
  return it == tokens.cbegin() ? 0 : (--it)->scope;
}
void Index::put(const QString &path, const QString &text) {
  auto found = files.constFind(path);
  if (found != files.cend() && found->text == text)
    return;
  Source source(text);
  for (auto &symbol : source.symbols)
    symbol.at.path = path;
  files.insert(path, std::move(source));
}
QList<Symbol> Index::definitions(QString name, const Location &use) const {
  QList<Symbol> local, global;
  const int scope = files.value(use.path).scopeAt(use.pos);
  for (const auto &source : files)
    for (const auto &s : source.symbols) {
      if (!equal(s.name, name))
        continue;
      if (!s.scope)
        global << s;
      else if (s.scope == scope && s.at.path == use.path)
        local << s;
    }
  return local.isEmpty() ? global : local;
}
QList<Location> Index::usages(const Symbol &symbol) const {
  QList<Location> result;
  for (auto it = files.cbegin(); it != files.cend(); ++it) {
    const auto &tokens = it->tokens;
    for (int i = 0; i < tokens.size(); ++i) {
      const auto &t = tokens[i];
      if (t.literal || !equal(t.text, symbol.name) ||
          (i && tokens[i - 1].text == "."))
        continue;
      Location at{it.key(), t.start, t.end - t.start};
      auto matches = definitions(t.text, at);
      if (matches.size() == 1 && matches.first().at.path == symbol.at.path &&
          matches.first().at.pos == symbol.at.pos)
        result << at;
    }
  }
  return result;
}
QStringList Index::completions(const Location &use) const {
  QStringList local, global;
  const int scope = files.value(use.path).scopeAt(use.pos);
  for (const auto &source : files)
    for (const auto &s : source.symbols) {
      if (!s.scope)
        global << s.name;
      else if (s.at.path == use.path && s.scope == scope)
        local << s.name;
    }
  local.sort(Qt::CaseInsensitive);
  global.sort(Qt::CaseInsensitive);
  return local + global;
}
Changes Index::relocated(const QStringList &paths, QString entry, QString from,
                         QString to) const {
  Changes changes;
  if (to.isEmpty())
    return changes;
  auto moved = [&](QString path) {
    return path == from || path.startsWith(from + "/")
               ? to + path.mid(from.size())
               : path;
  };
  const QSet<QString> known(paths.begin(), paths.end());
  for (auto it = files.cbegin(); it != files.cend(); ++it) {
    if (!known.contains(it.key()))
      continue;
    const auto &ts = it->tokens;
    for (int i = 1; i < ts.size(); ++i) {
      const auto &t = ts[i];
      if (!t.literal || t.text.size() < 3 || t.text.front() != t.text.back())
        continue;
      bool include = equal(ts[i - 1].text, "include");
      bool loader = i >= 2 && ts[i - 1].text == "(" &&
                    ts[i - 2].text.startsWith("load_", Qt::CaseInsensitive);
      bool assignment =
          i >= 2 && ts[i - 1].text == "=" && identifier(ts[i - 2].text[0]);
      if (!include && !loader && !assignment)
        continue;
      if (i + 1 < ts.size() && ts[i + 1].text == "+")
        continue;
      QString raw = t.text.mid(1, t.text.size() - 2);
      QString path = QString(raw).replace('\\', '/');
      if (path.startsWith('/') || path.contains(':'))
        continue;
      QStringList bases{""};
      if (include)
        bases << it.key() << entry;
      for (const auto &base : bases) {
        auto resolved = QDir::cleanPath(directory(base) + path);
        if (!known.contains(resolved))
          continue;
        auto next = relative(directory(moved(base)), moved(resolved));
        if (next != QDir::cleanPath(path)) {
          if (raw.contains('\\'))
            next.replace('/', '\\');
          if (next.contains(t.text.front()))
            break;
          changes[it.key()].append({t.start + 1, int(raw.size()), next});
        }
        break;
      }
    }
  }
  return changes;
}
} // namespace Bennu
