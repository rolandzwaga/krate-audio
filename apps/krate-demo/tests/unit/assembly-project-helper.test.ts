// The assembly cases' project builder, tests/helpers/assembly-project.ts (specs/krate-demo-phase15/tasks.md T025; plan
// section 7.1): what it leaves on disk, judged by the project's own status and readers.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import { locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import type { CaptureRecord } from '../../src/capture/types.ts';
import { readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { loadNarrationProject } from '../../src/cli/narration-inputs.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { FitSegment } from '../../src/narration/index.ts';
import type { StatusLine } from '../../src/project/index.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-project-');

const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;
const DEFAULT_IDS = ['first', 'second', 'third'] as const;
const ONE = { segments: [{ id: 'one' }] } as const;

const sha256 = (data: string | Uint8Array): string => createHash('sha256').update(data).digest('hex');
const idOf = (l: StatusLine): string => (l.key === undefined ? l.kind : `${l.kind}:${l.key}`);

async function lines(project: AssemblyTestProject): Promise<readonly StatusLine[]> {
  return (await (await project.open()).pm.status()).lines;
}

/** `<kind>` or `<kind>:<key>` with its state, for every line that is neither `current` nor `not-recorded`. */
async function problems(project: AssemblyTestProject): Promise<Record<string, string>> {
  return Object.fromEntries((await lines(project))
    .filter((l) => l.state !== 'current' && l.state !== 'not-recorded').map((l) => [idOf(l), l.state]));
}

async function statesOf(project: AssemblyTestProject, id: string): Promise<readonly string[]> {
  return (await lines(project)).filter((l) => l.key === id).map((l) => l.state);
}

const file = (project: AssemblyTestProject, relative: string): string => path.join(project.dir, ...relative.split('/'));
const logText = (project: AssemblyTestProject, id: string): string =>
  fs.readFileSync(file(project, `execution/segments/${id}/execution-log.json`), 'utf8');
const logOf = (project: AssemblyTestProject, id: string): ExecutionLog => readExecutionLog(logText(project, id));

function captureOf(project: AssemblyTestProject, id: string): CaptureRecord {
  const { capture } = logOf(project, id);
  if (capture === null) throw new Error(`the log of ${id} has no capture record`);
  return capture;
}

async function wavOf(project: AssemblyTestProject, id: string): Promise<WavData> {
  const read = await readWav(file(project, `media/segments/${id}/plugin-audio.wav`));
  if (!read.ok) throw new Error(read.reason);
  return read.wav;
}

describe('the default project', () => {
  it('has everything an export needs, each artifact current', async () => {
    const project = await buildAssemblyProject(temp.path);
    const current = (await lines(project)).filter((l) => l.state === 'current').map(idOf);
    expect(current).toEqual(expect.arrayContaining(['demo-file', 'plugin-metadata', 'validation-report',
      ...DEFAULT_IDS.flatMap((id) => [`voice-audio:${id}_voice`, ...REPLAY_KINDS.map((k) => `${k}:${id}`)])]));
    expect(await problems(project)).toEqual({});

    const readiness = await createNarrationImporter().readiness(await loadNarrationProject(project.dir, project.env));
    expect(readiness.exportRefusals).toEqual([]);
    expect(readiness.previewAllowed).toBe(true);
  });

  it('has a lead-in, two holds and a gap, at times that round differently at 60 and at 30 fps', async () => {
    const project = await buildAssemblyProject(temp.path);
    const { items, durationMs } = await createNarrationImporter().fit(await project.open());
    const segments = items.filter((i): i is FitSegment => i.kind === 'segment');
    expect(segments.map((s) => s.segmentId)).toEqual([...DEFAULT_IDS]);
    expect(segments[0]?.startMs).toBe(500);
    const gapStarts = items.flatMap((i) => (i.kind === 'gap' ? [i.startMs] : []));
    expect(gapStarts).toHaveLength(1);

    const holds = segments.flatMap((s) => {
      let heldMs = 0;
      return s.holds.map((h) => {
        const from = s.startMs + h.atContentMs + heldMs;
        heldMs += h.holdMs;
        return [from, from + h.holdMs];
      });
    });
    expect(holds).toHaveLength(2);

    const times = [...segments.slice(1).map((s) => s.startMs), ...segments.map((s) => s.narration.endMs), ...holds.flat(),
      ...gapStarts, durationMs];
    expect(times).toContain(2016);
    expect(times.filter((ms) => ms % 100 === 0)).toEqual([]);
    expect(times.filter((ms) => Math.round((ms * 60) / 1000) === 2 * Math.round((ms * 30) / 1000))).toEqual([]);
  });

  it('has recordings of different sizes and latencies, each file named by its log', async () => {
    const project = await buildAssemblyProject(temp.path);
    const captures = DEFAULT_IDS.map((id) => captureOf(project, id));
    expect(new Set(captures.map((c) => JSON.stringify(c.configuration.videoSize))).size).toBe(3);
    expect(new Set(captures.map((c) => c.latency?.preRollOffsetMs)).size).toBe(3);

    const all = DEFAULT_IDS.flatMap((id) => {
      const { artifacts, capture } = logOf(project, id);
      const hashes = artifacts.map((a) => sha256(fs.readFileSync(file(project, a.path))));
      expect(artifacts.map((a) => a.sha256)).toEqual(hashes);
      expect([capture?.files.video?.sha256, capture?.files.wav?.sha256]).toEqual(hashes);
      return hashes;
    });
    expect(new Set(all).size).toBe(6);
  });
});

