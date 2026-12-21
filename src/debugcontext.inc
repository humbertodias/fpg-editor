void BennuPanel::selectContext(QTreeWidget *view, QTreeWidgetItem *item) {
  if (!paused || !item)
    return;
  auto id = item->data(0, Qt::UserRole + 1).toByteArray();
  if (id.isEmpty())
    return;
#ifndef Q_OS_WASM
  dapArguments = {{"id",id.toInt()}};
  sendDebug(view == stack ? "f" : "i");
#else
  sendDebug((view == stack ? QByteArray("f\t") : QByteArray("i\t")) + id +
            "\n");
#endif
}

void BennuPanel::dataBreakpoint(QTreeWidgetItem *item) {
  if (!paused || !item)
    return;
  auto name = item->data(0, Qt::UserRole).toString();
  if (name.isEmpty())
    return;
#ifndef Q_OS_WASM
  dapArguments = {{"scope",item->toolTip(0)},{"name",name}};
  sendDebug("d");
#else
  sendDebug("d\t" + item->toolTip(0).toUtf8() + "\t" + name.toUtf8() + "\t\n");
#endif
}

void BennuPanel::pauseProgram() {
  if (!debugging || !running || paused || !run->isEnabled())
    return;
  run->setEnabled(false);
#ifdef Q_OS_WASM
  EM_ASM({ globalThis.fpgBennu.stop.pause(); });
#else
  dapRequest(process, "pause", {{"threadId",currentId.toInt()}});
#endif
}

void BennuPanel::runToCursor() {
  auto p = dynamic_cast<PrgPage *>(tabs->currentWidget());
  if (!p || (active && !paused))
    return;
  destination = p;
  destinationLine = p->textCursor().blockNumber() + 1;
  if (paused)
    resume('c');
  else
    symbolCommand("Debug / Continue");
  if (!active)
    destination = nullptr;
}
