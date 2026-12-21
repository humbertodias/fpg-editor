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

private:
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
