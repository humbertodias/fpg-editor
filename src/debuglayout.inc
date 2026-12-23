// Shared navigation and layout preferences for the three debugger views.
namespace {
const QString debugLayoutKey = "debug/layout-v1";
}

bool BennuPanel::eventFilter(QObject *object, QEvent *event) {
  if ((object == profiler || object == visual) &&
      event->type() == QEvent::Hide) {
    auto dialog = static_cast<QDialog *>(object);
    auto prefs = readDebugSettings(debugLayoutKey);
    prefs[dialog->objectName()] =
        QString::fromLatin1(dialog->saveGeometry().toBase64());
    writeDebugSettings(debugLayoutKey, prefs);
  }
  return QWidget::eventFilter(object, event);
}

void BennuPanel::showDebugTool(QDialog *dialog, QString pid) {
  const bool opening = !dialog->isVisible();
  dialog->show();
  if (opening) {
    auto encoded = readDebugSettings(debugLayoutKey)
                       .value(dialog->objectName())
                       .toString();
    if (!encoded.isEmpty())
      dialog->restoreGeometry(QByteArray::fromBase64(encoded.toLatin1()));
  }
  dialog->raise();
  dialog->activateWindow();
  if (pid.isEmpty())
    return;
  if (dialog == visual)
    visual->showSprites();
  else
    profiler->refreshTable();
  auto table = dialog->findChild<QTreeWidget *>(
      dialog == visual ? "Sprites" : "Profile costs");
  for (int i = 0; i < table->topLevelItemCount(); ++i) {
    auto item = table->topLevelItem(i);
    if (item->data(0, Qt::UserRole + 1).toString() == pid) {
      table->setCurrentItem(item);
      table->scrollToItem(item, QAbstractItemView::PositionAtCenter);
      table->setFocus();
      return;
    }
  }
  table->setCurrentItem(nullptr);
  message(loc("Process missing from this sample.") + " #" + pid);
}

void BennuPanel::openRoutine(QString name) {
  refreshIndex();
  QList<Bennu::Location> matches;
  for (const auto &file : std::as_const(index.files)) {
    for (const auto &symbol : file.symbols) {
      if (symbol.kind == "program") {
        if (name != "MAIN" || (source && symbol.at.path != key(source)))
          continue;
      } else if ((symbol.kind != "process" && symbol.kind != "function") ||
                 symbol.name.compare(name, Qt::CaseInsensitive) != 0)
        continue;
      matches.append(symbol.at);
    }
  }
  if (matches.isEmpty())
    return message(loc("No unique definition found.") + " " + name);
  visual->hide();
  profiler->hide();
  if (matches.size() > 1)
    return browse("Find references", matches);
  navigate(matches.first());
}

