// The report schema's `limits` member against DS15's constant (specs/krate-demo-phase7/tasks.md T011; plan section 4,
// "Validation-report schema fragment"; spec DS15, DS16, FR-041): every `LIMITS` key is required and each is an integer,
// so a limit added to `limits.ts` without the schema (or the reverse) fails here.
import fs from 'node:fs';
import { describe, expect, it } from 'vitest';
import { LIMITS } from '../../src/validator/limits.ts';

const SCHEMA_FILE = new URL('../../contracts/validation-report/validation-report.schema.json', import.meta.url);

interface LimitsSchema { readonly required: readonly string[]; readonly properties: Readonly<Record<string, unknown>> }

function limitsSchema(): LimitsSchema {
  const schema = JSON.parse(fs.readFileSync(SCHEMA_FILE, 'utf8')) as { properties: { limits: LimitsSchema } };
  return schema.properties.limits;
}

describe('validation-report limits', () => {
  it('the report schema lists every limit', () => {
    const limits = limitsSchema();
    expect(limits.required).toEqual(Object.keys(LIMITS).sort());
    expect(Object.keys(limits.properties).sort()).toEqual(Object.keys(LIMITS).sort());
    for (const key of Object.keys(LIMITS)) {
      expect(limits.properties[key], key).toEqual({ type: 'integer' });
    }
  });
});
