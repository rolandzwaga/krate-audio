// catalog.json: the valid names and capabilities a demo file may use, from one snapshot (specs/krate-demo-phase8/plan.md
// section 3.3 and PD5; FR-010, FR-011, FR-013, FR-015). Implemented by tasks.md T020.

import type { AuthoringView } from '../metadata/types.ts';
import { canonicalJson } from '../project/canonical.ts';
import { HOST_PROFILE } from '../validator/host-profile.ts';
import type { HostProfile } from '../validator/host-profile.ts';
import type { Limits } from '../validator/limits.ts';
import type { AuthoringTables } from '../validator/tables.ts';

/** One element of the plugin's presentation schema, as an author names it (specs/krate-demo-phase12/plan.md section 3.8). */
export interface CatalogElement {
  readonly id: string;
  readonly type: string;
  readonly name: string;
  readonly description?: string;
  readonly parent?: string;
  readonly actions: readonly string[];
  readonly relatedParameters: readonly string[];
  readonly default?: { readonly selected?: boolean; readonly expanded?: boolean };
  /** The panels that hide this element while one of them is expanded; absent when none does (specs/krate-demo-phase18/spec.md FR-015). */
  readonly coveredWhileExpanded?: readonly string[];
}

export interface AuthoringCatalog {
  readonly schemaVersion: 1;
  readonly generatedBy: { readonly name: 'krate-demo'; readonly version: string };
  readonly formatVersion: number;
  readonly snapshot: { readonly sha256: string; readonly pluginId: string; readonly pluginVersion: string };
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly plugin: AuthoringView['plugin'];
  readonly parameters: AuthoringView['parameters'];
  readonly pages: AuthoringView['pages'];
  readonly features: AuthoringView['features'];
  readonly presets: AuthoringView['presets'];
  readonly scenarioHints: AuthoringView['scenarioHints'];
  readonly patterns: AuthoringView['patterns'];
  /** Absent when the snapshot has no list (specs/krate-demo-phase14/spec.md FR-040). */
  readonly pronunciation?: NonNullable<AuthoringView['pronunciation']>;
  /** The plugin's elements, `[]` without a schema; the next two are absent without one (krate-demo-phase12 FR-030). */
  readonly elements?: readonly CatalogElement[];
  readonly highlightStyles?: readonly string[];
  readonly maxHighlights?: number;
  readonly actions: AuthoringTables['actions'];
  readonly midiEventTypes: HostProfile['midi'];
  readonly limits: Limits;
}

/**
 * PD5's members: the authoring view's lists and `tables.actions` as they are, the snapshot identity the validator writes,
 * the plugin build, a copy of the host profile's MIDI types (`HOST_PROFILE` by default) and of the limits. The elements,
 * the highlight styles and the highlight limit are the tables' too (specs/krate-demo-phase12/plan.md section 3.9).
 */
export function buildCatalog(input: {
  readonly view: AuthoringView;
  readonly tables: AuthoringTables;
  readonly snapshotSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly krateDemoVersion: string;
  readonly formatVersion: number;
  readonly hostProfile?: HostProfile;
}): AuthoringCatalog {
  const { view, tables } = input;
  const { elements, highlightStyles, maxHighlights } = tables.presentation;
  const hostProfile = input.hostProfile ?? HOST_PROFILE;
  return {
    schemaVersion: 1,
    generatedBy: { name: 'krate-demo', version: input.krateDemoVersion },
    formatVersion: input.formatVersion,
    snapshot: { sha256: input.snapshotSha256, pluginId: view.plugin.id, pluginVersion: view.plugin.version },
    pluginBuild: { pluginVersion: input.pluginBuild.pluginVersion, bundleSha256: input.pluginBuild.bundleSha256 },
    plugin: view.plugin,
    parameters: view.parameters,
    pages: view.pages,
    features: view.features,
    presets: view.presets,
    scenarioHints: view.scenarioHints,
    patterns: view.patterns,
    ...(view.pronunciation === undefined ? {} : { pronunciation: view.pronunciation }),
    elements,
    // The tables have no limit exactly when the snapshot has no presentation schema.
    ...(maxHighlights === null ? {} : { highlightStyles, maxHighlights }),
    actions: tables.actions,
    midiEventTypes: { ...hostProfile.midi },
    limits: { ...tables.limits },
  };
}

/** PD5's serialisation: the canonical value pretty-printed with two spaces, ending in one `\n`. */
export function serializeCatalog(catalog: AuthoringCatalog): string {
  return `${JSON.stringify(JSON.parse(canonicalJson(catalog)), null, 2)}\n`;
}
