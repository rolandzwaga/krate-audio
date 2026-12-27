// The probe of unchanged-outputs.mjs (specs/krate-demo-phase18/plan.md section 3.9; FR-017, SC-008). It is no test of the
// application: the script copies it to tests/unit/zz-unchanged-outputs.test.ts in a tree of the phase base and in one of the
// working tree, runs it in both and compares what it writes. A Vitest case, because the engine helpers drive Vitest's fake
// timers. It uses only functions and helpers that the phase base has. No host, no plugin and no window: the fake hosts of
// the tests. For each input it writes the seven OUTPUTS of the script to `KRATE_DEMO_UNCHANGED_OUT/<input>/`, and beside
// the inputs `rule-texts.json`, the two texts that this phase changes.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, it } from 'vitest';

import { buildCatalog, serializeCatalog } from '../../src/authoring/catalog.ts';
import { compile } from '../../src/engine/compile.ts';
import { deterministicView, readExecutionLog } from '../../src/engine/execution-log.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { ParameterDumpEntry } from '../../src/host/types.ts';
import { generate } from '../../src/metadata/generate.ts';
import { DEFAULT_PATTERN_DIR } from '../../src/metadata/patterns.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { authoringView } from '../../src/metadata/views.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { serializeReport } from '../../src/validator/report.ts';
import { ruleOf } from '../../src/validator/rules.ts';
import { tables } from '../../src/validator/tables.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { FakePresentation } from '../helpers/fake-presentation.ts';
import { dumpEntry } from '../helpers/metadata-fixtures.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

useEngineHarness();

const PROFUNDUM_SIDECAR = fileURLToPath(new URL('../../../../plugins/profundum/demo/metadata.json', import.meta.url));
const FIXTURE_SIDECAR = fileURLToPath(new URL('../fixtures/metadata/fixture-sidecar.json', import.meta.url));

/** The names are the script's `INPUTS`. */
const INPUTS = [
  { name: 'profundum', demo: 'profundum/demo.json', snapshot: 'profundum/plugin-metadata.json', sidecar: PROFUNDUM_SIDECAR },
  { name: 'profundum-presentation', demo: 'profundum/demo.json', snapshot: 'profundum/plugin-metadata-presentation.json',
    sidecar: PROFUNDUM_SIDECAR },
  { name: 'fixture', demo: 'fixture-reference/demo.json', snapshot: 'fixture-reference/plugin-metadata.json',
    sidecar: FIXTURE_SIDECAR },
] as const;

function outDir(): string {
  const dir = process.env.KRATE_DEMO_UNCHANGED_OUT;
  if (dir === undefined || dir === '') throw new Error('KRATE_DEMO_UNCHANGED_OUT is not set: unchanged-outputs.mjs runs this probe');
  return dir;
}

function write(name: string, text: string): void {
  const file = path.join(outDir(), ...name.split('/'));
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, text);
}

/**
 * A folder of the same path in both runs, because the log holds hashes of files that name it. It is below the temporary
 * folder that the script makes new for each run.
 */
const workDir = (input: string, use: string): string => path.join(os.tmpdir(), input, use);

const pretty = (value: unknown): string => `${JSON.stringify(value, null, 2)}\n`;

// ---- the generator on a scripted host -------------------------------------------------------------------------------

/** The dump of a plugin that gives the snapshot's parameters. */
function dumpOf(snapshot: Snapshot): ParameterDumpEntry[] {
  const facts = new Map(snapshot.authoring.parameters.map((p) => [p.id, p]));
  return snapshot.adapter.parameters.map(({ semanticId, vstId, title }) => {
    const p = facts.get(semanticId);
    if (p === undefined) throw new Error(`the snapshot has no parameter ${semanticId}`);
    return dumpEntry({
      id: vstId, title, units: p.displayUnit, stepCount: p.stepCount ?? 0, isList: p.type === 'enumerated',
      canAutomate: p.isAutomatable, isReadOnly: p.isReadOnly, defaultNormalizedValue: p.defaultNormalizedValue,
      value: p.defaultNormalizedValue, valueString: String(p.defaultNormalizedValue),
      ...(p.values === undefined ? {} : { valueStrings: p.values.map((v) => v.name) }),
    });
  });
}

/** A host whose plugin is the snapshot's: its class, its parameters and its presentation schema. */
function scriptedHost(snapshot: Snapshot): FakeHostCore {
  const dump = dumpOf(snapshot);
  const { classId, name, vendor, version, category } = snapshot.plugin;
  const plugin = snapshot.presentation === undefined ? undefined
    : new FakePresentation({ schema: snapshot.presentation.schema },
      { clock: systemClock, sample: () => null, notify: () => undefined });
  const core = new FakeHostCore({
    dump, ...(plugin === undefined ? {} : { onPresentation: (method: string, params: unknown) => plugin.handle(method, params) }),
  });
  core.on('plugin.load', (_params, id) => {
    core.reply(id, {
      classInfo: { name, vendor, version, sdkVersion: 'VST 3.8.0', category, classId, controllerClassId: '1'.repeat(32) },
      parameterCount: dump.length, tailSamples: '0', latencySamples: 0,
      buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
      setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
    });
  });
  return core;
}

/**
 * The sidecar with LF line ends, and its presets, below `root`: the hash is one of bytes, and a checkout with
 * core.autocrlf and one without must not differ in it.
 */
