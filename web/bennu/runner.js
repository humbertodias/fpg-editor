export function launch(request, emit) {
  const dirs = new Set(globalThis.bennuDirs);
  const assets = new Map(request.assets);
  for (const [name, text] of Object.entries(request.files)) {
    assets.set(name, new Blob([Uint8Array.from(atob(text), c => c.charCodeAt(0))]));
  }
  const worker = new Worker(new URL('./compiler.js', import.meta.url), {type:'module'});
  function focusedElement() {
    let element=document.activeElement;
    while (element?.shadowRoot?.activeElement) element=element.shadowRoot.activeElement;
    return element;
  }
  let editor=focusedElement();
  let frame, stopped = false, resumed = false;
  function cleanup() {
    if (stopped) return;
    stopped = true;
    worker.terminate();
    window.removeEventListener('message', receive);
    frame?.remove();
  }
  function finish(code) {
    if (stopped) return;
    cleanup();
    emit(2,code);
  }
  function receive(event) {
    if (event.origin!==location.origin || event.source!==frame.contentWindow) return;
    const {text,code}=event.data;
    resumed=false;
    if (typeof text==='string') emit(0,text);
    if (request.debug && !resumed && text==='@dbg\tE') {
      frame.style.visibility='hidden';
      editor?.focus({preventScroll:true});
    }
    if (Number.isInteger(code)) finish(code);
  }
  worker.onerror = event => {
    emit(0,event.message || 'BennuGD compiler unavailable');
    finish(-1);
  };
  worker.onmessage = ({data}) => {
    if (stopped) return;
    if (data.text!==undefined) { emit(0,data.text); return; }
    if (!data.dcb) { finish(data.code || -1); return; }
    worker.terminate();
    emit(1,data.dcb);
    if (!request.run) { finish(0); return; }
    emit(0,'$ bgdi.wasm program.dcb');
    frame=document.createElement('iframe');
    frame.title='BennuGD';
    frame.src=new URL(request.debug ? './player.html?debug' : './player.html',import.meta.url);
    frame.style.cssText='position:fixed;right:4vw;top:17vh;width:min(55vw,720px);height:45vh;z-index:2147483646;border:2px solid #42648c;background:black';
    window.addEventListener('message',receive);
    frame.onload=()=>frame.contentWindow.postMessage({dcb:data.dcb,assets,dirs},location.origin);
    document.body.append(frame);
  };
  worker.postMessage({debug:request.debug, source:request.source, dos:request.dos, assets, dirs});
  cleanup.pause = () => {
    if (!stopped && frame && request.debug) frame.contentWindow.debugPause=true;
  };
  cleanup.resume = command => {
    if (!stopped && frame && request.debug) {
      resumed=true;
      frame.contentWindow.debugInput=command;
      if (command.startsWith('r')) return;
      editor=focusedElement();
      if (!'ifedbjk'.includes(command[0])) frame.style.visibility='visible';
      if (command.startsWith('c')) frame.contentWindow.Module.canvas.focus();
    }
  };
  return cleanup;
}
