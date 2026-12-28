// Stores the validation reports as they are before Phase 25 changes any code (specs/krate-demo-phase25 tasks.md T001; plan
// 7.3; SC-008). Run ONCE, from a clean tree: node specs/krate-demo-phase25/evidence/store-reports-before.mjs
//
// Writes records/reports-before/ beside this file: byte copies of the five snapshots of FR-052, the serialized report of every
// demo file below tests/fixtures/demo-files/ and authoring/examples/, and index.json, which holds all that is needed to make a
// report again. Exit 2, and nothing written, when the folder exists or a JSON file has no known place. Everything is computed
// before the first byte is written.
//
// index.json, paths with "/" and relative to apps/krate-demo:
//   snapshots[]  name, path, sha256; the copy is snapshots/<name>.json
//   files[]      path, sha256, snapshot (a name), report (relative to this folder), context
//   context      only what validateDemo is given beside the snapshot and its hash:
//     pluginBuild                "snapshot" (the version and bundle hash in the used snapshot's own `build`), or the values
//     presentationSchema,        "snapshot" (the used snapshot's own `presentation`), or the path of a JSON file; absent when
//     presentationCapabilities   the file is validated without one
//     runConfiguration, pluginFacts   the values; absent when none is given
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { readSnapshot } from '../../../apps/krate-demo/src/metadata/snapshot.ts';
import { sha256Hex } from '../../../apps/krate-demo/src/project/hash.ts';
import { validateDemo } from '../../../apps/krate-demo/src/validator/gate.ts';
import { serializeReport } from '../../../apps/krate-demo/src/validator/report.ts';

const FIXTURES = 'tests/fixtures/demo-files';
const EXAMPLES = 'authoring/examples';

const SNAPSHOTS = {
  example: `${FIXTURES}/example/plugin-metadata.json`,
  'fixture-reference': `${FIXTURES}/fixture-reference/plugin-metadata.json`,
  profundum: `${FIXTURES}/profundum/plugin-metadata.json`,
  'profundum-presentation': `${FIXTURES}/profundum/plugin-metadata-presentation.json`,
  seraphis: `${FIXTURES}/seraphis/plugin-metadata.json`,
};

const FROM_SNAPSHOT = { pluginBuild: 'snapshot', presentationSchema: 'snapshot', presentationCapabilities: 'snapshot' };

// FR-040 removes this rule, so its fixtures have no report after this phase.
const LEFT_OUT = `${FIXTURES}/rules/midi_type_not_supported/`;

// The JSON files of the fixture folders that are no demo file.
const NO_DEMO = /\/(plugin-metadata[^/]*|plugin-build|presentation-schema[^/]*|presentation\/[^/]*|run-configuration|context|expect)\.json$/;

/** The snapshot and the context of a demo file: the ones the application's own tests validate it with. */
function placeOf(file, readJson) {
  const exampleBuild = () => {
    const { pluginVersion, bundleSha256 } = readJson(`${FIXTURES}/example/plugin-build.json`);
    return { pluginVersion, bundleSha256 };
  };
  const reference = (snapshot) => ({
    snapshot,
    context: { pluginBuild: 'snapshot', runConfiguration: readJson(`${path.posix.dirname(file)}/run-configuration.json`).process },
  });

  const rule = /^tests\/fixtures\/demo-files\/rules\/([^/]+)\/(accept|reject|flagged)\.json$/.exec(file);
  if (rule !== null) return { snapshot: 'example', context: { pluginBuild: exampleBuild(), ...ruleContext(rule[1], rule[2], readJson) } };
  switch (file) {
    case `${FIXTURES}/cap/over-200.json`:
      return { snapshot: 'example', context: { pluginBuild: exampleBuild() } };
    case `${FIXTURES}/example/show-filter-cutoff.json`:
      return {
        snapshot: 'example',
        context: { pluginBuild: exampleBuild(), presentationSchema: `${FIXTURES}/example/presentation-schema.json` },
      };
    case `${FIXTURES}/example/spanning-actions.json`:
      return {
        snapshot: 'example',
        context: {
          pluginBuild: exampleBuild(),
          presentationSchema: `${FIXTURES}/example/presentation/schema.json`,
          presentationCapabilities: `${FIXTURES}/example/presentation/capabilities.json`,
        },
      };
    case `${FIXTURES}/profundum/demo.json`:
      return { snapshot: 'profundum', context: { pluginBuild: 'snapshot' } };
    case `${FIXTURES}/profundum-reference/demo.json`:
      return reference('profundum');
    case `${FIXTURES}/fixture-reference/demo.json`:
      return reference('fixture-reference');
    default:
  }
  if (file.startsWith(`${EXAMPLES}/profundum/`)) return { snapshot: 'profundum-presentation', context: FROM_SNAPSHOT };
  if (file.startsWith(`${EXAMPLES}/seraphis/`)) return { snapshot: 'seraphis', context: FROM_SNAPSHOT };
  throw new Error(`${file} has no known snapshot and context`);
}

