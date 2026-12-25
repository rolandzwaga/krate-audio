// The narration importer's typed error (specs/krate-demo-phase14/plan.md section 3.1), in the form of EngineError
// (src/engine/errors.ts).

import type { NarrationErrorName } from './index.ts';

export class NarrationError extends Error {
  readonly name_: NarrationErrorName;
  readonly data?: unknown;

  constructor(name: NarrationErrorName, message: string, data?: unknown) {
    super(message);
    this.name = 'NarrationError';
    this.name_ = name;
    this.data = data;
  }
}
