#include "prgeditor.h"
#include "prgwords.inc"

namespace {
const QHash<QString, int> &words() {
  static const QHash<QString, int> table = [] {
    QHash<QString, int> result;
    int type = 0;
    for (auto group : {PRG_RESERVED_WORDS, BENNU_LOCALS, BENNU_CONSTANTS,
                       BENNU_FUNCTION_DOCS}) {
      for (auto word :
           QString::fromLatin1(group).split(' ', Qt::SkipEmptyParts))
        if (!result.contains(word))
          result.insert(word, type);
      ++type;
    }
    return result;
  }();
  return table;
}
class BennuHighlighter final : public QSyntaxHighlighter {
public:
  using QSyntaxHighlighter::QSyntaxHighlighter;
  void highlightBlock(const QString &text) override {
    static const QColor colors[] = {"#c59aff", "#e3a2dd", "#f6bb79", "#80bdff",
                                    "#92d8f5", "#76ba9a", "#f6bd83"};
    auto mark = [&](int from, int end, int type) {
      QTextCharFormat f;
      f.setForeground(colors[type]);
      f.setFontItalic(type == 5);
      if (type == 0)
        f.setFontWeight(QFont::Bold);
      setFormat(from, end - from, f);
    };
    int i = 0;
    bool comment = previousBlockState() == 1;
    setCurrentBlockState(0);
    while (i < text.size() || comment) {
      int start = i;
      auto ch = i < text.size() ? text.at(i) : QChar();
      auto next = i + 1 < text.size() ? text.at(i + 1) : QChar();
      if (comment || (ch == '/' && next == '*')) {
        int last = text.indexOf("*/", i + (comment ? 0 : 2));
        comment = false;
        if (last < 0) {
          mark(i, text.size(), 5);
          setCurrentBlockState(1);
          break;
        }
        i = last + 2;
        mark(start, i, 5);
      } else if (ch == '/' && next == '/') {
        mark(i, text.size(), 5);
        break;
      } else if (ch == '"' || ch == '\'') {
        ++i;
        while (i < text.size()) {
          auto c = text[i++];
          if (c == '\\' && i < text.size())
            ++i;
          else if (c == ch)
            break;
        }
        mark(start, i, 4);
      } else if (ch.isLetter() || ch == '_') {
        while (i < text.size() &&
               (text[i].isLetterOrNumber() || text[i] == '_'))
          ++i;
        int type = words().value(text.mid(start, i - start).toLower(), -1);
        if (type >= 0)
          mark(start, i, type);
      } else if (ch.isDigit()) {
        while (i < text.size() &&
               (text[i].isLetterOrNumber() || text[i] == '.'))
          ++i;
        mark(start, i, 6);
      } else
        ++i;
    }
  }
};
class LineNumbers : public QWidget {
  PrgPage *page;

public:
  LineNumbers(PrgPage *owner) : QWidget(owner), page(owner) {}
  void paintEvent(QPaintEvent *e) override { page->paintNumbers(e); }
  void mousePressEvent(QMouseEvent *event) override {
    if (event->button() == Qt::RightButton && page->editCondition) {
      page->setTextCursor(page->cursorForPosition(QPoint(0, event->pos().y())));
      page->editCondition();
    }
    if (event->button() == Qt::LeftButton)
      page->toggleBreakpoint(
          page->cursorForPosition(QPoint(0, event->pos().y())));
  }
};
QString alphabet(int encoding) {
  QString result;
  for (int i = 0; i < 256; ++i) {
    if (i < 128 || encoding == PrgPage::Latin1)
      result += QChar(i);
    else
      result += QChar((encoding == PrgPage::CP850 ? dos : latin9)[i - 128]);
  }
  return result;
}
} // namespace

