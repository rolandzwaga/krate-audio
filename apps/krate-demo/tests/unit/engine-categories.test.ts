// The error model, the retry classes and the exit code (specs/krate-demo-phase10/spec.md DS6, DS7, FR-039, FR-062,
// FR-072; plan section 3.9 and its class table; tasks.md T012; Q1 and Q2 as ruled 2026-12-19). SC-012: every
// FailureCategory is classified exactly once. The retry verdicts: specs/krate-demo-phase12/plan.md section 3.13 (its
// SC-018, FR-050; tasks.md T037). `element_not_measured`: specs/krate-demo-phase23/spec.md FR-028.

import { describe, expect, it, vi } from 'vitest';

import type { FailureCategory } from '../../src/capture/types.ts';
import {
  CAPTURE_CATEGORY_CLASS, classifyCaptureCategory, classifyHostOutcome, retryClassOf, retryVerdictOf, runExitCode,
} from '../../src/engine/categories.ts';
import type { HostFailedReason, RetryClass, RetryVerdict, SegmentFailure } from '../../src/engine/categories.ts';
import type { ContractErrorCode } from '../../src/host/presentation-types.ts';
import type { HostSessionOutcome } from '../../src/host/types.ts';

// The test's own copy of the 26 names (src/capture/types.ts:9-14), so a category the module drops or adds is seen here.
const ALL: readonly FailureCategory[] = [
  'recorder_unavailable', 'host_not_realtime', 'size_mismatch', 'window_off_output', 'settle_too_short',
  'slate_unsupported', 'window_not_visible', 'recorder_start_timeout', 'recorder_exited', 'recorder_stalled',
  'recorder_killed', 'frames_dropped', 'slate_not_found', 'slate_late', 'content_uniform', 'audio_invalid',
  'audio_clipped', 'output_unreadable', 'duration_implausible', 'latency_drift', 'window_closed', 'window_resized',
  'window_moved', 'ui_not_updating', 'host_failed', 'aborted',
];

// Plan section 3.9, "The classes (DS7)".
const CLASSES: { readonly [K in RetryClass]: readonly FailureCategory[] } = {
  retried: [
    'recorder_start_timeout', 'recorder_stalled', 'recorder_exited', 'recorder_killed', 'frames_dropped',
    'slate_not_found', 'slate_late', 'duration_implausible', 'latency_drift', 'window_not_visible', 'ui_not_updating',
    'content_uniform', 'host_failed',
  ],
  never_retried: ['audio_invalid', 'audio_clipped', 'window_closed', 'window_resized', 'window_moved', 'output_unreadable'],
  configuration: [
    'recorder_unavailable', 'host_not_realtime', 'size_mismatch', 'window_off_output', 'settle_too_short',
    'slate_unsupported',
  ],
  mapped: ['aborted'],
};

const sorted = (xs: readonly string[]): string[] => [...xs].sort();

describe('SC-012: every FailureCategory classified (DS7, FR-072)', () => {
  it('the table has exactly the 26 names', () => {
    expect(ALL).toHaveLength(26);
    expect(new Set(ALL).size).toBe(26);
    expect(sorted(Object.keys(CAPTURE_CATEGORY_CLASS))).toEqual(sorted(ALL));
  });

  it('the classes hold 13 / 6 / 6 / 1 with the members of the plan table', () => {
    for (const cls of Object.keys(CLASSES) as RetryClass[]) {
      const members = ALL.filter((c) => CAPTURE_CATEGORY_CLASS[c] === cls);
      expect(sorted(members), cls).toEqual(sorted(CLASSES[cls]));
    }
    expect(CLASSES.retried).toHaveLength(13);
    expect(CLASSES.never_retried).toHaveLength(6);
    expect(CLASSES.configuration).toHaveLength(6);
    expect(CLASSES.mapped).toHaveLength(1);
  });

  it('the classes are disjoint and their union is FailureCategory', () => {
    const union = Object.values(CLASSES).flat();
    expect(new Set(union).size).toBe(union.length);
    expect(sorted(union)).toEqual(sorted(ALL));
  });
});

