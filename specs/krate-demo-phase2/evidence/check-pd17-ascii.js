#!/usr/bin/env node
'use strict';
// Krate Demo Phase 2, T022: the PD17 ASCII check (plan.md PD17).
// Reads the Presentation API header and both test TUs as bytes and fails on any byte above 0x7F, any \u or \U
// followed by a hex digit, or any u8" literal (shared_tests builds without /utf-8 on MSVC).
//   node specs/krate-demo-phase2/evidence/check-pd17-ascii.js              real run, writes records/pd17-ascii.md
//   node specs/krate-demo-phase2/evidence/check-pd17-ascii.js --self-test  planted in-memory inputs, writes nothing

const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const REPO = path.resolve(__dirname, '..', '..', '..');
const FILES = [
  'plugins/shared/src/presentation/presentation_contract.h',
  'plugins/shared/tests/test_presentation_contract.cpp',
  'plugins/shared/tests/presentation_contract_isolation.cpp',
];
const RECORD = path.join(__dirname, 'records', 'pd17-ascii.md');

const RULES = [
  { id: 'non-ascii', title: 'No byte above `0x7F`' },
  { id: 'unicode-escape', title: 'No `\\u` / `\\U` followed by a hex digit' },
  { id: 'u8-literal', title: 'No `u8"` literal' },
];
const UNICODE_ESCAPE_RE = /\\[uU][0-9A-Fa-f]/g;
const U8_RE = /u8R?"/g;

// One file's bytes: returns findings [{ rule, line, detail }].
function checkBytes(buf) {
  const findings = [];
  let line = 1;
  for (let i = 0; i < buf.length; i++) {
    if (buf[i] === 0x0a) line++;
    else if (buf[i] > 0x7f) {
      findings.push({ rule: 'non-ascii', line, detail: `byte 0x${buf[i].toString(16).toUpperCase()} at offset ${i}` });
    }
  }
  // latin1 maps each byte to one char, so offsets and lines match the bytes.
  const text = buf.toString('latin1');
  const lineAt = (idx) => text.slice(0, idx).split('\n').length;
  for (const m of text.matchAll(UNICODE_ESCAPE_RE)) {
    findings.push({ rule: 'unicode-escape', line: lineAt(m.index), detail: `\`${m[0]}\`` });
  }
  for (const m of text.matchAll(U8_RE)) {
    findings.push({ rule: 'u8-literal', line: lineAt(m.index), detail: `\`${m[0]}\`` });
  }
  return findings;
}

function selfTest() {
  let failed = 0;
  const expect = (label, ok) => {
    console.log(`${ok ? 'PASS' : 'FAIL'}  ${label}`);
    if (!ok) failed++;
  };
  const has = (findings, rule) => findings.some((f) => f.rule === rule);

  const clean = Buffer.from('// ascii only\nconst char* s = "\\xC3\\xA9";\nauto t = u"x";\n', 'latin1');
  expect('control: hex byte escapes and plain ASCII pass', checkBytes(clean).length === 0);

  const bytes = Buffer.concat([Buffer.from('const char* s = "', 'latin1'), Buffer.from([0xc3, 0xa9]), Buffer.from('";\n')]);
  expect('plant: the bytes C3 A9 reported', has(checkBytes(bytes), 'non-ascii'));

  expect('plant: the text "\\u00e9" reported', has(checkBytes(Buffer.from('auto s = "\\u00e9";\n', 'latin1')), 'unicode-escape'));
  expect('plant: the text "\\U000000e9" reported', has(checkBytes(Buffer.from('auto s = "\\U000000e9";\n', 'latin1')), 'unicode-escape'));

  expect('plant: the text u8"x" reported', has(checkBytes(Buffer.from('auto s = u8"x";\n', 'latin1')), 'u8-literal'));

  console.log(failed === 0 ? 'SELF-TEST GREEN' : `SELF-TEST RED (${failed} failed)`);
  process.exit(failed === 0 ? 0 : 1);
}

function gitHead() {
  try {
    return execFileSync('git', ['rev-parse', 'HEAD'], { cwd: REPO, encoding: 'utf8' }).trim();
  } catch {
    return 'unknown';
  }
}

function realRun() {
  const perFile = [];
  for (const rel of FILES) {
    const abs = path.join(REPO, rel);
    if (!fs.existsSync(abs)) {
      perFile.push({ rel, size: 0, findings: [{ rule: 'missing', line: 0, detail: 'file missing' }] });
      continue;
    }
    const buf = fs.readFileSync(abs);
    perFile.push({ rel, size: buf.length, findings: checkBytes(buf) });
  }
  const all = perFile.flatMap((f) => f.findings.map((x) => ({ ...x, rel: f.rel })));
  const missing = all.some((f) => f.rule === 'missing');
  const ruleVerdict = (id) => (missing || all.some((f) => f.rule === id) ? 'FAIL' : 'PASS');
  const verdict = all.length === 0 ? 'PASS' : 'FAIL';

  const lines = [
    '# PD17 ASCII record (T022 script, plan.md PD17)',
    '',
    `**Date:** ${new Date().toISOString()} · **Commit:** \`${gitHead()}\` · **Script:** ` +
      '`specs/krate-demo-phase2/evidence/check-pd17-ascii.js`',
    '',
    '## Files read as bytes',
    '',
    '| File | Bytes |',
    '|---|---|',
    ...perFile.map((f) => `| \`${f.rel}\` | ${f.findings.some((x) => x.rule === 'missing') ? 'MISSING' : f.size} |`),
    '',
    '## Verdicts',
    '',
    '| Rule | Hits | Verdict |',
    '|---|---|---|',
    ...RULES.map((r) => `| ${r.title} | ${all.filter((f) => f.rule === r.id).length} | ${ruleVerdict(r.id)} |`),
    '',
    `**Overall:** ${verdict}`,
    '',
  ];
  if (all.length > 0) {
    lines.push('## Findings', '', '| Rule | Where | Detail |', '|---|---|---|');
    for (const f of all) lines.push(`| ${f.rule} | \`${f.rel}:${f.line}\` | ${f.detail} |`);
    lines.push('');
  }
  fs.mkdirSync(path.dirname(RECORD), { recursive: true });
  fs.writeFileSync(RECORD, lines.join('\n'));

  for (const f of all) console.log(`FAIL  [${f.rule}] ${f.rel}:${f.line}: ${f.detail}`);
  console.log(`${verdict}: ${FILES.length} files; record ${path.relative(REPO, RECORD)}`);
  process.exit(all.length === 0 ? 0 : 1);
}

if (process.argv.includes('--self-test')) selfTest();
else realRun();
