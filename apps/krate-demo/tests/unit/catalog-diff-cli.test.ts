// `krate-demo catalog-diff` (specs/krate-demo-phase22/plan.md section 3.6; tasks.md T051; spec FR-020, FR-021, FR-023 to
// FR-027; SC-012, SC-013, SC-015). The snapshots are the example snapshot with its presentation documents and an edited
// copy of it with a higher version, written to a temporary folder; the command runs in process through `runCli`. The
// uses themselves are changed-uses.test.ts's; here the verdicts, the printed lines and the exit codes are checked.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { exampleSnapshot, oneSegmentFile, presentationContext } from '../helpers/demo-files.ts';
import { runtimeImportGraph } from '../helpers/import-graph.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

type Mutable<T> = T extends object ? { -readonly [K in keyof T]: Mutable<T[K]> } : T;
type Edit = (snapshot: Mutable<Snapshot>) => void;
type Json = Readonly<Record<string, unknown>>;

const OLD_VERSION = '1.2.0.0';
const NEW_VERSION = '1.3.0.0';
const SAW = 2 / 3;
const WAIT: Json = { type: 'wait', durationMs: 3000 };
const CUTOFF_LINE = 'parameter changed: filter.cutoff: default 0.5 -> 0.6';
const CUTOFF_NOTE = 'note: the default of filter.cutoff changed; every segment starts from the default state, also one that does not name it';
const VERSION_LINE = `plugin version: ${OLD_VERSION} -> ${NEW_VERSION}`;

const temp = useTempDir('krate-demo-p22-catalog-diff-');

function found<T>(value: T | undefined): T {
  if (value === undefined) throw new Error('the example snapshot has no such entry');
  return value;
}

/** The example snapshot with its presentation documents and one covering relation, then `edit`. */
function snapshotOf(version: string, edit: Edit = () => undefined): Snapshot {
  const documents = presentationContext();
  const snapshot = structuredClone({
    ...exampleSnapshot(),
    presentation: { schema: documents.presentationSchema, capabilities: documents.presentationCapabilities },
  }) as Mutable<Snapshot>;
  snapshot.plugin.version = version;
  snapshot.authoring.plugin.version = version;
  snapshot.build.pluginVersion = version;
  snapshot.authoring.coveredElements = [{ panelId: 'env.envelope_panel', elementIds: ['osc.wave_popup'] }];
  edit(snapshot);
  return snapshot;
}

