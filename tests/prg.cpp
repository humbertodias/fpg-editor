#include "prgeditor.h"
#include "prgindex.h"
#include <QtTest>
#include <iostream>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << __LINE__ << " failed: " << #x << '\n';                      \
      return 1;                                                                \
    }                                                                          \
  } while (false)

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  PrgPage code;
  code.resize(760, 480);
  code.show();
  QByteArray output;
  QFile file("samples/FPGsTester.prg");
  CHECK(file.open(QIODevice::ReadOnly));
  auto original = file.readAll();
  CHECK(code.loadBytes(original) && code.serialize(output) &&
        original == output);
  CHECK(code.blockCount() > 35);
  CHECK(code.loadBytes("\xef\xbb\xbf// café\r\nbegin\r\n"));
  CHECK(code.serialize(output) && output == "\xef\xbb\xbf// café\r\nbegin\r\n");
  CHECK(code.lineEnding() == "CRLF");
  for (int enc : {1, 2, 3}) {
    QByteArray raw;
    for (int c = 128; c < 256; ++c)
      raw.append(char(c));
    CHECK(code.loadBytes(raw, enc) && code.serialize(output) && output == raw);
  }
  CHECK(code.loadBytes("caf\x82") && code.encoding == PrgPage::CP850 &&
        code.toPlainText() == "café");
  CHECK(!code.loadBytes(QByteArray("x\0y", 3)));
  code.setPlainText("中");
  CHECK(!code.serialize(output));
  code.setPlainText("Frame frame frames\nframe\n");
  CHECK(code.findText("frame", QTextDocument::FindWholeWords));
  CHECK(code.textCursor().selectedText() == "Frame");
  CHECK(code.findText("frame", QTextDocument::FindBackward |
                                   QTextDocument::FindWholeWords));
  CHECK(code.textCursor().blockNumber() == 1);
  CHECK(code.replaceOne("frame", "wait", QTextDocument::FindCaseSensitively));
  CHECK(code.toPlainText() == "Frame frame frames\nwait\n");
  CHECK(code.replaceAll("frame", "frame2", QTextDocument::FindWholeWords) == 2);
  CHECK(code.toPlainText() == "frame2 frame2 frames\nwait\n");
  code.undo();
  CHECK(code.toPlainText() == "Frame frame frames\nwait\n");
  CHECK(code.replaceAll("frame", "", QTextDocument::FindCaseSensitively) == 2);
  CHECK(code.toPlainText() == "Frame  s\nwait\n");
  CHECK(code.replaceAll("", "x", {}) == 0);
  code.setPlainText("  BEGIN\n  frame;\nend");
  auto c = code.textCursor();
  c.setPosition(0);
  c.setPosition(17, QTextCursor::KeepAnchor);
  code.setTextCursor(c);
  code.toggleComment();
  CHECK(code.toPlainText() == "  //BEGIN\n  //frame;\nend");
  code.toggleComment();
  CHECK(code.toPlainText() == "  BEGIN\n  frame;\nend");
  code.setPlainText("PROGRAM test;\n/* begin\n\nend */ frame;\n\"// begin\" // "
                    "comment\nset_mode(640,480);");
  auto hl = code.document()->findChild<QSyntaxHighlighter *>();
  CHECK(hl);
  hl->rehighlight();
  auto color = [&](int line, int pos) {
    auto block = code.document()->findBlockByNumber(line);
    for (auto part : block.layout()->formats())
      if (part.start <= pos && part.start + part.length > pos)
        return part.format.foreground().color();
    return QColor();
  };
  CHECK(color(0, 0) == QColor("#c59aff"));
  CHECK(color(3, 0) == QColor("#76ba9a") && color(3, 7) == color(0, 0));
  CHECK(color(4, 3) == QColor("#92d8f5") && color(4, 13) == color(3, 0));
  CHECK(color(5, 0) == QColor("#80bdff"));
  code.setPlainText("    frame;");
  code.moveCursor(QTextCursor::End);
  QTest::keyClick(&code, Qt::Key_Return);
  CHECK(code.toPlainText() == "    frame;\n    ");
  Bennu::Index index;
  QString entry = "main.prg", lib = "src/tasks.inc";
  QString source =
      "include \"src/tasks.inc\"\nGLOBAL score=1;\nbegin Show_Score(score); "
      "end\n"
      "// show_score(1);\n/* process hidden() */ say(\"show_score\");";
  QString tasks = "function int twice(int score)\nbegin return score * 2; end\n"
                  "process show_score(int value)\nprivate int total; begin "
                  "total=twice(value); end";
  index.put(entry, source);
  index.put(lib, tasks);
  auto definitions = index.definitions("SHOW_score", {entry, 0});
  CHECK(definitions.size() == 1 && definitions.first().kind == "process");
  CHECK(index.usages(definitions.first()).size() == 2);
  auto local = index.definitions("score", {lib, int(tasks.indexOf("*"))});
  CHECK(local.size() == 1 && local.first().kind == "parameter");
  CHECK(index.usages(local.first()).size() == 2);
  auto global = index.definitions("score", {entry, 0});
  CHECK(global.size() == 1 && index.usages(global.first()).size() == 2);
  auto completions = index.completions({lib, int(tasks.indexOf("return"))});
  CHECK(completions.contains("twice") && completions.contains("score") &&
        !completions.contains("total") && !completions.contains("hidden"));
  index.put("gfx.inc", "load_fpg(\"pic/a.fpg\"); // load_fpg(\"pic/a.fpg\")\n"
                       "say(\"pic/a.fpg\"); load_fpg(\"pic/a.fpg\" + suffix);");
  QStringList files{entry, lib, "pic/a.fpg", "gfx.inc"};
  auto edits = index.relocated(files, entry, "src", "library");
  CHECK(edits.size() == 1 && edits[entry].size() == 1 &&
        edits[entry][0].text == "library/tasks.inc");
  edits = index.relocated(files, entry, "pic/a.fpg", "pic/b.fpg");
  CHECK(edits["gfx.inc"].size() == 1 &&
        edits["gfx.inc"][0].text == "pic/b.fpg");
  index.put(lib, "include \"helpers.inc\"\n");
  files.append("src/helpers.inc");
  edits = index.relocated(files, entry, lib, "scripts/tasks.inc");
  CHECK(edits[lib].size() == 1 && edits[lib][0].text == "../src/helpers.inc");
  CHECK(edits[entry].size() == 1 &&
        edits[entry][0].text == "scripts/tasks.inc");
  index.put(lib, "process changed() begin end");
  CHECK(index.definitions("show_score", {entry, 0}).isEmpty());
  code.contextWords = [] { return QStringList{"project_helper"}; };
  code.setPlainText("project_he");
  code.moveCursor(QTextCursor::End);
  code.complete();
  auto completer = code.findChild<QCompleter *>();
  CHECK(completer && completer->currentCompletion() == "project_helper");
  code.contextWords = [] { return QStringList{"lib/tasks.inc"}; };
  code.setPlainText("include \"lib/ta");
  code.moveCursor(QTextCursor::End);
  code.complete();
  CHECK(completer->completionPrefix() == "lib/ta" &&
        completer->currentCompletion() == "lib/tasks.inc");
  CHECK(completer->completionCount() == 1);
  CHECK(!PrgPage::reserved("myTask") && PrgPage::reserved("WHILE"));
}
