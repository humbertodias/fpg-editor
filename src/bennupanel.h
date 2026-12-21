#pragma once
#include "debugreplay.h"
#include "prgeditor.h"
#include "prgindex.h"

namespace Bennu { class DebugVisual; class DebugProfiler; }
class GameView;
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
#ifdef Q_OS_WASM
  void externalCommand(const QJsonObject &);
  void webPause() { pauseProgram(); }
  void webAdapter(bool replay, const QByteArray &packet);
#endif
  void jump(QString text);
  void attachCode(PrgPage *);
  QMenu *codeMenu(QWidget *);
  void initNavigation(QMenu *code, QMenu *debug);
  QWidget *playerPane();
  std::function<PrgPage *()> mainPage;
  QString projectRoot;
  void cacheSource(QString, QByteArray);
  bool dirtyProjectPath(QString path) const;
  void updateProjectTabs(QString from, QString to);
  void relocatePoints(QString from, QString to);
#ifndef Q_OS_WASM
  bool relocateDesktop(const QStringList &paths, const QString &entry,
                       const QString &from, const QString &to);
#endif

private:
  bool debugging = false, paused = false;
  Bennu::DebugVisual *visual;
  Bennu::DebugProfiler *profiler;
  QSplitter *inspector;
  QWidget *debugBar;
  QToolButton *locationButton;
  QLabel *faultHint;

  void setupDebugLayout();
  void showDebugTool(QDialog *, QString pid = {});
  void openRoutine(QString);
  bool eventFilter(QObject *, QEvent *) override;
  QTreeWidget *stack, *processes, *variables;
  Bennu::DebugSession session;
  void historyDialog();
  void exportSession();
  void recordPause(QString kind = "pause");
  void replayDialog(Bennu::Replay recording);
  void importSession();
  void liveReverse(char mode);
  struct Machine {
    int step = 0;
    QString path, previous, buildClock, readings;
    QStringList points;
    QByteArray image, bundle;
    int bundleSize = -1;
    bool complete = false;
    bool read(const QStringList &fields);
    QJsonObject snapshot(QString programId) const;
  } machine;
  struct Trial {
    QJsonObject target;
    Machine state;
    QList<QStringList> lines;
    QString failure;
    QByteArray pending;
    bool seeking = false, backward = false;
  } trial;
  QString programId;
  QJsonObject pinned;
  QTimer trialTimeout;
  bool compatible(const QJsonObject &vm) const;
  void rebuildVm(QJsonObject target, bool backward = false);
  void finishTrial(bool success);
  int reverseDepth = 0;
  bool canRestore = false;
  bool faulted = false;
  QString reverseEvent;
  QJsonObject captured;
  QJsonArray capturedProcesses;
  bool partialSnapshot = false;
  void initDebugger();
  void selectContext(QTreeWidget *, QTreeWidgetItem *);
  void dataBreakpoint(QTreeWidgetItem *);
  void pauseProgram();
  void runToCursor();
  QPointer<PrgPage> destination;
  int destinationLine = 0;
  QString currentId, rootId, selectedId, reason, reasonKey, reasonSuffix;
  void setReason(QString key, QString suffix = {});
  QSet<QString> dataPoints;
  using Point = PrgPage::Breakpoint;
  using PointList = QMap<QString, QMap<int, Point>>;
  static QString pointId(const QString &, int);
  QByteArray armPoints(char);
  bool nextStatement = false;
  PointList pointList() const;
  void changePoint(QString path, int line, const Point *value);
  void managePoints();
  QDialog *editPoint(QString path, int line, Point point,
                     QDialog *manager = nullptr);
  void editCursorPoint();
  QString watchKey() const;
  void loadWatches();
  QString watchProject;
  QJsonObject readDebugSettings(QString) const;
  void writeDebugSettings(QString, QJsonObject);
  QHash<QString, quint64> hits;
  struct Armed {
    QString key;
    Point point;
  };
  QHash<QString, Armed> armed;
  QString processName;
  bool skipPoint(const Armed &);
  QString pointKey(QString) const;
  QJsonObject readPoints(QString) const;
  void writePoints(QString, QJsonObject);
  void savePoints(PrgPage *);
  void trackPoints(PrgPage *);
  void conditionDialog(PrgPage *);
  void watchDialog();
  void updateWatches();
  QStringList watches;
  QSet<QString> expanded;
  void editValue(QTreeWidgetItem *);
  void addValue(QString, QString, QString);
  QHash<QString, QString> values;
  QHash<QString, QTreeWidgetItem *> groups;
  QString stopPath;
  int stopLine = 0;
  bool hit = false;
  void sendDebug(QByteArray);
  void resume(char mode);
  bool debugRecord(const QStringList &);
  void trialRecord(const QStringList &);
#ifndef Q_OS_WASM
  void readAdapter(QProcess *, QByteArray &);
  void startAdapter(QProcess *, QString, QString);
#else
  QObject mainChannel, replayChannel;
  QObject *process = &mainChannel, *candidate = nullptr;
#endif
  QJsonObject dapArguments;
  void adapterPacket(QObject *, const QJsonObject &);
  QString runtimePath(PrgPage *) const;
  void debugLocation(QString, int);
  Bennu::Index index;
  struct Stored {
    QString text;
    SourceFormat format;
  };
  QMap<QString, Stored> stored;
  QMap<QString, QByteArray> rewritten;
  QList<Bennu::Location> trail;
  QString key(PrgPage *) const;
  PrgPage *findPage(QString) const;
  void refreshIndex();
  void navigate(Bennu::Location, bool remember = true);
  void browse(QString mode, QList<Bennu::Location> hits = {});
  void symbolCommand(QString);
  void message(QString);
  bool prepare(const Bennu::Changes &, QMap<QString, QByteArray> &);
  void commit(const Bennu::Changes &, const QMap<QString, QByteArray> &);
  void remap(QString, QString);

public:
#ifdef Q_OS_WASM
  std::function<void(QString, QByteArray)> openSource;
  void projectDialog();
  void openProjectFolder();
  void createProject(const QString &name);
  bool importFolder(QString, QStringList, QString, QJsonObject);
  QWidget *explorer();
  void scheduleSave();
  void track(PrgPage *);
  int restoredEncoding() const {
    return restoring ? restoreState["encoding"].toInt(-1) : -1;
  }
  QLabel *saveStatus = nullptr;
  bool saveProject(bool download = false);
  void readSource(const char *, int);

private:
  QWidget *sidebar = nullptr, *buildRow = nullptr, *projectBar = nullptr;
  QComboBox *mainChoice = nullptr;
  QTreeWidget *treeView = nullptr;
  QLabel *heading = nullptr;
  QTimer autosave;
  QJsonArray reopen;
  QJsonObject restoreState;
  bool restoring = false;
  void nextTab();
  void rebuild();
  void openPath(QString);
  void editPath(QString);
  void applyPath(QString, QString);
  void library(bool folderOnly = false, QString name = {});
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
  GameView *game = nullptr;
  QToolButton *maximizePreview = nullptr;
  QPlainTextEdit *console;
  QPushButton *compile, *run, *cancel, *save, *tools;
  QByteArray dcb;
  QString filename;
  bool runRequested = false, active = false, running = false, firstError = true;
  void controls(bool busy);
#ifndef Q_OS_WASM
  std::unique_ptr<QTemporaryDir> temp, replayDir, candidateDir;
  QProcess *process = nullptr, *candidate = nullptr;
  void bindProcess(QProcess *child);
  QByteArray pending;
  QString folder, compiler, interpreter;
  void drain(bool flush);
  void configure();
  void launch(bool execute);
#endif
};