describe('the options', () => {
  it('a recording has the asked size, frame rate, audio format, content range and latency', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [
      { id: 'one', contentMs: 2000, markers: [{ marker: 'middle', atMs: 700 }], voice: { durationMs: 1200 },
        recording: { videoSize: { width: 1440, height: 900 }, frameRate: 30, sampleRate: 44_100, channels: 1,
          startSample: 66_150, preRollOffsetMs: -112.85 } },
      { id: 'two', contentMs: 1000, voice: { durationMs: 900 }, recording: { sampleRate: 96_000 } },
    ] });
    expect(await problems(project)).toEqual({});

    const one = captureOf(project, 'one');
    expect(one.configuration).toMatchObject({ videoSize: { width: 1440, height: 900 }, frameRate: 30 });
    expect(one.content).toEqual({ startSample: 66_150, endSample: 66_150 + 88_200 });
    expect(one.latency?.preRollOffsetMs).toBe(-112.85);
    // The content starts 1500 ms into the recording; the marker is 700 ms into the content.
    expect(one.markers).toHaveLength(1);
    expect(one.markers[0]).toMatchObject({ marker: 'middle', sample: 66_150 + 30_870, frameIndex: 63 });
    expect(one.markers[0]?.videoMs).toBeCloseTo(2200 - 112.85, 6);

    // A tenth of a second goes on after the content.
    const facts = { sampleRate: 44_100, channels: 1, frames: 66_150 + 88_200 + 4410 };
    expect(one.audio).toMatchObject(facts);
    const wav = await wavOf(project, 'one');
    expect(wav).toMatchObject(facts);
    expect(Math.max(...wav.samples.subarray(66_150, 66_150 + 4410))).toBeGreaterThan(0.1);

    expect(await wavOf(project, 'two')).toMatchObject({ sampleRate: 96_000, channels: 2, frames: 96_000 + 96_000 + 9600 });
    const { items } = await createNarrationImporter().fit(await project.open());
    expect(items).toMatchObject([{ segmentId: 'one', contentMs: 2000 }, { segmentId: 'two', contentMs: 1000 }]);
  });

  it('the log\'s `actions[].sample` counts at the recording\'s own rate, its other samples are as before', async () => {
    const actionsAt = async (sampleRate: number): Promise<ExecutionLog['actions']> => {
      const project = await buildAssemblyProject(path.join(temp.path, String(sampleRate)), { segments: [{ id: 'one',
        contentMs: 2000, markers: [{ marker: 'middle', atMs: 1000 }], voice: { durationMs: 1200 }, recording: { sampleRate } }] });
      expect(await problems(project)).toEqual({});
      return logOf(project, 'one').actions;
    };
    // A wait, the marker at 1000 ms, and a wait that starts there too.
    const at44100 = await actionsAt(44_100);
    const at48000 = await actionsAt(48_000);
    expect(at44100.map((a) => a.sample)).toEqual([0, 44_100, 44_100]);
    expect(at48000.map((a) => a.sample)).toEqual([0, 48_000, 48_000]);
    expect(at44100.map((a, i) => ({ ...a, sample: at48000[i]?.sample }))).toEqual(at48000);
  });

  it('the settings file: absent, given at the start, or written later as a value or as text', async () => {
    const plain = await buildAssemblyProject(path.join(temp.path, 'plain'), ONE);
    expect(fs.existsSync(file(plain, 'render-configuration.json'))).toBe(false);

    const project = await buildAssemblyProject(path.join(temp.path, 'with'), { ...ONE, settings: { schemaVersion: 1 } });
    const settings = file(project, 'render-configuration.json');
    expect(JSON.parse(fs.readFileSync(settings, 'utf8'))).toEqual({ schemaVersion: 1 });
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 0 });
    expect(JSON.parse(fs.readFileSync(settings, 'utf8'))).toEqual({ schemaVersion: 1, openingTitleMs: 0 });
    project.writeSettings('{ no json');
    expect(fs.readFileSync(settings, 'utf8')).toBe('{ no json');
  });

  it('buildAssemblyProject takes a snapshot', async () => {
    const readFixture = (name: string): Snapshot => readSnapshot(path.join(DEMO_FILES_DIR, name, 'plugin-metadata.json'));
    const written = (project: AssemblyTestProject): Snapshot => readSnapshot(file(project, 'metadata/plugin-metadata.json'));

    const snapshot = readFixture('fixture-reference');
    const project = await buildAssemblyProject(path.join(temp.path, 'given'), { ...ONE, snapshot });
    const elements = written(project).presentation?.schema.elements;
    expect(elements?.map((e) => e.id)).toContain('main.controls_tab');
    expect(elements).toEqual(snapshot.presentation?.schema.elements);
    const current = (await lines(project)).filter((l) => l.state === 'current').map(idOf);
    expect(current).toEqual(expect.arrayContaining(['demo-file', 'plugin-build', 'plugin-metadata', 'validation-report',
      'voice-audio:one_voice', ...REPLAY_KINDS.map((k) => `${k}:one`)]));
    expect(await problems(project)).toEqual({});

    // Without the option: the Profundum snapshot as before, only its `build` replaced.
    const plain = await buildAssemblyProject(path.join(temp.path, 'plain'), ONE);
    expect(written(plain)).toEqual({ ...readFixture('profundum'), build: plain.snapshot.build });
  });

  it('a segment without a recording, recorded later', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two', recording: false }] });
    expect(await statesOf(project, 'two')).toEqual(['not-recorded', 'not-recorded', 'not-recorded']);
    await project.recordSegment('two', { videoSize: { width: 640, height: 480 } });
    expect(await statesOf(project, 'two')).toEqual(['current', 'current', 'current']);
    expect(captureOf(project, 'two').configuration.videoSize).toEqual({ width: 640, height: 480 });
    expect((await wavOf(project, 'two')).channels).toBe(2);
  });
});

