// WASI preview 1, following BennuGD64's browser IDE virtual filesystem.
import { WASI, WASIProcExit, File, OpenFile, ConsoleStdout, PreopenDirectory } from './wasi/index.js';

self.onmessage = async ({ data }) => {
  try {
    const response = await fetch('./bgdc.wasm');
    if (!response.ok) throw Error('bgdc.wasm: HTTP ' + response.status);
    const files = Object.entries(data.files).map(([name, value]) => {
      if (!name || /[/\\]/.test(name) || name.startsWith('-')) throw Error('Invalid filename: '+name);
      return [name, new File(Uint8Array.from(atob(value), c => c.charCodeAt(0)))];
    });
    const root = new PreopenDirectory('.', files);
    const print = text => postMessage({text});
    const args = ['bgdc', ...(data.dos ? ['-c'] : []), '-o', 'program.dcb', data.source];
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
