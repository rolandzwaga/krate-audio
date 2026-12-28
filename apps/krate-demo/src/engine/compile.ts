// The schedule compiler, the engine's entry point (specs/krate-demo-phase7/plan.md section 3.16, PD6, PD20; spec
// FR-051 to FR-055): it takes only an issued ValidatedDemo, re-reads and re-hashes the one file, and resolves each
// segment into Phase 5's transition and MIDI forms (src/host/transitions.ts:8-13, src/host/midi.ts:18-22). It imports
// src/host/transitions.ts and midi.ts directly, never src/host/index.ts (PD14).

import * as fsp from 'node:fs/promises';

import { expandMidi, isNoteEntry } from '../host/midi.ts';
import type { ControllerType, MidiEvent, MidiForm } from '../host/midi.ts';
import type { WireControllerEntry, WireNoteEntry, WireParamEntry } from '../host/protocol.ts';
import { expandTransitions, msToSamples } from '../host/transitions.ts';
import type { ExpandContext, TransitionForm } from '../host/transitions.ts';
import type { VstParamId } from '../host/types.ts';
import { sha256Hex } from '../project/hash.ts';
import { indexCatalog } from '../validator/catalog.ts';
import type { CatalogIndex } from '../validator/catalog.ts';
import { isIssued } from '../validator/gate.ts';
import type { PresentationSchemaIdentity, ValidatedDemo } from '../validator/gate.ts';
import type { RunConfiguration } from '../validator/host-profile.ts';
import { indexSchema } from '../validator/presentation-state.ts';
import type { PresentationIndex } from '../validator/presentation-state.ts';
import type { SegmentArea } from '../validator/semantic-shots.ts';
import { liveHoldPoints, releaseModel, resolveSegment } from '../validator/timeline.ts';
import type { ReleaseModel, ResolvedSegment, ResolvedTransition, SegmentHold } from '../validator/timeline.ts';
import { TIMING_CLASS } from '../validator/types.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment, ElementAction, ElementlessAction, EntryState, TimingClass } from '../validator/types.ts';
import { applyHolds, holdMoments, shiftAt } from './apply-holds.ts';
import { EngineError } from './errors.ts';

export interface CompileOptions {
  readonly demoFilePath: string; readonly sampleRate: number; readonly blockSize: number;
  /** Live holds by segment ID (specs/krate-demo-phase14/spec.md FR-021, DS7). */
  readonly holds?: ReadonlyMap<string, readonly SegmentHold[]>;
}
export type CompiledTransition = TransitionForm & { readonly path: string; readonly fromAtRunTime?: true };  // src/host/transitions.ts:8-13
export type CompiledMidi = MidiForm & { readonly path: string };                                           // src/host/midi.ts:18-22
export interface LiveAction {
  readonly path: string; readonly type: 'load_preset' | 'select_page' | 'presentation'; readonly atMs: number; readonly sample: number;
  readonly timingClass: TimingClass; readonly presetId?: string; readonly pageId?: string;
  readonly pageTabs?: readonly string[];  // of a select_page: the page's tab and its ancestor tabs, outermost first
  readonly presentation?: { readonly action: ElementAction | ElementlessAction; readonly elementId?: string; readonly arguments?: { readonly style?: string; readonly durationMs?: number } };
}
export interface CompiledSegment {
  readonly id: string; readonly index: number; readonly startTimeMs: number; readonly actionCount: number;
  readonly durationMs: number; readonly durationSamples: number;
  readonly entry: { readonly presetId?: string; readonly parameters: readonly { readonly parameterId: string; readonly value: number }[];
    readonly page?: { readonly pageId: string; readonly tabs: readonly string[] };
    readonly panels?: readonly { readonly elementId: string; readonly expanded: boolean }[] };
  readonly transitions: readonly CompiledTransition[];            // file order; atMs absolute (segment-relative)
  readonly spans: readonly number[];                              // PD6: indices into transitions where a span starts (0 first)
  readonly clears: readonly string[];                             // the validator's clearing actions, file order
  readonly midi: readonly CompiledMidi[];                         // file order; atMs absolute
  readonly liveActions: readonly LiveAction[];
  readonly markers: readonly { readonly path: string; readonly marker: string; readonly atMs: number; readonly sample: number; readonly holdable: boolean }[];
  readonly dry: { readonly params: readonly WireParamEntry[]; readonly notes: readonly WireNoteEntry[];
    readonly controllers: readonly WireControllerEntry[] };       // src/host/protocol.ts
  readonly holds?: readonly SegmentHold[];                        // the live holds applied; only when there are any
  readonly neededAreas?: readonly SegmentArea[];                  // what the shots need measured; only when there are any
}
export interface CompiledDemo {
  readonly demoSha256: string; readonly snapshotSha256: string; readonly runConfiguration: RunConfiguration;
  readonly presentationSchema: PresentationSchemaIdentity | undefined; // copied from the ValidatedDemo (PD19)
  /** Copied from the ValidatedDemo (specs/krate-demo-phase12/plan.md section 3.10); `compile` always sets the member. */
  readonly presentation?: ValidatedDemo['presentation'];
  readonly segments: readonly CompiledSegment[];
}

