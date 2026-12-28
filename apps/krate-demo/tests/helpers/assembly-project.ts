// The assembly cases' project (specs/krate-demo-phase15/plan.md section 7.1; tasks.md T025): `buildNarrationProject`
// (tests/helpers/narration-project.ts) whose recordings are real float WAVs, and whose capture records hold the size,
// frame rate, audio format, content range and latency the test asks for. Every artifact is recorded through `pm.record`,
// and nothing is written outside `root`. As there, every method takes a DEMO SEGMENT id.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { RENDER_CONFIGURATION_FILE } from '../../src/assembly/configuration.ts';
import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import type { Assembly, EffectiveSettings, Size } from '../../src/assembly/index.ts';
import type { CaptureRecord, RecordFile } from '../../src/capture/types.ts';
import type { AssemblyCommandDeps } from '../../src/cli/assembly-inputs.ts';
import type { CliIo } from '../../src/cli/run.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { readSnapshot, serializeSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { ArtifactKind } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { sine, writeFloatWav } from './capture-wav.ts';
import { withEnv } from './cli.ts';
import type { FakeFfmpeg } from './fake-ffmpeg.ts';
import { listTree } from './listing.ts';
import type { ListingEntry } from './listing.ts';
import { buildNarrationProject } from './narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject, RecordingOptions } from './narration-project.ts';

export interface AssemblyRecordingOptions extends RecordingOptions {
  /** Default 960 x 600. */
  readonly videoSize?: Size;
  /** Default 60. */
  readonly frameRate?: number;
  /** Default 48000. */
  readonly sampleRate?: number;
  /** Default 2. */
  readonly channels?: 1 | 2;
  /** The content's first sample, at `sampleRate`. Default: one second into the recording. */
  readonly startSample?: number;
  /** Default -198.19. */
  readonly preRollOffsetMs?: number;
}

export interface AssemblySegmentOptions extends Omit<NarrationSegmentOptions, 'recording'> {
  /** False: not recorded. */
  readonly recording?: false | AssemblyRecordingOptions;
}

export interface AssemblyProjectOptions {
  /** Default: `DEFAULT_SEGMENTS`. */
  readonly segments?: readonly AssemblySegmentOptions[];
  /** `render-configuration.json`, as `writeSettings` takes it. Default: no file. */
  readonly settings?: unknown;
  /** Default: that of `buildNarrationProject`, which has no presentation elements. */
  readonly snapshot?: Snapshot;
}

/** A `CliIo` that keeps what the command prints. */
export interface KeptIo extends CliIo {
  readonly out: () => string;
  readonly err: () => string;
}

export interface AssemblyTestProject extends NarrationTestProject {
  recordSegment(id: string, options?: AssemblyRecordingOptions): Promise<void>;
  /** Text is written as given, anything else as JSON. */
  writeSettings(value: unknown): void;
  /**
   * Changes the snapshot on disk; with `record` in the manifest too, which leaves the validation report stale until
   * `editDemo((demo) => demo)` validates again.
   */
  editSnapshot(change: (snapshot: Snapshot) => Snapshot, options: { readonly record: boolean }): Promise<void>;
  /**
   * `changed`: another value in one byte. `deleted`: the file is gone. `recorded`: as `changed`, then named by the log and
   * recorded, as another take would be.
   */
  replaceRecording(id: string, what: 'video' | 'audio', change: 'changed' | 'deleted' | 'recorded'): Promise<void>;
  /** Changes the `schemaVersion` of the log, or of the capture record in it. Default: the log is recorded again. */
  writeLogVersion(id: string, what: 'log' | 'capture', version: number, options?: { readonly record: boolean }): Promise<void>;
  /** The capture record of a take that has no content range, or no latency; the log is recorded again. */
  dropFromLog(id: string, what: 'content' | 'latency'): Promise<void>;
  /**
   * Records a track, subtitles, an assembly and a video, for the cases of `status`. All are stand-ins: only the assembly
   * can be read, and only its `settings`, the defaults with the snapshot's name and vendor, belong to this project.
   */
  recordAssembled(): Promise<void>;
  /** `env` with `KRATE_DEMO_FFMPEG` at a folder with an empty ffmpeg.exe and ffprobe.exe. */
  readonly toolsEnv: NodeJS.ProcessEnv;
  /** Default environment: `toolsEnv`. */
  io(more?: Partial<CliIo>): KeptIo;
  /** The real compositor over the fake FFmpeg. `more.fs` is its file seam as well as the command's. */
  deps(fake: FakeFfmpeg, more?: AssemblyCommandDeps): AssemblyCommandDeps;
  /**
   * Every entry of the project folder. `full` holds the dates, for a refusal before the lock; taking and removing the
   * lock changes its folder's date, so after it only the `contents` can be equal (tasks.md correction 6).
   */
  snapshotOfFiles(form: 'full' | 'contents'): readonly Pick<ListingEntry, 'path' | 'kind' | 'sha256'>[];
}

