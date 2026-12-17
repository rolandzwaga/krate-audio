// Krate Demo Phase 5, FR-140 (odr.md addendum). For each name odr-inventory-names.mjs reported, the scope of each of its Phase 5 declarations (named namespaces,
// anonymous namespace, enclosing class, function body) and whether the declaring line already existed at HEAD
// (a pre-Phase-5 name). Read-only. Usage: node odr-inventory-scope.mjs <repo root> <names.json>
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';

const [root, namesFile] = process.argv.slice(2);
const names = JSON.parse(fs.readFileSync(namesFile, 'utf8'));

// Text with comments and string / char literals blanked, line structure kept.
function strip(text) {
  let out = '';
  for (let i = 0; i < text.length; ) {
    const two = text.slice(i, i + 2);
    if (two === '//') { while (i < text.length && text[i] !== '\n') { out += ' '; i++; } continue; }
    if (two === '/*') { const end = text.indexOf('*/', i + 2); const stop = end < 0 ? text.length : end + 2; for (; i < stop; i++) out += text[i] === '\n' ? '\n' : ' '; continue; }
    if (text.startsWith('R"', i)) { const open = text.indexOf('(', i); const delim = text.slice(i + 2, open); const close = text.indexOf(`)${delim}"`, open); const stop = close < 0 ? text.length : close + delim.length + 2; for (; i < stop; i++) out += text[i] === '\n' ? '\n' : ' '; continue; }
    if (text[i] === '"' || text[i] === "'") { const q = text[i]; out += ' '; i++; while (i < text.length && text[i] !== q) { if (text[i] === '\\') { out += ' '; i++; } out += text[i] === '\n' ? '\n' : ' '; i++; } out += ' '; i++; continue; }
    out += text[i]; i++;
  }
  return out;
}

// The scope stack at the start of every line.
function scopesByLine(text) {
  const s = strip(text);
  const stack = [];
  const result = [[]];
  let since = 0; // start of the text since the last ; { }
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (c === '\n') { result.push(stack.slice()); continue; }
    if (c === '{') {
      const head = s.slice(since, i).replace(/\s+/g, ' ').trim();
      let m;
      if ((m = /(?:^|\s)namespace\s*([\w:]*)\s*$/.exec(head))) stack.push(m[1] ? `ns:${m[1]}` : 'ns:<anonymous>');
      else if ((m = /(?:^|\s)(?:class|struct|union)\s+(?:alignas\([^)]*\)\s+)?(\w+)[^()]*$/.exec(head)) && !/=\s*$/.test(head)) stack.push(`type:${m[1]}`);
      else if ((m = /(?:^|\s)enum\s+(?:class\s+|struct\s+)?(\w+)/.exec(head))) stack.push(`type:${m[1]}`);
      else stack.push(/\)\s*(const\s*)?(noexcept\s*)?(override\s*)?(->\s*[\w:<>]+\s*)?$|\b(try|else|do)\s*$|\]\s*$|\)\s*mutable\s*$/.test(head) ? 'body' : 'brace');
      since = i + 1;
    } else if (c === '}') { stack.pop(); since = i + 1; }
    else if (c === ';') since = i + 1;
  }
  return result;
}

function describe(stack) {
  if (stack.includes('body')) return 'function-local (no linkage)';
  const ns = stack.filter((e) => e.startsWith('ns:')).map((e) => e.slice(3));
  const types = stack.filter((e) => e.startsWith('type:')).map((e) => e.slice(5));
  const nsText = ns.join('::') || '<global>';
  if (ns.includes('<anonymous>')) return `anonymous namespace in ${nsText} (internal linkage)` + (types.length ? `, nested in ${types.join('::')}` : '');
  if (types.length) return `nested: ${nsText}::${types.join('::')}`;
  return `namespace scope: ${nsText}`;
}

const cache = new Map();
const headCache = new Map();
const headText = (file) => {
  if (!headCache.has(file)) {
    let text = null;
    try { text = execFileSync('git', ['show', `HEAD:${file}`], { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }); } catch { text = null; }
    headCache.set(file, text);
  }
  return headCache.get(file);
};

const rows = [];
for (const { name, own, others } of names) {
  const decls = own.map((entry) => {
    const [loc] = entry.split(' ');
    const at = loc.lastIndexOf(':');
    const file = loc.slice(0, at);
    const line = Number(loc.slice(at + 1));
    if (!cache.has(file)) cache.set(file, { text: fs.readFileSync(path.join(root, file), 'utf8') });
    const entryCache = cache.get(file);
    entryCache.scopes ??= scopesByLine(entryCache.text);
    const lineText = entryCache.text.split(/\r?\n/)[line - 1].trim();
    const head = headText(file);
    const existedAtHead = head !== null && head.split(/\r?\n/).some((l) => l.trim() === lineText);
    return { loc, scope: describe(entryCache.scopes[line - 1] ?? []), existedAtHead };
  });
  rows.push({ name, decls, others });
}
console.log(JSON.stringify(rows, null, 1));
