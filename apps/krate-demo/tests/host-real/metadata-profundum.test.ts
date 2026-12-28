// The real metadata generator on Profundum (specs/krate-demo-phase6/spec.md FR-072; the Profundum halves of SC-001 to
// SC-006, SC-008, SC-009, SC-012, SC-013, SC-017 and SC-024 to SC-026; plan.md section 7.3 row
// `metadata-profundum.test.ts`, "Planted copies keep a valid preset root" and PD17; tasks.md T032), and the
// presentation schema it stores (specs/krate-demo-phase12/spec.md FR-018, SC-009; tasks.md T040).
//
// OPT-IN: collected only by vitest.host.config.ts (`npm run test:host -- tests/host-real/metadata-profundum.test.ts`),
// never by the gate. Run by lane P6 (specs/krate-demo-phase6/evidence/lanes.md), which builds Profundum in the phase
// tree with installs OFF, and by CI `native-windows`; KRATE_DEMO_PROFUNDUM_VST3 points at the build-tree bundle, never
// a system VST3 folder. Every project, work directory and planted copy lives in the per-test directory of
// `useRealHostTempDir` (real-host-env.ts), removed after each test, and every `krate-demo-metadata-*` work directory a
// command call prints is removed after the test. Evidence is written only when KRATE_DEMO_METADATA_EVIDENCE_DIR is set
// (PD17): the snapshot, plugin-build.json, the generation report, the second run's change report and the drift plant's
// refusal; writing it is never an assertion.
//
// The generation is shared: the first case that needs it runs `generate` once in its own temp directory, then opens one
// real session with the generated maps to read the live dump and `pluginInfo()`; the snapshot and those readings are kept
// in memory for the other cases (the files they came from are removed with that case's directory).
//
// Test data (plugin-specific knowledge lives here and in the sidecar, never in src/):
// - the sidecar `plugins/profundum/demo/metadata.json` and the presets below `plugins/profundum/resources/presets/`;
// - Phase 5's ID oracle `apps/krate-demo/host/tests/data/profundum-parameter-ids.json` (95 IDs from plugin_ids.h);
// - the A / B oracle `apps/krate-demo/tests/fixtures/metadata/profundum-ab-parameters.json` (62 IDs, plan PD15; its
//   numbers are read from an `ids` array);
// - ParamIDs from `plugins/profundum/src/plugin_ids.h`: 0 kOutputGainId (:133), 4 to 7 the hidden MIDI-mapped IDs
//   (:137-140), 201 kCoreBodyId (:152, kCoreDepthId = 200 plus one), 412 kNotePortamentoId (:179, kNoteMonoPriorityId
//   = 410 plus two), 1001 kMorphEditTargetId (:237), 1004 kMorphModAmountId (:240, kMorphModSourceId = 1003 plus one);
// - the processor class ID `94C64960F7E844BEB439A0F395AF84C9` (plugin_ids.h:107);
// - the update-check seed of Phase 5 (host-profundum.adapter.test.ts UPDATE_STATE_SEED), so the plugin's UpdateChecker
//   reads a fresh cooldown in the sessions this file opens itself.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { afterEach, describe, expect, it } from 'vitest';

