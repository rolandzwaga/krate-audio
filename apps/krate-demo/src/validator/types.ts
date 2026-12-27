// The demo file as TypeScript: what the demo-file schema accepts, read by the validator and the compiler
// (specs/krate-demo-phase7/plan.md section 3.1; spec DS2, DS8, DS13; tasks.md correction 4).

import type { MidiEvent } from '../host/midi.ts';
import type { DemoType } from './demo-types.ts';

export type ActionType =
  | 'set_parameter' | 'sweep_parameter' | 'wait' | 'midi' | 'load_preset' | 'select_page' | 'presentation' | 'capture_marker';
export type MidiAction =
  | 'play_note' | 'play_chord' | 'play_events' | 'play_pattern'
  | 'pitch_bend' | 'mod_wheel' | 'sustain_pedal' | 'aftertouch' | 'control_change' | 'program_change';
export type ElementAction =
  | 'select' | 'open' | 'close' | 'expand' | 'collapse' | 'highlight' | 'clear_highlight' | 'show_tooltip'
  | 'hide_tooltip' | 'scroll_to';
export type ElementlessAction = 'clear_all_highlights' | 'reset_presentation_state';
export type TimingClass = 'fixed' | 'must_complete' | 'concurrent' | 'delayable';

export interface Reference { readonly catalog?: string; readonly manual?: string }
export interface EntryState {
  readonly presetId?: string;
  readonly parameters?: readonly { readonly parameterId: string; readonly value: number }[];
  /** The page the editor shows, and the panels' state, when the content starts (specs/krate-demo-phase12 FR-021). */
  readonly pageId?: string;
  readonly panels?: readonly { readonly elementId: string; readonly expanded: boolean }[];
}
export type DemoFileAction =
  | { readonly type: 'set_parameter'; readonly parameterId: string; readonly value: number; readonly rampDurationMs?: number }
  | { readonly type: 'sweep_parameter'; readonly parameterId: string; readonly from: number; readonly to: number;
      readonly durationMs: number; readonly halfCycles: number }
  // specs/krate-demo-phase22/spec.md FR-010: with untilNarrationEnds, longer when the recorded narration needs it
  | { readonly type: 'wait'; readonly durationMs: number; readonly untilNarrationEnds?: true }
  | { readonly type: 'midi'; readonly action: 'play_note'; readonly note: number; readonly velocity: number;
      readonly durationMs: number; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'play_chord'; readonly notes: readonly number[]; readonly velocity: number;
      readonly durationMs: number; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'play_events'; readonly events: readonly MidiEvent[] } // src/host/midi.ts:8-16
  | { readonly type: 'midi'; readonly action: 'play_pattern'; readonly patternId: string }
  // specs/krate-demo-phase25/spec.md FR-016; without rampDurationMs the value is set at once
  | { readonly type: 'midi'; readonly action: 'pitch_bend' | 'mod_wheel' | 'aftertouch'; readonly value: number;
      readonly rampDurationMs?: number; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'sustain_pedal'; readonly down: boolean; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'control_change'; readonly controller: number; readonly value: number;
      readonly rampDurationMs?: number; readonly channel?: number }
  | { readonly type: 'midi'; readonly action: 'program_change'; readonly program: number; readonly channel?: number }
  | { readonly type: 'load_preset'; readonly presetId: string }
  | { readonly type: 'select_page'; readonly pageId: string }
  | { readonly type: 'presentation'; readonly action: ElementAction; readonly elementId: string;
      readonly arguments?: { readonly style?: string; readonly durationMs?: number } }
  | { readonly type: 'presentation'; readonly action: ElementlessAction }
  | { readonly type: 'capture_marker'; readonly marker: string };
export interface DemoFileSegment {
  readonly id: string; readonly title: string; readonly purpose: string;
  readonly documentationReferences: readonly Reference[]; readonly startTimeMs: number;
  readonly featureIds?: readonly string[]; readonly entry?: EntryState;
  readonly actions: readonly DemoFileAction[]; readonly narrationSegmentId: string;
}
export interface NarrationEntry {
  readonly id: string; readonly demoSegmentId: string; readonly text: string; readonly estimatedDurationMs: number;
  readonly pronunciationHints?: Readonly<Record<string, string>>; readonly deliveryNotes?: string;
  readonly references?: readonly Reference[]; readonly needsReview?: { readonly reason: string };
}
export interface DemoFile {
  readonly schemaVersion: 1; readonly pluginId: string; readonly pluginVersion: string; readonly title: string;
  readonly targetDurationMs: number; readonly demoType?: DemoType;
  readonly segments: readonly DemoFileSegment[]; readonly narration: readonly NarrationEntry[];
  readonly shots?: readonly { readonly segmentId: string; readonly description: string }[];
  readonly provenance?: { readonly manualUrl?: string; readonly manualSha256?: string; readonly model?: string;
    readonly request?: string };
}

/** The 28 action kinds: DS2 and DS13 in DS2's table order (tasks.md correction 4), and the six of
 *  specs/krate-demo-phase25/spec.md FR-016 after the other `midi` actions. */
export const ACTION_KINDS: readonly { readonly type: ActionType; readonly action?: string }[] = [
  { type: 'set_parameter' },
  { type: 'sweep_parameter' },
  { type: 'wait' },
  { type: 'midi', action: 'play_note' },
  { type: 'midi', action: 'play_chord' },
  { type: 'midi', action: 'play_events' },
  { type: 'midi', action: 'play_pattern' },
  { type: 'midi', action: 'pitch_bend' },
  { type: 'midi', action: 'mod_wheel' },
  { type: 'midi', action: 'sustain_pedal' },
  { type: 'midi', action: 'aftertouch' },
  { type: 'midi', action: 'control_change' },
  { type: 'midi', action: 'program_change' },
  { type: 'load_preset' },
  { type: 'select_page' },
  { type: 'presentation', action: 'select' },
  { type: 'presentation', action: 'open' },
  { type: 'presentation', action: 'close' },
  { type: 'presentation', action: 'expand' },
  { type: 'presentation', action: 'collapse' },
  { type: 'presentation', action: 'highlight' },
  { type: 'presentation', action: 'clear_highlight' },
  { type: 'presentation', action: 'show_tooltip' },
  { type: 'presentation', action: 'hide_tooltip' },
  { type: 'presentation', action: 'scroll_to' },
  { type: 'presentation', action: 'clear_all_highlights' },
  { type: 'presentation', action: 'reset_presentation_state' },
  { type: 'capture_marker' },
];

/** DS8: the presentation actions that run alongside later actions; every other presentation action must complete. */
const CONCURRENT_PRESENTATION: ReadonlySet<string> = new Set(['highlight', 'clear_highlight', 'clear_all_highlights']);

/** DS8's table: one fixed class per type / action; `wait` has none (it only moves the cursor). */
export const TIMING_CLASS = (a: { readonly type: ActionType; readonly action?: string }): TimingClass | null => {
  switch (a.type) {
    case 'set_parameter': case 'sweep_parameter': case 'midi': return 'fixed';
    case 'load_preset': case 'select_page': return 'must_complete';
    case 'presentation':
      return a.action !== undefined && CONCURRENT_PRESENTATION.has(a.action) ? 'concurrent' : 'must_complete';
    case 'capture_marker': return 'delayable';
    case 'wait': return null;
  }
};
