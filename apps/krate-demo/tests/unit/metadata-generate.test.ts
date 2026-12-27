// FR-020, FR-022, FR-034, FR-036, FR-039, SC-005 (gate), SC-007 (vitest), SC-008 (class mismatch), SC-013 (vitest),
// SC-016 (shutdown per outcome), SC-017 (gate): the two-session generator against the in-memory fake host
// (specs/krate-demo-phase6/plan.md section 3.16 and section 7.2 row `metadata-generate.test.ts`; tasks.md T030).
// Every input (host executable stand-in, `.vst3` bundle, sidecar, pattern directory, preset tree) is written in the
// test's temp directory; each spawned fake host plays one session, scripted per case.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { HostAdapterError } from '../../src/host/index.ts';
import type { ParameterDumpEntry } from '../../src/host/index.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import type { PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { TABLE_POINTS } from '../../src/metadata/display.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import type { DriftFinding } from '../../src/metadata/errors.ts';
import { generate } from '../../src/metadata/generate.ts';
import type { GenerateOptions } from '../../src/metadata/generate.ts';
import { validateSnapshotShape } from '../../src/metadata/schemas.ts';
import { serializeSnapshot } from '../../src/metadata/snapshot.ts';
import type { Sidecar } from '../../src/metadata/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakeHostMidi } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { listTree } from '../helpers/listing.ts';
import { dumpEntry, presetBytes, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const CLASS_ID = 'E6E4FE57C136AA06A827A45704697E0B';
const OTHER_CLASS_ID = 'D2B1C4A3F6E5A8B7C0D9E2F1A4B3C6D5';
const THIRD_CLASS_ID = '11112222333344445555666677778888';
/** STATUS_STACK_BUFFER_OVERRUN as an exit code, as host-adapter.test.ts uses it for a crash. */
const CRASH_EXIT = 3235774465;

const GAIN = 0;
const BYPASS = 1;
const METER = 2;
const PITCH_BEND = 3;

/** `ParameterInfo::kCanAutomate` and `kIsBypass` (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:75, :102). */
const K_CAN_AUTOMATE = 1 << 0;
const K_IS_BYPASS = 1 << 16;

const CLASS_INFO = {
  name: 'Fake Fixture', vendor: 'Krate Audio Test', version: '1.2.3', sdkVersion: 'VST 3.8.0',
  category: 'Audio Module Class', classId: CLASS_ID, controllerClassId: 'ABCDEF0123456789ABCDEF0123456789',
};

const BUNDLE_FILE = ['Contents', 'x86_64-win', 'Fake.vst3'];
const BUNDLE_BYTES = 'stand-in module bytes\n';

/** Gain continuous (a table), Bypass a named 1-step parameter (values), Meter read-only (current), Pitch Bend hidden. */
function baseDump(overrides?: { gainValue?: number; bypassNames?: readonly string[] }): ParameterDumpEntry[] {
  const gainValue = overrides?.gainValue ?? 0.5;
  return [
    dumpEntry({ id: GAIN, title: 'Gain', units: 'dB', value: gainValue, valueString: String(gainValue) }),
    dumpEntry({
      id: BYPASS, title: 'Bypass', stepCount: 1, defaultNormalizedValue: 0, value: 0, valueString: 'Off',
      valueStrings: overrides?.bypassNames ?? ['Off', 'On'], isBypass: true, flags: K_CAN_AUTOMATE | K_IS_BYPASS,
    }),
    dumpEntry({
      id: METER, title: 'Meter', units: '%', value: 0.25, valueString: '25 %', isReadOnly: true, canAutomate: false,
      flags: 0,
    }),
    dumpEntry({ id: PITCH_BEND, title: 'Pitch Bend', isHidden: true }),
  ];
}

/** Channels 0 to 14, listed by channel: controllers 11 and 7 on Gain, pitch bend on the hidden parameter, 2 programs. */
const LISTENS: FakeHostMidi = {
  controllers: Array.from({ length: 15 }, (_, channel) => [
    { kind: 'controlChange' as const, controller: 11, channel, id: GAIN, default: 64 },
    { kind: 'controlChange' as const, controller: 7, channel, id: GAIN, default: 64 },
    { kind: 'pitchBend' as const, channel, id: PITCH_BEND, default: 8192 },
  ]).flat(),
  programs: Array.from({ length: 15 }, (_, channel) => ({ channel, id: BYPASS, count: 2 })),
};

function sidecar(): Sidecar {
  return {
    schemaVersion: 1,
    plugin: { id: 'fixture', classId: CLASS_ID },
    presetRoot: '../presets',
    parameters: [
      {
        id: 'output.gain', vstId: GAIN, title: 'Gain', description: 'The output level.', page: 'page.main',
        relatedParameterIds: ['output.bypass'], documentationSectionIds: ['output-gain'],
      },
      { id: 'output.bypass', vstId: BYPASS, title: 'Bypass', description: 'Passes the input through.', page: 'page.main' },
      {
        id: 'output.meter', vstId: METER, title: 'Meter', name: 'Output meter', description: 'The output meter.',
        page: 'page.meters', section: 'Meters',
      },
    ],
    pages: [
      { id: 'page.main', name: 'Main', parameterIds: ['output.gain', 'output.bypass'] },
      { id: 'page.meters', name: 'Meters', parameterIds: ['output.meter'], parentPageId: 'page.main' },
    ],
    features: [
      {
        id: 'feature.output', name: 'Output', description: 'Sets the output level.',
        relatedParameterIds: ['output.gain', 'output.bypass'],
      },
      {
        id: 'feature.metering', name: 'Metering', description: 'Shows the output level.',
        relatedParameterIds: ['output.meter'], relatedPageIds: ['page.meters'],
      },
    ],
    presets: [
      { id: 'preset.init', file: 'Init.vstpreset', description: 'The default sound.' },
      { id: 'preset.deep', file: 'Bass/Deep.vstpreset', tags: ['bass'], useCases: ['A deep bass line.'] },
    ],
    scenarioHints: [
      {
        id: 'hint.level', title: 'Level', description: 'Turn the gain up.', relatedFeatureIds: ['feature.output'],
        suggestedMidiPatternId: 'pattern.one_note',
      },
      {
        id: 'hint.meter', title: 'Meter', description: 'Watch the meter.', relatedFeatureIds: ['feature.metering'],
        requiredParameterIds: ['output.meter'], suggestedMidiPatternId: 'pattern.two_notes',
      },
    ],
  };
}

/** The sidecar without Gain, for a plugin whose dump has no parameter that needs a table. */
function sidecarWithoutGain(): Sidecar {
  const base = sidecar();
  const drop = (ids: readonly string[]): string[] => ids.filter((id) => id !== 'output.gain');
  return {
    ...base,
    parameters: base.parameters.filter((p) => p.id !== 'output.gain'),
    pages: base.pages.map((p) => ({ ...p, parameterIds: drop(p.parameterIds) })),
    features: base.features.map((f) => ({ ...f, relatedParameterIds: drop(f.relatedParameterIds) })),
  };
}

/** Every top-level array reversed: the same content in another order (SC-013). */
function reordered(s: Sidecar): Sidecar {
  return {
    ...s,
    parameters: [...s.parameters].reverse(),
    pages: [...s.pages].reverse(),
    features: [...s.features].reverse(),
    presets: [...s.presets].reverse(),
    scenarioHints: [...s.scenarioHints].reverse(),
  };
}

const PATTERNS = [
  {
    schemaVersion: 1, id: 'pattern.one_note', name: 'One note', description: 'One low note held for a second.',
    durationMs: 2000,
    events: [
      { timeMs: 0, type: 'noteOn', channel: 0, note: 36, velocity: 100 },
      { timeMs: 1000, type: 'noteOff', channel: 0, note: 36 },
    ],
  },
  {
    schemaVersion: 1, id: 'pattern.two_notes', name: 'Two notes', description: 'Two low notes, one after the other.',
    durationMs: 1000,
    events: [
      { timeMs: 0, type: 'noteOn', channel: 0, note: 36, velocity: 100 },
      { timeMs: 400, type: 'noteOff', channel: 0, note: 36 },
      { timeMs: 500, type: 'noteOn', channel: 0, note: 48, velocity: 100 },
      { timeMs: 900, type: 'noteOff', channel: 0, note: 48 },
    ],
  },
];

interface Tree {
  readonly root: string;
  readonly hostExe: string;
  readonly modulePath: string;
  readonly sidecarPath: string;
  readonly patternDir: string;
  readonly presetRoot: string;
  readonly env: NodeJS.ProcessEnv;
}

function sha256(bytes: Uint8Array | string): string {
  return createHash('sha256').update(bytes).digest('hex');
}

/** Writes the host stand-in, the bundle, the sidecar at `<root>/plugin/demo/metadata.json`, its presets and patterns. */
function writeTree(root: string, s: Sidecar = sidecar()): Tree {
  const stubs = stubVst3Roots(root);
  const hostExe = path.join(root, 'bin', 'krate_demo_host.exe');
  fs.mkdirSync(path.dirname(hostExe), { recursive: true });
  fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');

  const modulePath = path.join(root, 'build', 'Fake.vst3');
  const moduleFile = path.join(modulePath, ...BUNDLE_FILE);
  fs.mkdirSync(path.dirname(moduleFile), { recursive: true });
  fs.writeFileSync(moduleFile, BUNDLE_BYTES);

  const sidecarPath = path.join(root, 'plugin', 'demo', 'metadata.json');
  writeJsonFile(sidecarPath, s);
  const presetRoot = path.join(root, 'plugin', 'presets');
  fs.mkdirSync(path.join(presetRoot, 'Bass'), { recursive: true });
  fs.writeFileSync(path.join(presetRoot, 'Init.vstpreset'), presetBytes(CLASS_ID));
  fs.writeFileSync(path.join(presetRoot, 'Bass', 'Deep.vstpreset'), presetBytes(CLASS_ID, { size: 80 }));

  const patternDir = path.join(root, 'patterns');
  for (const p of PATTERNS) writeJsonFile(path.join(patternDir, `${p.id}.json`), p);

  return { root, hostExe, modulePath, sidecarPath, patternDir, presetRoot, env: { ...stubs.overrides } };
}

/** A fake core whose raw output line can be written, so a case can send a host error with the real host's message. */
class ScriptedCore extends FakeHostCore {
  #raw: ((line: string) => void) | undefined;

  override attach(write: (line: string) => void): void {
    this.#raw = write;
    super.attach(write);
  }

  sendRaw(message: unknown): void {
    if (this.#raw === undefined) throw new Error('ScriptedCore: not attached');
    this.#raw(JSON.stringify(message));
  }
}

/** How one spawned fake host behaves. */
interface SessionScript {
  readonly dump?: readonly ParameterDumpEntry[];
  readonly classInfo?: typeof CLASS_INFO;
  /** `plugin.load` is refused `class_not_found` with this message (the real host's form, plugin_session.cpp:202-205). */
  readonly classNotFound?: string;
  /** The `plugin.listParameters` reply; `undefined` answers `dump`. */
  readonly listed?: (core: FakeHostCore) => readonly ParameterDumpEntry[] | undefined;
  /** The host exits with a crash code instead of answering `param.get`. */
  readonly crashOnParamGet?: boolean;
  /** What the plugin listens to (default: nothing). */
  readonly midi?: FakeHostMidi;
  /** The plugin has the Presentation API and gives this schema (Phase 18 FR-011). */
  readonly schema?: PresentationSchemaDocument;
}

interface FakeHosts {
  readonly launcher: HostLauncher;
  readonly spawns: ReturnType<typeof fakeLauncher>['spawns'];
  readonly cores: readonly ScriptedCore[];
  readonly exited: readonly boolean[];
  /** `spawn <i>` and `shutdown <i>` in the order they happened. */
  readonly timeline: readonly string[];
}

function loadResult(classInfo: typeof CLASS_INFO, dump: readonly ParameterDumpEntry[]): unknown {
  return {
    classInfo,
    parameterCount: dump.length,
    tailSamples: '0',
    latencySamples: 0,
    buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
    setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
  };
}

/** The i-th spawn plays `scripts[i]` (the last script for any later spawn). */
function fakeHosts(scripts: readonly SessionScript[] = [{}]): FakeHosts {
  const cores: ScriptedCore[] = [];
  const exited: boolean[] = [];
  const timeline: string[] = [];
  const fake = fakeLauncher(() => {
    const script = scripts[Math.min(cores.length, scripts.length - 1)] ?? {};
    const dump = script.dump ?? baseDump();
    const core = new ScriptedCore({ dump });
    core.on('plugin.load', (_params, id) => {
      if (script.classNotFound === undefined) {
        core.reply(id, loadResult(script.classInfo ?? CLASS_INFO, dump));
        return;
      }
      core.sendRaw({
        jsonrpc: '2.0', protocol: 1, id,
        error: { code: -32004, message: script.classNotFound, data: { name: 'class_not_found', path: '/params/classId' } },
      });
    });
    core.on('plugin.listParameters', (_params, id) => {
      core.reply(id, {
        parameters: script.listed?.(core) ?? dump, midi: script.midi ?? { controllers: [], programs: [] },
      });
    });
    const { schema } = script;
    if (schema !== undefined) {
      const { apiVersion, pluginId, capabilities, highlightStyles } = schema;
      core.on('presentation.getCapabilities', (_params, id) => {
        core.reply(id, {
          supported: true,
          response: { apiVersion, pluginId, capabilities, highlightStyles, maxHighlights: 1, editorIndependentOperations: [] },
        });
      });
      core.on('presentation.getSchema', (_params, id) => {
        core.reply(id, { response: schema });
      });
    }
    if (script.crashOnParamGet === true) {
      core.on('param.get', () => {
        setImmediate(() => {
          fake.last().exitWith(CRASH_EXIT, null);
        });
        return 'none';
      });
    }
    cores.push(core);
    return core;
  });

  const launcher: HostLauncher = (exe, args, env) => {
    fake.launcher(exe, args, env);
    const child = fake.last();
    const index = cores.length - 1;
    const core = cores[index];
    if (core === undefined) throw new Error('fakeHosts: no core for the spawn');
    timeline.push(`spawn ${String(index)}`);
    exited.push(false);
    child.once('exit', () => {
      exited[index] = true;
    });
    core.on('host.shutdown', (_params, id) => {
      timeline.push(`shutdown ${String(index)}`);
      core.reply(id, { exiting: true });
      setImmediate(() => {
        child.closeStdout();
        child.exitWith(0, null);
      });
    });
    return child;
  };
  return { launcher, spawns: fake.spawns, cores, exited, timeline };
}

function options(tree: Tree, hosts: FakeHosts, work = 'work'): GenerateOptions {
  return {
    hostExe: tree.hostExe,
    modulePath: tree.modulePath,
    sidecarPath: tree.sidecarPath,
    patternDir: tree.patternDir,
    workDir: path.join(tree.root, work),
    launcher: hosts.launcher,
    env: tree.env,
  };
}

async function failure(promise: Promise<unknown>): Promise<unknown> {
  try {
    await promise;
  } catch (error) {
    return error;
  }
  throw new Error('expected a rejection');
}

function expectMetadataError(error: unknown, name: string): MetadataError {
  expect(error).toBeInstanceOf(MetadataError);
  const e = error as MetadataError;
  expect(e.name_).toBe(name);
  return e;
}

function methods(core: FakeHostCore | undefined): string[] {
  return (core?.received ?? []).map((r) => r.method);
}

function sentIds(core: FakeHostCore | undefined, method: string): number[] {
  return (core?.received ?? []).filter((r) => r.method === method).map((r) => (r.params as { id: number }).id);
}

/** Every spawned host got `host.shutdown` (or crashed) and has exited (FR-020). */
function expectAllEnded(hosts: FakeHosts, crashed: readonly number[] = []): void {
  hosts.cores.forEach((core, i) => {
    if (!crashed.includes(i)) expect(methods(core)).toContain('host.shutdown');
  });
  expect(hosts.exited).toEqual(hosts.cores.map(() => true));
}

describe('generate(): the two-session generator (FR-020 to FR-039)', () => {
  const temp = useTempDir('krate-demo-p6-generate-');

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });

  afterEach(() => {
    vi.useRealTimers();
  });

  it('two sessions, one after the other, dump with empty map, sampling with the adapter map (0 missing IDs)', async () => {
    const tree = writeTree(temp.path);
    const hosts = fakeHosts();
    const result = await generate(options(tree, hosts));

    // Two spawns, never together: the second starts after the first was shut down.
    expect(hosts.spawns).toHaveLength(2);
    expect(hosts.timeline).toEqual(['spawn 0', 'shutdown 0', 'spawn 1', 'shutdown 1']);
    expectAllEnded(hosts);
    // Each session's host log is in its own subdirectory of the work directory.
    const workDir = path.join(tree.root, 'work');
    expect(hosts.spawns[0]?.args).toEqual(['--log', path.join(workDir, 'dump', 'host-log.jsonl')]);
    expect(hosts.spawns[1]?.args).toEqual(['--log', path.join(workDir, 'sampling', 'host-log.jsonl')]);
    expect(fs.existsSync(path.join(workDir, 'dump', 'host-session.json'))).toBe(true);
    expect(fs.existsSync(path.join(workDir, 'sampling', 'host-session.json'))).toBe(true);

    const [dumpCore, samplingCore] = hosts.cores;
    // Both load the sidecar's class from the bundle.
    for (const core of [dumpCore, samplingCore]) {
      const load = core?.received.find((r) => r.method === 'plugin.load');
      expect(load?.params).toEqual({ path: tree.modulePath, classId: CLASS_ID });
    }
    // The dump session sets and reads nothing (its map is empty); neither session failed its map check.
    expect(methods(dumpCore).filter((m) => m.startsWith('param.'))).toEqual([]);
    expect(methods(dumpCore)).not.toContain('plugin.unload');
    expect(methods(samplingCore)).not.toContain('plugin.unload');
    // The sampling session sets and reads only the parameter that needs a table (never the read-only Meter).
    expect(new Set(sentIds(samplingCore, 'param.set'))).toEqual(new Set([GAIN]));
    expect(new Set(sentIds(samplingCore, 'param.get'))).toEqual(new Set([GAIN]));
    // Eleven points, the default, then the value before the points.
    expect(sentIds(samplingCore, 'param.set')).toHaveLength(TABLE_POINTS.length + 2);

    const { snapshot } = result;
    expect(validateSnapshotShape(snapshot)).toEqual([]);
    expect(snapshot.plugin).toStrictEqual({
      id: 'fixture', name: 'Fake Fixture', vendor: 'Krate Audio Test', category: 'Audio Module Class',
      classId: CLASS_ID, version: '1.2.3',
    });
    expect(snapshot.authoring.plugin).toStrictEqual({
      id: 'fixture', name: 'Fake Fixture', vendor: 'Krate Audio Test', version: '1.2.3',
    });
    expect(snapshot.authoring.parameters.map((p) => p.id)).toEqual(['output.gain', 'output.bypass', 'output.meter']);
    const [gain, bypass, meter] = snapshot.authoring.parameters;
    expect(gain?.type).toBe('continuous');
    expect(gain?.displayFormat).toStrictEqual({
      kind: 'table',
      default: '0.5',
      points: TABLE_POINTS.map((v) => ({ normalizedValue: v, display: String(v) })),
    });
    expect(gain?.relatedParameterIds).toEqual(['output.bypass']);
    expect(gain?.documentationSectionIds).toEqual(['output-gain']);
    expect(bypass?.type).toBe('boolean');
    expect(bypass?.displayFormat).toStrictEqual({ kind: 'values' });
    expect(bypass?.values).toStrictEqual([
      { index: 0, name: 'Off', normalizedValue: 0 },
      { index: 1, name: 'On', normalizedValue: 1 },
    ]);
    expect(meter?.name).toBe('Output meter');
    expect(meter?.displayFormat).toStrictEqual({ kind: 'current', display: '25 %' });
    expect(meter?.isReadOnly).toBe(true);
    expect(meter?.isAutomatable).toBe(false);

    expect(snapshot.adapter.parameters).toStrictEqual([
      { semanticId: 'output.gain', vstId: GAIN, title: 'Gain' },
      { semanticId: 'output.bypass', vstId: BYPASS, title: 'Bypass' },
      { semanticId: 'output.meter', vstId: METER, title: 'Meter' },
    ]);
    const deep = path.join(tree.presetRoot, 'Bass', 'Deep.vstpreset');
    const init = path.join(tree.presetRoot, 'Init.vstpreset');
    expect(snapshot.adapter.presets).toStrictEqual([
      { presetId: 'preset.deep', path: deep, sha256: sha256(fs.readFileSync(deep)) },
      { presetId: 'preset.init', path: init, sha256: sha256(fs.readFileSync(init)) },
    ]);
    expect(snapshot.authoring.presets).toStrictEqual([
      { id: 'preset.deep', name: 'Deep', category: 'Bass', tags: ['bass'], useCases: ['A deep bass line.'] },
      { id: 'preset.init', name: 'Init', category: '', description: 'The default sound.' },
    ]);
    expect(snapshot.authoring.pages.map((p) => p.id)).toEqual(['page.main', 'page.meters']);
    expect(snapshot.authoring.features.map((f) => f.id)).toEqual(['feature.metering', 'feature.output']);
    expect(snapshot.authoring.scenarioHints.map((h) => h.id)).toEqual(['hint.level', 'hint.meter']);
    expect(snapshot.patterns.map((p) => p.id)).toEqual(['pattern.one_note', 'pattern.two_notes']);
    expect(snapshot.authoring.patterns).toStrictEqual(snapshot.patterns);
    expect(snapshot.sources.patterns.map((p) => p.id)).toEqual(['pattern.one_note', 'pattern.two_notes']);
    expect(snapshot.sources.sidecarSha256).toMatch(/^[0-9a-f]{64}$/);
    expect(result.warnings).toEqual([]);
  });

  it('no table needed → no sampling session', async () => {
    const tree = writeTree(temp.path, sidecarWithoutGain());
    const dump = baseDump().filter((e) => e.id !== GAIN);
    const hosts = fakeHosts([{ dump }]);
    const result = await generate(options(tree, hosts));

    expect(hosts.spawns).toHaveLength(1);
    expect(hosts.timeline).toEqual(['spawn 0', 'shutdown 0']);
    expectAllEnded(hosts);
    expect(methods(hosts.cores[0]).filter((m) => m.startsWith('param.'))).toEqual([]);
    expect(result.snapshot.authoring.parameters.map((p) => p.displayFormat.kind)).toEqual(['values', 'current']);
    expect(fs.existsSync(path.join(tree.root, 'work', 'sampling'))).toBe(false);
  });

  it('sidecar vstId absent → parameter_removed, no sampling session', async () => {
    const base = sidecar();
    const tree = writeTree(temp.path, {
      ...base,
      parameters: [...base.parameters, { id: 'output.drive', vstId: 9, title: 'Drive', description: 'The drive.' }],
    });
    const hosts = fakeHosts();
    const error = expectMetadataError(await failure(generate(options(tree, hosts))), 'drift');

    expect(error.message).toBe('parameter_removed: ParamID 9 "Drive" (sidecar output.drive)\n');
    const { findings } = error.data as { findings: readonly DriftFinding[] };
    expect(findings.map((f) => f.kind)).toEqual(['parameter_removed']);
    expect(hosts.spawns).toHaveLength(1);
    expectAllEnded(hosts);
  });

  it('sampling dump differs → dump_unstable', async () => {
    const tree = writeTree(temp.path);
    const hosts = fakeHosts([{}, { dump: baseDump({ gainValue: 0.6 }) }]);
    const error = expectMetadataError(await failure(generate(options(tree, hosts))), 'dump_unstable');

    expect(error.message).toContain('ParamID 0 "Gain"');
    expect(error.message).not.toContain('Bypass');
    expect(hosts.spawns).toHaveLength(2);
    // Refused at the sampling session's open dump, before any set.
    expect(sentIds(hosts.cores[1], 'param.set')).toEqual([]);
  });

  it('class_mismatch names both', async () => {
    const tree = writeTree(temp.path);
    const hosts = fakeHosts([{ classInfo: { ...CLASS_INFO, classId: OTHER_CLASS_ID } }]);
    const error = expectMetadataError(await failure(generate(options(tree, hosts))), 'class_mismatch');

    expect(error.message).toContain(CLASS_ID);
    expect(error.message).toContain(OTHER_CLASS_ID);
    const { findings } = error.data as { findings: readonly DriftFinding[] };
    expect(findings).toHaveLength(1);
    expect(findings[0]?.kind).toBe('class_mismatch');
    expect(hosts.spawns).toHaveLength(1);
  });

  it('plugin.load answered class_not_found → class_mismatch naming the sidecar class ID and the host\'s class list, data.findings one class_mismatch, no sampling session', async () => {
    const tree = writeTree(temp.path);
    const hostMessage =
      `no audio module class ${CLASS_ID} in the module; its audio module classes: ${OTHER_CLASS_ID}, ${THIRD_CLASS_ID}`;
    const hosts = fakeHosts([{ classNotFound: hostMessage }]);
    const error = expectMetadataError(await failure(generate(options(tree, hosts))), 'class_mismatch');

    expect(error.message).toBe(`class_mismatch: sidecar ${CLASS_ID}; module ${OTHER_CLASS_ID}, ${THIRD_CLASS_ID}`);
    const data = error.data as { findings: readonly DriftFinding[]; hostError: string };
    expect(data.findings).toHaveLength(1);
    expect(data.findings[0]?.kind).toBe('class_mismatch');
    expect(data.hostError).toBe('class_not_found');
    expect(hosts.spawns).toHaveLength(1);
    expect(hosts.exited).toEqual([true]);
    expect(methods(hosts.cores[0])).not.toContain('plugin.listParameters');
  });

  it('no hints still writes a snapshot', async () => {
    const tree = writeTree(temp.path, { ...sidecar(), scenarioHints: [] });
    const result = await generate(options(tree, fakeHosts()));

    expect(result.snapshot.authoring.scenarioHints).toEqual([]);
    expect(validateSnapshotShape(result.snapshot)).toEqual([]);
    expect(result.report).toContain('hints 0,');
  });

  // Phase 14 FR-039, SC-014: ordinal order puts 'G' and 'S' before 'a' and 'm'.
  it('the authoring view carries the pronunciation list sorted by term, in the same bytes for any sidecar order', async () => {
    const mass = { term: 'mass', sayAs: 'mass, as in weight' };
    const subWeight = { term: 'Sub Weight', sayAs: 'sub weight' };
    const aliasing = { term: 'aliasing', sayAs: 'ay-lee-as-ing' };
    const growl = { term: 'Growl', sayAs: 'growl' };
    const tree = writeTree(temp.path, { ...sidecar(), pronunciation: [mass, subWeight, aliasing, growl] });
    const first = await generate(options(tree, fakeHosts(), 'work-1'));

    expect(first.snapshot.authoring.pronunciation).toEqual([growl, subWeight, aliasing, mass]);
    expect(validateSnapshotShape(first.snapshot)).toEqual([]);

    writeJsonFile(tree.sidecarPath, { ...sidecar(), pronunciation: [growl, aliasing, mass, subWeight] });
    const second = await generate(options(tree, fakeHosts(), 'work-2'));
    expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(first.snapshot));
  });

  it('without a pronunciation list the member is absent, not undefined', async () => {
    const tree = writeTree(temp.path);
    const result = await generate(options(tree, fakeHosts()));

    expect(Object.keys(result.snapshot.authoring)).not.toContain('pronunciation');
  });

  // Phase 18 FR-010, FR-011, SC-004 (specs/krate-demo-phase18/tasks.md T020).
  describe("the sidecar's covered elements (Phase 18)", () => {
    const LEFT_OUT = 'coveredElements left out: the plugin has no presentation schema';
    const SCHEMA: PresentationSchemaDocument = {
      apiVersion: { major: 1, minor: 0 }, pluginId: 'fixture', schemaRevision: 1, schemaGeneration: 1,
      elements: [
        { id: 'env.drawer_panel', type: 'panel', label: 'Drawer', actions: ['expand', 'collapse'] },
        { id: 'mod.matrix_panel', type: 'panel', label: 'Matrix', actions: ['expand', 'collapse'] },
        { id: 'osc.wave_control', type: 'control', label: 'Wave', actions: ['highlight'] },
        { id: 'osc.level_control', type: 'control', label: 'Level', actions: ['highlight'] },
      ],
      actionTypes: ['expand', 'collapse', 'highlight'], capabilities: ['panel_expansion', 'highlighting'],
      highlightStyles: ['demo_focus'],
    };
    const DRAWER = { panelId: 'env.drawer_panel', elementIds: ['osc.wave_control', 'osc.level_control'] };
    const MATRIX = { panelId: 'mod.matrix_panel', elementIds: ['osc.level_control'] };

    it('two orders of the entries give the same snapshot bytes, sorted by panelId', async () => {
      const tree = writeTree(temp.path, { ...sidecar(), coveredElements: [MATRIX, DRAWER] });
      const first = await generate(options(tree, fakeHosts([{ schema: SCHEMA }]), 'work-1'));

      // The order inside `elementIds` is the sidecar's.
      expect(first.snapshot.authoring.coveredElements).toEqual([DRAWER, MATRIX]);
      expect(validateSnapshotShape(first.snapshot)).toEqual([]);

      writeJsonFile(tree.sidecarPath, { ...sidecar(), coveredElements: [DRAWER, MATRIX] });
      const second = await generate(options(tree, fakeHosts([{ schema: SCHEMA }]), 'work-2'));
      expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(first.snapshot));
    });

    it.each([
      { member: 'with', schema: 'with', stored: true, leftOut: false },
      { member: 'with', schema: 'without', stored: false, leftOut: true },
      { member: 'without', schema: 'with', stored: false, leftOut: false },
      { member: 'without', schema: 'without', stored: false, leftOut: false },
    ])('a sidecar $member the member, a plugin $schema a schema', async ({ member, schema, stored, leftOut }) => {
      const tree = writeTree(temp.path, member === 'with' ? { ...sidecar(), coveredElements: [DRAWER] } : sidecar());
      const result = await generate(options(tree, fakeHosts([schema === 'with' ? { schema: SCHEMA } : {}])));

      expect(result.snapshot.presentation !== undefined).toBe(schema === 'with');
      expect('coveredElements' in result.snapshot.authoring).toBe(stored);
      // The whole report: the line is there once or not at all, and it is no warning.
      expect(result.report).toBe(
        [
          `plugin: Fake Fixture (Krate Audio Test) class ${CLASS_ID} version 1.2.3`,
          'parameters: 3 (continuous 2, discrete 0, boolean 1, enumerated 0)',
          'hidden, left out: ParamID 3 "Pitch Bend"',
          'controllers: none',
          'programs: none',
          'pages 2, features 2, presets 2, hints 2, patterns 2',
          ...(leftOut ? [LEFT_OUT] : []),
          '',
        ].join('\n'),
      );
      expect(result.warnings).toEqual([]);
    });
  });

  it('two generations byte-identical', async () => {
    const tree = writeTree(temp.path);
    const first = await generate(options(tree, fakeHosts(), 'work-1'));
    const second = await generate(options(tree, fakeHosts(), 'work-2'));

    expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(first.snapshot));
    expect(second.report).toBe(first.report);
  });

  // Phase 25 FR-041, FR-042, SC-011 (specs/krate-demo-phase25/plan.md section 3.13).
  describe('what the plugin listens to (Phase 25)', () => {
    const CHANNELS = Array.from({ length: 15 }, (_, channel) => channel);

    it('the snapshot holds it without a ParamID, and the report has one line each', async () => {
      const tree = writeTree(temp.path);
      const { snapshot, report } = await generate(options(tree, fakeHosts([{ midi: LISTENS }])));

      expect(snapshot.midi).toStrictEqual({
        controllers: [
          { type: 'pitchBend', name: 'Pitch Bend', channels: CHANNELS, default: 8192, target: 1 },
          {
            type: 'controlChange', controller: 7, name: 'Gain', channels: CHANNELS, default: 64, target: 2,
            parameterId: 'output.gain',
          },
          {
            type: 'controlChange', controller: 11, name: 'Gain', channels: CHANNELS, default: 64, target: 2,
            parameterId: 'output.gain',
          },
        ],
        programs: [{ channels: CHANNELS, count: 2, parameterId: 'output.bypass' }],
      });
      expect(validateSnapshotShape(snapshot)).toEqual([]);
      expect(report.split('\n').slice(2, 6)).toEqual([
        'hidden, left out: ParamID 3 "Pitch Bend"',
        'controllers: pitchBend "Pitch Bend" (channels 0-14, rests at 8192), '
          + 'controlChange 7 "Gain" (channels 0-14, rests at 64), controlChange 11 "Gain" (channels 0-14, rests at 64)',
        'programs: 2 (channels 0-14)',
        'pages 2, features 2, presets 2, hints 2, patterns 2',
      ]);
    });

    it('the report names gaps between channels, a single channel and more than one program list', async () => {
      const tree = writeTree(temp.path);
      const midi: FakeHostMidi = {
        controllers: [
          ...[0, 1, 2, 5, 7, 8].map((channel) => ({ kind: 'controlChange' as const, controller: 1, channel, id: GAIN, default: 0 })),
          { kind: 'channelPressure', channel: 9, id: PITCH_BEND, default: 0 },
        ],
        programs: [{ channel: 0, id: BYPASS, count: 2 }, { channel: 3, id: PITCH_BEND, count: 8 }],
      };
      const { report } = await generate(options(tree, fakeHosts([{ midi }])));

      expect(report.split('\n').slice(3, 5)).toEqual([
        'controllers: controlChange 1 "Gain" (channels 0-2, 5, 7-8, rests at 0), '
          + 'channelPressure "Pitch Bend" (channel 9, rests at 0)',
        'programs: 2 (channel 0), 8 (channel 3)',
      ]);
    });

    it('a plugin that listens to nothing: two empty lists, and "none" twice', async () => {
      const tree = writeTree(temp.path);
      const { snapshot, report } = await generate(options(tree, fakeHosts()));

      expect(snapshot.midi).toStrictEqual({ controllers: [], programs: [] });
      expect(report.split('\n').slice(3, 5)).toEqual(['controllers: none', 'programs: none']);
    });

    it("two generations byte-identical, whatever the order of the host's lists", async () => {
      const tree = writeTree(temp.path);
      const reversed = { controllers: [...LISTENS.controllers].reverse(), programs: [...LISTENS.programs].reverse() };
      const first = await generate(options(tree, fakeHosts([{ midi: LISTENS }]), 'work-1'));
      const second = await generate(options(tree, fakeHosts([{ midi: reversed }]), 'work-2'));

      expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(first.snapshot));
      expect(second.report).toBe(first.report);
    });
  });

  it('reordered sidecar arrays give the same bytes', async () => {
    const tree = writeTree(temp.path);
    const before = fs.readFileSync(tree.sidecarPath);
    const first = await generate(options(tree, fakeHosts(), 'work-1'));

    writeJsonFile(tree.sidecarPath, reordered(sidecar()));
    expect(fs.readFileSync(tree.sidecarPath).equals(before)).toBe(false);
    const second = await generate(options(tree, fakeHosts(), 'work-2'));

    expect(second.snapshot.sources.sidecarSha256).toBe(first.snapshot.sources.sidecarSha256);
    expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(first.snapshot));
  });

  it("the snapshot's build equals the returned build", async () => {
    const tree = writeTree(temp.path);
    const result = await generate(options(tree, fakeHosts()));

    expect(result.snapshot.build).toStrictEqual(result.build);
    // DS4 from its text: one line per file, `<relative>\t<bytes>\t<sha256>\n`, hashed.
    const listing = `${BUNDLE_FILE.join('/')}\t${String(Buffer.byteLength(BUNDLE_BYTES))}\t${sha256(BUNDLE_BYTES)}\n`;
    expect(result.build).toStrictEqual({
      module: path.resolve(tree.modulePath),
      pluginVersion: '1.2.3',
      bundleSha256: sha256(listing),
    });
  });

  // ---- Every session is shut down whatever the outcome (FR-020, SC-016) ----------------------------------------------

  const outcomes: readonly {
    readonly outcome: string;
    readonly name: string;
    readonly scripts: readonly SessionScript[];
    readonly sidecar?: () => Sidecar;
    readonly spawns: number;
  }[] = [
    { outcome: 'dump_unstable', name: 'dump_unstable', scripts: [{}, { dump: baseDump({ gainValue: 0.6 }) }], spawns: 2 },
    {
      outcome: 'baseline_not_restored',
      name: 'baseline_not_restored',
      // After the first set, the plugin reports Gain moved: the final dump differs from D0.
      scripts: [{}, {
        listed: (core) => core.received.some((r) => r.method === 'param.set') ? baseDump({ gainValue: 0.9 }) : undefined,
      }],
      spawns: 2,
    },
    {
      outcome: 'a drift refusal',
      name: 'drift',
      scripts: [{}],
      sidecar: () => {
        const base = sidecar();
        return { ...base, presets: base.presets.filter((p) => p.id !== 'preset.init') };
      },
      spawns: 1,
    },
    {
      outcome: 'class_mismatch of step 3',
      name: 'class_mismatch',
      scripts: [{ classInfo: { ...CLASS_INFO, classId: OTHER_CLASS_ID } }],
      spawns: 1,
    },
  ];

  for (const row of outcomes) {
    it(`shutdown is received and each fake process has exited after ${row.outcome}`, async () => {
      const tree = writeTree(temp.path, row.sidecar?.() ?? sidecar());
      const hosts = fakeHosts(row.scripts);
      expectMetadataError(await failure(generate(options(tree, hosts))), row.name);

      expect(hosts.spawns).toHaveLength(row.spawns);
      expectAllEnded(hosts);
      // The sessions never overlap.
      const expected = hosts.cores.flatMap((_core, i) => [`spawn ${String(i)}`, `shutdown ${String(i)}`]);
      expect(hosts.timeline).toEqual(expected);
    });
  }

  it("a crash during the sampling session (the fake exits mid getParameterDisplay) ends with host_crashed and nothing written to workDir's parent", async () => {
    const tree = writeTree(temp.path);
    const before = listTree(tree.root);
    const hosts = fakeHosts([{}, { crashOnParamGet: true }]);
    const error = await failure(generate(options(tree, hosts)));

    expect(error).toBeInstanceOf(HostAdapterError);
    expect((error as HostAdapterError).name_).toBe('host_crashed');
    expect(hosts.spawns).toHaveLength(2);
    expectAllEnded(hosts, [1]);
    expect(methods(hosts.cores[1])).not.toContain('host.shutdown');
    const after = listTree(tree.root).filter((e) => e.path !== 'work' && !e.path.startsWith('work/'));
    expect(after).toEqual(before);
  });

  it('the report lists hidden, left out: ParamID <n> "<title>" and one warning line per warning', async () => {
    const tree = writeTree(temp.path);
    const hosts = fakeHosts([{ dump: baseDump({ bypassNames: ['Off', 'Off'] }) }]);
    const result = await generate(options(tree, hosts));

    expect(result.warnings).toEqual(['output.bypass: value name "Off" appears 2 times']);
    expect(result.report).toBe(
      [
        `plugin: Fake Fixture (Krate Audio Test) class ${CLASS_ID} version 1.2.3`,
        'parameters: 3 (continuous 2, discrete 0, boolean 1, enumerated 0)',
        'hidden, left out: ParamID 3 "Pitch Bend"',
        'controllers: none',
        'programs: none',
        'pages 2, features 2, presets 2, hints 2, patterns 2',
        'warning: output.bypass: value name "Off" appears 2 times',
        '',
      ].join('\n'),
    );
  });
});
