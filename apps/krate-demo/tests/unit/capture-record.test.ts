// The capture record's writer and reader and the take log: specs/krate-demo-phase9/tasks.md T032, plan sections 3.11
// and 4.1 (FR-051, FR-052, FR-060's read-side version check, SC-007's reader half, DS9 in the log).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { beforeEach, describe, expect, it, vi } from 'vitest';

import type { Clock } from '../../src/host/clock.ts';
import type { HostEvent } from '../../src/host/types.ts';
import type { ProgressReport } from '../../src/capture/progress.ts';
import { CAPTURE_RECORD_SCHEMA_ID, CaptureRecordError, TakeLog, readCaptureRecord, writeCaptureRecord } from '../../src/capture/record.ts';
import type {
  CaptureRecord,
  CheckName,
  FailureCategory,
  NotificationState,
  RecordAudio,
  RecordBars,
  RecordCheck,
  RecordConfiguration,
  RecordFailure,
  RecordFile,
  RecordFiles,
  RecordHost,
  RecordLatency,
  RecordMarker,
  RecordRecorder,
  RecordRecorderArg,
  RecordSlate,
  RecordTools,
  RecordWarning,
  SampleRange,
} from '../../src/capture/types.ts';
import type { WindowMeasurement } from '../../src/capture/win32-query.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// writeFileSync and renameSync delegate to node:fs; the spies show the temporary file and the rename, and let one case
// make either step throw.
vi.mock('node:fs', async (importOriginal) => {
  const actual = await importOriginal<typeof import('node:fs')>();
  return { ...actual, writeFileSync: vi.fn(actual.writeFileSync), renameSync: vi.fn(actual.renameSync) };
});

const writeSpy = vi.mocked(fs.writeFileSync);
const renameSpy = vi.mocked(fs.renameSync);

const tmp = useTempDir('krate-demo-p9-record-');

const CONTRACT_DIR = fileURLToPath(new URL('../../contracts/capture/', import.meta.url));
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');
const INVALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'invalid');
const VALID_FIXTURES = fs.readdirSync(VALID_DIR).filter((f) => f.endsWith('.json')).sort();

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function readJson(file: string): unknown {
  return JSON.parse(fs.readFileSync(file, 'utf8')) as unknown;
}

const SCHEMA = readJson(path.join(CONTRACT_DIR, 'capture-record.schema.json'));
function schemaDefs(): Record<string, unknown> {
  if (!isRecord(SCHEMA) || !isRecord(SCHEMA.$defs)) throw new Error('capture-record.schema.json has no $defs');
  return SCHEMA.$defs;
}
/** The property names of the root (`''`) or of a `$defs` entry. */
function schemaKeys(def: string): string[] {
  const node = def === '' ? SCHEMA : schemaDefs()[def];
  if (!isRecord(node) || !isRecord(node.properties)) throw new Error(`no properties at ${def}`);
  return Object.keys(node.properties).sort();
}
function schemaEnum(def: string): string[] {
  const node = schemaDefs()[def];
  if (!isRecord(node) || !Array.isArray(node.enum)) throw new Error(`no enum at ${def}`);
  return node.enum.map(String).sort();
}

/** A fixture read back through the reader: typed `CaptureRecord`, schema-checked. */
function fixture(name: string): CaptureRecord {
  return readCaptureRecord(path.join(VALID_DIR, name));
}

function errorOf(run: () => unknown): CaptureRecordError {
  try {
    run();
  } catch (error) {
    if (error instanceof CaptureRecordError) return error;
    throw error;
  }
  throw new Error('expected a CaptureRecordError, nothing was thrown');
}

const listing = (dir: string): string[] => fs.readdirSync(dir).sort();

beforeEach(() => {
  writeSpy.mockClear();
  renameSpy.mockClear();
});

// ---- types.ts against the schema (rule 7: the CaptureRecord block matches what T011 wrote) -----------------------------