describe('changing a built project', () => {
  it('editSnapshot: only on disk, or recorded; after another validation everything is current', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const setVendor = (vendor: string, record: boolean): Promise<void> =>
      project.editSnapshot((s) => ({ ...s, plugin: { ...s.plugin, vendor } }), { record });
    await setVendor('On Disk', false);
    expect(await problems(project)).toMatchObject({ 'plugin-metadata': 'modified' });
    await setVendor('Recorded', true);
    expect(await problems(project)).toEqual({ 'validation-report': 'stale' });
    await expect(loadNarrationProject(project.dir, project.env)).rejects.toThrow('krate-demo validate');
    await project.editDemo((demo) => demo);
    expect(await problems(project)).toEqual({});
    expect(fs.readFileSync(project.paths.snapshot, 'utf8')).toContain('"vendor":"Recorded"');
  });

  it('replaceRecording: changed by one byte, deleted, or another recording that is recorded', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two' }] });
    const video = file(project, 'media/segments/one/screen-recording.mkv');
    const before = fs.readFileSync(video);
    await project.replaceRecording('one', 'video', 'changed');
    await project.replaceRecording('two', 'audio', 'deleted');
    const after = fs.readFileSync(video);
    expect(after).toHaveLength(before.length);
    expect([...after].filter((byte, i) => byte !== before[i])).toHaveLength(1);
    expect(await problems(project)).toEqual({ 'screen-recording:one': 'modified', 'plugin-audio:two': 'missing' });

    await project.recordSegment('two');
    await project.replaceRecording('one', 'video', 'recorded');
    await project.replaceRecording('two', 'audio', 'recorded');
    expect(await problems(project)).toEqual({});
    expect(logOf(project, 'one').artifacts.find((a) => a.kind === 'screen-recording')?.sha256)
      .toBe(sha256(fs.readFileSync(video)));
    expect((await wavOf(project, 'two')).sampleRate).toBe(48_000);
  });

  it('writeLogVersion and dropFromLog: a recorded log of another version, or without a member', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: ['a', 'b', 'c', 'd'].map((id) => ({ id })) });
    await project.writeLogVersion('a', 'log', 2);
    await project.writeLogVersion('b', 'capture', 2);
    await project.dropFromLog('c', 'content');
    await project.dropFromLog('d', 'latency');
    expect(await problems(project)).toEqual({});
    expect(JSON.parse(logText(project, 'a'))).toMatchObject({ schemaVersion: 2, capture: { schemaVersion: 1 } });
    expect(JSON.parse(logText(project, 'b'))).toMatchObject({ schemaVersion: 1, capture: { schemaVersion: 2 } });
    // The reader accepts both of these logs.
    expect(captureOf(project, 'c').content).toBeNull();
    expect(captureOf(project, 'd').latency).toBeNull();

    await project.writeLogVersion('d', 'log', 3, { record: false });
    expect(await problems(project)).toEqual({ 'execution-log:d': 'modified' });
  });

  it('recordAssembled: the last four artifacts are current, and the assembly holds the default settings', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    await project.recordAssembled();
    expect((await lines(project)).filter((l) => l.state !== 'current')).toEqual([]);
    const { settings } = JSON.parse(fs.readFileSync(file(project, 'render/assembly.json'), 'utf8')) as Assembly;
    const { name, vendor } = project.snapshot.plugin;
    expect(settings).toEqual({ ...DEFAULT_RENDER_SETTINGS, closingLines: [name, vendor] });
  });
});