describe('classifyCaptureCategory (plan section 3.9, error-to-category table)', () => {
  it.each(CLASSES.configuration)('the configuration name %s is precondition_failed(<name>)', (c) => {
    const hostOutcome = vi.fn<() => HostFailedReason>(() => 'crashed');
    const f = classifyCaptureCategory(c, hostOutcome);
    expect(f.category).toBe('precondition_failed');
    expect(f.category === 'precondition_failed' && f.reason).toBe(c);
    expect(hostOutcome).not.toHaveBeenCalled();
  });

  it.each<HostFailedReason>(['crashed', 'hung', 'killed'])('host_failed is host_failed(%s) from the outcome', (o) => {
    const hostOutcome = vi.fn<() => HostFailedReason>(() => o);
    const f = classifyCaptureCategory('host_failed', hostOutcome);
    expect(f.category).toBe('host_failed');
    expect(f.category === 'host_failed' && f.reason).toBe(o);
    expect(hostOutcome).toHaveBeenCalledTimes(1);
  });

  it('aborted is aborted', () => {
    const hostOutcome = vi.fn<() => HostFailedReason>(() => 'crashed');
    expect(classifyCaptureCategory('aborted', hostOutcome).category).toBe('aborted');
    expect(hostOutcome).not.toHaveBeenCalled();
  });

  it.each([...CLASSES.retried.filter((c) => c !== 'host_failed'), ...CLASSES.never_retried])(
    'any other name %s is capture_failed(<name>)', (c) => {
      const hostOutcome = vi.fn<() => HostFailedReason>(() => 'crashed');
      const f = classifyCaptureCategory(c, hostOutcome);
      expect(f.category).toBe('capture_failed');
      expect(f.category === 'capture_failed' && f.reason).toBe(c);
      expect(hostOutcome).not.toHaveBeenCalled();
    });

  it('every result carries a path and a message naming the category', () => {
    for (const c of ALL) {
      const f = classifyCaptureCategory(c, () => 'hung');
      expect(typeof f.path).toBe('string');
      expect(f.message).toContain(c);
    }
  });
});

describe('classifyHostOutcome (Q2)', () => {
  const rows: readonly [HostSessionOutcome, HostFailedReason][] = [
    ['crashed', 'crashed'], ['refused', 'crashed'], ['hung', 'hung'], ['killed', 'killed'],
    ['version_mismatch', 'killed'], ['stopped', 'killed'],
  ];
  it.each(rows)('%s is %s', (o, r) => {
    expect(classifyHostOutcome(o)).toBe(r);
  });
});

describe('retryClassOf (DS7, Q1)', () => {
  const at = { path: '/segments/0', message: 'm' } as const;

  it('host_failed is retried', () => {
    for (const reason of ['crashed', 'hung', 'killed'] as const) {
      expect(retryClassOf({ category: 'host_failed', reason, ...at })).toBe('retried');
    }
  });

  it.each(['entry_state_failed', 'action_failed', 'artifact_write_failed', 'engine_defect'] as const)(
    '%s is never_retried', (category) => {
      expect(retryClassOf({ category, ...at })).toBe('never_retried');
    });

  it('editor_unavailable is never_retried', () => {
    expect(retryClassOf({ category: 'editor_unavailable', reason: 'open', ...at })).toBe('never_retried');
    expect(retryClassOf({ category: 'editor_unavailable', reason: 'close', ...at })).toBe('never_retried');
  });

  it('capture_failed takes its capture class', () => {
    for (const c of [...CLASSES.retried, ...CLASSES.never_retried]) {
      if (c === 'host_failed') continue;
      const f = classifyCaptureCategory(c, () => 'killed');
      expect(retryClassOf(f), c).toBe(CAPTURE_CATEGORY_CLASS[c]);
    }
  });

  it('element_not_measured is a reason of the engine, not a capture category, and is retried', () => {
    const f: SegmentFailure = { category: 'capture_failed', reason: 'element_not_measured', ...at };
    expect(Object.keys(CAPTURE_CATEGORY_CLASS)).not.toContain(f.reason);
    expect(retryClassOf(f)).toBe('retried');
    expect(retryVerdictOf(f)).toBe('retry');
  });

  it('an engine_defect segment counts toward exit 4 like action_failed', () => {
    const exitFor = (f: SegmentFailure): number => runExitCode({
      aborted: false, precondition: false, validationFailed: false, anyFailed: f.category !== 'precondition_failed',
    });
    const defect: SegmentFailure = { category: 'engine_defect', ...at };
    const action: SegmentFailure = { category: 'action_failed', ...at };
    expect(exitFor(defect)).toBe(4);
    expect(exitFor(defect)).toBe(exitFor(action));
    expect(retryClassOf(defect)).toBe(retryClassOf(action));
  });
});