import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { metadataCommand } from '../../src/cli/metadata.ts';
import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, ParameterDumpEntry } from '../../src/host/index.ts';
import type { PluginInfo, SeedFile } from '../../src/host/types.ts';
import { createMetadataProvider, MetadataError } from '../../src/metadata/index.ts';
import type { DemoParameter, DriftFinding, GenerateResult, Sidecar, Snapshot } from '../../src/metadata/index.ts';
import { DEFAULT_PATTERN_DIR } from '../../src/metadata/patterns.ts';
import { serializeSnapshot } from '../../src/metadata/snapshot.ts';
import { createProject } from '../../src/project/index.ts';
import { requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_PROFUNDUM_VST3']);
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const PROFUNDUM_VST3 = envValue('KRATE_DEMO_PROFUNDUM_VST3');
/** PD17: optional; unset (or empty) means no evidence is written. */
const EVIDENCE_DIR = process.env.KRATE_DEMO_METADATA_EVIDENCE_DIR === '' ? undefined : process.env.KRATE_DEMO_METADATA_EVIDENCE_DIR;

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const SIDECAR = path.join(REPO_ROOT, 'plugins', 'profundum', 'demo', 'metadata.json');
const PRESET_DIR = path.join(REPO_ROOT, 'plugins', 'profundum', 'resources', 'presets');
const ID_ORACLE = path.join(REPO_ROOT, 'apps', 'krate-demo', 'host', 'tests', 'data', 'profundum-parameter-ids.json');
const AB_ORACLE = fileURLToPath(new URL('../fixtures/metadata/profundum-ab-parameters.json', import.meta.url));
const COMMON_SCHEMA = fileURLToPath(new URL('../../contracts/presentation/common.schema.json', import.meta.url));
const AUTHORING_SCHEMA = fileURLToPath(new URL('../../contracts/plugin-metadata/authoring-view.schema.json', import.meta.url));

const PROFUNDUM_CLASS_ID = '94C64960F7E844BEB439A0F395AF84C9';
const OUTPUT_GAIN_VST_ID = 0;
const HIDDEN_VST_IDS = [4, 5, 6, 7] as const;
const HIDDEN_TITLES = ['Pitch Bend', 'Sustain Pedal', 'Mod Wheel', 'Channel Pressure'] as const;
const VOICE_MODE_VST_ID = 1;
const CORE_BODY_VST_ID = 201;
const NOTE_PORTAMENTO_VST_ID = 412;
const EDIT_TARGET_VST_ID = 1001;
const MORPH_MOD_AMOUNT_VST_ID = 1004;

/** PD13's page IDs. */
const PAGE_MAIN = 'page.main';
const PAGE_SECTIONS = 'page.sections';
const PAGE_MODULATION = 'page.modulation';

/** PD15's per-endpoint marker. */
const PER_ENDPOINT = 'Per endpoint:';

/** SC-006: the factory library's categories (the directories below the preset root). */
const CATEGORY_COUNTS: Readonly<Record<string, number>> = {
  Animated: 9, Driven: 15, Harmonic: 10, Kicks: 11, Plucked: 8, Resonant: 8, Sub: 12,
};
const PRESET_COUNT = 73;

/** The elements of Profundum's presentation schema (specs/krate-demo-phase11). */
const PRESENTATION_ELEMENT_COUNT = 275;

/** Profundum's update-check state (Phase 5 plan section 6 "Settings redirection"; update_checker.cpp `loadState`). */
const UPDATE_STATE_SEED: SeedFile = {
  relativePath: 'Krate Audio/Profundum/update_state.json',
  content: '{"last_check_epoch": 0}\n',
  sessionStartKeys: ['last_check_epoch'],
};

/** One generation of Profundum may take minutes (91 parameters, the display tables of the continuous ones). */
const GENERATION_TIMEOUT_MS = 900_000;

const provider = createMetadataProvider();

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function sha256(bytes: Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

// ---- Test data readers ----------------------------------------------------------------------------------------------

/** A `{ schemaVersion: 1, ids: number[] }` oracle's IDs, with its version checked where it is read. */
function readIdList(file: string): readonly number[] {
  const parsed: unknown = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (!isRecord(parsed) || !Array.isArray(parsed.ids)) throw new Error(`${file}: expected an object with an ids array`);
  if ('schemaVersion' in parsed && parsed.schemaVersion !== 1) {
    throw new Error(`${file}: schemaVersion ${String(parsed.schemaVersion)}, this test reads 1`);
  }
  const ids: number[] = [];
  for (const id of parsed.ids) {
    if (typeof id !== 'number' || !Number.isInteger(id) || id < 0) throw new Error(`${file}: bad id ${String(id)}`);
    ids.push(id);
  }
  return ids;
}

/** A `pattern` the schema at `file` declares under `$defs`, as a RegExp (Ajv's `u` flag). */
function schemaPattern(file: string, pick: (defs: Record<string, unknown>) => unknown): RegExp {
  const parsed: unknown = JSON.parse(fs.readFileSync(file, 'utf8'));
  const defs = isRecord(parsed) ? parsed.$defs : undefined;
  const node = isRecord(defs) ? pick(defs) : undefined;
  const pattern = isRecord(node) ? node.pattern : undefined;
  if (typeof pattern !== 'string') throw new Error(`${file}: the expected $defs pattern is missing`);
  return new RegExp(pattern, 'u');
}

const ELEMENT_ID = schemaPattern(COMMON_SCHEMA, (defs) => defs.elementId);
const ANCHOR = schemaPattern(AUTHORING_SCHEMA, (defs) => {
  const anchors = defs.anchors;
  return isRecord(anchors) ? anchors.items : undefined;
});

function readSidecarFile(): Sidecar {
  return JSON.parse(fs.readFileSync(SIDECAR, 'utf8')) as Sidecar;
}

/** Every `.vstpreset` below the repo preset root, `/`-separated and relative to it. */
function repoPresetFiles(): readonly string[] {
  return fs
    .readdirSync(PRESET_DIR, { recursive: true, encoding: 'utf8' })
    .filter((rel) => rel.endsWith('.vstpreset') && fs.statSync(path.join(PRESET_DIR, rel)).isFile())
    .map((rel) => rel.split(path.sep).join('/'))
    .sort();
}

// ---- Sessions, generations and evidence -----------------------------------------------------------------------------

const temp = useRealHostTempDir();
const openSessions = new Set<HostAdapter>();
const printedWorkDirs: string[] = [];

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
  // The command never removes its work directory (FR-051); the test removes every one it printed, and only those.
  const dirs = printedWorkDirs.splice(0);
  const tmpRoot = fs.realpathSync.native(os.tmpdir());
  for (const dir of dirs) {
    const real = fs.existsSync(dir) ? fs.realpathSync.native(dir) : undefined;
    if (real === undefined) continue;
    const rel = path.relative(tmpRoot, real);
    const outside = rel === '' || rel.split(path.sep)[0] === '..' || path.isAbsolute(rel);
    if (outside || !path.basename(real).startsWith('krate-demo-metadata-')) {
      throw new Error(`refusing to remove ${dir}: not a krate-demo-metadata-* directory under ${tmpRoot}`);
    }
    fs.rmSync(real, { recursive: true, force: true });
  }
});

