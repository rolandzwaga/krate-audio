// The metadata catalog's entry module (specs/krate-demo-phase6/plan.md section 3.17; FR-050): the provider, its types
// and the old-snapshot reader the CLI needs before it writes.

import type { ParameterIdMap, PresetPathMap } from '../host/index.ts';
import { diffSnapshots } from './diff.ts';
import type { ChangeLine, OldSnapshot } from './diff.ts';
import { generate } from './generate.ts';
import type { GenerateOptions, GenerateResult } from './generate.ts';
import { loadPatterns } from './patterns.ts';
import type { LoadedPatterns } from './patterns.ts';
import { readSnapshot } from './snapshot.ts';
import type { AuthoringView, Snapshot } from './types.ts';
import { adapterMaps, authoringView } from './views.ts';

export { readOldSnapshot } from './diff.ts';
export { MetadataError } from './errors.ts';
export type { DriftFinding, DriftKind, MetadataErrorName } from './errors.ts';
export type { ChangeEntity, ChangeLine, OldSnapshot } from './diff.ts';
export type { GenerateOptions, GenerateResult } from './generate.ts';
export type { LoadedPatterns } from './patterns.ts';
export type {
  AdapterView,
  AuthoringView,
  BuildIdentity,
  DemoFeature,
  DemoPage,
  DemoParameter,
  DemoPattern,
  DemoPreset,
  DemoScenarioHint,
  DisplayFormat,
  DisplayPoint,
  ParameterType,
  ParameterValue,
  Sidecar,
  SidecarParameter,
  SidecarPreset,
  Snapshot,
  SnapshotMidi,
  SnapshotPresentation,
} from './types.ts';

/**
 * Plugin metadata provider: supply authoritative parameter and UI / page information (roadmap component table,
 * `Krate-demo-roadmap.md:255`). Built in Phase 6: it generates the plugin metadata snapshot from the plugin's own
 * parameter dump, its factory presets and the hand-written sidecar, reads it back, and gives the authoring view to
 * the file's author and the adapter maps to the host.
 */
export interface MetadataProvider {
  readonly component: 'metadata';
  generate(options: GenerateOptions): Promise<GenerateResult>;
  readSnapshot(path: string): Snapshot;
  adapterMaps(snapshot: Snapshot): { readonly parameterMap: ParameterIdMap; readonly presetMap: PresetPathMap };
  authoringView(snapshot: Snapshot): AuthoringView;
  diff(old: OldSnapshot, next: Snapshot): readonly ChangeLine[];
  loadPatterns(dir: string): LoadedPatterns;
}

export function createMetadataProvider(): MetadataProvider {
  return {
    component: 'metadata',
    generate,
    readSnapshot,
    adapterMaps,
    authoringView,
    diff: diffSnapshots,
    loadPatterns,
  };
}
