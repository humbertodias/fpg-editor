#include "bennupanel.h"
#include "debugexpression.h"
#include "debugvisual.h"
#include <QtTest>
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << "\n"                       \
                << console->toPlainText().toStdString();                       \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main(int argc, char **argv) {
#ifdef Q_OS_LINUX
  // Have glibc expose uninitialized slots in the child VM at the first pause.
  qputenv("MALLOC_PERTURB_", "85");
#endif
  QApplication app(argc, argv);
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QTemporaryDir project;
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                     project.path());
  const auto tools = qEnvironmentVariable("TEST_BENNU_DIR");
  if (!tools.isEmpty()) {
    qputenv("PATH", QDir::toNativeSeparators(tools).toLocal8Bit() +
                        QDir::listSeparator().toLatin1() + qgetenv("PATH"));
  }
  QWidget parent;
  auto tabs = new QTabWidget(&parent);
  auto page = new PrgPage;
  page->filename = "my demo.prg";
  page->path = project.filePath(page->filename);
  tabs->addTab(page, page->filename);
  auto panel = new BennuPanel(tabs, &parent);
  auto console = panel->findChild<QPlainTextEdit *>("console");
  // Run the snapshot and replay suite with a live preview mapping.
  if (!tools.isEmpty())
    panel->playerPane()->setParent(&parent);
  QHash<QString, QString> snapshot = {{"TEAM[1].SCORES[2]", "40"}, {"I", "1"}};
  CHECK(Bennu::DebugExpression(snapshot, "team[i].scores[1+1] + 2")
            .evaluate()
            .toDouble() == 42);
  CHECK(!Bennu::DebugExpression(snapshot, "i / 0").evaluate().isValid());
  CHECK(Bennu::DebugExpression(snapshot, "i >= 1 && (i + 3) * 2 == 8")
            .evaluate()
            .toBool());
  CHECK(!Bennu::DebugExpression(snapshot, "i = 3").evaluate().isValid());
  CHECK(!Bennu::DebugExpression(snapshot, "team[2].scores[0]")
             .evaluate()
             .isValid());
  Bennu::DebugSession bounded;
  bounded.begin("demo.prg", {});
  for (int i = 0; i < Bennu::DebugSession::capacity + 2; i++)
    bounded.add("statement");
  bounded.add("gap");
  bounded.end("stopped");
  auto json = QJsonDocument::fromJson(bounded.json()).object();
  CHECK(json["droppedEvents"].toInt() == 4 && json["traceGaps"].toInt() == 1);
  CHECK(json["status"] == "stopped" &&
        json["events"].toArray().size() == Bennu::DebugSession::capacity);
  auto start = [&](bool run) {
    panel->start(run);
    return QTest::qWaitFor([&] { return !panel->busy(); }, 10000);
  };
  page->setPlainText("program demo;\nimport \"mod_say\";\nbegin\n "
                     "say(\"PRG_NATIVE_OK\");\nend\n");
  CHECK(start(false));
  CHECK(console->toPlainText().contains("Compilation succeeded.") &&
        !console->toPlainText().contains("PRG_NATIVE_OK"));
  CHECK(start(true));
  CHECK(console->toPlainText().contains("PRG_NATIVE_OK"));
  CHECK(!QFileInfo::exists(page->path));
  page->setPlainText("program demo;\nbegin\nif (;)\nend\n");
  CHECK(start(true));
  CHECK(console->toPlainText().contains("Compilation failed.") &&
        !console->toPlainText().contains("bgdi"));
  CHECK(page->textCursor().blockNumber() == 2);
  page->setPlainText("program demo;\nbegin\n loop frame; end\nend\n");
  panel->start(true);
  CHECK(QTest::qWaitFor([&] { return console->toPlainText().contains("bgdi"); },
                        5000));
  panel->stop();
  CHECK(!panel->busy());
  QTest::qWait(150);
  CHECK(start(false));
  // Code tools share the same commands with the WebAssembly build.
  auto include = new PrgPage;
  include->filename = "tasks.inc";
  include->path = project.filePath(include->filename);
  include->setPlainText("process sample_task() begin end");
  tabs->addTab(include, include->filename);
  page->setPlainText("begin sample_task(); end");
  auto cursor = page->textCursor();
  cursor.setPosition(9);
  page->setTextCursor(cursor);
  auto menu = panel->codeMenu(&parent);
  auto command = [&](const QString &name) {
    for (auto action : menu->actions())
      if (action->text().section('\t', 0, 0) == name) {
        action->trigger();
        return true;
      }
    return false;
  };
  CHECK(command("Go to definition"));
  CHECK(tabs->currentWidget() == include &&
        include->textCursor().selectedText() == "sample_task");
  CHECK(command("Back"));
  CHECK(tabs->currentWidget() == page && page->textCursor().position() == 9);
  CHECK(command("Rename symbol"));
  auto rename = parent.findChild<QInputDialog *>();
  CHECK(rename);
  rename->setTextValue("next_task");
  rename->accept();
  CHECK(include->toPlainText() == "process next_task() begin end");
  CHECK(page->toPlainText() == "begin next_task(); end");
  page->undo();
  CHECK(page->toPlainText() == "begin sample_task(); end");

  if (!tools.isEmpty())
    CHECK(!QStandardPaths::findExecutable("bgdi-debug", {tools}).isEmpty());
  if (!tools.isEmpty() ||
      !QStandardPaths::findExecutable("bgdi-debug").isEmpty() ||
      !QStandardPaths::findExecutable(
           "bgdi-debug",
           {app.applicationDirPath() + "/../build-tools/bennu-debug"})
           .isEmpty()) {
    page->setPlainText(
        "program demo;\nimport \"mod_say\";\n"
        "function int twice(int points)\nbegin\n return points * 2;\nend\n"
        "process show_score(int score)\nprivate int result;\nbegin\n"
        " result = twice(score);\n say(result);\nend\n"
        "begin\n show_score(21);\nend\n");
    page->setTextCursor(QTextCursor(page->document()->findBlockByNumber(10)));
    CHECK(command("Toggle breakpoint"));
    auto stack = panel->findChild<QTreeWidget *>("Call stack");
    auto processes = panel->findChild<QTreeWidget *>("Active processes");
    auto vars = panel->findChild<QTreeWidget *>("Variables");
    auto pause = [&](int line) {
      return QTest::qWaitFor(
          [&] {
            return !stack->parentWidget()->isHidden() &&
                   page->textCursor().blockNumber() == line - 1;
          },
          5000);
    };
    CHECK(command("Debug / Continue") && pause(14));
    CHECK(command("Step into") && pause(10));
    CHECK(command("Step into") && pause(5));
    CHECK(stack->topLevelItemCount() == 3 &&
          processes->topLevelItemCount() == 3);
    CHECK(vars->findItems("POINTS", Qt::MatchExactly).value(0));
    CHECK(command("Visual debugger"));
    auto visual = panel->findChild<QDialog *>("Visual debugger");
    CHECK(visual && visual->isVisible());
    CHECK(visual->findChild<QTreeWidget *>("Sprites"));
    visual->close();
    {
      Bennu::DebugVisual view(nullptr);
      view.show();
      auto sample = [&](int index) {
        view.read({"@dbg", "VBEGIN", "320", "200"});
        view.read({"@dbg", "VPOSE", "4", QString::number(index)});
        if (index == 1)
          view.read({"@dbg", "VSPR", "8", "TARGET", "0", "2", "40", "50",
                     "-1", "1", "1", "20", "20", "0", "0"});
        else
          view.read({"@dbg", "VDELTA"});
        if (index == 3)
          view.read({"@dbg", "VDROP", "8"});
        view.read({"@dbg", "VSPR", "7", "PLAYER", "0", "1",
                   QString::number(index * 20), "50", "0", "1", "1", "20", "20",
                   "0", "0"});
        if (index == 2)
          view.read({"@dbg", "VHIT", "7", "8", "40", "50"});
        view.read({"@dbg", "VEND"});
      };
      for (int i = 1; i <= 4; i++)
        sample(i);
      auto tabs = view.findChild<QTabWidget *>();
      auto contacts = view.findChild<QTreeWidget *>("Contact history");
      tabs->setCurrentWidget(contacts);
      CHECK(contacts->topLevelItemCount() == 1);
      CHECK(contacts->topLevelItem(0)->text(1) == "4+2");
      auto player = view.findChild<QToolButton *>("Replay contacts");
      auto counter = view.findChild<QSpinBox *>("Visual frame");
      auto sprite = view.findChild<QTreeWidget *>("Sprites");
      player->click();
      CHECK(counter->value() == 1);
      sample(5);
      CHECK(QTest::qWaitFor([&] { return counter->value() == 2; }));
      player->click();
      CHECK(sprite->topLevelItem(0)->text(4) == "50");
      CHECK(sprite->topLevelItem(0)->text(3) == "40");
      CHECK(sprite->topLevelItemCount() == 2);
      CHECK(sprite->topLevelItem(1)->text(1) == "TARGET");
      CHECK(counter->maximum() == 4);
      CHECK(contacts->topLevelItem(0)->isSelected());
      auto trails = view.findChild<QCheckBox *>("Trails");
      auto canvas = view.findChild<QLabel *>("Trajectory canvas");
      auto path = canvas->pixmap().toImage();
      trails->click();
      CHECK(!path.isNull() && path != canvas->pixmap().toImage());
      player->click();
      CHECK(QTest::qWaitFor([&] { return counter->value() == 4; }));
      CHECK(contacts->selectedItems().isEmpty());
      CHECK(sprite->topLevelItemCount() == 1);
      view.reset();
      CHECK(contacts->topLevelItemCount() == 0);
      sample(1);
      view.read({"@dbg", "VFAST"});
      view.read({"@dbg", "VPOSE", "4", "2"});
      view.read({"@dbg", "VDELTA"});
      auto curves = view.findChild<QCheckBox *>("Curves");
      CHECK(curves && !curves->isChecked());
      curves->click();
      CHECK(view.options() == "~^*");
      view.read({"@dbg", "VTRANS", "7", "300", "100", "0", "80"});
      view.read({"@dbg", "VSPR", "7", "PLAYER", "0", "1", "100", "50", "0",
                 "81", "1", "100", "20", "0", "0"});
      view.read({"@dbg", "VSOURCE", "ADVANCE"});
      view.read({"@dbg", "VSWEEP", "7", "8", "40", "65", "20", "80"});
      view.read({"@dbg", "VSHAPE", "20", "80", "7", "40", "65", "45000",
                 "150", "100", "28", "53", "52", "77"});
      view.read({"@dbg", "VEND"});
      view.read({"@dbg", "VNATIVE", "42", "ADVANCE", "7", "1000", "2"});
      auto calls = view.findChild<QTreeWidget *>("Native calls");
      CHECK(calls && calls->topLevelItemCount() == 1);
      CHECK(calls->topLevelItem(0)->text(1) == "7");
      tabs->setCurrentIndex(0);
      tabs->setCurrentWidget(contacts);
      CHECK(contacts->topLevelItemCount() == 1);
      CHECK(contacts->topLevelItem(0)->text(7) == "ADVANCE");
      counter->setValue(2);
      auto impact = sprite->topLevelItem(0);
      CHECK(impact->text(3) == "40" && impact->text(4) == "65");
      CHECK(impact->text(7) == "28, 53, 52, 77");
      CHECK(impact->text(9) == "45" && impact->text(10) == "150%");
      counter->setValue(3);
      CHECK(sprite->topLevelItem(0)->text(10) == "300%");
    }
    CHECK(command("Profiler"));
    auto profile = panel->findChild<QDialog *>("Profiler");
    CHECK(profile && profile->isVisible());
    auto costs = profile->findChild<QTreeWidget *>("Profile costs");
    CHECK(costs &&
          QTest::qWaitFor([&] { return costs->topLevelItemCount() >= 3; }));
    auto twice = costs->findItems("TWICE", Qt::MatchExactly).value(0);
    CHECK(twice && twice->text(1) == "Function" && twice->text(2) == "1");
    CHECK(!costs->findItems("SHOW_SCORE #", Qt::MatchStartsWith).isEmpty());
    CHECK(profile->findChild<QWidget *>("Resident memory")
              ->property("reading")
              .toDouble() > 0);
    CHECK(profile->findChild<QWidget *>("CPU")->property("reading").isValid());
    CHECK(profile->findChild<QWidget *>("FPS")->property("reading").isValid());
    CHECK(profile->findChild<QLabel *>("Hotspot")->text().contains(
        costs->topLevelItem(0)->text(0)));
    CHECK(!console->toPlainText().contains("@dbg"));
    costs->itemActivated(twice, 0);
    CHECK(profile->isHidden() && page->textCursor().selectedText() == "twice");
    panel->findChild<QToolButton *>("Current statement")->click();
    CHECK(pause(5));
    CHECK(command("Profiler"));
    auto routine = costs->findItems("SHOW_SCORE #", Qt::MatchStartsWith).first();
    costs->setCurrentItem(routine);
    auto pid = routine->data(0, Qt::UserRole + 1).toString();
    // The console-only program has no renderer. Attach a scene with its
    // live PID to exercise navigation independently of the video driver.
    auto sceneView = static_cast<Bennu::DebugVisual *>(visual);
    sceneView->read({"@dbg", "VBEGIN", "320", "200"});
    sceneView->read({"@dbg", "VSPR", pid, "SHOW_SCORE", "0", "2", "40", "50",
                     "0", "39", "49", "41", "51", "0", "0"});
    sceneView->read({"@dbg", "VEND"});
    auto links = profile->findChild<QToolButton *>("Profile links");
    links->menu()->actions().last()->trigger();
    auto sprites = visual->findChild<QTreeWidget *>("Sprites");
    CHECK(visual->isVisible() && sprites->currentItem() &&
          sprites->currentItem()->text(0) == pid);
    visual->findChild<QToolButton *>("Sprite links")->menu()->actions().last()->trigger();
    CHECK(profile->isVisible() && costs->currentItem() == routine);
    profile->findChild<QComboBox *>("Profile interval")->setCurrentIndex(1);
    profile->close();
    {
      auto split = panel->findChild<QSplitter *>("Debug panes");
      CHECK(split && split->count() == 3);
      parent.resize(960, 500);
      panel->resize(900, 250);
      parent.show();
      panel->show();
      split->refresh();
      split->setSizes({440, 260, 170});
      split->splitterMoved(440, 1);
      auto tables = visual->findChild<QTabWidget *>("Visual tables");
      tables->setCurrentIndex(2);
      QTabWidget otherTabs;
      BennuPanel other(&otherTabs, &parent);
      CHECK(other.findChild<QComboBox *>("Profile interval")->currentIndex() == 1);
      CHECK(other.findChild<QTabWidget *>("Visual tables")->currentIndex() == 2);
      auto restored = other.findChild<QSplitter *>("Debug panes");
      other.resize(900, 280);
      other.show();
      restored->show();
      restored->refresh();
      CHECK(split->sizes().first() > split->sizes().last());
      CHECK(restored->sizes().first() > restored->sizes().last());
      parent.hide();
      panel->findChild<QToolButton *>("Debug views")->menu()->actions().last()->trigger();
      CHECK(tables->currentIndex() == 0);
    }
    stack->itemClicked(stack->topLevelItem(1), 0);
    CHECK(pause(10));
    CHECK(vars->findItems("SCORE", Qt::MatchExactly).value(0));
    CHECK(stack->topLevelItemCount() == 3);
    auto watched = vars->findItems("RESULT", Qt::MatchExactly).value(0);
    CHECK(watched);
    vars->setCurrentItem(watched);
    CHECK(command("Data breakpoint"));
    CHECK(QTest::qWaitFor(
        [&] {
          auto v = vars->findItems("RESULT", Qt::MatchExactly).value(0);
          return v && v->data(1, Qt::UserRole).toBool();
        },
        5000));
    processes->itemClicked(processes->topLevelItem(2), 0);
    CHECK(pause(14));
    CHECK(stack->topLevelItemCount() == 1 &&
          !vars->findItems("SCORE", Qt::MatchExactly).size());
    page->breakpoints.clear();
    CHECK(command("Debug / Continue") && pause(11));
    auto result = vars->findItems("RESULT", Qt::MatchExactly).value(0);
    CHECK(result && result->text(1) == "42");
    CHECK(console->toPlainText().contains("private.RESULT"));
    vars->setCurrentItem(result);
    CHECK(command("Data breakpoint"));
    CHECK(QTest::qWaitFor(
        [&] {
          auto v = vars->findItems("RESULT", Qt::MatchExactly).value(0);
          return v && !v->data(1, Qt::UserRole).toBool();
        },
        5000));
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    CHECK(command("Execution history"));
    auto history = parent.findChild<QTreeWidget *>("Execution history");
    auto changes = parent.findChild<QTreeWidget *>("Variable changes");
    auto timeline = parent.findChild<QTreeWidget *>("Process timeline");
    CHECK(history && changes && timeline);
    CHECK(timeline->findItems("Created", Qt::MatchExactly, 4).size() == 3);
    CHECK(timeline->findItems("Ended", Qt::MatchExactly, 4).size() == 3);
    auto delta =
        changes->findItems("private.RESULT", Qt::MatchExactly, 4).value(0);
    CHECK(delta && delta->text(5) == "0" && delta->text(6) == "42");
    CHECK(delta->text(2).startsWith("SHOW_SCORE") &&
          delta->text(3).endsWith(":10"));
    auto dialog = qobject_cast<QDialog *>(history->window());
    CHECK(dialog &&
          dialog->findChild<QGraphicsView *>()->scene()->items().size() > 3);
    dialog->findChild<QLineEdit *>()->setText("private.RESULT");
    CHECK(changes->topLevelItemCount() == 1);
    changes->itemActivated(changes->topLevelItem(0), 0);
    CHECK(page->textCursor().blockNumber() == 9);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(command("Debug / Continue") && pause(14));
    CHECK(command("Step into") && pause(10));
    CHECK(command("Step over") && pause(11));
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    CHECK(command("Debug / Continue") && pause(14));
    CHECK(command("Step into") && pause(10));
    CHECK(command("Step into") && pause(5));
    CHECK(command("Step out") && pause(11));
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));

    CHECK(command("Debug / Continue") && pause(14));
    page->setTextCursor(QTextCursor(page->document()->findBlockByNumber(10)));
    CHECK(command("Run to cursor") && pause(11));
    CHECK(page->breakpoints.isEmpty());
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    page->breakpoints.clear();
    page->setTextCursor(QTextCursor(page->document()->findBlockByNumber(13)));
    CHECK(command("Run to cursor") && pause(14));
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    page->setTextCursor(QTextCursor(page->document()->findBlockByNumber(4)));
    CHECK(command("Run to cursor") && pause(5));
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    QFile sample(QFINDTESTDATA("../samples/inspect.prg"));
    CHECK(sample.open(QIODevice::ReadOnly));
    page->setPlainText(QString::fromUtf8(sample.readAll()));
    panel->attachCode(page);
    page->setTextCursor(QTextCursor(page->document()->findBlockByNumber(12)));
    auto submit = [&](QString text) {
      for (auto d : parent.findChildren<QInputDialog *>()) {
        if (!d->isHidden()) {
          d->setTextValue(text);
          d->accept();
          return true;
        }
      }
      return false;
    };
    CHECK(command("Breakpoint condition") && submit("rounds == 2"));
    PrgPage reopened;
    reopened.path = page->path;
    reopened.setPlainText(page->toPlainText());
    panel->attachCode(&reopened);
    CHECK(reopened.breakpoints.size() == 1 &&
          reopened.breakpoints.first().condition == "rounds == 2");
    QString watch = "team[1].scores[2] + rounds";
    CHECK(command("Watches") && submit(watch));
    CHECK(command("Debug / Continue") && pause(11));
    CHECK(command("Debug / Continue") && pause(13));
    CHECK(vars->topLevelItem(0)->text(1) == "12");
    auto leaves = vars->findItems("[2]", Qt::MatchExactly | Qt::MatchRecursive);
    leaves.removeIf([](auto item) {
      return !item->data(0, Qt::UserRole).toString().startsWith("TEAM[");
    });
    CHECK(leaves.size() == 2);
    vars->itemDoubleClicked(leaves.last(), 1);
    CHECK(submit("40"));
    CHECK(QTest::qWaitFor(
        [&] {
          return vars->topLevelItemCount() &&
                 vars->topLevelItem(0)->text(1) == "42";
        },
        5000));
    CHECK(vars->topLevelItem(0)->text(1) == "42");
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    CHECK(console->toPlainText().contains("42"));
    CHECK(command("Execution history"));
    auto edits = parent.findChild<QTreeWidget *>("Variable changes");
    CHECK(edits);
    auto changed =
        edits->findItems("global.TEAM[1].SCORES[2]", Qt::MatchExactly, 4);
    CHECK(changed.size() == 2 && changed.last()->text(5) == "10" &&
          changed.last()->text(6) == "40");
    edits->window()->close();
    auto openWatch = [&]() -> QInputDialog * {
      if (!command("Watches"))
        return nullptr;
      for (auto d : parent.findChildren<QInputDialog *>())
        if (!d->isHidden())
          return d;
      return nullptr;
    };
    auto originalPath = page->path;
    QTemporaryDir secondProject;
    page->path = secondProject.filePath(page->filename);
    auto other = openWatch();
    CHECK(other && other->textValue().isEmpty());
    CHECK(submit("other_score"));
    page->path = originalPath;
    auto restored = openWatch();
    CHECK(restored && restored->textValue() == watch);
    restored->reject();

    page->setTextCursor(QTextCursor(page->document()->findBlockByNumber(12)));
    CHECK(command("Edit breakpoint"));
    auto filter = parent.findChild<QLineEdit *>("Process filter");
    CHECK(filter);
    auto editor = qobject_cast<QDialog *>(filter->parentWidget());
    CHECK(editor);
    filter->setText("player, main");
    editor->findChild<QLineEdit *>("Breakpoint condition")
        ->setText("rounds >= 0");
    editor->findChild<QLineEdit *>("Log message")
        ->setText("trace {$process} #{$pid} hit={$hit} "
                  "total={team[1].scores[2]+rounds}");
    editor->findChild<QSpinBox *>("Repeat every")->setValue(2);
    editor->accept();
    PrgPage loaded;
    loaded.path = page->path;
    loaded.setPlainText(page->toPlainText());
    panel->attachCode(&loaded);
    CHECK(loaded.breakpoints.size() == 1 &&
          loaded.breakpoints.first().interval == 2);
    auto runThrough = [&] {
      return command("Debug / Continue") && pause(11) &&
             command("Debug / Continue") &&
             QTest::qWaitFor([&] { return !panel->busy(); }, 5000);
    };
    CHECK(runThrough());
    auto output = console->toPlainText();
    CHECK(output.count("trace MAIN #") == 2 &&
          output.contains("hit=1 total=10") &&
          output.contains("hit=3 total=12") && !output.contains("hit=2"));
    CHECK(command("Breakpoints"));
    auto list = parent.findChild<QTreeWidget *>("Breakpoints");
    CHECK(list && list->topLevelItemCount() == 1 &&
          list->topLevelItem(0)->text(2) == "3");
    auto manager = qobject_cast<QDialog *>(list->parentWidget());
    CHECK(manager);
    manager->findChild<QPushButton *>("Reset hits")->click();
    CHECK(list->topLevelItem(0)->text(2) == "0");
    manager->findChild<QPushButton *>("Disable all")->click();
    CHECK(!page->breakpoints.first().enabled);
    manager->findChild<QPushButton *>("Enable all")->click();
    CHECK(page->breakpoints.first().enabled);
    manager->accept();
    auto &rule = page->breakpoints.first();
    rule.process = "unrelated";
    CHECK(runThrough());
    CHECK(!console->toPlainText().contains("trace MAIN"));
    rule.process = "#65536";
    rule.first = 2;
    rule.interval = 0;
    rule.logMessage.clear();
    CHECK(command("Debug / Continue") && pause(11));
    CHECK(command("Debug / Continue") && pause(13));
    CHECK(vars->topLevelItem(0)->text(1) == "11");
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    page->breakpoints.clear();
    Bennu::Replay replay;
    Bennu::DebugSession log;
    log.begin("test.prg", {});
    log.add("statement", {});
    log.add("change", {{"ownerPid", 0},
                       {"variable", "global.X"},
                       {"before", "2"},
                       {"after", "5"}});
    log.add("gap", {});
    CHECK(replay.load(log.json()));
    CHECK(replay.stateAt(0).value("global.X") == "2");
    CHECK(replay.stateAt(1).value("global.X") == "5");
    CHECK(replay.stateAt(2).isEmpty());
    CHECK(!replay.load("{}") &&
          !replay.load(log.json().replace("before", "missing")));
    QFile reverse(QFINDTESTDATA("../samples/reverse.prg"));
    CHECK(reverse.open(QIODevice::ReadOnly));
    page->setPlainText(QString::fromUtf8(reverse.readAll()));
    CHECK(command("Debug / Continue") && pause(7));
    CHECK(command("Step into") && pause(8));
    CHECK(command("Snapshot") && QTest::qWaitFor([&] {
            return vars->headerItem()->text(0) == "Snapshot";
          }));
    CHECK(command("Step into") && pause(9));
    CHECK(command("Step into") && pause(10));
    CHECK(command("Step back") && pause(9));
    CHECK(command("Restore snapshot") && pause(8));
    CHECK(command("Replay session"));
    auto review = parent.findChild<QDialog *>("Replay");
    CHECK(review);
    auto marks = review->findChild<QComboBox *>("Snapshot selector");
    auto baseline = review->findChild<QSpinBox *>("Compare from");
    auto compared = review->findChild<QTreeWidget *>("Replay variables");
    CHECK(marks && baseline && compared && marks->count() >= 8);
    baseline->setValue(marks->itemData(5).toInt());
    auto score = compared->findItems("global.SCORE", Qt::MatchExactly);
    CHECK(score.size() == 1 && score.first()->text(1) == "28" &&
          score.first()->text(2) == "4");
    auto play = review->findChild<QPushButton *>("Replay play");
    auto backward = review->findChild<QCheckBox *>("Replay reverse");
    auto position = review->findChild<QSpinBox *>("Compare to");
    CHECK(play && backward && position);
    position->setValue(position->maximum() - 1);
    play->click();
    CHECK(QTest::qWaitFor(
        [&] { return position->value() == position->maximum(); }));
    backward->click();
    play->click();
    CHECK(QTest::qWaitFor(
        [&] { return position->value() < position->maximum(); }));
    review->reject();
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    CHECK(console->toPlainText().contains("28"));
    QFile vm(QFINDTESTDATA("../samples/vm.prg"));
    CHECK(vm.open(QIODevice::ReadOnly));
    page->setPlainText(QString::fromUtf8(vm.readAll()));
    CHECK(command("Debug / Continue") && pause(23));
    for (int line : {16, 17, 18, 19})
      CHECK(command("Step into") && pause(line));
    auto reading = [&](QString name) {
      auto item = vars->findItems(name, Qt::MatchExactly).value(0);
      return item ? item->text(1) : QString();
    };
    auto tick = reading("TICK"), roll = reading("ROLL");
    CHECK(!tick.isEmpty() && !roll.isEmpty());
    CHECK(command("Step into") && pause(7));
    CHECK(command("Snapshot") && QTest::qWaitFor([&] {
            return vars->headerItem()->text(0) == "Snapshot";
          }));
    CHECK(command("Step into") && pause(20));
    CHECK(processes->topLevelItemCount() == 2);
    CHECK(command("Step back") && pause(7));
    CHECK(processes->topLevelItemCount() == 3 &&
          stack->topLevelItemCount() == 3);
    CHECK(command("Step back") && pause(19));
    CHECK(processes->topLevelItemCount() == 2);
    CHECK(command("Restore snapshot") && pause(7));
    CHECK(stack->topLevelItemCount() == 3);
    CHECK(command("Step into") && pause(20));
    CHECK(reading("TICK") == tick && reading("ROLL") == roll);
    auto restoredResult = vars->findItems("RESULT", Qt::MatchExactly).value(0);
    CHECK(restoredResult && restoredResult->text(1) == "42");
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    // The candidate must read the archived bytes even after the source file
    // disappears. Exercise chunking with a file larger than one input packet.
    QFile asset(project.filePath("checkpoint.txt"));
    CHECK(asset.open(QIODevice::WriteOnly));
    CHECK(asset.write("one\nsecond\n") == 11);
    for (int n = 0; n < 20000; ++n)
      CHECK(asset.write(QByteArray::number(n) + "\n") > 0);
    asset.close();
    page->setPlainText("program embedded;\nimport \"mod_file\";\n"
                       "global int handle; string word_read;\nbegin\n"
                       " handle=fopen(\"checkpoint.txt\",o_read);\n"
                       " word_read=fgets(handle);\n word_read=fgets(handle);\n"
                       " fclose(handle);\n handle=0;\nend\n");
    CHECK(command("Debug / Continue") && pause(5));
    CHECK(command("Step into") && pause(6));
    CHECK(command("Step into") && pause(7));
    CHECK(command("Snapshot") && QTest::qWaitFor([&] {
            return vars->headerItem()->text(0) == "Snapshot";
          }));
    CHECK(command("Step into") && pause(8));
    CHECK(command("Step into") && pause(9));
    CHECK(asset.remove());
    CHECK(command("Restore snapshot") && pause(7));
    CHECK(command("Step into") && pause(8));
    CHECK(reading("WORD_READ").contains("second") && !asset.exists());
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    // Two independent instances yield to the scheduler. Rewind through
    // FRAME to the parent, then verify that the same child runs next.
    page->setPlainText("program frame_test;\nglobal\n int score;\n"
                       "process runner(int n)\nbegin\n score += n;\n frame;\n"
                       " score += n;\n frame;\nend\nbegin\n runner(3);\n"
                       " runner(5);\n frame;\n score++;\n frame;\nend\n");
    CHECK(command("Debug / Continue") && pause(12));
    for (int line : {6, 7, 13, 6, 7, 14, 15, 16, 8})
      CHECK(command("Step into") && pause(line));
    auto child = reading("N");
    CHECK(!child.isEmpty() && processes->topLevelItemCount() == 3);
    CHECK(command("Step back") && pause(16));
    CHECK(reading("N").isEmpty() && reading("SCORE") == "9");
    CHECK(command("Step into") && pause(8));
    CHECK(reading("N") == child);
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    page->setPlainText("program fault_demo;\nglobal int divisor;\nbegin\n"
                       " divisor=0;\n divisor=42/divisor;\nend\n");
    CHECK(command("Debug / Continue") && pause(4));
    auto divisor = vars->findItems("DIVISOR", Qt::MatchExactly).value(0);
    CHECK(divisor);
    vars->setCurrentItem(divisor);
    CHECK(command("Data breakpoint"));
    auto armedDivisor = [&] {
      auto v = vars->findItems("DIVISOR", Qt::MatchExactly).value(0);
      return v && v->data(1, Qt::UserRole).toBool();
    };
    CHECK(QTest::qWaitFor(armedDivisor));
    CHECK(command("Snapshot") && QTest::qWaitFor([&] {
            return vars->headerItem()->text(0) == "Snapshot";
          }));
    CHECK(command("Debug / Continue") && pause(5));
    CHECK(vars->headerItem()->text(0).contains("Division by zero"));
    CHECK(console->toPlainText().contains("my demo.prg:5: error"));
    CHECK(!panel->findChild<QLabel *>("Fault recovery")->isHidden());
    CHECK(command("Restore snapshot") && pause(4));
    CHECK(armedDivisor());
    CHECK(command("Debug / Continue") && pause(5));
    CHECK(command("Step back") && pause(4));
    CHECK(armedDivisor());
    CHECK(command("Debug / Continue") && pause(5));
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    CHECK(console->toPlainText().contains("Exit code: 1"));
    page->setPlainText("program spinning;\nglobal int counter;\nbegin\n loop\n "
                       "counter++;\n end\nend\n");
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !stack->parentWidget()->isHidden(); },
                          5000));
    CHECK(command("Debug / Continue"));
    QTest::qWait(100);
    CHECK(command("Pause"));
    CHECK(QTest::qWaitFor(
        [&] {
          return !stack->parentWidget()->isHidden() &&
                 vars->headerItem()->text(0) == "Pause";
        },
        5000));
    panel->stop();
    CHECK(!panel->busy() && stack->parentWidget()->isHidden());
  }
}