describe('running a command on it', () => {
  it('toolsEnv finds two empty tools and is otherwise the environment of the project', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const tools = locateTools(project.toolsEnv, fs.existsSync);
    if ('missing' in tools) throw new Error(tools.missing);
    const dir = path.join(temp.path, 'tools');
    expect(tools).toEqual({ ffmpeg: path.join(dir, 'ffmpeg.exe'), ffprobe: path.join(dir, 'ffprobe.exe') });
    expect([tools.ffmpeg, tools.ffprobe].map((tool) => fs.statSync(tool).size)).toEqual([0, 0]);
    expect(project.toolsEnv).toEqual({ ...project.env, KRATE_DEMO_FFMPEG: dir });
  });

  it('io keeps what a command prints, and takes other members', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const io = project.io();
    io.stdout('a');
    io.stderr('x');
    io.stdout('b');
    expect([io.out(), io.err()]).toEqual(['ab', 'x']);
    expect(io.env).toBe(project.toolsEnv);
    expect(project.io({ env: project.env }).env).toBe(project.env);
    expect(project.io().out()).toBe('');
  });

  it('deps gives a compositor over the fake, and the other seams as they are given', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    expect(Object.keys(project.deps(fakeFfmpeg()))).toEqual(['createCompositor']);
    const deps = project.deps(fakeFfmpeg(), { fs: nodeRenderFs, locate: locateTools });
    expect(deps.createCompositor?.().component).toBe('assembly');
    expect(deps.fs).toBe(nodeRenderFs);
    expect(deps.locate).toBe(locateTools);
  });

  it('snapshotOfFiles: the full form sees a changed date, the contents only changed files', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const full = project.snapshotOfFiles('full');
    const contents = project.snapshotOfFiles('contents');
    expect(contents.map((e) => e.path)).toContain('media/segments/one/plugin-audio.wav');
    expect(project.snapshotOfFiles('full')).toEqual(full);

    fs.utimesSync(file(project, 'execution'), new Date(0), new Date(0));
    expect(project.snapshotOfFiles('contents')).toEqual(contents);
    expect(project.snapshotOfFiles('full')).not.toEqual(full);

    fs.appendFileSync(project.paths.demo, ' ');
    expect(project.snapshotOfFiles('contents')).not.toEqual(contents);
  });
});
