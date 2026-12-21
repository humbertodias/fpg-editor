// Only one PRG dialog can own the modal editor. Ignore callbacks after Stop.
namespace {
QPointer<BennuPanel> currentPanel;
int generation=0;
}
extern "C" EMSCRIPTEN_KEEPALIVE void bennuEvent(int job,int type,const char* data,int size){
 if(job!=generation||!currentPanel||!currentPanel->busy())return;
 if(type==0)currentPanel->log(QString::fromUtf8(data,size));
 if(type==1)currentPanel->compiled(QByteArray(data,size));
 if(type==2)currentPanel->finish(size);
}

EM_JS(void, webBennuStart, (int job,const char* json), {
 const request=JSON.parse(UTF8ToString(json));
 const task={};
 globalThis.fpgBennu=task;
 function emit(type,value){
  if(globalThis.fpgBennu!==task)return;
  if(type===2){_bennuEvent(job,type,0,value);return;}
  const bytes=type===0?new TextEncoder().encode(value):value;
  const ptr=_malloc(bytes.length+1);
  HEAPU8.set(bytes,ptr);
  _bennuEvent(job,type,ptr,bytes.length);
  _free(ptr);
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

void BennuPanel::start(bool runAfter){
 if(active)return;
 source=static_cast<PrgPage*>(tabs->currentWidget());
 if(!source)return;
 show();console->clear();firstError=true;running=false;dcb.clear();controls(true);
 filename=QFileInfo(source->filename).completeBaseName();
 runRequested=runAfter;
 QJsonObject files;
 for(int i=0;i<tabs->count();++i){
  auto p=static_cast<PrgPage*>(tabs->widget(i));
  QByteArray bytes;
  if(!p->serialize(bytes)){log(loc("Cannot save with this encoding. Use UTF-8."));finish(-1);return;}
  if(files.contains(p->filename)){log(loc("Duplicate file name: %1").arg(p->filename));finish(-1);return;}
  files.insert(p->filename,QString::fromLatin1(bytes.toBase64()));
 }
 QJsonObject req{{"files",files},{"source",source->filename},{"dos",source->encoding==PrgPage::CP850},{"run",runAfter}};
 currentPanel=this;
 log("$ bgdc.wasm "+source->filename);
 webBennuStart(++generation,QJsonDocument(req).toJson(QJsonDocument::Compact).constData());
}
void BennuPanel::stop(){
 if(currentPanel!=this||!active)return;
 ++generation;webBennuStop();controls(false);log(loc("Stopped."));
}
BennuPanel::~BennuPanel(){
 if(currentPanel==this){
  ++generation;
  webBennuStop();
  currentPanel=nullptr;
 }
}
