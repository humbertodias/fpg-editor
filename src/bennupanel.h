#pragma once
#include "prgeditor.h"

class BennuPanel final : public QWidget {
public:
  BennuPanel(QTabWidget *tabs, QWidget *parent);
  ~BennuPanel() override;
  void start(bool run);
  void stop();
  bool busy() const { return active; }
  void log(QString text);
  void compiled(QByteArray result);
  void finish(int code);
  void jump(QString text);

#ifdef Q_OS_WASM
  std::function<void(QString, QByteArray)> openSource;
  void projectDialog();
  bool importFolder(QString, QStringList, QString);
  void saveProject(bool download = false, QString asset = {},
                   QByteArray data = {});
  void readSource(const char *, int);

private:
  void library();
  void newItem(QDialog *, QString, bool);
  void detachProject();
  QStringList paths;
  static bool isSource(const QString &path);
  void requestSource(QString path, QString diagnostic = {});
  QString root, entry, pendingPath, pendingDiagnostic;
#else
private:
#endif
  QTabWidget *tabs;
  QPointer<PrgPage> source;
  QPlainTextEdit *console;
  QPushButton *compile, *run, *cancel, *save, *tools;
  QByteArray dcb;
  QString filename;
  bool runRequested = false, active = false, running = false, firstError = true;
  void controls(bool busy);
#ifndef Q_OS_WASM
  std::unique_ptr<QTemporaryDir> temp;
  QProcess process;
  QByteArray pending;
  QString folder, compiler, interpreter;
  void drain(bool flush);
  void configure();
  void launch(bool execute);
#endif
};
