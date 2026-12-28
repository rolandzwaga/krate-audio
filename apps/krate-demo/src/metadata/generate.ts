// The generator (specs/krate-demo-phase6/plan.md section 3.16; FR-020 to FR-039, FR-050): sidecar, patterns, presets,
// the dump session, the join, the sampling session, the snapshot and the report. It writes nothing itself: the two
// host sessions write their records and host logs in `<workDir>/dump` and `<workDir>/sampling` (FR-020). Phase 12 adds the
// plugin's presentation schema, asked for in the dump session (specs/krate-demo-phase12/plan.md section 3.7); Phase 25 adds
// what the plugin listens to (specs/krate-demo-phase25/plan.md section 3.13).

import * as path from 'node:path';

import type { Clock } from '../host/clock.ts';
import { HostAdapterError, openHostSession } from '../host/index.ts';
import type {
  HostAdapter,
  HostSessionOptions,
  HostTimeouts,
  ParameterDumpEntry,
  ParameterIdMap,
  PluginInfo,
  PluginMidi,
} from '../host/index.ts';
import { olderHostError } from '../host/errors.ts';
import type { RefusedAnswer } from '../host/errors.ts';
import type { HostLauncher } from '../host/launcher.ts';
import type { SeedFile, VstParamId } from '../host/types.ts';
import { bundleSha256 } from './bundle-hash.ts';
import { sampleDisplayTables } from './display.ts';
import { driftFindings, formatDrift } from './drift.ts';
import { MetadataError } from './errors.ts';
import type { DriftFinding } from './errors.ts';
import { joinParameters } from './join.ts';
import type { JoinedParameter } from './join.ts';
import { snapshotMidi } from './midi.ts';
import { loadPatterns } from './patterns.ts';
import { presentationProblems } from './presentation-check.ts';
import { schemaRefusal } from './presentation-refusal.ts';
import type { Problem } from './presentation-refusal.ts';
import { joinPresets, listPresetFiles } from './presets.ts';
import { checkIdentifiers, checkReferences } from './references.ts';
import { validateAuthoringViewShape, validateSnapshotShape } from './schemas.ts';
import type { SchemaIssue } from './schemas.ts';
import { byKey, readSidecar } from './sidecar.ts';
import { buildSnapshot } from './snapshot.ts';
import type {
  AdapterView,
  AuthoringView,
  BuildIdentity,
  DemoParameter,
  DisplayFormat,
  ParameterType,
  Sidecar,
  Snapshot,
  SnapshotMidi,
  SnapshotPresentation,
} from './types.ts';

export interface GenerateOptions {
  readonly hostExe: string;
  readonly modulePath: string;
  readonly sidecarPath: string;
  readonly patternDir: string;
  readonly workDir: string;
  /** Written into both sessions' settings directories before the host starts (Phase 10 FR-011). */
  readonly seeds?: readonly SeedFile[];
  readonly launcher?: HostLauncher;
  readonly clock?: Clock;
  readonly env?: NodeJS.ProcessEnv;
  readonly timeouts?: Partial<HostTimeouts>;
}

export interface GenerateResult {
  readonly snapshot: Snapshot;
  readonly build: BuildIdentity;
  readonly report: string;
  readonly warnings: readonly string[];
}

/** FR-020: the sampling session's open dump against the dump session's, on `value`. */
const DUMP_VALUE_TOLERANCE = 1e-9;

/** The real host's `class_not_found` message names the module's classes after this (plugin_session.cpp:202-205). */
const CLASS_LIST = /its audio module classes: (.+)$/;

/**
 * Opens one session, runs `body`, and shuts the session down whatever the outcome (FR-020). A refusal raised by
 * `body` is the error reported even when `shutdown()` also fails (the first error wins, plan section 3.16). A failed
 * open ends the host it started itself (`openHostSession`'s contract), so it needs no shutdown here.
 */
async function inSession<T>(options: HostSessionOptions, body: (session: HostAdapter) => Promise<T>): Promise<T> {
  const session = await openHostSession(options);
  let result: T;
  try {
    result = await body(session);
  } catch (error: unknown) {
    await session.shutdown().catch(() => undefined);
    throw error;
  }
  await session.shutdown();
  return result;
}