/**
 * The final timeline, in ms. The first voice needs 1066 ms more than its segment has, which its two hold points share:
 *
 *     0 to 500      lead-in
 *     500 to 3582   `first`: 2016 of content, held from 1483 to 2016 (marker `opened`) and from 3049 to 3582 (the end);
 *                   voice to 3282
 *     3582 to 5081  `second`: 1499 of content; its voice goes on into the gap, to 5149
 *     5081 to 5514  gap
 *     5514 to 7247  `third`: 1733 of content; voice to 6781
 *
 * But for the lead-in, every end lies nearest to an odd frame at 60 fps, so 30 fps rounds it to another time.
 */
const DEFAULT_SEGMENTS: readonly AssemblySegmentOptions[] = [
  { id: 'first', startTimeMs: 500, contentMs: 2016, markers: [{ marker: 'opened', atMs: 983 }], voice: { durationMs: 2782 },
    recording: { videoSize: { width: 960, height: 600 }, preRollOffsetMs: -198.19 } },
  { id: 'second', contentMs: 1499, voice: { durationMs: 1567 },
    recording: { videoSize: { width: 1280, height: 720 }, preRollOffsetMs: -112.85 } },
  { id: 'third', startTimeMs: 4448, contentMs: 1733, voice: { durationMs: 1267 },
    recording: { videoSize: { width: 1440, height: 900 }, preRollOffsetMs: -156.4 } },
];

/** What `buildNarrationProject` records at. */
const LOG_RATE = 48_000;
const LEVEL_DBFS = -20;
const MEDIA_KINDS = { video: 'screen-recording', audio: 'plugin-audio' } as const;
const STAND_IN_ASSEMBLY = new URL('../../contracts/assembly/fixtures/valid/assembly-full.json', import.meta.url);

const readJson = (file: string | URL): unknown => JSON.parse(fs.readFileSync(file, 'utf8'));

/**
 * The bytes of a readable stand-in assembly whose `settings` are the defaults with this plugin's name and vendor, so
 * that `status` finds no changed setting.
 */
export function standInAssembly({ name, vendor }: Pick<Snapshot['plugin'], 'name' | 'vendor'>): string {
  const settings: EffectiveSettings = { ...DEFAULT_RENDER_SETTINGS, closingLines: [name, vendor] };
  return canonicalJson({ ...(readJson(STAND_IN_ASSEMBLY) as Assembly), settings });
}

function captureOf({ capture, segment }: ExecutionLog): CaptureRecord {
  if (capture === null) throw new Error(`assembly project: the log of ${segment.id} has no capture record`);
  return capture;
}

