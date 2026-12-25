// Tests for no-ai-no-network.mjs (specs/krate-demo-phase1 FR-082, SC-007, task T027).
// Every forbidden text below is built from fragments (tasks.md rule 5), so this file itself scans clean: no model,
// speech or MCP name, no non-local URL and no bind address sits here as one literal.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { NAMES, PATTERNS, ROOTS, ROOT_CASES, SELF_TEST_CASES, checkText, selfTest, scan } from './no-ai-no-network.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const SCRIPT = path.join(HERE, 'no-ai-no-network.mjs');
const REAL_REPO = path.resolve(HERE, '..', '..', '..', '..');
const PROBES = 'apps/krate-demo/probes';
const EVIDENCE = 'specs/krate-demo-phase1/evidence';
// The three roots Phase 3 adds (specs/krate-demo-phase3 plan §6 "Both Phase 1 checkers cover the new code").
const FIXTURE = 'apps/krate-demo/fixture-plugin';
const PRESENTATION = 'plugins/shared/src/presentation';
const EVIDENCE3 = 'specs/krate-demo-phase3/evidence';
// Phase 12 (specs/krate-demo-phase12 FR-062, SC-023): its lane scripts and records.
const EVIDENCE12 = 'specs/krate-demo-phase12/evidence';
const ALL_ROOTS = [PROBES, EVIDENCE, FIXTURE, PRESENTATION, EVIDENCE3, EVIDENCE12];

// The names of plan §3.8 "no-ai-no-network.mjs", in fragments.
const PLAN_NAMES = ['@anthrop' + 'ic-ai', 'anthrop' + 'ic', 'open' + 'ai', '@modelcontext' + 'protocol',
  'modelcontext' + 'protocol', 'mcp' + '-server', 'lang' + 'chain', '@google/generative' + '-ai', 'oll' + 'ama',
  'eleven' + 'labs', 'spe' + 'ech', 't' + 'ts', 'text-to-sp' + 'eech', 'whis' + 'per'];

const SCHEME_HTTPS = 'https' + '://';
const SCHEME_HTTP = 'http' + '://';
const SCHEME_WSS = 'wss' + '://';
const SCHEME_WS = 'ws' + '://';
const FAR_HOST = 'example' + '.org';
const LOOPBACK = '127.0.' + '0.1';
const ANY_V4 = '0.0.' + '0.0';
const ADDR_ANY4_TEXT = 'INADDR' + '_ANY';
const ADDR_ANY6_TEXT = 'in6addr' + '_any';
const HOST_KEY = 'ho' + 'st';
const LISTEN = 'server.' + 'listen';

function writeFile(root, rel, text) {
  const full = path.join(root, ...rel.split('/'));
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, text);
}

function makeRepo(t, files) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-noai-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  for (const dir of ALL_ROOTS) fs.mkdirSync(path.join(root, ...dir.split('/')), { recursive: true });
  for (const [rel, text] of Object.entries(files)) writeFile(root, rel, text);
  return root;
}

// One file in a fresh repo layout; returns the hits of scan().
function scanOne(t, rel, text) {
  return scan({ repoRoot: makeRepo(t, { [rel]: text }) });
}

const caughtOn = (hits, rel, line, pattern) =>
  hits.some((h) => h.relPath === rel && h.line === line && h.pattern === pattern);

test('the name table is the plan §3.8 list', () => {
  assert.deepEqual([...NAMES].sort(), [...PLAN_NAMES].sort());
});

for (const [i, name] of PLAN_NAMES.entries()) {
  test(`name ${i} is caught as a word, in any case (${name.length} chars)`, (t) => {
    const rel = `${PROBES}/x/name.mjs`;
    for (const variant of [name, name.toUpperCase(), name[0].toUpperCase() + name.slice(1)]) {
      const hits = scanOne(t, rel, `// fixture\nimport sdk from '${variant}';\n`);
      assert.ok(caughtOn(hits, rel, 2, `name:${name}`), `${variant}: ${JSON.stringify(hits)}`);
    }
    const cppRel = `${PROBES}/x/name.cpp`;
    const cppHits = scanOne(t, cppRel, `// fixture\nconst char* k = "${name}";\n`);
    assert.ok(caughtOn(cppHits, cppRel, 2, `name:${name}`), JSON.stringify(cppHits));
  });
}

