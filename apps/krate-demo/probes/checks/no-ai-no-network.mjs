// no-ai-no-network.mjs: the probes call no model, speech or MCP service and open no non-local connection
// (specs/krate-demo-phase1 FR-082, SC-007, plan §3.8, task T027). Node built-ins only.
//
// Usage: node no-ai-no-network.mjs [--self-test] [--repo <root>]
//   Scans apps/krate-demo/probes/ (.mjs .js .cpp .h .json CMakeLists.txt) and the .js / .mjs / .json files of
//   specs/krate-demo-phase1/evidence/, and (specs/krate-demo-phase3 plan §6, task T014) apps/krate-demo/fixture-plugin/
//   (.cpp .h .mjs CMakeLists.txt), plugins/shared/src/presentation/ (.cpp .h) and the .js / .mjs / .json files of
//   specs/krate-demo-phase3/evidence/ and specs/krate-demo-phase12/evidence/ (its FR-062, task T024). Prints each root
//   as `root: <path>` and each hit as `relPath:line: pattern (match)`; exits 1 on any hit, 0 when clean, 2 on a usage
//   error. --self-test runs the pattern table on in-memory fixtures and one caught and one clean file per Phase 3 and
//   Phase 12 root through scan() in a temporary repo it removes.
//
// Every rule reads code with comments stripped (lib/scan.mjs; strings are kept), so a doc URL in a comment is allowed.
// The tables below are built from fragments so this file does not match itself (tasks.md rule 5).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

import { scanFiles, stripComments } from './lib/scan.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const DEFAULT_REPO = path.resolve(HERE, '..', '..', '..', '..');

export const ROOTS = [
  { root: 'apps/krate-demo/probes', exts: ['.mjs', '.js', '.cpp', '.h', '.json', 'CMakeLists.txt'] },
  { root: 'specs/krate-demo-phase1/evidence', exts: ['.js', '.mjs', '.json'] },
  // Phase 3 (specs/krate-demo-phase3 plan §6 "Both Phase 1 checkers cover the new code"): the fixture plugin, the
  // Presentation API's shared code and the Phase 3 lane scripts and records.
  { root: 'apps/krate-demo/fixture-plugin', exts: ['.cpp', '.h', '.mjs', 'CMakeLists.txt'] },
  { root: 'plugins/shared/src/presentation', exts: ['.cpp', '.h'] },
  { root: 'specs/krate-demo-phase3/evidence', exts: ['.js', '.mjs', '.json'] },
  // Phase 12 (specs/krate-demo-phase12 FR-062, SC-023): its lane scripts and records.
  { root: 'specs/krate-demo-phase12/evidence', exts: ['.js', '.mjs', '.json'] },
];

// Model, speech and MCP package or SDK names (plan §3.8), matched as words in any case.
export const NAMES = Object.freeze([
  '@anthrop' + 'ic-ai', 'anthrop' + 'ic', 'open' + 'ai', '@modelcontext' + 'protocol', 'modelcontext' + 'protocol',
  'mcp' + '-server', 'lang' + 'chain', '@google/generative' + '-ai', 'oll' + 'ama', 'eleven' + 'labs', 'spe' + 'ech',
  't' + 'ts', 'text-to-sp' + 'eech', 'whis' + 'per',
]);

const LOOPBACK = '127.0.' + '0.1';
const LOCAL_URL_HOSTS = new Set([LOOPBACK, 'local' + 'host']);

const escapeRegExp = (s) => s.replace(/[.*+?^${}()|[\]\\/]/g, '\\$&');

// Every rule: { id, langs (null = every language), find(code) -> [{ index, match }] }.
function regexRule(id, source, flags, { langs = null, keep = () => true } = {}) {
  return {
    id,
    langs,
    find(code) {
      const out = [];
      for (const m of code.matchAll(new RegExp(source, `g${flags}`))) if (keep(m)) out.push({ index: m.index, match: m[0] });
      return out;
    },
  };
}

