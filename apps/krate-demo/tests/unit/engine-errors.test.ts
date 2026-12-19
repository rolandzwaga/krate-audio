// The engine's thrown names and the two widened unions (specs/krate-demo-phase10/plan.md sections 3.9, 3.12; spec
// FR-013, FR-037, FR-077; tasks.md T002 and its correction 8): `EngineErrorName` gains `invalid_request`,
// `run_in_progress` and `invariant`; a run-time finding is `action_failed` or `entry_state_failed`; the project error
// codes gain `E_RUN_CONFIGURATION` (FR-009).

import { describe, expect, expectTypeOf, it } from 'vitest';

import { EngineError } from '../../src/engine/errors.ts';
import type { EngineErrorName } from '../../src/engine/errors.ts';
import type { ProjectErrorCode } from '../../src/project/errors.ts';
import type { RunTimeFinding } from '../../src/validator/findings.ts';

describe('the engine error names (FR-013, FR-077)', () => {
  it('EngineErrorName is the six names', () => {
    expectTypeOf<EngineErrorName>().toEqualTypeOf<
      'not_validated' | 'demo_file_changed' | 'run_configuration_changed' | 'invalid_request' | 'run_in_progress' | 'invariant'
    >();
  });

  it('an EngineError carries its name and message and is an Error', () => {
    const error = new EngineError('invariant', 'm');
    expect(error.name_).toBe('invariant');
    expect(error.message).toBe('m');
    expect(error).toBeInstanceOf(Error);
  });
});

describe('the widened unions (FR-037, FR-009)', () => {
  it("a run-time finding's ruleId is action_failed, entry_state_failed or editor_unavailable (FR-071)", () => {
    expectTypeOf<RunTimeFinding['ruleId']>().toEqualTypeOf<'action_failed' | 'entry_state_failed' | 'editor_unavailable'>();
  });

  it('E_RUN_CONFIGURATION is a project error code', () => {
    expectTypeOf<'E_RUN_CONFIGURATION'>().toExtend<ProjectErrorCode>();
  });
});
