#!/usr/bin/env node
//
// lint-demo-plugin-names.js
// =============================================================================
// Fails when a general Krate Demo orchestrator file names a plugin. The plugin names are the directory names under
// plugins/ other than `shared`, read when the check runs, so a plugin added later is covered without editing this file.
// Matching is case-insensitive and by substring (`ProfundumParams` is a hit), comments included.
//
// Scanned: every file under apps/krate-demo/src/, apps/krate-demo/authoring/, apps/krate-demo/patterns/ and
// apps/krate-demo/host/src/; the *.schema.json files under apps/krate-demo/contracts/; apps/krate-demo/package.json.
// Skipped anywhere below them: a file named *.test.*, and any directory named tests, fixtures, examples or
// node_modules. A missing root is skipped.
// Not scanned: apps/krate-demo/probes/, fixture-plugin/ and host/ outside host/src/ (host/tests/ is not scanned).
//
// WHY. Everything plugin-specific in Krate Demo is data (the per-plugin sidecar plugins/<p>/demo/metadata.json); the
// general pipeline must never hard-code one plugin's assumptions (specs/krate-demo-phase4/spec.md FR-065 to FR-070).
//
// Usage: node tools/lint-demo-plugin-names.js [--self-test]
// Exit codes: 0 = clean, 1 = a hit, 2 = usage or internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const REPO_ROOT = path.resolve(__dirname, '..');
const APP = 'apps/krate-demo';
const SKIP_DIRS = new Set(['tests', 'fixtures', 'examples', 'node_modules']);

