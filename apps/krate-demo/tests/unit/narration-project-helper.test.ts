// The narration tests' project builder, tests/helpers/narration-project.ts (specs/krate-demo-phase14/plan.md section 7.1;
// tasks.md T035): what each per-segment option leaves on disk, judged by the project's own status and readers.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';
import { describe, expect, it } from 'vitest';

import { readWav } from '../../src/capture/wav.ts';
import { loadNarrationProject } from '../../src/cli/narration-inputs.ts';
import { readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import type { VoiceAssetRecord } from '../../src/narration/voice-asset.ts';
import type { StatusLine } from '../../src/project/index.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-project-');

const VOICE_SCHEMA = JSON.parse(fs.readFileSync(
  new URL('../../contracts/narration/voice-asset.schema.json', import.meta.url), 'utf8')) as AnySchemaObject;
const isVoiceRecord = new Ajv2020({ strict: true }).compile(VOICE_SCHEMA);

const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;

const sha256 = (data: string | Uint8Array): string => createHash('sha256').update(data).digest('hex');

async function lines(project: NarrationTestProject): Promise<readonly StatusLine[]> {
  return (await (await project.open()).pm.status()).lines;
}

/** `<kind>` or `<kind>:<key>` with its state, for every line that is not `current`. */
async function notCurrent(project: NarrationTestProject): Promise<Record<string, string>> {
  return Object.fromEntries((await lines(project)).filter((l) => l.state !== 'current')
    .map((l) => [l.key === undefined ? l.kind : `${l.kind}:${l.key}`, l.state]));
}

function file(project: NarrationTestProject, relative: string): string {
  return path.join(project.dir, ...relative.split('/'));
}

function logOf(project: NarrationTestProject, id: string): ExecutionLog {
  return readExecutionLog(fs.readFileSync(file(project, `execution/segments/${id}/execution-log.json`), 'utf8'));
}

function voiceRecord(project: NarrationTestProject, id: string): VoiceAssetRecord {
  const value: unknown = JSON.parse(fs.readFileSync(file(project, `voice/${id}_voice.json`), 'utf8'));
  expect(isVoiceRecord(value), JSON.stringify(isVoiceRecord.errors)).toBe(true);
  return value as VoiceAssetRecord;
}

function voiceBytes(project: NarrationTestProject, id: string): Uint8Array {
  return fs.readFileSync(file(project, `voice/${id}_voice.wav`));
}

function content(log: ExecutionLog): { readonly startSample: number; readonly endSample: number } {
  if (log.capture?.content == null) throw new Error('the log has no content range');
  return log.capture.content;
}

/** Each marker of the capture record with its time in the content, in ms. */
function markerTimes(log: ExecutionLog): readonly (readonly [string, number])[] {
  const { startSample } = content(log);
  return (log.capture?.markers ?? []).map((m) => [m.marker, (m.sample - startSample) / 48] as const);
}

describe('the default project', () => {
  it('three segments, a current valid report, three current voices and three current recordings', async () => {
    const project = await buildNarrationProject(temp.path);
    const { demo } = await project.open();
    expect(demo.segments.map((s) => s.id)).toEqual(['first', 'second', 'third']);

    const status = await lines(project);
    expect(status.filter((l) => l.state !== 'current')).toEqual([]);
    const ids = status.map((l) => (l.key === undefined ? l.kind : `${l.kind}:${l.key}`));
    expect(ids).toEqual(expect.arrayContaining(['demo-file', 'validation-report',
      ...['first', 'second', 'third'].flatMap((id) => [`voice-audio:${id}_voice`, ...REPLAY_KINDS.map((k) => `${k}:${id}`)])]));

    // The application's own check: the report is current and valid, and bound to these bytes.
    const inputs = await loadNarrationProject(project.dir, project.env);
    expect(inputs.demo).toEqual(demo);
  });

  it('each log reads, names the project and has a narrationTiming; each hash in it is a file on disk', async () => {
    const project = await buildNarrationProject(temp.path);
    const demoSha256 = sha256(fs.readFileSync(file(project, 'demo.json')));
    for (const [index, id] of ['first', 'second', 'third'].entries()) {
      const log = logOf(project, id);
      expect(log.segment).toEqual({ id, index, path: `/segments/${String(index)}` });
      expect(log.demoSha256).toBe(demoSha256);
      expect(log.runConfigurationSha256).toBe(sha256(fs.readFileSync(file(project, 'run-configuration.json'))));
      expect(log.artifacts.map((a) => a.sha256)).toEqual(log.artifacts.map((a) => sha256(fs.readFileSync(file(project, a.path)))));
      expect(content(log).endSample - content(log).startSample).toBe(5000 * 48);
      expect(log.narrationTiming).toEqual({ narrationSegmentId: `${id}_voice`, voiceState: 'missing', source: 'file',
        reason: 'no_current_voice', holdPoints: [{ actionIndex: null, marker: null }], holds: [] });
    }
  });

  it('each voice is a readable WAV of its length, and its record names it and the text', async () => {
    const project = await buildNarrationProject(temp.path);
    const { demo } = await project.open();
    for (const { demoSegmentId, id, text } of demo.narration) {
      const record = voiceRecord(project, demoSegmentId);
      expect(record.narrationSegmentId).toBe(id);
      expect(record.wav).toEqual({ sha256: sha256(voiceBytes(project, demoSegmentId)), frames: 4000 * 48, channels: 1,
        sampleRate: 48000, durationMs: 4000 });
      expect(record.textSha256).toBe(sha256(text));
      const read = await readWav(file(project, `voice/${id}.wav`));
      if (!read.ok) throw new Error(read.reason);
      expect([read.wav.frames, read.wav.channels, read.wav.sampleRate]).toEqual([4000 * 48, 1, 48000]);
      expect(Math.abs(read.wav.samples[0] ?? 0)).toBeGreaterThan(0.001);
    }
  });

  it('everything lies below the given root', async () => {
    const project = await buildNarrationProject(temp.path);
    expect(path.relative(temp.path, project.dir)).toBe('project');
  });
});

