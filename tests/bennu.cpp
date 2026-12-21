#include "bennupanel.h"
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
  QApplication app(argc, argv);
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QTemporaryDir project;
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                     project.path());
  QWidget parent;
  auto tabs = new QTabWidget(&parent);
  auto page = new PrgPage;
  page->filename = "my demo.prg";
  page->path = project.filePath(page->filename);
  tabs->addTab(page, page->filename);
  auto panel = new BennuPanel(tabs, &parent);
  auto console = panel->findChild<QPlainTextEdit *>("console");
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

  if (QFileInfo::exists(app.applicationDirPath() +
                        "/../build-tools/bennu-debug/bgdi-debug")) {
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
    CHECK(command("Debug / Continue") && pause(11));
    auto result = vars->findItems("RESULT", Qt::MatchExactly).value(0);
    CHECK(result && result->text(1) == "42");
    CHECK(command("Debug / Continue"));
    CHECK(QTest::qWaitFor([&] { return !panel->busy(); }, 5000));
    CHECK(command("Debug / Continue") && pause(14));
    panel->stop();
    CHECK(!panel->busy() && stack->parentWidget()->isHidden());
  }
}