export async function buildAssemblyProject(root: string, options: AssemblyProjectOptions = {}): Promise<AssemblyTestProject> {
  const segments = options.segments ?? DEFAULT_SEGMENTS;
  const narration = await buildNarrationProject(root, segments,
    options.snapshot === undefined ? {} : { snapshot: options.snapshot });
  const inProject = (relative: string): string => path.join(narration.dir, ...relative.split('/'));
  const write = (relative: string, data: string | Uint8Array): void => {
    fs.mkdirSync(path.dirname(inProject(relative)), { recursive: true });
    fs.writeFileSync(inProject(relative), data);
  };

  const record = async (kinds: readonly ArtifactKind[], key?: string): Promise<void> => {
    const { pm } = await narration.open();
    for (const kind of kinds) await pm.record({ kind, ...(key === undefined ? {} : { key }), path: expectedPath(kind, key) });
  };

  const editLog = (id: string, change: (log: ExecutionLog) => object): void => {
    const relative = expectedPath('execution-log', id);
    write(relative, `${JSON.stringify(change(readJson(inProject(relative)) as ExecutionLog), null, 2)}\n`);
  };

  /** The log with the files of the segment as they are on disk now. */
  const namingFiles = (log: ExecutionLog): ExecutionLog => {
    const capture = captureOf(log);
    const factsOf = (kind: ArtifactKind): RecordFile => {
      const file = inProject(expectedPath(kind, log.segment.id));
      const data = fs.readFileSync(file);
      return { path: file, bytes: data.length, sha256: sha256Hex(data) };
    };
    return {
      ...log,
      artifacts: log.artifacts.map((a) => ({ ...a, sha256: factsOf(a.kind).sha256 })),
      capture: { ...capture, files: { ...capture.files, video: factsOf(MEDIA_KINDS.video), wav: factsOf(MEDIA_KINDS.audio) } },
    };
  };

  /**
   * Turns the stand-in recording of `buildNarrationProject` into the one asked for. Of the log's `actions` only `sample`
   * is converted to the new rate, because the fit reads it. Their other members, and the slates and checks of the capture
   * record, stay as they are: no narration or assembly code reads them.
   */
  const makeRecording = async (id: string, recording: AssemblyRecordingOptions): Promise<void> => {
    const { videoSize = { width: 960, height: 600 }, frameRate = 60, sampleRate = 48_000, channels = 2,
      startSample = sampleRate, preRollOffsetMs = -198.19 } = recording;
    const tone = sine(LEVEL_DBFS, 220 * (1 + segments.findIndex((s) => s.id === id)));

    editLog(id, (log) => {
      const capture = captureOf(log);
      const { content, configuration } = capture;
      if (content === null || log.take === null) throw new Error(`assembly project: the log of ${id} has no content`);
      const moved = (sample: number): number =>
        startSample + Math.round(((sample - content.startSample) * sampleRate) / LOG_RATE);
      const endSample = moved(content.endSample);
      const frames = endSample + Math.round(sampleRate / 10); // a tenth of a second goes on after the content

      // The first four bytes are Matroska's EBML ID; no gate case decodes the file.
      write(expectedPath(MEDIA_KINDS.video, id), Buffer.concat([Buffer.from('1a45dfa3', 'hex'), Buffer.from(`picture of ${id}`)]));
      writeFloatWav(inProject(expectedPath(MEDIA_KINDS.audio, id)),
        { sampleRate, frames, channels: Array.from({ length: channels }, () => tone) });

      return namingFiles({
        ...log,
        take: { ...log.take, contentStartSample: startSample, sampleRate },
        actions: log.actions.map((a) => ({ ...a, sample: Math.round((a.sample * sampleRate) / LOG_RATE) })),
        capture: {
          ...capture,
          configuration: { ...configuration, videoSize, frameRate },
          host: { ...capture.host, sampleRate, channels: channels === 1 ? 'mono' : 'stereo' },
          content: { startSample, endSample },
          latency: { preRollOffsetMs, postRollOffsetMs: preRollOffsetMs, residualMs: 0 },
          markers: capture.markers.map((m) => {
            const sample = moved(m.sample);
            const videoMs = (sample * 1000) / sampleRate + preRollOffsetMs;
            return { ...m, sample, videoMs, frameIndex: Math.round((videoMs * frameRate) / 1000) };
          }),
          audio: { peak: Array.from({ length: channels }, () => Math.SQRT2 * 10 ** (LEVEL_DBFS / 20)), rmsDbfs: LEVEL_DBFS,
            frames, sampleRate, channels },
        },
      });
    });
    await record(['execution-log', MEDIA_KINDS.video, MEDIA_KINDS.audio], id);
  };

  const writeSettings = (value: unknown): void => {
    write(RENDER_CONFIGURATION_FILE, typeof value === 'string' ? value : `${JSON.stringify(value, null, 2)}\n`);
  };

  for (const { id, recording } of segments) {
    if (recording !== false) await makeRecording(id, recording ?? {});
  }
  if (options.settings !== undefined) writeSettings(options.settings);

  const toolsDir = path.join(root, 'tools');
  fs.mkdirSync(toolsDir);
  for (const name of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(toolsDir, name), '');
  const toolsEnv = withEnv(narration.env, { KRATE_DEMO_FFMPEG: toolsDir });

  return {
    ...narration,
    writeSettings,
    toolsEnv,
    recordSegment: async (id, recording = {}) => {
      await narration.recordSegment(id, recording);
      await makeRecording(id, recording);
    },
    editSnapshot: async (change, { record: recorded }) => {
      const relative = expectedPath('plugin-metadata', undefined);
      write(relative, serializeSnapshot(change(readSnapshot(inProject(relative)))));
      if (recorded) await record(['plugin-metadata']);
    },
    replaceRecording: async (id, what, change) => {
      const kind = MEDIA_KINDS[what];
      const file = inProject(expectedPath(kind, id));
      if (change === 'deleted') {
        fs.rmSync(file);
        return;
      }
      const data = fs.readFileSync(file);
      const at = data.length - 4; // in a WAV the lowest bits of the last sample
      data.writeUInt8((data.readUInt8(at) + 1) % 256, at);
      fs.writeFileSync(file, data);
      if (change === 'changed') return;
      editLog(id, namingFiles);
      await record(['execution-log', kind], id);
    },
    writeLogVersion: async (id, what, version, { record: recorded } = { record: true }) => {
      editLog(id, (log) => (what === 'log' ? { ...log, schemaVersion: version }
        : { ...log, capture: { ...captureOf(log), schemaVersion: version } }));
      if (recorded) await record(['execution-log'], id);
    },
    dropFromLog: async (id, what) => {
      editLog(id, (log) => ({ ...log, capture: { ...captureOf(log), [what]: null } }));
      await record(['execution-log'], id);
    },
    recordAssembled: async () => {
      const { plugin } = readSnapshot(narration.paths.snapshot);
      const kinds = ['narration-track', 'subtitles', 'assembly-config', 'final-video'] as const;
      for (const kind of kinds) {
        write(expectedPath(kind, undefined), kind === 'assembly-config' ? standInAssembly(plugin) : `not a real ${kind}\n`);
      }
      await record(kinds);
    },
    io: (more = {}) => {
      let out = '';
      let err = '';
      return {
        cwd: root,
        env: toolsEnv,
        stdout: (text) => {
          out += text;
        },
        stderr: (text) => {
          err += text;
        },
        ...more,
        out: () => out,
        err: () => err,
      };
    },
    deps: (fake, more = {}) => ({
      createCompositor: () => createVideoCompositor({ run: fake.run, ...(more.fs === undefined ? {} : { fs: more.fs }) }),
      ...more,
    }),
    snapshotOfFiles: (form) => {
      const entries = listTree(narration.dir);
      return form === 'full' ? entries
        : entries.map((e) => ({ path: e.path, kind: e.kind, ...(e.sha256 === undefined ? {} : { sha256: e.sha256 }) }));
    },
  };
}
