// The narration tests' project (specs/krate-demo-phase14/plan.md section 7.1; tasks.md T035): `buildEngineProject`
// (tests/helpers/engine-project.ts) with a run configuration, a demo file built from the segments the test gives, the
// report of the real `krate-demo validate`, generated voice WAVs with their records, and recordings that are small stub
// files beside a schema-valid execution log. Every artifact is recorded through `pm.record`, and nothing is written
// outside `root`. Every method takes a DEMO SEGMENT id; a segment's narration ID is `<id>_voice`.

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { CaptureRecord } from '../../src/capture/types.ts';
import { validateCommand } from '../../src/cli/validate.ts';
import { applyHolds } from '../../src/engine/apply-holds.ts';
import { buildExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { msToSamples } from '../../src/host/transitions.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import type { NarrationProject, NarrationTiming, VoiceState } from '../../src/narration/index.ts';
import type { VoiceAssetRecord } from '../../src/narration/voice-asset.ts';
import { floatWavHeader } from '../../src/narration/wav-writer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { openProject } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { liveHoldPoints, releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { HoldPointRef, SegmentHold } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileAction } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR } from './demo-files.ts';
import { buildEngineProject } from './engine-project.ts';
import type { EngineProject } from './engine-project.ts';
import { TEST_RUN_CONFIGURATION, TEST_RUN_ID } from './engine-run-context.ts';

export interface VoiceOptions {
  /**
   * Default `current`. `missing`: nothing on disk; `stale`: made for an earlier text; `unusable`: the WAV was changed
   * after it was recorded.
   */
  readonly state?: VoiceState;
  /** Default 4000. Stored as whole samples at 48 kHz. */
  readonly durationMs?: number;
  /** Default 1. */
  readonly channels?: 1 | 2;
}

export interface RecordingOptions {
  /** The recorded content length. Default: the file's own length plus the holds. */
  readonly contentMs?: number;
  /** The log's hold points. Default: `liveHoldPoints` of the segment. */
  readonly holdPoints?: readonly HoldPointRef[];
  /**
   * The live holds the recording was made with, for the segment's current voice; an empty list is a voice that fits
   * without any. Default: recorded before there was a voice (`file`, `no_current_voice`).
   */
  readonly holds?: readonly SegmentHold[];
  /** False: a log without the member, as Phase 10 wrote it. */
  readonly narrationTiming?: false;
}

export interface NarrationSegmentOptions {
  readonly id: string;
  /** Default: the end of the segment before it, 0 for the first. */
  readonly startTimeMs?: number;
  /** The segment's actions; without them, waits of `contentMs` (default 5000) with `markers` between them. */
  readonly actions?: readonly DemoFileAction[];
  readonly contentMs?: number;
  /** In time order. */
  readonly markers?: readonly { readonly marker: string; readonly atMs: number }[];
  /** Default 3000. */
  readonly estimatedDurationMs?: number;
  readonly voice?: VoiceOptions;
  /** False: not recorded. */
  readonly recording?: false | RecordingOptions;
}

/** `EngineProject` without its manager, whose copy of project.json is out of date after the first change. */
export interface NarrationTestProject extends Omit<EngineProject, 'pm'> {
  /** The project opened anew, with demo.json as it is on disk. */
  open(): Promise<NarrationProject>;
  /** Another recording for the segment's present text: mono, `current` afterwards. */
  replaceVoice(id: string, durationMs: number): Promise<void>;
  /** Changes the segment's narration text and validates again. */
  editText(id: string, text: string): Promise<void>;
  /** Writes the changed demo file and validates again; one the validator refuses is an error. */
  editDemo(change: (demo: DemoFile) => DemoFile): Promise<void>;
  /** Records the segment (again) as demo.json describes it now. */
  recordSegment(id: string, options?: RecordingOptions): Promise<void>;
}

const DEFAULT_SEGMENTS: readonly NarrationSegmentOptions[] = [{ id: 'first' }, { id: 'second' }, { id: 'third' }];

const RATE = 48_000;
const CONTENT_START_SAMPLE = 96_000;
const WAIT_MAX_MS = 60_000; // the validator's limit of one wait
const TONE_AMPLITUDE = 0.25;

const readJson = (file: string | URL): unknown => JSON.parse(fs.readFileSync(file, 'utf8'));
const contract = (relative: string): URL => new URL(`../../contracts/${relative}`, import.meta.url);

/** The parts of a log and of a capture record that no narration code reads come from the contract fixtures. */
const LOG_FIXTURE = contract('execution/fixtures/valid/execution-log/completed.json');
const CAPTURE_FIXTURE = contract('capture/fixtures/valid/completed.json');

const voiceIdOf = (segmentId: string): string => `${segmentId}_voice`;

// ---- The demo file ---------------------------------------------------------------------------------------------------

function actionsOf(s: NarrationSegmentOptions): readonly DemoFileAction[] {
  if (s.actions !== undefined) {
    if (s.contentMs !== undefined || s.markers !== undefined) {
      throw new Error(`narration project: segment ${s.id} has actions, so it takes no contentMs and no markers`);
    }
    return s.actions;
  }
  const actions: DemoFileAction[] = [];
  let cursorMs = 0;
  const waitUntil = (atMs: number): void => {
    for (; cursorMs < atMs; cursorMs += WAIT_MAX_MS) {
      actions.push({ type: 'wait', durationMs: Math.min(WAIT_MAX_MS, atMs - cursorMs) });
    }
    cursorMs = atMs;
  };
  for (const { marker, atMs } of s.markers ?? []) {
    waitUntil(atMs);
    actions.push({ type: 'capture_marker', marker });
  }
  waitUntil(s.contentMs ?? 5000);
  return actions;
}

const lengthOf = (actions: readonly DemoFileAction[]): number =>
  actions.reduce((sum, a) => (a.type === 'wait' ? sum + a.durationMs : sum), 0);

function demoOf(options: readonly NarrationSegmentOptions[], snapshot: Snapshot): DemoFile {
  let endMs = 0;
  const segments = options.map((s) => {
    const actions = actionsOf(s);
    const startTimeMs = s.startTimeMs ?? endMs;
    endMs = startTimeMs + lengthOf(actions);
    return { id: s.id, title: `Segment ${s.id}`, purpose: `Show ${s.id}.`, documentationReferences: [{ manual: 'overview' }],
      startTimeMs, actions, narrationSegmentId: voiceIdOf(s.id) };
  });
  return {
    schemaVersion: 1, pluginId: snapshot.plugin.id, pluginVersion: snapshot.build.pluginVersion, title: 'Narration test',
    targetDurationMs: endMs, segments,
    narration: options.map((s) => ({ id: voiceIdOf(s.id), demoSegmentId: s.id, text: `This is the text of ${s.id}.`,
      estimatedDurationMs: s.estimatedDurationMs ?? 3000 })),
  };
}

function withText(demo: DemoFile, segmentId: string, text: string): DemoFile {
  if (!demo.narration.some((n) => n.demoSegmentId === segmentId)) throw unknownSegment(segmentId);
  return { ...demo, narration: demo.narration.map((n) => (n.demoSegmentId === segmentId ? { ...n, text } : n)) };
}

function unknownSegment(id: string): Error {
  return new Error(`narration project: demo.json has no segment ${id}`);
}

// ---- The project -----------------------------------------------------------------------------------------------------

/** Default: three segments of 5000 ms, one after the other, each with a current 4000 ms voice and a current recording. */
export async function buildNarrationProject(root: string, segments: readonly NarrationSegmentOptions[] = DEFAULT_SEGMENTS,
  options: { readonly snapshot?: Snapshot } = {}): Promise<NarrationTestProject> {
  const base = options.snapshot ?? readSnapshot(path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json'));
  const demo = demoOf(segments, base);
  const stale = segments.filter((s) => s.voice?.state === 'stale');
  const engine = await buildEngineProject(root, {
    demo: stale.reduce((d, s) => withText(d, s.id, `This was the text of ${s.id}.`), demo),
    snapshot: base,
    runConfiguration: TEST_RUN_CONFIGURATION,
  });
  const { dir, env, snapshot } = engine;
  const inProject = (relative: string): string => path.join(dir, ...relative.split('/'));
  const write = (relative: string, data: string | Uint8Array): void => {
    fs.mkdirSync(path.dirname(inProject(relative)), { recursive: true });
    fs.writeFileSync(inProject(relative), data);
  };
  const hashOf = (relative: string): string => sha256Hex(fs.readFileSync(inProject(relative)));

  const open = async (): Promise<NarrationProject> =>
    ({ pm: await openProject(dir, { env }), demo: readJson(engine.paths.demo) as DemoFile });

  const validate = async (): Promise<void> => {
    let output = '';
    const print = (text: string): void => {
      output += text;
    };
    const exit = await validateCommand([dir], { cwd: root, env, stdout: print, stderr: print });
    if (exit !== 0) throw new Error(`narration project: validate exited ${String(exit)}:\n${output}`);
  };

  const editDemo = async (change: (demo: DemoFile) => DemoFile): Promise<void> => {
    write('demo.json', `${JSON.stringify(change((await open()).demo), null, 2)}\n`);
    await validate();
  };

  let voicesWritten = 0;
  const writeVoice = async (segmentId: string, durationMs: number, channels: 1 | 2): Promise<void> => {
    const { pm, demo: now } = await open();
    const entry = now.narration.find((n) => n.demoSegmentId === segmentId);
    if (entry === undefined) throw unknownSegment(segmentId);
    // Each voice has its own pitch, so two of one length are still two recordings.
    voicesWritten += 1;
    const frames = msToSamples(durationMs, RATE);
    const wav = toneWav(frames, channels, 200 + 10 * voicesWritten);
    const record: VoiceAssetRecord = {
      schemaVersion: 1, narrationSegmentId: entry.id,
      wav: { sha256: sha256Hex(wav), frames, channels, sampleRate: RATE, durationMs: frames / 48 },
      measured: { leadingSilenceMs: 0, trailingSilenceMs: 0, peakDbfs: 20 * Math.log10(TONE_AMPLITUDE) },
      source: { fileName: `${entry.id}.wav`, sha256: sha256Hex(`source ${String(voicesWritten)}`), container: 'wav',
        codec: 'pcm_s16le' },
      textSha256: sha256Hex(entry.text),
      tools: { ffmpeg: 'ffmpeg version test', krateDemo: '0.1.0' },
    };
    const wavPath = expectedPath('voice-audio', entry.id);
    write(wavPath, wav);
    write(`voice/${entry.id}.json`, `${JSON.stringify(record, null, 2)}\n`);
    await pm.record({ kind: 'voice-audio', key: entry.id, path: wavPath });
  };

  const recordSegment = async (segmentId: string, recording: RecordingOptions = {}): Promise<void> => {
    const { pm, demo: now } = await open();
    const index = now.segments.findIndex((s) => s.id === segmentId);
    const segment = now.segments[index];
    if (segment === undefined) throw unknownSegment(segmentId);
    const planned = resolveSegment(segment, index, indexCatalog(snapshot), releaseModel(TEST_RUN_CONFIGURATION.process, undefined));
    const holdPoints = recording.holdPoints
      ?? liveHoldPoints(planned).map((p): HoldPointRef => ({ actionIndex: p.actionIndex, marker: p.marker }));

    const { narrationSegmentId } = segment;
    let timing: NarrationTiming = { narrationSegmentId, voiceState: 'missing', source: 'file', reason: 'no_current_voice',
      holdPoints, holds: [] };
    if (recording.holds !== undefined) {
      const voice = (await pm.status()).lines.find((l) => l.kind === 'voice-audio' && l.key === narrationSegmentId);
      if (voice?.state !== 'current') throw new Error(`narration project: ${segmentId} has holds but no current voice`);
      const { wav } = readJson(inProject(`voice/${narrationSegmentId}.json`)) as VoiceAssetRecord;
      timing = { narrationSegmentId, voiceState: 'current', voiceSha256: wav.sha256, voiceDurationMs: wav.durationMs,
        source: 'voice', holdPoints, holds: recording.holds };
    }

    const media = (['screen-recording', 'plugin-audio'] as const).map((kind) => {
      const relative = expectedPath(kind, segmentId);
      write(relative, `not a real recording: ${kind} of ${segmentId}\n`);
      return { kind, path: relative, sha256: hashOf(relative) };
    });
    const resolved = applyHolds(planned, recording.holds ?? []);
    const fixture = readJson(LOG_FIXTURE) as ExecutionLog;
    const attemptId = `${TEST_RUN_ID}-${String(index)}-1`;
    const mark = (ms: number, wallTime: string): { wallTime: string; sample: number; absoluteSample: number } => {
      const sample = msToSamples(ms, RATE);
      return { wallTime, sample, absoluteSample: CONTENT_START_SAMPLE + sample };
    };
    const log = buildExecutionLog({
      ...fixture,
      runId: TEST_RUN_ID, attemptId, attempt: 1,
      segment: { id: segmentId, index, path: `/segments/${String(index)}` },
      demoSha256: hashOf('demo.json'), snapshotSha256: hashOf(expectedPath('plugin-metadata', undefined)),
      validationReportSha256: hashOf(expectedPath('validation-report', undefined)),
      pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
      runConfiguration: TEST_RUN_CONFIGURATION, runConfigurationSha256: hashOf('run-configuration.json'),
      entry: { resetVerified: true, baselineSha256: fixture.entry.baselineSha256, ...resolved.entry, state: fixture.entry.state },
      runTimeStarts: [], uploads: [],
      take: { takeId: attemptId, contentStartSample: CONTENT_START_SAMPLE, wavStartSample: 0, sampleRate: RATE,
        blockSize: TEST_RUN_CONFIGURATION.process.blockSize, startedAt: fixture.startedAt },
      actions: resolved.actions.map((a) => {
        const started = mark(a.atMs, fixture.startedAt);
        return { path: a.path, type: a.type, timingClass: a.timingClass ?? 'fixed', cursorMs: a.atMs, sample: started.sample,
          absoluteSample: started.absoluteSample, status: 'ok', started, ended: mark(a.endMs ?? a.atMs, fixture.endedAt) };
      }),
      runRecordPath: `execution/runs/${TEST_RUN_ID}/run-record.json`,
      capture: {
        ...(readJson(CAPTURE_FIXTURE) as CaptureRecord),
        takeId: attemptId,
        content: { startSample: CONTENT_START_SAMPLE,
          endSample: CONTENT_START_SAMPLE + msToSamples(recording.contentMs ?? resolved.durationMs, RATE) },
        markers: resolved.markers.map((m) => ({ path: m.path, marker: m.marker, sample: mark(m.atMs, '').absoluteSample,
          videoMs: m.atMs, frameIndex: Math.round((m.atMs * 60) / 1000) })),
      },
      captureRecordPath: `execution/runs/${TEST_RUN_ID}/${attemptId}/capture-record.json`,
      captureLogPath: `execution/runs/${TEST_RUN_ID}/${attemptId}/capture.log`,
      artifacts: media,
      ...(recording.narrationTiming === false ? {} : { narrationTiming: timing }),
    });
    write(expectedPath('execution-log', segmentId), `${JSON.stringify(log, null, 2)}\n`);
    for (const kind of ['execution-log', 'screen-recording', 'plugin-audio'] as const) {
      await pm.record({ kind, key: segmentId, path: expectedPath(kind, segmentId) });
    }
  };

  // The voices first, a stale one while its earlier text is still in the file; then the final text and the recordings.
  await validate();
  for (const { id, voice } of segments) {
    if (voice?.state !== 'missing') await writeVoice(id, voice?.durationMs ?? 4000, voice?.channels ?? 1);
  }
  if (stale.length > 0) await editDemo(() => demo);
  for (const { id, recording } of segments) {
    if (recording !== false) await recordSegment(id, recording);
  }
  for (const { id, voice } of segments) {
    if (voice?.state === 'unusable') fs.appendFileSync(inProject(expectedPath('voice-audio', voiceIdOf(id))), 'changed');
  }

  const { root: projectRoot, module, hostExe, paths } = engine;
  return {
    root: projectRoot, dir, module, hostExe, env, snapshot, paths, open, editDemo, recordSegment,
    replaceVoice: (id, durationMs) => writeVoice(id, durationMs, 1),
    editText: (id, text) => editDemo((d) => withText(d, id, text)),
  };
}

/** A float WAV of a sine that is not silent at its first sample; the right channel is quieter than the left. */
function toneWav(frames: number, channels: 1 | 2, hz: number): Uint8Array {
  const samples = new Float32Array(frames * channels);
  for (let n = 0; n < frames; n += 1) {
    const value = TONE_AMPLITUDE * Math.sin((2 * Math.PI * hz * (n + 0.5)) / RATE);
    samples[n * channels] = value;
    if (channels === 2) samples[n * channels + 1] = value / 2;
  }
  return Buffer.concat([floatWavHeader(channels, RATE, frames), new Uint8Array(samples.buffer)]);
}
