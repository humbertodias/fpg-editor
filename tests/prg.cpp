#include "prgeditor.h"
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
  CHECK(color(0, 0) == QColor("#b51f38"));
  CHECK(color(3, 0) == QColor("#687478") && color(3, 7) == color(0, 0));
  CHECK(color(4, 3) == QColor("#264fc4") && color(4, 13) == color(3, 0));
  CHECK(color(5, 0) == QColor("#007264"));
  code.setPlainText("    frame;");
  code.moveCursor(QTextCursor::End);
  QTest::keyClick(&code, Qt::Key_Return);
  CHECK(code.toPlainText() == "    frame;\n    ");
}