/** The session options both sessions share (FR-020, FR-050): the sidecar's class, an empty preset map. */
function sessionOptions(
  options: GenerateOptions,
  classId: string,
  parameterMap: ParameterIdMap,
  subdirectory: 'dump' | 'sampling',
): HostSessionOptions {
  const dir = path.join(options.workDir, subdirectory);
  return {
    hostExe: options.hostExe,
    modulePath: options.modulePath,
    classId,
    parameterMap,
    presetMap: { entries: [] },
    workDir: dir,
    recordDir: dir,
    ...(options.seeds === undefined ? {} : { seeds: options.seeds }),
    ...(options.launcher === undefined ? {} : { launcher: options.launcher }),
    ...(options.clock === undefined ? {} : { clock: options.clock }),
    ...(options.env === undefined ? {} : { env: options.env }),
    ...(options.timeouts === undefined ? {} : { timeouts: options.timeouts }),
  };
}

/** `class_mismatch` on its own, in FR-033's line form, with its one finding as data (plan section 3.1). */
function classMismatch(detail: string, data?: Record<string, unknown>): MetadataError {
  const finding: DriftFinding = { kind: 'class_mismatch', detail };
  return new MetadataError('class_mismatch', formatDrift([finding]).trimEnd(), { findings: [finding], ...data });
}

/** One line per problem. */
function problemLines(problems: readonly Problem[]): string {
  return problems.map((p) => `  ${p.text}`).join('\n');
}

/** FR-019 of Phase 12. */
function presentationSchemaInvalid(problems: readonly Problem[]): MetadataError {
  return new MetadataError(
    'presentation_schema_invalid',
    `the plugin's presentation schema cannot be stored:\n${problemLines(problems)}`,
    { problems },
  );
}

/**
 * The host connection checks every answer against the contract, so it refuses a malformed schema first, by its place in the
 * message. This says it as FR-019 does, with the element; undefined when `error` is about anything else.
 */
function malformedSchema(error: unknown, pluginId: string): MetadataError | undefined {
  if (!(error instanceof HostAdapterError) || error.name_ !== 'host_protocol_violation') return undefined;
  const refused = (error.data as { readonly refusedAnswer?: RefusedAnswer } | undefined)?.refusedAnswer;
  if (refused?.method !== 'presentation.getSchema') return undefined;
  const response = (refused.result as { readonly response?: unknown } | null)?.response;
  const problem = response === undefined ? undefined : schemaRefusal(response, pluginId);
  return problem === undefined ? undefined : presentationSchemaInvalid([problem]);
}

/**
 * The plugin's own two answers, unchanged; undefined when it has no Presentation API of a major this host knows (Phase 12
 * FR-018). Neither needs an editor. An answer that is a contract error says nothing to store, so it is a host error, as
 * `getCapabilities` makes of its own.
 */
async function presentationOf(session: HostAdapter, pluginId: string): Promise<SnapshotPresentation | undefined> {
  const api = session.presentationApi;
  const answer = await api.getCapabilities();
  if (!answer.supported) return undefined;
  const schema = await api.getSchema().catch((error: unknown) => {
    throw malformedSchema(error, pluginId) ?? error;
  });
  if (!schema.ok) {
    const { code, message } = schema.error;
    throw new HostAdapterError(
      'presentation_transport_failed',
      `presentation.getSchema: the plugin answered ${code}: ${message}`,
      { contractError: schema.error },
    );
  }
  return { capabilities: answer.capabilities, schema: schema.value };
}

/**
 * What the plugin listens to (Phase 25 FR-041). A host that does not say is too old: two empty lists would claim that the
 * plugin listens to nothing.
 */
async function pluginMidiOf(session: HostAdapter): Promise<PluginMidi> {
  const midi = await session.pluginMidi();
  if (midi !== undefined) return midi;
  throw olderHostError((await session.capabilities()).hostVersion, 'report what the plugin listens to');
}

interface DumpSession {
  readonly dump: readonly ParameterDumpEntry[];
  readonly info: PluginInfo;
  readonly pluginMidi: PluginMidi;
  readonly presentation: SnapshotPresentation | undefined;
}

/** Step 2: the dump session. A `class_not_found` from its open becomes `class_mismatch`; every other error passes. */
async function dumpSession(options: GenerateOptions, { id, classId }: Sidecar['plugin']): Promise<DumpSession> {
  try {
    return await inSession(sessionOptions(options, classId, { entries: [] }, 'dump'), async (session) => {
      const dump = await session.listParameters();
      const pluginMidi = await pluginMidiOf(session);
      return { dump, info: session.pluginInfo(), pluginMidi, presentation: await presentationOf(session, id) };
    });
  } catch (error: unknown) {
    if (error instanceof HostAdapterError && error.name_ === 'class_not_found') {
      const module = CLASS_LIST.exec(error.message)?.[1] ?? error.message;
      throw classMismatch(`sidecar ${classId}; module ${module}`, { hostError: 'class_not_found' });
    }
    throw error;
  }
}