/** Every CompiledDemo `compile` issued, with the ValidatedDemo it was issued for (PD22). */
const issuedFor = new WeakMap<CompiledDemo, ValidatedDemo>();

/** Freezes `value` and every object and array it reaches; returns it (a copy of src/validator/gate.ts:61-66). */
function deepFreeze<T>(value: T): T {
  if (typeof value === 'object' && value !== null && !Object.isFrozen(value)) {
    Object.freeze(value);
    for (const member of Object.values(value)) deepFreeze(member);
  }
  return value;
}

/** A defect of the validator or the compiler, never a user finding (FR-052). */
function invariant(message: string): Error {
  return new Error(`compile invariant: ${message}`);
}

/** The forms carry no `hold`: every `atMs` is the absolute cursor time, so the expander's cursor stays at 0. */
function transitionOf(t: ResolvedTransition): CompiledTransition {
  const { path, parameterId: parameter, startMs: atMs } = t;
  switch (t.kind) {
    case 'immediate':
      if (t.value === undefined) throw invariant(`the instant set at ${path} has no value`);
      return { kind: 'immediate', parameter, value: t.value, atMs, path };
    case 'ramp': {
      if (t.to === undefined) throw invariant(`the ramp at ${path} has no target`);
      const ramp = { kind: 'ramp' as const, parameter, to: t.to, durationMs: t.endMs - atMs, atMs };
      // DS6: a cleared start is read from the host at run time; a known one is the explicit numeric `from`.
      if (t.fromAtRunTime) return { ...ramp, fromAtRunTime: true, path };
      if (t.from === undefined) throw invariant(`the ramp at ${path} has a known start but no from`);
      return { ...ramp, from: t.from, path };
    }
    case 'sweep':
      if (t.from === undefined || t.to === undefined || t.halfCycles === undefined) {
        throw invariant(`the sweep at ${path} is incomplete`);
      }
      return { kind: 'sweep', parameter, from: t.from, to: t.to, durationMs: t.endMs - atMs, halfCycles: t.halfCycles, atMs, path };
  }
}

/** The time the holds add between an action's start and `timeMs` into it (DS7). */
type HeldWithin = (timeMs: number) => number;

/** The steps of a `sequence` form: one `event` step per event, in order, each later by the holds inside the action. */
const eventSteps = (events: readonly MidiEvent[], heldWithin: HeldWithin): Extract<MidiForm, { kind: 'sequence' }>['steps'] =>
  events.map((event) => {
    const heldMs = heldWithin(event.timeMs);
    return { kind: 'event' as const, event: heldMs === 0 ? event : { ...event, timeMs: event.timeMs + heldMs } };
  });

/** Where a controller ramp starts: at the `from` of the resolved movement with the same path. */
function controllerRamp(
  rampDurationMs: number | undefined, path: string, controllers: ResolvedSegment['controllers'],
): { readonly ramp?: { readonly from: number; readonly durationMs: number } } {
  if (rampDurationMs === undefined) return {};
  const movement = controllers.find((c) => c.path === path);
  if (movement === undefined) throw invariant(`the controller ramp at ${path} did not resolve`);
  return { ramp: { from: movement.from, durationMs: rampDurationMs } };
}

