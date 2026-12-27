// catalog.json: the valid names and capabilities a demo file may use, from one snapshot (specs/krate-demo-phase8/plan.md
// section 3.3 and PD5; FR-010, FR-011, FR-013, FR-015). Implemented by tasks.md T020.

import * as fs from 'node:fs';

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
  readonly midiEventTypes: ReturnType<typeof playEventTypes>;
  /** The controllers without a `parameterId`, and the programs; both absent when the snapshot has no `midi` member
   *  (specs/krate-demo-phase25/spec.md FR-044). */
  readonly midiControllers?: NonNullable<AuthoringTables['midi']>['controllers'];
  readonly midiPrograms?: NonNullable<AuthoringTables['midi']>['programs'];
  readonly limits: Limits;
}

/** The `type` values of the demo-file contract's `midiEvent`. */
function midiEventEnum(): ReadonlySet<unknown> {
  const schema: unknown = JSON.parse(
    fs.readFileSync(new URL('../../contracts/demo-file/demo-file.schema.json', import.meta.url), 'utf8'),
  );
  const types = (schema as { $defs?: { midiEvent?: { properties?: { type?: { enum?: unknown } } } } })
    .$defs?.midiEvent?.properties?.type?.enum;
  if (!Array.isArray(types)) throw new Error('contracts/demo-file/demo-file.schema.json has no midiEvent type enum');
  return new Set<unknown>(types);
}

/** The kinds of the host profile that are also types of the demo file's `midiEvent` schema (specs/krate-demo-phase25/spec.md FR-044). */
export function playEventTypes(profile: HostProfile): { readonly supported: readonly string[]; readonly unsupported: readonly string[] } {
  const types = midiEventEnum();
  return {
    supported: profile.midi.supported.filter((kind) => types.has(kind)),
    unsupported: profile.midi.unsupported.filter((kind) => types.has(kind)),
  };
}

/**
 * PD5's members: the authoring view's lists and `tables.actions` as they are, the snapshot identity the validator writes,
 * the plugin build, `playEventTypes` of the host profile (`HOST_PROFILE` by default) and a copy of the limits. The elements,
 * the highlight styles and the highlight limit are the tables' too (specs/krate-demo-phase12/plan.md section 3.9), and so
 * are the controllers and the programs.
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
  const { midi } = tables;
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
    midiEventTypes: playEventTypes(hostProfile),
    ...(midi === undefined ? {} : { midiControllers: midi.controllers, midiPrograms: midi.programs }),
    limits: { ...tables.limits },
  };
}

/** PD5's serialisation: the canonical value pretty-printed with two spaces, ending in one `\n`. */
export function serializeCatalog(catalog: AuthoringCatalog): string {
  return `${JSON.stringify(JSON.parse(canonicalJson(catalog)), null, 2)}\n`;
}
