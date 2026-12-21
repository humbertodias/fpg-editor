void BennuPanel::selectContext(QTreeWidget *view, QTreeWidgetItem *item) {
  if (!paused || !item)
    return;
  auto id = item->data(0, Qt::UserRole + 1).toByteArray();
  if (id.isEmpty())
    return;
  sendDebug((view == stack ? QByteArray("f\t") : QByteArray("i\t")) + id +
            "\n");
}

void BennuPanel::dataBreakpoint(QTreeWidgetItem *item) {
  if (!paused || !item)
    return;
  auto name = item->data(0, Qt::UserRole).toString();
  if (name.isEmpty())
    return;
  sendDebug("d\t" + item->toolTip(0).toUtf8() + "\t" + name.toUtf8() + "\t\n");
}

void BennuPanel::pauseProgram() {
  if (!debugging || !running || paused || !run->isEnabled())
    return;
  run->setEnabled(false);
#ifdef Q_OS_WASM
  EM_ASM({ globalThis.fpgBennu.stop.pause(); });
#else
  process->write("p\n");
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