describe('retryVerdictOf (Phase 12 SC-018, FR-050)', () => {
  const at = { path: '/segments/0/actions/1', message: 'm' } as const;
  // The test's own copy of the plan's table; a mapped type, so a new contract code is a type error here too.
  const VERDICTS: { readonly [K in ContractErrorCode]: RetryVerdict } = {
    action_execution_failed: 'retry_once_per_code',
    operation_timeout: 'retry_once_per_code',
    editor_unavailable: 'retry_once_per_code',
    schema_revision_mismatch: 'revalidate_then_retry',
    unknown_element: 'never',
    unsupported_action: 'never',
    invalid_action_arguments: 'never',
    element_unavailable: 'never',
    operation_cancelled: 'never',
    unsupported_api_version: 'never',
  };
  const codes = Object.keys(VERDICTS) as ContractErrorCode[];

  it('covers the ten contract codes', () => {
    expect(codes).toHaveLength(10);
  });

  it.each(codes)('%s: the code decides, for an action and an entry state alike', (code) => {
    for (const category of ['action_failed', 'entry_state_failed'] as const) {
      expect(retryVerdictOf({ category, ...at, contractError: { code } }), category).toBe(VERDICTS[code]);
      expect(retryVerdictOf({ category, ...at, contractError: { code, reason: 'superseded' },
        presentation: { action: 'select', elementId: 'tab.a' } }), category).toBe(VERDICTS[code]);
    }
  });

  it('the code wins over a category that is retried without one', () => {
    expect(retryVerdictOf({ category: 'host_failed', reason: 'crashed', ...at,
      contractError: { code: 'operation_cancelled' } })).toBe('never');
  });

  it.each(['entry_state_failed', 'action_failed', 'artifact_write_failed', 'engine_defect', 'aborted'] as const)(
    '%s without a code is never', (category) => {
      expect(retryVerdictOf({ category, ...at })).toBe('never');
      expect(retryVerdictOf({ category, ...at, presentation: { action: 'select' } })).toBe('never');
    });

  it('host_failed without a code is retry', () => {
    for (const reason of ['crashed', 'hung', 'killed'] as const) {
      expect(retryVerdictOf({ category: 'host_failed', reason, ...at }), reason).toBe('retry');
    }
  });

  it('the category editor_unavailable without a code is never, unlike the contract code of that name', () => {
    for (const reason of ['open', 'close'] as const) {
      expect(retryVerdictOf({ category: 'editor_unavailable', reason, ...at }), reason).toBe('never');
    }
  });

  it('every capture category without a code: retry when its class is retried, else never', () => {
    for (const c of ALL) {
      const expected = CLASSES.retried.includes(c) ? 'retry' : 'never';
      expect(retryVerdictOf(classifyCaptureCategory(c, () => 'killed')), c).toBe(expected);
    }
  });
});

describe('runExitCode: precedence 5, 6, 1, 4, 0 (DS6, FR-062)', () => {
  const rows: { aborted: boolean; precondition: boolean; validationFailed: boolean; anyFailed: boolean }[] = [];
  for (let i = 0; i < 16; i++) {
    rows.push({ aborted: (i & 8) !== 0, precondition: (i & 4) !== 0, validationFailed: (i & 2) !== 0,
      anyFailed: (i & 1) !== 0 });
  }
  const expected = (r: (typeof rows)[number]): number =>
    r.aborted ? 5 : r.precondition ? 6 : r.validationFailed ? 1 : r.anyFailed ? 4 : 0;

  it('covers the 16 combinations', () => {
    expect(new Set(rows.map((r) => JSON.stringify(r))).size).toBe(16);
  });

  it.each(rows)('%o', (r) => {
    expect(runExitCode(r)).toBe(expected(r));
  });

  it('spot rows', () => {
    expect(runExitCode({ aborted: true, precondition: true, validationFailed: true, anyFailed: true })).toBe(5);
    expect(runExitCode({ aborted: false, precondition: true, validationFailed: true, anyFailed: true })).toBe(6);
    expect(runExitCode({ aborted: false, precondition: false, validationFailed: true, anyFailed: true })).toBe(1);
    expect(runExitCode({ aborted: false, precondition: false, validationFailed: false, anyFailed: true })).toBe(4);
    expect(runExitCode({ aborted: false, precondition: false, validationFailed: false, anyFailed: false })).toBe(0);
  });
});