PrgPage::PrgPage(QWidget *parent)
    : QPlainTextEdit(parent), gutter(new LineNumbers(this)) {
  setLineWrapMode(NoWrap);
  auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(15);
  setFont(font);
  setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
  setStyleSheet("QPlainTextEdit{background:#0d111b;border:none;color:#dbe6f6;selection-"
                "background-color:#2877bd;selection-color:white;}");
  new BennuHighlighter(document());
  connect(this, &QPlainTextEdit::blockCountChanged, this,
          [this] { updateMargin(); });
  connect(this, &QPlainTextEdit::updateRequest, this,
          [this](QRect rect, int dy) {
            if (dy)
              gutter->scroll(0, dy);
            else
              gutter->update(0, rect.y(), gutter->width(), rect.height());
          });
  connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
    QTextEdit::ExtraSelection line;
    line.cursor = textCursor();
    line.cursor.clearSelection();
    line.format.setBackground(QColor("#192439"));
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    setExtraSelections({line});
    gutter->update();
  });
  updateMargin();
  auto list = words().keys();
  list.sort();
  model = new QStringListModel(list, this);
  suggestions = new QCompleter(model, this);
  suggestions->setWidget(this);
  suggestions->setCaseSensitivity(Qt::CaseInsensitive);
  connect(suggestions, qOverload<const QString &>(&QCompleter::activated), this,
          [this](const QString &word) {
            auto cursor = textCursor();
            const int length = suggestions->completionPrefix().size();
            const int start = cursor.position() - length;
            const auto line = cursor.block().text();
            int end = cursor.positionInBlock();
            while (end < line.size() &&
                   (line[end].isLetterOrNumber() || line[end] == '_'))
              ++end;
            cursor.setPosition(cursor.block().position() + end);
            cursor.setPosition(qMax(0, start), QTextCursor::KeepAnchor);
            cursor.insertText(word);
            setTextCursor(cursor);
          });
}
int PrgPage::gutterWidth() const {
  return 18 + fontMetrics().horizontalAdvance('9') *
                  qMax(3, int(QString::number(blockCount()).size()));
}
void PrgPage::updateMargin() {
  int w = gutterWidth();
  setViewportMargins(w, 0, 0, 0);
  gutter->setGeometry(contentsRect().left(), contentsRect().top(), w,
                      contentsRect().height());
}
void PrgPage::resizeEvent(QResizeEvent *e) {
  QPlainTextEdit::resizeEvent(e);
  updateMargin();
}
QJsonValue PrgPage::Breakpoint::encode() const {
  // Preserve the original plain condition format for simple breakpoints.
  if (enabled && process.isEmpty() && logMessage.isEmpty() && first == 1 &&
      interval == 1)
    return condition;
  return QJsonObject{{"condition", condition}, {"process", process},
                     {"log", logMessage},      {"enabled", enabled},
                     {"first", first},         {"interval", interval}};
}

PrgPage::Breakpoint PrgPage::Breakpoint::decode(QJsonValue value) {
  Breakpoint point;
  auto obj = value.toObject();
  point.condition =
      value.isString() ? value.toString() : obj["condition"].toString();
  point.process = obj["process"].toString();
  point.logMessage = obj["log"].toString();
  point.enabled = obj["enabled"].toBool(true);
  point.first = qMax(1, obj["first"].toInt(1));
  point.interval = qMax(0, obj["interval"].toInt(1));
  return point;
}

