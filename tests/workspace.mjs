// Exercise the project model without Qt. The browser test covers IndexedDB.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
const source=readFileSync(new URL('../web/bennu/projects.js',import.meta.url),'utf8');
const moduleSource=source+'\nexport function fixture(){current=empty("demo");for(const p of ["main.prg","src/a.inc","src/lib/b.inc","other/a.inc"])add(current,p,new Blob([p]));return current;}';
const {fixture,relocate}=await import('data:text/javascript;base64,'+Buffer.from(moduleSource).toString('base64'));
const original=fixture();
for (const [from,to] of [['src','src/lib/test'],['src','other'],['main.prg',''],['src/a.inc','other/a.inc'],['src/a.inc','../a.inc']]) {
  assert.throws(()=>relocate(from,to,'main.prg'));
}
relocate('src','scripts','main.prg');
assert.equal(bennuFiles.get('scripts/lib/b.inc'),original.files.get('src/lib/b.inc'));
assert(!bennuDirs.has('src'));
assert.throws(()=>relocate('scripts','','scripts/a.inc'));
relocate('scripts/lib','other/lib','main.prg');
assert(bennuFiles.has('other/lib/b.inc'));
relocate('scripts','','main.prg');
assert(!bennuFiles.has('scripts/a.inc'));
assert(bennuFiles.has('other/a.inc'));