/**
 * `play_note` → `note`, `play_chord` → `chord`, `play_events` and `play_pattern` → `sequence` (plan 3.16 "Mapping"); the
 * controller actions → `control`, `program_change` → `program` (specs/krate-demo-phase25/plan.md section 3.14; its
 * spec's FR-017 gives the wheel and the pedal their numbers).
 */
function midiOf(
  a: DemoFileAction & { readonly type: 'midi' }, atMs: number, path: string, catalog: CatalogIndex, heldWithin: HeldWithin,
  controllers: ResolvedSegment['controllers'],
): CompiledMidi {
  const channel = 'channel' in a ? { channel: a.channel } : {};
  const control = (type: ControllerType, value: number, rampDurationMs?: number, controller?: number): CompiledMidi => ({
    kind: 'control', atMs, type, ...(controller === undefined ? {} : { controller }), value, ...channel,
    ...controllerRamp(rampDurationMs, path, controllers), path,
  });
  switch (a.action) {
    case 'play_note':
      return { kind: 'note', atMs, note: a.note, velocity: a.velocity, durationMs: a.durationMs, ...channel, path };
    case 'play_chord':
      return { kind: 'chord', atMs, notes: a.notes, velocity: a.velocity, durationMs: a.durationMs, ...channel, path };
    case 'play_events':
      return { kind: 'sequence', atMs, steps: eventSteps(a.events, heldWithin), path };
    case 'play_pattern': {
      const pattern = catalog.patterns.get(a.patternId);
      if (pattern === undefined) throw invariant(`the pattern ${a.patternId} at ${path} is not in the snapshot`);
      return { kind: 'sequence', atMs, steps: eventSteps(pattern.events, heldWithin), path };
    }
    case 'pitch_bend':
      return control('pitchBend', a.value, a.rampDurationMs);
    case 'mod_wheel':
      return control('controlChange', a.value, a.rampDurationMs, 1);
    case 'sustain_pedal':
      return control('controlChange', a.down ? 127 : 0, undefined, 64);
    case 'aftertouch':
      return control('channelPressure', a.value, a.rampDurationMs);
    case 'control_change':
      return control('controlChange', a.value, a.rampDurationMs, a.controller);
    case 'program_change':
      return { kind: 'program', atMs, program: a.program, ...channel, path };
  }
}

/** The longest highlight (contracts/presentation/perform-presentation-action.schema.json:17). */
const HIGHLIGHT_MAX_MS = 600_000;

/**
 * FR-050: a timed `highlight` lasts longer by every hold after its start and no later than its end, both in the file's
 * own times (`startMs`, `moments`), so it keeps its place relative to the later actions.
 */
function lengthened(a: DemoFileAction, startMs: number, moments: ReturnType<typeof holdMoments>): DemoFileAction {
  if (a.type !== 'presentation' || a.action !== 'highlight' || a.arguments?.durationMs === undefined) return a;
  const { durationMs } = a.arguments;
  const heldMs = moments.reduce(
    (sum, h) => (h.atMs > startMs && h.atMs <= startMs + durationMs ? sum + h.holdMs : sum), 0);
  if (heldMs === 0) return a;
  return { ...a, arguments: { ...a.arguments, durationMs: Math.min(durationMs + heldMs, HIGHLIGHT_MAX_MS) } };
}

/** The page's tab and its ancestor tabs, outermost first; the validator refused a page without one (action_not_supported). */
function tabsOf(pageId: string, path: string, index: PresentationIndex | undefined): readonly string[] {
  const tabs = index?.pageTabs(pageId);
  if (tabs === undefined) throw invariant(`the page ${pageId} at ${path} has no tab in the validated presentation schema`);
  return tabs;
}

/** What the editor shows when the content starts (specs/krate-demo-phase12/spec.md FR-022); no member the file lacks. */
function shownAtEntry(
  entry: EntryState | undefined, path: string, index: PresentationIndex | undefined,
): Pick<CompiledSegment['entry'], 'page' | 'panels'> {
  const { pageId, panels } = entry ?? {};
  return {
    ...(pageId === undefined ? {} : { page: { pageId, tabs: tabsOf(pageId, path, index) } }),
    ...(panels === undefined ? {} : { panels: panels.map(({ elementId, expanded }) => ({ elementId, expanded })) }),
  };
}

