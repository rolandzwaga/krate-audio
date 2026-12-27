// The demo files of lane W25 (specs/krate-demo-phase25/plan.md section 10.2; tasks.md T076; spec SC-018): both validate
// against the committed snapshot without a finding, and each has the content the lane's checks need, so a file that proves
// nothing is found before the desktop is used.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { beforeAll, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledSegment } from '../../src/engine/compile.ts';
import { readRunConfiguration } from '../../src/engine/run-configuration.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json');

/** What this test reads of lane-w25.mjs. */
interface Lane {
  readonly PROJECTS: { readonly fiveActions: string; readonly abort: string };
  readonly RUN_CONFIGURATION: string;
  readonly abortSignalPath: (demo: DemoFile) => string | null;
}
type Name = keyof Lane['PROJECTS'];
const NAMES: readonly Name[] = ['fiveActions', 'abort'];

const snapshot = readSnapshot(SNAPSHOT_FILE);

let lane: Lane;
beforeAll(async () => {
  const file = path.join(REPO_ROOT, 'specs', 'krate-demo-phase25', 'evidence', 'lane-w25.mjs');
  lane = (await import(pathToFileURL(file).href)) as Lane;
});

const demoPath = (name: Name): string => path.join(REPO_ROOT, lane.PROJECTS[name]);
const demoOf = (name: Name): DemoFile => JSON.parse(fs.readFileSync(demoPath(name), 'utf8')) as DemoFile;

async function validate(name: Name): Promise<ValidationResult> {
  const read = await readRunConfiguration(path.dirname(path.join(REPO_ROOT, lane.RUN_CONFIGURATION)));
  if (!read.ok) throw new Error(`${read.path}: ${read.message}`);
  return validateDemo(new Uint8Array(fs.readFileSync(demoPath(name))), {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: read.configuration.process,
    ...(snapshot.presentation === undefined ? {} : {
      presentationSchema: snapshot.presentation.schema, presentationCapabilities: snapshot.presentation.capabilities,
    }),
  });
}

/** The one segment of the file, compiled as the lane runs it. */
async function compiled(name: Name): Promise<CompiledSegment> {
  const { validated } = await validate(name);
  if (validated === undefined) throw new Error(`${name}: not valid`);
  const { sampleRate, blockSize } = validated.runConfiguration;
  const { segments } = await compile(validated, { demoFilePath: demoPath(name), sampleRate, blockSize });
  const [segment] = segments;
  if (segment === undefined || segments.length !== 1) throw new Error(`${name}: ${String(segments.length)} segments, required is 1`);
  return segment;
}

/** The controller movements of a segment: `pitchBend`, `controlChange 64`, each with its time and value. */
const movements = (s: CompiledSegment): readonly { readonly what: string; readonly atMs: number; readonly value: number }[] =>
  s.midi.flatMap((m) => (m.kind !== 'control' ? []
    : [{ what: m.controller === undefined ? m.type : `${m.type} ${String(m.controller)}`, atMs: m.atMs, value: m.value }]));

describe('T076 the demo files of lane W25', () => {
  it.each(NAMES)('%s: validates without an error, a warning or a review item', async (name) => {
    const { report, validated } = await validate(name);
    expect(report.findings).toEqual([]);
    expect(validated).toBeDefined();
  });

  it('fiveActions: uses each of the five supported actions', () => {
    const used = demoOf('fiveActions').segments.flatMap((s) => s.actions).flatMap((a) => (a.type === 'midi' ? [a.action] : []));
    expect(new Set(used.filter((a) => !a.startsWith('play_'))))
      .toEqual(new Set(['pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch', 'control_change']));
  });

  it('fiveActions: moves every controller of the snapshot away from its default and back', async () => {
    const { controllers } = (await compiled('fiveActions')).dry;
    const entries = snapshot.midi?.controllers ?? [];
    expect(entries).toHaveLength(4);
    for (const entry of entries) {
      const values = controllers.flatMap((c) => (c.kind === entry.type && 'value' in c
        && ('controller' in c ? c.controller : undefined) === entry.controller ? [c.value] : []));
      expect(values.some((v) => v !== entry.default), entry.name).toBe(true);
      expect(values.at(-1), entry.name).toBe(entry.default);
    }
  });

  it('abort: pedal and wheel at 1000 ms, a note-off at 1500 ms, a set at 2000 ms, both returned at 6000 ms', async () => {
    const segment = await compiled('abort');
    const moved = movements(segment);
    const at = (atMs: number): readonly string[] => moved.filter((m) => m.atMs === atMs).map((m) => m.what).sort();
    expect(moved).toHaveLength(4);
    for (const atMs of [1000, 6000]) expect(at(atMs)).toEqual(['controlChange 1', 'controlChange 64']);
    expect(moved.filter((m) => m.value === 0).map((m) => m.atMs)).toEqual([6000, 6000]);

    const offs = segment.midi.map((m) => (m.kind === 'note' ? m.atMs + m.durationMs : null)).filter((ms) => ms !== null);
    expect(offs).toEqual([1500]);
    expect(segment.transitions.map((t) => [t.kind, 'atMs' in t ? t.atMs : null])).toEqual([['immediate', 2000]]);
  });

  it('abort: the action whose start is the abort signal is the one at 2000 ms', async () => {
    const [set] = (await compiled('abort')).transitions;
    expect(set?.path).toBeDefined();
    expect(lane.abortSignalPath(demoOf('abort'))).toBe(set?.path);
  });
});
