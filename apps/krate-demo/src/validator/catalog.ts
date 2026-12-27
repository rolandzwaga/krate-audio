// The catalog index the rules read (specs/krate-demo-phase7/plan.md section 3.7): the parsed snapshot's authoring
// parameters, presets, pages, features and patterns (src/metadata/types.ts:99-115); `allIds` also holds the scenario
// hints, for `{ catalog }` references.

import type { ControllerType } from '../host/midi.ts';
import type { DemoFeature, DemoParameter, DemoPattern, Snapshot, SnapshotMidi } from '../metadata/types.ts';

/** One controller the plugin listens to (specs/krate-demo-phase25/plan.md section 3.10). */
export interface MidiEntry {
  readonly type: ControllerType; readonly controller?: number; readonly name: string; readonly channels: ReadonlySet<number>;
  readonly default: number; readonly target: number; readonly parameterId?: string;
}
export interface MidiIndex {
  readonly known: boolean;                                                     // false: the snapshot has no midi member
  readonly controllers: readonly MidiEntry[];
  readonly programs: readonly { readonly channels: ReadonlySet<number>; readonly count: number; readonly parameterId?: string }[];
  controllerAt(type: ControllerType, controller: number | undefined, channel: number): MidiEntry | undefined;
  programsAt(channel: number): MidiIndex['programs'][number] | undefined;
}

export interface CatalogIndex {
  readonly pluginId: string; readonly pluginVersion: string;
  readonly parameters: ReadonlyMap<string, DemoParameter>; readonly presets: ReadonlySet<string>;
  readonly pages: ReadonlySet<string>; readonly features: ReadonlyMap<string, DemoFeature>;
  readonly patterns: ReadonlyMap<string, DemoPattern>; readonly allIds: ReadonlySet<string>; // for { catalog } references
  readonly vstIdOf: ReadonlyMap<string, number>;   // snapshot.adapter.parameters (src/metadata/types.ts:92-95)
  readonly midi: MidiIndex;
}

/** The snapshot's `midi` member; without one nothing is known and nothing is found. */
function indexMidi(midi: SnapshotMidi | undefined): MidiIndex {
  const controllers: readonly MidiEntry[] = (midi?.controllers ?? []).map((c) => ({ ...c, channels: new Set(c.channels) }));
  const programs: MidiIndex['programs'] = (midi?.programs ?? []).map((p) => ({ ...p, channels: new Set(p.channels) }));
  return {
    known: midi !== undefined,
    controllers,
    programs,
    controllerAt: (type, controller, channel) =>
      controllers.find((c) => c.type === type && c.controller === controller && c.channels.has(channel)),
    programsAt: (channel) => programs.find((p) => p.channels.has(channel)),
  };
}

export function indexCatalog(snapshot: Snapshot): CatalogIndex {
  const { authoring } = snapshot;
  const parameters = new Map(authoring.parameters.map((p) => [p.id, p] as const));
  const presets = new Set(authoring.presets.map((p) => p.id));
  const pages = new Set(authoring.pages.map((p) => p.id));
  const features = new Map(authoring.features.map((f) => [f.id, f] as const));
  const patterns = new Map(authoring.patterns.map((p) => [p.id, p] as const));
  const allIds = new Set<string>([
    ...parameters.keys(),
    ...presets,
    ...pages,
    ...features.keys(),
    ...patterns.keys(),
    ...authoring.scenarioHints.map((h) => h.id),
  ]);
  const vstIdOf = new Map(snapshot.adapter.parameters.map((p) => [p.semanticId, p.vstId] as const));
  return {
    pluginId: snapshot.plugin.id,
    pluginVersion: snapshot.plugin.version,
    parameters,
    presets,
    pages,
    features,
    patterns,
    allIds,
    vstIdOf,
    midi: indexMidi(snapshot.midi),
  };
}

export type Steps = 'continuous' | readonly { readonly name?: string; readonly normalizedValue: number }[];

/** `values[]` when present, else k / stepCount for k = 0..stepCount. */
export function stepsOf(p: DemoParameter): Steps {
  if (p.values !== undefined) return p.values.map((v) => ({ name: v.name, normalizedValue: v.normalizedValue }));
  // A continuous parameter carries no stepCount (src/metadata/join.ts:107; DS2: stepCount 0 is continuous).
  if (p.stepCount === undefined || p.stepCount === 0) return 'continuous';
  const count = p.stepCount;
  return Array.from({ length: count + 1 }, (_, k) => ({ normalizedValue: k / count }));
}

const STEP_TOLERANCE = 1e-6;

/** |value - step| <= 1e-6 (DS7); every value matches a continuous parameter. */
export function matchesStep(p: DemoParameter, value: number): boolean {
  const steps = stepsOf(p);
  if (steps === 'continuous') return true;
  return steps.some((step) => Math.abs(value - step.normalizedValue) <= STEP_TOLERANCE);
}