test('a name inside a longer word is not a word match', (t) => {
  const word = 'spe' + 'ech' + 'less';
  assert.deepEqual(scanOne(t, `${PROBES}/x/a.mjs`, `const ${word} = 1;\nconst settings = 2;\n`), []);
});

test('a name inside a comment is clean (comments are not code)', (t) => {
  const text = `// no ${PLAN_NAMES[10]} service here\n/* nor ${PLAN_NAMES[2]} */ const a = 1;\n`;
  assert.deepEqual(scanOne(t, `${PROBES}/x/a.mjs`, text), []);
});

const NON_LOCAL_URLS = [
  `${SCHEME_HTTPS}${FAR_HOST}/v1`,
  `${SCHEME_WSS}${FAR_HOST}:443/socket`,
  `${SCHEME_HTTP}10.0.` + '0.1:80/',
  `${SCHEME_WS}localhost.${FAR_HOST}:4455`,
  `${SCHEME_HTTPS}user@${FAR_HOST}/`,
];
for (const [i, url] of NON_LOCAL_URLS.entries()) {
  test(`non-local URL ${i} in code is caught (js and C++)`, (t) => {
    const rel = `${PROBES}/x/u.mjs`;
    assert.ok(caughtOn(scanOne(t, rel, `// fixture\nconst u = '${url}';\n`), rel, 2, 'url-non-local'));
    const cppRel = `${PROBES}/x/u.cpp`;
    assert.ok(caughtOn(scanOne(t, cppRel, `// fixture\nconst char* u = "${url}";\n`), cppRel, 2, 'url-non-local'));
  });
}

test('a URL whose host is built at run time is caught', (t) => {
  const rel = `${PROBES}/x/u.mjs`;
  const text = `// fixture\nconst u = \`${SCHEME_WS}\${host}:4455\`;\n`;
  assert.ok(caughtOn(scanOne(t, rel, text), rel, 2, 'url-non-local'));
});

test('a non-local URL in a json file is caught', (t) => {
  const rel = `${PROBES}/host-spike/steps/s.json`;
  assert.ok(caughtOn(scanOne(t, rel, `{\n  "u": "${SCHEME_HTTPS}${FAR_HOST}"\n}\n`), rel, 2, 'url-non-local'));
});

test('a doc URL inside a comment is clean', (t) => {
  const url = `${SCHEME_HTTPS}learn.microsoft.com/en-us/windows/console/setstdhandle`;
  assert.deepEqual(scanOne(t, `${PROBES}/x/a.mjs`, `// Docs: ${url}\nconst a = 1;\n`), []);
  assert.deepEqual(scanOne(t, `${PROBES}/x/a.cpp`, `/* Docs:\n ${url} */\nint a = 1; // ${url}\n`), []);
  assert.deepEqual(scanOne(t, `${PROBES}/x/CMakeLists.txt`, `# ${url}\nproject(x)\n`), []);
});

test('loopback URLs are clean', (t) => {
  const text = `const a = '${SCHEME_WS}${LOOPBACK}:4455';\nconst b = '${SCHEME_HTTP}localhost:1';\n`
    + `const c = \`${SCHEME_WS}${LOOPBACK}:\${port}\`;\n`;
  assert.deepEqual(scanOne(t, `${PROBES}/x/a.mjs`, text), []);
});