// Each table `satisfies Record<keyof T, true>`: a member missing from it or one T lacks is a type error, so the table
// is the interface's exact key set and the runtime comparison below ties it to the schema and the fixtures.
const KEYS = {
  '': {
    schemaVersion: true, takeId: true, outcome: true, category: true, failures: true, warnings: true,
    configuration: true, bars: true, tools: true, recorder: true, host: true, files: true, content: true,
    slates: true, latency: true, markers: true, checks: true, audio: true, notificationState: true, outputIdx: true,
  } satisfies Record<keyof CaptureRecord, true>,
  failure: { check: true, category: true, message: true } satisfies Record<keyof RecordFailure, true>,
  warning: { name: true, message: true } satisfies Record<keyof RecordWarning, true>,
  configuration: {
    videoSize: true, frameRate: true, contentScale: true, slateLeadMs: true, holdMs: true, settleMs: true,
    minSettlePairs: true, slateMarginMs: true, uiResponseMs: true, startTimeoutMs: true, quitGraceMs: true,
    stallMs: true, hostPollMs: true, audioFloorDbfs: true, notificationPolicy: true,
  } satisfies Record<keyof RecordConfiguration, true>,
  bars: {
    maxDropRatio: true, durationTolerance: true, residualMs: true, rmsWindowMs: true, uniformTolerance: true,
    changeTolerance: true, purity: true,
  } satisfies Record<keyof RecordBars, true>,
  tools: { ffmpeg: true, ffprobe: true } satisfies Record<keyof RecordTools, true>,
  literalArg: { arg: true } satisfies Record<keyof Extract<RecordRecorderArg, { arg: string }>, true>,
  ddagrabSource: {
    source: true, output_idx: true, framerate: true, draw_mouse: true, video_size: true,
  } satisfies Record<keyof Extract<RecordRecorderArg, { source: 'ddagrab' }>, true>,
  recorder: {
    args: true, startDelayMs: true, exitCode: true, killed: true, progressEnded: true, frames: true, dropFrames: true,
    dupFrames: true, reports: true,
  } satisfies Record<keyof RecordRecorder, true>,
  host: {
    pacing: true, sampleRate: true, blockSize: true, channels: true, hostVersion: true, slateVersion: true,
    sessionRecord: true,
  } satisfies Record<keyof RecordHost, true>,
  file: { path: true, bytes: true, sha256: true } satisfies Record<keyof RecordFile, true>,
  files: { video: true, wav: true, log: true } satisfies Record<keyof RecordFiles, true>,
  sampleRange: { startSample: true, endSample: true } satisfies Record<keyof SampleRange, true>,
  slate: {
    slateId: true, scheduledSample: true, drawnSample: true, removedSample: true, firstFrame: true, firstFrameMs: true,
    lastFrame: true, lastFrameMs: true, consecutiveFrames: true, offsetMs: true, size: true, hostReason: true,
  } satisfies Record<keyof RecordSlate, true>,
  latency: { preRollOffsetMs: true, postRollOffsetMs: true, residualMs: true } satisfies Record<keyof RecordLatency, true>,
  marker: { path: true, marker: true, sample: true, videoMs: true, frameIndex: true } satisfies Record<keyof RecordMarker, true>,
  check: {
    name: true, pass: true, category: true, message: true, measured: true, bar: true,
  } satisfies Record<keyof RecordCheck, true>,
  audio: { peak: true, rmsDbfs: true, frames: true, sampleRate: true, channels: true } satisfies Record<keyof RecordAudio, true>,
} as const;

const ENUMS = {
  category: Object.keys({
    recorder_unavailable: true, notifications_not_suppressed: true, host_not_realtime: true, size_mismatch: true,
    window_off_output: true, settle_too_short: true, slate_unsupported: true, window_not_visible: true,
    recorder_start_timeout: true, recorder_exited: true, recorder_stalled: true, recorder_killed: true,
    frames_dropped: true, slate_not_found: true, slate_late: true, content_uniform: true, audio_invalid: true,
    audio_clipped: true, output_unreadable: true, duration_implausible: true, latency_drift: true, window_closed: true,
    window_resized: true, window_moved: true, ui_not_updating: true, host_failed: true, aborted: true,
  } satisfies Record<FailureCategory, true>),
  checkName: Object.keys({
    preflight: true, start: true, recording: true, started: true, source: true, audio: true, completed: true,
    readable: true, duration: true, latency: true, not_clipped: true, window_kept: true, ui_updates: true,
  } satisfies Record<CheckName, true>),
  notificationState: Object.keys({
    QUNS_NOT_PRESENT: true, QUNS_BUSY: true, QUNS_RUNNING_D3D_FULL_SCREEN: true, QUNS_PRESENTATION_MODE: true,
    QUNS_ACCEPTS_NOTIFICATIONS: true, QUNS_QUIET_TIME: true, QUNS_APP: true, unknown: true,
  } satisfies Record<NotificationState, true>),
};

