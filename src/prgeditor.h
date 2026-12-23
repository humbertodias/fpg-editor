#pragma once
#include <QtWidgets>

struct SourceFormat {
  enum Encoding { UTF8, CP850, Latin1, Latin9 };
  Encoding encoding = UTF8;
  QByteArray ending = "\n";
  bool bom = false;
  bool decode(QByteArray bytes, QString &text, int requested = -1);
  bool encode(QString text, QByteArray &bytes) const;
};
class PrgPage final : public QPlainTextEdit, public SourceFormat {
public:
  explicit PrgPage(QWidget *parent = nullptr);
  QString filename, path;
  std::function<QStringList()> contextWords;
  std::function<void()> goToDefinition;
  static bool reserved(const QString &name);
  bool loadBytes(QByteArray bytes, int requested = -1);
  bool serialize(QByteArray &bytes) const;
  bool findText(const QString &text, QTextDocument::FindFlags flags);
  int replaceAll(const QString &text, const QString &replacement,
                 QTextDocument::FindFlags flags);
  bool replaceOne(const QString &text, const QString &replacement,
                  QTextDocument::FindFlags flags);
  void toggleComment();
  void complete();
  struct Breakpoint {
    QTextCursor cursor;
    QString condition, process, logMessage;
    bool enabled = true;
    int first = 1, interval = 1;
    QJsonValue encode() const;
    static Breakpoint decode(QJsonValue);
  };
  QList<Breakpoint> breakpoints;
  std::function<void()> pointsChanged, editCondition;
  void updatePoints();
  void toggleBreakpoint(QTextCursor);
  void paintNumbers(QPaintEvent *event);
  QString lineEnding() const;

protected:
  void resizeEvent(QResizeEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;

private:
  QWidget *gutter;
  QCompleter *suggestions;
  QStringListModel *model;
  int gutterWidth() const;
  void updateMargin();
};
void showPrgEditor(QWidget *parent, const QString &name = {},
                   const QByteArray &data = {});

QDialog *openIde(const QStringList &paths = {});