/** `load_preset`, `select_page` and `presentation` with their cursor time, sample and timing class (FR-051). */
function liveActionOf(
  a: DemoFileAction, atMs: number, sample: number, path: string, index: PresentationIndex | undefined,
): LiveAction | undefined {
  if (a.type !== 'load_preset' && a.type !== 'select_page' && a.type !== 'presentation') return undefined;
  const timingClass = TIMING_CLASS(a);
  if (timingClass === null) throw invariant(`the ${a.type} at ${path} has no timing class`);
  const base = { path, type: a.type, atMs, sample, timingClass };
  switch (a.type) {
    case 'load_preset':
      return { ...base, presetId: a.presetId };
    case 'select_page':
      return { ...base, pageId: a.pageId, pageTabs: tabsOf(a.pageId, path, index) };
    case 'presentation':
      return {
        ...base,
        presentation: 'elementId' in a
          ? { action: a.action, elementId: a.elementId, ...(a.arguments === undefined ? {} : { arguments: a.arguments }) }
          : { action: a.action },
      };
  }
}

/** PD6: the indices where the span number changes, 0 first; none without transitions. */
function spansOf(transitions: readonly ResolvedTransition[]): number[] {
  const out: number[] = [];
  transitions.forEach((t, i) => {
    if (i === 0 || t.span !== transitions[i - 1]?.span) out.push(i);
  });
  return out;
}

/**
 * The dry expansion (FR-051): each span through `expandTransitions` with `firstTransition` continuing (PD6), `resolve`
 * from the snapshot copy's adapter view, `current()` the snapshot default (DS6's stand-in, never written into a form);
 * the MIDI list through `expandMidi`.
 */
async function dryParams(
  transitions: readonly CompiledTransition[], spans: readonly number[], catalog: CatalogIndex, run: RunConfiguration,
): Promise<WireParamEntry[]> {
  const parameterOf = (id: string): { readonly vstId: number; readonly isAutomatable: boolean; readonly defaultNormalizedValue: number } => {
    const p = catalog.parameters.get(id);
    const vstId = catalog.vstIdOf.get(id);
    if (p === undefined || vstId === undefined) throw invariant(`the parameter ${id} is not in the snapshot's adapter view`);
    return { vstId, isAutomatable: p.isAutomatable, defaultNormalizedValue: p.defaultNormalizedValue };
  };
  const out: WireParamEntry[] = [];
  for (const [k, first] of spans.entries()) {
    const ctx: ExpandContext = {
      sampleRate: run.sampleRate,
      blockSize: run.blockSize,
      firstTransition: first,
      resolve: (id) => {
        const p = parameterOf(id);
        return { vstId: p.vstId as VstParamId, canAutomate: p.isAutomatable }; // the brand, as src/metadata/views.ts:27
      },
      current: (id) => Promise.resolve(parameterOf(id).defaultNormalizedValue),
    };
    out.push(...(await expandTransitions(transitions.slice(first, spans[k + 1]), ctx)));
  }
  return out;
}

/** FR-052: every noteOn has a later noteOff of the same channel and note at or before `durationSamples`. */
function checkNotesEnd(notes: readonly WireNoteEntry[], durationSamples: number, segmentId: string): void {
  notes.forEach((e, i) => {
    if (e.kind !== 'noteOn') return;
    const offEntry = notes.slice(i + 1).find((o) => o.kind === 'noteOff' && o.channel === e.channel && o.note === e.note);
    if (offEntry === undefined || Number(offEntry.sample) > durationSamples) {
      throw invariant(`segment ${segmentId}: channel ${String(e.channel)} note ${String(e.note)} at sample `
        + `${String(e.sample)} has no note-off at or before sample ${String(durationSamples)}`);
    }
  });
}