/** Asserts an object's own keys equal a key table's (the fixture's runtime shape is the interface's shape). */
function expectShape(value: unknown, def: keyof typeof KEYS, where: string): void {
  expect(isRecord(value), `${where} is an object`).toBe(true);
  expect(Object.keys(value as object).sort(), where).toEqual(Object.keys(KEYS[def]).sort());
}

/** Walks a record and checks every present object against its interface's key table. */
function expectRecordShape(r: CaptureRecord, where: string): void {
  expectShape(r, '', where);
  r.failures.forEach((f, i) => { expectShape(f, 'failure', `${where}.failures[${String(i)}]`); });
  r.warnings.forEach((w, i) => { expectShape(w, 'warning', `${where}.warnings[${String(i)}]`); });
  expectShape(r.configuration, 'configuration', `${where}.configuration`);
  expectShape(r.bars, 'bars', `${where}.bars`);
  expectShape(r.tools, 'tools', `${where}.tools`);
  expectShape(r.recorder, 'recorder', `${where}.recorder`);
  r.recorder.args.forEach((a, i) => {
    expectShape(a, 'arg' in a ? 'literalArg' : 'ddagrabSource', `${where}.recorder.args[${String(i)}]`);
  });
  expectShape(r.host, 'host', `${where}.host`);
  expectShape(r.files, 'files', `${where}.files`);
  if (r.files.video !== null) expectShape(r.files.video, 'file', `${where}.files.video`);
  if (r.files.wav !== null) expectShape(r.files.wav, 'file', `${where}.files.wav`);
  if (r.content !== null) expectShape(r.content, 'sampleRange', `${where}.content`);
  if (r.slates.preRoll !== null) expectShape(r.slates.preRoll, 'slate', `${where}.slates.preRoll`);
  if (r.slates.postRoll !== null) expectShape(r.slates.postRoll, 'slate', `${where}.slates.postRoll`);
  if (r.latency !== null) expectShape(r.latency, 'latency', `${where}.latency`);
  r.markers.forEach((m, i) => { expectShape(m, 'marker', `${where}.markers[${String(i)}]`); });
  r.checks.forEach((c, i) => { expectShape(c, 'check', `${where}.checks[${String(i)}]`); });
  if (r.audio !== null) expectShape(r.audio, 'audio', `${where}.audio`);
}

describe('CaptureRecord (types.ts) matches capture-record.schema.json', () => {
  it('every interface has exactly its schema object\'s members', () => {
    for (const [def, table] of Object.entries(KEYS)) {
      expect(Object.keys(table).sort(), `$defs/${def || '(root)'}`).toEqual(schemaKeys(def));
    }
  });

  it('FailureCategory, CheckName and NotificationState are the schema\'s enums', () => {
    for (const [def, names] of Object.entries(ENUMS)) {
      expect([...names].sort(), `$defs/${def}`).toEqual(schemaEnum(def));
    }
  });

  it('each valid fixture parses as a CaptureRecord, member by member', () => {
    expect(VALID_FIXTURES.length).toBeGreaterThanOrEqual(3);
    for (const name of VALID_FIXTURES) {
      const record = fixture(name) satisfies CaptureRecord;
      expect(record.schemaVersion).toBe(1);
      expectRecordShape(record, name);
    }
  });
});

// ---- readCaptureRecord ------------------------------------------------------------------------------------------------

