import { externalDebugger } from './external.js';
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
  let candidate, bytecode;
  let frame, stopped = false, resumed = false;
  const external = request.debug && externalDebugger(emit, assets, () => !!candidate);
  let trialStop;
  function cleanup() {
    if (stopped) return;
    stopped = true;
    if (external) external.detach();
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
    const replay = candidate && event.source === candidate.contentWindow;
    if (!replay && event.source !== frame?.contentWindow) return;
    if (request.debug) {
      if (event.data?.pause && !replay) return emit(5,'');
      const packet = event.data?.dap;
      if (!packet || !['response','event'].includes(packet.type)) return;
      if (replay && packet.event === 'stopped') trialStop = packet;
      // Remote edit errors are reported in the DAP response. Avoid opening
      // a modal dialog over the game for an invalid value from the IDE.
      if (!replay && packet.event === 'bennu/telemetry' && external.editing())
        packet.body.records = packet.body.records.filter(([tag]) => tag !== 'X' && tag !== 'Y');
      if (!replay && packet.event !== 'stopped') external.observe(packet);
      if (!replay && packet.event === 'stopped') external.before(packet.body);
      resumed = false;
      emit(replay ? 4 : 3, JSON.stringify(packet));
      // A filtered breakpoint may have synchronously issued continue.
      if (!stopped && !replay && !resumed && packet.event === 'stopped') {
        external.observe(packet);
        if (resumed) return;
        frame.style.visibility = 'hidden';
        editor?.focus({preventScroll:true});
      }
      return;
    }
    const {text,code}=event.data;
    if (typeof text==='string') emit(0,text);
    if (Number.isInteger(code)) finish(code);
  }
  function boot(player, replay) {
    if (stopped || player !== (replay ? candidate : frame)) return;
    player.contentWindow.postMessage({dcb:bytecode,assets,dirs},location.origin);
    if (request.debug) emit(replay ? 4 : 3, '');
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
    emit(0,request.debug ? '$ bgdi-dap (WebAssembly) bgdi-debug.wasm program.dcb' : '$ bgdi.wasm program.dcb');
    frame=document.createElement('iframe');
    frame.title='BennuGD';
    frame.src=new URL(request.debug ? './player.html?debug' : './player.html',import.meta.url);
    // GameView.refresh sets the panel bounds before enabling display and input.
    frame.style.cssText='position:fixed;opacity:0;pointer-events:none;z-index:2147483646;border:0;background:black';
    window.addEventListener('message',receive);
    frame.onload=()=>boot(frame,false);
    document.body.append(frame);
  };
  worker.postMessage({debug:request.debug, source:request.source, dos:request.dos, assets, dirs});
  // Keep the paused player alive until the candidate has been verified.
  cleanup.trial = () => {
    if(stopped || candidate || !request.debug)return;
    const player=candidate=frame.cloneNode(false);
    player.title='VM replay';
    player.style.visibility='hidden';
    player.onload=()=>boot(player,true);
    document.body.append(player);
  };
  cleanup.resolveTrial = ok => {
    if(!candidate)return;
    if(ok){
      frame.remove();
      frame=candidate;
      frame.title='BennuGD';
      editor?.focus({preventScroll:true});
    }else candidate.remove();
    candidate=null;
    // Qt installs the verified state after resolveTrial returns.
    const snapshot = trialStop;
    queueMicrotask(() => {
      if (stopped) return;
      if (ok && snapshot) external.observe(snapshot);
      else external.restoreFailed();
    });
    trialStop = undefined;
  };
  cleanup.external = external;
  cleanup.finish = finish;
  cleanup.request = (replay, dap) => {
    const player = replay ? candidate : frame;
    if (stopped || !player || !request.debug) return;
    if (!replay) external.execution(dap);
    player.contentWindow.postMessage({dap}, location.origin);
    if (replay || !['continue','stepIn','stepOut','next','bennu/nextFrame'].includes(dap.command)) return;
    resumed = true;
    if (dap.arguments.preserveStep) return;
    editor = focusedElement();
    frame.style.visibility = 'visible';
    if (dap.command === 'continue') frame.contentWindow.Module.canvas.focus();
  };
  return cleanup;
}
