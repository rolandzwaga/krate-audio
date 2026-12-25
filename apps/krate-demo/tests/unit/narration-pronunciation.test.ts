// The pronunciation list end to end (specs/krate-demo-phase14/tasks.md T045; spec FR-004, FR-039, FR-040, SC-014): the
// real `metadata`, `validate`, `export-pack` and `narration-script` commands on one project of the fixture plugin, from
// an unsorted list in its sidecar to the four outputs. The host is the in-memory fake; everything is written below the
// test's temp directory, except `metadata`'s own work directory, which is removed after each run.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { exportPackCommand } from '../../src/cli/export-pack.ts';
import { metadataCommand } from '../../src/cli/metadata.ts';
import { narrationScriptCommand } from '../../src/cli/narration-script.ts';
import type { CliIo } from '../../src/cli/run.ts';
import { systemClock } from '../../src/host/clock.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { PronunciationEntry, Sidecar } from '../../src/metadata/types.ts';
import { oneSegmentFile } from '../helpers/demo-files.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fixtureDump, fixtureSidecar, minimalSnapshot, presetBytes, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-pronunciation-');

const ADSR = { term: 'ADSR', sayAs: 'ay dee ess are' };
const LFO = { term: 'LFO', sayAs: 'el eff oh' };
const BYPASS = { term: 'bypass', sayAs: 'by-pass' };
const CUTOFF = { term: 'cutoff', sayAs: 'cut-off' };

/** As a person wrote it: in no order. */
const UNSORTED: readonly PronunciationEntry[] = [CUTOFF, LFO, BYPASS, ADSR];
/** FR-039's order: ordinal, so the upper-case terms come first (a dictionary order would put LFO last). */
const ORDINAL: readonly PronunciationEntry[] = [ADSR, LFO, BYPASS, CUTOFF];

const SEGMENTS: readonly NarrationSegmentOptions[] = ['first', 'second', 'third'].map((id) => ({ id, recording: false }));
const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;

/** The base snapshot is replaced by the first `metadata` run; it has the fixture plugin's identity and version. */
const buildProject = (): Promise<NarrationTestProject> =>
  buildNarrationProject(temp.path, SEGMENTS, { snapshot: minimalSnapshot() });

/** Runs `command` with the temp root as its cwd and expects exit 0. */
async function succeed(project: NarrationTestProject, command: (io: CliIo) => Promise<number>): Promise<void> {
  let stdout = '';
  let stderr = '';
  const code = await command({
    cwd: temp.path,
    env: project.env,
    stdout: (t) => {
      stdout += t;
    },
    stderr: (t) => {
      stderr += t;
    },
  });
  const workDir = /^work directory: (.+)$/m.exec(`${stdout}${stderr}`)?.[1];
  if (workDir !== undefined) fs.rmSync(workDir, { recursive: true, force: true });
  expect(code, stdout + stderr).toBe(0);
}

/** `krate-demo metadata` with the fixture's sidecar carrying `pronunciation`, then `validate`. */
async function runMetadata(project: NarrationTestProject, pronunciation: readonly PronunciationEntry[],
  gainTitle = 'Gain'): Promise<void> {
  const { classId, version, name, vendor, category } = minimalSnapshot().plugin;
  const base = fixtureSidecar();
  const sidecar: Sidecar = {
    ...base,
    presetRoot: 'presets',
    parameters: base.parameters.map((p) => (p.vstId === 0 ? { ...p, title: gainTitle } : p)),
    presets: [{ id: 'preset.init', file: 'Init.vstpreset', description: 'The default sound.' }],
    pronunciation,
  };
  const sidecarPath = path.join(temp.path, 'plugin', 'metadata.json');
  writeJsonFile(sidecarPath, sidecar);
  fs.mkdirSync(path.join(temp.path, 'plugin', 'presets'), { recursive: true });
  fs.writeFileSync(path.join(temp.path, 'plugin', 'presets', 'Init.vstpreset'), presetBytes(classId));

  const dump = fixtureDump().map((e) => (e.id === 0 ? { ...e, title: gainTitle } : e));
  const { launcher } = fakeLauncher(() => {
    const core = new FakeHostCore({ dump });
    core.on('plugin.load', (_params, id) => {
      core.reply(id, {
        classInfo: { name, vendor, version, sdkVersion: 'VST 3.8.0', category, classId,
          controllerClassId: 'ABCDEF0123456789ABCDEF0123456789' },
        parameterCount: dump.length,
        tailSamples: '0',
        latencySamples: 0,
        buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
        setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
      });
    });
    return core;
  });
  await succeed(project, (io) => metadataCommand(
    [project.dir, '--host', project.hostExe, '--sidecar', sidecarPath], io, { launcher, clock: systemClock }));
  await project.editDemo((demo) => demo);
}