describe('readCaptureRecord', () => {
  it('refuses schemaVersion 2 by name capture_record_version', () => {
    const error = errorOf(() => readCaptureRecord(path.join(INVALID_DIR, 'schema-version-2.json')));
    expect(error.name_).toBe('capture_record_version');
    expect(error.message).toContain('schemaVersion');
    expect(error.message).toContain('2');
  });

  it('checks the version before the schema runs: a version-2 record that is otherwise empty is a version refusal', () => {
    const file = path.join(tmp.path, 'v2.json');
    fs.writeFileSync(file, JSON.stringify({ schemaVersion: 2 }));
    expect(errorOf(() => readCaptureRecord(file)).name_).toBe('capture_record_version');
    const missing = path.join(tmp.path, 'none.json');
    fs.writeFileSync(missing, JSON.stringify({ takeId: 'x' }));
    expect(errorOf(() => readCaptureRecord(missing)).name_).toBe('capture_record_version');
  });

  it('refuses a version-1 record that fails its schema, naming the member', () => {
    const file = path.join(tmp.path, 'region.json');
    fs.writeFileSync(file, JSON.stringify({ ...fixture('completed.json'), region: { width: 600, height: 400 } }));
    const error = errorOf(() => readCaptureRecord(file));
    expect(error.name_).toBe('capture_record_invalid');
    expect(error.message).toContain('region');
  });

  it('refuses text that is not JSON, and JSON that is not an object', () => {
    const text = path.join(tmp.path, 'text.json');
    fs.writeFileSync(text, '{ "schemaVersion": 1,');
    expect(errorOf(() => readCaptureRecord(text)).name_).toBe('capture_record_invalid');
    const array = path.join(tmp.path, 'array.json');
    fs.writeFileSync(array, '[1]');
    expect(errorOf(() => readCaptureRecord(array)).name_).toBe('capture_record_invalid');
  });

  it('every invalid fixture is refused', () => {
    for (const name of fs.readdirSync(INVALID_DIR).filter((f) => f.endsWith('.json'))) {
      const error = errorOf(() => readCaptureRecord(path.join(INVALID_DIR, name)));
      expect(error.name_, name).toBe(name === 'schema-version-2.json' ? 'capture_record_version' : 'capture_record_invalid');
    }
  });
});

// ---- writeCaptureRecord -----------------------------------------------------------------------------------------------

describe('writeCaptureRecord', () => {
  it('writes a record that validates and re-reads equal, as two-space JSON with a final newline', () => {
    expect(CAPTURE_RECORD_SCHEMA_ID).toBe('urn:krate-demo:capture-record:v1');
    for (const name of VALID_FIXTURES) {
      const record = fixture(name);
      const target = path.join(tmp.path, `out-${name}`);
      writeCaptureRecord(target, record);
      expect(fs.readFileSync(target, 'utf8')).toBe(`${JSON.stringify(record, null, 2)}\n`);
      expect(readCaptureRecord(target)).toEqual(record);
    }
  });

  it('writes through a temporary file in the same directory and one rename onto the target', () => {
    const target = path.join(tmp.path, 'capture-record.json');
    writeCaptureRecord(target, fixture('completed.json'));
    expect(renameSpy).toHaveBeenCalledTimes(1);
    const [from, to] = renameSpy.mock.calls[0] ?? [];
    expect(to).toBe(target);
    expect(typeof from).toBe('string');
    expect(path.dirname(String(from))).toBe(tmp.path);
    expect(String(from)).not.toBe(target);
    expect(writeSpy.mock.calls.map((call) => call[0])).toEqual([from]);
    expect(listing(tmp.path)).toEqual(['capture-record.json']);
  });

  it('replaces an earlier record at the same path', () => {
    const target = path.join(tmp.path, 'capture-record.json');
    writeCaptureRecord(target, fixture('failed-before-start.json'));
    writeCaptureRecord(target, fixture('completed.json'));
    expect(readCaptureRecord(target)).toEqual(fixture('completed.json'));
    expect(listing(tmp.path)).toEqual(['capture-record.json']);
  });

  it('a record failing its schema throws and writes no file', () => {
    fs.writeFileSync(path.join(tmp.path, 'other.txt'), 'kept');
    writeSpy.mockClear();
    const before = listing(tmp.path);
    // completed.json's outcome is `completed`: a category beside it breaks FR-051's rule.
    const bad: CaptureRecord = { ...fixture('completed.json'), category: 'aborted' };
    const error = errorOf(() => { writeCaptureRecord(path.join(tmp.path, 'capture-record.json'), bad); });
    expect(error.name_).toBe('capture_record_invalid');
    expect(error.message).toContain('/category');
    const offset = { ...fixture('completed.json'), recorder: { ...fixture('completed.json').recorder, offset_x: 412 } };
    expect(errorOf(() => {
      writeCaptureRecord(path.join(tmp.path, 'capture-record.json'), offset);
    }).name_).toBe('capture_record_invalid');
    expect(listing(tmp.path)).toEqual(before);
    expect(writeSpy).not.toHaveBeenCalled();
    expect(renameSpy).not.toHaveBeenCalled();
  });

  it('a write that throws leaves no partial file: neither the target nor the temporary file', () => {
    const target = path.join(tmp.path, 'capture-record.json');
    const before = listing(tmp.path);
    // The temporary file is half written, then the write fails (a full disk).
    writeSpy.mockImplementationOnce((file) => {
      fs.appendFileSync(file, '{ "schemaVersion": 1,');
      throw Object.assign(new Error('ENOSPC: no space left on device'), { code: 'ENOSPC' });
    });
    expect(() => { writeCaptureRecord(target, fixture('completed.json')); }).toThrow(/ENOSPC/);
    expect(listing(tmp.path)).toEqual(before);

    // The rename fails (the target is held open).
    renameSpy.mockImplementationOnce(() => {
      throw Object.assign(new Error('EBUSY: resource busy or locked'), { code: 'EBUSY' });
    });
    expect(() => { writeCaptureRecord(target, fixture('completed.json')); }).toThrow(/EBUSY/);
    expect(listing(tmp.path)).toEqual(before);
  });

  it('a failed rename keeps the earlier record intact', () => {
    const target = path.join(tmp.path, 'capture-record.json');
    writeCaptureRecord(target, fixture('failed-host.json'));
    const earlier = fs.readFileSync(target, 'utf8');
    renameSpy.mockImplementationOnce(() => {
      throw Object.assign(new Error('EPERM: operation not permitted'), { code: 'EPERM' });
    });
    expect(() => { writeCaptureRecord(target, fixture('completed.json')); }).toThrow(/EPERM/);
    expect(fs.readFileSync(target, 'utf8')).toBe(earlier);
    expect(listing(tmp.path)).toEqual(['capture-record.json']);
  });
});

