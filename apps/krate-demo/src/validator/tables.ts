// The authoring tables (specs/krate-demo-phase7/plan.md section 3.15; spec FR-040; tasks.md correction 3): the action
// kinds with their timing class and host support, the limits, the rules and the snapshot's catalog, which Phase 8's
// catalog.json reads. Phase 8 DS3 (specs/krate-demo-phase8, FR-020): the catalog also lists the scenario-hint IDs.
// Phase 12 (specs/krate-demo-phase12, FR-031): the plugin's elements, highlight styles and highlight limit.
// Phase 25 (specs/krate-demo-phase25, FR-043, FR-044): the controllers and programs, and the actions that need them.

import type { ParameterType, Snapshot, SnapshotMidi } from '../metadata/types.ts';
import { stepsOf } from './catalog.ts';
import type { Steps } from './catalog.ts';
import { LIMITS } from './limits.ts';
import type { Limits } from './limits.ts';
import { presentationIntake } from './presentation-intake.ts';
import type { PresentationIntake } from './presentation-intake.ts';
import { indexSchema } from './presentation-state.ts';
import { RULES } from './rules.ts';
import type { RuleId, Severity } from './rules.ts';
import { ACTION_KINDS, TIMING_CLASS } from './types.ts';
import type { ActionType, MidiAction, TimingClass } from './types.ts';

export interface AuthoringTables {
  readonly actions: readonly { readonly type: ActionType; readonly action?: string; readonly timingClass: TimingClass | null; readonly supported: boolean }[];
  readonly limits: Limits;
  readonly rules: readonly { readonly id: RuleId; readonly severity: Severity; readonly trigger: string; readonly fixHint: string }[];
  readonly catalog: {
    readonly parameters: readonly { readonly id: string; readonly type: ParameterType; readonly steps: Steps; readonly isAutomatable: boolean; readonly isReadOnly: boolean }[];
    readonly presets: readonly string[]; readonly pages: readonly string[]; readonly features: readonly string[]; readonly patterns: readonly string[];
    readonly scenarioHints: readonly string[];
  };
  /** Empty, with the limit null, when the snapshot has no presentation schema. */
  readonly presentation: {
    readonly elements: readonly { readonly id: string; readonly type: string; readonly name: string;
      readonly description?: string; readonly parent?: string; readonly actions: readonly string[];
      readonly relatedParameters: readonly string[]; readonly default?: { readonly selected?: boolean; readonly expanded?: boolean };
      readonly coveredWhileExpanded?: readonly string[] }[];
    readonly highlightStyles: readonly string[]; readonly maxHighlights: number | null;
  };
  /**
   * What the MIDI actions can move: the controllers without a `parameterId` (`set_parameter` changes those parameters)
   * and every program entry. Absent when the snapshot does not say what the plugin listens to.
   */
  readonly midi?: {
    readonly controllers: readonly Omit<SnapshotMidi['controllers'][number], 'parameterId'>[];
    readonly programs: SnapshotMidi['programs'];
  };
}

type OfferedMidi = NonNullable<AuthoringTables['midi']>;

/** What the plugin must listen to for each `midi` action that plays no notes (specs/krate-demo-phase25/spec.md FR-043). */
const MIDI_OFFER: Readonly<Record<Exclude<MidiAction, `play_${string}`>, (midi: OfferedMidi) => boolean>> = {
  pitch_bend: (midi) => midi.controllers.some((c) => c.type === 'pitchBend'),
  mod_wheel: (midi) => midi.controllers.some((c) => c.type === 'controlChange' && c.controller === 1),
  sustain_pedal: (midi) => midi.controllers.some((c) => c.type === 'controlChange' && c.controller === 64),
  aftertouch: (midi) => midi.controllers.some((c) => c.type === 'channelPressure'),
  control_change: (midi) => midi.controllers.some((c) => c.type === 'controlChange'),
  program_change: (midi) => midi.programs.length > 0,
};

/** The `midi` actions that need a controller or a program of the plugin. */
export const PLUGIN_MIDI_ACTIONS: ReadonlySet<string> = new Set(Object.keys(MIDI_OFFER));

function offeredMidi(midi: SnapshotMidi | undefined): OfferedMidi | undefined {
  if (midi === undefined) return undefined;
  return { controllers: midi.controllers.filter((c) => c.parameterId === undefined), programs: midi.programs };
}

