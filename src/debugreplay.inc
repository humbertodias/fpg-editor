void BennuPanel::liveReverse(char mode) {
  if (paused && faulted && mode == 'b') {
    // The faulting instruction cannot resume. Rebuild the most recent
    // recorded pause in isolation, preserving its watchpoints.
    for (qsizetype i = session.events.size(); i-- > 0;) {
      if (!session.events.at(i).contains("vm"))
        continue;
      auto vm = Bennu::DebugDelta::at(session.events, i);
      if (compatible(vm))
        return rebuildVm(vm);
    }
    message(loc("Reverse unavailable"));
    return;
  }
  if (paused && mode == 'j' && compatible(pinned) &&
      (!pinned["bundle"].toString().isEmpty() || !canRestore ||
       pinned.value("points").toString() != machine.points.join(";")))
    return rebuildVm(pinned);
  if (paused && mode == 'b' && reverseDepth < 2 && machine.step > 1) {
    // Prefer a matching pause image. Uninterrupted execution may have
    // no recording at the preceding statement.
    for (auto it = session.events.crbegin(); it != session.events.crend();
         ++it) {
      auto vm = it->value("vm").toObject();
      if (vm["step"].toInt() == machine.step - 1 &&
          vm["path"] == machine.previous && vm["clock"] == machine.buildClock &&
          vm["program"] == programId) {
        vm = Bennu::DebugDelta::at(session.events,
                                   session.events.crend() - it - 1);
        if (compatible(vm) &&
            machine.readings.startsWith(vm["readings"].toString()))
          return rebuildVm(vm, true);
      }
    }
    return rebuildVm({{"step", machine.step - 1},
                      {"path", machine.previous},
                      {"program", programId}},
                     true);
  }
  if (!paused || (mode == 'b' && reverseDepth < 2) ||
      (mode == 'j' && !canRestore) || (!reverseDepth && mode != 'k')) {
    message(loc("Reverse unavailable"));
    return;
  }
  sendDebug(QByteArray(1, mode) + "\n");
}

void BennuPanel::importSession() {
  QFileDialog::getOpenFileContent(
      "Debug session (*.json)",
      [guard = QPointer<BennuPanel>(this)](QString name, QByteArray bytes) {
        if (!guard || name.isEmpty())
          return;
        Bennu::Replay data;
        if (!data.load(bytes)) {
          guard->message(loc("Invalid debug session."));
          return;
        }
        guard->replayDialog(std::move(data));
      },
      parentWidget());
}

