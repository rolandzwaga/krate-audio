// odr-names-at-base.mjs -- FR-012 completion (specs/krate-demo-phase3 spec FR-012; evidence/records/odr-search.md).
// Lists every class / struct / enum name declared on an added line of the phase's C++ diff against the phase base,
// with the file:line that declares it, skipping the names the ODR record already lists, and runs the record's rule-9
// search for each one AT THE PHASE BASE (git grep -w over dsp plugins tests tools apps, *.h / *.hpp / *.cpp,
// node_modules excluded): the search as it read before the name was created.
//
// CLI: node specs/krate-demo-phase3/evidence/odr-names-at-base.mjs [base=a7bcea25]
// Output: JSON on stdout, one row per name: { name, where: [file:line], hits: [file:line:text] }.
// Reads only git objects and the record; writes nothing.

import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

const BASE = process.argv[2] ?? 'a7bcea25';
const RECORD = path.join(import.meta.dirname, 'records', 'odr-search.md');
const recordText = fs.readFileSync(RECORD, 'utf8').split('## Remediation')[0];
const git = (args) => execFileSync('git', args, { encoding: 'utf8', maxBuffer: 1 << 28 });

const diff = git(['diff', BASE, '-U0', '--', '*.h', '*.hpp', '*.cpp']);
const declRe = /^\s*(?:template\s*<[^>]*>\s*)?(?:class|struct|enum\s+class|enum\s+struct|enum)\s+(?:\[\[[^\]]*\]\]\s*)?([A-Za-z_]\w*)\s*(?:final\s*)?(?::(?!:)|\{|;|$)/;
const decls = new Map();
let file = null;
let line = 0;
for (const raw of diff.split('\n')) {
  if (raw.startsWith('+++ ')) { file = raw.slice(6); continue; }
  const hunk = raw.match(/^@@ -\d+(?:,\d+)? \+(\d+)(?:,\d+)? @@/);
  if (hunk) { line = Number(hunk[1]); continue; }
  if (!raw.startsWith('+')) continue;
  const text = raw.slice(1);
  const m = text.match(declRe);
  if (m && !text.trim().startsWith('//')) {
    if (!decls.has(m[1])) decls.set(m[1], []);
    decls.get(m[1]).push(`${file}:${line}`);
  }
  line++;
}

const rows = [];
for (const [name, where] of [...decls].sort(([a], [b]) => a.localeCompare(b))) {
  if (new RegExp(`\\b${name}\\b`).test(recordText)) continue;
  let hits = [];
  try {
    hits = git(['grep', '-nw', name, BASE, '--', 'dsp', 'plugins', 'tests', 'tools', 'apps'])
      .split('\n').filter(Boolean).map((h) => h.slice(BASE.length + 1))
      .filter((h) => !h.includes('/node_modules/') && /^[^:]+\.(?:h|hpp|cpp):/.test(h));
  } catch (e) {
    if (e.status !== 1) throw e;   // git grep exits 1 when nothing matches
  }
  rows.push({ name, where, hits });
}
console.log(JSON.stringify(rows, null, 1));