// ---- TakeLog ----------------------------------------------------------------------------------------------------------

/** A clock that advances by 10 ms on every read, so each line's `t` is distinct and known. */
function steppingClock(start = 1000): Clock {
  let now = start - 10;
  return {
    now: () => (now += 10),
    setTimeout: () => undefined,
    clearTimeout: () => undefined,
    setInterval: () => undefined,
    clearInterval: () => undefined,
  };
}

function logLines(file: string): unknown[] {
  const text = fs.readFileSync(file, 'utf8');
  expect(text.endsWith('\n')).toBe(true);
  return text.slice(0, -1).split('\n').map((line) => JSON.parse(line) as unknown);
}

// The contract test's list (capture-record-contract.test.mjs POSITIONAL). The `outputs` line's `primary` is a boolean
// (is this output's monitor the primary one), not a rectangle, so it is not listed.
const POSITIONAL = new Set(['x', 'y', 'left', 'top', 'right', 'bottom', 'rect', 'position', 'offset_x', 'offset_y',
  'offsetX', 'offsetY']);

function positionalKeys(value: unknown, where = ''): string[] {
  if (Array.isArray(value)) return value.flatMap((v, i) => positionalKeys(v, `${where}/${String(i)}`));
  if (!isRecord(value)) return [];
  return Object.entries(value).flatMap(([k, v]) => [
    ...(POSITIONAL.has(k) ? [`${where}/${k}`] : []),
    ...positionalKeys(v, `${where}/${k}`),
  ]);
}

