// The execution log, its writer and reader, and its deterministic view (specs/krate-demo-phase10/tasks.md T032; plan
// section 3.10; spec DS12, FR-036, FR-038, FR-069, FR-076, SC-027; PD19). The fixture pair is built here from the
// execution-log contract fixture with the Phase 9 valid capture record (contracts/capture/fixtures/valid/completed.json)
// embedded, through `buildExecutionLog`, so both logs are valid against `urn:krate-demo:execution-log:v1`.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { CaptureRecord } from '../../src/capture/types.ts';
import type { Warning } from '../../src/engine/categories.ts';
import type { CompiledMidi } from '../../src/engine/compile.ts';
import { EngineError } from '../../src/engine/errors.ts';
import {
  buildExecutionLog,
  compareDeterministicViews,
  DETERMINISTIC_VIEW_EXCLUSIONS,
  deterministicView,
  deterministicViewExclusions,
  emptyCleanupRecord,
  type ExecutionLog,
  type ExecutionLogParts,
  readExecutionLog,
  writeExecutionLog,
} from '../../src/engine/execution-log.ts';
import { type EngineFs, nodeEngineFs } from '../../src/engine/fs.ts';
import { validatorFor } from '../../src/engine/schemas.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { RunContext } from '../../src/engine/segment.ts';
import type { NarrationTiming } from '../../src/narration/index.ts';
import { ProjectError } from '../../src/project/index.ts';
import {
  driveEngine, makeRunContext, prepareTestRun, TEST_RUN_CONFIGURATION, useEngineHarness,
} from '../helpers/engine-run-context.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const LOG_FIXTURE = new URL('../../contracts/execution/fixtures/valid/execution-log/completed.json', import.meta.url);
const PRESENTATION_FIXTURE
  = new URL('../../contracts/execution/fixtures/valid/execution-log/presentation.json', import.meta.url);
const CAPTURE_FIXTURE = new URL('../../contracts/capture/fixtures/valid/completed.json', import.meta.url);

/** Plan section 3.10's `DETERMINISTIC_VIEW_EXCLUSIONS` block, in order (DS12's closed list, user rulings 2026-12-19
 * and 2026-12-24) with the three patterns of specs/krate-demo-phase12/plan.md section 4.5. `*[live]` names only the
 * entries with a `live` member. */
const PINNED_EXCLUSIONS: readonly string[] = [
  '/runId', '/attemptId', '/attempt', '/hostSessionNumber', '/startedAt', '/endedAt', '/runRecordPath',
  '/captureRecordPath', '/captureLogPath',
  '/take/takeId', '/take/contentStartSample', '/take/wavStartSample', '/take/startedAt',
  '/uploads/*/atSample', '/uploads/*/result/firstSample', '/uploads/*/result/lastSample',
  '/actions/*/absoluteSample', '/actions/*/started/wallTime', '/actions/*/started/absoluteSample',
  '/actions/*/ended/wallTime', '/actions/*/ended/absoluteSample', '/actions/*/midi/*/absoluteSample',
  '/actions/*[live]/started/sample', '/actions/*[live]/ended/sample',
  '/actions/*/live/presentation/operationId', '/actions/*/live/presentation/completedAt', '/actions/*/live',
  '/presentation/steps/*/at',
  '/hostEvents/*/wallTime', '/hostEvents/*/params/pid',
  '/artifacts/*/sha256',
  '/cleanup/*/at',
  '/capture/takeId', '/capture/failures', '/capture/warnings', '/capture/tools', '/capture/recorder', '/capture/host',
  '/capture/files',
  '/capture/content', '/capture/slates', '/capture/latency', '/capture/markers', '/capture/audio',
  '/capture/notificationState',
  '/capture/outputIdx', '/capture/checks/*/message', '/capture/checks/*/measured',
];

// ---- JSON helpers (test side, independent of the module under test) -----------------------------------------------

function isContainer(value: unknown): value is object {
  return typeof value === 'object' && value !== null;
}

