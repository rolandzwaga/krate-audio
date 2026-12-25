// catalog.json: the valid names and capabilities a demo file may use, from one snapshot (specs/krate-demo-phase8/plan.md
// section 3.3 and PD5; FR-010, FR-011, FR-013, FR-015). Implemented by tasks.md T020.

import type { AuthoringView } from '../metadata/types.ts';
import { canonicalJson } from '../project/canonical.ts';
import { HOST_PROFILE } from '../validator/host-profile.ts';
import type { HostProfile } from '../validator/host-profile.ts';
import type { Limits } from '../validator/limits.ts';
import type { AuthoringTables } from '../validator/tables.ts';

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
  readonly actions: AuthoringTables['actions'];
  readonly midiEventTypes: HostProfile['midi'];
  readonly limits: Limits;
}

/**
 * PD5's members: the authoring view's lists and `tables.actions` as they are, the snapshot identity the validator writes,
 * the plugin build, a copy of the host profile's MIDI types (`HOST_PROFILE` by default) and of the limits.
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
    actions: tables.actions,
    midiEventTypes: { ...hostProfile.midi },
    limits: { ...tables.limits },
  };
}

/** PD5's serialisation: the canonical value pretty-printed with two spaces, ending in one `\n`. */
export function serializeCatalog(catalog: AuthoringCatalog): string {
  return `${JSON.stringify(JSON.parse(canonicalJson(catalog)), null, 2)}\n`;
}