/** The members of a rule's context.json: the shared ones, then the section of this fixture; documents stay paths. */
function ruleContext(rule, kind, readJson) {
  const all = readJson(`${FIXTURES}/rules/${rule}/context.json`, {});
  const { accept, reject, flagged, ...shared } = all;
  const context = { ...shared, ...{ accept, reject, flagged }[kind] };
  for (const member of ['presentationSchema', 'presentationCapabilities']) {
    if (context[member] !== undefined) context[member] = `${FIXTURES}/${context[member]}`;
  }
  return context;
}

/** What validateDemo takes, from an index entry's `context` and the snapshot it names. */
function validationContext(context, snapshot, snapshotSha256, readJson) {
  const { pluginVersion, bundleSha256 } = snapshot.build;
  const out = {
    ...context, snapshot, snapshotSha256,
    pluginBuild: context.pluginBuild === 'snapshot' ? { pluginVersion, bundleSha256 } : context.pluginBuild,
  };
  for (const [member, inSnapshot] of [['presentationSchema', 'schema'], ['presentationCapabilities', 'capabilities']]) {
    if (context[member] === undefined) continue;
    out[member] = context[member] === 'snapshot' ? snapshot.presentation[inSnapshot] : readJson(context[member]);
  }
  return out;
}

/** Every file's bytes by its path in the target folder, and the two counts. */
function collect(appDir) {
  const bytesOf = (file) => fs.readFileSync(path.join(appDir, file));
  const readJson = (file, otherwise) => (
    otherwise !== undefined && !fs.existsSync(path.join(appDir, file)) ? otherwise : JSON.parse(bytesOf(file).toString('utf8')));
  const jsonBelow = (dir) => (fs.existsSync(path.join(appDir, dir))
    ? fs.readdirSync(path.join(appDir, dir), { recursive: true }).map((f) => `${dir}/${f.replaceAll('\\', '/')}`) : [])
    .filter((f) => f.endsWith('.json'));

  // The copies are compared byte for byte: git must not change their line ends on a checkout.
  const out = new Map([['.gitattributes', '* -text\n']]);
  const snapshots = Object.entries(SNAPSHOTS).map(([name, file]) => {
    const bytes = bytesOf(file);
    out.set(`snapshots/${name}.json`, bytes);
    return { name, path: file, sha256: sha256Hex(bytes) };
  });
  const parsed = new Map(snapshots.map((s) => [s.name, { sha256: s.sha256, snapshot: readSnapshot(path.join(appDir, s.path)) }]));

  const files = [...jsonBelow(FIXTURES), ...jsonBelow(EXAMPLES)]
    .filter((f) => !f.startsWith(LEFT_OUT) && !NO_DEMO.test(f))
    .sort()
    .map((file) => {
      const { snapshot: name, context } = placeOf(file, readJson);
      const { snapshot, sha256 } = parsed.get(name);
      const bytes = new Uint8Array(bytesOf(file));
      const { report } = validateDemo(bytes, validationContext(context, snapshot, sha256, readJson));
      out.set(`reports/${file}`, serializeReport(report));
      return { path: file, sha256: sha256Hex(bytes), snapshot: name, report: `reports/${file}`, context };
    });
  out.set('index.json', `${JSON.stringify({ schemaVersion: 1, snapshots, files }, null, 2)}\n`);
  return { out, reports: files.length, snapshots: snapshots.length };
}

/** Returns the exit code. */
export function main({
  appDir = fileURLToPath(new URL('../../../apps/krate-demo/', import.meta.url)),
  outDir = fileURLToPath(new URL('./records/reports-before', import.meta.url)),
  print = console.log,
} = {}) {
  try {
    if (fs.existsSync(outDir)) throw new Error(`${outDir} exists; the reports are stored once, before the first code change`);
    const { out, reports, snapshots } = collect(appDir);
    for (const [name, bytes] of out) {
      const file = path.join(outDir, name);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, bytes, { flag: 'wx' });
    }
    print(`store-reports-before: wrote ${reports} reports and ${snapshots} snapshots`);
    return 0;
  } catch (e) {
    print(`store-reports-before: refused: ${e instanceof Error ? e.message : String(e)}`);
    return 2;
  }
}

if (import.meta.main) process.exitCode = main();