/** FR-021: refuses a list with `invalid_request`; `resolved` is the segment without holds. */
function checkHolds(resolved: ResolvedSegment, holds: readonly SegmentHold[]): void {
  const allowed = new Set(liveHoldPoints(resolved).map((p) => p.actionIndex));
  const seen = new Set<number | null>();
  for (const { actionIndex, holdMs } of holds) {
    const refusal = (why: string): EngineError => new EngineError(
      'invalid_request', `holds of segment ${resolved.id}: ${why}`, { segmentId: resolved.id, actionIndex, holdMs });
    const at = actionIndex === null ? 'the segment end' : `action ${String(actionIndex)}`;
    if (actionIndex !== null && resolved.actions[actionIndex] === undefined) throw refusal(`there is no ${at}`);
    if (!allowed.has(actionIndex)) throw refusal(`${at} is no hold point`);
    if (seen.has(actionIndex)) throw refusal(`${at} has more than one hold`);
    seen.add(actionIndex);
    if (!Number.isSafeInteger(holdMs) || holdMs <= 0) {
      throw refusal(`the hold at ${at} is ${String(holdMs)} ms, not a positive whole number`);
    }
  }
}

/** `inFile` is the segment in the file's own times; what is compiled is in the times `holds` give it (DS7). */
async function compileSegment(
  source: DemoFileSegment, inFile: ResolvedSegment, holds: readonly SegmentHold[], catalog: CatalogIndex,
  run: RunConfiguration, index: PresentationIndex | undefined,
): Promise<CompiledSegment> {
  const resolved = applyHolds(inFile, holds);
  const moments = holdMoments(inFile, holds);
  const samples = (ms: number): number => msToSamples(ms, run.sampleRate);
  const transitions = resolved.transitions.map(transitionOf);
  const spans = spansOf(resolved.transitions);
  const midi: CompiledMidi[] = [];
  const liveActions: LiveAction[] = [];
  source.actions.forEach((a, j) => {
    const at = resolved.actions[j];
    const fileMs = inFile.actions[j]?.atMs;
    if (at === undefined || fileMs === undefined) throw invariant(`action ${String(j)} of segment ${source.id} did not resolve`);
    const heldWithin = (timeMs: number): number => shiftAt(moments, j, fileMs + timeMs) - shiftAt(moments, j, fileMs);
    if (a.type === 'midi') midi.push(midiOf(a, at.atMs, at.path, catalog, heldWithin, resolved.controllers));
    const live = liveActionOf(lengthened(a, fileMs, moments), at.atMs, samples(at.atMs), at.path, index);
    if (live !== undefined) liveActions.push(live);
  });

  const durationSamples = samples(resolved.durationMs);
  const midiEntries = expandMidi(midi, { sampleRate: run.sampleRate, blockSize: run.blockSize });
  const notes = midiEntries.filter(isNoteEntry);
  const controllers = midiEntries.filter((e) => !isNoteEntry(e));
  checkNotesEnd(notes, durationSamples, source.id);
  return {
    id: resolved.id,
    index: resolved.index,
    startTimeMs: resolved.startTimeMs,
    actionCount: source.actions.length,
    durationMs: resolved.durationMs,
    durationSamples,
    entry: { ...resolved.entry, ...shownAtEntry(source.entry, `/segments/${String(resolved.index)}/entry`, index) },
    transitions,
    spans,
    clears: resolved.clears.map((c) => c.path),
    midi,
    liveActions,
    markers: resolved.markers.map((m) => ({ path: m.path, marker: m.marker, atMs: m.atMs, sample: samples(m.atMs), holdable: m.holdable })),
    dry: { params: await dryParams(transitions, spans, catalog, run), notes, controllers },
    ...(holds.length === 0 ? {} : { holds }),
  };
}

