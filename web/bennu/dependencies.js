// Advisory only. The compiler resolves macros, conditionals and search paths.
export function checkDependencies(sources, entry, files, warn) {
  const visited = new Set();
  const directory = path => path.slice(0, path.lastIndexOf('/') + 1);
  function clean(path) {
    const parts = [];
    for (const part of path.replaceAll('\\','/').split('/')) {
      if (part === '.' || !part) continue;
      if (part === '..' && parts.length) parts.pop();
      else parts.push(part);
    }
    return parts.join('/');
  }
  const pending = [entry];
  while (pending.length) {
    const path = pending.pop();
    if (visited.has(path) || !sources.has(path)) continue;
    visited.add(path);
    const code = sources.get(path).replace(/"[^"\n]*"|'[^'\n]*'|\/\/[^\n]*|\/\*[\s\S]*?\*\//g,
      token => token.startsWith('/') ? token.replace(/[^\n]/g,' ') : token);
    const lines = code.split('\n');
    for (const [i,line] of lines.entries()) {
      const references = /\b(include\s*|load_(?:map|png|jpg|fpg|fnt|wav|song|pal)\s*\(\s*)["']([^"']+)["']/gi;
      for (const [,kind,name] of line.matchAll(references)) {
        const include = /^include/i.test(kind);
        const roots = include ? ['', directory(path), directory(entry)] : [''];
        const found = roots.map(root => clean(root+name)).find(file => files.has(file));
        if (!found) warn(path+':'+(i+1)+': warning: '+name+' (not found)');
        else if (include) pending.push(found);
      }
    }
  }
}
