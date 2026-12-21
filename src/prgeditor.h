#pragma once
#include <QtWidgets>

class PrgPage final : public QPlainTextEdit {
public:
  explicit PrgPage(QWidget *parent = nullptr);
  QString filename, path;
  enum Encoding { UTF8, CP850, Latin1, Latin9 };
  Encoding encoding = UTF8;
  bool loadBytes(QByteArray bytes, int requested = -1);
  bool serialize(QByteArray &bytes) const;
  bool findText(const QString &text, QTextDocument::FindFlags flags);
  int replaceAll(const QString &text, const QString &replacement,
                 QTextDocument::FindFlags flags);
  bool replaceOne(const QString &text, const QString &replacement,
                  QTextDocument::FindFlags flags);
  void toggleComment();
  void complete();
  void paintNumbers(QPaintEvent *event);
  QString lineEnding() const;

protected:
  void resizeEvent(QResizeEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;

private:
  QWidget *gutter;
  QCompleter *suggestions;
  QByteArray ending = "\n";
  bool bom = false;
  int gutterWidth() const;
  void updateMargin();
};
void showPrgEditor(QWidget *parent, const QString &name = {},
                   const QByteArray &data = {});
