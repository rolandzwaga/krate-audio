// The engine's typed error (specs/krate-demo-phase7/plan.md section 3.16, PD20; spec FR-051 to FR-055), in the form of
// HostAdapterError (src/host/errors.ts:28-38). Phase 10 adds `invalid_request` (FR-077), `run_in_progress` (FR-013)
// and `invariant` (specs/krate-demo-phase10/plan.md section 3.12); DS6 categories are values, never thrown names.

export type EngineErrorName =
  | 'not_validated' | 'demo_file_changed' | 'run_configuration_changed'
  | 'invalid_request' | 'run_in_progress' | 'invariant';

export class EngineError extends Error {
  readonly name_: EngineErrorName;
  readonly data?: unknown;

  constructor(name: EngineErrorName, message: string, data?: unknown) {
    super(message);
    this.name = 'EngineError';
    this.name_ = name;
    this.data = data;
  }
}
