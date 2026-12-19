// What an attempt writes and records (specs/krate-demo-phase10/spec.md DS1, DS13, FR-027, FR-036, FR-058 to FR-060,
// FR-068, SC-013; plan section 3.5 steps 15 and 16, PD21; tasks.md T040). Every case runs `runSegmentWithRetries` on a
// `RunContext` from `makeRunContext`; the `rollback:` cases first complete a run that records the segment's triple,
// then run the segment again in a second run whose fs seam throws at one named call (by operation and path).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { RunControl } from '../../src/engine/control.ts';
import { nodeEngineFs } from '../../src/engine/fs.ts';
import type { EngineFs } from '../../src/engine/fs.ts';
import { attemptIdOf, readRunRecord, RunJournal } from '../../src/engine/jobs.ts';
import type { RunEvent, RunRecord } from '../../src/engine/jobs.ts';
import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { RunContext, SegmentRunResult } from '../../src/engine/segment.ts';
import type { ProjectManager } from '../../src/project/index.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import type { RunContextOverrides, TestRunContext } from '../helpers/engine-run-context.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p10-records-');
const track = useEngineHarness();

const THE_MASS = 0;
const SEGMENT = 'the_mass';
const SECOND_RUN_ID = '20261219T130000Z-cd34';
const KINDS = ['screen-recording', 'plugin-audio', 'execution-log'] as const;

function at<T>(list: readonly T[], i: number): T {
  const v = list[i];
  if (v === undefined) throw new Error(`no element ${String(i)}`);
  return v;
}

async function context(o: RunContextOverrides = {}): Promise<TestRunContext> {
  const rc = track(await makeRunContext(temp.path, o));
  await prepareTestRun(rc);
  return rc;
}

function runSegment(ctx: RunContext, i: number): Promise<SegmentRunResult> {
  return driveEngine(runSegmentWithRetries(ctx, i));
}

async function runRecord(ctx: RunContext): Promise<RunRecord> {
  await ctx.journal.flush();
  return readRunRecord(fs.readFileSync(ctx.journal.recordPath, 'utf8'));
}

function abs(ctx: RunContext, relative: string): string {
  return path.join(ctx.projectDir, ...relative.split('/'));
}

function targetOf(ctx: RunContext, kind: (typeof KINDS)[number]): string {
  return abs(ctx, expectedPath(kind, SEGMENT));
}

function attemptDirOf(ctx: RunContext, attemptId: string): string {
  return path.join(ctx.projectDir, 'execution', 'segments', SEGMENT, 'attempts', attemptId);
}

/** The three targets' SHA-256 and their three manifest hashes. */
function triple(ctx: RunContext): { files: (string | null)[]; manifest: (string | null)[] } {
  return {
    files: KINDS.map((k) => {
      const file = targetOf(ctx, k);
      return fs.existsSync(file) ? sha256Hex(fs.readFileSync(file)) : null;
    }),
    manifest: KINDS.map((k) => ctx.pm.entries().find((e) => e.kind === k && e.key === SEGMENT)?.sha256 ?? null),
  };
}

function prevFiles(ctx: RunContext): string[] {
  const dirs = [path.dirname(targetOf(ctx, 'screen-recording')), path.dirname(targetOf(ctx, 'execution-log'))];
  return dirs.flatMap((d) => (fs.existsSync(d) ? fs.readdirSync(d) : [])).filter((f) => f.includes('.prev-'));
}

type Op = 'readFile' | 'writeFile' | 'appendFile' | 'rename' | 'mkdir' | 'rm' | 'stat';

/** An fs seam that throws `code` at the calls `when` names (by operation and path), and logs every call's paths. */
function faultFs(when: (op: Op, p: string, to?: string) => string | null, log: string[] = [],
  read?: (p: string, bytes: Uint8Array) => Uint8Array): EngineFs {
  const fail = (op: Op, p: string, to?: string): void => {
    log.push(...(to === undefined ? [p] : [p, to]));
    const code = when(op, p, to);
    if (code !== null) throw Object.assign(new Error(`${code}: ${op} ${p} refused by the test`), { code });
  };
  return {
    readFile: async (p) => {
      fail('readFile', p);
      const bytes = await nodeEngineFs.readFile(p);
      return read === undefined ? bytes : read(p, bytes);
    },
    writeFile: async (p, data, opts) => {
      fail('writeFile', p);
      await nodeEngineFs.writeFile(p, data, opts);
    },
    appendFile: async (p, data) => {
      fail('appendFile', p);
      await nodeEngineFs.appendFile(p, data);
    },
    rename: async (from, to) => {
      fail('rename', from, to);
      await nodeEngineFs.rename(from, to);
    },
    mkdir: async (p) => {
      fail('mkdir', p);
      await nodeEngineFs.mkdir(p);
    },
    rm: async (p) => {
      fail('rm', p);
      await nodeEngineFs.rm(p);
    },
    stat: async (p) => {
      fail('stat', p);
      return nodeEngineFs.stat(p);
    },
  };
}