function sameStrings(a: readonly string[] | undefined, b: readonly string[] | undefined): boolean {
  if (a === undefined || b === undefined) return a === b;
  return a.length === b.length && a.every((s, i) => s === b[i]);
}

/** The members of FR-020's comparison that differ between two entries of one ID. */
function differingMembers(a: ParameterDumpEntry, b: ParameterDumpEntry): string[] {
  const members: string[] = [];
  if (a.title !== b.title) members.push('title');
  if (a.units !== b.units) members.push('units');
  if (a.stepCount !== b.stepCount) members.push('stepCount');
  if (a.defaultNormalizedValue !== b.defaultNormalizedValue) members.push('defaultNormalizedValue');
  if (a.flags !== b.flags || a.canAutomate !== b.canAutomate || a.isReadOnly !== b.isReadOnly
    || a.isList !== b.isList || a.isHidden !== b.isHidden) {
    members.push('flags');
  }
  if (!sameStrings(a.valueStrings, b.valueStrings)) members.push('valueStrings');
  if (Math.abs(a.value - b.value) > DUMP_VALUE_TOLERANCE) members.push('value');
  return members;
}

/** Step 7: refuses `dump_unstable` naming every parameter whose sampling-session entry differs (FR-020). */
function checkDumpStable(dump: readonly ParameterDumpEntry[], d0: readonly ParameterDumpEntry[]): void {
  const first = new Map<number, ParameterDumpEntry>(dump.map((e) => [e.id, e]));
  const second = new Map<number, ParameterDumpEntry>(d0.map((e) => [e.id, e]));
  const ids = [...new Set<number>([...first.keys(), ...second.keys()])].sort((a, b) => a - b);
  const differing: { vstId: number; title: string; members: string[] }[] = [];
  for (const vstId of ids) {
    const a = first.get(vstId);
    const b = second.get(vstId);
    const members = a === undefined || b === undefined ? ['id'] : differingMembers(a, b);
    if (members.length > 0) differing.push({ vstId, title: (a ?? b)?.title ?? '', members });
  }
  if (differing.length === 0) return;
  const listed = differing
    .map((d) => `ParamID ${String(d.vstId)} "${d.title}" (${d.members.join(', ')})`)
    .join('; ');
  throw new MetadataError(
    'dump_unstable',
    `the sampling session's dump differs from the dump session's: ${listed}`,
    { parameters: differing },
  );
}

/** An authoring parameter: the joined parameter without its VST ID, title and `needs`, with its display format. */
function demoParameter(p: JoinedParameter, displayFormat: DisplayFormat): DemoParameter {
  return {
    id: p.id,
    name: p.name,
    description: p.description,
    type: p.type,
    normalizedRange: p.normalizedRange,
    defaultNormalizedValue: p.defaultNormalizedValue,
    displayUnit: p.displayUnit,
    displayFormat,
    isAutomatable: p.isAutomatable,
    isReadOnly: p.isReadOnly,
    ...(p.stepCount === undefined ? {} : { stepCount: p.stepCount }),
    ...(p.values === undefined ? {} : { values: p.values }),
    ...(p.page === undefined ? {} : { page: p.page }),
    ...(p.section === undefined ? {} : { section: p.section }),
    ...(p.relatedParameterIds === undefined ? {} : { relatedParameterIds: p.relatedParameterIds }),
    ...(p.documentationSectionIds === undefined ? {} : { documentationSectionIds: p.documentationSectionIds }),
  };
}

function issueLines(issues: readonly SchemaIssue[]): string {
  return issues.map((i) => `  ${i.keyword} at ${i.instancePath === '' ? '/' : i.instancePath}: ${i.message}`).join('\n');
}

function countByType(parameters: readonly DemoParameter[]): Record<ParameterType, number> {
  const counts: Record<ParameterType, number> = { continuous: 0, discrete: 0, boolean: 0, enumerated: 0 };
  for (const p of parameters) counts[p.type] += 1;
  return counts;
}