void BennuPanel::replayDialog(Bennu::Replay recording) {
  auto dialog = new QDialog(parentWidget());
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setObjectName("Replay");
  dialog->setWindowTitle(loc("Replay session") + " — " +
                         recording.program.left(100));
  auto layout = new QVBoxLayout(dialog);
  auto controls = new QHBoxLayout;
  layout->addLayout(controls);
  auto restore = new QPushButton(loc("Restore VM"));
  restore->setObjectName("Restore VM");
  layout->addWidget(restore);
  auto previous = new QPushButton(loc("Previous"));
  auto next = new QPushButton(loc("Next"));
  auto play = new QPushButton(loc("Play"));
  play->setObjectName("Replay play");
  auto backwards = new QCheckBox(loc("Reverse"));
  backwards->setObjectName("Replay reverse");
  auto snapshots = new QComboBox;
  snapshots->setObjectName("Snapshot selector");
  snapshots->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  snapshots->addItem(loc("Snapshot"));
  for (auto button : {previous, play, next})
    controls->addWidget(button);
  controls->addWidget(backwards);
  controls->addWidget(snapshots, 1);
  auto slider = new QSlider(Qt::Horizontal);
  layout->addWidget(slider);
  auto details = new QPlainTextEdit;
  details->setReadOnly(true);
  details->setMaximumHeight(110);
  layout->addWidget(details);
  auto compare = new QHBoxLayout;
  layout->addLayout(compare);
  auto from = new QSpinBox;
  auto to = new QSpinBox;
  from->setObjectName("Compare from");
  to->setObjectName("Compare to");
  int first = recording.events.first()["seq"].toInt();
  int last = recording.events.last()["seq"].toInt();
  slider->setRange(first, last);
  for (auto box : {from, to}) {
    box->setRange(first, last);
    box->setPrefix("#");
  }
  auto pin = new QPushButton(loc("Set baseline"));
  auto only = new QCheckBox(loc("Changes only"));
  auto filter = new QLineEdit;
  filter->setPlaceholderText(loc("Find"));
  compare->addWidget(pin);
  compare->addWidget(from);
  compare->addWidget(new QLabel("→"));
  compare->addWidget(to);
  compare->addWidget(only);
  compare->addWidget(filter);
  auto tree = new QTreeWidget;
  tree->setObjectName("Replay variables");
  tree->setRootIsDecorated(false);
  tree->setUniformRowHeights(true);
  tree->header()->setSectionResizeMode(QHeaderView::Stretch);
  layout->addWidget(tree, 1);
  for (const auto &e : std::as_const(recording.events)) {
    auto k = e["kind"].toString();
    if (k != "pause" && k != "snapshot" && k != "reverse")
      continue;
    int seq = e["seq"].toInt();
    if (snapshots->count() == 1)
      from->setValue(seq);
    snapshots->addItem(QString("#%1 %2 · %3")
                           .arg(seq)
                           .arg(historyLabel(k))
                           .arg(e["line"].toInt()),
                       seq);
  }
  to->setValue(last);
  auto refresh = [=] {
    int a = from->value(), b = to->value();
    slider->setValue(b);
    snapshots->setCurrentIndex(qMax(0, snapshots->findData(b)));
    auto vm = recording.events.at(b - first)["vm"].toObject();
    restore->setVisible(!vm.isEmpty());
    restore->setEnabled(compatible(vm));
    restore->setToolTip(
        loc("Pause the same program to restore this snapshot."));
    previous->setEnabled(b > first);
    next->setEnabled(b < last);
    const auto &e = recording.events.at(b - first);
    QStringList lines{
        QString("#%1 · %2 ms · %3 · %4 [%5] · %6:%7")
            .arg(b)
            .arg(e["ms"].toInteger())
            .arg(historyLabel(e["kind"].toString()), e["process"].toString())
            .arg(e["pid"].toInt())
            .arg(e["file"].toString())
            .arg(e["line"].toInt())};
    if (e["kind"] == "exit")
      lines[0] = historyLabel("exit").arg(e["code"].toInt());
    if (Bennu::Replay::delta(e["kind"].toString()))
      lines << Bennu::Replay::key(e["ownerPid"].toInt(),
                                  e["variable"].toString()) +
                   " · " + e["before"].toString() + " → " +
                   e["after"].toString();
    if (e["partial"].toBool())
      lines << loc("Variable limit");
    if (!e["detail"].toString().isEmpty())
      lines << e["detail"].toString();
    for (auto field : {"processes", "stack", "watches"}) {
      QStringList names;
      for (auto item : e[field].toArray()) {
        auto obj = item.toObject();
        names << (obj.contains("expression")
                      ? obj["expression"].toString() + " = " +
                            obj["value"].toVariant().toString()
                      : obj["name"].toString() + " #" +
                            QString::number(obj["pid"].toInt()));
      }
      if (!names.isEmpty())
        lines << loc(QString(field) == "stack"       ? "Call stack"
                     : QString(field) == "processes" ? "Active processes"
                                                     : "Watches") +
                     " · " + names.join(", ");
    }
    details->setPlainText(lines.join("\n"));
    auto before = recording.stateAt(a - first);
    auto after = recording.stateAt(b - first);
    auto keys = before.keys();
    for (auto it = after.cbegin(); it != after.cend(); ++it)
      if (!before.contains(it.key()))
        keys << it.key();
    tree->clear();
    tree->setHeaderLabels({loc("Variable"),
                           loc("Before") + " #" + QString::number(a),
                           loc("After") + " #" + QString::number(b)});
    auto bold = tree->font();
    bold.setBold(true);
    for (auto key : keys) {
      bool changed = !before.contains(key) || !after.contains(key) ||
                     before.value(key) != after.value(key);
      if ((only->isChecked() && !changed) ||
          !key.contains(filter->text(), Qt::CaseInsensitive))
        continue;
      auto row = new QTreeWidgetItem(
          tree, {key, before.value(key, "—"), after.value(key, "—")});
      if (changed)
        row->setFont(2, bold);
    }
  };
  connect(from, &QSpinBox::valueChanged, dialog, refresh);
  connect(to, &QSpinBox::valueChanged, dialog, refresh);
  connect(slider, &QSlider::valueChanged, to, &QSpinBox::setValue);
  connect(filter, &QLineEdit::textChanged, dialog, refresh);
  connect(only, &QCheckBox::toggled, dialog, refresh);
  connect(pin, &QPushButton::clicked, dialog,
          [=] { from->setValue(to->value()); });
  connect(snapshots, &QComboBox::activated, dialog, [=](int i) {
    if (i)
      to->setValue(snapshots->itemData(i).toInt());
  });
  connect(previous, &QPushButton::clicked, to, &QSpinBox::stepDown);
  connect(next, &QPushButton::clicked, to, &QSpinBox::stepUp);
  auto timer = new QTimer(dialog);
  connect(play, &QPushButton::clicked, dialog, [=] {
    if (timer->isActive()) {
      timer->stop();
      play->setText(loc("Play"));
      return;
    }
    if (to->value() == (backwards->isChecked() ? first : last))
      to->setValue(backwards->isChecked() ? last : first);
    timer->start(300);
    play->setText(loc("Pause"));
  });
  connect(timer, &QTimer::timeout, dialog, [=] {
    if (backwards->isChecked())
      to->stepDown();
    else
      to->stepUp();
    if (to->value() == (backwards->isChecked() ? first : last)) {
      timer->stop();
      play->setText(loc("Play"));
    }
  });
  connect(restore, &QPushButton::clicked, dialog, [=] {
    auto vm = Bennu::DebugDelta::at(recording.events, to->value() - first);
    if (!compatible(vm))
      return;
    dialog->accept();
    rebuildVm(vm);
  });
  refresh();
  dialog->resize(800, 520);
  dialog->open();
}
