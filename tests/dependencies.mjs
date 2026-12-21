import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
const source = readFileSync(new URL('../web/bennu/dependencies.js', import.meta.url));
const { checkDependencies } = await import('data:text/javascript;base64,' + source.toString('base64'));
const sources = new Map([
  ['src/main.prg', 'include "lib/common.inc"\n// load_png("unused.png")'],
  ['src/lib/common.inc', 'include "../main.prg"\nload_png("gfx/p.png");\nload_wav("sfx/missing.wav");\ninclude "missing.inc"'],
  ['other.prg', 'include "ignored.inc"']
]);
const files = new Set([...sources.keys(), 'gfx/p.png']);
const warnings = [];
checkDependencies(sources, 'src/main.prg', files, msg => warnings.push(msg));
assert.deepEqual(warnings, [
  'src/lib/common.inc:3: warning: sfx/missing.wav (not found)',
  'src/lib/common.inc:4: warning: missing.inc (not found)'
]);
