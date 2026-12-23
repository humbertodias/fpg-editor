// Keep disk and editor versions separate. A path change must not save unrelated
// buffer edits, or leave old references behind when a buffer is discarded.
bool BennuPanel::relocateDesktop(const QStringList &paths, const QString &entry,
                                 const QString &from, const QString &to) {
  const QDir root(projectRoot);
  const QDir canonical(root.canonicalPath());
  auto fail = [this](QString reason, QString path) {
    message(reason + "\n" + path);
    return false;
  };
  struct File {
    SourceFormat format;
    QByteArray original, replacement;
  };
  QMap<QString, File> disk;
  Bennu::Index saved, buffers;
  for (const auto &path : paths) {
    if (!ProjectTree::code(path))
      continue;
    QFile file(root.filePath(path));
    if (QFileInfo(file).canonicalFilePath() != canonical.filePath(path) ||
        !file.open(QIODevice::ReadOnly) || file.size() > 16 * 1024 * 1024)
      return fail(loc("Cannot open file. Check encoding and size."), path);
    auto &data = disk[path];
    data.original = file.readAll();
    QString text;
    if (file.error() != QFile::NoError ||
        !data.format.decode(data.original, text))
      return fail(loc("Cannot open file. Check encoding and size."), path);
    saved.put(path, text);
    if (auto page = findPage(file.fileName())) {
      buffers.files.insert(path, saved.files[path]);
      buffers.put(path, page->toPlainText());
    }
  }

  auto replace = [](QString text, const QList<Bennu::Edit> &edits) {
    for (auto e = edits.crbegin(); e != edits.crend(); ++e)
      text.replace(e->start, e->length, e->text);
    return text;
  };
  const auto changes = saved.relocated(paths, entry, from, to);
  for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
    auto &data = disk[it.key()];
    auto text = replace(saved.files[it.key()].text, *it);
    // Path edits cannot add lines. Keep each original separator even when a
    // source mixes CRLF, CR and LF instead of normalizing the entire file.
    if (data.original.contains('\r')) {
      QString exact;
      qsizetype start = 0;
      for (qsizetype i = 0; i < data.original.size(); ++i) {
        const char c = data.original.at(i);
        if (c != '\r' && c != '\n')
          continue;
        auto end = text.indexOf('\n', start);
        if (end < 0)
          return fail(loc("Project save failed."), it.key());
        exact += QStringView(text).mid(start, end - start);
        exact += QLatin1Char(c);
        start = end + 1;
        if (c == '\r' && i + 1 < data.original.size() &&
            data.original.at(i + 1) == '\n') {
          exact += '\n';
          ++i;
        }
      }
      exact += QStringView(text).mid(start);
      text = exact;
      data.format.ending = "\n";
    }
    if (!data.format.encode(text, data.replacement))
      return fail(loc("Cannot save with this encoding. Use UTF-8."), it.key());
  }

  Bennu::Changes openChanges;
  QList<PrgPage *> clean;
  const auto edits = buffers.relocated(paths, entry, from, to);
  for (auto it = edits.cbegin(); it != edits.cend(); ++it) {
    const auto absolute = root.filePath(it.key());
    auto page = findPage(absolute);
    QByteArray encoded;
    if (!page->encode(replace(buffers.files[it.key()].text, *it), encoded))
      return fail(loc("Cannot save with this encoding. Use UTF-8."), it.key());
    if (!page->document()->isModified() &&
        buffers.files[it.key()].text == saved.files[it.key()].text)
      clean << page;
    openChanges.insert(absolute, *it);
  }

  // Commit at the original paths, so a failed rename can roll back the same
  // files even when a source itself is inside the directory being moved.
  auto write = [&](const QString &path, const QByteArray &expected,
                   const QByteArray &bytes) {
    QFile current(root.filePath(path));
    if (QFileInfo(current).canonicalFilePath() != canonical.filePath(path) ||
        !current.open(QIODevice::ReadOnly) ||
        current.size() != expected.size() || current.readAll() != expected)
      return false;
    current.close();
    QSaveFile output(current.fileName());
    return output.open(QIODevice::WriteOnly) &&
           output.write(bytes) == bytes.size() && output.commit();
  };
  QStringList written;
  auto rollback = [&](QString failed) {
    for (const auto &path : written) {
      const auto &data = disk[path];
      if (!write(path, data.replacement, data.original))
        failed += "\n" + path;
    }
    return fail(loc("Project save failed."), failed);
  };
  for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
    const auto &data = disk[it.key()];
    if (!write(it.key(), data.original, data.replacement))
      return rollback(it.key());
    written << it.key();
  }
  if (!QDir(projectRoot).rename(from, to))
    return rollback(from);

  commit(openChanges, {});
  for (auto page : clean)
    page->document()->setModified(false);
  return true;
}
