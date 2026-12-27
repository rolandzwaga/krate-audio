// The demo types (specs/krate-demo-phase22/spec.md FR-001, FR-002, SC-001): one list in the code, and the schema's enum
// and the table of FORMAT.md hold the same types. AUTHORING.md and GUIDE.md have their own tests. No type limits the
// length of a demonstration (FR-003, SC-002).

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { DEMO_TYPES, IN_DEPTH_TYPES } from '../../src/validator/demo-types.ts';
import type { DemoType } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { exampleContext } from '../helpers/demo-files.ts';
import { typeDemo } from '../helpers/type-demos.ts';
import { typesInTable } from '../helpers/type-table.ts';

const read = (file: string): string => fs.readFileSync(fileURLToPath(new URL(`../../${file}`, import.meta.url)), 'utf8');
const FORMAT = read('authoring/FORMAT.md');
const HEADING = 'Demo types';

// FR-001's table, by hand.
const EIGHT = [
  'short_feature_walkthrough', 'product_overview', 'full_feature_walkthrough', 'feature_deep_dive', 'preset_showcase',
  'sound_design_tutorial', 'promotional_clip', 'feature_update',
];

function schemaEnum(): unknown {
  const schema = JSON.parse(read('contracts/demo-file/demo-file.schema.json')) as { properties: { demoType: { enum: unknown } } };
  return schema.properties.demoType.enum;
}

/** Throws when the enum or the table under "Demo types" is not DEMO_TYPES, in order. */
function requireOneTable(types: unknown, markdown: string): void {
  expect(types, 'the schema').toEqual(DEMO_TYPES);
  expect(typesInTable(markdown, HEADING), 'FORMAT.md').toEqual(DEMO_TYPES);
}

/** FORMAT.md with the table row of `type` changed; the row must be there. */
function withRow(type: string, change: (row: string) => string): string {
  const row = FORMAT.split(/\r?\n/).find((line) => line.startsWith(`| \`${type}\` |`));
  if (row === undefined) throw new Error(`FORMAT.md has no row of ${type}`);
  return FORMAT.replace(row, () => change(row));
}

describe('SC-001 one table', () => {
  it('DEMO_TYPES is the list of FR-001', () => {
    expect(DEMO_TYPES).toEqual(EIGHT);
  });

  it('the in-depth types are feature_deep_dive and sound_design_tutorial', () => {
    expect([...IN_DEPTH_TYPES]).toEqual(['feature_deep_dive', 'sound_design_tutorial']);
  });

  it('the schema enum and the table of FORMAT.md equal it, and the table names no length', () => {
    requireOneTable(schemaEnum(), FORMAT);
  });

  it('planted: a ninth enum value', () => {
    expect(() => { requireOneTable([...DEMO_TYPES, 'long_tour'], FORMAT); }).toThrow(/the schema/);
  });

  it.each(EIGHT)('planted: no row of %s', (type) => {
    const lines = FORMAT.split(/\r?\n/).filter((line) => !line.startsWith(`| \`${type}\` |`));
    expect(() => { requireOneTable(schemaEnum(), lines.join('\n')); }).toThrow(/FORMAT\.md/);
  });

  it.each(['Lasts 60 s.', 'At most two minutes.', 'From 30 to 90 seconds.', 'About 1:30 long.', 'Up to 90000 ms.'])(
    'planted: a row that says "%s"',
    (text) => {
      const planted = withRow('promotional_clip', (row) => row.replace(/ \|$/, ` ${text} |`));
      expect(planted).toContain(text);
      expect(() => { requireOneTable(schemaEnum(), planted); }).toThrow(/promotional_clip names a length/);
    },
  );
});

describe('SC-002 no length limit', () => {
  const LENGTH_RULES: readonly string[] = ['duration_out_of_limits', 'run_differs_from_target'];
  const TYPES: readonly (DemoType | undefined)[] = [...DEMO_TYPES, undefined];

  const reportOf = (type: DemoType | undefined, runMs: number): ValidationReport =>
    validateDemo(new TextEncoder().encode(JSON.stringify(typeDemo(type, runMs, 'none'))), exampleContext()).report;
  const lengthFindings = (report: ValidationReport): readonly (readonly [string, string])[] =>
    report.findings.filter((f) => LENGTH_RULES.includes(f.ruleId)).map((f) => [f.ruleId, f.path] as const);

  it.each(TYPES.flatMap((type) => [1000, 601_000, 7_680_000].map((runMs) => [type ?? 'no type', runMs, type] as const)))(
    'no length limit: %s, a run of %i ms',
    (_name, runMs, type) => {
      const report = reportOf(type, runMs);
      expect(lengthFindings(report)).toEqual([]);
      expect(report.valid).toBe(true); // so the rules about lengths were reached
    },
  );

  it.each(TYPES.map((type) => [type ?? 'no type', type] as const))(
    'no length limit: %s, a run and a target of 7680001 ms are refused by the general maximum',
    (_name, type) => {
      expect(lengthFindings(reportOf(type, 7_680_001))).toEqual([
        ['duration_out_of_limits', '/segments/63/startTimeMs'],
        ['duration_out_of_limits', '/targetDurationMs'],
      ]);
    },
  );

  it('no length limit: the longest run and target are the most segments of the longest length', () => {
    const product = LIMITS.segmentsMax * LIMITS.segmentDurationMsMax;
    expect(product).toBe(7_680_000);
    expect(LIMITS.runDurationMsMax).toBe(product);
    expect(LIMITS.targetDurationMsMax).toBe(product);
  });
});

describe('typesInTable', () => {
  const TABLE = '| Type | What it is for |\n|---|---|\n| `a_b` | One. |\n| `c` | Two. |\n';

  it('reads the table under a heading of any level, with either line end', () => {
    expect(typesInTable(`## X\n\n${TABLE}\n## Y\n`, 'X')).toEqual(['a_b', 'c']);
    expect(typesInTable(`#### X\n${TABLE}`.replaceAll('\n', '\r\n'), 'X')).toEqual(['a_b', 'c']);
  });

  it.each([
    ['no heading', TABLE, /no heading "X"/],
    ['a table under the next heading only', `## X\n\n## Y\n${TABLE}`, /no table under "X"/],
    ['another header', `## X\n${TABLE.replace('What it is for', 'Length')}`, /does not start with/],
    ['an ID without backticks', `## X\n${TABLE.replace('`c`', 'c')}`, /not a type/],
    ['no description', `## X\n${TABLE.replace('Two.', '')}`, /not a type/],
    ['a third cell', `## X\n${TABLE.replace('Two. |', 'Two. | 3 |')}`, /not a type/],
  ])('refuses %s', (_name, markdown, message) => {
    expect(() => typesInTable(markdown, 'X')).toThrow(message);
  });
});