/** `channels 0-14`, `channels 0-3, 9` or `channel 9`; the list is ascending. */
function channelText(channels: readonly number[]): string {
  const runs: { readonly from: number; to: number }[] = [];
  for (const channel of channels) {
    const last = runs.at(-1);
    if (last?.to === channel - 1) last.to = channel;
    else runs.push({ from: channel, to: channel });
  }
  const text = runs.map((r) => (r.from === r.to ? String(r.from) : `${String(r.from)}-${String(r.to)}`)).join(', ');
  return `${channels.length === 1 ? 'channel' : 'channels'} ${text}`;
}

/** FR-042: the report's line with the controllers and its line with the programs, each `none` for an empty list. */
function midiReportLines(midi: SnapshotMidi): readonly [string, string] {
  const controllers = midi.controllers.map((c) =>
    `${c.type}${c.controller === undefined ? '' : ` ${String(c.controller)}`} "${c.name}" `
      + `(${channelText(c.channels)}, rests at ${String(c.default)})`);
  const programs = midi.programs.map((p) => `${String(p.count)} (${channelText(p.channels)})`);
  return [
    `controllers: ${controllers.length === 0 ? 'none' : controllers.join(', ')}`,
    `programs: ${programs.length === 0 ? 'none' : programs.join(', ')}`,
  ];
}

/**
 * Step 10, FR-039: identity, counts by type, the hidden parameters left out, the controllers and the programs (Phase 25
 * FR-042), the counts, the covered elements left out when they were (Phase 18), one line per warning.
 */
function formatReport(
  snapshot: Snapshot,
  midi: SnapshotMidi,
  hidden: readonly { readonly vstId: number; readonly title: string }[],
  coveredLeftOut: boolean,
  warnings: readonly string[],
): string {
  const { plugin, authoring } = snapshot;
  const t = countByType(authoring.parameters);
  const left = hidden.length === 0
    ? 'none'
    : hidden.map((h) => `ParamID ${String(h.vstId)} "${h.title}"`).join(', ');
  const lines = [
    `plugin: ${plugin.name} (${plugin.vendor}) class ${plugin.classId} version ${plugin.version}`,
    `parameters: ${String(authoring.parameters.length)} (continuous ${String(t.continuous)}, discrete ${String(t.discrete)}, `
      + `boolean ${String(t.boolean)}, enumerated ${String(t.enumerated)})`,
    `hidden, left out: ${left}`,
    ...midiReportLines(midi),
    `pages ${String(authoring.pages.length)}, features ${String(authoring.features.length)}, `
      + `presets ${String(authoring.presets.length)}, hints ${String(authoring.scenarioHints.length)}, `
      + `patterns ${String(authoring.patterns.length)}`,
    ...(coveredLeftOut ? ['coveredElements left out: the plugin has no presentation schema'] : []),
    ...warnings.map((w) => `warning: ${w}`),
  ];
  return `${lines.join('\n')}\n`;
}

