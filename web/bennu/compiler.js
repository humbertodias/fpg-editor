import { checkDependencies } from './dependencies.js';
// WASI preview 1, following BennuGD64's browser IDE virtual filesystem.
import { WASI, WASIProcExit, File, OpenFile, ConsoleStdout, Directory, PreopenDirectory } from './wasi/index.js';

self.onmessage = async ({ data }) => {
  try {
    const response = await fetch('./bgdc.wasm');
    if (!response.ok) throw Error('bgdc.wasm: HTTP ' + response.status);
    const root = new PreopenDirectory('.', []);
    const sources = new Map();
    function directory(parts) {
      let dir = root.dir;
      for (const part of parts) {
        if (!dir.contents.has(part)) dir.contents.set(part, new Directory([]));
        dir = dir.contents.get(part);
      }
      return dir;
    }
    for (const path of data.dirs) directory(path.split('/'));
    for (const [path, blob] of data.assets) {
      const parts = path.split('/');
      if (parts.some(p => !p || p === '.' || p === '..' || p.includes('\\')) ||
          path === 'program.dcb' || data.source.startsWith('-')) throw Error('Invalid path: '+path);
      const name = parts.pop();
      const dir = directory(parts);
      const bytes = new Uint8Array(await blob.arrayBuffer());
      dir.contents.set(name, new File(bytes));
      if (/\.(prg|inc)$/i.test(path)) sources.set(path, new TextDecoder().decode(bytes));
    }
    const print = text => postMessage({text});
    checkDependencies(sources, data.source, data.assets, print);
    const folder = data.source.slice(0, data.source.lastIndexOf('/') + 1);
    const args = ['bgdc', ...(data.debug ? ['-g'] : []), ...(folder ? ['-i', folder] : []), ...(data.dos ? ['-c'] : []), '-o', 'program.dcb', data.source];
    const wasi = new WASI(args, ['LANG=en','LC_ALL=C'], [
      new OpenFile(new File([])), ConsoleStdout.lineBuffered(print),
      ConsoleStdout.lineBuffered(print), root
    ]);
    const {instance} = await WebAssembly.instantiate(await response.arrayBuffer(), {
      wasi_snapshot_preview1: wasi.wasiImport
    });
    let code;
    try { code = wasi.start(instance) || 0; }
    catch (err) {
      if (!(err instanceof WASIProcExit)) throw err;
      code = err.code;
    }
    const dcb = root.dir.contents.get('program.dcb')?.data;
    if (code || !dcb?.length) postMessage({code:code || -1});
    else postMessage({dcb:new Uint8Array(dcb)});
  } catch (error) {
    postMessage({text:String(error)});
    postMessage({code:-1});
  }
};