/** The examples `export-pack` asks for: one file per action kind the plugin supports, and a walkthrough. */
function writeExamples(root: string): void {
  const wait = { type: 'wait', durationMs: 4000 };
  const note = { type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 1000 };
  const gain = { type: 'set_parameter', parameterId: 'output.gain', value: 0.8, rampDurationMs: 500 };
  const reference = [{ catalog: 'feature.output' }];
  const demo = (actions: readonly unknown[]): Record<string, unknown> => oneSegmentFile(actions, {
    segment: { documentationReferences: reference },
    narration: { references: reference, estimatedDurationMs: 2000 },
    top: { pluginId: 'fixture', pluginVersion: minimalSnapshot().plugin.version },
  });
  const walkthrough = demo([note, gain, wait]);
  const second = <T>(list: unknown, change: Partial<Record<string, unknown>>): T[] =>
    (list as T[]).flatMap((item) => [item, { ...item, ...change }]);

  const examples: Record<string, unknown> = {
    'action-capture_marker.json': demo([note, { type: 'capture_marker', marker: 'note_start' }, wait]),
    'action-load_preset.json': demo([{ type: 'load_preset', presetId: 'preset.init' }, { type: 'wait', durationMs: 500 },
      note, wait]),
    'action-midi-play_chord.json': demo([{ type: 'midi', action: 'play_chord', notes: [48, 55], velocity: 100,
      durationMs: 1000 }, wait]),
    'action-midi-play_events.json': demo([{ type: 'midi', action: 'play_events', events: [
      { type: 'noteOn', timeMs: 0, note: 48, velocity: 100 }, { type: 'noteOff', timeMs: 800, note: 48 }] }, wait]),
    'action-midi-play_note.json': demo([note, wait]),
    'action-midi-play_pattern.json': demo([{ type: 'midi', action: 'play_pattern', patternId: 'pattern.single_low_note' },
      { type: 'wait', durationMs: 8000 }]),
    'action-set_parameter.json': demo([note, gain, wait]),
    'action-sweep_parameter.json': demo([{ ...note, durationMs: 2000 }, { type: 'sweep_parameter',
      parameterId: 'output.gain', from: 0.5, to: 0.8, durationMs: 1000, halfCycles: 2 }, wait]),
    'action-wait.json': demo([note, wait]),
    'walkthrough.json': {
      ...walkthrough,
      demoType: 'short_feature_walkthrough',
      targetDurationMs: 8000,
      segments: second(walkthrough.segments, { id: 'outro', startTimeMs: 4000, narrationSegmentId: 'outro_voice' }),
      narration: second(walkthrough.narration, { id: 'outro_voice', demoSegmentId: 'outro' }),
    },
  };
  for (const [name, value] of Object.entries(examples)) writeJsonFile(path.join(root, 'fixture', name), value);
}

const listIn = (file: string): unknown =>
  (JSON.parse(fs.readFileSync(file, 'utf8')) as { readonly pronunciation?: unknown }).pronunciation;

/** The state of every replay artifact, `<kind>:<segment>`. */
async function recordingStates(project: NarrationTestProject): Promise<Record<string, string>> {
  const { lines } = await (await project.open()).pm.status();
  return Object.fromEntries(lines.filter((l) => REPLAY_KINDS.some((k) => k === l.kind))
    .map((l) => [`${l.kind}:${l.key ?? ''}`, l.state]));
}

const everyRecording = (state: string): Record<string, string> =>
  Object.fromEntries(SEGMENTS.flatMap(({ id }) => REPLAY_KINDS.map((kind) => [`${kind}:${id}`, state])));

describe('SC-014 the pronunciation list end to end', () => {
  it('same entries, one order, four outputs', async () => {
    const project = await buildProject();
    await runMetadata(project, UNSORTED);
    expect(listIn(path.join(temp.path, 'plugin', 'metadata.json'))).toEqual(UNSORTED);

    const examplesRoot = path.join(temp.path, 'examples');
    writeExamples(examplesRoot);
    await succeed(project, (io) => exportPackCommand(['project', '--out', 'pack'], io, { examplesRoot }));
    await succeed(project, (io) => narrationScriptCommand(['project', '--out', 'script'], io));

    expect(readSnapshot(project.paths.snapshot).authoring.pronunciation).toEqual(ORDINAL);
    expect(listIn(path.join(temp.path, 'pack', 'fixture-authoring-pack', 'catalog.json'))).toEqual(ORDINAL);
    expect(listIn(path.join(temp.path, 'script', 'narration-script.json'))).toEqual(ORDINAL);
    expect(fs.readFileSync(path.join(temp.path, 'script', 'narration-script.txt'), 'utf8')).toContain(
      '\n\nPronunciation:\nADSR -> ay dee ess are\nLFO -> el eff oh\nbypass -> by-pass\ncutoff -> cut-off\n\n[1] ');
  });

  it('recordings stay current', async () => {
    const project = await buildProject();
    await runMetadata(project, UNSORTED);
    for (const { id } of SEGMENTS) await project.recordSegment(id);
    expect(await recordingStates(project)).toEqual(everyRecording('current'));

    // One term removed, one changed, one added.
    const changed = [LFO, { ...BYPASS, sayAs: 'bye-pass' }, ADSR, { term: 'Gain', sayAs: 'gayn' }];
    await runMetadata(project, changed);
    expect(readSnapshot(project.paths.snapshot).authoring.pronunciation).toEqual(
      [ADSR, { term: 'Gain', sayAs: 'gayn' }, LFO, { ...BYPASS, sayAs: 'bye-pass' }]);
    expect(await recordingStates(project)).toEqual(everyRecording('current'));

    // The same command does make them stale when the replay map changes, so `current` above says something.
    await runMetadata(project, changed, 'Output Gain');
    expect(await recordingStates(project)).toEqual(everyRecording('stale'));
  });
});