/**
 * Compiles an issued `ValidatedDemo` (PD20's order): `not_validated` unless `isIssued`; `run_configuration_changed`
 * when the options differ from the bound, frozen configuration; then the one file read, `options.demoFilePath`, whose
 * SHA-256 must be the validated one (`demo_file_changed`). Every catalog ID resolves from the snapshot copy the
 * `ValidatedDemo` carries; no snapshot is read from disk. `options.holds` adds time at live hold points; a list
 * `checkHolds` refuses, or an unknown segment, is `invalid_request` (specs/krate-demo-phase14/spec.md FR-021).
 *
 * Handed to Phase 10 (plan section 11): R2, a run-time ramp's start is read when the schedule is expanded, so Phase 10
 * expands each of a segment's `spans` only after the clearing action that opens it has been applied, with
 * `firstTransition` continuing from the span's index; R11, every Phase 10 replay operation takes the `ValidatedDemo`
 * and calls `compile` itself, and none accepts a `CompiledDemo` from outside the engine (a plain interface: only this
 * function checks the issued set). The dry expansion's `current()` is the snapshot default, for sample positions only.
 * The guard (PD22): the result is deep-frozen and registered for `validated`, so `compiledFrom` refuses any other object.
 */
export async function compile(validated: ValidatedDemo, options: CompileOptions): Promise<CompiledDemo> {
  if (!isIssued(validated)) {
    throw new EngineError('not_validated', 'compile takes only a ValidatedDemo that validateDemo issued');
  }
  const run = validated.runConfiguration;
  if (options.sampleRate !== run.sampleRate || options.blockSize !== run.blockSize) {
    throw new EngineError(
      'run_configuration_changed',
      `the run uses ${String(options.sampleRate)} Hz, block ${String(options.blockSize)}; the file was validated at `
        + `${String(run.sampleRate)} Hz, block ${String(run.blockSize)}: validate it again under this configuration`,
      { validated: { sampleRate: run.sampleRate, blockSize: run.blockSize }, requested: { sampleRate: options.sampleRate, blockSize: options.blockSize } },
    );
  }

  const bytes = await fsp.readFile(options.demoFilePath);
  const sha256 = sha256Hex(bytes);
  if (sha256 !== validated.demoSha256) {
    throw new EngineError(
      'demo_file_changed',
      `${options.demoFilePath} changed since it was validated (SHA-256 ${sha256}, validated ${validated.demoSha256}): validate it again`,
      { demoFilePath: options.demoFilePath, sha256, validatedSha256: validated.demoSha256 },
    );
  }
  // The validator's decoder (src/validator/gate.ts): fatal UTF-8 that consumes a leading byte order mark.
  const doc = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes)) as DemoFile;

  const catalog = indexCatalog(validated.snapshot);
  const release: ReleaseModel = releaseModel(run, validated.pluginFacts);
  const index = validated.presentation === undefined ? undefined
    : indexSchema(validated.presentation.schema, validated.snapshot.authoring.coveredElements);
  for (const segmentId of options.holds?.keys() ?? []) {
    if (!doc.segments.some((s) => s.id === segmentId)) {
      throw new EngineError('invalid_request', `holds: the file has no segment ${segmentId}`, { segmentId });
    }
  }
  const segments: CompiledSegment[] = [];
  for (const [i, segment] of doc.segments.entries()) {
    const resolved = resolveSegment(segment, i, catalog, release);
    // A copy: the result is frozen, the caller's list is not.
    const holds = (options.holds?.get(segment.id) ?? []).map(({ actionIndex, holdMs }) => ({ actionIndex, holdMs }));
    checkHolds(resolved, holds);
    segments.push(await compileSegment(segment, resolved, holds, catalog, run, index));
  }
  const result: CompiledDemo = deepFreeze({
    demoSha256: validated.demoSha256,
    snapshotSha256: validated.snapshotSha256,
    runConfiguration: run,
    presentationSchema: validated.presentationSchema,
    presentation: validated.presentation,
    segments,
  });
  issuedFor.set(result, validated);
  return result;
}

/**
 * The `ValidatedDemo` that `compile` issued `value` for, or undefined when `compile` did not issue it (Phase 10 R11 and
 * PD22, specs/krate-demo-phase10/plan.md section 3.1; the pattern of `isIssued`, src/validator/gate.ts:207). Signature
 * frozen by krate-demo-phase10 tasks.md T002; the body, the brand and the freeze are T016's.
 */
export function compiledFrom(value: unknown): ValidatedDemo | undefined {
  return typeof value === 'object' && value !== null ? issuedFor.get(value as CompiledDemo) : undefined;
}