function plantSidecar(root: string, source: string): string {
  const text = fs.readFileSync(source, 'utf8').replaceAll('\r\n', '\n');
  const { presetRoot } = JSON.parse(text) as { readonly presetRoot: string };
  const file = path.join(root, 'plugin', 'demo', 'metadata.json');
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, text);
  const presets = path.resolve(path.dirname(file), presetRoot);
  if (!presets.startsWith(root + path.sep)) throw new Error(`${presetRoot} of ${source} leaves the temporary folder`);
  fs.cpSync(path.resolve(path.dirname(source), presetRoot), presets, { recursive: true });
  return file;
}

async function generated(root: string, snapshot: Snapshot, sidecar: string): Promise<Snapshot> {
  const hostExe = path.join(root, 'krate_demo_host.exe');
  const modulePath = path.join(root, 'Stub.vst3');
  fs.mkdirSync(modulePath, { recursive: true });
  fs.writeFileSync(hostExe, 'never started: the launcher is a fake\n');
  fs.writeFileSync(path.join(modulePath, 'module.bin'), 'never loaded\n');
  const result = await driveEngine(generate({
    hostExe, modulePath, sidecarPath: plantSidecar(root, sidecar), patternDir: DEFAULT_PATTERN_DIR,
    workDir: path.join(root, 'work'), launcher: fakeLauncher(() => scriptedHost(snapshot)).launcher,
    env: { ...stubVst3Roots(root).overrides },
  }));
  return result.snapshot;
}

// ---- the engine on the fake engine host -----------------------------------------------------------------------------

/** The deterministic view of the log of each segment, as the engine wrote it. */
async function logViews(root: string, demo: Uint8Array, snapshot: Snapshot): Promise<unknown[]> {
  const project = await buildEngineProject(root, { demo, snapshot, runConfiguration: TEST_RUN_CONFIGURATION });
  const host = fakeEngineHost({
    clock: systemClock, snapshot,
    ...(snapshot.presentation === undefined ? {} : { presentation: { schema: snapshot.presentation.schema } }),
  });
  const capture = scriptedCapture({}, { clock: systemClock });
  const engine = createExecutionEngine({ openHost: host.openHost, createCapture: () => capture, clock: systemClock });
  try {
    const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'full',
      dryRun: false, env: project.env, commandLine: ['krate-demo', 'run'] }));
    if (result.kind !== 'ran') throw new Error(`the engine did not run: ${JSON.stringify(result).slice(0, 2000)}`);
    const { segments } = result.record;
    expect(segments.map((s) => `${s.id} ${s.outcome}`)).toEqual(segments.map((s) => `${s.id} completed`));
    return segments.map((s) => deterministicView(readExecutionLog(
      fs.readFileSync(path.join(project.dir, ...expectedPath('execution-log', s.id).split('/')), 'utf8'))));
  } finally {
    for (const session of host.sessions) if (!session.exited) session.process.exitWith(1, null);
    await settleEngine();
  }
}

// ---- the outputs ----------------------------------------------------------------------------------------------------

/** The demo-file contract's version, which the catalog names. */
function formatVersion(): number {
  const schema = JSON.parse(fs.readFileSync(new URL('../../contracts/demo-file/demo-file.schema.json', import.meta.url),
    'utf8')) as { readonly properties: { readonly schemaVersion: { readonly const: number } } };
  return schema.properties.schemaVersion.const;
}

it('writes the texts of the rule that this phase changes', () => {
  const { trigger, fixHint } = ruleOf('element_unavailable');
  write('rule-texts.json', pretty([trigger, fixHint]));
});

it.each(INPUTS)('writes the outputs of $name', async (input) => {
  const demoFile = path.join(DEMO_FILES_DIR, input.demo);
  const snapshotFile = path.join(DEMO_FILES_DIR, input.snapshot);
  const demo = new Uint8Array(fs.readFileSync(demoFile));
  const snapshot = readSnapshot(snapshotFile);
  const snapshotSha256 = sha256Hex(fs.readFileSync(snapshotFile));
  const pluginBuild = { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 };

  const fresh = await generated(workDir(input.name, 'generate'), snapshot, input.sidecar);
  write(`${input.name}/sidecar-hash.txt`, `${fresh.sources.sidecarSha256}\n`);
  write(`${input.name}/authoring-view.json`, pretty(fresh.authoring));

  write(`${input.name}/catalog.json`, serializeCatalog(buildCatalog({ view: authoringView(snapshot), tables: tables(snapshot),
    snapshotSha256, pluginBuild, krateDemoVersion: '0.1.0', formatVersion: formatVersion() })));

  const { report, validated } = validateDemo(demo, {
    snapshot, snapshotSha256, pluginBuild, runConfiguration: DEFAULT_RUN_CONFIGURATION,
    ...(snapshot.presentation === undefined ? {} : { presentationSchema: snapshot.presentation.schema,
      presentationCapabilities: snapshot.presentation.capabilities }),
  });
  write(`${input.name}/report.json`, serializeReport(report));
  write(`${input.name}/report.txt`, renderReportText(report));
  if (validated === undefined) throw new Error(`${input.demo} did not validate:\n${renderReportText(report)}`);

  const { sampleRate, blockSize } = DEFAULT_RUN_CONFIGURATION;
  write(`${input.name}/compiled-plan.json`, pretty(await compile(validated, { demoFilePath: demoFile, sampleRate, blockSize })));

  write(`${input.name}/execution-log-view.json`, pretty(await logViews(workDir(input.name, 'engine'), demo, snapshot)));
}, 180_000);