/** A second run over the same project (its own run id, journal, control and sessions), on `fsSeam` and `pm`. */
async function secondRun(rc: TestRunContext, fsSeam: EngineFs, pm: ProjectManager = rc.ctx.pm): Promise<RunContext> {
  const events: RunEvent[] = [];
  const journal = new RunJournal(rc.ctx.projectDir, SECOND_RUN_ID, fsSeam, rc.ctx.deps.clock, {
    listeners: new Set([(e: RunEvent) => {
      events.push(e);
    }]),
    onError: () => undefined,
  });
  const ctx: RunContext = { ...rc.ctx, deps: { ...rc.ctx.deps, fs: fsSeam }, pm, runId: SECOND_RUN_ID, journal,
    control: new RunControl(), session: null, sessions: [], warnings: [] };
  await journal.update((draft) => {
    draft.mode = 'full';
    draft.segmentIds = ctx.compiled.segments.map((s) => s.id);
    draft.commandLine = ['krate-demo', 'run', ctx.projectDir];
    draft.demoSha256 = ctx.compiled.demoSha256;
    draft.runConfigurationSha256 = ctx.cfgSha256;
  });
  return ctx;
}

/** A first run that completes and records the triple; returns its context and the triple. */
async function firstRun(o: RunContextOverrides = {}): Promise<{ rc: TestRunContext;
  before: ReturnType<typeof triple> }> {
  const rc = await context(o);
  const result = await runSegment(rc.ctx, THE_MASS);
  expect(result.outcome).toBe('completed');
  const before = triple(rc.ctx);
  expect(before.files.every((h) => h !== null)).toBe(true);
  expect(before.files).toEqual(before.manifest);
  return { rc, before };
}

function expectRolledBack(ctx: RunContext, result: SegmentRunResult, before: ReturnType<typeof triple>): void {
  expect(result.outcome).toBe('failed');
  expect(result.failure?.category).toBe('artifact_write_failed');
  expect(at(result.attempts, 0).outcome).toBe('failed');
  expect(triple(ctx)).toEqual(before);
  expect(prevFiles(ctx)).toEqual([]);
}

// ---- SC-013 ------------------------------------------------------------------------------------------------------

