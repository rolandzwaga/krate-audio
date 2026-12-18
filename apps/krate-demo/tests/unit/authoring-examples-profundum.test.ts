// The Profundum examples (specs/krate-demo-phase8/tasks.md T016, correction 4; spec FR-031, FR-033, SC-005; plan PD7,
// PD14): every file under `authoring/examples/profundum/` validates 0 / 0 / 0 against the Phase 7 byte copy of the
// lane-P6 snapshot, the directory holds one file per supported action kind and a walkthrough, and every narration
// entry of the walkthrough carries references that resolve against the snapshot.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { tables } from '../../src/validator/tables.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const EXAMPLES_DIR = fileURLToPath(new URL('../../authoring/examples/profundum/', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json');
const SNAPSHOT_SHA256 = 'd76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8';

const EXPECTED_NAMES = [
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

const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

const snapshot = readSnapshot(SNAPSHOT_FILE);

function context(): ValidationContext {
  return {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: DEFAULT_RUN_CONFIGURATION,
  };
}

/** The directory's entry names, ordinal order; none when it does not exist (the red run). */
function exampleNames(): string[] {
  if (!fs.existsSync(EXAMPLES_DIR)) return [];
  return fs.readdirSync(EXAMPLES_DIR).sort(ordinal);
}

function bytesOf(name: string): Uint8Array {
  return new Uint8Array(fs.readFileSync(path.join(EXAMPLES_DIR, name)));
}

interface Action { readonly type?: unknown; readonly action?: unknown }
interface Reference { readonly catalog?: unknown; readonly manual?: unknown }
interface Doc {
  readonly demoType?: unknown;
  readonly segments?: readonly { readonly actions?: readonly Action[] }[];
  readonly narration?: readonly { readonly id?: unknown; readonly references?: readonly Reference[] }[];
}

function docOf(name: string): Doc {
  return JSON.parse(new TextDecoder().decode(bytesOf(name))) as Doc;
}

/** `action-<type>.json`, or `action-midi-<action>.json` for a MIDI form (FR-031). */
function fileNameOf(kind: { readonly type: string; readonly action?: string }): string {
  return kind.type === 'midi' ? `action-midi-${String(kind.action)}.json` : `action-${kind.type}.json`;
}

/** The kind a file name stands for, the inverse of `fileNameOf`. */
function kindOfName(name: string): { readonly type: string; readonly action?: string } {
  const midi = /^action-midi-([a-z_]+)\.json$/.exec(name);
  if (midi !== null) return { type: 'midi', action: midi[1] ?? '' };
  const plain = /^action-([a-z_]+)\.json$/.exec(name);
  if (plain === null) throw new Error(`${name} is not an action example name`);
  return { type: plain[1] ?? '' };
}

describe('the Profundum examples (T016)', () => {
  it('the snapshot copy is the Phase 7 fixture, by hash', () => {
    expect(sha256Hex(fs.readFileSync(SNAPSHOT_FILE))).toBe(SNAPSHOT_SHA256);
  });

  it.each(EXPECTED_NAMES)('SC-005 every Profundum example validates with 0 errors, 0 warnings, 0 review items: %s', (name) => {
    expect(fs.existsSync(path.join(EXAMPLES_DIR, name)), `${name} exists`).toBe(true);
    const { report } = validateDemo(bytesOf(name), context());
    const bar = { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems };
    expect(bar, renderReportText(report)).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
  });

  it('SC-005 coverage: one file per supported kind (9) and a walkthrough with at least 2 segments', () => {
    const names = exampleNames();
    expect(names).toEqual(EXPECTED_NAMES);
    for (const name of names) {
      expect(fs.statSync(path.join(EXAMPLES_DIR, name)).isFile(), `${name} is a regular file`).toBe(true);
    }

    const supported = tables(snapshot).actions.filter((a) => a.supported).map(fileNameOf).sort(ordinal);
    expect(supported).toHaveLength(9);
    expect(supported).toEqual(names.filter((n) => n.startsWith('action-')));

    for (const name of names.filter((n) => n.startsWith('action-'))) {
      const kind = kindOfName(name);
      const actions = (docOf(name).segments ?? []).flatMap((s) => s.actions ?? []);
      const holds = actions.some((a) => a.type === kind.type && (kind.action === undefined || a.action === kind.action));
      expect(holds, `${name} holds an action of its kind`).toBe(true);
    }

    const walkthrough = docOf('walkthrough.json');
    expect(walkthrough.demoType).toBe('short_feature_walkthrough');
    expect((walkthrough.segments ?? []).length).toBeGreaterThanOrEqual(2);
  });

  it('FR-033 every narration entry of the walkthrough has a reference', () => {
    const catalog = indexCatalog(snapshot);
    const anchors = new Set(snapshot.authoring.features.flatMap((f) => f.documentationSectionIds ?? []));
    const narration = docOf('walkthrough.json').narration ?? [];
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
