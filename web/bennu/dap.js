// Browser implementation of the bgdi-dap div-ide profile. The iframe owns
// one VM. postMessage supplies packet boundaries instead of stdio headers.
function createBennuAdapter(send, start) {
  const sources = new Map();
  const modes = new Map(Object.entries({
    continue:'c', stepIn:'s', next:'o', stepOut:'u', 'bennu/nextFrame':'n'
  }));
  let seq = 0, state = 'initial', chunks = [], chunkBytes = 0;
  let view = {}, threadId = 0, reason = 'entry', fault = '';
  let records = [], size = 0;
  const packet = data => send({seq: ++seq, ...data});
  const event = (event, body = {}) => packet({type:'event', event, body});

  function flush() {
    if (!records.length) return;
    event('bennu/telemetry', {records});
    records = [];
    size = 0;
  }
  function exit(code) {
    if (state === 'finished') return;
    state = 'finished';
    flush();
    event('exited', {exitCode: code});
    event('terminated');
  }
  function print(line) {
    if (state === 'finished') return;
    if (!line.startsWith('@dbg\t')) {
      event('output', {category:'console', output:line+'\n'});
      return;
    }
    const row = line.slice(5).split('\t');
    const [tag, a, b, c, d] = row;
    switch (tag) {
      case 'B': view.source = {path:a}; view.line = Number(b); break;
      case 'C': threadId = Number(a); view.rootId = Number(b); view.selectedId = Number(c); break;
      case 'P': (view.threads ??= []).push({name:a,id:Number(b),status:Number(c)}); break;
      case 'F': (view.stackFrames ??= []).push({name:a,id:Number(b),source:{path:c},line:Number(d)}); break;
      case 'V': (view.variables ??= []).push({scope:a,name:b,value:row.slice(3).join('\t')}); break;
      case 'W': case 'L': case 'POINT': (view.metadata ??= []).push(row); break;
      case 'D':
        reason = 'data breakpoint';
        (view.changed ??= []).push([a,b,c].join(':'));
        records.push(row);
        break;
      case 'STEP': view.stepTarget = true; break;
      case 'K': view.depth = Number(a); records.push(row); break;
      case 'VM': view.statement = Number(a); records.push(row); break;
      case 'R': view.reverse = a; records.push(row); break;
      case 'X': case 'Y': view.rejected = true; records.push(row); break;
      case 'H': reason = 'breakpoint'; break;
      case 'M': reason = 'pause'; break;
      case 'FAULT': fault = a; break;
      case 'E':
        flush();
        state = 'stopped';
        event('stopped', {threadId, reason:fault ? 'exception' : reason,
          text:fault, allThreadsStopped:true, bennu:view});
        view = {};
        reason = 'step';
        break;
      default:
        if (!records.length) queueMicrotask(flush);
        records.push(row);
        size += line.length;
        if (records.length >= 64 || size >= 262144) flush();
    }
  }

  function command(name, args) {
    if (modes.has(name)) {
      if (args.preserveStep) return 'r';
      let mode = modes.get(name);
      if (args.contact) mode += '!' + args.contact.join(',');
      if (args.visual) mode += '~';
      if (args.continuous) mode += '^';
      if (args.curves) mode += '*';
      mode += '\t';
      for (const [path, points] of sources)
        for (const {line} of points) mode += line + ':' + path + '\t';
      for (const {path,lines} of args.external || [])
        for (const line of lines) mode += line + ':' + path + '\t';
      return mode;
    }
    switch (name) {
      case 'stepBack': return 'b';
      case 'bennu/saveSnapshot': return 'k';
      case 'bennu/restoreSnapshot': return 'j';
      case 'bennu/selectFrame': return 'f\t' + args.id;
      case 'bennu/selectProcess': return 'i\t' + args.id;
      case 'bennu/toggleDataBreakpoint': return 'd\t'+args.scope+'\t'+args.name+'\t';
      case 'bennu/editVariable': return 'e\t'+args.scope+'\t'+args.name+'\t'+args.value;
      case 'bennu/seek': return 'z '+args.step+' '+args.clock+'\t'+args.readings+'\t'+args.points;
      default: throw Error('Unsupported DAP request: ' + name);
    }
  }

  function request(input) {
    const {seq:request_seq, command:name, arguments:a = {}} = input;
    const reply = (body = {}, message) => packet({type:'response',request_seq,
      command:name,success:!message,body,message});
    try {
      if (name === 'disconnect' || name === 'terminate') {
        reply();
        return exit(0);
      }
      if (name === 'initialize' && state === 'initial') {
        state = 'ready';
        return reply({bennuStudio:1, supportsConfigurationDoneRequest:true,
          supportsStepBack:true, supportsTerminateRequest:true});
      }
      if (name === 'launch' && state === 'ready') {
        if (a.bennuStudio !== 1 || a.program !== 'program.dcb') throw Error('Invalid launch');
        state = 'configuring';
        reply();
        return event('initialized');
      }
      if (name === 'configurationDone' && state === 'configuring') {
        state = 'running';
        reply();
        return start();
      }
      if (name === 'setBreakpoints') {
        const path = a.source.path;
        if (!path || /[\r\n\t]/.test(path) || a.breakpoints.some(p => !Number.isInteger(p.line) || p.line < 1))
          throw Error('Invalid source breakpoint');
        if (a.breakpoints.length) sources.set(path, a.breakpoints);
        else sources.delete(path);
        return reply({breakpoints:a.breakpoints.map(({line}) => ({line,verified:true}))});
      }
      if (name === 'pause') {
        if (state === 'running') globalThis.debugPause = true;
        return reply();
      }
      if (state !== 'stopped') throw Error('Wait for a stopped event');
      if (name === 'bennu/resourceChunk') {
        if (!/^[a-f0-9]+$/i.test(a.hex) || a.hex.length > 32768 ||
            (chunkBytes += a.hex.length) > 24*1024*1024) throw Error('Invalid replay resource');
        chunks.push('x ' + a.hex);
        return reply();
      }
      const line = command(name, a);
      if (/[\r\n]/.test(line) || new TextEncoder().encode(line).length >=
          (name === 'bennu/seek' ? 589823 : 65535)) throw Error('Invalid VM request');
      reply(name === 'continue' ? {allThreadsContinued:true} : {});
      if (fault && !['bennu/selectFrame','bennu/selectProcess'].includes(name)) return exit(1);
      state = 'running';
      if (name === 'bennu/seek') {
        chunks.push(line);
        globalThis.debugCommands = chunks.reverse();
        chunks = [];
        chunkBytes = 0;
      } else globalThis.debugInput = line + '\n';
    } catch (err) { reply({}, err.message); }
  }
  return {request, print, exit};
}
