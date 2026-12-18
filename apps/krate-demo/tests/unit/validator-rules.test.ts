// The rule-fixture harness (specs/krate-demo-phase7/plan.md section 7.2 row `validator-rules.test.ts`, PD4; spec
// FR-070, SC-001, SC-006, SC-011; tasks.md T040 and corrections 7 and 8). Every registry rule has an accept and a
// reject (or, for a review rule, a flagged) fixture under tests/fixtures/demo-files/rules/<ruleId>/, written by the
// family tasks of G7 (T050 to T058): until then the SC-001 cases and the SC-006 case are the documented expected reds.

import { isDeepStrictEqual } from 'node:util';
import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { resolvePointer } from '../../src/validator/pointer.ts';
import { RULES } from '../../src/validator/rules.ts';
import type { RuleDef, RuleId } from '../../src/validator/rules.ts';
import { validatePresentationSchemaShape, validateReportShape } from '../../src/validator/schemas.ts';
import { exampleContext, listRuleFixtureDirs, loadRuleFixture } from '../helpers/demo-files.ts';

type Kind = 'accept' | 'reject' | 'flagged';

/** SC-006 / PD4: the whole list of rules whose finding may carry the root pointer `""` (the file did not parse). */
const ROOT_PATH_RULES: readonly RuleId[] = ['file_too_large', 'not_json'];

const REGISTRY_IDS: ReadonlySet<string> = new Set(RULES.map((r) => r.id));

/** Validates one fixture under its context (correction 8); a supplied presentation schema must be shape-valid. */
function run(ruleId: RuleId, kind: Kind, bytes: Uint8Array): ValidationResult {
  const fixture = loadRuleFixture(ruleId);
  const overrides = fixture.contextFor(kind);
  if (overrides.presentationSchema !== undefined) {
    expect(validatePresentationSchemaShape(overrides.presentationSchema), `${ruleId}/${kind} presentationSchema`).toEqual([]);
  }
  const result = validateDemo(bytes, exampleContext(overrides));
  expect(validateReportShape(result.report), `${ruleId}/${kind} report (SC-011)`).toEqual([]);
  return result;
}

it.each(RULES.map((r) => [r.id, r] as const))('SC-001 %s', (id: RuleId, rule: RuleDef) => {
  const fixture = loadRuleFixture(id);
  expect(fixture.hasContext, `${id}: context.json present exactly when needsContext`).toBe(rule.needsContext);
  expect(fixture.accept, `${id}/accept.json`).toBeDefined();
  expect(fixture.expectPath, `${id}/expect.json`).toBeDefined();
  if (fixture.accept === undefined || fixture.expectPath === undefined) return;

  const accepted = run(id, 'accept', fixture.accept);
  expect(accepted.report.valid, `${id}/accept is valid`).toBe(true);
  expect(accepted.report.findings.filter((f) => f.ruleId === id), `${id}/accept has no ${id} finding`).toEqual([]);
  expect(accepted.report.reviewItems.filter((r) => r.ruleId === id), `${id}/accept has no ${id} review item`).toEqual([]);

  if (rule.severity === 'review') {
    expect(fixture.flagged, `${id}/flagged.json`).toBeDefined();
    if (fixture.flagged === undefined) return;
    const flagged = run(id, 'flagged', fixture.flagged);
    expect(flagged.report.valid, `${id}/flagged is valid`).toBe(true);
    expect(flagged.report.reviewItems.map((r) => `${r.ruleId} ${r.path}`)).toContain(`${id} ${fixture.expectPath}`);
  } else {
    expect(fixture.reject, `${id}/reject.json`).toBeDefined();
    if (fixture.reject === undefined) return;
    const rejected = run(id, 'reject', fixture.reject);
    expect(rejected.report.findings.map((f) => `${f.ruleId} ${f.path}`)).toContain(`${id} ${fixture.expectPath}`);
  }
});

/** The parsed fixture, or undefined when its bytes are not JSON (the `not_json` reject). */
function parsed(bytes: Uint8Array): { readonly doc: unknown } | undefined {
  try {
    return { doc: JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes)) as unknown };
  } catch {
    return undefined;
  }
}

/** The parent of a non-root pointer: everything before its last `/`. */
function parentOf(path: string): string {
  return path.slice(0, path.lastIndexOf('/'));
}

/** SC-006's form of one error or warning finding against the file it was found in; the problems, empty when none. */
function formProblems(f: Finding, bytes: Uint8Array): string[] {
  const where = `${f.ruleId} at "${f.path}"`;
  const problems: string[] = [];
  if (!REGISTRY_IDS.has(f.ruleId)) problems.push(`${where}: not a registry rule`);
  if (f.fixHint.trim() === '') problems.push(`${where}: empty fixHint`);
  // `allowed` is required and closed to PD9's four shapes by the report schema, checked on every report in run().
  if (!Object.hasOwn(f, 'allowed')) problems.push(`${where}: no allowed`);
  if (f.path === '') {
    if (!ROOT_PATH_RULES.includes(f.ruleId)) problems.push(`${where}: the root pointer is only for ${ROOT_PATH_RULES.join(', ')}`);
    return problems;
  }
  const file = parsed(bytes);
  if (file === undefined) return [...problems, `${where}: the file does not parse`];
  const at = resolvePointer(file.doc, f.path);
  if (at.found) {
    if (!Object.hasOwn(f, 'value')) problems.push(`${where}: the member exists but the finding has no value`);
    else if (!isDeepStrictEqual(f.value, at.value)) problems.push(`${where}: value is not the member at the path`);
  } else {
    if (Object.hasOwn(f, 'value')) problems.push(`${where}: a missing member carries a value`);
    if (!resolvePointer(file.doc, parentOf(f.path)).found) problems.push(`${where}: neither the path nor its parent resolves`);
  }
  return problems;
}

describe('SC-006 and the fixture tree', () => {
  it('SC-006 finding form over every fixture finding', () => {
    let rejects = 0;
    let checked = 0;
    const problems: string[] = [];
    for (const rule of RULES) {
      const fixture = loadRuleFixture(rule.id);
      for (const kind of ['accept', 'reject', 'flagged'] as const) {
        const bytes = fixture[kind];
        if (bytes === undefined) continue;
        if (kind === 'reject') rejects += 1;
        for (const f of run(rule.id, kind, bytes).report.findings) {
          if (f.severity !== 'error' && f.severity !== 'warning') continue;
          checked += 1;
          problems.push(...formProblems(f, bytes).map((p) => `${rule.id}/${kind}: ${p}`));
        }
      }
    }
    expect(rejects, 'at least one reject fixture').toBeGreaterThan(0);
    expect(checked).toBeGreaterThan(0);
    expect(problems).toEqual([]);
  });

  it('every fixture directory names a registry rule', () => {
    expect(listRuleFixtureDirs().filter((dir) => !REGISTRY_IDS.has(dir))).toEqual([]);
  });
});
