// Standard DAP view of a live div-ide session. Qt remains the only controller
// of the VM, including when it replaces the iframe after a verified rewind.
export function externalDebugger(emit, assets, busy) {
  let socket, stop, configured = false, next = 1, pending, timeout;
  const local = new Map(), armed = new Map();
  const points = new Map(), frames = new Map(), scopes = new Map();
  const send = packet => {
    if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(packet));
  };
  const event = (event, body) => send({type:'event', event, body});
  const control = (command, id) => emit(6, JSON.stringify({command,id}));
  const clear = () => {
    frames.clear();
    scopes.clear();
  };
  function detach() {
    clearTimeout(timeout);
    pending = undefined;
    configured = false;
    clear();
    points.clear();
    const old = socket;
    socket = undefined;
    old?.close();
  }
  function announce() {
    if (!stop || !configured) return;
    const {reason, threadId, text} = stop;
    event('stopped', {reason,threadId,text,allThreadsStopped:true});
  }
  function request(r) {
    const {command, arguments:a = {}} = r;
    const reply = (body = {}, message) => send({type:'response',command,
      request_seq:r.seq,success:!message,body,message});
    const fail = message => reply({},message);
    const view = stop?.bennu;
    try {
      if (command === 'disconnect') {
        reply();
        detach();
        return;
      }
      if (command === 'configurationDone') {
        configured = true;
        reply();
        if (stop) announce();
        else control('pause');
        return;
      }
      if (command === 'setExceptionBreakpoints') return reply({breakpoints:[]});
      if (command === 'setBreakpoints') {
        const path = a.source.path;
        const valid = assets.has(path) && !/[\t\r\n]/.test(path);
        const lines = new Set();
        const breakpoints = (a.breakpoints || []).map(({line}) => {
          const verified = valid && Number.isInteger(line) && line > 0;
          if (verified) lines.add(line);
          return {line,verified};
        });
        if (lines.size) points.set(path,lines);
        else points.delete(path);
        reply({breakpoints});
        if (configured && !stop) control('pause');
        return;
      }
      if (command === 'threads') return reply({threads:(view?.threads || []).map(
        ({id,name}) => ({id,name:name+' #'+id}))});
      if (busy()) return fail('VM replay in progress');
      if (command === 'pause') {
        reply();
        if (!stop) control('pause');
        else announce();
        return;
      }
      if (!view) return fail('Pause the game first');
      if (pending) return fail('Another context is loading');
      function select(command,id) {
        pending = {r,fail};
        timeout = setTimeout(() => {
          pending = undefined;
          fail('Context selection timed out');
        }, 5000);
        control(command,id);
      }
      if (command === 'stackTrace') {
        if (!view.threads.some(t => t.id === a.threadId)) return fail('Unknown thread');
        if (view.rootId !== a.threadId) return select('process',a.threadId);
        const first = a.startFrame || 0;
        const list = view.stackFrames || [];
        const stackFrames = list.slice(first,a.levels ? first + a.levels : undefined).map(f => {
          const id = next++;
          frames.set(id,f.id);
          return {...f,id,column:1,line:Math.max(1,f.line)};
        });
        return reply({stackFrames,totalFrames:list.length});
      }
      if (command === 'scopes' || command === 'evaluate') {
        const id = a.frameId == null ? view.selectedId : frames.get(a.frameId);
        if (id == null) return fail('Unknown frame');
        if (id !== view.selectedId) return select('frame',id);
        const vars = view.variables || [];
        if (command === 'evaluate') {
          const expr = a.expression.trim().toLowerCase();
          const item = vars.find(v => [v.name,v.scope+'.'+v.name].some(k=>k.toLowerCase()===expr));
          if (!item) return fail('Expected a variable, field or indexed element');
          return reply({result:item.value,variablesReference:0});
        }
        const groups = new Map();
        for (const v of vars) {
          if (!groups.has(v.scope)) groups.set(v.scope,[]);
          groups.get(v.scope).push({name:v.name,value:v.value,variablesReference:0,
            evaluateName:v.scope+'.'+v.name});
        }
        return reply({scopes:Array.from(groups, ([name,list]) => {
          const variablesReference = next++;
          scopes.set(variablesReference,list);
          return {name,variablesReference,expensive:false};
        })});
      }
      if (command === 'variables') {
        const vars = scopes.get(a.variablesReference);
        if (!vars) return fail('Expired variable reference');
        const start = a.start || 0;
        return reply({variables:vars.slice(start,a.count ? start+a.count : undefined)});
      }
      if (command === 'exceptionInfo' && stop.reason === 'exception')
        return reply({exceptionId:'BennuGD.RuntimeError',description:stop.text,breakMode:'unhandled'});
      if (['continue','stepIn','stepOut','next'].includes(command)) {
        if (command !== 'continue' && a.threadId !== stop.threadId)
          return fail('Step the active process');
        reply(command === 'continue' ? {allThreadsContinued:true} : {});
        control(command);
        return;
      }
      fail('Unsupported browser request: '+command);
    } catch (error) { fail(error.message); }
  }

  function connect(code) {
    const match = /^(\d{1,5})\.([a-f0-9]{48})$/.exec(code.trim());
    if (!match || +match[1] < 1024 || +match[1] > 65535 || socket) return false;
    const ws = socket = new WebSocket('ws://127.0.0.1:'+match[1]+'/dap', 'div-'+match[2]);
    ws.onopen = () => { if (socket === ws) emit(7,'connected'); };
    ws.onmessage = ({data}) => {
      if (socket !== ws) return;
      try {
        const packet = JSON.parse(data);
        if (packet.type === 'request') request(packet);
      } catch { detach(); }
    };
    ws.onclose = () => {
      if (socket !== ws) return;
      detach();
      emit(7,'closed');
    };
    return true;
  }

  return {
    connect, detach,
    connected: () => !!socket,
    execution(dap) {
      if (dap.command === 'setBreakpoints') {
        const {source,breakpoints} = dap.arguments;
        if (!breakpoints.length) local.delete(source.path);
        else local.set(source.path,new Set(breakpoints.map(b=>b.line)));
      }
      if (!['continue','stepIn','next','stepOut','bennu/nextFrame'].includes(dap.command)) return;
      if (stop && configured)
        event('continued',{threadId:stop.threadId,allThreadsContinued:true});
      stop = undefined;
      clear();
      if (!dap.arguments.preserveStep) {
        armed.clear();
        for (const [path,lines] of points) armed.set(path,lines);
      }
      if (points.size) dap.arguments.external = Array.from(points,([path,lines])=>({path,lines:[...lines]}));
    },
    observe({event:name,body}) {
      if (name === 'stopped') {
        // Running VMs retain their previous breakpoint list until resume.
        // Discard a late external-only hit after detach or replacement.
        const path = body.bennu.source?.path, line = body.bennu.line;
        if (body.reason === 'breakpoint' && armed.get(path)?.has(line) &&
            !local.get(path)?.has(line) && !points.get(path)?.has(line)) {
          control('continue');
          return;
        }
        stop = body;
        if (pending) {
          const {r,fail} = pending;
          clearTimeout(timeout);
          pending = undefined;
          const selected = r.command === 'stackTrace' ? body.bennu.rootId === r.arguments.threadId :
            body.bennu.selectedId === frames.get(r.arguments.frameId);
          if (selected) request(r);
          else fail('Context unavailable');
        } else {
          clear();
          announce();
        }
      } else if (name === 'output' || name === 'exited' || name === 'terminated') event(name,body);
    }
  };
}