function write(name: string, content: unknown): string {
  const file = path.join(temp.path, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' ? content : `${JSON.stringify(content, null, 2)}\n`);
  return name;
}

/** Writes `old.json` and `new.json`; the new one is `edit` of the old one. */
function writeSnapshots(edit: Edit, newVersion = NEW_VERSION): void {
  write('old.json', snapshotOf(OLD_VERSION));
  write('new.json', snapshotOf(newVersion, edit));
}

/** A demo file of one segment, `intro`, whose first action is `action`. */
const doing = (action: Json, top: Json = {}): Json => oneSegmentFile([action, WAIT], { top });
const entering = (entry: Json): Json => oneSegmentFile([WAIT], { segment: { entry } });
const setCutoff: Json = { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.25 };
const setWave = (value: number): Json => ({ type: 'set_parameter', parameterId: 'osc.wave', value });

interface Result { readonly code: ExitCode; readonly out: readonly string[]; readonly err: string }

async function diff(...args: readonly string[]): Promise<Result> {
  let out = '';
  let err = '';
  const code = await runCli(['catalog-diff', ...args], {
    cwd: temp.path, env: {}, stdout: (t) => { out += t; }, stderr: (t) => { err += t; },
  });
  return { code, out: out.split('\n').slice(0, -1), err };
}

/** `old.json` against `new.json` with every named demo file. */
const judge = (...demos: readonly string[]): Promise<Result> =>
  diff('old.json', 'new.json', ...demos.flatMap((demo) => ['--demo', demo]));

/** The verdict line of a demo file and the indented lines under it. */
function blockOf(out: readonly string[], file: string): readonly string[] {
  const start = out.findIndex((line) => line.startsWith(`${file}: `));
  if (start < 0) return [];
  const rest = out.slice(start + 1);
  const end = rest.findIndex((line) => !line.startsWith('  '));
  return [found(out[start]), ...(end < 0 ? rest : rest.slice(0, end))];
}

const cutoffDefault: Edit = (s) => {
  found(s.authoring.parameters.find((p) => p.id === 'filter.cutoff')).defaultNormalizedValue = 0.6;
};
const waveValue = (s: Mutable<Snapshot>, name: string): Mutable<{ name: string; normalizedValue: number }> =>
  found(s.authoring.parameters.find((p) => p.id === 'osc.wave')?.values?.find((v) => v.name === name));

/** Five demo files, of which `a.json` and `d.json` name the filter cutoff. */
function writeFive(): readonly string[] {
  return [
    write('a.json', doing(setCutoff)),
    write('b.json', doing(setWave(SAW))),
    write('c.json', oneSegmentFile([WAIT])),
    write('d.json', entering({ parameters: [{ parameterId: 'osc.wave', value: 0 }, { parameterId: 'filter.cutoff', value: 0.1 }] })),
    write('e.json', doing({ type: 'midi', action: 'play_pattern', patternId: 'pattern.low_pulse' })),
  ];
}
const A_USE = `  segment intro at /segments/0/actions/0/parameterId: ${CUTOFF_LINE}`;
const D_USE = `  segment intro at /segments/0/entry/parameters/1/parameterId: ${CUTOFF_LINE}`;

describe('SC-012 one changed default', () => {
  it('five files, two uses, one note, segments and pointers, exit 1', async () => {
    writeSnapshots(cutoffDefault);
    const files = writeFive();
    expect(await judge(...files)).toEqual({
      code: 1,
      err: '',
      out: [
        VERSION_LINE, CUTOFF_LINE, CUTOFF_NOTE,
        'a.json: uses changes', A_USE,
        'b.json: valid',
        'c.json: valid',
        'd.json: uses changes', D_USE,
        'e.json: valid',
      ],
    });
  });

  it('a file with the new pluginVersion is valid; exit 0 when every file is', async () => {
    writeSnapshots(cutoffDefault);
    writeFive();
    write('a.json', doing(setCutoff, { pluginVersion: NEW_VERSION }));
    const both = await judge('a.json', 'd.json');
    expect(both.out.slice(3)).toEqual(['a.json: valid', 'd.json: uses changes', D_USE]);
    expect(both.code).toBe(1);
    expect((await judge('a.json', 'b.json')).code).toBe(0);
  });

  it('with equal versions it stays uses changes, and its line says why', async () => {
    writeSnapshots(cutoffDefault, OLD_VERSION);
    writeFive();
    const { code, out } = await judge('a.json', 'b.json');
    expect(code).toBe(1);
    expect(out).toEqual([
      CUTOFF_LINE, CUTOFF_NOTE,
      `a.json: uses changes; both snapshots have version ${OLD_VERSION}, so pluginVersion cannot confirm this build`, A_USE,
      'b.json: valid',
    ]);
  });

  it('a changed description fails no file', async () => {
    writeSnapshots((s) => { found(s.authoring.parameters.find((p) => p.id === 'filter.cutoff')).description = 'New text.'; });
    const { code, out } = await judge(...writeFive());
    expect(code).toBe(0);
    const verdicts = out.filter((line) => /^[a-e]\.json: /.test(line));
    expect(verdicts).toEqual(['a.json: valid', 'b.json: valid', 'c.json: valid', 'd.json: valid', 'e.json: valid']);
    expect(blockOf(out, 'a.json')).toContain('  to read: segment intro at /segments/0/actions/0/parameterId: ' +
      'parameter changed: filter.cutoff: description "The filter\'s cutoff frequency." -> "New text."');
  });
});

describe('SC-012 the verdict of every other kind of change', () => {
  const playEvents: Json = { type: 'midi', action: 'play_events', events: [
    { timeMs: 0, type: 'noteOn', note: 60, velocity: 100 }, { timeMs: 5, type: 'pitchBend', value: 9000 },
    { timeMs: 500, type: 'noteOff', note: 60 }] };
  const bend: Json = { type: 'midi', action: 'pitch_bend', value: 9000 };
  const pattern: Json = { type: 'midi', action: 'play_pattern', patternId: 'pattern.low_pulse' };
  const sawRenamed: Edit = (s) => { waveValue(s, 'Saw').name = 'Ramp'; };
  const presetHash: Edit = (s) => {
    found(s.adapter.presets.find((p) => p.presetId === 'preset.bass.round')).sha256 = 'b'.repeat(64);
  };
  const patterns = (s: Mutable<Snapshot>): readonly Mutable<Snapshot['patterns'][number]>[] =>
    [...s.patterns, ...s.authoring.patterns].filter((p) => p.id === 'pattern.low_pulse');
  const controllerDefault = (type: string, value: number): Edit => (s) => {
    found(s.midi?.controllers.find((c) => c.type === type)).default = value;
  };
  const at = (pointer: string, line: string): string => `  segment intro at /segments/0/${pointer}: ${line}`;

  const rows: readonly (readonly [string, Edit, Json, string, readonly string[]])[] = [
    ['a value renamed, same number', sawRenamed, doing(setWave(SAW)), 'uses changes',
      [at('actions/0/value', 'value renamed: osc.wave: "Saw" -> "Ramp"')]],
    ['two values with exchanged numbers', (s) => {
      waveValue(s, 'Triangle').normalizedValue = SAW;
      waveValue(s, 'Saw').normalizedValue = 1 / 3;
    }, entering({ parameters: [{ parameterId: 'osc.wave', value: SAW }] }), 'uses changes',
      [at('entry/parameters/0/value', 'value changed: osc.wave: "Saw" 0.6666666666666666 -> 0.3333333333333333')]],
    ['another value of the same parameter renamed', sawRenamed, doing(setWave(1)), 'valid', []],
    ['a plugin preset with another file hash, load_preset', presetHash, doing({ type: 'load_preset', presetId: 'preset.bass.round' }),
      'uses changes', [at('actions/0/presetId', `preset changed: preset.bass.round: file hash ${'9d'.repeat(32)} -> ${'b'.repeat(64)}`)]],
    ['the same, entry', presetHash, entering({ presetId: 'preset.bass.round' }), 'uses changes',
      [at('entry/presetId', `preset changed: preset.bass.round: file hash ${'9d'.repeat(32)} -> ${'b'.repeat(64)}`)]],
    ['a pattern with other events', (s) => { for (const p of patterns(s)) p.durationMs = 1100; }, doing(pattern), 'uses changes',
      [at('actions/0/patternId', 'pattern changed: pattern.low_pulse: events')]],
    ['a pattern with other texts only', (s) => { for (const p of patterns(s)) p.description = 'Other text.'; }, doing(pattern),
      'valid', ['  to read: segment intro at /segments/0/actions/0/patternId: pattern changed: pattern.low_pulse: texts']],
    ['an element with another label', (s) => {
      found(s.presentation?.schema.elements.find((e) => e.id === 'env.envelope_panel')).label = 'Shape';
    }, doing({ type: 'presentation', action: 'highlight', elementId: 'env.envelope_panel' }), 'uses changes',
      [at('actions/0/elementId', 'element renamed: env.envelope_panel: label "Envelope" -> "Shape"')]],
    ["another controller's default, and every target number", (s) => {
      controllerDefault('channelPressure', 5)(s);
      for (const c of s.midi?.controllers ?? []) c.target += 10;
    }, doing(bend), 'valid', []],
    ['a covered relation changed (R7)', (s) => {
      s.authoring.coveredElements = [{ panelId: 'env.envelope_panel', elementIds: ['filter.cutoff_control'] }];
    }, doing({ type: 'presentation', action: 'expand', elementId: 'env.envelope_panel' }), 'valid', []],
  ];
  it.each(rows)('%s', async (_, edit, file, verdict, uses) => {
    writeSnapshots(edit);
    write('demo.json', file);
    const { code, out, err } = await judge('demo.json');
    expect(err).toBe('');
    expect(out.length, 'the planted change is in the list').toBeGreaterThan(2);
    expect(blockOf(out, 'demo.json')).toEqual([`demo.json: ${verdict}`, ...uses]);
    expect(code).toBe(verdict === 'valid' ? 0 : 1);
  });

  it.each([
    ['pitch_bend', bend, '/segments/0/actions/0'],
    ['an event of play_events', playEvents, '/segments/0/actions/0/events/1'],
  ])('a controller with another default: %s', async (_, action, pointer) => {
    writeSnapshots(controllerDefault('pitchBend', 0));
    write('demo.json', doing(action));
    const { code, out } = await judge('demo.json');
    const [verdict, ...uses] = blockOf(out, 'demo.json');
    expect(verdict).toBe('demo.json: uses changes');
    expect(uses).toHaveLength(1);
    expect(uses[0]?.startsWith(`  segment intro at ${pointer}: midi changed: controllers `)).toBe(true);
    expect(code).toBe(1);
  });

  it('a value moved, whose old number is no step any more: invalid, and the use is listed too', async () => {
    writeSnapshots((s) => { waveValue(s, 'Saw').normalizedValue = 0.75; });
    write('demo.json', doing(setWave(SAW)));
    const { code, out } = await judge('demo.json');
    const block = blockOf(out, 'demo.json');
    expect(block).toHaveLength(3);
    expect(block[0]).toBe('demo.json: invalid');
    expect(block[1]).toMatch(/^ {2}not_a_step_value at \/segments\/0\/actions\/0\/value: /);
    expect(block[2]).toBe(at('actions/0/value', 'value changed: osc.wave: "Saw" 0.6666666666666666 -> 0.75'));
    expect(code).toBe(1);
  });
});

describe('SC-013 a removed parameter', () => {
  it('both files are invalid with unknown_parameter, by name, and their uses are listed', async () => {
    writeSnapshots((s) => {
      s.authoring.parameters = s.authoring.parameters.filter((p) => p.id !== 'filter.cutoff');
      s.adapter.parameters = s.adapter.parameters.filter((p) => p.semanticId !== 'filter.cutoff');
    });
    const { code, out } = await judge(...writeFive());
    const removed = 'parameter removed: filter.cutoff';
    expect(out).toContain(removed);
    for (const [file, pointer] of [
      ['a.json', '/segments/0/actions/0/parameterId'], ['d.json', '/segments/0/entry/parameters/1/parameterId'],
    ] as const) {
      const block = blockOf(out, file);
      expect(block[0]).toBe(`${file}: invalid`);
      const finding = block.find((line) => line.startsWith(`  unknown_parameter at ${pointer}: `));
      expect(finding).toContain('filter.cutoff');
      expect(block.at(-1)).toBe(`  segment intro at ${pointer}: ${removed}`);
    }
    expect(code).toBe(1);
  });
});

describe('FR-027 what is compared and what is refused', () => {
  it('old snapshot newer than new: a warning on standard error, compared as given, exit 0 without a demo file', async () => {
    write('old.json', snapshotOf(NEW_VERSION, cutoffDefault));
    write('new.json', snapshotOf(OLD_VERSION));
    const { code, out, err } = await judge();
    expect(code).toBe(0);
    expect(err).toBe('krate-demo catalog-diff: warning: old.json has the higher version (1.3.0.0, new.json has 1.2.0.0); ' +
      'compared as given\n');
    expect(out).toEqual([
      'plugin version: 1.3.0.0 -> 1.2.0.0', 'parameter changed: filter.cutoff: default 0.6 -> 0.5', CUTOFF_NOTE]);
  });

  it('no difference prints no change', async () => {
    writeSnapshots(() => undefined, OLD_VERSION);
    expect(await judge()).toEqual({ code: 0, out: ['no change'], err: '' });
  });

  it('refused snapshots: exit 1 with the file and the reason, nothing compared', async () => {
    writeSnapshots(cutoffDefault);
    write('demo.json', doing(setCutoff));
    write('text.json', 'not JSON');
    write('version2.json', { ...snapshotOf(OLD_VERSION), schemaVersion: 2 });
    write('broken.json', { ...snapshotOf(OLD_VERSION), plugin: 1 });
    write('other.json', snapshotOf(NEW_VERSION, (s) => {
      s.plugin.id = 'other_synth';
      s.authoring.plugin.id = 'other_synth';
    }));
    const cases: readonly (readonly [string, RegExp])[] = [
      ['text.json', /: not JSON\n$/],
      ['version2.json', /: version 2, this build reads 1\n$/],
      ['broken.json', /: schema-invalid \(\d+ issues; first: type at \/plugin\)\n$/],
      ['missing.json', /: could not be read: ENOENT/],
    ];
    for (const [file, reason] of cases) {
      for (const args of [[file, 'new.json'], ['old.json', file]]) {
        const { code, out, err } = await diff(...args, '--demo', 'demo.json');
        expect([args, code, out]).toEqual([args, 1, []]);
        expect(err.startsWith(`krate-demo catalog-diff: ${file}: `)).toBe(true);
        expect(err).toMatch(reason);
      }
    }
    expect(await diff('old.json', 'other.json')).toEqual({
      code: 1, out: [], err: 'krate-demo catalog-diff: other.json: is of the plugin other_synth, but old.json is of example_synth\n',
    });
  });

  it('a demo file that is missing or no JSON: its reason, exit 1, and the next file is still judged', async () => {
    writeSnapshots(cutoffDefault);
    write('text.json', '{ "schemaVersion": ');
    write('shape.json', { ...doing(setCutoff), segments: 'none' });
    write('b.json', doing(setWave(SAW)));
    const { code, out, err } = await judge('missing.json', 'text.json', 'shape.json', 'b.json');
    expect(code).toBe(1);
    expect(err).toMatch(/^krate-demo catalog-diff: missing\.json: could not be judged: ENOENT.*\n$/);
    expect(blockOf(out, 'missing.json')).toEqual([]);
    const noUses = '  uses of changed entries not listed: the file does not have the form of a demo file';
    const text = blockOf(out, 'text.json');
    expect(text[0]).toBe('text.json: invalid');
    expect(text[1]).toMatch(/^ {2}not_json at \(root\): ./);
    expect(text.at(-1)).toBe(noUses);
    const shape = blockOf(out, 'shape.json');
    expect(shape[0]).toBe('shape.json: invalid');
    expect(shape[1]).toMatch(/^ {2}schema_violation at \/segments: ./);
    expect(shape.at(-1)).toBe(noUses);
    expect(out.at(-1)).toBe('b.json: valid');
  });

  it.each([
    ['one file', ['old.json'], 'missing <new snapshot>'],
    ['three files', ['old.json', 'new.json', 'c'], "unexpected argument 'c'"],
    ['an unknown option', ['old.json', 'new.json', '--bogus'], "unknown option '--bogus'"],
    ['--demo without a value', ['old.json', 'new.json', '--demo'], "option '--demo' needs a value"],
  ])('usage: %s', async (_, args, problem) => {
    expect(await diff(...args)).toEqual({
      code: 2, out: [],
      err: `krate-demo catalog-diff: ${problem}\n` +
        'Usage: krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...\n',
    });
  });
});

describe('FR-023 the run configuration beside a demo file', () => {
  const capture = { videoSize: { width: 1280, height: 720 } };

  it('is used as validate uses it, for the file beside it only', async () => {
    writeSnapshots(cutoffDefault);
    write('one/demo.json', doing(setWave(SAW)));
    write('two/demo.json', doing(setWave(SAW)));
    write('one/run-configuration.json', {
      schemaVersion: 1, process: { ...DEFAULT_RUN_CONFIGURATION, sampleRate: 50000 }, capture,
    });
    const { code, out } = await judge('one/demo.json', 'two/demo.json');
    expect(code).toBe(1);
    const block = blockOf(out, 'one/demo.json');
    expect(block[0]).toBe('one/demo.json: invalid');
    expect(block[1]).toMatch(/^ {2}run_configuration_unsupported at \/pluginId: /);
    expect(out.at(-1)).toBe('two/demo.json: valid');
  });

  it('a broken one is the reason that the file cannot be judged; the next file is judged', async () => {
    writeSnapshots(cutoffDefault);
    write('one/demo.json', doing(setWave(SAW)));
    write('one/run-configuration.json', { schemaVersion: 2 });
    write('two/demo.json', doing(setWave(SAW)));
    const { code, out, err } = await judge('one/demo.json', 'two/demo.json');
    expect(code).toBe(1);
    expect(err).toMatch(/^krate-demo catalog-diff: one\/demo\.json: .*run-configuration\.json: \/schemaVersion: /);
    expect(out.at(-1)).toBe('two/demo.json: valid');
  });
});

describe('SC-015 only reads', () => {
  it('no folder of an input changes', async () => {
    write('before/plugin-metadata.json', snapshotOf(OLD_VERSION));
    write('after/plugin-metadata.json', snapshotOf(NEW_VERSION, cutoffDefault));
    write('project/demo.json', doing(setCutoff));
    write('project/run-configuration.json', {
      schemaVersion: 1, process: DEFAULT_RUN_CONFIGURATION, capture: { videoSize: { width: 1280, height: 720 } },
    });
    write('broken/demo.json', 'not JSON');
    const before = listTree(temp.path);
    const { code, out } = await diff('before/plugin-metadata.json', 'after/plugin-metadata.json',
      '--demo', 'project/demo.json', '--demo', 'broken/demo.json');
    expect(code).toBe(1);
    expect(out).toContain('project/demo.json: uses changes');
    expect(listTree(temp.path)).toEqual(before);
  });

  it('reaches no module that starts a process', () => {
    const graph = runtimeImportGraph('src/cli/catalog-diff.ts');
    expect(graph).toContain('src/validator/gate.ts');
    const starting = ['src/assembly/ffmpeg.ts', 'src/capture/seams.ts', 'src/host/launcher.ts', 'src/narration/decode.ts'];
    expect(starting.filter((file) => graph.has(file))).toEqual([]);
  });
});
