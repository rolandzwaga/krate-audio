import type { ValidatedDemo } from '../validator/gate.ts';
import { compile } from './compile.ts';
import type { CompiledDemo, CompileOptions } from './compile.ts';

/**
 * Demo execution engine: execute validated actions deterministically (roadmap component table,
 * `Krate-demo-roadmap.md:258`). Phase 7 builds its entry point, `compile`, which takes only a validation result bound
 * to the file's hash; Phase 10 defines its operations that run the schedule. Every such operation takes the
 * `ValidatedDemo` and calls `compile` itself; none accepts a `CompiledDemo` from outside this module, so a hand-built
 * or edited schedule never reaches the host (roadmap :2107-2108).
 */
export interface ExecutionEngine {
  readonly component: 'engine';
  compile(validated: ValidatedDemo, options: CompileOptions): Promise<CompiledDemo>;
}

export function createExecutionEngine(): ExecutionEngine {
  return { component: 'engine', compile };
}

export { failureOutcome } from './failure.ts';