// The host of a URL: authority up to the first / ? #, after its last @, without a :port.
function urlHost(url) {
  const authority = url.slice(url.indexOf(':') + 3).split(/[/?#]/)[0];
  const hostPort = authority.slice(authority.lastIndexOf('@') + 1);
  if (hostPort.startsWith('[')) return hostPort.slice(0, hostPort.indexOf(']') + 1);
  return hostPort.split(':')[0];
}

// Text from `open` (an index just after `(`) to its matching `)`, skipping quoted strings. null when unbalanced.
function parenArgs(code, open) {
  let depth = 1;
  for (let i = open; i < code.length; i++) {
    const ch = code[i];
    if (ch === '"' || ch === "'" || ch === '`') {
      for (i++; i < code.length && code[i] !== ch; i++) if (code[i] === '\\') i++;
    } else if (ch === '(' || ch === '[' || ch === '{') depth++;
    else if (ch === ')' || ch === ']' || ch === '}') {
      depth--;
      if (depth === 0) return code.slice(open, i);
    }
  }
  return null;
}

// Top-level comma split of an argument list.
function splitArgs(args) {
  const parts = [];
  let depth = 0;
  let start = 0;
  for (let i = 0; i < args.length; i++) {
    const ch = args[i];
    if (ch === '"' || ch === "'" || ch === '`') {
      for (i++; i < args.length && args[i] !== ch; i++) if (args[i] === '\\') i++;
    } else if ('([{'.includes(ch)) depth++;
    else if (')]}'.includes(ch)) depth--;
    else if (ch === ',' && depth === 0) {
      parts.push(args.slice(start, i).trim());
      start = i + 1;
    }
  }
  const last = args.slice(start).trim();
  if (last !== '' || parts.length > 0) parts.push(last);
  return parts;
}

const quoted = (s) => /^(['"`])[\s\S]*\1$/.test(s);
const isLoopbackLiteral = (s) => quoted(s) && s.slice(1, -1) === LOOPBACK;
const LOOPBACK_HOST_KEY = new RegExp(`\\bhost\\s*:\\s*(['"\`])${escapeRegExp(LOOPBACK)}\\1`);

// A Node `.listen(...)` binds to every interface unless it names the loopback host or a pipe path (a string first).
function listenWithoutHost(args) {
  const parts = splitArgs(args);
  if (parts.length === 0) return true;
  const [first, second] = parts;
  if (quoted(first)) return false;
  if (first.startsWith('{')) return !(LOOPBACK_HOST_KEY.test(first) || /\bpath\s*:/.test(first));
  return !(second !== undefined && isLoopbackLiteral(second));
}

const listenRule = {
  id: 'node-listen-no-host',
  langs: ['js'],
  find(code) {
    const out = [];
    for (const m of code.matchAll(new RegExp('\\.\\s*lis' + 'ten\\s*\\(', 'g'))) {
      const open = m.index + m[0].length;
      const args = parenArgs(code, open);
      if (args === null || listenWithoutHost(args)) {
        out.push({ index: m.index, match: code.slice(m.index, args === null ? open : open + args.length + 1) });
      }
    }
    return out;
  },
};

const WORD = '[A-Za-z0-9_]';

export const PATTERNS = Object.freeze([
  ...NAMES.map((name) => regexRule(`name:${name}`, `(?<!${WORD})${escapeRegExp(name)}(?!${WORD})`, 'i')),
  // A URL in code whose host is not 127.0.0.1 or localhost (plan §3.8).
  regexRule('url-non-local', '\\b(?:https?|wss?):\\/\\/[^\\s\'"`<>()\\\\]*', 'i',
    { keep: (m) => !LOCAL_URL_HOSTS.has(urlHost(m[0]).toLowerCase()) }),
  // Bind or connect addresses other than 127.0.0.1 (plan §3.8).
  regexRule('bind-inaddr-any', '\\bINADDR' + '_ANY\\b', 'i'),
  regexRule('bind-any-v4', '(?<![\\d.])0\\.0\\.' + '0\\.0(?![\\d.])', ''),
  regexRule('bind-in6addr-any', '\\bin6addr' + '_any(?:_init)?\\b', 'i'),
  listenRule,
  // A literal host / hostname value other than 127.0.0.1 (a non-literal value cannot be judged by text).
  regexRule('host-non-local', '\\bho' + 'st(?:name)?[\'"]?\\s*:\\s*([\'"`])([^\'"`\\n]*)\\1', 'i',
    { keep: (m) => m[2] !== LOOPBACK }),
]);

const lineOf = (code, index) => {
  let line = 1;
  for (let i = 0; i < index; i++) if (code.charCodeAt(i) === 10) line++;
  return line;
};

/** Hits in already comment-stripped `code` of language `lang`, sorted by line then pattern order. */
export function findHits(code, lang) {
  const hits = [];
  for (const p of PATTERNS) {
    if (p.langs && !p.langs.includes(lang)) continue;
    for (const { index, match } of p.find(code)) hits.push({ index, line: lineOf(code, index), pattern: p.id, match });
  }
  hits.sort((a, b) => a.line - b.line || a.index - b.index);
  return hits.map(({ line, pattern, match }) => ({ line, pattern, match }));
}

/** Strips the comments of `text` (language 'js' | 'cpp' | 'json' | 'cmake') and returns its hits. */
export function checkText(text, lang) {
  return findHits(stripComments(text, lang), lang);
}

function langOf(relPath) {
  if (path.posix.basename(relPath) === 'CMakeLists.txt') return 'cmake';
  const ext = path.posix.extname(relPath);
  if (ext === '.js' || ext === '.mjs') return 'js';
  if (ext === '.json') return 'json';
  return 'cpp';
}

/** Every hit under the ROOTS of `repoRoot`, as { relPath, line, pattern, match }. */
export function scan({ repoRoot }) {
  const hits = [];
  for (const { root, exts } of ROOTS) {
    for (const { relPath, code } of scanFiles({ repoRoot, roots: [root], exts })) {
      for (const h of findHits(code, langOf(relPath))) hits.push({ relPath, ...h });
    }
  }
  return hits;
}

// One caught fixture per pattern and the clean cases of task T027; texts built from fragments.
const HTTPS = 'https' + '://';
const FAR = 'example' + '.org';
export const SELF_TEST_CASES = Object.freeze([
  ...NAMES.map((name) => ({ name: `name ${name.length}`, lang: 'js', text: `import x from '${name}';`, expect: `name:${name}` })),
  { name: 'non-local https URL', lang: 'js', text: `const u = '${HTTPS}${FAR}/v1';`, expect: 'url-non-local' },
  { name: 'non-local wss URL', lang: 'cpp', text: `auto u = "${'wss' + '://'}${FAR}:443";`, expect: 'url-non-local' },
  { name: 'doc URL in a comment', lang: 'cpp', text: `int a; // ${HTTPS}${FAR}/doc`, expect: null },
  { name: 'loopback ws URL', lang: 'js', text: `const u = '${'ws' + '://'}${LOOPBACK}:4455';`, expect: null },
  { name: 'localhost http URL', lang: 'js', text: `const u = '${'http' + '://'}localhost:1';`, expect: null },
  { name: 'v4 any-address constant', lang: 'cpp', text: `a.sin_addr.s_addr = htonl(${'INADDR' + '_ANY'});`, expect: 'bind-inaddr-any' },
  { name: 'any v4 address', lang: 'js', text: `const h = '${'0.0.' + '0.0'}';`, expect: 'bind-any-v4' },
  { name: 'v6 any-address constant', lang: 'cpp', text: `a.sin6_addr = ${'in6addr' + '_any'};`, expect: 'bind-in6addr-any' },
  { name: 'listen(8080)', lang: 'js', text: `server.${'lis' + 'ten'}(8080);`, expect: 'node-listen-no-host' },
  { name: 'listen(0, loopback)', lang: 'js', text: `server.${'lis' + 'ten'}(0, '${LOOPBACK}');`, expect: null },
  { name: 'non-local host value', lang: 'js', text: `net.connect({ ${'ho' + 'st'}: '10.0.${'0.1'}', port });`, expect: 'host-non-local' },
  { name: 'loopback host value', lang: 'js', text: `net.connect({ ${'ho' + 'st'}: '${LOOPBACK}', port });`, expect: null },
]);

// Per Phase 3 and Phase 12 root, one caught and one clean file (specs/krate-demo-phase3 plan §6): scanned from a temporary repo,
// so a root missing from ROOTS fails its caught case.
const MODEL_PACKAGE = 'open' + 'ai';
export const ROOT_CASES = Object.freeze([
  { relPath: 'specs/krate-demo-phase3/evidence/caught.mjs', text: `import sdk from '${MODEL_PACKAGE}';`,
    expect: `name:${MODEL_PACKAGE}` },
  { relPath: 'specs/krate-demo-phase3/evidence/clean.mjs', text: 'import fs from \'node:fs\';', expect: null },
  { relPath: 'apps/krate-demo/fixture-plugin/tests/caught.mjs', text: `const u = '${HTTPS}${FAR}/v1';`,
    expect: 'url-non-local' },
  { relPath: 'apps/krate-demo/fixture-plugin/tests/clean.mjs', text: `// Docs: ${HTTPS}${FAR}/doc\nconst a = 1;`,
    expect: null },
  { relPath: 'plugins/shared/src/presentation/caught.cpp', text: `inet_pton(AF_INET, "${'0.0.' + '0.0'}", &a);`,
    expect: 'bind-any-v4' },
  { relPath: 'plugins/shared/src/presentation/clean.cpp', text: 'const char* kVersion = "1.0.0.0";', expect: null },
  { relPath: 'specs/krate-demo-phase12/evidence/caught.mjs', text: `import sdk from '${MODEL_PACKAGE}';`,
    expect: `name:${MODEL_PACKAGE}` },
  { relPath: 'specs/krate-demo-phase12/evidence/clean.mjs', text: 'import fs from \'node:fs\';', expect: null },
]);

function selfTestRoots() {
  const repoRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-noai-self-'));
  try {
    for (const { root } of ROOTS) fs.mkdirSync(path.join(repoRoot, ...root.split('/')), { recursive: true });
    for (const { relPath, text } of ROOT_CASES) {
      const full = path.join(repoRoot, ...relPath.split('/'));
      fs.mkdirSync(path.dirname(full), { recursive: true });
      fs.writeFileSync(full, `${text}\n`);
    }
    const hits = scan({ repoRoot });
    return ROOT_CASES.flatMap(({ relPath, expect }) => {
      const own = hits.filter((h) => h.relPath === relPath);
      const ok = expect === null ? own.length === 0 : own.some((h) => h.pattern === expect);
      return ok ? [] : [`root case ${relPath}: expected ${expect ?? 'no hit'}, got ${JSON.stringify(own)}`];
    });
  } finally {
    fs.rmSync(repoRoot, { recursive: true, force: true });
  }
}

/** Failures of the self-test (empty = pass): a caught case must hit its own pattern, a clean case nothing. */
export function selfTest() {
  const failures = [];
  for (const c of SELF_TEST_CASES) {
    const hits = checkText(c.text, c.lang);
    const ok = c.expect === null ? hits.length === 0 : hits.some((h) => h.pattern === c.expect);
    if (!ok) failures.push(`${c.name}: expected ${c.expect ?? 'no hit'}, got ${JSON.stringify(hits)}`);
  }
  for (const p of PATTERNS) {
    if (!SELF_TEST_CASES.some((c) => c.expect === p.id)) failures.push(`pattern ${p.id} has no caught case`);
  }
  failures.push(...selfTestRoots());
  return failures;
}

function main(argv) {
  let repoRoot = DEFAULT_REPO;
  let runSelfTest = false;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--self-test') runSelfTest = true;
    else if (argv[i] === '--repo' && i + 1 < argv.length) repoRoot = path.resolve(argv[++i]);
    else {
      console.error(`usage: node no-ai-no-network.mjs [--self-test] [--repo <root>] (bad argument: ${argv[i]})`);
      return 2;
    }
  }
  if (runSelfTest) {
    const failures = selfTest();
    for (const f of failures) console.error(`self-test: ${f}`);
    console.log(`no-ai-no-network self-test: ${SELF_TEST_CASES.length + ROOT_CASES.length} cases, ${failures.length} failed`);
    return failures.length === 0 ? 0 : 1;
  }
  for (const { root } of ROOTS) console.log(`root: ${root}`);
  const hits = scan({ repoRoot });
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.pattern} (${h.match})`);
  console.log(`no-ai-no-network: ${hits.length} hit(s)`);
  return hits.length === 0 ? 0 : 1;
}

if (process.argv[1] && import.meta.url === pathToFileURL(path.resolve(process.argv[1])).href) {
  process.exitCode = main(process.argv.slice(2));
}
