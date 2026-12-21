// The active map is shared with bgdc and bgdi. Each IndexedDB write is a
// snapshot so a later edit or project switch cannot change an in-flight save.
let current, database;
let writes = Promise.resolve();
const limit = 256 * 1024 * 1024;
const encoder = new TextEncoder();

function db() {
  if (!database) database = new Promise((resolve,reject) => {
    const request = indexedDB.open('fpg-editor-projects',1);
    request.onupgradeneeded = () => {
      for (const store of ['projects','catalog']) request.result.createObjectStore(store);
    };
    request.onerror = () => reject(request.error);
    request.onsuccess = () => resolve(request.result);
  });
  return database;
}

async function read(store,id) {
  await writes;
  const connection = await db();
  return new Promise((resolve,reject) => {
    const objectStore = connection.transaction(store).objectStore(store);
    const request = id ? objectStore.get(id) : objectStore.getAll();
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

function persist(project) {
  const {id,root,entry} = project;
  const meta = {id,root,entry,updated:Date.now()};
  const snapshot = {...meta,session:project.session,files:new Map(project.files),dirs:new Set(project.dirs)};
  const job = writes.then(async () => {
    const connection = await db();
    await new Promise((resolve,reject) => {
      const tx = connection.transaction(['catalog','projects'],'readwrite');
      tx.oncomplete = resolve;
      tx.onabort = () => reject(tx.error);
      tx.objectStore('catalog').put(meta,id);
      tx.objectStore('projects').put(snapshot,id);
    });
  });
  writes = job.catch(() => {});
  return job;
}

function validate(path) {
  const parts = path.split('/');
  if (!path || parts.length > 64 || path.length > 1024 ||
      /[\\:\x00-\x1f]/.test(path) || parts.some(p=>!p || p==='.' || p==='..') ||
      parts[0].toLowerCase()==='program.dcb') throw Error('Invalid project path: '+path);
}

function add(project,path,blob) {
  validate(path);
  const {files,dirs} = project;
  const parts = path.split('/');
  if (files.has(path) || (blob && dirs.has(path))) throw Error('Duplicate path: '+path);
  parts.pop();
  let parent = '';
  for (const part of parts) {
    parent = parent ? parent+'/'+part : part;
    if (files.has(parent)) throw Error('Invalid directory: '+parent);
    dirs.add(parent);
  }
  if (blob) files.set(path,blob);
  else dirs.add(path);
}

function empty(root) {
  return {id:Array.from(crypto.getRandomValues(new Uint32Array(4))).join("-"),root,files:new Map(),dirs:new Set()};
}

async function fromFolder(list) {
  const project = empty(list[0].webkitRelativePath.split('/')[0]);
  let total = 0;
  for (const file of list) {
    const parts = file.webkitRelativePath.split('/').slice(1);
    const path = parts.join('/');
    if (parts.some(p=>p.startsWith('.')) || path.toLowerCase()==='program.dcb') continue;
    total += file.size;
    if (total > limit) throw Error('Project exceeds 256 MiB');
    // Copy disk-backed files before storing them so later disk edits cannot
    // invalidate an imported project.
    add(project,path,new Blob([await file.arrayBuffer()]));
  }
  return project;
}

async function zipModule() {
  const zip = await import('./zip.js');
  zip.configure({useWebWorkers:false});
  return zip;
}

async function fromZip(file) {
  const {ZipReader,BlobReader,BlobWriter} = await zipModule();
  const reader = new ZipReader(new BlobReader(file));
  const project = empty(file.name.replace(/\.zip$/i,''));
  let total=0, count=0;
  try {
    for await (const item of reader.getEntriesGenerator()) {
      if (++count > 10000 || item.encrypted || (total+=item.uncompressedSize)>limit)
        throw Error('Unsupported ZIP or project exceeds 256 MiB / 10000 entries');
      const path = item.filename.replace(/\/$/,'');
      validate(path);
      if (path.startsWith('__MACOSX/')) continue;
      add(project,path,item.directory ? null :
        await item.getData(new BlobWriter(),{checkSignature:true}));
    }
    const comment = new TextDecoder().decode(reader.comment);
    if (comment.startsWith('BennuGD:')) project.entry=comment.slice(8);
  } finally {
    await reader.close();
  }
  // Unwrap a single enclosing folder only for third-party archives.
  const top = new Set([...project.files.keys(),...project.dirs].map(p=>p.split('/')[0]));
  if (!project.entry && top.size===1 && project.dirs.has([...top][0])) {
    const base=[...top][0];
    const nested=empty(base);
    for (const dir of project.dirs) if(dir!==base) add(nested,dir.slice(base.length+1),null);
    for (const [path,blob] of project.files) add(nested,path.slice(base.length+1),blob);
    return nested;
  }
  return project;
}

async function exportZip(project) {
  const {ZipWriter,BlobWriter,BlobReader}=await zipModule();
  const writer=new ZipWriter(new BlobWriter('application/zip'));
  for(const path of project.dirs) await writer.add(path+'/',null,{directory:true});
  for(const [path,blob] of project.files) await writer.add(path,new BlobReader(blob));
  const result=await writer.close(encoder.encode('BennuGD:'+project.entry));
  const link=document.createElement('a');
  link.download=project.root+'.zip';
  link.href=URL.createObjectURL(result);
  link.click();
  setTimeout(()=>URL.revokeObjectURL(link.href),30000);
}

export function closeProject() {
  current=null;
  globalThis.bennuFiles=null;
  globalThis.bennuDirs=null;
}

export function update(files,entry,download=false,session) {
  if (!current) return Promise.reject(Error('Project closed'));
  const project = download ? {...current,files:new Map(current.files),dirs:new Set(current.dirs)} : current;
  for (const [path,blob] of files) project.files.set(path,blob);
  project.entry=entry;
  if(session) project.session=session;
  if (download) return exportZip(project);
  return persist(current);
}

export function create(path,blob) {
  if (current.dirs.has(path)) throw Error("Duplicate directory");
  add(current,path,blob);
  return persist(current);
}

// Build a replacement tree first. A collision must leave the original intact.
export function relocate(source,target,entry) {
  const folder=current.dirs.has(source);
  if (!folder && !current.files.has(source)) throw Error('Unknown path');
  const inside=p=>p===source || (folder && p.startsWith(source+'/'));
  const moved=p=>inside(p) ? target+p.slice(source.length) : p;
  if (target) {
    validate(target);
    if (inside(target) || current.files.has(target) || current.dirs.has(target))
      throw Error('Invalid destination');
  } else if (inside(entry)) throw Error('Select another main program first');
  const next={...current,files:new Map(),dirs:new Set(),entry:moved(entry)};
  for(const path of current.dirs)
    if(target || !inside(path)) add(next,moved(path),null);
  for(const [path,blob] of current.files)
    if(target || !inside(path)) add(next,moved(path),blob);
  current=next;
  globalThis.bennuFiles=next.files;
  globalThis.bennuDirs=next.dirs;
}

export function library(labels,accept,folderFiles=null) {
  const dialog=document.createElement('dialog');
  dialog.style.cssText='font:16px system-ui;color:#192635;border:1px solid #99aabb;border-radius:8px;width:min(520px,85vw);padding:22px;box-shadow:0 8px 44px #0004';
  const element=(tag,text,parent=dialog)=>{
    const node=document.createElement(tag);
    node.textContent=text;
    parent.append(node);
    return node;
  };
  const heading=element('h3',labels.projects);
  heading.style.marginTop='0';
  const actions=element('div','');
  actions.style.cssText='display:flex;gap:8px;flex-wrap:wrap';
  const message=element('p','');
  message.style.color='#ab321d';
  const list=element('div','');
  list.style.cssText='max-height:36vh;overflow:auto;margin:12px 0';
  const error=e=>{message.textContent=String(e);};
  async function open(load) {
    dialog.inert=true;
    try {
      const project=await load();
      const sources=[...project.files.keys()].filter(p=>/\.prg$/i.test(p)).sort();
      if(!sources.length) throw Error(labels.noPrg);
      if(!sources.includes(project.entry))
        project.entry=sources.find(p=>/^main\.prg$/i.test(p)) || sources[0];
      const paths=[...project.files.keys(),...Array.from(project.dirs,p=>p+'/')].sort();
      const sourcesByPath=new Map();
      for (const [path,blob] of project.files) {
        if (/\.(inc|prg)$/i.test(path) && blob.size<=16*1024*1024)
          sourcesByPath.set(path,new Uint8Array(await blob.arrayBuffer()));
      }
      if (!dialog.open || !accept([project.root,paths,project.entry,project.session || {}],sourcesByPath)) return;
      current=project;
      globalThis.bennuFiles=project.files;
      globalThis.bennuDirs=project.dirs;
      dialog.close();
      persist(project).catch(e=>alert(labels.saveError+' '+e));
    } catch(e){error(e);}
    finally {dialog.inert=false;}
  }
  function button(parent,text,click) {
    const b=element('button',text,parent);
    b.style.cssText='font:inherit;padding:7px 12px;cursor:pointer;border:1px solid #a9bacb;border-radius:4px;background:#f2f6fa;color:#193753';
    b.onclick=click;
    return b;
  }
  function pick(folder) {
    const input=document.createElement('input');
    input.type='file';
    if(folder) input.webkitdirectory=true;
    else input.accept='.zip';
    input.onchange=()=>{if(input.files.length)open(()=>folder?fromFolder(input.files):fromZip(input.files[0]));};
    input.click();
  }
  button(actions,labels.folder,()=>pick(true));
  button(actions,labels.zip,()=>pick(false));
  function createProject(name) {
    return open(()=>{
      const project=empty(name);
      for (const dir of labels.directories) add(project,dir,null);
      add(project,'main.prg',new Blob([labels.mainSource],{type:'text/plain'}));
      return project;
    });
  }
  button(actions,labels.newProject,()=>{
    const name=prompt(labels.newProject)?.trim();
    if(name)createProject(name);
  });
  button(dialog,labels.close,()=>dialog.close());
  dialog.onclose=()=>dialog.remove();
  document.body.append(dialog);
  dialog.showModal();
  if (labels.createName) return createProject(labels.createName);
  if (folderFiles) return open(()=>fromFolder(folderFiles));
  read('catalog').then(rows=>{
    for(const {id,root,entry,updated} of rows.sort((a,b)=>b.updated-a.updated)){
      const b=button(list,root+'  ·  '+entry+'  ·  '+new Date(updated).toLocaleString(),
        ()=>open(()=>read('projects',id)));
      b.style.cssText+=';width:100%;text-align:left;margin:3px 0;overflow-wrap:anywhere';
    }
  }).catch(error);
}
