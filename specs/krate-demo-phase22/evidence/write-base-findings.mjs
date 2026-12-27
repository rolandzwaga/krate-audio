// Writes what the validator finds in every demo file that existed before Phase 22 (specs/krate-demo-phase22 tasks.md T010; plan
// section 7.1, PD26; spec SC-003): node specs/krate-demo-phase22/evidence/write-base-findings.mjs
//
// It runs the application's code of the phase base and exits 2, with nothing written, once that code or a file it reads differs
// from the base. No later task writes the fixture again. tests/unit/existing-findings.test.ts compares today's findings with it.
//
// apps/krate-demo/tests/fixtures/validation/phase22-base-findings.json, paths from the repository root with "/":
//   phaseBase            the commit
//   rows[], by path      one per demo file: path, context, findings (rule, path, severity; the report's findings, then its
//                        review items, both in the report's order)
//   context              what the application's own test validates the file with; the plugin build is the snapshot's own `build`
//     snapshot                   the path of the metadata snapshot
//     presentationSchema,        "snapshot" (the snapshot's own `presentation`), or the path of a JSON file; absent when the
//     presentationCapabilities   test gives none
//     runConfiguration           the values; absent when the test gives none
//     ruleContext                the path of a rule fixture's context.json, read with loadRuleFixture (tests/helpers/demo-files.ts)
//     presets                    authoring.presets and adapter.presets, when the test puts others into the snapshot
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { abs, errText, loadApp } from '../../krate-demo-phase16/evidence/lane-common.mjs';

const APP = 'apps/krate-demo';
const EXAMPLES = `${APP}/authoring/examples`;
const FIXTURES = `${APP}/tests/fixtures`;
const DEMO_FILES = `${FIXTURES}/demo-files`;
const TRIALS = ['2026-12-18-profundum-phase8-1', '2026-12-25-profundum-phase16-1'].map((t) => `specs/krate-demo/trials/${t}`);
const START_RECORD = 'specs/krate-demo-phase22/evidence/records/start.md';
const OUT_FILE = `${FIXTURES}/validation/phase22-base-findings.json`;
// The code that validates, and everything it is given.
const UNCHANGED = [`${APP}/src`, `${APP}/contracts`, `${APP}/tests/helpers/demo-files.ts`, EXAMPLES, FIXTURES, ...TRIALS];

/** JSON files of the two folders that no test validates as a demo file. */
const NO_DEMO = [
  [/\/plugin-metadata[^/]*\.json$/, 'a metadata snapshot'],
  [/\/plugin-build\.json$/, 'a plugin build record'],
  [/\/example\/presentation(?:-schema[^/]*|\/[^/]*)\.json$/, 'a presentation document'],
  [/\/run-configuration\.json$/, 'a run configuration'],
  [/\/rules\/[^/]+\/context\.json$/, 'the context of a rule fixture'],
  [/\/rules\/[^/]+\/expect\.json$/, 'the expected path of a rule fixture'],
  [/\/fixtures\/assembly\/loudnorm-[^/]+\.json$/, 'a loudness measurement'],
  [/\/fixtures\/metadata\/[^/]+\.json$/, 'an input of the metadata tests'],
  [/\/fixtures\/narration\/tool-results\.json$/, 'recorded answers of the audio tools'],
];

/** Why the file is no demo file, or undefined. */
export const leftOutReason = (file) => NO_DEMO.find(([pattern]) => pattern.test(file))?.[1];

