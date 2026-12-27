// The neutral example tree and the authoring test helper (specs/krate-demo-phase8/tasks.md T015; plan PD7 last bullet,
// tasks.md correction 7): the sixteen example files written for the example snapshot, each at the 0 / 0 / 0 bar, and the
// helper every later exporter case uses to copy the tree and to build the example `BuildPackInput`. The fixture
// plugin's tree (specs/krate-demo-phase12/tasks.md T060): its names and kinds; authoring-presentation.test.ts
// validates its files.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { AUTHORING_EXAMPLES_DIR, examplePackInput, writeExampleTree } from '../helpers/authoring-fixtures.ts';
import { exampleContext, examplePluginBuild, exampleSnapshot, exampleSnapshotSha256 } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const NAMES = [
  'walkthrough.json',
  'action-set_parameter.json',
  'action-sweep_parameter.json',
  'action-wait.json',
  'action-midi-play_note.json',
  'action-midi-play_chord.json',
  'action-midi-play_events.json',
  'action-midi-play_pattern.json',
  'action-midi-pitch_bend.json',
  'action-midi-mod_wheel.json',
  'action-midi-sustain_pedal.json',
  'action-midi-aftertouch.json',
  'action-midi-control_change.json',
  'action-midi-program_change.json',
  'action-load_preset.json',
  'action-capture_marker.json',
] as const;

const sorted = (names: readonly string[]): string[] => [...names].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));

const FIXTURE_ROOT = fileURLToPath(new URL('../fixtures/authoring/examples/', import.meta.url));
const TREE = path.join(FIXTURE_ROOT, 'example_synth');

const bytesOf = (file: string): Uint8Array => new Uint8Array(fs.readFileSync(file));
const jsonOf = (file: string): Record<string, unknown> =>
  JSON.parse(fs.readFileSync(file, 'utf8')) as Record<string, unknown>;

/** A copy of a parsed demo file without its top-level `pluginVersion`. */
function withoutPluginVersion(doc: Record<string, unknown>): Record<string, unknown> {
  const copy = { ...doc };
  delete copy.pluginVersion;
  return copy;
}

/** Every action of every segment of a parsed demo file. */
function actionsOf(doc: Record<string, unknown>): Record<string, unknown>[] {
  const segments = Array.isArray(doc.segments) ? (doc.segments as unknown[]) : [];
  return segments.flatMap((segment) => {
    const actions = (segment as { actions?: unknown }).actions;
    return Array.isArray(actions) ? (actions as Record<string, unknown>[]) : [];
  });
}

describe('the neutral example tree', () => {
  it('the tree holds exactly the sixteen names', () => {
    const entries = fs.readdirSync(TREE, { withFileTypes: true });
    expect(sorted(entries.map((e) => e.name))).toEqual(sorted(NAMES));
    for (const entry of entries) expect(entry.isFile(), `${entry.name} is a regular file`).toBe(true);
  });

  it.each(NAMES)('every file validates 0 / 0 / 0 against the example snapshot: %s', (name) => {
    const { report } = validateDemo(bytesOf(path.join(TREE, name)), exampleContext());
    expect(
      { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems },
      renderReportText(report),
    ).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
  });

  it('each action-* file holds an action of its kind', () => {
    for (const name of NAMES) {
      const actions = actionsOf(jsonOf(path.join(TREE, name)));
      const midi = /^action-midi-([a-z_]+)\.json$/.exec(name);
      const plain = /^action-([a-z_]+)\.json$/.exec(name);
      if (midi !== null) {
        expect(actions.some((a) => a.type === 'midi' && a.action === midi[1]), name).toBe(true);
      } else if (plain !== null) {
        expect(actions.some((a) => a.type === plain[1]), name).toBe(true);
      }
    }
    const walkthrough = jsonOf(path.join(TREE, 'walkthrough.json'));
    expect(walkthrough.demoType).toBe('short_feature_walkthrough');
    expect(Array.isArray(walkthrough.segments) && walkthrough.segments.length >= 2).toBe(true);
  });

  it('no file contains a CR byte', () => {
    for (const name of NAMES) expect(bytesOf(path.join(TREE, name)).includes(0x0d), name).toBe(false);
  });
});