export async function generate(options: GenerateOptions): Promise<GenerateResult> {
  // Step 1.
  const loaded = readSidecar(options.sidecarPath);
  const { sidecar } = loaded;
  const patterns = loadPatterns(options.patternDir);
  const presetFiles = listPresetFiles(loaded.presetRoot);
  const classId = sidecar.plugin.classId;

  // Steps 2 and 3.
  const { dump, info, pluginMidi, presentation } = await dumpSession(options, sidecar.plugin);
  const { classInfo } = info;
  if (classInfo.classId !== classId) throw classMismatch(`sidecar ${classId}; loaded ${classInfo.classId}`);

  // Step 4.
  const findings = driftFindings(sidecar, dump, presetFiles);
  if (findings.length > 0) throw new MetadataError('drift', formatDrift(findings), { findings });
  const joined = joinParameters(sidecar, dump);
  const presets = joinPresets(sidecar, presetFiles, classInfo.classId);

  // Step 5. A table parameter carries its dump display until step 8 fills its table; the `current` form is
  // schema-valid, so step 6 checks every other member before the sampling session opens.
  const dumpById = new Map<number, ParameterDumpEntry>(dump.map((e) => [e.id, e]));
  const currentDisplay = (p: JoinedParameter): DisplayFormat => ({
    kind: 'current',
    display: dumpById.get(p.vstId)?.valueString ?? '',
  });
  const displayFormat = (p: JoinedParameter, table?: DisplayFormat): DisplayFormat =>
    p.needs === 'values' ? { kind: 'values' } : p.needs === 'current' ? currentDisplay(p) : (table ?? currentDisplay(p));
  const authoringWith = (tables: ReadonlyMap<number, DisplayFormat>): AuthoringView => ({
    plugin: { id: sidecar.plugin.id, name: classInfo.name, vendor: classInfo.vendor, version: classInfo.version },
    parameters: joined.parameters.map((p) => demoParameter(p, displayFormat(p, tables.get(p.vstId)))),
    pages: sidecar.pages,
    features: sidecar.features,
    presets: presets.presets,
    scenarioHints: sidecar.scenarioHints,
    patterns: patterns.patterns,
    ...(sidecar.pronunciation === undefined
      ? {}
      : { pronunciation: [...sidecar.pronunciation].sort(byKey((e) => e.term)) }),
    // Its identifiers are the presentation schema's, so it says nothing without one (Phase 18 FR-011).
    ...(sidecar.coveredElements === undefined || presentation === undefined
      ? {}
      : { coveredElements: [...sidecar.coveredElements].sort(byKey((c) => c.panelId)) }),
  });
  const adapter: AdapterView = {
    parameters: joined.parameters.map((p) => ({ semanticId: p.id, vstId: p.vstId, title: p.title })),
    presets: presets.adapter,
  };

  // Step 6.
  const provisional = authoringWith(new Map());
  const viewIssues = validateAuthoringViewShape(provisional);
  if (viewIssues.length > 0) {
    throw new MetadataError('snapshot_invalid', `the authoring view fails its schema:\n${issueLines(viewIssues)}`, {
      issues: viewIssues,
    });
  }
  checkIdentifiers(provisional);
  checkReferences(provisional);

  // Step 7: the same projection as views.ts `adapterMaps`, taken from the adapter view before the snapshot exists.
  let tables: ReadonlyMap<number, DisplayFormat> = new Map();
  if (joined.parameters.some((p) => p.needs === 'table')) {
    const parameterMap: ParameterIdMap = {
      entries: adapter.parameters.map(({ semanticId, vstId }) => ({ semanticId, vstId: vstId as VstParamId })),
    };
    tables = await inSession(sessionOptions(options, classId, parameterMap, 'sampling'), async (session) => {
      const d0 = await session.listParameters();
      checkDumpStable(dump, d0);
      return (await sampleDisplayTables(session, joined.parameters, d0)).tables;
    });
  }

  // Step 8.
  const build: BuildIdentity = {
    module: path.resolve(options.modulePath),
    pluginVersion: classInfo.version,
    bundleSha256: bundleSha256(options.modulePath),
  };

  // Step 9.
  const midi = snapshotMidi(
    pluginMidi,
    new Map<number, string>(dump.map((e) => [e.id, e.title])),
    new Map(joined.parameters.map((p) => [p.vstId, p.id])),
  );
  const withoutPresentation = buildSnapshot({
    plugin: {
      id: sidecar.plugin.id,
      name: classInfo.name,
      vendor: classInfo.vendor,
      category: classInfo.category,
      classId: classInfo.classId,
      version: classInfo.version,
    },
    build,
    sources: { sidecarSha256: loaded.sha256, patterns: patterns.sources },
    authoring: authoringWith(tables),
    adapter,
    patterns: patterns.patterns,
    midi,
  });
  if (presentation !== undefined) {
    const problems = presentationProblems(presentation, withoutPresentation);
    const own = problems.filter((p) => p.from !== 'sidecar');
    if (own.length > 0) throw presentationSchemaInvalid(own);
    if (problems.length > 0) {
      throw new MetadataError(
        'sidecar_invalid',
        `${loaded.path}: coveredElements does not fit the plugin's presentation schema:\n${problemLines(problems)}`,
      );
    }
  }
  const snapshot: Snapshot =
    presentation === undefined ? withoutPresentation : { ...withoutPresentation, presentation };
  const issues = validateSnapshotShape(snapshot);
  if (issues.length > 0) {
    throw new MetadataError('snapshot_invalid', `the generated snapshot fails its schema:\n${issueLines(issues)}`, {
      issues,
    });
  }

  // Step 10.
  const coveredLeftOut = sidecar.coveredElements !== undefined && presentation === undefined;
  const report = formatReport(snapshot, midi, joined.hidden, coveredLeftOut, joined.warnings);
  return { snapshot, build, report, warnings: joined.warnings };
}
