#include "projectweb.inc"
// Only one PRG dialog can own the modal editor. Ignore callbacks after Stop.
namespace {
QPointer<BennuPanel> currentPanel;
int generation = 0;
} // namespace
extern "C" EMSCRIPTEN_KEEPALIVE void bennuEvent(int job, int type,
                                                const char *data, int size) {
  if (job != generation || !currentPanel || !currentPanel->busy())
    return;
  if (type == 6)
    currentPanel->externalCommand(QJsonDocument::fromJson(QByteArray(data, size)).object());
  if (type == 7)
    currentPanel->log(loc(QByteArray(data, size) == "connected" ?
                          "External debugger connected." : "External debugger disconnected."));
  if (type == 5) currentPanel->webPause();
  if (type == 3 || type == 4)
    currentPanel->webAdapter(type == 4, QByteArray(data, size));
  if (type == 0)
    currentPanel->log(QString::fromUtf8(data, size));
  if (type == 1)
    currentPanel->compiled(QByteArray(data, size));
  if (type == 2)
    currentPanel->finish(size);
}

// Route external actions through the same state transitions as the toolbar.
void BennuPanel::externalCommand(const QJsonObject &args) {
  if (!debugging || !running || !trial.target.isEmpty())
    return;
  const auto action = args["command"].toString();
  // Only evaluate against the selected frame. Never execute client code.
  if (action == "evaluate" && paused) {
    auto result = Bennu::DebugExpression(values, args["expression"].toString()).evaluate();
    if (result.isValid()) {
      auto json = QJsonDocument(QJsonArray{QJsonValue::fromVariant(result)})
                      .toJson(QJsonDocument::Compact);
      EM_ASM({ globalThis.fpgBennu.result = JSON.parse(UTF8ToString($0))[0]; },
             json.constData());
    }
    return;
  }
  if (action == "pause")
    return pauseProgram();
  if (!paused)
    return;
  if (action == "back") {
    if (!faulted && reverseDepth < 2 && machine.step <= 1)
      return;
    liveReverse('b');
    EM_ASM({ globalThis.fpgBennu.result = Boolean($0); }, int(!paused));
    return;
  }
  if (action == "edit" || action == "toggle") {
    const auto scope = args["scope"].toString();
    const auto name = args["name"].toString();
    const auto value = args["value"].toString();
    if (faulted || !values.contains(scope.toUpper() + "." + name) ||
        value.contains('\n') || value.contains('\r') || value.contains(QChar::Null) ||
        value.toUtf8().size() > 250)
      return;
    dapArguments = {{"scope", scope}, {"name", name}, {"value", value}};
    sendDebug(action == "edit" ? "e" : "d");
    EM_ASM({ globalThis.fpgBennu.result = true; });
    return;
  }
  if (action == "process" || action == "frame") {
    dapArguments = {{"id", args["id"].toInt()}};
    return sendDebug(action == "process" ? "i" : "f");
  }
  if (action == "continue") resume('c');
  if (action == "stepIn") resume('s');
  if (action == "next") resume('o');
  if (action == "stepOut") resume('u');
}

// clang-format off
EM_JS(void, webBennuStart, (int job,const char* json), {
 const request=JSON.parse(UTF8ToString(json));
 const task={};
 request.assets=globalThis.bennuFiles || new Map();
 globalThis.fpgBennu=task;
 function emit(type,value){
  if(globalThis.fpgBennu!==task)return;
  if(type===2){_bennuEvent(job,type,0,value);return;}
  const bytes=(type!==1)?new TextEncoder().encode(value):value;
  const ptr=_malloc(bytes.length+1);
  HEAPU8.set(bytes,ptr);
  if(type===6)task.result=undefined;
  _bennuEvent(job,type,ptr,bytes.length);
  _free(ptr);
  if(type===6)return task.result;
 }
 import('./bennu/runner.js').then(function(runtime){
  if(globalThis.fpgBennu===task)task.stop=runtime.launch(request,emit);
 }).catch(function(err){emit(0,String(err));emit(2,-1);});
});
EM_JS(void, webBennuStop, (), {
 const task=globalThis.fpgBennu;
 globalThis.fpgBennu=null;
 if(task&&task.stop)task.stop();
});

// clang-format on
void BennuPanel::start(bool runAfter) {
  if (active)
    return;
  source = dynamic_cast<PrgPage *>(tabs->currentWidget());
  if(entry.isEmpty() && mainChoice && mainChoice->count()){
    for(int i=0;i<tabs->count();++i)
      if(auto p=dynamic_cast<PrgPage*>(tabs->widget(i));p&&p->filename==mainChoice->currentText()){
        source=p;
        break;
      }
  }
  if (!entry.isEmpty() && !saveProject())
    return;
  if (!source && entry.isEmpty())
    return;
  show();
  console->clear();
  firstError = true;
  running = false;
  dcb.clear();
  controls(true);
  const QString main = entry.isEmpty() ? source->filename : entry;
  filename = QFileInfo(main).completeBaseName();
  bool dos = false;
  runRequested = runAfter;
  QJsonObject files;
  for (int i = 0; i < tabs->count(); ++i) {
    auto p = dynamic_cast<PrgPage *>(tabs->widget(i));
    if (!p)
      continue;
    const auto path = entry.isEmpty() ? p->filename : p->path;
    if (path.isEmpty())
      continue;
    if (path == main)
      dos = p->encoding == PrgPage::CP850;
    QByteArray bytes;
    if (!p->serialize(bytes)) {
      log(loc("Cannot save with this encoding. Use UTF-8."));
      finish(-1);
      return;
    }
    if (files.contains(path)) {
      log(loc("Duplicate file name: %1").arg(p->filename));
      finish(-1);
      return;
    }
    files.insert(path, QString::fromLatin1(bytes.toBase64()));
  }
  QJsonObject req{
      {"files", files}, {"source", main}, {"dos", dos}, {"run", runAfter}, {"debug", debugging}};
  currentPanel = this;
  log("$ bgdc.wasm " + main);
  webBennuStart(++generation,
                QJsonDocument(req).toJson(QJsonDocument::Compact).constData());
}
void BennuPanel::stop() {
  if (currentPanel != this || !active)
    return;
  if (game && running)
    game->captureFrame();
  if (debugging && running) dapRequest(process, "disconnect", {{"terminateDebuggee",true}});
  ++generation;
  webBennuStop();
  controls(false);
  log(loc("Stopped."));
}
BennuPanel::~BennuPanel() {
  if (projectOwner == this) {
    ++projectGeneration;
    clearProjectFiles();
    projectOwner = nullptr;
  }
  if (currentPanel == this) {
    ++generation;
    webBennuStop();
    currentPanel = nullptr;
  }
}
