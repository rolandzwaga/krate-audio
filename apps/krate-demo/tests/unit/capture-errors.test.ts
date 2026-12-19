// The capture controller's two error classes: specs/krate-demo-phase9/plan.md PD4 and section 3.2 (`errors.ts`);
// tasks.md T002 (correction 7). Refusals are caller mistakes thrown before any state changes; a failed take is a
// record, carried by `CaptureTakeFailed`.

import { describe, expect, expectTypeOf, it } from 'vitest';

import { CaptureRefusal, CaptureTakeFailed } from '../../src/capture/index.ts';
import type { CaptureRecord } from '../../src/capture/index.ts';

const REFUSAL_NAMES = [
  'take_in_progress',
  'no_take',
  'invalid_configuration',
  'invalid_path',
  'outside_content',
  'window_title_ambiguous',
] as const;

describe('PD4 capture errors', () => {
  it('a CaptureRefusal carries its name and message and is an Error', () => {
    const refusal = new CaptureRefusal('no_take', 'm');
    expect(refusal.name_).toBe('no_take');
    expect(refusal.message).toBe('m');
    expect(refusal).toBeInstanceOf(Error);
    expect(refusal).toBeInstanceOf(CaptureRefusal);
  });

  it.each(REFUSAL_NAMES)('the refusal name %s is accepted', (name) => {
    const refusal = new CaptureRefusal(name, `refused: ${name}`, { detail: name });
    expect(refusal.name_).toBe(name);
    expect(refusal.data).toEqual({ detail: name });
  });

  it('the refusal names are exactly the six of plan section 3.2', () => {
    expectTypeOf<CaptureRefusal['name_']>().toEqualTypeOf<
      | 'take_in_progress'
      | 'no_take'
      | 'invalid_configuration'
      | 'invalid_path'
      | 'outside_content'
      | 'window_title_ambiguous'
    >();
  });

  it('a CaptureTakeFailed keeps its record by identity and names its category', () => {
    // Only the members this case reads; the record's full shape is the schema's (T011, T032), not this file's.
    const partial = { takeId: 'take-1', outcome: 'failed', category: 'recorder_exited' } satisfies Pick<
      CaptureRecord,
      'takeId' | 'outcome' | 'category'
    >;
    const record = partial as unknown as CaptureRecord;
    const failed = new CaptureTakeFailed(record);
    expect(failed.record).toBe(record);
    expect(failed.message).toContain('recorder_exited');
    expect(failed).toBeInstanceOf(Error);
  });
});
