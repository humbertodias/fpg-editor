// Keep source coordinates in storage and live cursors in open documents.
QString BennuPanel::pointKey(QString path) const {
#ifdef Q_OS_WASM
  path = root + "/" + path;
#endif
  return "debug/" + QString::fromLatin1(path.toUtf8().toHex());
}
QJsonObject BennuPanel::readPoints(QString path) const {
  return readDebugSettings(pointKey(path));
}
QJsonObject BennuPanel::readDebugSettings(QString id) const {
#ifdef Q_OS_WASM
  char *json = (char *)EM_ASM_PTR(
      {
        try {
          return stringToNewUTF8(localStorage.getItem(UTF8ToString($0)) ||
                                 '{}');
        } catch (e) {
          return 0;
        }
      },
      id.toUtf8().constData());
  QByteArray bytes(json);
  free(json);
#else
  auto bytes = QSettings("FPG Editor", "FPG Editor").value(id).toByteArray();
#endif
  return QJsonDocument::fromJson(bytes).object();
}
void BennuPanel::savePoints(PrgPage *page) {
  auto path = page->path;
#ifdef Q_OS_WASM
  if (path.isEmpty() && root.isEmpty())
    path = page->filename;
#endif
  if (path.isEmpty())
    return;
  QJsonObject points;
  for (auto &point : page->breakpoints)
    points[QString::number(point.cursor.blockNumber() + 1)] = point.encode();
  writePoints(path, points);
}
void BennuPanel::writePoints(QString path, QJsonObject points) {
  writeDebugSettings(pointKey(path), points);
}
void BennuPanel::writeDebugSettings(QString id, QJsonObject points) {
  auto bytes = QJsonDocument(points).toJson(QJsonDocument::Compact);
#ifdef Q_OS_WASM
  EM_ASM(
      {
        try {
          if (UTF8ToString($1) == '{}')
            localStorage.removeItem(UTF8ToString($0));
          else
            localStorage.setItem(UTF8ToString($0), UTF8ToString($1));
        } catch (e) {
          console.warn(e);
        }
      },
      id.toUtf8().constData(), bytes.constData());
#else
  QSettings("FPG Editor", "FPG Editor").setValue(id, bytes);
#endif
}
void BennuPanel::trackPoints(PrgPage *page) {
  auto path = page->path;
#ifdef Q_OS_WASM
  if (path.isEmpty() && root.isEmpty())
    path = page->filename;
#endif
  if (!path.isEmpty()) {
    auto points = readPoints(path);
    for (auto it = points.begin(); it != points.end(); ++it) {
      auto block = page->document()->findBlockByNumber(it.key().toInt() - 1);
      if (block.isValid()) {
        auto point = Point::decode(it.value());
        point.cursor = QTextCursor(block);
        page->breakpoints.append(point);
      }
    }
  }
  page->editCondition = [this, page] { conditionDialog(page); };
  page->pointsChanged = [this, page] { savePoints(page); };
  connect(page, &QPlainTextEdit::textChanged, this, [this, page] {
    if (!page->breakpoints.isEmpty())
      savePoints(page);
  });
}

void BennuPanel::conditionDialog(PrgPage *page) {
  auto cursor = page->textCursor();
  cursor.clearSelection();
  auto dialog = new QInputDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setLabelText(loc("Breakpoint condition"));
  for (auto &point : page->breakpoints)
    if (point.cursor.block() == cursor.block())
      dialog->setTextValue(point.condition);
  connect(dialog, &QInputDialog::textValueSelected, page,
          [page, cursor](QString condition) {
            for (auto &point : page->breakpoints)
              if (point.cursor.block() == cursor.block()) {
                point.condition = condition.trimmed();
                page->updatePoints();
                return;
              }
            page->breakpoints.append({cursor, condition.trimmed()});
            page->updatePoints();
          });
  dialog->open();
}

QString BennuPanel::pointId(const QString &path, int line) {
  return path + ":" + QString::number(line);
}

BennuPanel::PointList BennuPanel::pointList() const {
  PointList list;
  for (int i = 0; i < tabs->count(); ++i) {
    auto page = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (!page)
      continue;
#ifdef Q_OS_WASM
    if (!root.isEmpty() && page->path.isEmpty())
      continue;
#endif
    for (const auto &point : page->breakpoints)
      list[key(page)][point.cursor.blockNumber() + 1] = point;
  }
#ifdef Q_OS_WASM
  for (auto path : paths) {
    if (!isSource(path) || findPage(path))
      continue;
    auto points = readPoints(path);
    for (auto it = points.begin(); it != points.end(); ++it)
      list[path][it.key().toInt()] = Point::decode(it.value());
  }
#endif
  return list;
}

void BennuPanel::changePoint(QString path, int line, const Point *value) {
  if (!value)
    hits.remove(pointId(path, line));
  if (auto page = findPage(path)) {
    auto block = page->document()->findBlockByNumber(line - 1);
    if (!block.isValid())
      return;
    page->breakpoints.removeIf(
        [&](const auto &p) { return p.cursor.block() == block; });
    if (value) {
      auto copy = *value;
      copy.cursor = QTextCursor(block);
      page->breakpoints.append(copy);
    }
    page->updatePoints();
  } else {
    auto points = readPoints(path);
    if (value)
      points[QString::number(line)] = value->encode();
    else
      points.remove(QString::number(line));
    writePoints(path, points);
  }
}

// Count each new statement once. Explicit steps and data stops
// always remain visible, and refreshing the selected frame never adds hits.
bool BennuPanel::skipPoint(const Armed &config) {
  if (config.key.isEmpty())
    return false;
  const auto &p = config.point;
  if (!p.process.isEmpty()) {
    bool match = false;
    for (auto token : p.process.split(',')) {
      token = token.trimmed();
      match |= token.compare(processName, Qt::CaseInsensitive) == 0 ||
               token == currentId || token == "#" + currentId;
    }
    if (!match)
      return true;
  }
  quint64 n = ++hits[config.key];
  if (n < quint64(p.first))
    return true;
  auto delta = n - p.first;
  if (p.interval ? delta % p.interval != 0 : delta != 0)
    return true;
  if (!p.condition.isEmpty()) {
    auto value = Bennu::DebugExpression(values, p.condition).evaluate();
    if (!value.isValid() || value.typeId() != QMetaType::Double) {
      message(loc("Invalid condition") + " • " + p.condition);
      return false;
    }
    if (value.toDouble() == 0)
      return true;
  }
  if (p.logMessage.isEmpty())
    return false;
  static const QRegularExpression field(R"(\{([^{}]+)\})");
  auto matches = field.globalMatch(p.logMessage);
  QString output;
  int last = 0;
  while (matches.hasNext()) {
    auto m = matches.next();
    output += p.logMessage.mid(last, m.capturedStart() - last);
    auto expr = m.captured(1).trimmed();
    if (expr == "$hit")
      output += QString::number(n);
    else if (expr == "$process")
      output += processName;
    else if (expr == "$pid")
      output += currentId;
    else {
      auto result = Bennu::DebugExpression(values, expr).evaluate();
      output += result.isValid() ? result.toString() : "?";
    }
    last = m.capturedEnd();
  }
  output += p.logMessage.mid(last);
  log("[" + QFileInfo(stopPath).fileName() + ":" + QString::number(stopLine) +
      " " + processName + " #" + currentId + "] " + output);
  return true;
}
