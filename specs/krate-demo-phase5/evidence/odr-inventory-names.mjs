// Krate Demo Phase 5, FR-140 (odr.md addendum). Lists every class / struct / union / enum / alias name declared in the Phase 5 host and fixture sources that the
// ODR record (specs/krate-demo-phase5/evidence/odr.md) does not name yet, then greps the scanned trees for type
// declarations of each such name. Read-only. Usage: node odr-inventory-names.mjs <repo root>
import fs from 'node:fs';
import path from 'node:path';

const root = process.argv[2];
const odr = fs.readFileSync(path.join(root, 'specs/krate-demo-phase5/evidence/odr.md'), 'utf8');
const recorded = new Set([...odr.matchAll(/^\| `([A-Za-z_][A-Za-z0-9_:]*)` \|/gm)].map((m) => m[1]));

const sourceDirs = ['apps/krate-demo/host/src', 'apps/krate-demo/host/tests'];
const fixtureFiles = [
  'apps/krate-demo/fixture-plugin/src/fixture_received_record.h',
  'apps/krate-demo/fixture-plugin/src/fixture_processor.cpp',
  'apps/krate-demo/fixture-plugin/src/fixture_processor.h',
  'apps/krate-demo/fixture-plugin/tests/fixture_voice_test.cpp',
  'apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp',
  'apps/krate-demo/fixture-plugin/tests/fixture_test_support.h',
];
const files = [];
for (const dir of sourceDirs) {
  for (const name of fs.readdirSync(path.join(root, dir))) {
    if (/\.(h|hpp|cpp)$/.test(name)) files.push(`${dir}/${name}`);
  }
}
files.push(...fixtureFiles);

const declRe = /^\s*(?:template\s*<[^>]*>\s*)?(?:(?:class|struct|union)\s+(?:alignas\([^)]*\)\s+)?([A-Za-z_]\w*)\s*(?:final\s*)?(?:[:{;]|$)|enum\s+(?:class\s+|struct\s+)?([A-Za-z_]\w*)\s*(?::\s*[\w:]+\s*)?(?:[{;]|$)|using\s+([A-Za-z_]\w*)\s*=)/;
const declared = new Map(); // name -> [file:line text]
for (const file of files) {
  const lines = fs.readFileSync(path.join(root, file), 'utf8').split(/\r?\n/);
  lines.forEach((text, i) => {
    if (/^\s*(\/\/|\*)/.test(text) || /\bfriend\b/.test(text)) return;
    const m = declRe.exec(text);
    if (!m) return;
    const name = m[1] ?? m[2] ?? m[3];
    if (!name || recorded.has(name)) return;
    if (!declared.has(name)) declared.set(name, []);
    declared.get(name).push(`${file}:${i + 1} \`${text.trim()}\``);
  });
}

// Every type declaration of each name in the scanned trees (rule-11 grep roots), outside node_modules.
const scanRoots = ['dsp', 'plugins', 'tests', 'tools', 'apps'];
const scanned = [];
const walk = (dir) => {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (entry.name === 'node_modules' || entry.name.startsWith('.')) continue;
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walk(full);
    else if (/\.(h|hpp|cpp)$/.test(entry.name)) scanned.push(full);
  }
};
for (const r of scanRoots) walk(path.join(root, r));
const texts = scanned.map((f) => [path.relative(root, f).split(path.sep).join('/'), fs.readFileSync(f, 'utf8').split(/\r?\n/)]);

const out = [];
for (const [name, own] of [...declared].sort((a, b) => a[0].localeCompare(b[0]))) {
  const nameDecl = new RegExp(`^\\s*(?:template\\s*<[^>]*>\\s*)?(?:(?:class|struct|union)\\s+(?:alignas\\([^)]*\\)\\s+)?${name}\\s*(?:final\\s*)?(?:[:{;]|$)|enum\\s+(?:class\\s+|struct\\s+)?${name}\\b|using\\s+${name}\\s*=|typedef\\b.*\\b${name}\\s*;)`);
  const ownSet = new Set(own.map((o) => o.split(' ')[0]));
  const others = [];
  for (const [rel, lines] of texts) {
    lines.forEach((text, i) => {
      if (/\bfriend\b/.test(text) || /^\s*(\/\/|\*)/.test(text)) return;
      if (nameDecl.test(text) && !ownSet.has(`${rel}:${i + 1}`)) others.push(`${rel}:${i + 1} \`${text.trim()}\``);
    });
  }
  out.push({ name, own, others });
}
console.log(JSON.stringify(out, null, 1));