describe('the segment options', () => {
  it('without narrationTiming, and without a recording', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one', recording: { narrationTiming: false } }, { id: 'two', recording: false }, { id: 'three' },
    ]);
    expect(Object.hasOwn(logOf(project, 'one'), 'narrationTiming')).toBe(false);
    expect(logOf(project, 'three').narrationTiming).toBeDefined();
    expect(await notCurrent(project)).toEqual(Object.fromEntries(REPLAY_KINDS.map((k) => [`${k}:two`, 'not-recorded'])));
    expect(fs.existsSync(file(project, 'execution/segments/two'))).toBe(false);
  });

  it('a missing, a stale and an unusable voice', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one', voice: { state: 'missing' } }, { id: 'two', voice: { state: 'stale' } },
      { id: 'three', voice: { state: 'unusable' } }, { id: 'four' },
    ]);
    // The recordings stay current: a narration text is no input of theirs.
    expect(await notCurrent(project)).toEqual({ 'voice-audio:one_voice': 'not-recorded',
      'voice-audio:two_voice': 'stale', 'voice-audio:three_voice': 'modified' });
    expect(fs.existsSync(file(project, 'voice/one_voice.wav'))).toBe(false);

    const { demo } = await project.open();
    const stale = voiceRecord(project, 'two');
    expect(stale.wav.sha256).toBe(sha256(voiceBytes(project, 'two')));
    expect(stale.textSha256).not.toBe(sha256(demo.narration[1]?.text ?? ''));
    expect(voiceRecord(project, 'three').wav.sha256).not.toBe(sha256(voiceBytes(project, 'three')));
  });

  it('start times, content lengths, markers and hold points', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one', contentMs: 4000, markers: [{ marker: 'middle', atMs: 1500 }] },
      { id: 'two', startTimeMs: 9000, actions: [{ type: 'wait', durationMs: 1000 },
        { type: 'capture_marker', marker: 'early' }, { type: 'wait', durationMs: 2000 }] },
      { id: 'three', markers: [{ marker: 'mine', atMs: 2000 }],
        recording: { contentMs: 5000.5, holdPoints: [{ actionIndex: null, marker: null }] } },
    ]);
    const { demo } = await project.open();
    expect(demo.segments.map((s) => s.startTimeMs)).toEqual([0, 9000, 12000]);

    const one = logOf(project, 'one');
    expect(markerTimes(one)).toEqual([['middle', 1500]]);
    expect(content(one).endSample - content(one).startSample).toBe(4000 * 48);
    expect(one.narrationTiming?.holdPoints).toEqual([{ actionIndex: 1, marker: 'middle' }, { actionIndex: null, marker: null }]);

    expect(markerTimes(logOf(project, 'two'))).toEqual([['early', 1000]]);

    const three = logOf(project, 'three');
    expect(content(three).endSample - content(three).startSample).toBe(5000.5 * 48);
    expect(three.narrationTiming?.holdPoints).toEqual([{ actionIndex: null, marker: null }]);
  });

  it('live holds: a voice timing, later markers and a longer content', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one', markers: [{ marker: 'a', atMs: 1000 }, { marker: 'b', atMs: 3000 }], voice: { durationMs: 6200 },
        recording: { holds: [{ actionIndex: 1, holdMs: 700 }, { actionIndex: null, holdMs: 800 }] } },
    ]);
    const log = logOf(project, 'one');
    // The hold at `a` comes after `a` and before `b`.
    expect(markerTimes(log)).toEqual([['a', 1000], ['b', 3700]]);
    expect(content(log).endSample - content(log).startSample).toBe(6500 * 48);
    expect(log.narrationTiming).toMatchObject({ source: 'voice', voiceState: 'current', voiceDurationMs: 6200,
      voiceSha256: sha256(voiceBytes(project, 'one')), holds: [{ actionIndex: 1, holdMs: 700 }, { actionIndex: null, holdMs: 800 }] });
  });

  it('a stereo voice', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'one', voice: { channels: 2, durationMs: 1500 } }]);
    expect(voiceRecord(project, 'one').wav).toMatchObject({ channels: 2, frames: 1500 * 48, durationMs: 1500 });
    const read = await readWav(file(project, 'voice/one_voice.wav'));
    if (!read.ok) throw new Error(read.reason);
    expect(read.wav.samples[0]).not.toBe(read.wav.samples[1]);
  });

  it('five segments, the last one ending at 600000 ms', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one' }, { id: 'two' }, { id: 'three' }, { id: 'four' }, { id: 'five', startTimeMs: 595_000 },
    ]);
    expect(await notCurrent(project)).toEqual({});
    expect((await project.open()).demo.segments[4]?.startTimeMs).toBe(595_000);
  });

  it('a demo file the validator refuses is an error', async () => {
    await expect(buildNarrationProject(temp.path, [{ id: 'one' }, { id: 'two', startTimeMs: 100 }]))
      .rejects.toThrow('segments_overlap');
  });
});