describe('TakeLog', () => {
  const report: ProgressReport = {
    frame: 120, fps: 60, dupFrames: 0, dropFrames: 1, outTimeUs: 2_000_000, speed: '   1x', progress: 'continue',
  };
  const event: HostEvent = { method: 'editor.closed', params: { byUser: true } };
  const recorderArgs = ['-hide_banner', '-f', 'lavfi', '-i',
    'ddagrab=output_idx=0:framerate=60:draw_mouse=0:video_size=600x400:offset_x=412:offset_y=230'];
  const outputs = [
    { index: 0, deviceName: '\\\\.\\DISPLAY1', width: 2560, height: 1440, primary: true },
    { index: 1, deviceName: '\\\\.\\DISPLAY2', width: 1920, height: 1080, primary: false },
  ];
  const tail = 'frame=  120 fps= 60\r\n[ddagrab @ 000001] "quoted" line\nlast line';

  it('creates nothing until the first line', () => {
    const file = path.join(tmp.path, 'take-log.jsonl');
    new TakeLog(file, steppingClock());
    expect(fs.existsSync(file)).toBe(false);
  });

  it('appends one JSON line per call, and every line type round-trips', () => {
    const file = path.join(tmp.path, 'take-log.jsonl');
    const log = new TakeLog(file, steppingClock(1000));
    log.state('idle', 'starting');
    log.tool('C:\\Tools\\ffmpeg.exe', recorderArgs);
    log.window('start', { found: true, matches: 1, client: { x: 412, y: 230, w: 600, h: 400 },
      primary: { left: 0, top: 0, right: 2560, bottom: 1440 }, onPrimary: true, dxgiPrimaryOutput: 0, dpi: 96 });
    log.progress(report);
    log.hostEvent(event);
    log.slatePosition(1, { x: 220, y: 150 }, { width: 160, height: 100 });
    log.outputs(outputs);
    log.stderrTail(tail);

    const lines = logLines(file);
    expect(lines).toEqual([
      { t: 1000, type: 'state', from: 'idle', to: 'starting' },
      { t: 1010, type: 'tool', exe: 'C:\\Tools\\ffmpeg.exe', args: recorderArgs },
      { t: 1020, type: 'window', when: 'start', found: true, matches: 1, width: 600, height: 400, dpi: 96,
        onPrimary: true, dxgiPrimaryOutput: 0 },
      { t: 1030, type: 'progress', ...report },
      { t: 1040, type: 'host_event', method: 'editor.closed', params: { byUser: true } },
      { t: 1050, type: 'slate_position', slateId: 1, position: { x: 220, y: 150 }, size: { width: 160, height: 100 } },
      { t: 1060, type: 'outputs', outputs },
      { t: 1070, type: 'stderr_tail', text: tail },
    ]);
    expect(new Set(lines.map((l) => (isRecord(l) ? l.type : undefined)))).toEqual(new Set([
      'progress', 'state', 'host_event', 'tool', 'window', 'slate_position', 'outputs', 'stderr_tail',
    ]));
  });

  it('appends to an existing log and never rewrites it', () => {
    const file = path.join(tmp.path, 'take-log.jsonl');
    const first = new TakeLog(file, steppingClock(0));
    first.state('idle', 'starting');
    const second = new TakeLog(file, steppingClock(500));
    second.state('starting', 'recording');
    first.state('recording', 'failed');
    expect(logLines(file)).toEqual([
      { t: 0, type: 'state', from: 'idle', to: 'starting' },
      { t: 500, type: 'state', from: 'starting', to: 'recording' },
      { t: 10, type: 'state', from: 'recording', to: 'failed' },
    ]);
    expect(writeSpy).not.toHaveBeenCalled();
  });

  it('a window line built from a measurement with a position holds none (DS9, through measurementForLog)', () => {
    const file = path.join(tmp.path, 'take-log.jsonl');
    const log = new TakeLog(file, steppingClock());
    const m: WindowMeasurement = { found: true, matches: 2, client: { x: 4123, y: 2307, w: 600, h: 400 },
      primary: { left: -1920, top: -77, right: 2560, bottom: 1440 }, onPrimary: false, dxgiPrimaryOutput: null, dpi: 144 };
    log.window('finish', m);
    const text = fs.readFileSync(file, 'utf8');
    const [line] = logLines(file);
    expect(positionalKeys(line)).toEqual([]);
    for (const n of ['4123', '2307', '-1920', '-77', '2560', '1440']) expect(text).not.toContain(n);
    expect(line).toEqual({ t: 1000, type: 'window', when: 'finish', found: true, matches: 2, width: 600, height: 400,
      dpi: 144, onPrimary: false, dxgiPrimaryOutput: null });
  });

  it('only the tool and slate_position lines carry a screen position', () => {
    const file = path.join(tmp.path, 'take-log.jsonl');
    const log = new TakeLog(file, steppingClock());
    log.state('idle', 'starting');
    log.tool('ffmpeg.exe', recorderArgs);
    log.window('start', { found: false, matches: 0 });
    log.progress(report);
    log.hostEvent(event);
    log.slatePosition(2, { x: 10, y: 20 }, { width: 160, height: 100 });
    log.outputs(outputs);
    log.stderrTail(tail);
    for (const line of logLines(file)) {
      const type = isRecord(line) ? line.type : undefined;
      const found = positionalKeys(line);
      if (type === 'slate_position') expect(found).toEqual(['/position', '/position/x', '/position/y']);
      else expect(found, String(type)).toEqual([]);
    }
  });
});
