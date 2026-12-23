import { remoteRules } from './remote-rules.js';
// Standard DAP view of a live div-ide session. Qt remains the only controller
// of the VM, including when it replaces the iframe after a verified rewind.
export function externalDebugger(emit, assets, busy) {
  let socket, stop, configured = false, next = 1, pending, timeout;
  const local = new Map(), armed = new Map();
  const frames = new Map(), scopes = new Map();
  const send = packet => {
    if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(packet));
  };
  const event = (event, body) => send({type:'event', event, body});
  const control = (command, args = {}) => emit(6,JSON.stringify({command,...args}));
  const evaluate = expression => control('evaluate',{expression});
  const rules = remoteRules(evaluate,(text,category='console') => event('output',{category,output:text+'\n'}));
  const points = rules.sources;
  const targets = new Map(), owned = new Set();
  let incoming, reversing = false, queue = Promise.resolve();
  const dataKey = (v,id) => [v.scope === 'global' ? 0 : id,v.scope,v.name].join(':');
  const active = () => new Set((stop?.bennu.metadata || []).filter(row => row[0]==='POINT').map(row=>row[1]));
  const variable = (view,scope,name) => view.variables?.find(v=>v.scope===scope && v.name===name);

  // Edit, toggle, selection and rewind each return an updated VM snapshot.
  // Consume that snapshot as the request result, not another breakpoint.
  function refresh(command,args) {
    return new Promise((resolve,reject) => {
      pending = {resolve,reject};
      timeout = setTimeout(()=>finishRefresh('VM refresh timed out'), command==='back'?35000:5000);
      const ok = control(command,args);
      if (!ok && !['frame','process'].includes(command)) finishRefresh('Operation unavailable at this stop');
    });
  }
  function finishRefresh(error) {
    if (!pending) return;
    const wait = pending;
    pending = undefined;
    clearTimeout(timeout);
    if (error) wait.reject(Error(error));
    else wait.resolve(stop.bennu);
  }
  async function select(id) {
    if (id == null) throw Error('Expired frame');
    if (id !== stop.bennu.selectedId) {
      const view = await refresh('frame',{id});
      if (view.selectedId !== id) throw Error('Frame unavailable');
    }
    return stop.bennu;
  }
  function target(ref,name) {
    const scope = scopes.get(ref);
    const item = scope?.list.find(v=>v.name===name);
    if (!item) throw Error('Unknown variable');
    return {name:item.name,scope:scope.name,id:scope.id};
  }
  async function toggle(key) {
    const t = targets.get(key);
    if (!t) throw Error('Expired data breakpoint');
    if (t.scope !== 'global') await select(t.id);
    if (!variable(stop.bennu,t.scope,t.name)) throw Error('Variable unavailable');
    const view = await refresh('toggle',t);
    if (view.rejected) throw Error('VM rejected the data breakpoint');
  }
  async function setData(list) {
    const wanted = new Map();
    const breakpoints = list.map(bp=>{
      try {
        if (!targets.has(bp.dataId) || (bp.accessType && bp.accessType !== 'write'))
          throw Error('Expected a session write breakpoint');
        if (wanted.has(bp.dataId)) throw Error('Duplicate data breakpoint');
        const item = rules.rule(bp);
        wanted.set(bp.dataId,item);
        return {verified:true,id:item.id};
      } catch(e) { return {verified:false,message:e.message}; }
    });
    const original = stop.bennu.selectedId;
    for (const key of owned) {
      if (wanted.has(key)) continue;
      if (active().has(key)) await toggle(key);
      owned.delete(key);
    }
    rules.data.clear();
    for (const [key,item] of wanted) {
      try {
        if (!active().has(key)) {
          await toggle(key);
          if (!active().has(key)) throw Error('Variable cannot be watched');
          owned.add(key);
        }
        rules.data.set(key,item);
      } catch(e) {
        Object.assign(breakpoints.find(bp=>bp.id===item.id),{verified:false,message:e.message});
      }
    }
    await select(original);
    return {breakpoints};
  }
  async function rewind(until) {
    const connection = socket;
    reversing = true;
    let reason = 'step', ids = [], moved = false;
    try {
      for (let i=0; i<64 && reversing && socket===connection; i++) {
        const previous = stop.bennu;
        const view = await refresh('back');
        if (view.reverse === 'blocked') throw Error('Reverse execution blocked by VM');
        moved = true;
        if (!until) break;
        const changes = [];
        for (const key of rules.data.keys()) {
          const t = targets.get(key);
          if (t.scope !== 'global' && (t.id!==previous.selectedId || t.id!==view.selectedId)) continue;
          if (variable(previous,t.scope,t.name)?.value !== variable(view,t.scope,t.name)?.value)
            changes.push(key);
        }
        ids = rules.matches(stop,changes,true);
        if (ids.length) {
          reason = ids.some(id=>changes.some(key=>rules.data.get(key)?.id===id)) ?
            'data breakpoint' : 'breakpoint';
          break;
        }
        if (view.depth < 2 && view.statement <= 1) break;
        if (i===63) event('output',{category:'console',output:'Reverse search paused after 64 statements.\n'});
      }
    } catch(e) {
      if (!moved) throw e;
      event('output',{category:'stderr',output:e.message+'\n'});
    } finally { reversing = false; }
    clear();
    stop = {...stop,reason,hitBreakpointIds:ids};
  }
  const clear = () => {
    frames.clear();
    scopes.clear();
  };
  function detach() {
    reversing = false;
    finishRefresh('Disconnected');
    configured = false;
    clear();
    points.clear();
    rules.data.clear();
    if (owned.size && stop && !busy() && stop.reason !== 'exception')
      queue = queue.then(()=>setData([])).catch(()=>{});
    else if (owned.size && !stop) control('pause');
    for (const key of targets.keys())
      if (!owned.has(key)) targets.delete(key);
    const old = socket;
    socket = undefined;
    old?.close();
  }
  function announce() {
    if (!stop || !configured) return;
    const {reason, threadId, text} = stop;
    event('stopped', {reason,threadId,text,hitBreakpointIds:stop.hitBreakpointIds,allThreadsStopped:true});
  }
  async function request(r) {
    const connection = socket;
    const {command, arguments:a = {}} = r;
    const reply = (body = {}, message) => connection === socket && send({type:'response',command,
      request_seq:r.seq,success:!message,body,message});
    const fail = message => reply({},message);
    let view = stop?.bennu;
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
        reply(rules.setSource(path,a.breakpoints || [],valid));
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
      // VS Code sends an empty replacement during initial configuration.
      if (command === 'setDataBreakpoints' && !view) {
        if (!configured) return reply({breakpoints:(a.breakpoints || []).map(() =>
          ({verified:false,message:'Data breakpoints are session-specific'}))});
        if (!owned.size && !a.breakpoints?.length) {
          rules.data.clear();
          return reply({breakpoints:[]});
        }
        view = await refresh('pause');
        try { reply(await setData(a.breakpoints || [])); }
        finally { clear(); announce(); }
        return;
      }
      if (!view) return fail('Pause the game first');
      if (pending) return fail('Another context is loading');
      if (command === 'stepBack' || command === 'reverseContinue') {
        if (a.threadId !== stop.threadId) return fail('Reverse the active process');
        await rewind(command==='reverseContinue');
        reply();
        event('continued',{threadId:stop.threadId,allThreadsContinued:true});
        return announce();
      }
      if (command === 'setVariable') {
        const t = target(a.variablesReference,a.name);
        if (t.scope === 'local') return fail('VM locals are read-only');
        view = await select(t.id);
        const old = variable(view,t.scope,t.name);
        if (!old || typeof a.value !== 'string') return fail('Invalid variable');
        let value = a.value;
        if (old.value.startsWith('"') && value.startsWith('"')) value = JSON.parse(value);
        const updated = await refresh('edit',{...t,value});
        const result = variable(updated,t.scope,t.name);
        if (updated.rejected || !result) return fail('Invalid value');
        for (const group of scopes.values()) {
          if (group.name!==t.scope || (group.id!==t.id && t.scope!=='global')) continue;
          const item = group.list.find(v=>v.name===t.name);
          if (item) item.value = result.value;
        }
        return reply({value:result.value,variablesReference:0});
      }
      if (command === 'dataBreakpointInfo') {
        try {
          let t;
          if (a.variablesReference) t = target(a.variablesReference,a.name);
          else {
            view = await select(a.frameId == null ? view.selectedId : frames.get(a.frameId));
            const v = view.variables.find(v=>[v.name,v.scope+'.'+v.name].some(
              key=>key.toLowerCase()===a.name.toLowerCase()));
            t = {name:v.name,scope:v.scope,id:view.selectedId};
          }
          const dataId = dataKey(t,t.id);
          targets.set(dataId,t);
          return reply({dataId,description:t.scope+'.'+t.name,accessTypes:['write'],canPersist:false});
        } catch { return reply({dataId:null,description:'Variable unavailable'}); }
      }
      if (command === 'setDataBreakpoints') return reply(await setData(a.breakpoints || []));
      if (command === 'stackTrace') {
        if (!view.threads.some(t => t.id === a.threadId)) return fail('Unknown thread');
        if (view.rootId !== a.threadId) view = await refresh('process',{id:a.threadId});
        if (view.rootId !== a.threadId) return fail('Process unavailable');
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
        view = await select(id);
        const vars = view.variables || [];
        if (command === 'evaluate') {
          const expr = a.expression.trim().toLowerCase();
          const item = vars.find(v => [v.name,v.scope+'.'+v.name].some(k=>k.toLowerCase()===expr));
          const value = item ? item.value : evaluate(a.expression);
          if (value == null) return fail('Invalid expression or unknown variable');
          return reply({result:String(value),variablesReference:0});
        }
        const groups = new Map();
        for (const v of vars) {
          if (!groups.has(v.scope)) groups.set(v.scope,[]);
          groups.get(v.scope).push({name:v.name,value:v.value,variablesReference:0,
            evaluateName:v.scope+'.'+v.name});
        }
        return reply({scopes:Array.from(groups, ([name,list]) => {
          const variablesReference = next++;
          scopes.set(variablesReference,{name,list,id});
          return {name,variablesReference,expensive:false};
        })});
      }
      if (command === 'variables') {
        const vars = scopes.get(a.variablesReference)?.list;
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
        if (packet.type === 'request') {
          if (packet.command==='pause' && reversing) {
            reversing=false;
            send({type:'response',request_seq:packet.seq,command:'pause',success:true,body:{}});
          } else queue = queue.then(()=>socket===ws && request(packet));
        }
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
    before(body) { incoming = body; },
    editing: () => !!pending,
    restoreFailed() { finishRefresh('Snapshot restoration failed'); },
    filter(skip, localHit) {
      if (!incoming || !configured || pending) return skip;
      const {source,line,changed=[],stepTarget} = incoming.bennu;
      const atSource = points.get(source?.path)?.has(line);
      if (!atSource && !changed.length) return skip;
      const ids = rules.matches(incoming,changed);
      if (ids.length) incoming.hitBreakpointIds = ids;
      if (localHit || ids.length || stepTarget || changed.some(k=>!owned.has(k))) return false;
      return incoming.reason === 'breakpoint' || incoming.reason === 'data breakpoint' || skip;
    },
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
      if (points.size) dap.arguments.external = Array.from(points,([path,lines])=>({path,lines:[...lines.keys()]}));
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
        if (pending) return finishRefresh();
        if (!socket && owned.size && !busy() && body.reason !== 'exception')
          queue = queue.then(()=>setData([])).catch(()=>{});
        clear();
        announce();
      } else if (name === 'output' || name === 'exited' || name === 'terminated') event(name,body);
    }
  };
}
