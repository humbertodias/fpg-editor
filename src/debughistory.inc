void BennuPanel::recordPause(QString kind) {
  QJsonArray frames;
  for (int i = 0; i < stack->topLevelItemCount(); ++i) {
    auto item = stack->topLevelItem(i);
    frames.append(QJsonObject{{"name", item->text(0)},
                              {"pid", item->data(0, Qt::UserRole + 1).toInt()},
                              {"location", item->toolTip(1)}});
  }
  QJsonArray expressions;
  for (auto expression : watches) {
    auto value = Bennu::DebugExpression(values, expression).evaluate();
    expressions.append(QJsonObject{{"expression", expression},
                                   {"value", QJsonValue::fromVariant(value)}});
  }
  QJsonObject event{{"pid", selectedId.toInt()},
                    {"variables", captured},
                    {"partial", partialSnapshot},
                    {"processes", capturedProcesses},
                    {"process", stack->currentItem()
                                    ? stack->currentItem()->text(0)
                                    : processName},
                    {"file", stopPath},
                    {"line", stopLine},
                    {"detail", reason},
                    {"stack", frames},
                    {"watches", expressions}};
  if (machine.complete)
    event["vm"] = machine.snapshot(programId);
  session.add(kind, event);
}

void BennuPanel::exportSession() {
  auto json = session.json();
  if (json.isEmpty()) {
    message(loc("No debug session."));
    return;
  }
  auto name = QFileInfo(session.program).completeBaseName();
  QFileDialog::saveFileContent(json, name + ".debug.json", parentWidget());
}

namespace {
QString historyLabel(QString kind) {
  static const QHash<QString, QString> labels = {
      {"snapshot", "Snapshot"},
      {"restore", "Restore snapshot"},
      {"reverse", "Step back"},
      {"created", "Created"},
      {"observed", "Observed"},
      {"scheduled", "Running"},
      {"ended", "Ended"},
      {"state", "State"},
      {"change", "Variable changes"},
      {"edit", "Edit value"},
      {"statement", "Line"},
      {"pause", "Pause"},
      {"gap", "Trace gap"},
      {"limit", "Variable limit"},
      {"output", "Console"},
      {"completed", "Completed"},
      {"stopped", "Stopped."},
      {"exception", "Runtime exception"},
      {"failed", "Failed"},
      {"exit", "Exit code: %1"}};
  return loc(labels.value(kind, kind));
}
QString processStatus(QString value) {
  int code = value.toInt();
  static const QStringList labels = {"Dead", "Killed", "Running", "Sleeping",
                                     "Frozen"};
  return code & 0x8000 ? loc("Waiting") : loc(labels.value(code, value));
}

// One lane per process, positioned by event sequence so even short-lived
// calls in the same millisecond remain visible.
void drawTimeline(QGraphicsScene *scene, const QList<QJsonObject> &events,
                  const QSet<int> &visible) {
  scene->clear();
  if (events.isEmpty() || visible.isEmpty())
    return;
  constexpr int left = 208;
  QHash<int, int> lanes;
  int width = qBound(610, int(events.size() * 10), 6000);
  double step = double(width) / events.size();
  int spacing = qMax(1, int(std::ceil(100.0 / step)));
  for (int i = 0; i < events.size(); i += spacing) {
    auto tick = scene->addSimpleText(
        "#" + QString::number(events.at(i)["seq"].toInteger()));
    tick->setPos(left + step * i, -24);
    tick->setBrush(QColor("#586f87"));
  }
  int active = 0;
  double start = 0;
  auto finish = [&](double x) {
    if (active && lanes.contains(active))
      scene->addRect(start, lanes[active] + 4, qMax(2., x - start), 12,
                     Qt::NoPen, QColor("#377bc5"));
    active = 0;
  };
  int index = 0;
  for (const auto &e : events) {
    int id = e["pid"].toInt();
    QString kind = e["kind"].toString();
    double x = left + step * index++;
    if (kind == "gap") {
      finish(x);
      scene->addLine(x, 0, x, 24 * visible.size(),
                     QPen(QColor("#ba6150"), 1, Qt::DashLine));
      continue;
    }
    if (!id)
      continue;
    if (kind == "scheduled" || (kind == "statement" && active != id)) {
      finish(x);
      active = id;
      start = x;
    }
    if (kind == "ended" && id == active)
      finish(x);
    if (!visible.contains(id))
      continue;
    if (!lanes.contains(id)) {
      int y = lanes.size() * 24;
      lanes.insert(id, y);
      QString title = e["process"].toString() + " #" + QString::number(id);
      auto label = scene->addSimpleText(
          QFontMetrics(QApplication::font())
              .elidedText(title, Qt::ElideMiddle, left - 10));
      label->setToolTip(title);
      label->setPos(0, y);
      label->setBrush(QColor("#253c57"));
      scene->addLine(left, y + 10, left + width, y + 10,
                     QPen(QColor("#cdd8e6")));
    }
    if (kind == "created" || kind == "ended" || kind == "pause") {
      auto color = kind == "created" ? "#138560"
                   : kind == "ended" ? "#ca4949"
                                     : "#bd7800";
      auto dot = scene->addEllipse(x - 4, lanes[id] + 6, 8, 8, Qt::NoPen,
                                   QColor(color));
      dot->setZValue(2);
      dot->setToolTip(historyLabel(kind) + " • #" +
                      QString::number(e["seq"].toInteger()));
    }
  }
  finish(left + width);
  scene->setSceneRect(scene->itemsBoundingRect().adjusted(-6, -5, 6, 5));
}
} // namespace

