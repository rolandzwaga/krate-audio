// SC-023's type-level half and FR-012's seams (specs/krate-demo-phase10/spec.md FR-001, FR-012, FR-013, SC-023; plan
// section 3.1; tasks.md T002): no engine operation but `compile` takes a ValidatedDemo or a CompiledDemo, a RunRequest
// carries neither, and the dependency set is exactly the eight seams (`createNarration` and `onWarning` since
// specs/krate-demo-phase14/plan.md section 3.6). The `expectTypeOf` lines are checked by
// `npm run typecheck` (tsc reads tests/); vitest runs the file so the case is listed.

import { describe, expectTypeOf, it } from 'vitest';

import type { ExitCode } from '../../src/cli/run.ts';
import type { CompiledDemo, CompileOptions } from '../../src/engine/compile.ts';
import type { EngineDeps, ExecutionEngine, RunMode, RunRequest, RunResult } from '../../src/engine/index.ts';
import type { ValidatedDemo } from '../../src/validator/gate.ts';

/** Depth countdown, so a recursive type ends the walk. */
type Prev = [never, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9];

/** `true` (or `boolean`) where `T`, or any part of it reachable through members, parameters, returns, arrays and promises, is assignable to `U`. */
type Walk<T, U, D extends number> = [D] extends [never]
  ? false
  : 0 extends 1 & T
    ? false
    : [T] extends [never]
      ? false
      : T extends U
        ? true
        : T extends PromiseLike<infer P>
          ? Walk<P, U, Prev[D]>
          : T extends (...args: infer A) => infer R
            ? Walk<A[number], U, Prev[D]> | Walk<R, U, Prev[D]>
            : T extends readonly (infer E)[]
              ? Walk<E, U, Prev[D]>
              : T extends object
                ? { [K in keyof T]-?: Walk<T[K], U, Prev[D]> }[keyof T]
                : false;

/** True when `U` is assignable from `T` or from any member, element or parameter of `T` at any depth. */
type DeepContains<T, U> = true extends Walk<T, U, 10> ? true : false;

describe('SC-023 and FR-012: the engine API types', () => {
  it("the walk's own cases", () => {
    expectTypeOf<DeepContains<{ readonly a: { readonly b: readonly ValidatedDemo[] } }, ValidatedDemo>>().toEqualTypeOf<true>();
    expectTypeOf<DeepContains<[(x: CompiledDemo) => void], CompiledDemo>>().toEqualTypeOf<true>();
    expectTypeOf<DeepContains<{ readonly a: string; readonly b: Promise<number> }, ValidatedDemo>>().toEqualTypeOf<false>();
  });

  it('no operation but compile takes a ValidatedDemo or a CompiledDemo (R11)', () => {
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['run']>, ValidatedDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['run']>, CompiledDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['pause']>, ValidatedDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['pause']>, CompiledDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['continue']>, ValidatedDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['continue']>, CompiledDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['abort']>, ValidatedDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['abort']>, CompiledDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['onEvent']>, ValidatedDemo>>().toEqualTypeOf<false>();
    expectTypeOf<DeepContains<Parameters<ExecutionEngine['onEvent']>, CompiledDemo>>().toEqualTypeOf<false>();
  });

  it('a RunRequest carries no validated or compiled member (FR-013)', () => {
    const base = {
      projectDir: 'C:/p', hostExe: 'C:/h.exe', mode: 'full', dryRun: false, env: {}, commandLine: ['run'],
    } as const;
    const plain: RunRequest = base;
    // @ts-expect-error a RunRequest has no `validated` member (R11)
    const withValidated: RunRequest = { ...base, validated: {} };
    // @ts-expect-error a RunRequest has no `compiled` member (R11)
    const withCompiled: RunRequest = { ...base, compiled: {} };
    expectTypeOf(plain).toEqualTypeOf<RunRequest>();
    expectTypeOf(withValidated).toEqualTypeOf<RunRequest>();
    expectTypeOf(withCompiled).toEqualTypeOf<RunRequest>();
  });

  it("compile keeps Phase 7's signature (FR-001)", () => {
    expectTypeOf<ExecutionEngine['compile']>().parameters.toEqualTypeOf<[ValidatedDemo, CompileOptions]>();
  });

  it('EngineDeps is exactly the eight seams (FR-012; Phase 14 FR-026, PD3)', () => {
    expectTypeOf<keyof EngineDeps>().toEqualTypeOf<
      'openHost' | 'createCapture' | 'validate' | 'compile' | 'clock' | 'fs' | 'createNarration' | 'onWarning'
    >();
  });

  it('the run modes, the result kinds and the exit codes (FR-013, FR-062)', () => {
    expectTypeOf<RunMode>().toEqualTypeOf<'full' | 'segments' | 'resume'>();
    expectTypeOf<RunResult['kind']>().toEqualTypeOf<
      'usage' | 'stage1_failed' | 'dry_run' | 'dry_run_refused' | 'lock_held' | 'ran'
    >();
    expectTypeOf<ExitCode>().toEqualTypeOf<0 | 1 | 2 | 3 | 4 | 5 | 6>();
  });
});
