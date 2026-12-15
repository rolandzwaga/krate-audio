#!/usr/bin/env node
'use strict';
// Krate Demo Phase 2, T022: FR-082 and Cross-Cutting "No AI inside".
// Fails if the contracts lockfile lists a package outside the Ajv closure, if any package name looks like an AI,
// speech or MCP dependency, or if a .js / .mjs file under apps/krate-demo/contracts/presentation/ imports a network
// module or calls fetch( outside a comment.
//   node specs/krate-demo-phase2/evidence/check-no-ai-no-network.js              real run, writes records/no-ai-no-network.md
//   node specs/krate-demo-phase2/evidence/check-no-ai-no-network.js --self-test  planted in-memory inputs, writes nothing

const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const REPO = path.resolve(__dirname, '..', '..', '..');
const LOCKFILE = 'apps/krate-demo/contracts/package-lock.json';
const SOURCE_DIR = 'apps/krate-demo/contracts/presentation';
const RECORD = path.join(__dirname, 'records', 'no-ai-no-network.md');

const ALLOWED = new Set(['ajv', 'fast-deep-equal', 'fast-uri', 'json-schema-traverse', 'require-from-string']);
const AI_NAME = /openai|anthropic|langchain|ollama|mistral|cohere|gemini|speech|tts|mcp/i;
const NET_MODULES = new Set(['http', 'https', 'net', 'tls', 'dgram']);
// import x from 'm' / export ... from 'm' / import 'm' / import('m') / require('m')
const IMPORT_RE = /(?:\bfrom\s*|\bimport\s*\(?\s*|\brequire\s*\(\s*)(['"`])([^'"`\n]+)\1/g;
const FETCH_RE = /\bfetch\s*\(/g;

// Lockfile: returns findings [{ rule, where, detail }].
function checkLockfile(lockText) {
  const findings = [];
  let lock;
  try {
    lock = JSON.parse(lockText);
  } catch (e) {
    return [{ rule: 'lockfile', where: LOCKFILE, detail: `not JSON: ${e.message}` }];
  }
  if (!lock.packages || typeof lock.packages !== 'object') {
    return [{ rule: 'lockfile', where: LOCKFILE, detail: 'no "packages" map (lockfileVersion 3 expected)' }];
  }
  for (const [key, entry] of Object.entries(lock.packages)) {
    if (key === '') continue; // the contracts package itself
    const idx = key.lastIndexOf('node_modules/');
    const names = new Set([idx >= 0 ? key.slice(idx + 'node_modules/'.length) : key]);
    if (entry && typeof entry.name === 'string') names.add(entry.name); // npm alias
    for (const name of names) {
      if (!ALLOWED.has(name)) {
        findings.push({ rule: 'allow-list', where: key, detail: `package "${name}" is outside the Ajv closure` });
      }
      if (AI_NAME.test(name)) {
        findings.push({ rule: 'ai-name', where: key, detail: `package "${name}" matches ${AI_NAME}` });
      }
    }
  }
  return findings;
}

// Replaces comments with spaces (newlines kept), leaving string and template literals intact.
function stripComments(src) {
  let out = '';
  let i = 0;
  let quote = null;
  while (i < src.length) {
    const c = src[i];
    const n = src[i + 1];
    if (quote) {
      out += c;
      if (c === '\\' && i + 1 < src.length) {
        out += n;
        i += 2;
        continue;
      }
      if (c === quote) quote = null;
      i++;
    } else if (c === '/' && n === '/') {
      while (i < src.length && src[i] !== '\n') {
        out += ' ';
        i++;
      }
    } else if (c === '/' && n === '*') {
      const end = src.indexOf('*/', i + 2);
      const stop = end < 0 ? src.length : end + 2;
      for (; i < stop; i++) out += src[i] === '\n' ? '\n' : ' ';
    } else {
      if (c === '"' || c === "'" || c === '`') quote = c;
      out += c;
      i++;
    }
  }
  return out;
}

function lineOf(text, index) {
  return text.slice(0, index).split('\n').length;
}

// One source file: returns findings.
function checkSource(relPath, src) {
  const findings = [];
  const code = stripComments(src);
  for (const m of code.matchAll(IMPORT_RE)) {
    const spec = m[2];
    const bare = spec.startsWith('node:') ? spec.slice('node:'.length) : spec;
    if (NET_MODULES.has(bare)) {
      findings.push({ rule: 'net-import', where: `${relPath}:${lineOf(code, m.index)}`, detail: `imports "${spec}"` });
    }
  }
  for (const m of code.matchAll(FETCH_RE)) {
    findings.push({ rule: 'fetch', where: `${relPath}:${lineOf(code, m.index)}`, detail: 'calls fetch( outside a comment' });
  }
  return findings;
}

function listSources(absDir) {
  const out = [];
  for (const ent of fs.readdirSync(absDir, { withFileTypes: true })) {
    const p = path.join(absDir, ent.name);
    if (ent.isDirectory()) out.push(...listSources(p));
    else if (/\.(m?js)$/.test(ent.name)) out.push(p);
  }
  return out.sort();
}

function selfTest() {
  let failed = 0;
  const expect = (label, ok) => {
    console.log(`${ok ? 'PASS' : 'FAIL'}  ${label}`);
    if (!ok) failed++;
  };

  const cleanLock = JSON.stringify({
    lockfileVersion: 3,
    packages: {
      '': { name: 'krate-demo-contracts' },
      'node_modules/ajv': { version: '8.20.0' },
      'node_modules/fast-deep-equal': {},
      'node_modules/fast-uri': {},
      'node_modules/json-schema-traverse': {},
      'node_modules/require-from-string': {},
    },
  });
  expect('control: the Ajv closure lockfile passes', checkLockfile(cleanLock).length === 0);

  const planted = JSON.parse(cleanLock);
  planted.packages['node_modules/openai'] = { version: '4.0.0' };
  const lockFindings = checkLockfile(JSON.stringify(planted));
  expect('plant: node_modules/openai reported by the allow-list',
    lockFindings.some((f) => f.rule === 'allow-list' && f.where === 'node_modules/openai'));
  expect('plant: node_modules/openai reported by the AI-name pattern',
    lockFindings.some((f) => f.rule === 'ai-name' && f.where === 'node_modules/openai'));

  const cleanSrc = "import Ajv from 'ajv';\n// fetch('x') in a comment\n/* import http from 'node:http'; */\nconst s = 'net';\n";
  expect('control: a clean source (fetch and http only in comments) passes', checkSource('clean.mjs', cleanSrc).length === 0);

  const srcFindings = checkSource('planted.mjs', "const a = 1;\nimport http from 'node:http';\n");
  expect("plant: import http from 'node:http' reported at line 2",
    srcFindings.some((f) => f.rule === 'net-import' && f.where === 'planted.mjs:2'));

  const fetchFindings = checkSource('fetch.js', "const r = fetch('https://example.invalid');\n");
  expect('plant: fetch( outside a comment reported', fetchFindings.some((f) => f.rule === 'fetch'));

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
  const findings = [];
  const lockAbs = path.join(REPO, LOCKFILE);
  let packageCount = 0;
  if (!fs.existsSync(lockAbs)) {
    findings.push({ rule: 'lockfile', where: LOCKFILE, detail: 'missing' });
  } else {
    const text = fs.readFileSync(lockAbs, 'utf8');
    try {
      packageCount = Object.keys(JSON.parse(text).packages || {}).filter((k) => k !== '').length;
    } catch {
      // checkLockfile reports the parse error
    }
    findings.push(...checkLockfile(text));
  }

  const dirAbs = path.join(REPO, SOURCE_DIR);
  let sources = [];
  if (!fs.existsSync(dirAbs)) {
    findings.push({ rule: 'sources', where: SOURCE_DIR, detail: 'directory missing (a vacuous scan is not a pass)' });
  } else {
    sources = listSources(dirAbs);
    if (sources.length === 0) {
      findings.push({ rule: 'sources', where: SOURCE_DIR, detail: 'no .js / .mjs file (a vacuous scan is not a pass)' });
    }
    for (const abs of sources) {
      const rel = path.relative(REPO, abs).split(path.sep).join('/');
      findings.push(...checkSource(rel, fs.readFileSync(abs, 'utf8')));
    }
  }

  const verdict = findings.length === 0 ? 'PASS' : 'FAIL';
  const lines = [
    '# No AI, no network record (T022 script, FR-082, Cross-Cutting "No AI inside")',
    '',
    `**Date:** ${new Date().toISOString()} · **Commit:** \`${gitHead()}\` · **Script:** ` +
      '`specs/krate-demo-phase2/evidence/check-no-ai-no-network.js`',
    '',
    '| Check | Scope | Verdict |',
    '|---|---|---|',
    `| Lockfile packages within {${[...ALLOWED].join(', ')}} | \`${LOCKFILE}\`, ${packageCount} packages | ` +
      `${findings.some((f) => f.rule === 'allow-list' || f.rule === 'lockfile') ? 'FAIL' : 'PASS'} |`,
    `| No package name matches \`${String(AI_NAME).replace(/\|/g, '\\|')}\` | same | ${findings.some((f) => f.rule === 'ai-name') ? 'FAIL' : 'PASS'} |`,
    `| No import of ${[...NET_MODULES].map((m) => `\`${m}\` / \`node:${m}\``).join(', ')} | \`${SOURCE_DIR}/\`, ` +
      `${sources.length} files | ${findings.some((f) => f.rule === 'net-import' || f.rule === 'sources') ? 'FAIL' : 'PASS'} |`,
    `| No \`fetch(\` outside a comment | same | ${findings.some((f) => f.rule === 'fetch') ? 'FAIL' : 'PASS'} |`,
    '',
    `**Overall:** ${verdict}`,
    '',
  ];
  if (findings.length > 0) {
    lines.push('## Findings', '', '| Rule | Where | Detail |', '|---|---|---|');
    for (const f of findings) lines.push(`| ${f.rule} | \`${f.where}\` | ${f.detail} |`);
    lines.push('');
  }
  if (sources.length > 0) {
    lines.push('## Files scanned', '');
    for (const abs of sources) lines.push(`- \`${path.relative(REPO, abs).split(path.sep).join('/')}\``);
    lines.push('');
  }
  fs.mkdirSync(path.dirname(RECORD), { recursive: true });
  fs.writeFileSync(RECORD, lines.join('\n'));

  for (const f of findings) console.log(`FAIL  [${f.rule}] ${f.where}: ${f.detail}`);
  console.log(`${verdict}: ${packageCount} packages, ${sources.length} source files; record ${path.relative(REPO, RECORD)}`);
  process.exit(findings.length === 0 ? 0 : 1);
}

if (process.argv.includes('--self-test')) selfTest();
else realRun();