const BIND_CAUGHT = [
  { name: 'the v4 any-address constant', rel: `${PROBES}/host-spike/src/s.cpp`, line: `addr.sin_addr.s_addr = htonl(${ADDR_ANY4_TEXT});`, pattern: 'bind-inaddr-any' },
  { name: 'any-address v4 literal', rel: `${PROBES}/x/b.mjs`, line: `const h = '${ANY_V4}';`, pattern: 'bind-any-v4' },
  { name: 'any-address v4 in C++', rel: `${PROBES}/host-spike/src/s.cpp`, line: `inet_pton(AF_INET, "${ANY_V4}", &a);`, pattern: 'bind-any-v4' },
  { name: 'the v6 any-address constant', rel: `${PROBES}/host-spike/src/s.cpp`, line: `addr6.sin6_addr = ${ADDR_ANY6_TEXT};`, pattern: 'bind-in6addr-any' },
  { name: 'listen(8080) without a host', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}(8080);`, pattern: 'node-listen-no-host' },
  { name: 'listen(port, cb) without a host', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}(port, () => done());`, pattern: 'node-listen-no-host' },
  { name: 'listen() with no argument', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}();`, pattern: 'node-listen-no-host' },
  { name: 'listen({ port }) without a host', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}({ port: 0 });`, pattern: 'node-listen-no-host' },
  { name: 'host value 10.0.0.1', rel: `${PROBES}/x/b.mjs`, line: `net.connect({ ${HOST_KEY}: '10.0.` + `0.1', port });`, pattern: 'host-non-local' },
  { name: 'host value in json', rel: `${EVIDENCE}/c.json`, line: `{ "${HOST_KEY}": "192.168.` + '1.2" }', pattern: 'host-non-local' },
  { name: 'hostname value', rel: `${PROBES}/x/b.mjs`, line: `http.get({ ${HOST_KEY}name: '${FAR_HOST}' });`, pattern: 'host-non-local' },
];
for (const c of BIND_CAUGHT) {
  test(`bind or connect: ${c.name} is caught`, (t) => {
    const hits = scanOne(t, c.rel, `// fixture\n${c.line}\n`);
    assert.ok(caughtOn(hits, c.rel, 2, c.pattern), JSON.stringify(hits));
  });
}

const BIND_CLEAN = [
  { name: 'net.connect with the loopback host', rel: `${PROBES}/x/b.mjs`, line: `const s = net.connect({ ${HOST_KEY}: '${LOOPBACK}', port });` },
  { name: 'listen(0, loopback)', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}(0, '${LOOPBACK}', () => done());` },
  { name: 'listen({ port, host: loopback })', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}({ port: 0, ${HOST_KEY}: '${LOOPBACK}' });` },
  { name: 'listen on a pipe path literal', rel: `${PROBES}/x/b.mjs`, line: `${LISTEN}("\\\\\\\\.\\\\pipe\\\\krate");` },
  { name: 'Winsock listen(sock, 1) in C++', rel: `${PROBES}/host-spike/src/s.cpp`, line: 'if (listen(sock, 1) != 0) return 5;' },
  { name: 'INADDR_LOOPBACK in C++', rel: `${PROBES}/host-spike/src/s.cpp`, line: 'addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);' },
  { name: 'a version number is not an address', rel: `${PROBES}/x/b.mjs`, line: "const v = '10.0.0.0.1'; const w = '1.0.0.0';" },
  { name: 'a ternary on a host variable', rel: `${PROBES}/x/b.mjs`, line: `const h = ok ? ${HOST_KEY} : fallback;` },
];
for (const c of BIND_CLEAN) {
  test(`bind or connect: ${c.name} is clean`, (t) => {
    assert.deepEqual(scanOne(t, c.rel, `// fixture\n${c.line}\n`), []);
  });
}

test('a bind address inside a comment is clean', (t) => {
  assert.deepEqual(scanOne(t, `${PROBES}/host-spike/src/s.cpp`, `// never ${ADDR_ANY4_TEXT} or ${ANY_V4}\nint a;\n`), []);
});

test('second root: a non-local URL in an evidence lane script is caught, a .md there is ignored', (t) => {
  const url = `${SCHEME_HTTPS}${FAR_HOST}/x`;
  const lane = `${EVIDENCE}/lane-x.js`;
  const repoRoot = makeRepo(t, {
    [lane]: `'use strict';\nconst u = '${url}';\n`,
    [`${EVIDENCE}/notes.md`]: `Plain text ${url} and ${PLAN_NAMES[2]}\n`,
    [`${EVIDENCE}/notes.txt`]: `${url}\n`,
  });
  assert.deepEqual(scan({ repoRoot }), [{ relPath: lane, line: 2, pattern: 'url-non-local', match: url }]);
});