function writeEvidence(name: string, content: string | Uint8Array): void {
  if (EVIDENCE_DIR === undefined) return;
  fs.mkdirSync(EVIDENCE_DIR, { recursive: true });
  fs.writeFileSync(path.join(EVIDENCE_DIR, name), content);
}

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
    modulePath: PROFUNDUM_VST3,
    sidecarPath,
    patternDir: DEFAULT_PATTERN_DIR,
    workDir: workDir(name),
  });
}

/** A real session with the snapshot's maps (FR-102 is checked by the open) and the update-check seed. */
async function openWithMaps(snapshot: Snapshot, name: string): Promise<HostAdapter> {
  const maps = provider.adapterMaps(snapshot);
  const recordDir = path.join(temp.path, name, 'record');
  const sessionWork = path.join(temp.path, name, 'work');
  fs.mkdirSync(recordDir, { recursive: true });
  fs.mkdirSync(sessionWork, { recursive: true });
  const adapter = await openHostSession({
    hostExe: HOST_EXE,
    modulePath: PROFUNDUM_VST3,
    classId: snapshot.plugin.classId,
    parameterMap: maps.parameterMap,
    presetMap: maps.presetMap,
    seeds: [UPDATE_STATE_SEED],
    recordDir,
    workDir: sessionWork,
  });
  openSessions.add(adapter);
  return adapter;
}

/** Shuts the session down and checks it ended clean, with the update-check seed untouched. */
async function closeSession(adapter: HostAdapter): Promise<void> {
  openSessions.delete(adapter);
  const outcome = await adapter.shutdown();
  expect(outcome.outcome).toBe('stopped');
  expect(outcome.record.ok).toBe(true);
  for (const seed of outcome.record.seeds) expect(seed.sha256After, seed.relativePath).toBe(seed.sha256Before);
}

interface Generated {
  readonly result: GenerateResult;
  readonly snapshot: Snapshot;
  /** The live dump of a fresh session opened with the generated maps, before any set. */
  readonly dump: readonly ParameterDumpEntry[];
  readonly info: PluginInfo;
}

let shared: Promise<Generated> | undefined;

