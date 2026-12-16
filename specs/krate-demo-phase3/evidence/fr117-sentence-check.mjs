// SC-029 sentence grep (specs/krate-demo-phase3 tasks.md T016, FR-117; plan §3.10 first bullet).
// FR-117 removes, everywhere in this phase, the earlier boundary sentence about plugin-compiled presentation code and
// operating systems. This script scans the phase's spec, plan and tasks and specs/krate-demo/contracts/presentation-api.md,
// split into paragraphs and list items, for that sentence's two shapes. The patterns are assembled at run time from
// fragments (as plan §3.11 does for v0 remnants), so neither this file nor the task text that describes it matches.
// A hit is allowed only in a paragraph that names FR-117 or SC-029 (the rule text itself); any other hit prints
// file:line and the script exits 1.
//   node fr117-sentence-check.mjs              scan the four documents
//   node fr117-sentence-check.mjs --self-test  seeded documents in a temp directory it removes
// Reads no stdin, asks nothing.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { REPO_ROOT } from './lane-common.mjs';

const DOCUMENTS = [
  'specs/krate-demo-phase3/spec.md',
  'specs/krate-demo-phase3/plan.md',
  'specs/krate-demo-phase3/tasks.md',
  'specs/krate-demo/contracts/presentation-api.md',
];

const W = {
  verb: ['st', 'ay'].join(''),
  adj: ['port', 'able'].join(''),
  count: ['thr', 'ee'].join(''),
  os: ['O', 'S'].join(''),
  rule: ['FR', '117'].join('-'),
  sc: ['SC', '029'].join('-'),
};

// (1) the verb, with or without its -s, followed within three words by the adjective (at most two words between);
// (2) the number word followed by the abbreviation with a plural ending. Both case-insensitive.
export function patterns() {
  return [
    { name: `${W.verb}(s) .. ${W.adj}`, re: new RegExp(`\\b${W.verb}s?\\b(?:\\s+\\S+){0,2}?\\s+[^\\w\\s]*${W.adj}\\b`, 'gi') },
    { name: `${W.count} ${W.os}+plural`, re: new RegExp(`\\b${W.count}\\s+${W.os}(?:es|'?s)\\b`, 'gi') },
  ];
}

// Paragraphs and list items with the line each starts on. A blank line ends a block; a line that opens a list item
// (`-`, `*`, `+` or `N.` after optional indentation), a table row or a heading starts a new block.
export function splitBlocks(text) {
  const blocks = [];
  let current = null;
  text.split(/\r?\n/).forEach((line, i) => {
    if (line.trim() === '') {
      current = null;
      return;
    }
    if (current === null || /^\s*(?:[-*+]|\d+\.)\s/.test(line) || /^\s*\|/.test(line) || /^#{1,6}\s/.test(line)) {
      current = { line: i + 1, lines: [] };
      blocks.push(current);
    }
    current.lines.push(line);
  });
  return blocks;
}

// Every disallowed hit in one document's text: [{ line, pattern, excerpt }].
export function scanText(text) {
  const allowedBy = new RegExp(`\\b(?:${W.rule}|${W.sc})\\b`);
  const hits = [];
  for (const block of splitBlocks(text)) {
    const body = block.lines.join('\n');
    if (allowedBy.test(body)) continue;
    for (const { name, re } of patterns()) {
      for (const m of body.matchAll(re)) {
        const line = block.line + (body.slice(0, m.index).match(/\n/g)?.length ?? 0);
        hits.push({ line, pattern: name, excerpt: m[0].replace(/\s+/g, ' ') });
      }
    }
  }
  return hits;
}

function selfTest() {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p3-fr117-'));
  const failures = [];
  try {
    const shapeA = `plugin-compiled presentation code ${W.verb}s plain ${W.adj} C++`;
    const shapeB = `because the plugins ship on ${W.count} ${W.os}es`;
    const doc = [
      '# Seeded document',
      '',
      `- **${W.rule}.** The earlier boundary sentence, that ${shapeA} ${shapeB}, is removed.`,
      '',
      'A neutral paragraph that names nothing.',
      '',
      'An ordinary paragraph',
      `whose second line says ${shapeA},`,
      'and goes on.',
      '',
      `- an item: the build ${W.verb.toUpperCase()} ${W.adj.toUpperCase()} as before`,
      `  - a nested item without a rule id, ${W.count} ${W.os}'s apart`,
      `| row | ${W.sc} lists ${shapeB} |`,
      '',
    ].join('\n');
    const file = path.join(tmp, 'seeded.md');
    fs.writeFileSync(file, doc);
    const hits = scanText(fs.readFileSync(file, 'utf8'));
    const lines = hits.map((h) => h.line).sort((a, b) => a - b);
    const want = [8, 11, 12];
    if (JSON.stringify(lines) !== JSON.stringify(want)) failures.push(`hit lines ${JSON.stringify(lines)}, expected ${JSON.stringify(want)}`);

    const clean = `- **${W.rule}.** Presentation code is Windows-only and has no portability requirement.\n\nIt ${W.verb}s OFF in every product build; nothing ${W.adj} is claimed. Built ${W.count} times.\n`;
    if (scanText(clean).length !== 0) failures.push('a clean document reported a hit');

    if (scanText(fs.readFileSync(new URL(import.meta.url), 'utf8')).length !== 0) failures.push('this script matches itself');
  } catch (e) {
    failures.push(`threw: ${e.message}`);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
  if (failures.length > 0) {
    for (const f of failures) process.stderr.write(`self-test FAIL ${f}\n`);
    return false;
  }
  process.stdout.write('self-test PASS (allowed, forbidden, clean, self)\n');
  return true;
}

function scanTree(root) {
  let total = 0;
  for (const rel of DOCUMENTS) {
    const file = path.join(root, rel);
    if (!fs.existsSync(file)) {
      process.stdout.write(`${rel}: MISSING\n`);
      total += 1;
      continue;
    }
    const hits = scanText(fs.readFileSync(file, 'utf8'));
    for (const h of hits) process.stdout.write(`${rel}:${h.line}: [${h.pattern}] ${h.excerpt}\n`);
    total += hits.length;
  }
  process.stdout.write(total === 0 ? `clean: ${DOCUMENTS.length} documents\n` : `${total} finding(s)\n`);
  return total === 0;
}

const args = process.argv.slice(2);
if (args.length === 1 && args[0] === '--self-test') process.exitCode = selfTest() ? 0 : 1;
else if (args.length === 0) process.exitCode = scanTree(REPO_ROOT) ? 0 : 1;
else {
  process.stderr.write('usage: fr117-sentence-check.mjs [--self-test]\n');
  process.exitCode = 2;
}
