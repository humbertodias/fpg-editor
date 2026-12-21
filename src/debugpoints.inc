// Keep source coordinates in storage and live cursors in open documents.
QString BennuPanel::pointKey(QString path) const {
#ifdef Q_OS_WASM
  path = root + "/" + path;
#endif
  return "debug/" + QString::fromLatin1(path.toUtf8().toHex());
}
QJsonObject BennuPanel::readPoints(QString path) const {
  auto id = pointKey(path);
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
    points[QString::number(point.cursor.blockNumber() + 1)] = point.condition;
  writePoints(path, points);
}
void BennuPanel::writePoints(QString path, QJsonObject points) {
  auto bytes = QJsonDocument(points).toJson(QJsonDocument::Compact);
  auto id = pointKey(path);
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
      if (block.isValid())
        page->breakpoints.append({QTextCursor(block), it.value().toString()});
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
            page->breakpoints.removeIf([&](const auto &point) {
              return point.cursor.block() == cursor.block();
            });
            page->breakpoints.append({cursor, condition.trimmed()});
            page->updatePoints();
          });
  dialog->open();
}