/** The row's context: the one the file's own test uses. `readJson` reads a repository path, `exists` asks for one. */
export function contextOf(file, { readJson, exists, defaultRun }) {
  const fromSnapshot = { presentationSchema: 'snapshot', presentationCapabilities: 'snapshot' };
  const example = `${DEMO_FILES}/example/plugin-metadata.json`;
  const profundum = `${DEMO_FILES}/profundum/plugin-metadata.json`;
  const folder = path.posix.dirname(file);

  if (/\/rules\/[^/]+\/(accept|reject|flagged)\.json$/.test(file)) { // validator-rules.test.ts
    const ruleContext = `${folder}/context.json`;
    return { snapshot: example, ...(exists(ruleContext) ? { ruleContext } : {}) };
  }
  if (folder === `${EXAMPLES}/profundum`) { // authoring-examples-profundum.test.ts, the snapshot that every file passes with
    return { snapshot: `${DEMO_FILES}/profundum/plugin-metadata-presentation.json`, ...fromSnapshot, runConfiguration: defaultRun };
  }
  if (folder === `${EXAMPLES}/seraphis`) { // authoring-examples-seraphis.test.ts
    return { snapshot: `${DEMO_FILES}/seraphis/plugin-metadata.json`, ...fromSnapshot, runConfiguration: defaultRun };
  }
  if (folder === `${FIXTURES}/authoring/examples/example_synth`) return { snapshot: example }; // authoring-fixtures.test.ts
  if (folder === `${FIXTURES}/authoring/examples/fixture`) { // authoring-presentation.test.ts, `withPreset`
    return {
      snapshot: `${DEMO_FILES}/fixture-reference/plugin-metadata.json`,
      ...fromSnapshot,
      presets: {
        authoring: [{ id: 'preset.init', name: 'Init', category: 'Basic' }],
        adapter: [{ presetId: 'preset.init', path: 'C:/presets/Init.vstpreset', sha256: 'cd'.repeat(32) }],
      },
    };
  }
  switch (file) {
    case `${DEMO_FILES}/cap/over-200.json`: // report-text.test.ts
      return { snapshot: example };
    case `${DEMO_FILES}/example/show-filter-cutoff.json`: // show-filter-cutoff.test.ts
      return { snapshot: example, presentationSchema: `${folder}/presentation-schema.json` };
    case `${DEMO_FILES}/example/spanning-actions.json`: // engine-pieces.test.ts
      return {
        snapshot: example,
        presentationSchema: `${folder}/presentation/schema.json`,
        presentationCapabilities: `${folder}/presentation/capabilities.json`,
      };
    case `${DEMO_FILES}/profundum/demo.json`: // validator-profundum.test.ts
      return { snapshot: profundum };
    case `${DEMO_FILES}/profundum-reference/demo.json`: // reference-files.test.ts
      return { snapshot: profundum, runConfiguration: readJson(`${folder}/run-configuration.json`).process };
    case `${DEMO_FILES}/fixture-reference/demo.json`: // reference-files.test.ts
      return { snapshot: `${folder}/plugin-metadata.json`, runConfiguration: readJson(`${folder}/run-configuration.json`).process };
    case `${FIXTURES}/narration/hints-demo.json`: // narration-script.test.ts, through `krate-demo validate`
      return { snapshot: profundum, runConfiguration: defaultRun };
    default:
  }
  const trial = TRIALS.find((t) => file === `${t}/rounds/1/demo.json`);
  if (trial !== undefined) { // as `krate-demo validate` judged it; the earlier trial had no run-configuration.json
    const own = `${trial}/run-configuration.json`;
    const { presentation } = readJson(`${trial}/plugin-metadata.json`);
    return {
      snapshot: `${trial}/plugin-metadata.json`,
      ...(presentation === undefined ? {} : fromSnapshot),
      runConfiguration: exists(own) ? readJson(own).process : defaultRun,
    };
  }
  throw new Error(`${file}: neither a demo file with a known context nor a file that is left out`);
}

/** The findings, then the review items, as rows hold them. */
export const findingsOf = (report) => [...report.findings, ...report.reviewItems]
  .map((f) => ({ rule: f.ruleId, path: f.path, severity: f.severity }));

const git = (...args) => execFileSync('git', args, { cwd: abs('.'), encoding: 'utf8', windowsHide: true });

function phaseBase() {
  const m = /^## Phase base: ([0-9a-f]{40})$/m.exec(fs.readFileSync(abs(START_RECORD), 'utf8'));
  if (m === null) throw new Error(`${START_RECORD}: no "## Phase base:" line`);
  return m[1];
}

