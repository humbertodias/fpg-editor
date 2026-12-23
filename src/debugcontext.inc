void BennuPanel::selectContext(QTreeWidget *view, QTreeWidgetItem *item) {
  if (!paused || !item)
    return;
  auto id = item->data(0, Qt::UserRole + 1).toByteArray();
  if (id.isEmpty())
    return;
  dapArguments = {{"id",id.toInt()}};
  sendDebug(view == stack ? "f" : "i");
}

void BennuPanel::dataBreakpoint(QTreeWidgetItem *item) {
  if (!paused || !item)
    return;
  auto name = item->data(0, Qt::UserRole).toString();
  if (name.isEmpty())
    return;
  dapArguments = {{"scope",item->toolTip(0)},{"name",name}};
  sendDebug("d");
}

void BennuPanel::pauseProgram() {
  if (!debugging || !running || paused || !run->isEnabled())
    return;
  run->setEnabled(false);
  dapRequest(process, "pause", {{"threadId",currentId.toInt()}});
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