/** The shared generation (zero drift: it resolves) and the live readings, made once, in the first caller's temp dir. */
function profundumGeneration(): Promise<Generated> {
  shared ??= (async (): Promise<Generated> => {
    const result = await generateFrom(SIDECAR, 'generation');
    const adapter = await openWithMaps(result.snapshot, 'live');
    const dump = await adapter.listParameters();
    const info = adapter.pluginInfo();
    await closeSession(adapter);
    return { result, snapshot: result.snapshot, dump, info };
  })();
  return shared;
}

function dumpEntryAt(dump: readonly ParameterDumpEntry[], vstId: number): ParameterDumpEntry {
  const entry = dump.find((e) => e.id === vstId);
  if (entry === undefined) throw new Error(`the dump has no ParamID ${String(vstId)}`);
  return entry;
}

function semanticIdAt(snapshot: Snapshot, vstId: number): string {
  const mapped = snapshot.adapter.parameters.find((p) => p.vstId === vstId);
  if (mapped === undefined) throw new Error(`the adapter view maps no ParamID ${String(vstId)}`);
  return mapped.semanticId;
}

function parameterAt(snapshot: Snapshot, vstId: number): DemoParameter {
  const id = semanticIdAt(snapshot, vstId);
  const parameter = snapshot.authoring.parameters.find((p) => p.id === id);
  if (parameter === undefined) throw new Error(`the authoring view has no parameter ${id}`);
  return parameter;
}

/** Each authoring parameter with its live dump entry, through the adapter view's VST ID. */
function pairs(generated: Generated): readonly { readonly parameter: DemoParameter; readonly entry: ParameterDumpEntry }[] {
  const vstIdOf = new Map(generated.snapshot.adapter.parameters.map((p) => [p.semanticId, p.vstId]));
  return generated.snapshot.authoring.parameters.map((parameter) => {
    const vstId = vstIdOf.get(parameter.id);
    if (vstId === undefined) throw new Error(`authoring parameter ${parameter.id} has no adapter entry`);
    return { parameter, entry: dumpEntryAt(generated.dump, vstId) };
  });
}

function pageListing(snapshot: Snapshot, pageId: string): readonly string[] {
  const page = snapshot.authoring.pages.find((p) => p.id === pageId);
  if (page === undefined) throw new Error(`the authoring view has no page ${pageId}`);
  return page.parameterIds;
}

async function failure(promise: Promise<unknown>): Promise<unknown> {
  try {
    await promise;
  } catch (error: unknown) {
    return error;
  }
  throw new Error('expected a rejection, the call resolved');
}

function findingsOf(error: MetadataError): readonly DriftFinding[] {
  const data = error.data;
  if (!isRecord(data) || !Array.isArray(data.findings)) throw new Error(`${error.name_} carries no data.findings`);
  return data.findings as readonly DriftFinding[];
}

interface CommandRun {
  readonly code: ExitCode;
  readonly stdout: string;
  readonly stderr: string;
}

/** `metadataCommand` in-process with no `deps`, so the real host is spawned (FR-072); its work directory is noted. */
async function runMetadataCommand(args: readonly string[]): Promise<CommandRun> {
  const out: string[] = [];
  const err: string[] = [];
  const io: CliIo = {
    cwd: temp.path,
    env: process.env,
    stdout: (text) => out.push(text),
    stderr: (text) => err.push(text),
  };
  const code = await metadataCommand(args, io);
  const stdout = out.join('');
  const stderr = err.join('');
  for (const match of `${stdout}\n${stderr}`.matchAll(/^work directory: (.+)$/gm)) {
    const dir = match[1]?.trim();
    if (dir !== undefined && dir !== '') printedWorkDirs.push(dir);
  }
  return { code, stdout, stderr };
}

// ---- Cases ----------------------------------------------------------------------------------------------------------