test('the probes root ignores files of other extensions; the evidence root ignores .cpp', (t) => {
  const url = `${SCHEME_HTTPS}${FAR_HOST}/x`;
  const repoRoot = makeRepo(t, {
    [`${PROBES}/README.md`]: `${url}\n`,
    [`${PROBES}/x/data.txt`]: `${url}\n`,
    [`${EVIDENCE}/x.cpp`]: `const char* u = "${url}";\n`,
  });
  assert.deepEqual(scan({ repoRoot }), []);
});

test('the probes root scans .h and CMakeLists.txt', (t) => {
  const url = `${SCHEME_HTTPS}${FAR_HOST}/x`;
  const repoRoot = makeRepo(t, {
    [`${PROBES}/host-spike/src/a.h`]: `// h\nconstexpr const char* kU = "${url}";\n`,
    [`${PROBES}/host-spike/CMakeLists.txt`]: `# c\nset(U "${url}")\n`,
  });
  const hits = scan({ repoRoot });
  assert.ok(caughtOn(hits, `${PROBES}/host-spike/CMakeLists.txt`, 2, 'url-non-local'));
  assert.ok(caughtOn(hits, `${PROBES}/host-spike/src/a.h`, 2, 'url-non-local'));
});

test('ROOTS are the roots of Phases 1, 3 and 12, with their file kinds', () => {
  assert.deepEqual(ROOTS, [
    { root: PROBES, exts: ['.mjs', '.js', '.cpp', '.h', '.json', 'CMakeLists.txt'] },
    { root: EVIDENCE, exts: ['.js', '.mjs', '.json'] },
    { root: FIXTURE, exts: ['.cpp', '.h', '.mjs', 'CMakeLists.txt'] },
    { root: PRESENTATION, exts: ['.cpp', '.h'] },
    { root: EVIDENCE3, exts: ['.js', '.mjs', '.json'] },
    { root: EVIDENCE12, exts: ['.js', '.mjs', '.json'] },
  ]);
});

// Per new root, the plan §6 caught file and one clean file.
const MODEL_PACKAGE = 'open' + 'ai';
const NEW_ROOT_CAUGHT = [
  { name: 'phase 3 evidence: a model package import', rel: `${EVIDENCE3}/lane-x.mjs`,
    line: `import sdk from '${MODEL_PACKAGE}';`, pattern: `name:${MODEL_PACKAGE}` },
  { name: 'fixture: a non-local URL string', rel: `${FIXTURE}/tests/x.test.mjs`,
    line: `const u = '${SCHEME_HTTPS}${FAR_HOST}/v1';`, pattern: 'url-non-local' },
  { name: 'presentation: an any-address v4 bind string', rel: `${PRESENTATION}/x.cpp`,
    line: `inet_pton(AF_INET, "${ANY_V4}", &a);`, pattern: 'bind-any-v4' },
  { name: 'fixture: a non-local URL in a header', rel: `${FIXTURE}/src/x.h`,
    line: `constexpr const char* kU = "${SCHEME_HTTPS}${FAR_HOST}";`, pattern: 'url-non-local' },
  { name: 'fixture: a non-local URL in CMakeLists.txt', rel: `${FIXTURE}/CMakeLists.txt`,
    line: `set(U "${SCHEME_HTTPS}${FAR_HOST}")`, pattern: 'url-non-local' },
  { name: 'phase 3 evidence: a non-local host in a record', rel: `${EVIDENCE3}/records/r.json`,
    line: `{ "${HOST_KEY}": "192.168.` + '1.2" }', pattern: 'host-non-local' },
  { name: 'phase 12 evidence: a model package import', rel: `${EVIDENCE12}/lane-x.mjs`,
    line: `import sdk from '${MODEL_PACKAGE}';`, pattern: `name:${MODEL_PACKAGE}` },
];
for (const c of NEW_ROOT_CAUGHT) {
  test(`new root: ${c.name} is caught`, (t) => {
    const hits = scanOne(t, c.rel, `// fixture\n${c.line}\n`);
    assert.ok(caughtOn(hits, c.rel, 2, c.pattern), JSON.stringify(hits));
  });
}