function escapeToken(key: string): string {
  return key.replace(/~/g, '~0').replace(/\//g, '~1');
}

/** Every leaf (a scalar, or an empty object or array) as `[pointer, value]`. */
function leaves(value: unknown, at = ''): [string, unknown][] {
  if (!isContainer(value) || Object.keys(value).length === 0) return [[at, value]];
  return Object.keys(value).flatMap((key) => leaves(Reflect.get(value, key), `${at}/${escapeToken(key)}`));
}

/** True when `pointer` is at or below a member of `root` that `pattern` names (`*` = any key or index). */
function excludedBy(pattern: string, pointer: string, root: unknown): boolean {
  return matches(root, pattern).some((named) => pointer === named || pointer.startsWith(`${named}/`));
}

/** The concrete pointers of `value` that `pattern` names. */
function matches(value: unknown, pattern: string): string[] {
  const walk = (node: unknown, tokens: readonly string[], at: string): string[] => {
    const [head, ...rest] = tokens;
    if (head === undefined) return [at];
    if (!isContainer(node)) return [];
    const keys = head === '*' ? Object.keys(node)
      : head === '*[live]' ? Object.keys(node).filter((k) => Object.hasOwn(Reflect.get(node, k) as object, 'live'))
        : Object.hasOwn(node, head) ? [head] : [];
    return keys.flatMap((key) => walk(Reflect.get(node, key), rest, `${at}/${key}`));
  };
  return walk(value, pattern.split('/').slice(1), '');
}

function setAt(root: unknown, pointer: string, value: unknown): void {
  const tokens = pointer.split('/').slice(1);
  const last = tokens.pop();
  let node = root;
  for (const token of tokens) node = Reflect.get(node as object, token);
  if (!isContainer(node) || last === undefined) throw new Error(`setAt: no parent for ${pointer}`);
  Reflect.set(node, last, value);
}

function deepFreeze<T>(value: T): T {
  if (isContainer(value)) {
    for (const key of Object.keys(value)) deepFreeze(Reflect.get(value, key));
    Object.freeze(value);
  }
  return value;
}

function partsOf(log: ExecutionLog): ExecutionLogParts {
  const copy = structuredClone(log);
  Reflect.deleteProperty(copy, 'schemaVersion');
  return copy;
}

function withChanges(log: ExecutionLog, changes: readonly (readonly [string, unknown])[]): ExecutionLog {
  const copy = structuredClone(log);
  for (const [pointer, value] of changes) setAt(copy, pointer, value);
  return copy;
}

function sha256Hex(bytes: Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

/** The first log of the pair: the contract fixture with the Phase 9 valid capture record, an `editor.closed`, and the
 * `select_page` and `presentation` of the Phase 12 fixture. */
function firstLog(): ExecutionLog {
  const fixture = JSON.parse(fs.readFileSync(LOG_FIXTURE, 'utf8')) as ExecutionLog;
  const presented = JSON.parse(fs.readFileSync(PRESENTATION_FIXTURE, 'utf8')) as Required<ExecutionLog>;
  const capture = JSON.parse(fs.readFileSync(CAPTURE_FIXTURE, 'utf8')) as CaptureRecord;
  const parts = partsOf(fixture);
  return buildExecutionLog({
    ...parts,
    actions: [...parts.actions, ...presented.actions.filter((a) => a.type === 'select_page')],
    presentation: presented.presentation,
    capture,
    hostEvents: [...parts.hostEvents,
      { method: 'editor.closed', wallTime: '2026-12-19T10:01:20.000Z', params: { byUser: false } }],
  });
}

/** The second log: the same segment re-run in a later run, on another session, after a retry. */
function secondLog(first: ExecutionLog): ExecutionLog {
  const runId = '20261220T090000Z-c3d4';
  const attemptId = `${runId}-0-1`;
  const changed = withChanges(first, [
    ['/runId', runId], ['/attemptId', attemptId], ['/attempt', 1], ['/hostSessionNumber', 3],
    ['/startedAt', '2026-12-20T09:01:00.000Z'], ['/endedAt', '2026-12-20T09:01:31.250Z'],
    ['/runRecordPath', `execution/runs/${runId}/run-record.json`],
    ['/captureRecordPath', `execution/runs/${runId}/${attemptId}/capture-record.json`],
    ['/captureLogPath', `execution/runs/${runId}/${attemptId}/capture.log`],
    ['/take/takeId', 'filter-tour.seg01.take07'], ['/take/contentStartSample', 120000], ['/take/wavStartSample', 512],
    ['/take/startedAt', '2026-12-20T09:01:02.400Z'],
    ['/uploads/0/atSample', 120000], ['/uploads/0/result/firstSample', 120000],
    ['/uploads/0/result/lastSample', 216000], ['/uploads/1/atSample', 192000],
    ['/actions/0/absoluteSample', 120000], ['/actions/0/started/wallTime', '2026-12-20T09:01:03.100Z'],
    ['/actions/0/started/absoluteSample', 120000], ['/actions/0/ended/wallTime', '2026-12-20T09:01:04.100Z'],
    ['/actions/0/ended/absoluteSample', 168000], ['/actions/0/midi/0/absoluteSample', 120000],
    ['/actions/0/midi/1/absoluteSample', 168000],
    ['/actions/2/live', { issueSample: 192256, issuedAt: '2026-12-20T09:01:04.512Z', completedAt: '2026-12-20T09:01:04.640Z',
      completionSample: 198400, latenessMs: 5.3, effectiveSample: 192256, delayedBy: 256 }],
    ['/actions/3/live/presentation/operationId', 9],
    ['/actions/3/live/presentation/completedAt', '2026-12-20T09:01:05.640Z'],
    ['/presentation/steps/0/at', '2026-12-20T09:00:59.120Z'], ['/presentation/steps/7/at', '2026-12-20T09:00:59.480Z'],
    ['/hostEvents/0/wallTime', '2026-12-20T09:00:30.000Z'], ['/hostEvents/0/params/pid', 40404],
    ['/hostEvents/1/wallTime', '2026-12-20T09:01:20.500Z'],
    ['/artifacts/0/sha256', '7'.repeat(64)], ['/artifacts/1/sha256', '8'.repeat(64)],
    ['/cleanup/scheduleCleared/at', '2026-12-20T09:01:30.000Z'], ['/cleanup/stateReset/at', '2026-12-20T09:01:30.400Z'],
    ['/capture/takeId', 'filter-tour.seg01.take07'], ['/capture/outputIdx', 1],
    ['/capture/checks/1/message', 'editor window 600 x 400 on output 1; slate capability 1'],
    ['/capture/checks/3/measured', { startDelayMs: 412 }],
  ]);
  return buildExecutionLog(partsOf(changed));
}

// ---- narrationTiming (specs/krate-demo-phase14/spec.md FR-023) ----------------------------------------------------

const VOICE_TIMING: NarrationTiming = {
  narrationSegmentId: 'intro', voiceState: 'current', voiceSha256: '7'.repeat(64), voiceDurationMs: 4250.5,
  source: 'voice',
  holdPoints: [{ actionIndex: 1, marker: null }, { actionIndex: 4, marker: 'filter-open' }, { actionIndex: null, marker: null }],
  holds: [{ actionIndex: 1, holdMs: 1200 }, { actionIndex: null, holdMs: 350 }],
};
const FILE_TIMING: NarrationTiming = {
  narrationSegmentId: 'intro', voiceState: 'missing', source: 'file', reason: 'no_current_voice',
  holdPoints: [{ actionIndex: null, marker: null }], holds: [],
};

function logWith(narrationTiming: NarrationTiming): ExecutionLog {
  return buildExecutionLog({ ...partsOf(firstLog()), narrationTiming });
}

// ---- The cases ----------------------------------------------------------------------------------------------------

describe('execution log: the deterministic view (SC-027, DS12, FR-038)', () => {
  it('deterministicViewExclusions() is the pinned list of plan section 3.10, in order', () => {
    expect(deterministicViewExclusions()).toEqual(PINNED_EXCLUSIONS);
    expect(DETERMINISTIC_VIEW_EXCLUSIONS).toEqual(PINNED_EXCLUSIONS);
  });

  it('the fixture pair is valid and the fixture has a member under every exclusion', () => {
    const first = firstLog();
    const validate = validatorFor('urn:krate-demo:execution-log:v1');
    expect(validate(first), JSON.stringify(validate.errors)).toBe(true);
    expect(validate(secondLog(first)), JSON.stringify(validate.errors)).toBe(true);
    for (const pattern of PINNED_EXCLUSIONS) expect(matches(first, pattern), pattern).not.toEqual([]);
  });

  it('the view is the log without exactly the excluded members', () => {
    const log = firstLog();
    const kept = leaves(log).filter(([pointer]) => !PINNED_EXCLUSIONS.some((p) => excludedBy(p, pointer, log)));
    // A live action's `started` and `ended` lose every member, so the view holds them as empty objects.
    const inLog = new Set(leaves(log).map(([pointer]) => pointer));
    const inView = leaves(deterministicView(log));
    const live = log.actions.flatMap((a, i) => (Object.hasOwn(a, 'live') ? [String(i)] : []));
    expect(live).toEqual(['2', '3']);
    expect(inView.filter(([pointer]) => !inLog.has(pointer)))
      .toEqual(live.flatMap((i) => [[`/actions/${i}/started`, {}], [`/actions/${i}/ended`, {}]]));
    expect(inView.filter(([pointer]) => inLog.has(pointer))).toEqual(kept);
    expect(kept.length).toBeLessThan(leaves(log).length);
  });

  it('two logs that differ only in excluded members have equal views', () => {
    const first = firstLog();
    const second = secondLog(first);
    expect(second).not.toEqual(first);
    expect(deterministicView(second)).toEqual(deterministicView(first));
    expect(compareDeterministicViews(first, second)).toEqual({ equal: true });
  });

  it('every excluded member may differ without changing the view', () => {
    const first = firstLog();
    const changes = PINNED_EXCLUSIONS.flatMap((p) => matches(first, p).map((pointer) => [pointer, 'changed'] as const));
    const changed = withChanges(first, changes);
    expect(leaves(changed)).not.toEqual(leaves(first));
    expect(compareDeterministicViews(first, changed)).toEqual({ equal: true });
  });

  it.each([
    ['/outcome', 'failed'],
    ['/capture/checks/0/name', 'start'],
    ['/capture/checks/0/pass', false],
    ['/capture/checks/3/bar/startTimeoutMs', 20000],
    ['/capture/bars/purity', 0.97],
    ['/entry/baselineSha256', '0'.repeat(64)],
    ['/runConfigurationSha256', '9'.repeat(64)],
  ] as const)('a change of %s gives {equal: false} with that pointer', (pointer, value) => {
    const first = firstLog();
    expect(compareDeterministicViews(first, withChanges(first, [[pointer, value]])))
      .toEqual({ equal: false, pointer });
  });

  it('a live action\'s started and ended samples may differ, a scheduled action\'s may not (lane C10 run 1)', () => {
    const first = firstLog();
    const isLive = first.actions.map((a) => Object.hasOwn(a, 'live'));
    const live = isLive.indexOf(true);
    const scheduled = isLive.indexOf(false);
    expect([live, scheduled]).not.toContain(-1);
    for (const member of ['started/sample', 'ended/sample']) {
      expect(compareDeterministicViews(first, withChanges(first, [[`/actions/${String(live)}/${member}`, 144589]])))
        .toEqual({ equal: true });
      const pointer = `/actions/${String(scheduled)}/${member}`;
      expect(compareDeterministicViews(first, withChanges(first, [[pointer, 144589]]))).toEqual({ equal: false, pointer });
    }
  });

  it('the comparison names the first differing member in member order', () => {
    const first = firstLog();
    const changed = withChanges(first, [['/entry/baselineSha256', '0'.repeat(64)], ['/runConfigurationSha256', '9'.repeat(64)]]);
    expect(compareDeterministicViews(first, changed)).toEqual({ equal: false, pointer: '/runConfigurationSha256' });
    expect(compareDeterministicViews(first, withChanges(first, [['/entry/parameters', []]])))
      .toEqual({ equal: false, pointer: '/entry/parameters/0' });
  });

  it('deterministicView does not mutate its input', () => {
    const log = firstLog();
    const before = JSON.stringify(log);
    deterministicView(log);
    compareDeterministicViews(log, log);
    expect(JSON.stringify(log)).toBe(before);
    const frozen = deepFreeze(structuredClone(log));
    expect(deterministicView(frozen)).toEqual(deterministicView(log));
  });
});

describe('execution log: buildExecutionLog and emptyCleanupRecord', () => {
  it('assembles the members in the schema order with schemaVersion 1', () => {
    const log = firstLog();
    const fixture = JSON.parse(fs.readFileSync(LOG_FIXTURE, 'utf8')) as ExecutionLog;
    expect(log.schemaVersion).toBe(1);
    expect(Object.keys(log)).toEqual([...Object.keys(fixture), 'presentation']);
  });

  it('keeps accepted, transitionCount, firstSample and lastSample only in an upload result (PD19)', () => {
    const parts = partsOf(firstLog());
    const wide = { uploadId: 7, accepted: 12, transitionCount: 1, firstSample: 96000, lastSample: 192000, transitions: [3] };
    const log = buildExecutionLog({ ...parts, uploads: [{ index: 0, actionPaths: [], baseMs: 0,
      atSample: 96000, result: wide }] });
    expect(log.uploads[0]?.result).toEqual({ accepted: 12, transitionCount: 1, firstSample: 96000, lastSample: 192000 });
  });

  it('refuses parts that fail the schema with EngineError(invariant), leaving the parts unchanged', () => {
    const parts = partsOf(firstLog());
    const bad = { ...parts, hostSessionNumber: 0 };
    const before = JSON.stringify(bad);
    const error: unknown = (() => {
      try {
        return buildExecutionLog(bad);
      } catch (e) {
        return e;
      }
    })();
    expect(error).toBeInstanceOf(EngineError);
    expect((error as EngineError).name_).toBe('invariant');
    expect((error as EngineError).message).toContain('/hostSessionNumber');
    expect(JSON.stringify(bad)).toBe(before);
  });

  it('emptyCleanupRecord() has the seven steps not_applicable and validates in a log', () => {
    const empty = emptyCleanupRecord();
    const step = { result: 'not_applicable', at: null };
    expect(empty).toEqual({ scheduleCleared: step, notesReleased: step, captureStopped: step, processStopped: step,
      editorClosed: step, stateReset: step, presentationReset: 'not_applicable' });
    expect(buildExecutionLog({ ...partsOf(firstLog()), cleanup: empty }).cleanup).toEqual(empty);
  });
});

/** nodeEngineFs that records every call by operation and path. */
function recordingFs(overrides: Partial<EngineFs> = {}): { readonly seam: EngineFs; readonly calls: string[] } {
  const calls: string[] = [];
  const base: EngineFs = { ...nodeEngineFs, ...overrides };
  const seam: EngineFs = {
    readFile: (p) => { calls.push(`readFile ${p}`); return base.readFile(p); },
    writeFile: (p, data, opts) => { calls.push(`writeFile ${p}`); return base.writeFile(p, data, opts); },
    appendFile: (p, data) => { calls.push(`appendFile ${p}`); return base.appendFile(p, data); },
    rename: (from, to) => { calls.push(`rename ${from} -> ${to}`); return base.rename(from, to); },
    mkdir: (p) => { calls.push(`mkdir ${p}`); return base.mkdir(p); },
    rm: (p) => { calls.push(`rm ${p}`); return base.rm(p); },
    stat: (p) => { calls.push(`stat ${p}`); return base.stat(p); },
  };
  return { seam, calls };
}

function fsError(code: string): Error {
  return Object.assign(new Error(`${code}: simulated`), { code });
}

describe('execution log: narrationTiming (specs/krate-demo-phase14/spec.md FR-023, SC-008)', () => {
  it('buildExecutionLog writes narrationTiming with source voice', () => {
    const log = logWith(VOICE_TIMING);
    expect(log.narrationTiming).toEqual(VOICE_TIMING);
    expect(readExecutionLog(JSON.stringify(log))).toEqual(log);
  });

  it('buildExecutionLog writes narrationTiming with source file', () => {
    const doesNotFit: Warning = { name: 'narration_does_not_fit', message: 'the narration does not fit', segmentId: 'intro' };
    const log = buildExecutionLog({ ...partsOf(firstLog()), narrationTiming: FILE_TIMING, warnings: [doesNotFit] });
    expect(log.narrationTiming).toEqual(FILE_TIMING);
    expect(log.warnings).toEqual([doesNotFit]);
    expect(readExecutionLog(JSON.stringify(log))).toEqual(log);
  });

  it('a Phase 10 log without narrationTiming still reads', () => {
    const log = readExecutionLog(fs.readFileSync(LOG_FIXTURE, 'utf8'));
    expect(Object.hasOwn(log, 'narrationTiming')).toBe(false);
    // Built again it has no such member either, not one that is undefined.
    expect(Object.hasOwn(buildExecutionLog(partsOf(log)), 'narrationTiming')).toBe(false);
  });

  it('two logs that differ only in narrationTiming differ in the deterministic view', () => {
    const voice = logWith(VOICE_TIMING);
    const longerHold = logWith({ ...VOICE_TIMING, holds: [{ actionIndex: 1, holdMs: 1300 }, { actionIndex: null, holdMs: 350 }] });
    expect(compareDeterministicViews(voice, longerHold)).toEqual({ equal: false, pointer: '/narrationTiming/holds/0/holdMs' });
    expect(compareDeterministicViews(firstLog(), voice)).toEqual({ equal: false, pointer: '/narrationTiming' });
    expect(compareDeterministicViews(voice, logWith(VOICE_TIMING))).toEqual({ equal: true });
  });
});

describe('execution log: MIDI entries (specs/krate-demo-phase25/spec.md FR-048, SC-014)', () => {
  const temp = useTempDir('krate-demo-p25-log-');
  const track = useEngineHarness();

  it('lists the notes, controllers and programs of each action, a ramp with every point that was sent', async () => {
    // The take ends by itself after the upload: the log of a failed attempt lists what was sent too.
    const rc = track(await makeRunContext(temp.path, { cfg: { retries: 0 },
      capture: { attempts: [{ fail: { at: 'recording', category: 'recorder_exited', afterMs: 2000 } }] } }));
    await prepareTestRun(rc);
    // One form of each kind in place of the demo's own MIDI, on the paths of the segment's first actions.
    const midi: readonly CompiledMidi[] = [
      { kind: 'control', type: 'pitchBend', atMs: 0, value: 12288, ramp: { from: 8192, durationMs: 10 },
        path: '/segments/0/actions/0' },
      { kind: 'control', type: 'channelPressure', atMs: 20, value: 96, channel: 3, path: '/segments/0/actions/1' },
      { kind: 'program', atMs: 30, program: 5, path: '/segments/0/actions/2' },
      { kind: 'sequence', atMs: 40, path: '/segments/0/actions/3', steps: [
        { kind: 'event', event: { timeMs: 0, type: 'noteOn', note: 36, velocity: 100 } },
        { kind: 'event', event: { timeMs: 10, type: 'controlChange', controller: 64, value: 127 } },
        { kind: 'event', event: { timeMs: 20, type: 'noteOff', note: 36 } }] },
    ];
    const ctx: RunContext = { ...rc.ctx, compiled: { ...rc.ctx.compiled,
      segments: rc.ctx.compiled.segments.map((s) => (s.index === 0 ? { ...s, midi } : s)) } };
    const result = await driveEngine(runSegmentWithRetries(ctx, 0));
    expect(result.failure?.category).toBe('capture_failed');
    const log = result.attempts[0]?.log;
    const cs = log?.take?.contentStartSample ?? Number.NaN;
    const entry = (type: string, members: object, sample: number, channel = 0): object =>
      ({ type, ...members, channel, sample, absoluteSample: cs + sample });

    // 10 ms are 480 samples, with a point every 64 at a block size of 256 (rampPointStep).
    expect(TEST_RUN_CONFIGURATION.process).toMatchObject({ sampleRate: 48000, blockSize: 256 });
    const ramp = [[0, 8192], [64, 8738], [128, 9284], [192, 9830], [256, 10377], [320, 10923], [384, 11469], [448, 12015],
      [480, 12288]] as const;
    expect(log?.actions.map((a) => a.midi)).toEqual([
      ramp.map(([sample, value]) => entry('pitchBend', { value }, sample)),
      [entry('channelPressure', { value: 96 }, 960, 3)],
      [entry('programChange', { program: 5 }, 1440)],
      [entry('noteOn', { note: 36, velocity: 100 }, 1920), entry('controlChange', { controller: 64, value: 127 }, 2400),
        entry('noteOff', { note: 36, velocity: 0 }, 2880)],
      undefined, undefined, undefined,
    ]);

    // The log holds what the host was sent, entry for entry.
    const sent = rc.host.sessions[0]?.uploads.flatMap((u) => u.entries.filter((e) => e.kind !== 'param')
      .map((e) => [e.kind, Number(u.baseSample) + Number(e.sample)]));
    expect(log?.actions.flatMap((a) => a.midi ?? []).map((e) => [e.type, e.absoluteSample])).toEqual(sent);
    expect(readExecutionLog(JSON.stringify(log))).toEqual(log);
  });

  it('SC-014 every committed execution log still validates', () => {
    for (const [phase, atLeast] of [[10, 24], [12, 6], [14, 8]] as const) {
      const root = path.join(import.meta.dirname, '..', '..', '..', '..', 'specs', `krate-demo-phase${String(phase)}`,
        'evidence', 'records');
      const files = fs.readdirSync(root, { recursive: true, encoding: 'utf8' })
        .filter((f) => f.endsWith('execution-log.json'));
      expect(files.length, `phase ${String(phase)}`).toBeGreaterThanOrEqual(atLeast);
      const types = files.flatMap((f) => readExecutionLog(fs.readFileSync(path.join(root, f), 'utf8')).actions)
        .flatMap((a) => a.midi ?? []).map((e) => e.type);
      expect(types, `phase ${String(phase)}`).toContain('noteOn');
    }
  });
});

describe('execution log: write and read (FR-036, FR-069)', () => {
  const temp = useTempDir('krate-demo-p10-log-');

  it('writes 2-space JSON with one trailing newline through a .tmp-<pid> file and returns its SHA-256', async () => {
    const log = firstLog();
    const file = path.join(temp.path, 'execution-log.json');
    const tmp = `${file}.tmp-${String(process.pid)}`;
    const { seam, calls } = recordingFs();
    const sha = await writeExecutionLog(file, log, seam);
    expect(calls).toEqual([`writeFile ${tmp}`, `rename ${tmp} -> ${file}`]);
    const bytes = fs.readFileSync(file);
    const text = bytes.toString('utf8');
    expect(text).toBe(`${JSON.stringify(log, null, 2)}\n`);
    expect(text.endsWith('}\n')).toBe(true);
    expect(sha).toBe(sha256Hex(bytes));
    expect(fs.existsSync(tmp)).toBe(false);
  });

  it('retries a transient rename failure', async () => {
    const file = path.join(temp.path, 'execution-log.json');
    let failures = 1;
    const { seam } = recordingFs({
      rename: (from, to) => {
        if (failures > 0) {
          failures -= 1;
          return Promise.reject(fsError('EBUSY'));
        }
        return nodeEngineFs.rename(from, to);
      },
    });
    await writeExecutionLog(file, firstLog(), seam);
    expect(fs.existsSync(file)).toBe(true);
  });

  it('a rename that keeps failing rejects E_WRITE_FAILED and removes the temporary file', async () => {
    const file = path.join(temp.path, 'execution-log.json');
    const { seam } = recordingFs({ rename: () => Promise.reject(fsError('ENOSPC')) });
    const error: unknown = await writeExecutionLog(file, firstLog(), seam).catch((e: unknown) => e);
    expect(error).toBeInstanceOf(ProjectError);
    expect(fs.readdirSync(temp.path)).toEqual([]);
  });

  it('a log that fails its schema rejects EngineError(invariant) and writes nothing', async () => {
    const file = path.join(temp.path, 'execution-log.json');
    const bad = { ...firstLog(), hostSession: { number: 1 } };
    const { seam, calls } = recordingFs();
    const error: unknown = await writeExecutionLog(file, bad, seam).catch((e: unknown) => e);
    expect(error).toBeInstanceOf(EngineError);
    expect((error as EngineError).name_).toBe('invariant');
    expect(calls).toEqual([]);
    expect(fs.readdirSync(temp.path)).toEqual([]);
  });

  it('readExecutionLog reads back what writeExecutionLog wrote', async () => {
    const log = firstLog();
    const file = path.join(temp.path, 'execution-log.json');
    await writeExecutionLog(file, log, nodeEngineFs);
    expect(readExecutionLog(fs.readFileSync(file, 'utf8'))).toEqual(log);
  });

  it('readExecutionLog refuses schemaVersion 2 by name before the schema', () => {
    const text = JSON.stringify({ ...firstLog(), schemaVersion: 2, hostSession: { number: 1 } });
    const error: unknown = (() => {
      try {
        return readExecutionLog(text);
      } catch (e) {
        return e;
      }
    })();
    expect(error).toBeInstanceOf(EngineError);
    expect((error as EngineError).name_).toBe('invariant');
    expect((error as EngineError).message).toContain('schemaVersion 2, this build reads 1');
    expect((error as EngineError).message).not.toContain('hostSession');
  });

  it('readExecutionLog refuses a log with a hostSession member, and text that is not JSON', () => {
    const refusal = (text: string): EngineError => {
      try {
        readExecutionLog(text);
      } catch (e) {
        if (e instanceof EngineError) return e;
        throw e;
      }
      throw new Error('readExecutionLog accepted the text');
    };
    const withSession = refusal(JSON.stringify({ ...firstLog(), hostSession: { number: 1 } }));
    expect(withSession.name_).toBe('invariant');
    expect(withSession.message).toContain('hostSession');
    expect(refusal('{ not json').name_).toBe('invariant');
    expect(refusal('[]').name_).toBe('invariant');
  });
});
