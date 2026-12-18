// One-off capture of the Phase 4 init manifest golden (Phase 6 task T001; spec SC-023, plan §1 and §7.2).
// Kept as evidence. Run from the repository root, BEFORE any Phase 6 change under apps/krate-demo/src/project:
//   node specs/krate-demo-phase6/evidence/records/capture-init-manifest.mjs
// It calls the same createProject that `krate-demo init` calls (apps/krate-demo/src/project/project-manager.ts:91-116)
// in a temp root with stub system VST3 roots (apps/krate-demo/tests/helpers/vst3-stubs.ts:20), a stub bundle
// directory and a fixed clock, then replaces the recorded module path with <MODULE> and the tool version with
// <VERSION>, keeping every other byte. Nothing outside os.tmpdir() and the golden file is written.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..');
const APP = path.join(REPO_ROOT, 'apps', 'krate-demo');
const GOLDEN = path.join(APP, 'tests', 'fixtures', 'metadata', 'init-manifest.phase4.json');

const { stubVst3Roots } = await import(pathToFileURL(path.join(APP, 'tests', 'helpers', 'vst3-stubs.ts')).href);
const { createProject } = await import(pathToFileURL(path.join(APP, 'src', 'project', 'index.ts')).href);

function replaceOnce(text, needle, token) {
  const first = text.indexOf(needle);
  if (first < 0) throw new Error(`capture: ${JSON.stringify(needle)} not found`);
  if (text.indexOf(needle, first + needle.length) >= 0) throw new Error(`capture: ${JSON.stringify(needle)} occurs twice`);
  return text.slice(0, first) + token + text.slice(first + needle.length);
}

function countOf(text, token) {
  return text.split(token).length - 1;
}

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p6-golden-'));
try {
  const stub = path.join(tmp, 'X.vst3');
  fs.mkdirSync(stub);
  const env = { ...process.env, ...stubVst3Roots(tmp).overrides };
  await createProject(path.join(tmp, 'p'), stub, { env, now: () => new Date('2026-01-01T00:00:00.000Z') });

  const raw = fs.readFileSync(path.join(tmp, 'p', 'project.json'), 'utf8');
  const parsed = JSON.parse(raw);

  // The recorded module is the stub's real path (module-path.ts:92 returns realPathOf); check it is the stub.
  const module = parsed.plugin.module;
  if (typeof module !== 'string' || module.toLowerCase() !== fs.realpathSync.native(stub).toLowerCase()) {
    throw new Error(`capture: plugin.module ${JSON.stringify(module)} is not the stub ${stub}`);
  }
  const version = parsed.tool.version;
  if (typeof version !== 'string') throw new Error('capture: tool.version is not a string');

  // The JSON-escaped module path (as it appears between the quotes), and exactly the `version` member of `tool`.
  let golden = replaceOnce(raw, `"module": ${JSON.stringify(module)}`, '"module": "<MODULE>"');
  const toolBlock = `"tool": {\n    "name": ${JSON.stringify(parsed.tool.name)},\n    "version": ${JSON.stringify(version)}\n  }`;
  golden = replaceOnce(golden, toolBlock, toolBlock.replace(`"version": ${JSON.stringify(version)}`, '"version": "<VERSION>"'));

  for (const token of ['<MODULE>', '<VERSION>']) {
    const n = countOf(golden, token);
    if (n !== 1) throw new Error(`capture: ${token} occurs ${n} times, expected exactly once`);
  }
  JSON.parse(golden);

  fs.mkdirSync(path.dirname(GOLDEN), { recursive: true });
  fs.writeFileSync(GOLDEN, golden);
  for (const token of ['<MODULE>', '<VERSION>']) {
    const line = golden.split('\n').find((l) => l.includes(token));
    console.log(`token ${token}: ${line.trim()}`);
  }
  console.log(`replaced tool.version ${version}`);
  console.log(`wrote ${path.relative(REPO_ROOT, GOLDEN).split(path.sep).join('/')}`);
} finally {
  fs.rmSync(tmp, { recursive: true, force: true });
}
