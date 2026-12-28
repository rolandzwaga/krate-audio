// The failed-action outcome (specs/krate-demo-phase7/spec.md DS9, FR-054, SC-005 (6) on a hand-built schedule; plan
// 3.16; tasks.md T023). Every expectation is written by hand from the spec and the plan, never from the code under test.

import { describe, expect, expectTypeOf, it } from 'vitest';

import type { CompiledDemo, CompiledSegment } from '../../src/engine/compile.ts';
import { failureOutcome } from '../../src/engine/failure.ts';
import type { FailureOutcome } from '../../src/engine/failure.ts';

function segment(id: string, index: number, actionCount: number): CompiledSegment {
  return {
    id, index, startTimeMs: index * 10000, actionCount, durationMs: 8000, durationSamples: 384000,
    entry: { parameters: [] }, transitions: [], spans: [], clears: [], midi: [], liveActions: [], markers: [],
    dry: { params: [], notes: [], controllers: [] },
  };
}

/** Two segments: segment 0 with 6 actions, segment 1 with 3. */
function demo(): CompiledDemo {
  return {
    demoSha256: 'a'.repeat(64), snapshotSha256: 'b'.repeat(64),
    runConfiguration: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
    presentationSchema: undefined,
    segments: [segment('intro', 0, 6), segment('filter_sweep', 1, 3)],
  };
}

const CLEANUP = { releaseNotes: true, resetPresentationState: true };

describe('failureOutcome (DS9, FR-054)', () => {
  it('a failed action stops its own segment only; later segments still run', () => {
    const out = failureOutcome(demo(), ['/segments/0/actions/3']);
    expect(out.status).toBe('failed');
    expect(out.segments).toStrictEqual([
      { id: 'intro', runs: true, failedActionIndex: 3, notRunActionIndices: [4, 5], recordingUsable: false },
      { id: 'filter_sweep', runs: true, notRunActionIndices: [], recordingUsable: true },
    ]);
    expect(out.cleanup).toStrictEqual(CLEANUP);
  });

  it('names the failed action by its JSON Pointer in the DS16 finding form', () => {
    const { findings } = failureOutcome(demo(), ['/segments/0/actions/3']);
    expect(findings).toHaveLength(1);
    const f = findings[0];
    expect(f).toMatchObject({ ruleId: 'action_failed', severity: 'error', path: '/segments/0/actions/3' });
    // DS16's member order; `allowed` a description, a fix hint and a message that names the action.
    expect(Object.keys(f ?? {})).toStrictEqual(['ruleId', 'severity', 'path', 'allowed', 'fixHint', 'message']);
    expect(f?.allowed).toStrictEqual({ description: expect.any(String) as unknown });
    expect(f?.fixHint.length).toBeGreaterThan(0);
    expect(f?.message).toContain('/segments/0/actions/3');
  });

  it('keeps its signature and the exact finding (specs/krate-demo-phase12/plan.md section 3.13)', () => {
    expectTypeOf(failureOutcome).toEqualTypeOf<(compiled: CompiledDemo, paths: readonly string[]) => FailureOutcome>();
    expect(failureOutcome(demo(), ['/segments/0/actions/3']).findings).toStrictEqual([{
      ruleId: 'action_failed', severity: 'error', path: '/segments/0/actions/3',
      allowed: { description: 'the action completes at run time (a timed action within its settle time)' },
      fixHint: 'Check that the action\'s target exists in this plugin build and that its settle time is long enough; '
        + 'the segment\'s later actions did not run and its recording is not usable, so replay the run.',
      message: 'The action at /segments/0/actions/3 failed at run time; its segment stopped there and its recording is '
        + 'not usable.',
    }]);
  });

  it('the last action failing leaves nothing not run, and the recording still unusable', () => {
    const out = failureOutcome(demo(), ['/segments/1/actions/2']);
    expect(out.segments[1]).toStrictEqual(
      { id: 'filter_sweep', runs: true, failedActionIndex: 2, notRunActionIndices: [], recordingUsable: false },
    );
    expect(out.segments[0]).toStrictEqual(
      { id: 'intro', runs: true, notRunActionIndices: [], recordingUsable: true },
    );
  });

  it('no failed path: completed, every segment usable, no finding', () => {
    const out = failureOutcome(demo(), []);
    expect(out).toStrictEqual({
      status: 'completed',
      segments: [
        { id: 'intro', runs: true, notRunActionIndices: [], recordingUsable: true },
        { id: 'filter_sweep', runs: true, notRunActionIndices: [], recordingUsable: true },
      ],
      cleanup: CLEANUP,
      findings: [],
    });
  });

  it('two paths in two segments: two findings in pointer order', () => {
    const out = failureOutcome(demo(), ['/segments/1/actions/0', '/segments/0/actions/5']);
    expect(out.status).toBe('failed');
    expect(out.findings.map((f) => f.path)).toStrictEqual(['/segments/0/actions/5', '/segments/1/actions/0']);
    expect(out.segments).toStrictEqual([
      { id: 'intro', runs: true, failedActionIndex: 5, notRunActionIndices: [], recordingUsable: false },
      { id: 'filter_sweep', runs: true, failedActionIndex: 0, notRunActionIndices: [1, 2], recordingUsable: false },
    ]);
  });

  it('a path that is not an action of the compiled demo throws RangeError (a Phase 10 defect)', () => {
    for (const bad of [
      '/segments/0/entry', '/segments/2/actions/0', '/segments/0/actions/6', '/segments/1/actions/3',
      '/segments/00/actions/1', '/segments/0/actions/01', '/segments/0/actions/-1', '/segments/0/actions', '',
      'segments/0/actions/1', '/segments/0/actions/1/args',
    ]) {
      expect(() => failureOutcome(demo(), [bad]), bad).toThrow(RangeError);
    }
  });

  it('a second path in a segment that already stopped throws RangeError (that action never ran)', () => {
    expect(() => failureOutcome(demo(), ['/segments/0/actions/3', '/segments/0/actions/4'])).toThrow(RangeError);
    expect(() => failureOutcome(demo(), ['/segments/0/actions/3', '/segments/0/actions/3'])).toThrow(RangeError);
  });

  it('is deterministic and leaves its inputs unchanged', () => {
    const c = demo();
    const paths = ['/segments/1/actions/1', '/segments/0/actions/0'];
    const first = failureOutcome(c, paths);
    expect(failureOutcome(c, paths)).toStrictEqual(first);
    expect(c).toStrictEqual(demo());
    expect(paths).toStrictEqual(['/segments/1/actions/1', '/segments/0/actions/0']);
  });
});