function requireUnchanged(base) {
  const { status } = spawnSync('git', ['diff', '--quiet', base, '--', ...UNCHANGED], { cwd: abs('.'), windowsHide: true });
  if (status !== 0) throw new Error(`the code or the files it reads differ from the phase base ${base} (git diff exit ${status})`);
}

/** What validateDemo takes for a row, built as existing-findings.test.ts builds it. */
function validationContext(file, context, app, readJson) {
  const snapshot = app.readSnapshot(abs(context.snapshot));
  const { pluginVersion, bundleSha256 } = snapshot.build;
  const { presets } = context;
  const out = {
    snapshot: presets === undefined ? snapshot : {
      ...snapshot,
      authoring: { ...snapshot.authoring, presets: presets.authoring },
      adapter: { ...snapshot.adapter, presets: presets.adapter },
    },
    snapshotSha256: app.sha256Hex(fs.readFileSync(abs(context.snapshot))),
    pluginBuild: { pluginVersion, bundleSha256 },
  };
  if (context.runConfiguration !== undefined) out.runConfiguration = context.runConfiguration;
  for (const [member, inSnapshot] of [['presentationSchema', 'schema'], ['presentationCapabilities', 'capabilities']]) {
    if (context[member] === undefined) continue;
    out[member] = context[member] === 'snapshot' ? snapshot.presentation[inSnapshot] : readJson(context[member]);
  }
  if (context.ruleContext === undefined) return out;
  const rule = path.posix.basename(path.posix.dirname(file));
  return { ...out, ...app.loadRuleFixture(rule).contextFor(path.posix.basename(file, '.json')) };
}

/** Returns the exit code. */
export async function main(argv = process.argv.slice(2), { print = console.log, outFile = abs(OUT_FILE) } = {}) {
  let base;
  let files;
  let app;
  try {
    if (argv.length > 0) throw new Error('usage: write-base-findings.mjs (no arguments)');
    base = phaseBase();
    requireUnchanged(base);
    files = [
      ...git('ls-tree', '-r', '--name-only', base, '--', EXAMPLES, FIXTURES).split('\n').filter((f) => f.endsWith('.json')),
      ...TRIALS.map((t) => `${t}/rounds/1/demo.json`),
    ].sort();
    app = await loadApp({
      'src/metadata/snapshot.ts': ['readSnapshot'],
      'src/project/hash.ts': ['sha256Hex'],
      'src/validator/gate.ts': ['validateDemo'],
      'src/validator/host-profile.ts': ['DEFAULT_RUN_CONFIGURATION'],
      'tests/helpers/demo-files.ts': ['loadRuleFixture'],
    });
  } catch (err) {
    print(`write-base-findings: refused: ${errText(err)}`);
    return 2;
  }

  try {
    const readJson = (file) => JSON.parse(fs.readFileSync(abs(file), 'utf8'));
    const seams = { readJson, exists: (file) => fs.existsSync(abs(file)), defaultRun: app.DEFAULT_RUN_CONFIGURATION };
    const leftOut = files.filter((file) => leftOutReason(file) !== undefined);
    const rows = files.filter((file) => leftOutReason(file) === undefined).map((file) => {
      const context = contextOf(file, seams);
      const bytes = new Uint8Array(fs.readFileSync(abs(file)));
      const { report } = app.validateDemo(bytes, validationContext(file, context, app, readJson));
      return { path: file, context, findings: findingsOf(report) };
    });
    fs.mkdirSync(path.dirname(outFile), { recursive: true });
    fs.writeFileSync(outFile, `${JSON.stringify({ schemaVersion: 1, phaseBase: base, rows }, null, 2)}\n`);

    for (const file of leftOut) print(`left out: ${file}: ${leftOutReason(file)}`);
    print(`${rows.length} rows, ${rows.reduce((n, r) => n + r.findings.length, 0)} findings; ${leftOut.length} files left out`);
    print(`write-base-findings: PASS ${rows.length + leftOut.length}/${files.length} checks`);
    return 0;
  } catch (err) {
    print(`write-base-findings: FAIL: ${errText(err)}`);
    return 1;
  }
}

if (import.meta.main) process.exitCode = await main();