type Accepted = Extract<PresentationIntake, { status: 'accepted' }>;

/** The snapshot's documents through the intake the rules use, so both judge by the same ones. */
function acceptedPresentation(snapshot: Snapshot): Accepted | undefined {
  const { presentation, plugin } = snapshot;
  const intake = presentationIntake(presentation?.schema, plugin.id, presentation?.capabilities);
  return intake.status === 'accepted' ? intake : undefined;
}

/** The names of the kinds that need a presentation schema and have what they need: an action, or `select_page` (FR-031). */
function offeredBy(presentation: Accepted, pageIds: readonly string[]): ReadonlySet<string> {
  const { schema, capabilities } = presentation;
  const offered = new Set<string>(schema.elements.flatMap((e) => e.actions));
  offered.add('reset_presentation_state');
  if (capabilities.includes('highlighting')) offered.add('clear_all_highlights');
  const index = indexSchema(schema);
  if (pageIds.some((id) => index.pageTabs(id) !== undefined)) offered.add('select_page');
  return offered;
}

/**
 * The panels that cover each element the relation names, in ordinal order (specs/krate-demo-phase18/spec.md FR-015). What
 * is inside a named element is covered with it but has no entry: an author sees its `parent` (PD4).
 */
function panelsByCovered(relation: Snapshot['authoring']['coveredElements'] = []): ReadonlyMap<string, readonly string[]> {
  const panels = new Map<string, string[]>();
  for (const { panelId, elementIds } of relation) {
    for (const id of elementIds) panels.set(id, [...(panels.get(id) ?? []), panelId].sort());
  }
  return panels;
}

function presentationTable(
  presentation: Accepted | undefined, coveredElements: Snapshot['authoring']['coveredElements'],
): AuthoringTables['presentation'] {
  if (presentation === undefined) return { elements: [], highlightStyles: [], maxHighlights: null };
  const { schema, maxHighlights } = presentation;
  const covering = panelsByCovered(coveredElements);
  return {
    elements: schema.elements.map((e) => {
      const coveredWhileExpanded = covering.get(e.id);
      return {
        id: e.id,
        type: e.type,
        name: e.label,
        ...(e.description === undefined ? {} : { description: e.description }),
        ...(e.parent === undefined ? {} : { parent: e.parent }),
        actions: [...e.actions],
        relatedParameters: [...(e.relatedParameters ?? [])],
        ...(e.default === undefined ? {} : { default: { ...e.default } }),
        ...(coveredWhileExpanded === undefined ? {} : { coveredWhileExpanded }),
      };
    }),
    highlightStyles: [...schema.highlightStyles],
    maxHighlights,
  };
}

export function tables(snapshot: Snapshot): AuthoringTables {
  const { authoring } = snapshot;
  const presentation = acceptedPresentation(snapshot);
  const midi = offeredMidi(snapshot.midi);
  const offered = new Set<string>([
    ...(presentation === undefined ? [] : offeredBy(presentation, authoring.pages.map((p) => p.id))),
    ...(midi === undefined ? [] : Object.entries(MIDI_OFFER).filter(([, isOffered]) => isOffered(midi)).map(([action]) => action)),
  ]);
  return {
    actions: ACTION_KINDS.map((kind) => ({
      type: kind.type,
      ...(kind.action === undefined ? {} : { action: kind.action }),
      timingClass: TIMING_CLASS(kind),
      supported: (kind.type !== 'select_page' && kind.type !== 'presentation' && !PLUGIN_MIDI_ACTIONS.has(kind.action ?? ''))
        || offered.has(kind.action ?? kind.type),
    })),
    limits: { ...LIMITS },
    rules: RULES.map((r) => ({ id: r.id, severity: r.severity, trigger: r.trigger, fixHint: r.fixHint })),
    catalog: {
      parameters: authoring.parameters.map((p) => ({
        id: p.id,
        type: p.type,
        steps: stepsOf(p),
        isAutomatable: p.isAutomatable,
        isReadOnly: p.isReadOnly,
      })),
      presets: authoring.presets.map((p) => p.id),
      pages: authoring.pages.map((p) => p.id),
      features: authoring.features.map((f) => f.id),
      patterns: authoring.patterns.map((p) => p.id),
      scenarioHints: authoring.scenarioHints.map((h) => h.id),
    },
    presentation: presentationTable(presentation, authoring.coveredElements),
    ...(midi === undefined ? {} : { midi }),
  };
}