const NEW_ROOT_CLEAN = [
  { name: 'phase 3 evidence: a node built-in import', rel: `${EVIDENCE3}/lane-x.mjs`, line: "import fs from 'node:fs';" },
  { name: 'fixture: a doc URL in a comment', rel: `${FIXTURE}/tests/x.test.mjs`,
    line: `// Docs: ${SCHEME_HTTPS}${FAR_HOST}/doc\nconst a = 1;` },
  { name: 'presentation: a version string', rel: `${PRESENTATION}/x.cpp`, line: 'const char* kVersion = "1.0.0.0";' },
  { name: 'presentation root ignores .mjs', rel: `${PRESENTATION}/x.mjs`, line: `const u = '${SCHEME_HTTPS}${FAR_HOST}';` },
  { name: 'fixture root ignores .json', rel: `${FIXTURE}/x.json`, line: `{ "u": "${SCHEME_HTTPS}${FAR_HOST}" }` },
  { name: 'phase 3 evidence root ignores .cpp', rel: `${EVIDENCE3}/x.cpp`, line: `const char* u = "${SCHEME_HTTPS}${FAR_HOST}";` },
];
for (const c of NEW_ROOT_CLEAN) {
  test(`new root: ${c.name} is clean`, (t) => {
    assert.deepEqual(scanOne(t, c.rel, `// fixture\n${c.line}\n`), []);
  });
}

test('the self-test has a caught and a clean file in each Phase 3 and Phase 12 root', () => {
  for (const root of [FIXTURE, PRESENTATION, EVIDENCE3, EVIDENCE12]) {
    const own = ROOT_CASES.filter((c) => c.relPath.startsWith(`${root}/`));
    assert.ok(own.some((c) => c.expect !== null), `no caught root case in ${root}`);
    assert.ok(own.some((c) => c.expect === null), `no clean root case in ${root}`);
  }
});

test('every pattern of the table has a caught case in the self-test', () => {
  for (const p of PATTERNS) {
    assert.ok(SELF_TEST_CASES.some((c) => c.expect === p.id), `self-test has no caught case for ${p.id}`);
  }
  assert.ok(SELF_TEST_CASES.some((c) => c.expect === null), 'self-test has no clean case');
  assert.ok(PATTERNS.length >= PLAN_NAMES.length + 6);
});

test('selfTest() passes and checkText agrees with it', () => {
  assert.deepEqual(selfTest(), []);
  const url = `${SCHEME_HTTPS}${FAR_HOST}`;
  assert.deepEqual(checkText(`const u = '${url}';`, 'js'), [{ line: 1, pattern: 'url-non-local', match: url }]);
});

test('CLI: exits 1 and prints relPath:line: pattern on a hit, exits 0 on a clean repo', (t) => {
  const lane = `${EVIDENCE}/lane-y.js`;
  const dirty = makeRepo(t, { [lane]: `'use strict';\nconst u = '${SCHEME_WSS}${FAR_HOST}';\n` });
  const bad = spawnSync(process.execPath, [SCRIPT, '--repo', dirty], { encoding: 'utf8' });
  assert.equal(bad.status, 1, bad.stderr);
  assert.match(bad.stdout, new RegExp(`^${lane.replaceAll('.', '\\.')}:2: url-non-local`, 'm'));
  const clean = makeRepo(t, { [`${PROBES}/x/a.mjs`]: `const u = '${SCHEME_WS}${LOOPBACK}:4455';\n` });
  const good = spawnSync(process.execPath, [SCRIPT, '--repo', clean], { encoding: 'utf8' });
  assert.equal(good.status, 0, good.stdout + good.stderr);
});

test('CLI: prints one line per root, in the order of ROOTS', (t) => {
  const r = spawnSync(process.execPath, [SCRIPT, '--repo', makeRepo(t, {})], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.deepEqual(r.stdout.split(/\r?\n/).filter((l) => l.startsWith('root: ')), ALL_ROOTS.map((root) => `root: ${root}`));
});

test('CLI: an unknown option is a usage error (exit 2)', () => {
  const r = spawnSync(process.execPath, [SCRIPT, '--bogus'], { encoding: 'utf8' });
  assert.equal(r.status, 2);
});

test('--self-test exits 0', () => {
  const r = spawnSync(process.execPath, [SCRIPT, '--self-test'], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout + r.stderr);
});

test('real tree scans clean (every root)', () => {
  assert.deepEqual(scan({ repoRoot: REAL_REPO }), []);
});