void PrgPage::toggleBreakpoint(QTextCursor at) {
  at.clearSelection();
  if (!breakpoints.removeIf(
          [&](const Breakpoint &p) { return p.cursor.block() == at.block(); }))
    breakpoints.append({at, {}});
  updatePoints();
}
void PrgPage::updatePoints() {
  if (pointsChanged)
    pointsChanged();
  gutter->update();
}
void PrgPage::paintNumbers(QPaintEvent *event) {
  QPainter p(gutter);
  p.fillRect(event->rect(), QColor("#111824"));
  auto block = firstVisibleBlock();
  while (block.isValid()) {
    int y =
        qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    if (y > event->rect().bottom())
      break;
    for (const auto &point : breakpoints)
      if (point.cursor.block() == block) {
        p.setPen(Qt::NoPen);
        bool log = !point.logMessage.isEmpty();
        bool filtered = !point.condition.isEmpty() ||
                        !point.process.isEmpty() || point.first != 1 ||
                        point.interval != 1;
        p.setBrush(QColor(!point.enabled ? "#9299a3"
                          : log          ? "#008377"
                          : filtered     ? "#9942c5"
                                         : "#d93648"));
        int center = y + fontMetrics().height() / 2;
        if (log)
          p.drawRoundedRect(1, center - 5, 10, 10, 2, 2);
        else
          p.drawEllipse(QPoint(6, center), 5, 5);
        break;
      }
    p.setPen(block == textCursor().block() ? QColor("#8eb3ff")
                                           : QColor("#7588a5"));
    p.drawText(0, y, gutter->width() - 8, fontMetrics().height(),
               Qt::AlignRight | Qt::AlignVCenter,
               QString::number(block.blockNumber() + 1));
    block = block.next();
  }
}

