// The v0-remnant check (Krate Demo Phase 3, T150; FR-074, SC-004; plan specs/krate-demo-phase3/plan.md §3.11 second
// bullet). No v0 identifier of the Presentation API may remain in the live trees once the contract is frozen as v1:
// the v0 URN segment, the v0 `$defs` names, and the v0 interface UUID in its C++ byte form, its contiguous text form
// and its DECLARE_CLASS_IID form.
//
// Every pattern is built at run time (the UUID from its 16 bytes held as decimal numbers), so neither this file nor
// its test matches the check. It reads only the five trees of FR-074, skips `node_modules` and `build` directories
// and binary files, skips the "Changes from v0" section of presentation-api.md, and never reads a
// `specs/krate-demo-phase*/` directory (history, not a live tree).
//
//   node apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs [repoRoot]
// exits 1 and prints `file:line: pattern` per hit, or exits 0.
// Built-ins only (node:fs, node:path); no network module.

import fs from 'node:fs';
import path from 'node:path';

export const SCAN_ROOTS = ['apps/krate-demo', 'plugins', 'tests', 'tools', 'specs/krate-demo/contracts'];

export const DOC_RELATIVE_PATH = 'specs/krate-demo/contracts/presentation-api.md';

const SKIPPED_SECTION_HEADING = 'Changes from v0';

const SKIPPED_DIRECTORY_NAMES = new Set(['node_modules', 'build']);

// The v0 kPresentationInterfaceUuid (plugins/shared/src/presentation/presentation_contract.h, v0 tree), in decimal.
export const V0_UUID_BYTES = Object.freeze([173, 248, 98, 168, 249, 10, 0, 31, 31, 171, 128, 71, 158, 223, 99, 87]);

const hex2 = (b) => b.toString(16).padStart(2, '0');

function buildPatterns() {
  const hex = V0_UUID_BYTES.map(hex2);
  const contiguous = hex.join('');
  // UUID text groups 8-4-4-4-12 hex digits; a hyphen is optional at each group boundary.
  const groups = [contiguous.slice(0, 8), contiguous.slice(8, 12), contiguous.slice(12, 16),
    contiguous.slice(16, 20), contiguous.slice(20)];
  // DECLARE_CLASS_IID(name, l1, l2, l3, l4): four 32-bit literals, each four bytes in order.
  const iid = [0, 8, 16, 24].map((i) => '0x' + contiguous.slice(i, i + 8));
  return [
    { name: 'urn', regex: new RegExp([':v', '0:'].join(''), 'g') },
    { name: 'def-name', regex: new RegExp('V' + '0"', 'g') },
    { name: 'uuid-cpp', regex: new RegExp(hex.map((h) => '0x' + h).join('\\s*,\\s*'), 'gi') },
    { name: 'uuid-contiguous', regex: new RegExp(groups.join('-?'), 'gi') },
    { name: 'uuid-iid', regex: new RegExp(iid.join('\\s*,\\s*'), 'gi') },
  ];
}

function* walk(dir) {
  let entries;
  try {
    entries = fs.readdirSync(dir, { withFileTypes: true });
  } catch (e) {
    if (e.code === 'ENOENT') return;
    throw e;
  }
  entries.sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
  for (const entry of entries) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      if (!SKIPPED_DIRECTORY_NAMES.has(entry.name)) yield* walk(full);
    } else if (entry.isFile()) {
      yield full;
    }
  }
}

// Blanks the "Changes from v0" section (its heading to the next level-1 or level-2 heading), keeping every line
// break so the line numbers of the rest stay true.
function blankSkippedSection(text) {
  const lines = text.split('\n');
  let inSection = false;
  for (let i = 0; i < lines.length; ++i) {
    const line = lines[i].replace(/\r$/, '');
    if (/^#{1,2}\s/.test(line)) inSection = line.replace(/^#{1,2}\s+/, '').trim() === SKIPPED_SECTION_HEADING;
    if (inSection) lines[i] = '';
  }
  return lines.join('\n');
}

function lineOf(text, index) {
  let line = 1;
  for (let i = text.indexOf('\n'); i !== -1 && i < index; i = text.indexOf('\n', i + 1)) ++line;
  return line;
}

/** Returns every v0 remnant under repoRoot's five trees: [{ file, line, pattern }], file repo-relative with '/'. */
export function scan(repoRoot) {
  const patterns = buildPatterns();
  const hits = [];
  for (const root of SCAN_ROOTS) {
    for (const full of walk(path.join(repoRoot, ...root.split('/')))) {
      const bytes = fs.readFileSync(full);
      if (bytes.includes(0)) continue; // binary
      const rel = path.relative(repoRoot, full).split(path.sep).join('/');
      let text = bytes.toString('utf8');
      if (rel === DOC_RELATIVE_PATH) text = blankSkippedSection(text);
      for (const { name, regex } of patterns) {
        regex.lastIndex = 0;
        for (const m of text.matchAll(regex)) hits.push({ file: rel, line: lineOf(text, m.index), pattern: name });
      }
    }
  }
  return hits;
}

if (process.argv[1] && path.resolve(process.argv[1]) === import.meta.filename) {
  const repoRoot = path.resolve(process.argv[2] ?? path.join(import.meta.dirname, '..', '..', '..', '..', '..'));
  const hits = scan(repoRoot);
  for (const h of hits) console.log(`${h.file}:${h.line}: v0 remnant (${h.pattern})`);
  if (hits.length > 0) {
    console.log(`${hits.length} v0 remnant(s) under ${SCAN_ROOTS.join(', ')}`);
    process.exit(1);
  }
  console.log('no v0 remnant');
}