void BennuPanel::historyDialog() {
  if (session.metadata.isEmpty()) {
    message(loc("No debug session."));
    return;
  }
  auto dialog = new QDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(loc("Execution history") + " • " + session.program);
  auto layout = new QVBoxLayout(dialog);
  auto top = new QHBoxLayout;
  layout->addLayout(top);
  auto filter = new QLineEdit;
  filter->setPlaceholderText(loc("Find"));
  auto pid = new QComboBox;
  pid->addItem(loc("All processes"), 0);
  auto save = new QPushButton(loc("Export session"));
  connect(save, &QPushButton::clicked, this, &BennuPanel::exportSession);
  top->addWidget(filter, 1);
  top->addWidget(pid);
  auto replayButton = new QPushButton(loc("Replay session"));
  connect(replayButton, &QPushButton::clicked, dialog, [this, dialog] {
    dialog->accept();
    symbolCommand("Replay session");
  });
  top->addWidget(replayButton);
  top->addWidget(save);
  auto tabsView = new QTabWidget;
  layout->addWidget(tabsView, 1);
  auto tree = [&](QString title, QStringList columns) {
    auto view = new QTreeWidget;
    view->setObjectName(title);
    view->setRootIsDecorated(false);
    view->setAlternatingRowColors(true);
    view->setUniformRowHeights(true);
    view->setHeaderLabels(columns);
    view->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    view->header()->setMaximumSectionSize(420);
    connect(view, &QTreeWidget::itemActivated, dialog,
            [this, dialog](QTreeWidgetItem *row, int) {
              auto line = row->data(1, Qt::UserRole).toInt();
              if (!line)
                return;
              auto path = row->data(0, Qt::UserRole).toString();
              dialog->accept();
              debugLocation(path, line);
            });
    return view;
  };
  QStringList columns = {"#", "ms", loc("Process"), loc("File")};
  auto history = tree("Execution history",
                      columns + QStringList{loc("Event"), loc("Details")});
  auto changes =
      tree("Variable changes",
           columns + QStringList{loc("Variable"), loc("Before"), loc("After")});
  auto timeline = tree("Process timeline",
                       columns + QStringList{loc("Event"), loc("Details")});
  tabsView->addTab(history, loc("Execution history"));
  tabsView->addTab(changes, loc("Variable changes"));
  auto split = new QSplitter(Qt::Vertical);
  auto scene = new QGraphicsScene(dialog);
  auto chart = new QGraphicsView(scene);
  chart->setBackgroundBrush(QColor("#f6f9fd"));
  chart->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  chart->setDragMode(QGraphicsView::ScrollHandDrag);
  split->addWidget(chart);
  split->addWidget(timeline);
  split->setSizes({150, 270});
  tabsView->addTab(split, loc("Process timeline"));
  auto summary = new QLabel;
  layout->addWidget(summary);
  QSet<int> known;
  for (const auto &e : session.events) {
    int id = e["pid"].toInt();
    if (id && !known.contains(id)) {
      known.insert(id);
      pid->addItem(e["process"].toString() + " #" + QString::number(id), id);
    }
  }
  auto refresh = [=] {
    for (auto view : {history, changes, timeline})
      view->clear();
    QSet<int> visible;
    int shown = 0;
    for (const auto &e : session.events) {
      auto kind = e["kind"].toString();
      int id = e["pid"].toInt();
      QString process =
          id ? e["process"].toString() + " #" + QString::number(id) : QString();
      if (pid->currentIndex() && pid->currentData().toInt() != id)
        continue;
      QString file = e["file"].toString();
      int line = e["line"].toInt();
      QString detail = e["detail"].toString();
      auto label = historyLabel(kind);
      if (kind == "exit")
        label = label.arg(e["code"].toInt());
      if (kind == "state")
        detail = processStatus(e["before"].toString()) + " → " +
                 processStatus(e["after"].toString());
      if (e["parentPid"].toInt())
        detail = "↑ #" + QString::number(e["parentPid"].toInt());
      bool change = Bennu::Replay::delta(kind);
      if (change)
        detail = e["variable"].toString() + "   " + e["before"].toString() +
                 " → " + e["after"].toString();
      if (!(process + " " + file + " " + label + " " + detail)
               .contains(filter->text(), Qt::CaseInsensitive))
        continue;
      ++shown;
      if (id)
        visible.insert(id);
      QStringList base = {QString::number(e["seq"].toInteger()),
                          QString::number(e["ms"].toInteger()), process,
                          line ? QFileInfo(file).fileName() + ":" +
                                     QString::number(line)
                               : QString()};
      auto insert = [&](QTreeWidget *view, QStringList fields) {
        auto item = new QTreeWidgetItem(view, base + fields);
        item->setData(0, Qt::UserRole, file);
        item->setData(1, Qt::UserRole, line);
        item->setToolTip(3, file);
        item->setToolTip(item->columnCount() - 1, detail);
      };
      insert(history, {label, detail});
      if (change)
        insert(changes, {e["variable"].toString(), e["before"].toString(),
                         e["after"].toString()});
      if (kind == "created" || kind == "observed" || kind == "ended" ||
          kind == "scheduled" || kind == "state" || kind == "pause" ||
          kind == "gap")
        insert(timeline, {label, detail});
    }
    drawTimeline(scene, session.events, visible);
    auto text = QString("%1 / %2").arg(shown).arg(session.sequence);
    if (session.metadata["traceGaps"].toInt() ||
        session.sequence > session.events.size())
      text += " • " + loc("Trace gap");
    if (session.metadata["variableLimitReached"].toBool())
      text += " • " + loc("Variable limit");
    summary->setText(text);
  };
  refresh();
  connect(filter, &QLineEdit::textChanged, dialog, refresh);
  connect(pid, &QComboBox::currentIndexChanged, dialog, refresh);
  dialog->resize(880, 500);
  dialog->open();
}