bool SourceFormat::decode(QByteArray bytes, QString &text, int requested) {
  if (bytes.contains('\0') || bytes.size() > 16 * 1024 * 1024)
    return false;
  bool hasBom = bytes.startsWith("\xef\xbb\xbf");
  if (hasBom)
    bytes.remove(0, 3);
  if (requested < 0)
    requested = bytes.isValidUtf8() ? UTF8 : CP850;
  if (requested > Latin9 || (requested == UTF8 && !bytes.isValidUtf8()))
    return false;
  text.clear();
  if (requested == UTF8)
    text = QString::fromUtf8(bytes);
  else {
    auto table = alphabet(requested);
    text.reserve(bytes.size());
    for (unsigned char c : bytes)
      text.append(table.at(c));
  }
  encoding = Encoding(requested);
  bom = hasBom;
  ending = bytes.contains("\r\n") ? "\r\n" : bytes.contains('\r') ? "\r" : "\n";
  text.replace("\r\n", "\n").replace('\r', '\n');
  return true;
}
bool PrgPage::loadBytes(QByteArray bytes, int requested) {
  QString text;
  if (!decode(bytes, text, requested))
    return false;
  setPlainText(text);
  document()->setModified(false);
  return true;
}
QString PrgPage::lineEnding() const {
  return ending == "\r\n" ? "CRLF" : ending == "\r" ? "CR" : "LF";
}
bool PrgPage::serialize(QByteArray &bytes) const {
  auto text = document()->toRawText();
  text.replace(QChar::ParagraphSeparator, '\n');
  return encode(text, bytes);
}
bool SourceFormat::encode(QString text, QByteArray &bytes) const {
  if (ending != "\n")
    text.replace("\n", QString::fromLatin1(ending));
  if (encoding == UTF8) {
    bytes = text.toUtf8();
    if (bom)
      bytes.prepend("\xef\xbb\xbf");
    return true;
  }
  auto table = alphabet(encoding);
  QByteArray output;
  output.reserve(text.size());
  for (auto c : text) {
    auto n = table.indexOf(c);
    if (n < 0)
      return false;
    output.append(char(n));
  }
  bytes = output;
  return true;
}
bool PrgPage::findText(const QString &text, QTextDocument::FindFlags flags) {
  if (text.isEmpty())
    return false;
  auto found = document()->find(text, textCursor(), flags);
  if (found.isNull())
    found = document()->find(text,
                             flags.testFlag(QTextDocument::FindBackward)
                                 ? document()->characterCount() - 1
                                 : 0,
                             flags);
  if (found.isNull())
    return false;
  setTextCursor(found);
  ensureCursorVisible();
  return true;
}
bool PrgPage::replaceOne(const QString &text, const QString &replacement,
                         QTextDocument::FindFlags flags) {
  if (text.isEmpty())
    return false;
  auto c = textCursor();
  auto found = document()->find(text, c.selectionStart(),
                                flags & ~QTextDocument::FindBackward);
  if (found.isNull() || found.selectionStart() != c.selectionStart() ||
      found.selectionEnd() != c.selectionEnd()) {
    if (!findText(text, flags))
      return false;
    c = textCursor();
  }
  c.insertText(replacement);
  setTextCursor(c);
  findText(text, flags);
  return true;
}
int PrgPage::replaceAll(const QString &text, const QString &replacement,
                        QTextDocument::FindFlags flags) {
  if (text.isEmpty())
    return 0;
  int count = 0;
  QTextCursor group(document());
  group.beginEditBlock();
  int from = 0;
  while (true) {
    auto c = document()->find(text, from, flags & ~QTextDocument::FindBackward);
    if (c.isNull())
      break;
    c.insertText(replacement);
    from = c.position();
    ++count;
  }
  group.endEditBlock();
  return count;
}
void PrgPage::toggleComment() {
  auto selected = textCursor();
  auto first = document()->findBlock(selected.selectionStart());
  auto last = document()->findBlock(
      qMax(selected.selectionStart(), selected.selectionEnd() - 1));
  bool remove = true;
  for (auto b = first; b.isValid(); b = b.next()) {
    if (!b.text().trimmed().startsWith("//"))
      remove = false;
    if (b == last)
      break;
  }
  selected.beginEditBlock();
  for (auto b = first; b.isValid(); b = b.next()) {
    QTextCursor c(b);
    int offset = 0;
    auto line = b.text();
    while (offset < line.size() && line[offset].isSpace())
      ++offset;
    c.setPosition(b.position() + offset);
    if (remove) {
      c.deleteChar();
      c.deleteChar();
    } else
      c.insertText("//");
    if (b == last)
      break;
  }
  selected.endEditBlock();
}
bool PrgPage::reserved(const QString &name) {
  return words().contains(name.toLower());
}
void PrgPage::complete() {
  auto c = textCursor();
  const auto line = c.block().text();
  int start = c.positionInBlock();
  while (start > 0 &&
         (line[start - 1].isLetterOrNumber() || line[start - 1] == '_'))
    --start;
  QStringList options;
  bool literal = false;
  if (contextWords) {
    const auto head = line.left(c.positionInBlock());
    static const QRegularExpression fileContext(
        R"re((?:\binclude\s*|\bload_\w+\s*\(\s*)["']([^"']*)$)re",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = fileContext.match(head);
    literal = match.hasMatch();
    if (literal)
      start = match.capturedStart(1);
    options = contextWords();
  }
  if (!literal) {
    static const QStringList builtins = [] {
      auto names = words().keys();
      names.sort();
      return names;
    }();
    options += builtins;
  }
  options.removeDuplicates();
  model->setStringList(options);
  suggestions->setCompletionPrefix(
      line.mid(start, c.positionInBlock() - start));
  auto rect = cursorRect();
  rect.setWidth(260);
  suggestions->complete(rect);
}
void PrgPage::mousePressEvent(QMouseEvent *event) {
  if (goToDefinition && event->button() == Qt::LeftButton &&
      event->modifiers().testFlag(Qt::ControlModifier)) {
    setTextCursor(cursorForPosition(event->pos()));
    goToDefinition();
    event->accept();
    return;
  }
  QPlainTextEdit::mousePressEvent(event);
}
void PrgPage::keyPressEvent(QKeyEvent *e) {
  if (suggestions->popup()->isVisible() &&
      (e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return ||
       e->key() == Qt::Key_Escape || e->key() == Qt::Key_Tab)) {
    e->ignore();
    return;
  }
  if (e->key() == Qt::Key_Return && !e->modifiers()) {
    auto cursor = textCursor();
    auto s = cursor.block().text().left(cursor.positionInBlock());
    int n = 0;
    while (n < s.size() && s[n].isSpace())
      ++n;
    cursor.insertText("\n" + s.left(n));
    setTextCursor(cursor);
    return;
  }
  QPlainTextEdit::keyPressEvent(e);
}
