// Conditions, log fields and watches use the Qt expression parser, never JS eval.
export function remoteRules(evaluate, output) {
  let nextId = 1;
  const sources = new Map(), data = new Map();

  function rule(bp) {
    const hit = bp.hitCondition?.trim();
    const match = hit && /^(==|>=|%)?\s*([1-9]\d{0,14})$/.exec(hit);
    if (hit && !match) throw Error('Expected N, ==N, >=N or %N');
    const condition = bp.condition?.trim();
    if (condition?.length > 512) throw Error('Condition too long');
    const template = bp.logMessage;
    if (template != null && (template.length > 4096 ||
        /[{}]/.test(template.replace(/{{|}}|{[^{}]+}/g,'')))) throw Error('Invalid log message');
    const id = nextId++;
    let count = 0;
    return {id, matches(reverse) {
      if (!reverse) count++;
      if (match) {
        const n = Number(match[2]);
        if (match[1] === '%' ? count % n : match[1] === '>=' ? count < n : count !== n) return false;
      }
      if (condition) {
        const result = evaluate(condition);
        if (typeof result !== 'number') {
          output('Invalid breakpoint condition: '+condition,'stderr');
          return true;
        }
        if (!result) return false;
      }
      if (template == null) return true;
      if (!reverse) output(template.replace(/{{|}}|{([^{}]+)}/g,(token,expr) => {
        if (!expr) return token[0];
        if (expr.trim() === '$hit') return count;
        return evaluate(expr) ?? '?';
      }));
      return false;
    }};
  }

  function setSource(path, list, valid) {
    const lines = new Map();
    const breakpoints = list.map(bp => {
      const {line} = bp;
      try {
        if (!valid || !Number.isInteger(line) || line < 1) throw Error('Invalid source location');
        const item = rule(bp);
        if (!lines.has(line)) lines.set(line,[]);
        lines.get(line).push(item);
        return {line,id:item.id,verified:true};
      } catch (e) { return {line,verified:false,message:e.message}; }
    });
    if (lines.size) sources.set(path,lines);
    else sources.delete(path);
    return {breakpoints};
  }

  function matches(body, changes, reverse = false) {
    const {source,line} = body.bennu;
    const ids = [];
    for (const item of sources.get(source?.path)?.get(line) || [])
      if (item.matches(reverse)) ids.push(item.id);
    for (const key of changes) {
      const item = data.get(key);
      if (item?.matches(reverse)) ids.push(item.id);
    }
    return ids;
  }
  return {sources,data,rule,setSource,matches};
}