void BennuPanel::setupDebugLayout() {
  const auto prefs = readDebugSettings(debugLayoutKey);
  auto sizes = prefs["panes"].toArray();
  auto defaults = [] { return QList<int>{230, 250, 380}; };
  QList<int> widths;
  for (auto value : sizes)
    if (value.toInt() > 0 && value.toInt() < 65536)
      widths << value.toInt();
  inspector->setSizes(widths.size() == 3 ? widths : defaults());
  connect(inspector, &QSplitter::splitterMoved, this, [this] {
    auto prefs = readDebugSettings(debugLayoutKey);
    QJsonArray widths;
    for (int size : inspector->sizes())
      widths.append(size);
    prefs["panes"] = widths;
    writeDebugSettings(debugLayoutKey, prefs);
  });

  debugBar = new QWidget;
  auto bar = new QHBoxLayout(debugBar);
  bar->setContentsMargins(0, 0, 0, 0);
  bar->setSpacing(3);
  auto tool = [&](QString name) {
    auto button = new QToolButton;
    if (name == "Paused")
      button->setText(loc(name));
    else
      Language::text(button, name);
    button->setObjectName(name);
    bar->addWidget(button);
    return button;
  };
  locationButton = tool("Paused");
  locationButton->setObjectName("Current statement");
  locationButton->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  locationButton->setMinimumWidth(110);
  bar->setStretch(0, 1);
  connect(locationButton, &QToolButton::clicked, this, [this] {
    debugLocation(stopPath, stopLine);
    if (auto page = tabs->currentWidget())
      page->setFocus();
  });
  const QStringList shortcuts{"F5", "F8", "F10", "Shift+F8", "Alt+F8"};
  int index = 0;
  for (auto key :
       {"Continue", "Step into", "Step over", "Step out", "Step back"}) {
    auto button = tool(key);
    auto tooltip = [button, key, shortcut = shortcuts.at(index++)] {
      button->setToolTip(loc(key) + " (" + shortcut + ")");
    };
    tooltip();
    Language::onChange(button, tooltip);
    connect(button, &QToolButton::clicked, this, [this, button] {
      auto cmd = button->objectName();
      symbolCommand(cmd == "Continue" ? "Debug / Continue" : cmd);
    });
  }
  auto views = tool("Code tools");
  views->setObjectName("Debug views");
  auto menu = new QMenu(views);
  views->setPopupMode(QToolButton::InstantPopup);
  views->setMenu(menu);
  for (QString key : {"Profiler", "Visual debugger", "Watches", "Breakpoints",
                      "Execution history", "Snapshot", "Restore snapshot"})
    Language::text(menu->addAction(QString(), this, [this, key] {
      if (key == "Profiler")
        showDebugTool(profiler, selectedId);
      else if (key == "Visual debugger")
        showDebugTool(visual, selectedId);
      else
        symbolCommand(key);
    }), key);
  menu->addSeparator();
  auto tables = visual->findChild<QTabWidget *>("Visual tables");
  auto order = profiler->findChild<QComboBox *>("Profile interval");
  auto remember = [this](QString key, int value) {
    auto prefs = readDebugSettings(debugLayoutKey);
    prefs[key] = value;
    writeDebugSettings(debugLayoutKey, prefs);
  };
  tables->setCurrentIndex(
      qBound(0, prefs["table"].toInt(), tables->count() - 1));
  order->setCurrentIndex(
      qBound(0, prefs["interval"].toInt(), order->count() - 1));
  connect(tables, &QTabWidget::currentChanged, this,
          [remember](int i) { remember("table", i); });
  connect(order, &QComboBox::currentIndexChanged, this,
          [remember](int i) { remember("interval", i); });
  auto reset = menu->addAction(loc("Reset debugger layout"), this,
                  [this, tables, order, defaults] {
                    visual->hide();
                    profiler->hide();
                    inspector->setSizes(defaults());
                    tables->setCurrentIndex(0);
                    order->setCurrentIndex(0);
                    visual->resize(800, 520);
                    profiler->resize(860, 500);
                    writeDebugSettings(debugLayoutKey, {});
                  });
  Language::text(reset, "Reset debugger layout");
  layout()->addWidget(debugBar);
  faultHint = new QLabel(loc("Step back") + " (Alt+F8)  •  " +
                         loc("Restore a snapshot or stop the program."));
  Language::onChange(faultHint, [this] {
    faultHint->setText(loc("Step back") + " (Alt+F8)  •  " +
                       loc("Restore a snapshot or stop the program."));
  });
  faultHint->setObjectName("Fault recovery");
  faultHint->setWordWrap(true);
  bar->addWidget(faultHint, 2);
  faultHint->hide();
  debugBar->hide();

  auto links = [this](QDialog *owner, QTreeWidget *tree, QToolButton *button,
                      QDialog *other) {
    owner->installEventFilter(this);
    auto menu = new QMenu(button);
    Language::text(button, "Code tools");
    button->setPopupMode(QToolButton::InstantPopup);
    button->setMenu(menu);
    auto go = menu->addAction(loc("Go to definition"));
    Language::text(go, "Go to definition");
    auto follow = Language::text(menu->addAction(QString()), other->objectName());
    auto update = [=] {
      auto item = tree->currentItem();
      go->setEnabled(item &&
                     !item->data(0, Qt::UserRole + 2).toString().isEmpty());
      follow->setEnabled(item &&
                         !item->data(0, Qt::UserRole + 1).toString().isEmpty());
    };
    connect(menu, &QMenu::aboutToShow, this, update);
    connect(go, &QAction::triggered, this, [this, tree] {
      if (auto item = tree->currentItem())
        openRoutine(item->data(0, Qt::UserRole + 2).toString());
    });
    connect(tree, &QTreeWidget::itemActivated, this,
            [this](QTreeWidgetItem *item) {
              auto name = item->data(0, Qt::UserRole + 2).toString();
              if (!name.isEmpty())
                openRoutine(name);
            });
    connect(follow, &QAction::triggered, this, [this, tree, owner, other] {
      auto item = tree->currentItem();
      if (!item)
        return;
      auto pid = item->data(0, Qt::UserRole + 1).toString();
      if (!pid.isEmpty()) {
        owner->hide();
        showDebugTool(other, pid);
      }
    });
  };
  links(profiler, profiler->findChild<QTreeWidget *>("Profile costs"),
        profiler->findChild<QToolButton *>("Profile links"), visual);
  links(visual, visual->findChild<QTreeWidget *>("Sprites"),
        visual->findChild<QToolButton *>("Sprite links"), profiler);
}