describe('metadata generator on the real Profundum (FR-072)', () => {
  it('SC-001: one semantic ID per non-hidden parameter, the hidden four left out', async () => {
    const { snapshot, dump } = await profundumGeneration();
    const expectedIds = readIdList(ID_ORACLE).filter((id) => !(HIDDEN_VST_IDS as readonly number[]).includes(id));
    expect(expectedIds).toHaveLength(91);

    expect(snapshot.adapter.parameters).toHaveLength(91);
    expect(snapshot.adapter.parameters.map((p) => p.vstId).sort((a, b) => a - b)).toEqual([...expectedIds].sort((a, b) => a - b));
    for (const { semanticId } of snapshot.adapter.parameters) expect(semanticId, semanticId).toMatch(ELEMENT_ID);

    expect(snapshot.authoring.parameters).toHaveLength(91);
    expect(new Set(snapshot.authoring.parameters.map((p) => p.id))).toEqual(
      new Set(snapshot.adapter.parameters.map((p) => p.semanticId)),
    );

    const authoring = snapshot.authoring;
    const allIds = [
      ...authoring.parameters.map((p) => p.id),
      ...authoring.pages.map((p) => p.id),
      ...authoring.features.map((f) => f.id),
      ...authoring.presets.map((p) => p.id),
      ...authoring.scenarioHints.map((h) => h.id),
      ...authoring.patterns.map((p) => p.id),
    ];
    expect(new Set(allIds).size).toBe(allIds.length);

    const hiddenTitles = new Set<string>(HIDDEN_TITLES);
    for (const id of HIDDEN_VST_IDS) {
      const entry = dumpEntryAt(dump, id);
      expect(entry.isHidden, `ParamID ${String(id)}`).toBe(true);
      hiddenTitles.add(entry.title);
    }
    for (const p of authoring.parameters) {
      expect(hiddenTitles.has(p.name), p.id).toBe(false);
      expect(hiddenTitles.has(p.id), p.id).toBe(false);
    }
  }, GENERATION_TIMEOUT_MS);

  it('SC-002: Edit Target is enumerated, not automatable, named as the dump names it; isAutomatable is canAutomate', async () => {
    const generated = await profundumGeneration();
    const editTarget = parameterAt(generated.snapshot, EDIT_TARGET_VST_ID);
    const entry = dumpEntryAt(generated.dump, EDIT_TARGET_VST_ID);
    expect(editTarget.isAutomatable).toBe(false);
    expect(editTarget.type).toBe('enumerated');
    expect(entry.valueStrings).toHaveLength(2);
    expect(editTarget.values?.map((v) => v.name)).toEqual(entry.valueStrings);
    for (const { parameter, entry: e } of pairs(generated)) expect(parameter.isAutomatable, parameter.id).toBe(e.canAutomate);
  }, GENERATION_TIMEOUT_MS);

  it('SC-003: the authoring view validates', async () => {
    const { snapshot } = await profundumGeneration();
    expect(provider.authoringView(snapshot)).toBe(snapshot.authoring);
  }, GENERATION_TIMEOUT_MS);

  it('SC-004: every stepped parameter of at most 256 steps lists the live dump\'s value names at i / stepCount', async () => {
    const generated = await profundumGeneration();
    let checked = 0;
    for (const { parameter, entry } of pairs(generated)) {
      if (entry.stepCount < 1 || entry.stepCount > 256) continue;
      const strings = entry.valueStrings;
      if (strings === undefined || strings.length !== entry.stepCount + 1) {
        expect(parameter.values, `${parameter.id}: the dump names no steps`).toBeUndefined();
        continue;
      }
      const values = parameter.values ?? [];
      expect(values.map((v) => v.name), parameter.id).toEqual(strings);
      values.forEach((v, i) => {
        expect(v.index, parameter.id).toBe(i);
        expect(v.normalizedValue, `${parameter.id}[${String(i)}]`).toBeCloseTo(i / entry.stepCount, 12);
      });
      checked += 1;
    }
    expect(checked).toBeGreaterThan(0);
  }, GENERATION_TIMEOUT_MS);

  it('SC-005: the dump\'s unit and a display format everywhere; every continuous parameter has the eleven-point table', async () => {
    const generated = await profundumGeneration();
    for (const { parameter, entry } of pairs(generated)) {
      expect(parameter.displayUnit, parameter.id).toBe(entry.units);
      const format = parameter.displayFormat;
      if (parameter.type !== 'continuous') continue;
      if (format.kind !== 'table') throw new Error(`${parameter.id}: continuous with display format ${format.kind}`);
      expect(format.points, parameter.id).toHaveLength(11);
      format.points.forEach((point, i) => {
        expect(point.normalizedValue, `${parameter.id} point ${String(i)}`).toBeCloseTo(i / 10, 12);
        expect(point.display.length, `${parameter.id} point ${String(i)}`).toBeGreaterThan(0);
      });
      expect(format.default.length, parameter.id).toBeGreaterThan(0);
    }
  }, GENERATION_TIMEOUT_MS);

  it('SC-006: 73 presets, one per factory file, by category, with the plugin\'s class and a fresh hash each', async () => {
    const { snapshot } = await profundumGeneration();
    const files = repoPresetFiles();
    expect(files).toHaveLength(PRESET_COUNT);
    expect(snapshot.authoring.presets).toHaveLength(PRESET_COUNT);
    expect(snapshot.adapter.presets).toHaveLength(PRESET_COUNT);
    expect(new Set(snapshot.adapter.presets.map((p) => p.presetId))).toEqual(
      new Set(snapshot.authoring.presets.map((p) => p.id)),
    );

    for (const rel of files) {
      const absolute = path.join(PRESET_DIR, ...rel.split('/'));
      const matches = snapshot.adapter.presets.filter((p) => path.relative(path.resolve(p.path), absolute) === '');
      expect(matches, rel).toHaveLength(1);
      const bytes = fs.readFileSync(absolute);
      expect(matches[0]?.sha256, rel).toBe(sha256(bytes));
      // The .vstpreset header: 'VST3', a 4-byte version, then the class ID as 32 ASCII characters (bytes 8-39).
      expect(bytes.toString('ascii', 0, 4), rel).toBe('VST3');
      expect(bytes.toString('ascii', 8, 40), rel).toBe(PROFUNDUM_CLASS_ID);
    }

    const counts: Record<string, number> = {};
    for (const preset of snapshot.authoring.presets) {
      counts[preset.category] = (counts[preset.category] ?? 0) + 1;
      expect((preset.description ?? '').length, preset.id).toBeGreaterThan(0);
      expect((preset.useCases ?? []).length, preset.id).toBeGreaterThan(0);
    }
    expect(counts).toEqual(CATEGORY_COUNTS);
    expect(snapshot.plugin.classId).toBe(PROFUNDUM_CLASS_ID);
  }, GENERATION_TIMEOUT_MS);

  it('SC-008: zero drift, and a planted copy without one parameter is refused drift naming its VST ID and title', async () => {
    // Zero findings: the shared generation from the repo sidecar resolves.
    await profundumGeneration();

    const original = readSidecarFile();
    expect(original.presetRoot).toBe('../resources/presets');
    const removed = original.parameters.find((p) => p.vstId === OUTPUT_GAIN_VST_ID);
    if (removed === undefined) throw new Error(`the sidecar has no ParamID ${String(OUTPUT_GAIN_VST_ID)}`);

    // Plan section 7.3, "Planted copies keep a valid preset root": the copy at <tmp>/plant/demo/metadata.json and a byte
    // copy of the factory presets at <tmp>/plant/resources/presets/, so the unchanged presetRoot resolves to the copy.
    const plantDir = path.join(temp.path, 'plant');
    const planted = path.join(plantDir, 'demo', 'metadata.json');
    fs.mkdirSync(path.dirname(planted), { recursive: true });
    fs.cpSync(PRESET_DIR, path.join(plantDir, 'resources', 'presets'), { recursive: true });
    const copy: Sidecar = { ...original, parameters: original.parameters.filter((p) => p !== removed) };
    fs.writeFileSync(planted, `${JSON.stringify(copy, null, 2)}\n`);

    const error = await failure(generateFrom(planted, 'plant-work'));
    expect(error).toBeInstanceOf(MetadataError);
    const typed = error as MetadataError;
    writeEvidence('drift-plant.txt', `${typed.name_}: ${typed.message}\n${JSON.stringify(typed.data, null, 2)}\n`);
    expect(typed.name_, typed.message).toBe('drift');
    const findings = findingsOf(typed);
    expect(findings).toHaveLength(1);
    expect(findings[0]?.kind).toBe('parameter_added');
    expect(findings[0]?.vstId).toBe(removed.vstId);
    expect(findings[0]?.title).toBe(removed.title);
    expect(typed.message).not.toContain('preset_root_missing');
    for (const finding of findings) {
      expect(finding.file).toBeUndefined();
      expect(finding.kind.startsWith('preset_')).toBe(false);
    }
  }, GENERATION_TIMEOUT_MS);

  it('SC-009: the build stamp equals plugin-build.json and the plugin\'s version; a regeneration with nothing changed prints no change', async () => {
    const generated = await profundumGeneration();
    const projectDir = path.join(temp.path, 'project');
    await createProject(projectDir, PROFUNDUM_VST3);
    const args = [projectDir, '--host', HOST_EXE, '--sidecar', SIDECAR];
    const snapshotFile = path.join(projectDir, 'metadata', 'plugin-metadata.json');
    const buildFile = path.join(projectDir, 'metadata', 'plugin-build.json');

    const first = await runMetadataCommand(args);
    writeEvidence('generation-report.txt', first.stdout);
    expect(first.code, first.stderr).toBe(0);
    const snapshotBytes = fs.readFileSync(snapshotFile);
    const buildBytes = fs.readFileSync(buildFile);
    writeEvidence('plugin-metadata.json', snapshotBytes);
    writeEvidence('plugin-build.json', buildBytes);

    const snapshot = provider.readSnapshot(snapshotFile);
    const build: unknown = JSON.parse(buildBytes.toString('utf8'));
    if (!isRecord(build)) throw new Error('plugin-build.json is not an object');
    expect(build.schemaVersion).toBe(1);
    expect(snapshot.build).toEqual({ module: build.module, pluginVersion: build.pluginVersion, bundleSha256: build.bundleSha256 });
    expect(snapshot.build.pluginVersion).toBe(generated.info.classInfo.version);

    const second = await runMetadataCommand(args);
    writeEvidence('regeneration.txt', second.stdout);
    expect(second.code, second.stderr).toBe(0);
    expect(second.stdout).toMatch(/^no change$/m);
    expect(Buffer.compare(fs.readFileSync(snapshotFile), snapshotBytes)).toBe(0);
    expect(Buffer.compare(fs.readFileSync(buildFile), buildBytes)).toBe(0);
  }, 3 * GENERATION_TIMEOUT_MS);

  it('Phase 12 SC-009: the snapshot holds the plugin\'s presentation schema, 275 elements', async () => {
    const { snapshot } = await profundumGeneration();
    const { presentation } = snapshot;
    if (presentation === undefined) throw new Error('the snapshot has no presentation schema');
    expect(presentation.schema.elements).toHaveLength(PRESENTATION_ELEMENT_COUNT);
    expect(presentation.schema.pluginId).toBe(snapshot.plugin.id);
    expect(presentation.capabilities.pluginId).toBe(snapshot.plugin.id);
  }, GENERATION_TIMEOUT_MS);

  it('SC-012: every suggestedMidiPatternId resolves to a pattern of the snapshot', async () => {
    const { snapshot } = await profundumGeneration();
    const patternIds = new Set(snapshot.authoring.patterns.map((p) => p.id));
    for (const hint of snapshot.authoring.scenarioHints) {
      if (hint.suggestedMidiPatternId === undefined) continue;
      expect(patternIds.has(hint.suggestedMidiPatternId), `${hint.id}: ${hint.suggestedMidiPatternId}`).toBe(true);
    }
  }, GENERATION_TIMEOUT_MS);

  it('SC-013: a second generation gives byte-identical snapshot bytes', async () => {
    const generated = await profundumGeneration();
    const second = await generateFrom(SIDECAR, 'second');
    expect(serializeSnapshot(second.snapshot)).toBe(serializeSnapshot(generated.snapshot));
    expect(second.build).toEqual(generated.result.build);
  }, 2 * GENERATION_TIMEOUT_MS);

  it('SC-017: the maps open a fresh session with 0 missing IDs, and two mapped presets load', async () => {
    const { snapshot } = await profundumGeneration();
    const adapter = await openWithMaps(snapshot, 'fresh');
    const live = new Set<number>((await adapter.listParameters()).map((e) => e.id));
    const missing = snapshot.adapter.parameters.filter((p) => !live.has(p.vstId)).map((p) => p.semanticId);
    expect(missing).toEqual([]);

    const presets = snapshot.adapter.presets.slice(0, 2);
    expect(presets).toHaveLength(2);
    for (const preset of presets) await adapter.loadPreset(preset.presetId);
    await closeSession(adapter);
  }, GENERATION_TIMEOUT_MS);

  it('SC-024: page modelling (Core Body, Morph Mod Amount, Note Portamento, Voice Mode)', async () => {
    const { snapshot } = await profundumGeneration();
    const coreBody = parameterAt(snapshot, CORE_BODY_VST_ID);
    expect(coreBody.page).toBe(PAGE_SECTIONS);
    expect(pageListing(snapshot, PAGE_MAIN)).toContain(coreBody.id);
    expect(pageListing(snapshot, PAGE_SECTIONS)).toContain(coreBody.id);

    const modAmount = parameterAt(snapshot, MORPH_MOD_AMOUNT_VST_ID);
    expect(pageListing(snapshot, PAGE_MAIN)).toContain(modAmount.id);
    expect(pageListing(snapshot, PAGE_MODULATION)).toContain(modAmount.id);

    const portamento = parameterAt(snapshot, NOTE_PORTAMENTO_VST_ID);
    expect(portamento.page).toBeUndefined();
    const listingPortamento = snapshot.authoring.pages.filter((page) => page.parameterIds.includes(portamento.id));
    expect(listingPortamento.map((page) => page.id)).toEqual([PAGE_SECTIONS]);

    const voiceMode = parameterAt(snapshot, VOICE_MODE_VST_ID);
    expect(voiceMode.page).toBeUndefined();
    for (const page of snapshot.authoring.pages) expect(page.parameterIds, page.id).not.toContain(voiceMode.id);

    for (const parameter of snapshot.authoring.parameters) {
      expect(Object.keys(parameter), parameter.id).not.toContain('pageIds');
      if (parameter.page !== undefined) expect(pageListing(snapshot, parameter.page), parameter.id).toContain(parameter.id);
    }
  }, GENERATION_TIMEOUT_MS);

  it('SC-025: the per-endpoint parameters are the 62 sound parameters, each relating Edit Target; Bass Morph explains A / B', async () => {
    const { snapshot } = await profundumGeneration();
    const oracle = readIdList(AB_ORACLE);
    expect(new Set(oracle).size).toBe(62);
    const editTarget = semanticIdAt(snapshot, EDIT_TARGET_VST_ID);

    const perEndpoint = snapshot.authoring.parameters.filter((p) => p.description.startsWith(PER_ENDPOINT));
    const vstIds = perEndpoint.map((p) => snapshot.adapter.parameters.find((a) => a.semanticId === p.id)?.vstId);
    expect(vstIds.sort((a, b) => (a ?? -1) - (b ?? -1))).toEqual([...oracle].sort((a, b) => a - b));
    for (const p of perEndpoint) expect(p.relatedParameterIds ?? [], p.id).toContain(editTarget);

    // No other description carries the marker.
    for (const p of snapshot.authoring.parameters) {
      expect(p.description.indexOf(PER_ENDPOINT, 1), p.id).toBe(-1);
    }
    const otherDescriptions = [
      ...snapshot.authoring.pages.map((p) => [p.id, p.description ?? ''] as const),
      ...snapshot.authoring.features.map((f) => [f.id, f.description] as const),
      ...snapshot.authoring.presets.map((p) => [p.id, p.description ?? ''] as const),
      ...snapshot.authoring.scenarioHints.map((h) => [h.id, h.description] as const),
    ];
    for (const [id, text] of otherDescriptions) expect(text, id).not.toContain(PER_ENDPOINT);

    const bassMorph = snapshot.authoring.features.find((f) => f.name === 'Bass Morph');
    if (bassMorph === undefined) throw new Error('the authoring view has no feature named Bass Morph');
    expect(bassMorph.relatedParameterIds).toContain(editTarget);
    expect(bassMorph.description).toMatch(/\bA\b/);
    expect(bassMorph.description).toMatch(/\bB\b/);
  }, GENERATION_TIMEOUT_MS);

  it('SC-026: every parameter and feature carries a manual anchor of DS14\'s form', async () => {
    const { snapshot } = await profundumGeneration();
    const entries = [
      ...snapshot.authoring.parameters.map((p) => [p.id, p.documentationSectionIds] as const),
      ...snapshot.authoring.features.map((f) => [f.id, f.documentationSectionIds] as const),
    ];
    for (const [id, anchors] of entries) {
      expect((anchors ?? []).length, id).toBeGreaterThan(0);
      for (const anchor of anchors ?? []) expect(anchor, id).toMatch(ANCHOR);
    }
  }, GENERATION_TIMEOUT_MS);
});
