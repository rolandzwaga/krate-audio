// The capture controller's errors (specs/krate-demo-phase9/plan.md section 3.2 `errors.ts`; PD4). Caller mistakes are
// refusals, thrown before any state changes and before any file is written; a take-ending failure is a record, and
// `start` rejects with `CaptureTakeFailed` carrying it.

import type { CaptureRecord } from './types.ts';

/** PD4's six refusal names. They are not FR-053 categories and never reach a record. */
export type CaptureRefusalName =
  | 'take_in_progress' | 'no_take' | 'invalid_configuration' | 'invalid_path' | 'outside_content'
  | 'window_title_ambiguous';

export class CaptureRefusal extends Error {
  readonly name_: CaptureRefusalName;
  readonly data?: unknown;

  constructor(name: CaptureRefusalName, message: string, data?: unknown) {
    super(message);
    this.name = 'CaptureRefusal';
    this.name_ = name;
    this.data = data;
  }
}

export class CaptureTakeFailed extends Error {
  readonly record: CaptureRecord;

  constructor(record: CaptureRecord) {
    super(`capture take ${record.takeId} failed: ${record.category ?? 'no category'}`);
    this.name = 'CaptureTakeFailed';
    this.record = record;
  }
}