describe("the fixture plugin's example tree", () => {
  const FIXTURE_TREE = path.join(FIXTURE_ROOT, 'fixture');
  const files = fs.readdirSync(FIXTURE_TREE, { withFileTypes: true });

  it('holds the sixteen names of the neutral tree, the thirteen presentation kinds and a walkthrough that uses them', () => {
    for (const entry of files) expect(entry.isFile(), `${entry.name} is a regular file`).toBe(true);
    expect(sorted(files.map((e) => e.name))).toEqual(sorted([
      ...NAMES,
      'action-select_page.json',
      ...['select', 'open', 'close', 'expand', 'collapse', 'highlight', 'clear_highlight', 'show_tooltip', 'hide_tooltip',
        'scroll_to', 'clear_all_highlights', 'reset_presentation_state'].map((a) => `action-presentation-${a}.json`),
      'walkthrough-presentation.json',
    ]));
  });

  it('each action-* file holds an action of its kind, and every file names the fixture plugin', () => {
    for (const { name } of files) {
      const doc = jsonOf(path.join(FIXTURE_TREE, name));
      expect([doc.pluginId, doc.pluginVersion], name).toEqual(['fixture', '0.1.0']);
      const kind = /^action-(?:(midi|presentation)-)?([a-z_]+)\.json$/.exec(name);
      if (kind === null) continue;
      const holds = actionsOf(doc).some((a) =>
        kind[1] === undefined ? a.type === kind[2] : a.type === kind[1] && a.action === kind[2]);
      expect(holds, name).toBe(true);
    }
  });

  it('both walkthroughs have at least two segments, and one of them uses presentation actions', () => {
    for (const [name, uses] of [['walkthrough.json', false], ['walkthrough-presentation.json', true]] as const) {
      const doc = jsonOf(path.join(FIXTURE_TREE, name));
      expect(doc.demoType, name).toBe('short_feature_walkthrough');
      expect(Array.isArray(doc.segments) && doc.segments.length >= 2, name).toBe(true);
      expect(actionsOf(doc).some((a) => a.type === 'presentation' || a.type === 'select_page'), name).toBe(uses);
    }
  });

  it('no file contains a CR byte', () => {
    for (const { name } of files) expect(bytesOf(path.join(FIXTURE_TREE, name)).includes(0x0d), name).toBe(false);
  });
});

describe('the helper', () => {
  const temp = useTempDir('krate-demo-p8-');

  it('AUTHORING_EXAMPLES_DIR is the fixture root', () => {
    expect(path.resolve(AUTHORING_EXAMPLES_DIR)).toBe(path.resolve(FIXTURE_ROOT));
  });

  it('writeExampleTree(dest) returns <dest>/example_synth whose files equal the fixture bytes', () => {
    const out = writeExampleTree(temp.path);
    expect(out).toBe(path.join(temp.path, 'example_synth'));
    expect(sorted(fs.readdirSync(out))).toEqual(sorted(NAMES));
    for (const name of NAMES) expect(bytesOf(path.join(out, name)), name).toEqual(bytesOf(path.join(TREE, name)));
  });

  it('{ pluginVersion } changes only each file\'s top-level pluginVersion and re-serialises', () => {
    const out = writeExampleTree(temp.path, { pluginVersion: '9.9.9.9' });
    expect(sorted(fs.readdirSync(out))).toEqual(sorted(NAMES));
    for (const name of NAMES) {
      const written = jsonOf(path.join(out, name));
      const original = jsonOf(path.join(TREE, name));
      expect(written.pluginVersion, name).toBe('9.9.9.9');
      expect(withoutPluginVersion(written), name).toEqual(withoutPluginVersion(original));
      expect(fs.readFileSync(path.join(out, name), 'utf8'), name).toBe(`${JSON.stringify(written, null, 2)}\n`);
    }
  });

  it('{ omit } leaves a file out', () => {
    const out = writeExampleTree(temp.path, { omit: ['action-wait.json'] });
    expect(sorted(fs.readdirSync(out))).toEqual(sorted(NAMES.filter((n) => n !== 'action-wait.json')));
  });

  it('{ add } adds a file with the given bytes', () => {
    const out = writeExampleTree(temp.path, {
      add: { 'action-foo.json': '{}', 'action-bar.json': new Uint8Array([0x5b, 0x5d]) },
    });
    expect(sorted(fs.readdirSync(out))).toEqual(sorted([...NAMES, 'action-foo.json', 'action-bar.json']));
    expect(fs.readFileSync(path.join(out, 'action-foo.json'), 'utf8')).toBe('{}');
    expect(fs.readFileSync(path.join(out, 'action-bar.json'), 'utf8')).toBe('[]');
  });

  it('{ pluginId } writes under <dest>/<pluginId>', () => {
    const out = writeExampleTree(temp.path, { pluginId: 'other' });
    expect(out).toBe(path.join(temp.path, 'other'));
    expect(sorted(fs.readdirSync(out))).toEqual(sorted(NAMES));
    expect(fs.existsSync(path.join(temp.path, 'example_synth'))).toBe(false);
  });

  it('examplePackInput() is the example snapshot, its hash and build, version 0.1.0 and the fixture root', () => {
    const input = examplePackInput();
    expect(input.snapshot).toEqual(exampleSnapshot());
    expect(input.snapshotSha256).toBe(exampleSnapshotSha256());
    expect(input.pluginBuild).toEqual(examplePluginBuild());
    expect(input.krateDemoVersion).toBe('0.1.0');
    expect(input.examplesRoot).toBe(AUTHORING_EXAMPLES_DIR);
  });

  it('examplePackInput(overrides) replaces the members it is given', () => {
    const pluginBuild = { pluginVersion: '1.3.0.0', bundleSha256: 'ab'.repeat(32) };
    const input = examplePackInput({ krateDemoVersion: '2.0.0', examplesRoot: temp.path, pluginBuild });
    expect(input.krateDemoVersion).toBe('2.0.0');
    expect(input.examplesRoot).toBe(temp.path);
    expect(input.pluginBuild).toEqual(pluginBuild);
    expect(input.snapshot).toEqual(exampleSnapshot());
    expect(input.snapshotSha256).toBe(exampleSnapshotSha256());
  });
});
