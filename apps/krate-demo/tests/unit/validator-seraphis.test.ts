// SC-006; FR-012, FR-013: what Seraphis's open drawer covers, on the committed snapshot (specs/krate-demo-phase18/plan.md
// section 7.1; tasks.md T082). One generated file per element outside the drawer that allows `highlight`. The rule itself,
// with an invented plugin, is validator-presentation.test.ts's.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { DEMO_FILES_DIR, demoBytes, oneSegmentFile } from '../helpers/demo-files.ts';

type Json = Record<string, unknown>;

const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'seraphis', 'plugin-metadata.json');
const DRAWER = 'drawer';

/**
 * The six, by hand and never read from the snapshot. The plugin's own test pins the same list from the real editor:
 * `Seraphis_PresentationNotShown` (plugins/seraphis/tests/unit/presentation/presentation_highlight_test.cpp:720).
 */
const COVERED = [
  'cloud_view.blend',
  'cloud_view.edit_mode',
  'cloud_view.tilt',
  'macros.macro_dissolve',
  'macros.macro_entropy',
  'macros.macro_gravity',
];

/** The elements outside the drawer that allow `highlight`, counted by hand in the committed snapshot. */
const HIGHLIGHTABLE_OUTSIDE = 21;

const SNAPSHOT = readSnapshot(SNAPSHOT_FILE);

/** As `krate-demo validate` builds it (src/cli/validation-inputs.ts): the presentation documents come from the snapshot. */
function contextOf(snapshot: Snapshot): ValidationContext {
  const { presentation } = snapshot;
  if (presentation === undefined) throw new Error('the snapshot has no presentation schema');
  return {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    presentationSchema: presentation.schema,
    presentationCapabilities: presentation.capabilities,
  };
}

const CONTEXT = contextOf(SNAPSHOT);

/** The same snapshot, in memory, without the covering relation. */
function contextWithoutRelation(): ValidationContext {
  const authoring = { ...SNAPSHOT.authoring };
  delete authoring.coveredElements;
  return contextOf({ ...SNAPSHOT, authoring });
}

/** Every element that is neither the drawer nor inside it and that allows `highlight`. */
function highlightableOutside(): readonly string[] {
  const elements = SNAPSHOT.presentation?.schema.elements ?? [];
  const parents = new Map(elements.map((e) => [e.id, e.parent]));
  const inDrawer = (id: string): boolean => {
    for (let at: string | undefined = id; at !== undefined; at = parents.get(at)) if (at === DRAWER) return true;
    return false;
  };
  return elements.filter((e) => e.actions.includes('highlight') && !inDrawer(e.id)).map((e) => e.id);
}

const WAIT = { type: 'wait', durationMs: 300 };
const TAIL = { type: 'wait', durationMs: 1000 };
const act = (action: string, elementId: string): Json => ({ type: 'presentation', action, elementId });

/** The findings of a file that runs `before` and then highlights `elementId`. */
function findingsOf(elementId: string, before: readonly unknown[], entry: Json | undefined, context: ValidationContext): readonly Finding[] {
  const references = [{ catalog: 'macro.gravity' }];
  const file = oneSegmentFile([...before, act('highlight', elementId), TAIL], {
    segment: { documentationReferences: references, ...(entry === undefined ? {} : { entry }) },
    narration: { references },
    top: { pluginId: SNAPSHOT.plugin.id, pluginVersion: SNAPSHOT.plugin.version },
  });
  return validateDemo(demoBytes(file), context).report.findings;
}

/**
 * Tries every element and gives the refused ones, sorted. A file has either no finding, or the one that names the drawer
 * as the panel to collapse.
 */
function refusedWith(before: readonly unknown[], entry?: Json, context: ValidationContext = CONTEXT): readonly string[] {
  const refused: string[] = [];
  for (const id of highlightableOutside()) {
    const findings = findingsOf(id, before, entry, context);
    if (findings.length === 0) continue;
    expect(findings, id).toHaveLength(1);
    expect(findings[0], id).toMatchObject({
      ruleId: 'element_unavailable',
      path: `/segments/0/actions/${String(before.length)}/elementId`,
      value: id,
      allowed: { values: [DRAWER] },
      message: `${id} does not show at this point: the open panel ${DRAWER} covers it`,
    });
    refused.push(id);
  }
  return refused.sort();
}

const EXPAND = [act('expand', DRAWER), WAIT];
const EXPANDED_AT_START = { panels: [{ elementId: DRAWER, expanded: true }] };

describe("SC-006 what Seraphis's open drawer covers", () => {
  it('tries every element outside the drawer that allows highlight', () => {
    const tried = highlightableOutside();
    expect(tried.length).toBeGreaterThan(COVERED.length);
    expect(tried).toHaveLength(HIGHLIGHTABLE_OUTSIDE);
    expect(tried).toEqual(expect.arrayContaining(COVERED));
  });

  it('with the drawer expanded, highlight is refused for exactly the six', () => {
    expect(refusedWith(EXPAND)).toEqual(COVERED);
  });

  it('with the drawer expanded through entry.panels, highlight is refused for exactly the six', () => {
    expect(refusedWith([], EXPANDED_AT_START)).toEqual(COVERED);
  });

  it('with the drawer collapsed, highlight is refused for none', () => {
    const collapse = [act('collapse', DRAWER), WAIT];
    expect(refusedWith([]), 'by default').toEqual([]);
    expect(refusedWith([...EXPAND, ...collapse]), 'after a collapse').toEqual([]);
    expect(refusedWith([], { panels: [{ elementId: DRAWER, expanded: false }] }), 'through entry.panels').toEqual([]);
    expect(refusedWith(collapse, EXPANDED_AT_START), 'after a collapse of the start state').toEqual([]);
  });

  it('the relation in the snapshot is what refuses them: without it, none is', () => {
    const context = contextWithoutRelation();
    expect(refusedWith(EXPAND, undefined, context)).toEqual([]);
    expect(refusedWith([], EXPANDED_AT_START, context)).toEqual([]);
  });
});
