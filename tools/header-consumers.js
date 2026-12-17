#!/usr/bin/env node
// Which tests can a change reach? Lists the test TUs that (transitively) include a MODIFIED tracked file and do NOT
// carry the phase tag, with the executable each belongs to.
//
// WHY: the phase gates ran the WHOLE per-push set of an executable whenever a tracked file under dsp/include changed.
// dsp_systems_tests holds every instrument's systems tests, so editing profundum_engine.h (consumed only by
// [profundum] TUs) ran Seraphis and Vorago suites at every gate: ~11 min each, three times in one afternoon
// (Profundum Phase 14, 2026-10-26). The root CLAUDE.md rule is "the full suites of every CONSUMER of a modified
// shared file" — a consumer is a TU that includes it, not every TU linked into the same executable.
//
// Usage:
//   node tools/header-consumers.js --tag '[profundum]' [file ...]
//   With no files: the tracked files that `git status` shows MODIFIED under dsp/include, dsp/src, plugins/shared,
//   tests/test_helpers, apps/krate-demo/fixture-plugin, apps/krate-demo/host (new, untracked files never count: no
//   existing test can include them unchanged).
//   node tools/header-consumers.js --self-test
// Last line:
//   CONSUMERS OUTSIDE <tag>: none                     -> the tag run already covers every consumer; run nothing else
//   CONSUMERS OUTSIDE <tag>: <exe> <exe> ...          -> run those executables' per-push sets, sharded (run-gate.js)
'use strict';
const { execSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');

// Every source file under dsp/, plugins/, tests/, the Krate Demo fixture plugin (apps/krate-demo/fixture-plugin) and the
// Krate Demo host (apps/krate-demo/host) of `root` (no build trees, no vendored code). apps/krate-demo/probes is spike
// code and stays out.
function sourceFiles(root) {
  const files = [];
  (function walk(dir) {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      if (e.name.startsWith('.') || e.name === 'build' || e.name === 'extern' || e.name === 'node_modules') continue;
      const p = path.join(dir, e.name);
      if (e.isDirectory()) walk(p);
      else if (/\.(h|hpp|cpp|cc|inl)$/.test(e.name)) files.push(path.relative(root, p).replace(/\\/g, '/'));
    }
  })(root);
  return files.filter((f) => /^(dsp|plugins|tests|apps\/krate-demo\/fixture-plugin|apps\/krate-demo\/host)\//.test(f));
}

// Reverse include graph: an include string matches every file whose path ends with "/<string>" (or equals it), but
// only inside the includer's own plugin or the shared areas (dsp/, plugins/shared/, tests/): every plugin has its own
// "processor/processor.h" and "plugin_ids.h", and a plugin never includes another plugin's sources. The Krate Demo
// fixture is an area of its own, like a plugin (Krate Demo phase 3, plan PD6), and so is the Krate Demo host (phase 5),
// whose tests may also include the fixture's sources (plan PD13), never the reverse.
const area = (f) => { const m = /^(plugins\/(?!shared\/)[^/]+|apps\/krate-demo\/fixture-plugin|apps\/krate-demo\/host)\//.exec(f); return m ? m[1] : 'shared'; };
const mayInclude = (includer, target) => area(target) === 'shared' || area(target) === area(includer) ||
  (/^apps\/krate-demo\/host\/tests\//.test(includer) && area(target) === 'apps/krate-demo/fixture-plugin');

// The test TUs under `root` that (transitively) include a file of `changed`: { tus, text }.
function reachedTestTus(root, changed) {
  const keep = sourceFiles(root);
  const includers = new Map();   // file -> Set of files that include it
  const byTail = new Map();      // basename -> files
  for (const f of keep) { const b = path.posix.basename(f); if (!byTail.has(b)) byTail.set(b, []); byTail.get(b).push(f); }
  const text = new Map();
  for (const f of keep) {
    const s = fs.readFileSync(path.join(root, f), 'utf8');
    text.set(f, s);
    for (const m of s.matchAll(/^\s*#\s*include\s*[<"]([^>"]+)[>"]/gm)) {
      const inc = m[1].replace(/\\/g, '/');
      for (const t of byTail.get(path.posix.basename(inc)) || []) {
        if (!mayInclude(f, t)) continue;
        if (t === inc || t.endsWith('/' + inc)) { if (!includers.has(t)) includers.set(t, new Set()); includers.get(t).add(f); }
      }
    }
  }

  // Transitive closure from the changed files.
  const reached = new Set(changed);
  const queue = [...changed];
  while (queue.length) {
    for (const g of includers.get(queue.pop()) || []) if (!reached.has(g)) { reached.add(g); queue.push(g); }
  }
  return { tus: [...reached].filter((f) => /\.cpp$/.test(f) && /(^|\/)tests\//.test(f)).sort(), text };
}

// Test TUs among them; a TU is covered when every TEST_CASE in it carries the tag.
const exeOf = (tu) => {
  const d = /^dsp\/tests\/unit\/(core|primitives|processors|systems|effects)\//.exec(tu);
  if (d) return `dsp_${d[1]}_tests (or dsp_ieee_tests if listed there)`;
  const p = /^plugins\/([^/]+)\/tests\//.exec(tu);
  if (p) return p[1] === 'iterum' ? 'plugin_tests / approval_tests' : `${p[1]}_tests`;
  if (/^apps\/krate-demo\/fixture-plugin\/tests\//.test(tu)) return 'krate_demo_fixture_tests';
  if (/^apps\/krate-demo\/host\/tests\//.test(tu)) return 'krate_demo_host_tests';
  if (/^tests\//.test(tu)) return 'every executable that compiles it';
  return '(unknown)';
};

// FR-081 (Krate Demo phase 3): the fixture plugin under apps/krate-demo/fixture-plugin is scanned and is its own code
// area; FR-132 (phase 5): so is the host under apps/krate-demo/host, whose tests reach into the fixture one way. On a
// temporary tree that is removed afterwards.
function selfTest() {
  const FIX = 'apps/krate-demo/fixture-plugin';
  const HOST = 'apps/krate-demo/host';
  const tree = {
    [`${FIX}/src/fixture_snapshot.h`]: '#pragma once\n',
    [`${FIX}/tests/fixture_state_test.cpp`]: '#include "fixture_snapshot.h"\nTEST_CASE("Fixture snapshot", "[fixture]") {}\n',
    [`${FIX}/tests/fixture_schema_test.cpp`]: '#include "presentation/presentation_contract.h"\nTEST_CASE("Fixture schema", "[fixture]") {}\n',
    'plugins/shared/src/presentation/presentation_contract.h': '#pragma once\n',
    // A shared test with an include of the same tail as the fixture header: never a consumer of the fixture's.
    'plugins/shared/tests/test_snapshot.cpp': '#include "fixture_snapshot.h"\nTEST_CASE("Shared snapshot", "[shared]") {}\n',
    // Krate Demo phase 5 (FR-132, D-2): the demo host is its own area; its tests may include the fixture's test support
    // (one way), never a product plugin's header of the same tail.
    [`${FIX}/tests/fixture_test_support.h`]: '#pragma once\n',
    [`${FIX}/tests/fixture_voice_test.cpp`]: '#include "fixture_test_support.h"\n#include "host_x.h"\nTEST_CASE("Fixture voice", "[fixture]") {}\n',
    [`${HOST}/src/host_x.h`]: '#pragma once\n',
    [`${HOST}/tests/host_x_test.cpp`]: '#include "host_x.h"\n#include "fixture_test_support.h"\n#include "processor/processor.h"\nTEST_CASE("Host x", "[krate-demo-host]") {}\n',
    'plugins/profundum/src/processor/processor.h': '#pragma once\n',
  };
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'header-consumers-'));
  let failed = 0;
  try {
    for (const [f, s] of Object.entries(tree)) {
      fs.mkdirSync(path.join(root, path.dirname(f)), { recursive: true });
      fs.writeFileSync(path.join(root, f), s);
    }
    const cases = [
      ['a fixture test TU consumes a modified fixture header', `${FIX}/src/fixture_snapshot.h`, `${FIX}/tests/fixture_state_test.cpp`, true],
      ['a fixture test TU consumes a modified shared presentation header', 'plugins/shared/src/presentation/presentation_contract.h',
        `${FIX}/tests/fixture_schema_test.cpp`, true],
      ['a shared_tests TU does not consume a fixture header', `${FIX}/src/fixture_snapshot.h`, 'plugins/shared/tests/test_snapshot.cpp', false],
      ['a host test TU consumes a modified host header', `${HOST}/src/host_x.h`, `${HOST}/tests/host_x_test.cpp`, true],
      ['a host test TU consumes a modified fixture test-support header', `${FIX}/tests/fixture_test_support.h`,
        `${HOST}/tests/host_x_test.cpp`, true],
      ['a fixture test TU never consumes a host header (one way)', `${HOST}/src/host_x.h`, `${FIX}/tests/fixture_voice_test.cpp`, false],
      ['a host test TU never consumes a product plugin header', 'plugins/profundum/src/processor/processor.h',
        `${HOST}/tests/host_x_test.cpp`, false],
    ];
    for (const [name, changed, tu, want] of cases) {
      const got = reachedTestTus(root, [changed]).tus.includes(tu);
      if (got !== want) { failed++; console.log(`FAIL ${name}: ${tu} ${got ? 'is' : 'is not'} reported`); }
    }
    const exe = exeOf(`${FIX}/tests/fixture_state_test.cpp`);
    if (exe !== 'krate_demo_fixture_tests') { failed++; console.log(`FAIL a fixture test TU maps to ${exe}, want krate_demo_fixture_tests`); }
    const hostExe = exeOf(`${HOST}/tests/host_x_test.cpp`);
    if (hostExe !== 'krate_demo_host_tests') { failed++; console.log(`FAIL a host test TU maps to ${hostExe}, want krate_demo_host_tests`); }
    console.log(failed ? `header-consumers self-test: ${failed} FAILED` : `header-consumers self-test: ${cases.length + 2} checks OK`);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
  return failed;
}

function main() {
  const args = process.argv.slice(2);
  if (args.includes('--self-test')) process.exit(selfTest() ? 1 : 0);
  const ti = args.indexOf('--tag');
  if (ti < 0 || !args[ti + 1]) { console.log("usage: node tools/header-consumers.js --tag '[profundum]' [file ...]"); process.exit(2); }
  const TAG = args[ti + 1];
  let changed = args.filter((a, i) => i !== ti && i !== ti + 1).map((f) => f.replace(/\\/g, '/'));
  if (changed.length === 0) {
    const out = execSync('git status --porcelain -- dsp/include dsp/src plugins/shared tests/test_helpers apps/krate-demo/fixture-plugin apps/krate-demo/host', { cwd: ROOT }).toString();
    changed = out.split(/\r?\n/).filter((l) => /^( M|M |MM)/.test(l)).map((l) => l.slice(3).trim());
  }
  if (changed.length === 0) { console.log(`modified tracked shared files: none\nCONSUMERS OUTSIDE ${TAG}: none`); process.exit(0); }

  const { tus, text } = reachedTestTus(ROOT, changed);
  const outside = [];
  for (const tu of tus) {
    const cases = [...text.get(tu).matchAll(/^\s*(?:TEST_CASE|TEMPLATE_TEST_CASE|SCENARIO|TEST_CASE_METHOD)\s*\(([^)]*)\)/gm)].map((m) => m[1]);
    if (cases.length === 0) continue;
    const untagged = cases.filter((c) => !c.includes(TAG)).length;
    if (untagged) outside.push({ tu, untagged, total: cases.length, exe: exeOf(tu) });
  }
  console.log(`modified tracked shared files: ${changed.join(', ')}`);
  console.log(`test TUs reaching them: ${tus.length}; carrying ${TAG} on every case: ${tus.length - outside.length}`);
  for (const o of outside) console.log(`  OUTSIDE ${TAG}: ${o.tu} (${o.untagged}/${o.total} cases untagged) -> ${o.exe}`);
  const exes = [...new Set(outside.map((o) => o.exe))];
  console.log(`CONSUMERS OUTSIDE ${TAG}: ${exes.length ? exes.join(' ') : 'none'}`);
}

main();
