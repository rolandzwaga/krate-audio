// What the semantic rule families read (specs/krate-demo-phase7/plan.md section 3.10; tasks.md correction 1): the
// validation context resolved once by the gate, the document, the catalog and the schema phase's verdict per pointer.
// Types only.

import type { Snapshot } from '../metadata/types.ts';
import type { CatalogIndex } from './catalog.ts';
import type { HostProfile, PluginFacts, RunConfiguration } from './host-profile.ts';
import type { PresentationIntake } from './presentation-intake.ts';
import type { ReleaseModel, ResolvedSegment } from './timeline.ts';
import type { DemoFile } from './types.ts';

export interface ResolvedContext {
  readonly snapshot: Snapshot;
  readonly snapshotSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly hostProfile: HostProfile;
  readonly runConfiguration: RunConfiguration;
  readonly presentation: PresentationIntake;
  readonly pluginFacts?: PluginFacts;
  readonly release: ReleaseModel;
}

export interface SemanticInput {
  readonly doc: DemoFile; readonly catalog: CatalogIndex; readonly context: ResolvedContext;
  readonly valid: (ptr: string) => boolean; // no schema finding at or below ptr
}

/** A family's input: the semantic input and the resolved segments, each carrying its `index`. */
export interface FamilyInput extends SemanticInput {
  readonly segments: readonly ResolvedSegment[];
}