describe('changing a built project', () => {
  it('replaceVoice: another current voice of the new length, and the recordings untouched', async () => {
    const project = await buildNarrationProject(temp.path);
    const before = REPLAY_KINDS.length * 3;
    const hashes = (ls: readonly StatusLine[]): string[] => ls.filter((l) => REPLAY_KINDS.some((k) => k === l.kind))
      .map((l) => sha256(fs.readFileSync(file(project, l.path ?? ''))));
    const recorded = hashes(await lines(project));
    expect(recorded).toHaveLength(before);
    const oldVoice = sha256(voiceBytes(project, 'second'));
    await project.replaceVoice('second', 5900);
    expect(voiceRecord(project, 'second').wav.durationMs).toBe(5900);
    expect(await notCurrent(project)).toEqual({});
    expect(hashes(await lines(project))).toEqual(recorded);

    // The same length again is still another recording.
    await project.replaceVoice('second', 4000);
    expect(sha256(voiceBytes(project, 'second'))).not.toBe(oldVoice);
  });

  it('editText: the voice goes stale under a new current report; a replaced voice is current again', async () => {
    const project = await buildNarrationProject(temp.path);
    await project.editText('second', 'Another sentence.');
    expect((await project.open()).demo.narration[1]?.text).toBe('Another sentence.');
    expect(await notCurrent(project)).toEqual({ 'voice-audio:second_voice': 'stale' });
    await project.replaceVoice('second', 4000);
    expect(await notCurrent(project)).toEqual({});
  });

  it('editDemo and recordSegment: an edited action makes the recording stale, a new one is current', async () => {
    const project = await buildNarrationProject(temp.path);
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.map((s) => (s.id !== 'third' ? s
      : { ...s, actions: [{ type: 'wait' as const, durationMs: 6000 }] })) }));
    expect(await notCurrent(project)).toEqual(Object.fromEntries(REPLAY_KINDS.map((k) => [`${k}:third`, 'stale'])));
    await project.recordSegment('third');
    expect(await notCurrent(project)).toEqual({});
    const log = logOf(project, 'third');
    expect(content(log).endSample - content(log).startSample).toBe(6000 * 48);
  });

  it('an unknown segment is an error', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'one' }]);
    await expect(project.replaceVoice('two', 1000)).rejects.toThrow('two');
    await expect(project.editText('two', 'x')).rejects.toThrow('two');
    await expect(project.recordSegment('two')).rejects.toThrow('two');
  });
});
