// The Profundum examples (specs/krate-demo-phase8/tasks.md T016, correction 4; spec FR-031, FR-033, SC-005; plan PD7,
// PD14): every file under `authoring/examples/profundum/` validates 0 / 0 / 0 against the Phase 7 byte copy of the
// lane-P6 snapshot, the directory holds one file per supported action kind and a walkthrough, and every narration
// entry of the walkthrough carries references that resolve against the snapshot.
// And the presentation examples (specs/krate-demo-phase12/tasks.md T061; spec FR-033, FR-067, SC-012; plan PD16): every
// file validates 0 / 0 / 0 against the snapshot with a presentation schema, the files without presentation also against
// the one without, and the supported kinds of the snapshot with a schema are exactly the kinds that have a file.
// And the five controller examples (specs/krate-demo-phase25/tasks.md T073; spec FR-045, SC-013): they validate against
// the snapshot that says what the plugin listens to; against the older one each asks for a new snapshot.
// And the examples of the demo types (specs/krate-demo-phase22/tasks.md T056; spec FR-007, SC-004): the folder holds one per
// new type, valid against the snapshot with a schema; `authoring-examples-types.test.ts` judges what is in them.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEMO_TYPES } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext, ValidationResult } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { tables } from '../../src/validator/tables.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const EXAMPLES_DIR = fileURLToPath(new URL('../../authoring/examples/profundum/', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json');
const SNAPSHOT_SHA256 = 'd76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8';
/** The snapshot with the presentation schema (FR-067); `reference-files.test.ts` checks its hash. */
const SCHEMA_SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json');
/** PD16: `walkthrough.json` stays the version without presentation, byte for byte. */
const WALKTHROUGH_SHA256 = '4d76d80a54b4dee3eeb9fc6a56237d4174349ac6912759d9e141db9651b7eeb1';

const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

/** The files that use no presentation. */
const PLAIN_NAMES = [
  'action-capture_marker.json',
  'action-load_preset.json',
  'action-midi-play_chord.json',
  'action-midi-play_events.json',
  'action-midi-play_note.json',
  'action-midi-play_pattern.json',
  'action-set_parameter.json',
  'action-sweep_parameter.json',
  'action-wait.json',
  'walkthrough.json',
];
const PRESENTATION_NAMES = [
  'action-presentation-clear_all_highlights.json',
  'action-presentation-clear_highlight.json',
  'action-presentation-close.json',
  'action-presentation-hide_tooltip.json',
  'action-presentation-highlight.json',
  'action-presentation-open.json',
  'action-presentation-reset_presentation_state.json',
  'action-presentation-select.json',
  'action-presentation-show_tooltip.json',
  'action-select_page.json',
  'walkthrough-presentation.json',
];
/** The files that move a controller: they need a snapshot with `midi`. */
const MIDI_NAMES = [
  'action-midi-aftertouch.json',
  'action-midi-control_change.json',
  'action-midi-mod_wheel.json',
  'action-midi-pitch_bend.json',
  'action-midi-sustain_pedal.json',
];
const EXPECTED_NAMES = [...PLAIN_NAMES, ...PRESENTATION_NAMES, ...MIDI_NAMES].sort(ordinal);
/** The examples of the demo types; the walkthroughs are those of `short_feature_walkthrough` (Phase 22 FR-007). */
const TYPE_NAMES = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough').map((type) => `type-${type}.json`);

const snapshot = readSnapshot(SNAPSHOT_FILE);
const schemaSnapshot = readSnapshot(SCHEMA_SNAPSHOT_FILE);

/** The snapshot, with its presentation documents when it has them (as `src/cli/validation-inputs.ts` builds it). */
function contextOf(used: Snapshot, file: string): ValidationContext {
  return {
    snapshot: used,
    snapshotSha256: sha256Hex(fs.readFileSync(file)),
    pluginBuild: { pluginVersion: used.build.pluginVersion, bundleSha256: used.build.bundleSha256 },
    runConfiguration: DEFAULT_RUN_CONFIGURATION,
    ...(used.presentation === undefined ? {} : {
      presentationSchema: used.presentation.schema,
      presentationCapabilities: used.presentation.capabilities,
    }),
  };
}

const context = contextOf(snapshot, SNAPSHOT_FILE);
const schemaContext = contextOf(schemaSnapshot, SCHEMA_SNAPSHOT_FILE);

