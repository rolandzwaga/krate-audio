// The real metadata generator on the fixture plugin (specs/krate-demo-phase6/spec.md FR-071; the native halves of
// SC-008, SC-013 and SC-017; plan.md section 7.3 row `metadata-fixture.test.ts` and "Planted copies keep a valid preset
// root"; tasks.md T032), and the presentation schema it stores (specs/krate-demo-phase12/spec.md FR-018, FR-058 to
// FR-060, SC-009; tasks.md T040), and what the plugin listens to (specs/krate-demo-phase25/spec.md FR-041, FR-042,
// SC-011; tasks.md T040), and the styles that measure an element (specs/krate-demo-phase23/spec.md FR-008, FR-010,
// SC-020; tasks.md T049).
//
// OPT-IN: collected only by vitest.host.config.ts (`npm run test:host -- tests/host-real/metadata-fixture.test.ts`),
// never by the gate (vitest.config.ts includes tests/unit/ only). Run by T052's opt-in step (plan section 8.4) and CI
// `native-windows`, with KRATE_DEMO_HOST_EXE (the built krate_demo_host.exe) and KRATE_DEMO_FIXTURE_VST3 (the fixture
// bundle in the build tree, never a system VST3 folder). Every project, work directory and planted copy lives in the
// per-test directory of `useRealHostTempDir` (real-host-env.ts), which is removed after each test.
//
// Test data (plugin-specific knowledge lives here and in the fixture sidecar, never in src/):
// - the fixture sidecar, tests/fixtures/metadata/fixture-sidecar.json (FR-063): `output.gain` (ParamID 0, "Gain") and
//   `output.bypass` (ParamID 1, "Bypass"), as fixture_controller.cpp:234-237 registers them;
// - another plugin's class ID for the class-mismatch plant: Profundum's processor class,
//   `94C64960F7E844BEB439A0F395AF84C9` (plugins/profundum/src/plugin_ids.h:107).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { afterEach, describe, expect, it } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, ParameterDumpEntry } from '../../src/host/index.ts';
import { createMetadataProvider, MetadataError } from '../../src/metadata/index.ts';
import type {
  DemoParameter, DriftFinding, GenerateResult, Sidecar, Snapshot, SnapshotMidi,
} from '../../src/metadata/index.ts';
import { DEFAULT_PATTERN_DIR } from '../../src/metadata/patterns.ts';
import { serializeSnapshot } from '../../src/metadata/snapshot.ts';
import { requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3']);
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const FIXTURE_VST3 = envValue('KRATE_DEMO_FIXTURE_VST3');

const FIXTURE_SIDECAR = fileURLToPath(new URL('../fixtures/metadata/fixture-sidecar.json', import.meta.url));

/** The committed snapshot of the fixture plugin; a difference means that it is out of date: generate it again. */
const COMMITTED_SNAPSHOT = fileURLToPath(
  new URL('../fixtures/demo-files/fixture-reference/plugin-metadata.json', import.meta.url),
);

/** Another valid 32-hex class ID: Profundum's processor (plugins/profundum/src/plugin_ids.h:107). */
const OTHER_CLASS_ID = '94C64960F7E844BEB439A0F395AF84C9';

/** The fixture's Gain (fixture_ids.h `kGainId = 0`) and Bypass (`kBypassId = 1`) ParamIDs. */
const GAIN_VST_ID = 0;
const BYPASS_VST_ID = 1;

/** The elements of fixture_provider.cpp `kElements`, in its order: the plugin's own, never sorted. */
const FIXTURE_ELEMENT_IDS = [
  'main.controls_tab', 'main.about_tab', 'controls.mode_popup', 'controls.gain_control', 'controls.gain_control.tooltip',
  'controls.tone_panel', 'about.scroll_area', 'about.notes_region', 'main.header_section',
];

/** fixture_provider.cpp `fixtureCapabilities`: all ten of the contract. */
const FIXTURE_CAPABILITIES = [
  'tab_selection', 'popup_control', 'panel_expansion', 'highlighting', 'tooltip_control', 'scroll_to_element',
  'state_inspection', 'state_restoration', 'async_completion', 'event_notifications',
];

/** The fixture's own frame first, then the two fills that measure an element (specs/krate-demo-phase23/spec.md FR-008). */
const FIXTURE_HIGHLIGHT_STYLES = ['demo_focus', 'measure_dark', 'measure_light'];

/** The channels fixture_controller.cpp `getMidiControllerAssignment` and `getUnitByBus` answer for: 0 to 14, not 15. */
const FIXTURE_CHANNELS = Array.from({ length: 15 }, (_, channel) => channel);

/** What the fixture listens to (specs/krate-demo-phase25/plan.md section 3.15), as the snapshot says it. */
const FIXTURE_MIDI: SnapshotMidi = {
  controllers: [
    { type: 'pitchBend', name: 'Pitch Bend', channels: FIXTURE_CHANNELS, default: 8192, target: 1 },
    { type: 'controlChange', controller: 1, name: 'Mod Wheel', channels: FIXTURE_CHANNELS, default: 0, target: 2 },
    {
      type: 'controlChange', controller: 7, name: 'Gain', channels: FIXTURE_CHANNELS, default: 127, target: 3,
      parameterId: 'output.gain',
    },
    { type: 'controlChange', controller: 64, name: 'Sustain', channels: FIXTURE_CHANNELS, default: 0, target: 4 },
    { type: 'channelPressure', name: 'Channel Pressure', channels: FIXTURE_CHANNELS, default: 0, target: 5 },
  ],
  programs: [{ channels: FIXTURE_CHANNELS, count: 8 }],
};

/** SC-017: the read-back tolerance of a continuous parameter. */
const READBACK_TOLERANCE = 1e-6;

const provider = createMetadataProvider();

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

// ---- Sessions and generations ---------------------------------------------------------------------------------------

const temp = useRealHostTempDir();
const openSessions = new Set<HostAdapter>();

// Registered after useRealHostTempDir, so it runs before the directory is removed: vitest's default `sequence.hooks`
// is 'stack', "after" hooks in reverse order (the same ordering host-profundum.adapter.test.ts relies on).
afterEach(async () => {
  const left = [...openSessions];
  openSessions.clear();
  for (const adapter of left) {
    try {
      await adapter.shutdown();
    } catch {
      // A test that failed mid-session may have ended its host already; its own assertion is the reported failure.
    }
  }
});

/** A work directory under the test's temp directory, holding the two sessions' subdirectories (plan section 3.20). */
function workDir(name: string): string {
  const dir = path.join(temp.path, name);
  fs.mkdirSync(path.join(dir, 'dump'), { recursive: true });
  fs.mkdirSync(path.join(dir, 'sampling'), { recursive: true });
  return dir;
}

function generateFrom(sidecarPath: string, name: string): Promise<GenerateResult> {
  return provider.generate({
    hostExe: HOST_EXE,
    modulePath: FIXTURE_VST3,
    sidecarPath,
    patternDir: DEFAULT_PATTERN_DIR,
    workDir: workDir(name),
  });
}

function readFixtureSidecar(): Sidecar {
  return JSON.parse(fs.readFileSync(FIXTURE_SIDECAR, 'utf8')) as Sidecar;
}

/**
 * A planted copy in the shape of the original (plan section 7.3, "Planted copies keep a valid preset root"):
 * `<tmp>/plant/metadata/fixture-sidecar.json` beside an empty `<tmp>/plant/metadata/fixture-presets/`, so its unchanged
 * `presetRoot` resolves inside `<tmp>/plant/`, the plugin directory by readSidecar's rule.
 */
function plantSidecar(sidecar: Sidecar): string {
  const metadataDir = path.join(temp.path, 'plant', 'metadata');
  fs.mkdirSync(path.join(metadataDir, sidecar.presetRoot), { recursive: true });
  const file = path.join(metadataDir, 'fixture-sidecar.json');
  fs.writeFileSync(file, `${JSON.stringify(sidecar, null, 2)}\n`);
  return file;
}

async function failure(promise: Promise<unknown>): Promise<unknown> {
  try {
    await promise;
  } catch (error: unknown) {
    return error;
  }
  throw new Error('expected a rejection, the call resolved');
}

function expectMetadataError(error: unknown, name: MetadataError['name_']): MetadataError {
  expect(error).toBeInstanceOf(MetadataError);
  const typed = error as MetadataError;
  expect(typed.name_, typed.message).toBe(name);
  return typed;
}

function findingsOf(error: MetadataError): readonly DriftFinding[] {
  const data = error.data;
  if (!isRecord(data) || !Array.isArray(data.findings)) throw new Error(`${error.name_} carries no data.findings`);
  return data.findings as readonly DriftFinding[];
}

/** The authoring parameter the adapter view maps to `vstId`. */
function parameterAt(snapshot: Snapshot, vstId: number): DemoParameter {
  const mapped = snapshot.adapter.parameters.find((p) => p.vstId === vstId);
  if (mapped === undefined) throw new Error(`the adapter view maps no ParamID ${String(vstId)}`);
  const parameter = snapshot.authoring.parameters.find((p) => p.id === mapped.semanticId);
  if (parameter === undefined) throw new Error(`the authoring view has no parameter ${mapped.semanticId}`);
  return parameter;
}

function dumpEntryAt(dump: readonly ParameterDumpEntry[], vstId: number): ParameterDumpEntry {
  const entry = dump.find((e) => e.id === vstId);
  if (entry === undefined) throw new Error(`the dump has no ParamID ${String(vstId)}`);
  return entry;
}

/** The records of a `.jsonl` file in one of the two session directories of the generation `name`. */
function sessionLines(name: string, session: 'dump' | 'sampling', file: string): readonly Record<string, unknown>[] {
  return fs
    .readFileSync(path.join(temp.path, name, session, file), 'utf8')
    .split('\n')
    .filter((line) => line !== '')
    .map((line) => JSON.parse(line) as unknown)
    .filter(isRecord);
}

// ---- Cases ----------------------------------------------------------------------------------------------------------

describe('metadata generator on the real fixture (FR-071)', () => {
  it('generates with zero drift: two parameters, Bypass boolean with the dump\'s names, Gain\'s table from the plugin, and the maps drive a third session (SC-017)', async () => {
    const sidecar = readFixtureSidecar();
    const { snapshot } = await generateFrom(FIXTURE_SIDECAR, 'work');

    // Zero drift: generate resolved. Two parameters in both views.
    expect(snapshot.plugin.classId).toBe(sidecar.plugin.classId);
    expect(snapshot.adapter.parameters.map((p) => p.vstId)).toEqual([GAIN_VST_ID, BYPASS_VST_ID]);
    expect(snapshot.authoring.parameters).toHaveLength(2);
    expect(provider.authoringView(snapshot)).toBe(snapshot.authoring);

    // Gain: continuous, a display table of the eleven points 0, 0.1, ..., 1.0 plus the default, every string non-empty.
    const gain = parameterAt(snapshot, GAIN_VST_ID);
    expect(gain.id).toBe('output.gain');
    expect(gain.type).toBe('continuous');
    const format = gain.displayFormat;
    if (format.kind !== 'table') throw new Error(`Gain's display format is ${format.kind}, expected table`);
    expect(format.points).toHaveLength(11);
    format.points.forEach((point, i) => {
      expect(point.normalizedValue).toBeCloseTo(i / 10, 12);
      expect(point.display.length, `point ${String(i)}`).toBeGreaterThan(0);
    });
    expect(format.default.length).toBeGreaterThan(0);

    // SC-017: a third real session opened with the generated maps passes FR-102's check (the open resolves).
    const maps = provider.adapterMaps(snapshot);
    const recordDir = path.join(temp.path, 'session', 'record');
    const sessionWork = path.join(temp.path, 'session', 'work');
    fs.mkdirSync(recordDir, { recursive: true });
    fs.mkdirSync(sessionWork, { recursive: true });
    const adapter = await openHostSession({
      hostExe: HOST_EXE,
      modulePath: FIXTURE_VST3,
      classId: sidecar.plugin.classId,
      parameterMap: maps.parameterMap,
      presetMap: maps.presetMap,
      recordDir,
      workDir: sessionWork,
    });
    openSessions.add(adapter);

    // Bypass: boolean, two values whose names equal the dump's value strings.
    const dump = await adapter.listParameters();
    const bypassEntry = dumpEntryAt(dump, BYPASS_VST_ID);
    const bypass = parameterAt(snapshot, BYPASS_VST_ID);
    expect(bypass.id).toBe('output.bypass');
    expect(bypass.type).toBe('boolean');
    expect(bypassEntry.valueStrings).toHaveLength(2);
    expect(bypass.values?.map((v) => v.name)).toEqual(bypassEntry.valueStrings);

    await adapter.setParameter('output.gain', 0.5);
    const read = await adapter.getParameter('output.gain');
    expect(Math.abs(read - 0.5), `read ${String(read)}`).toBeLessThanOrEqual(READBACK_TOLERANCE);

    openSessions.delete(adapter);
    expect((await adapter.shutdown()).outcome).toBe('stopped');
  });

  it('stores the plugin\'s two presentation answers, and neither session opens an editor (Phase 12 SC-009)', async () => {
    const { snapshot } = await generateFrom(FIXTURE_SIDECAR, 'work');
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the snapshot has no presentation schema');
    const { capabilities, schema } = presentation;

    expect(schema.pluginId).toBe('fixture');
    expect(schema.schemaRevision).toBe(4); // specs/krate-demo-phase23 FR-010: the two measuring styles
    expect(schema.elements).toHaveLength(9);
    expect(schema.elements.map((e) => e.id)).toEqual(FIXTURE_ELEMENT_IDS);
    expect(schema.elements.find((e) => e.id === 'controls.gain_control')?.relatedParameters).toEqual(['output.gain']);
    expect(schema.capabilities).toEqual(FIXTURE_CAPABILITIES);
    expect(schema.highlightStyles).toEqual(FIXTURE_HIGHLIGHT_STYLES);

    expect(capabilities.pluginId).toBe('fixture');
    expect(capabilities.capabilities).toEqual(FIXTURE_CAPABILITIES);
    expect(capabilities.highlightStyles).toEqual(schema.highlightStyles);
    expect(capabilities.maxHighlights).toBe(4);

    for (const session of ['dump', 'sampling'] as const) {
      // Both files must hold something, or the two absences below would prove nothing.
      const requests = sessionLines('work', session, 'protocol.jsonl')
        .filter((record) => record.dir === 'in')
        .map((record) => (JSON.parse(String(record.line)) as { readonly method: string }).method);
      expect(requests, session).toContain('plugin.load');
      expect(requests.filter((method) => method.startsWith('editor.')), session).toEqual([]);
      const events = sessionLines('work', session, 'host-log.jsonl').map((line) => line.event);
      expect(events, session).toContain('load');
      expect(events.filter((e) => typeof e === 'string' && e.startsWith('editor_')), session).toEqual([]);
    }
  });

  it('stores what the plugin listens to, as the committed snapshot has it, and reports it in two lines (Phase 25 SC-011)', async () => {
    const { snapshot, report } = await generateFrom(FIXTURE_SIDECAR, 'work');
    const { midi } = snapshot;

    expect(midi).toStrictEqual(FIXTURE_MIDI);
    // No ParamID: the table above has no such member, and none under another spelling is hidden in the text.
    expect(JSON.stringify(midi)).not.toMatch(/vst|param_?id"|"id"/i);
    const lines = report.split('\n');
    const at = lines.findIndex((line) => line.startsWith('controllers: '));
    expect(lines.slice(at, at + 2)).toEqual([
      'controllers: pitchBend "Pitch Bend" (channels 0-14, rests at 8192), '
        + 'controlChange 1 "Mod Wheel" (channels 0-14, rests at 0), '
        + 'controlChange 7 "Gain" (channels 0-14, rests at 127), '
        + 'controlChange 64 "Sustain" (channels 0-14, rests at 0), '
        + 'channelPressure "Channel Pressure" (channels 0-14, rests at 0)',
      'programs: 8 (channels 0-14)',
    ]);
    // Last: before the committed snapshot is made again, this is the one assertion that fails.
    expect(midi).toEqual(provider.readSnapshot(COMMITTED_SNAPSHOT).midi);
  });

  it('two generations give byte-identical snapshots (SC-013)', async () => {
    const first = await generateFrom(FIXTURE_SIDECAR, 'first');
    const second = await generateFrom(FIXTURE_SIDECAR, 'second');
    expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(first.snapshot));
    expect(second.build).toEqual(first.build);
  });

  it('a planted copy without Gain is refused drift with one parameter_added finding naming ParamID 0 (SC-008)', async () => {
    const original = readFixtureSidecar();
    const removed = original.parameters.find((p) => p.vstId === GAIN_VST_ID);
    if (removed === undefined) throw new Error(`the fixture sidecar has no ParamID ${String(GAIN_VST_ID)}`);
    const planted = plantSidecar({ ...original, parameters: original.parameters.filter((p) => p !== removed) });

    const error = expectMetadataError(await failure(generateFrom(planted, 'work')), 'drift');
    const findings = findingsOf(error);
    expect(findings).toHaveLength(1);
    expect(findings[0]?.kind).toBe('parameter_added');
    expect(findings[0]?.vstId).toBe(removed.vstId);
    expect(findings[0]?.title).toBe(removed.title);
    // The planted preset root holds: no finding or error names the preset root or a preset.
    expect(error.message).not.toContain('preset_root_missing');
    for (const finding of findings) {
      expect(finding.file).toBeUndefined();
      expect(finding.kind.startsWith('preset_')).toBe(false);
    }
  });

  it('a planted copy naming another plugin\'s class is refused class_mismatch naming both classes (SC-008)', async () => {
    const original = readFixtureSidecar();
    const planted = plantSidecar({ ...original, plugin: { ...original.plugin, classId: OTHER_CLASS_ID } });

    const error = expectMetadataError(await failure(generateFrom(planted, 'work')), 'class_mismatch');
    // The host compares class IDs without letter case (plan section 3.16 step 2), so the message is read the same way.
    const message = error.message.toUpperCase();
    expect(message).toContain(OTHER_CLASS_ID);
    expect(message).toContain(original.plugin.classId.toUpperCase());
    const findings = findingsOf(error);
    expect(findings).toHaveLength(1);
    expect(findings[0]?.kind).toBe('class_mismatch');
    expect(error.message).not.toContain('preset_root_missing');
  });
});
