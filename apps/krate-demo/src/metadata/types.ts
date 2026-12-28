// The catalog's data types (specs/krate-demo-phase6/plan.md section 3.4; the sidecar's shape from section 3.3). No
// authoring type has a VST ID, a parameter index, a path or a coordinate member (FR-002); the adapter view holds the
// VST IDs and preset paths the host needs.

import type { ControllerType, MidiEvent } from '../host/index.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../host/presentation-types.ts';

export type ParameterType = 'continuous' | 'discrete' | 'boolean' | 'enumerated';

/** One named step of a stepped parameter: `index` is the step number (PD16). */
export interface ParameterValue { readonly index: number; readonly name: string; readonly normalizedValue: number }
export interface DisplayPoint { readonly normalizedValue: number; readonly display: string }
export type DisplayFormat =
  | { readonly kind: 'values' }
  | { readonly kind: 'table'; readonly default: string; readonly points: readonly DisplayPoint[] }
  | { readonly kind: 'current'; readonly display: string };

export interface DemoParameter {
  readonly id: string;
  readonly name: string;
  readonly description: string;
  readonly type: ParameterType;
  readonly normalizedRange: readonly [0, 1];
  readonly defaultNormalizedValue: number;
  readonly displayUnit: string;
  readonly displayFormat: DisplayFormat;
  readonly isAutomatable: boolean;
  readonly isReadOnly: boolean;
  readonly stepCount?: number;
  readonly values?: readonly ParameterValue[];
  readonly page?: string;
  readonly section?: string;
  readonly relatedParameterIds?: readonly string[];
  readonly documentationSectionIds?: readonly string[];
}

export interface DemoPage {
  readonly id: string;
  readonly name: string;
  readonly parameterIds: readonly string[];
  readonly description?: string;
  readonly documentationSectionIds?: readonly string[];
  readonly parentPageId?: string;
}

export interface DemoFeature {
  readonly id: string;
  readonly name: string;
  readonly description: string;
  readonly relatedParameterIds: readonly string[];
  readonly relatedPageIds?: readonly string[];
  readonly documentationSectionIds?: readonly string[];
  readonly demonstrationHints?: readonly string[];
}

export interface DemoPreset {
  readonly id: string;
  readonly name: string;
  readonly category: string;
  readonly description?: string;
  readonly tags?: readonly string[];
  readonly useCases?: readonly string[];
}

export interface DemoScenarioHint {
  readonly id: string;
  readonly title: string;
  readonly description: string;
  readonly relatedFeatureIds: readonly string[];
  readonly requiredParameterIds?: readonly string[];
  readonly suggestedMidiPatternId?: string;
  readonly documentationSectionIds?: readonly string[];
}

export interface DemoPattern {
  readonly id: string;
  readonly name: string;
  readonly description: string;
  readonly durationMs: number;
  readonly events: readonly MidiEvent[];
}

/** How to say a name a reader can mispronounce (specs/krate-demo-phase14/spec.md FR-038). */
export interface PronunciationEntry { readonly term: string; readonly sayAs: string }

/** Elements that cannot be seen while the panel is expanded and shows (specs/krate-demo-phase18/spec.md FR-010). */
export interface CoveredElements {
  readonly panelId: string;
  /** Elements outside the panel; what is inside one of them is covered with it. */
  readonly elementIds: readonly string[];
}

export interface AuthoringView {
  readonly plugin: { readonly id: string; readonly name: string; readonly vendor: string; readonly version: string };
  readonly parameters: readonly DemoParameter[];
  readonly pages: readonly DemoPage[];
  readonly features: readonly DemoFeature[];
  readonly presets: readonly DemoPreset[];
  readonly scenarioHints: readonly DemoScenarioHint[];
  readonly patterns: readonly DemoPattern[];
  readonly pronunciation?: readonly PronunciationEntry[];
  readonly coveredElements?: readonly CoveredElements[];
}

export interface AdapterView {
  readonly parameters: readonly { readonly semanticId: string; readonly vstId: number; readonly title: string }[];
  readonly presets: readonly { readonly presetId: string; readonly path: string; readonly sha256: string }[];
}

export interface BuildIdentity { readonly module: string; readonly pluginVersion: string; readonly bundleSha256: string }

/** The plugin's own two answers, unchanged (specs/krate-demo-phase12/plan.md section 3.7; FR-018). */
export interface SnapshotPresentation {
  readonly capabilities: PresentationCapabilities;
  readonly schema: PresentationSchemaDocument;
}

/**
 * What the plugin listens to (specs/krate-demo-phase25/plan.md section 4.4; FR-041). `target` numbers the parameters
 * from 1, so two entries with one number move the same one; no ParamID. `parameterId` is a catalog parameter's.
 */
export interface SnapshotMidi {
  readonly controllers: readonly {
    readonly type: ControllerType;
    readonly controller?: number;
    readonly name: string;
    readonly channels: readonly number[];
    readonly default: number;
    readonly target: number;
    readonly parameterId?: string;
  }[];
  readonly programs: readonly {
    readonly channels: readonly number[];
    readonly count: number;
    readonly parameterId?: string;
  }[];
}

export interface Snapshot {
  readonly schemaVersion: 1;
  readonly generatedBy: { readonly name: 'krate-demo'; readonly version: string };
  readonly plugin: {
    readonly id: string;
    readonly name: string;
    readonly vendor: string;
    readonly category: string;
    readonly classId: string;
    readonly version: string;
  };
  readonly build: BuildIdentity;
  readonly sources: { readonly sidecarSha256: string; readonly patterns: readonly { readonly id: string; readonly sha256: string }[] };
  readonly authoring: AuthoringView;
  readonly adapter: AdapterView;
  readonly patterns: readonly DemoPattern[];
  /** Absent when the plugin build has no Presentation API, and in a snapshot made before krate-demo stored one. */
  readonly presentation?: SnapshotPresentation;
  /** Absent in a snapshot made before krate-demo stored one; two empty lists: the plugin listens to nothing. */
  readonly midi?: SnapshotMidi;
}

/** One sidecar parameter (plan section 3.3): the semantic facts only, no dump fact (FR-023). */
export interface SidecarParameter {
  readonly id: string;
  readonly vstId: number;
  readonly title: string;
  readonly description: string;
  readonly name?: string;
  readonly page?: string;
  readonly section?: string;
  readonly relatedParameterIds?: readonly string[];
  readonly documentationSectionIds?: readonly string[];
}

/** One sidecar preset: `file` is relative to the preset root, `/`-separated, ending `.vstpreset` (plan section 3.3). */
export interface SidecarPreset {
  readonly id: string;
  readonly file: string;
  readonly description?: string;
  readonly tags?: readonly string[];
  readonly useCases?: readonly string[];
}

/** The hand-written sidecar, `plugins/<plugin>/demo/metadata.json` (plan section 3.3, `sidecar.schema.json`). */
export interface Sidecar {
  readonly schemaVersion: 1;
  readonly plugin: { readonly id: string; readonly classId: string };
  readonly presetRoot: string;
  readonly parameters: readonly SidecarParameter[];
  readonly pages: readonly DemoPage[];
  readonly features: readonly DemoFeature[];
  readonly presets: readonly SidecarPreset[];
  readonly scenarioHints: readonly DemoScenarioHint[];
  readonly pronunciation?: readonly PronunciationEntry[];
  readonly coveredElements?: readonly CoveredElements[];
}