/** Directory names under plugins/, minus `shared`, lower-cased. */
function pluginNames(repoRoot) {
  return fs.readdirSync(path.join(repoRoot, 'plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared')
    .map((d) => d.name.toLowerCase())
    .sort();
}

/** Files below `rel` (repo-relative, forward slashes) that pass the skip rules and `keep`; a missing root yields none. */
function walk(repoRoot, rel, keep, out) {
  let entries;
  try {
    entries = fs.readdirSync(path.join(repoRoot, rel), { withFileTypes: true });
  } catch (err) {
    if (err.code === 'ENOENT') return;
    throw err;
  }
  for (const e of entries) {
    const child = `${rel}/${e.name}`;
    if (e.isDirectory()) {
      if (!SKIP_DIRS.has(e.name)) walk(repoRoot, child, keep, out);
    } else if (e.isFile() && !/\.test\./.test(e.name) && keep(e.name)) {
      out.push(child);
    }
  }
}

/** The FR-067 targets: sorted, forward-slash repo-relative paths. */
function targetFiles(repoRoot) {
  const out = [];
  const any = () => true;
  walk(repoRoot, `${APP}/src`, any, out);
  walk(repoRoot, `${APP}/authoring`, any, out);
  walk(repoRoot, `${APP}/patterns`, any, out);
  walk(repoRoot, `${APP}/host/src`, any, out);
  walk(repoRoot, `${APP}/contracts`, (name) => name.endsWith('.schema.json'), out);
  if (fs.existsSync(path.join(repoRoot, APP, 'package.json'))) out.push(`${APP}/package.json`);
  return out.sort();
}

/** [{ relPath, line, name }]: every plugin name found in each line, case-insensitive substring, comments included. */
function findHits(relPath, text, names) {
  const hits = [];
  text.split(/\r?\n/).forEach((raw, i) => {
    const l = raw.toLowerCase();
    for (const name of names) {
      if (l.includes(name)) hits.push({ relPath, line: i + 1, name });
    }
  });
  return hits;
}

function scan(repoRoot) {
  const names = pluginNames(repoRoot);
  const files = targetFiles(repoRoot);
  const hits = [];
  for (const f of files) hits.push(...findHits(f, fs.readFileSync(path.join(repoRoot, f), 'utf8'), names));
  return { names, files, hits };
}

function selfTest() {
  const src = `${APP}/src`;
  const planted = 'plugins/profundum/';
  const cases = [
    ['literal in src', { [planted]: '', [`${src}/x.ts`]: "export const p = 'profundum';\n" }, 1],
    ['literal in a *.test.ts', { [planted]: '', [`${src}/x.test.ts`]: "const p = 'profundum';\n" }, 0],
    ['literal in a fixtures file',
      { [planted]: '', [`${APP}/contracts/project/fixtures/a.json`]: '{ "p": "profundum" }\n' }, 0],
    ['literal in an authoring/examples file',
      { [planted]: '', [`${APP}/authoring/examples/a.json`]: '{ "p": "profundum" }\n' }, 0],
    ['a new plugins/ directory is a name', { 'plugins/newplug/': '', [`${src}/y.ts`]: '// newplug\n' }, 1],
    ['shared is not a plugin name', { [`${src}/z.ts`]: "import x from '../shared/x';\n" }, 0],
    ['literal in a *.schema.json',
      { [planted]: '', [`${APP}/contracts/project/a.schema.json`]: '{ "title": "profundum" }\n' }, 1],
    ['mixed case', { [planted]: '', [`${src}/m.ts`]: 'export interface ProfundumParams {}\n' }, 1],
    ['missing authoring/ root', { [planted]: '', [`${src}/ok.ts`]: 'export const ok = 1;\n' }, 0],
    ['literal in host/src', { [planted]: '', [`${APP}/host/src/x.cpp`]: '// profundum\n' }, 1, 'profundum'],
    ['literal in host/tests', { [planted]: '', [`${APP}/host/tests/x.cpp`]: '// profundum\n' }, 0],
  ];
  let failed = 0;
  for (const [description, files, wantHits, wantHitName] of cases) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-demo-plugin-names-'));
    try {
      fs.mkdirSync(path.join(root, 'plugins', 'alpha'), { recursive: true });
      fs.mkdirSync(path.join(root, 'plugins', 'shared'), { recursive: true });
      for (const [rel, text] of Object.entries(files)) {
        const abs = path.join(root, rel);
        if (rel.endsWith('/')) {
          fs.mkdirSync(abs, { recursive: true });
        } else {
          fs.mkdirSync(path.dirname(abs), { recursive: true });
          fs.writeFileSync(abs, text);
        }
      }
      const result = scan(root);
      const wantNames = ['alpha', ...Object.keys(files).filter((r) => r.startsWith('plugins/'))
        .map((r) => r.split('/')[1])].sort().join(',');
      if (result.hits.length !== wantHits || result.names.join(',') !== wantNames) {
        ++failed;
        console.log(`self-test FAIL: ${description}: want ${wantHits} hits and names [${wantNames}], ` +
          `got ${result.hits.length} hits and names [${result.names.join(',')}]`);
      } else if (wantHitName && result.hits.some((h) => h.name !== wantHitName)) {
        ++failed;
        console.log(`self-test FAIL: ${description}: want every hit to name ${wantHitName}, ` +
          `got [${result.hits.map((h) => h.name).join(',')}]`);
      }
    } catch (err) {
      ++failed;
      console.log(`self-test FAIL: ${description}: threw ${err.stack || err}`);
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  }
  console.log(failed ? `lint-demo-plugin-names self-test: ${failed} FAILED`
    : `lint-demo-plugin-names self-test: ${cases.length} cases OK`);
  return failed ? 1 : 0;
}

function main() {
  const args = process.argv.slice(2);
  if (args.length === 1 && args[0] === '--self-test') return selfTest();
  if (args.length > 0) {
    console.error('Usage: node tools/lint-demo-plugin-names.js [--self-test]');
    return 2;
  }
  const { names, files, hits } = scan(REPO_ROOT);
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.name}`);
  if (hits.length > 0) {
    console.log(`lint-demo-plugin-names: FAILED (${hits.length} hits)`);
    return 1;
  }
  console.log(`lint-demo-plugin-names: OK (${files.length} files, ${names.length} plugin names)`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`lint-demo-plugin-names: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
