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
  let candidate, bytecode, faulted=false;
  let frame, stopped = false, resumed = false;
  function cleanup() {
    if (stopped) return;
    stopped = true;
    worker.terminate();
    window.removeEventListener('message', receive);
    candidate?.remove();
    frame?.remove();
  }
  function finish(code) {
    if (stopped) return;
    // Qt reads the final canvas synchronously while the player still exists.
    try { emit(2,code); } finally { cleanup(); }
  }
  function receive(event) {
    if (event.origin!==location.origin) return;
    if(candidate && event.source===candidate.contentWindow){
      if(typeof event.data?.text==='string')emit(3,event.data.text);
      else if(Number.isInteger(event.data?.code))emit(3,'@dbg\tZ');
      return;
    }
    if(event.source!==frame.contentWindow)return;
    const {text,code}=event.data;
    resumed=false;
    if (request.debug && text?.startsWith('@dbg\tFAULT\t')) faulted=true;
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
    bytecode=data.dcb;
    emit(1,data.dcb);
    if (!request.run) { finish(0); return; }
    emit(0,request.debug ? '$ bgdi.wasm --debug program.dcb' : '$ bgdi.wasm program.dcb');
    frame=document.createElement('iframe');
    frame.title='BennuGD';
    frame.src=new URL(request.debug ? './player.html?debug' : './player.html',import.meta.url);
    // GameView.refresh sets the panel bounds before enabling display and input.
    frame.style.cssText='position:fixed;opacity:0;pointer-events:none;z-index:2147483646;border:0;background:black';
    window.addEventListener('message',receive);
    frame.onload=()=>frame.contentWindow.postMessage({dcb:data.dcb,assets,dirs},location.origin);
    document.body.append(frame);
  };
  worker.postMessage({debug:request.debug, source:request.source, dos:request.dos, assets, dirs});
  // Keep the paused player alive until the candidate has been verified.
  cleanup.trial = () => {
    if(stopped || candidate || !request.debug)return;
    const player=candidate=frame.cloneNode(false);
    player.title='VM replay';
    player.style.visibility='hidden';
    player.onload=()=>player.contentWindow.postMessage({dcb:bytecode,assets,dirs},location.origin);
    document.body.append(player);
  };
  cleanup.seek = command => {
    const player = candidate.contentWindow;
    player.debugCommands = command.slice(0, -1).split("\n").reverse();
  };
  cleanup.resolveTrial = ok => {
    if(!candidate)return;
    if(ok){
      frame.remove();
      frame=candidate;
      faulted=false;
      frame.title='BennuGD';
      editor?.focus({preventScroll:true});
    }else candidate.remove();
    candidate=null;
  };
  cleanup.pause = () => {
    if (!stopped && frame && request.debug) frame.contentWindow.debugPause=true;
  };
  cleanup.resume = command => {
    if (!stopped && frame && request.debug) {
      // A fatal stop cannot resume. With noExitRuntime, exit(1) can leave
      // the Emscripten loop registered indefinitely. Dispose the player here.
      if(faulted && !'if'.includes(command[0])){finish(1);return;}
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