describe('records (SC-013)', () => {
  it('manifest after a completed run', async () => {
    const rc = await context();
    for (const i of [0, 1, 2]) expect((await runSegment(rc.ctx, i)).outcome).toBe('completed');
    const status = await rc.ctx.pm.status();
    for (const seg of rc.ctx.compiled.segments) {
      for (const kind of KINDS) {
        const entry = rc.ctx.pm.entries().find((e) => e.kind === kind && e.key === seg.id);
        expect(entry?.path).toBe(expectedPath(kind, seg.id));
        const file = abs(rc.ctx, expectedPath(kind, seg.id));
        expect(entry?.sha256).toBe(sha256Hex(fs.readFileSync(file)));
      }
    }
    const replay = status.lines.filter((e) => (KINDS as readonly string[]).includes(e.kind));
    expect(replay).toHaveLength(9);
    expect(replay.every((e) => e.state === 'current')).toBe(true);
  });

  it('attempt dirs hold record and log', async () => {
    const rc = await context({ capture: { attempts: [{ fail: { at: 'finish', category: 'frames_dropped' } }] } });
    const result = await runSegment(rc.ctx, THE_MASS);
    expect(result.outcome).toBe('completed');
    const [failed, completed] = [at(result.attempts, 0), at(result.attempts, 1)];
    for (const a of [failed, completed]) {
      const dir = attemptDirOf(rc.ctx, a.attemptId);
      for (const f of ['capture-record.json', 'capture-log.jsonl', 'execution-log.json']) {
        expect(fs.existsSync(path.join(dir, f))).toBe(true);
      }
    }
    // The failed attempt's media stay in its directory; the completed attempt's were moved to the targets.
    expect(fs.existsSync(path.join(attemptDirOf(rc.ctx, failed.attemptId), 'screen-recording.mkv'))).toBe(true);
    expect(fs.existsSync(path.join(attemptDirOf(rc.ctx, completed.attemptId), 'screen-recording.mkv'))).toBe(false);
    const record = await runRecord(rc.ctx);
    const attempts = record.segments.find((s) => s.id === SEGMENT)?.attempts ?? [];
    expect(attempts.map((a) => [a.outcome, a.category, a.reason, a.countsAsRetry])).toEqual([
      ['failed', 'capture_failed', 'frames_dropped', false], ['completed', null, null, true]]);
    expect(attempts.map((a) => a.logPath)).toEqual([failed, completed].map((a) =>
      `execution/segments/${SEGMENT}/attempts/${a.attemptId}/execution-log.json`));
    const log = completed.log;
    expect(log?.artifacts.map((a) => [a.kind, a.path])).toEqual([
      ['screen-recording', expectedPath('screen-recording', SEGMENT)],
      ['plugin-audio', expectedPath('plugin-audio', SEGMENT)]]);
  });

  it('failed attempt keeps the earlier triple', async () => {
    // The scripted capture's script runs across both runs: take 1 completes, take 2 fails audio_invalid.
    const { rc, before } = await firstRun({ capture: { attempts: [{},
      { fail: { at: 'finish', category: 'audio_invalid' } }] } });
    const ctx = await secondRun(rc, nodeEngineFs);
    const result = await runSegment(ctx, THE_MASS);
    expect(result.failure).toMatchObject({ category: 'capture_failed', reason: 'audio_invalid' });
    expect(result.attempts).toHaveLength(1);
    expect(triple(ctx)).toEqual(before);
    expect(prevFiles(ctx)).toEqual([]);
  });

  const isMoveIn = (kind: 'screen-recording' | 'plugin-audio') => (ctx: RunContext) =>
    (op: Op, from: string, to?: string): string | null =>
      op === 'rename' && to === targetOf(ctx, kind) && from.includes(`${path.sep}attempts${path.sep}`) ? 'EBUSY' : null;

  it('rollback: first rename EBUSY', async () => {
    const { rc, before } = await firstRun();
    let ctx: RunContext | undefined = undefined;
    const seam = faultFs((op, p, to) => (ctx === undefined ? null : isMoveIn('screen-recording')(ctx)(op, p, to)));
    ctx = await secondRun(rc, seam);
    expectRolledBack(ctx, await runSegment(ctx, THE_MASS), before);
  });

  it('rollback: second (WAV) rename EBUSY', async () => {
    const { rc, before } = await firstRun();
    let ctx: RunContext | undefined = undefined;
    const seam = faultFs((op, p, to) => (ctx === undefined ? null : isMoveIn('plugin-audio')(ctx)(op, p, to)));
    ctx = await secondRun(rc, seam);
    const result = await runSegment(ctx, THE_MASS);
    expectRolledBack(ctx, result, before);
    // The moved-in video went back to the attempt directory.
    expect(fs.existsSync(path.join(attemptDirOf(ctx, at(result.attempts, 0).attemptId), 'screen-recording.mkv')))
      .toBe(true);
  });

  it('rollback: promoted hash differs', async () => {
    const { rc, before } = await firstRun();
    let ctx: RunContext | undefined = undefined;
    const seam = faultFs(() => null, [], (p, bytes) =>
      (ctx !== undefined && p === targetOf(ctx, 'screen-recording') ? Buffer.concat([bytes, Buffer.from('x')]) : bytes));
    ctx = await secondRun(rc, seam);
    expectRolledBack(ctx, await runSegment(ctx, THE_MASS), before);
  });

  it('rollback: log write fails', async () => {
    const { rc, before } = await firstRun();
    let ctx: RunContext | undefined = undefined;
    const seam = faultFs((op, p) => (ctx !== undefined && op === 'writeFile'
      && p.startsWith(`${targetOf(ctx, 'execution-log')}.`) ? 'EIO' : null));
    ctx = await secondRun(rc, seam);
    expectRolledBack(ctx, await runSegment(ctx, THE_MASS), before);
  });

  it('rollback: execution-log record throws', async () => {
    const { rc, before } = await firstRun();
    const pm = rc.ctx.pm;
    const refusing: ProjectManager = {
      get projectDir() {
        return pm.projectDir;
      },
      get pluginModule() {
        return pm.pluginModule;
      },
      entries: () => pm.entries(),
      record: (request) => (request.kind === 'execution-log'
        ? Promise.reject(new Error('execution-log record refused by the test')) : pm.record(request)),
      forget: (ref) => pm.forget(ref),
      status: () => pm.status(),
      trace: (ref) => pm.trace(ref),
    };
    const ctx = await secondRun(rc, nodeEngineFs, refusing);
    expectRolledBack(ctx, await runSegment(ctx, THE_MASS), before);
  });

  it('rollback that fails is a warning', async () => {
    const { rc, before } = await firstRun();
    let ctx: RunContext | undefined = undefined;
    const seam = faultFs((op, p, to) => {
      if (ctx === undefined || op !== 'rename') return null;
      if (isMoveIn('plugin-audio')(ctx)(op, p, to) !== null) return 'EBUSY';
      // Moving the promoted video back to the attempt directory fails too.
      return p === targetOf(ctx, 'screen-recording') && to?.includes(`${path.sep}attempts${path.sep}`) === true
        ? 'EBUSY' : null;
    });
    ctx = await secondRun(rc, seam);
    const result = await runSegment(ctx, THE_MASS);
    expect(result.failure?.category).toBe('artifact_write_failed');
    const log = at(result.attempts, 0).log;
    expect(log?.warnings.map((w) => w.name)).toContain('promotion_rollback_failed');
    expect(ctx.warnings.map((w) => w.name)).toContain('promotion_rollback_failed');
    expect((await runRecord(ctx)).warnings.map((w) => w.name)).toContain('promotion_rollback_failed');
    const status = await ctx.pm.status();
    const states = status.lines.filter((e) => e.key === SEGMENT && (KINDS as readonly string[]).includes(e.kind))
      .map((e) => e.state);
    expect(states.some((s) => s !== 'current')).toBe(true);
    expect(triple(ctx).manifest).toEqual(before.manifest);
  });

  it('every write inside the project', async () => {
    const written: string[] = [];
    const seam = faultFs(() => null, written);
    const rc = await context({ deps: { fs: seam } });
    for (const i of [0, 1, 2]) expect((await runSegment(rc.ctx, i)).outcome).toBe('completed');
    expect(written.length).toBeGreaterThan(0);
    for (const p of written) {
      const relative = path.relative(rc.ctx.projectDir, p);
      if (p === rc.ctx.request.hostExe) continue; // read only: the host exe's hash
      expect(relative.startsWith('..') || path.isAbsolute(relative), p).toBe(false);
    }
  });
});

// ---- FR-027 ------------------------------------------------------------------------------------------------------

describe('completion check (FR-027)', () => {
  it('promoted hash mismatch → artifact_write_failed', async () => {
    const renames: string[] = [];
    const seam = faultFs((op, p) => {
      if (op === 'rename') renames.push(p);
      return null;
    });
    const rc = await context({ deps: { fs: seam }, capture: { attempts: [{ onFinish: (record) => {
      if (record.files.video !== null) fs.appendFileSync(record.files.video.path, 'changed after the record\n');
    } }] } });
    const result = await runSegment(rc.ctx, THE_MASS);
    expect(result.outcome).toBe('failed');
    expect(result.failure?.category).toBe('artifact_write_failed');
    expect(result.attempts).toHaveLength(1);
    const attemptId = attemptIdOf(rc.ctx.runId, THE_MASS, 1);
    expect(renames.filter((p) => p.startsWith(attemptDirOf(rc.ctx, attemptId)) && /\.(mkv|wav)$/.test(p))).toEqual([]);
    expect(fs.existsSync(path.join(rc.ctx.projectDir, 'media', 'segments', SEGMENT))).toBe(false);
    expect(rc.ctx.pm.entries().filter((e) => e.key === SEGMENT)).toEqual([]);
  });
});