/** The directory's entry names, ordinal order; none when it does not exist (the red run). */
function exampleNames(): string[] {
  if (!fs.existsSync(EXAMPLES_DIR)) return [];
  return fs.readdirSync(EXAMPLES_DIR).sort(ordinal);
}

function bytesOf(name: string): Uint8Array {
  return new Uint8Array(fs.readFileSync(path.join(EXAMPLES_DIR, name)));
}

interface Action {
  readonly type?: unknown; readonly action?: unknown; readonly elementId?: unknown;
  readonly value?: unknown; readonly down?: unknown; readonly controller?: unknown;
}
interface Reference { readonly catalog?: unknown; readonly manual?: unknown }
interface Doc {
  readonly demoType?: unknown;
  readonly segments?: readonly { readonly actions?: readonly Action[] }[];
  readonly narration?: readonly { readonly id?: unknown; readonly references?: readonly Reference[] }[];
}

function docOf(name: string): Doc {
  return JSON.parse(new TextDecoder().decode(bytesOf(name))) as Doc;
}

/** `action-<type>.json`, or `action-<type>-<action>.json` for a MIDI or a presentation form (FR-031). */
function fileNameOf(kind: { readonly type: string; readonly action?: string }): string {
  return kind.action === undefined ? `action-${kind.type}.json` : `action-${kind.type}-${kind.action}.json`;
}

/** The kind a file name stands for, the inverse of `fileNameOf`. */
function kindOfName(name: string): { readonly type: string; readonly action?: string } {
  const form = /^action-(midi|presentation)-([a-z_]+)\.json$/.exec(name);
  if (form !== null) return { type: form[1] ?? '', action: form[2] ?? '' };
  const plain = /^action-([a-z_]+)\.json$/.exec(name);
  if (plain === null) throw new Error(`${name} is not an action example name`);
  return { type: plain[1] ?? '' };
}

/** The example names of the action kinds a snapshot supports, ordinal order. */
function supportedNames(used: Snapshot): string[] {
  return tables(used).actions.filter((a) => a.supported).map(fileNameOf).sort(ordinal);
}

/** The file exists and its report has no finding and no review item. */
function expectClean(name: string, used: ValidationContext): ValidationResult['report'] {
  expect(fs.existsSync(path.join(EXAMPLES_DIR, name)), `${name} exists`).toBe(true);
  const { report } = validateDemo(bytesOf(name), used);
  const bar = { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems };
  expect(bar, renderReportText(report)).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
  return report;
}

describe('the Profundum examples (T016)', () => {
  it('the snapshot copy is the Phase 7 fixture, by hash', () => {
    expect(sha256Hex(fs.readFileSync(SNAPSHOT_FILE))).toBe(SNAPSHOT_SHA256);
  });

  it.each(PLAIN_NAMES)('SC-005 every Profundum example without presentation validates with 0 errors, 0 warnings, 0 review items: %s', (name) => {
    expectClean(name, context);
  });

  it.each([...EXPECTED_NAMES, ...TYPE_NAMES])('SC-012 every Profundum example validates 0 / 0 / 0 against the snapshot with a schema: %s', (name) => {
    const report = expectClean(name, schemaContext);
    expect(report.presentationSchema?.pluginId, 'the presentation schema was accepted').toBe('profundum');
  });

  it.each(MIDI_NAMES)('SC-013 against the snapshot without midi every movement asks for a new snapshot: %s', (name) => {
    expect(snapshot.midi).toBeUndefined();
    const kind = kindOfName(name);
    const movements = (docOf(name).segments ?? []).flatMap((s) => s.actions ?? []).filter((a) => a.action === kind.action);
    const { report } = validateDemo(bytesOf(name), context);
    expect(report.findings.map((f) => f.ruleId), renderReportText(report)).toEqual(movements.map(() => 'midi_control_unavailable'));
    for (const finding of report.findings) expect(finding.message).toContain('run `krate-demo metadata` again');
  });

  it.each([
    ['action-midi-aftertouch.json', 'value', 0],
    ['action-midi-control_change.json', 'value', 0],
    ['action-midi-mod_wheel.json', 'value', 0],
    ['action-midi-pitch_bend.json', 'value', 8192],
    ['action-midi-sustain_pedal.json', 'down', false],
  ] as const)('FR-045 %s holds a note, the movement and its return', (name, member, rest) => {
    const actions = (docOf(name).segments ?? []).flatMap((s) => s.actions ?? []);
    expect(actions.some((a) => a.type === 'midi' && (a.action === 'play_note' || a.action === 'play_chord'))).toBe(true);
    const movements = actions.filter((a) => a.action === kindOfName(name).action);
    expect(movements.length).toBeGreaterThanOrEqual(2);
    expect(movements[0]?.[member]).not.toBe(rest);
    expect(movements.at(-1)?.[member]).toBe(rest);
    if (name === 'action-midi-control_change.json') expect(movements.map((a) => a.controller)).toEqual(movements.map(() => 1));
  });

  it('SC-005 SC-012 SC-013 coverage: one file per supported kind of each snapshot, one per new demo type and a walkthrough with at least 2 segments', () => {
    const names = exampleNames();
    expect(names).toEqual([...EXPECTED_NAMES, ...TYPE_NAMES].sort(ordinal));
    for (const name of names) {
      expect(fs.statSync(path.join(EXAMPLES_DIR, name)).isFile(), `${name} is a regular file`).toBe(true);
    }

    const supported = supportedNames(snapshot);
    expect(supported).toHaveLength(9);
    expect(supported).toEqual(PLAIN_NAMES.filter((n) => n.startsWith('action-')));
    expect(supportedNames(schemaSnapshot)).toEqual(names.filter((n) => n.startsWith('action-')));

    for (const name of names.filter((n) => n.startsWith('action-'))) {
      const kind = kindOfName(name);
      const actions = (docOf(name).segments ?? []).flatMap((s) => s.actions ?? []);
      const holds = actions.some((a) => a.type === kind.type && (kind.action === undefined || a.action === kind.action));
      expect(holds, `${name} holds an action of its kind`).toBe(true);
    }

    for (const name of ['walkthrough.json', 'walkthrough-presentation.json']) {
      const walkthrough = docOf(name);
      expect(walkthrough.demoType, name).toBe('short_feature_walkthrough');
      expect((walkthrough.segments ?? []).length, name).toBeGreaterThanOrEqual(2);
    }
  });

  it('PD16 walkthrough.json is unchanged', () => {
    expect(sha256Hex(bytesOf('walkthrough.json'))).toBe(WALKTHROUGH_SHA256);
  });

  it('FR-033 walkthrough-presentation.json uses select_page, a popup, a tooltip and a highlight that is cleared', () => {
    const segments = docOf('walkthrough-presentation.json').segments ?? [];
    const actions = segments.flatMap((s) => s.actions ?? []);
    const typeOf = new Map(tables(schemaSnapshot).presentation.elements.map((e) => [e.id, e.type]));
    const elementTypes = (action: string): (string | undefined)[] =>
      actions.filter((a) => a.type === 'presentation' && a.action === action).map((a) => typeOf.get(String(a.elementId)));

    expect(actions.some((a) => a.type === 'select_page')).toBe(true);
    expect(elementTypes('open')).toContain('popup');
    expect(elementTypes('show_tooltip')).toContain('tooltip');
    const cleared = segments.some(({ actions: own = [] }) => own.some((a, i) => a.action === 'clear_highlight'
      && own.slice(0, i).some((b) => b.action === 'highlight' && b.elementId === a.elementId)));
    expect(cleared, 'a clear_highlight follows a highlight of the same element in its segment').toBe(true);
  });

  it.each([
    ['walkthrough.json', snapshot],
    ['walkthrough-presentation.json', schemaSnapshot],
  ] as const)('FR-033 every narration entry of %s has a reference', (name, used) => {
    const catalog = indexCatalog(used);
    const anchors = new Set(used.authoring.features.flatMap((f) => f.documentationSectionIds ?? []));
    const narration = docOf(name).narration ?? [];
    expect(narration.length).toBeGreaterThan(0);
    for (const entry of narration) {
      const refs = entry.references ?? [];
      expect(refs.length, `narration ${String(entry.id)} has references`).toBeGreaterThan(0);
      for (const ref of refs) {
        if (typeof ref.catalog === 'string') {
          expect(catalog.allIds.has(ref.catalog), `${String(entry.id)}: catalog ${ref.catalog}`).toBe(true);
        } else {
          expect(typeof ref.manual, `${String(entry.id)}: a reference is { catalog } or { manual }`).toBe('string');
          expect(anchors.has(String(ref.manual)), `${String(entry.id)}: manual ${String(ref.manual)}`).toBe(true);
        }
      }
    }
  });

  it('PD14 no file contains a CR byte', () => {
    const names = exampleNames();
    expect(names.length).toBeGreaterThan(0);
    for (const name of names) expect(bytesOf(name).includes(0x0d), `${name} holds a CR byte`).toBe(false);
  });
});
