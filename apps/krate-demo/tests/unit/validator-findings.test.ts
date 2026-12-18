// JSON Pointers, findings, PD9's `allowed` lists and DS16's finding order (specs/krate-demo-phase7/spec.md DS16;
// plan 3.6, PD9, PD17; tasks.md T013 and correction 5). Every expectation is written by hand.

import { describe, expect, it } from 'vitest';

import type { Steps } from '../../src/validator/catalog.ts';
import { compareFindings, finding, nearestIds, nearestSteps, reviewItem } from '../../src/validator/findings.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { comparePointers, pointer, resolvePointer } from '../../src/validator/pointer.ts';
import { ruleOf } from '../../src/validator/rules.ts';

const sign = (n: number): number => Math.sign(n);

describe('pointer (RFC 6901)', () => {
  it('encodes ~ as ~0 and / as ~1, each token prefixed by /', () => {
    expect(pointer()).toBe('');
    expect(pointer('segments', 2, 'actions', 0)).toBe('/segments/2/actions/0');
    expect(pointer('a/b', 'c~d', '~/')).toBe('/a~1b/c~0d/~0~1');
  });

  it('resolvePointer on present, absent and array-index tokens', () => {
    const doc = { a: [10, 20], 'b/c': 1, 'd~e': 2, n: null, o: { p: 'q' } };
    expect(resolvePointer(doc, '')).toEqual({ found: true, value: doc });
    expect(resolvePointer(doc, '/a/0')).toEqual({ found: true, value: 10 });
    expect(resolvePointer(doc, '/a/1')).toEqual({ found: true, value: 20 });
    expect(resolvePointer(doc, '/o/p')).toEqual({ found: true, value: 'q' });
    expect(resolvePointer(doc, '/b~1c')).toEqual({ found: true, value: 1 });
    expect(resolvePointer(doc, '/d~0e')).toEqual({ found: true, value: 2 });
    expect(resolvePointer(doc, '/n')).toEqual({ found: true, value: null });
    expect(resolvePointer(doc, '/a/-').found).toBe(false);
    expect(resolvePointer(doc, '/a/01').found).toBe(false);
    expect(resolvePointer(doc, '/a/2').found).toBe(false);
    expect(resolvePointer(doc, '/a/x').found).toBe(false);
    expect(resolvePointer(doc, '/x').found).toBe(false);
    expect(resolvePointer(doc, '/a/0/x').found).toBe(false);
    expect(resolvePointer(doc, '/n/x').found).toBe(false);
    expect(resolvePointer(doc, '/toString').found).toBe(false);
    expect(resolvePointer(doc, 'a').found).toBe(false);
    expect('value' in resolvePointer(doc, '/x')).toBe(false);
  });

  it('comparePointers: integers numerically, a prefix first, other tokens ordinal UTF-16', () => {
    expect(sign(comparePointers('/segments/2', '/segments/10'))).toBe(-1);
    expect(sign(comparePointers('/segments/10', '/segments/2'))).toBe(1);
    expect(comparePointers('/segments/2', '/segments/2')).toBe(0);
    expect(sign(comparePointers('/segments/1', '/segments/1/actions'))).toBe(-1);
    expect(sign(comparePointers('/segments/1/actions', '/segments/1'))).toBe(1);
    expect(sign(comparePointers('', '/a'))).toBe(-1);
    expect(sign(comparePointers('/B', '/a'))).toBe(-1); // 'B' (0x42) before 'a' (0x61)
    expect(sign(comparePointers('/narration', '/segments'))).toBe(-1);
    expect(sign(comparePointers('/a/01', '/a/1'))).toBe(-1); // '01' is not a canonical integer: ordinal
    expect(sign(comparePointers('/a/10', '/a/9a'))).toBe(-1); // one side not an integer: ordinal
    expect(sign(comparePointers('/a/12345678901234567890', '/a/9'))).toBe(1);
  });
});

describe('PD9 nearestIds', () => {
  it('32 or fewer candidates: all, by Levenshtein distance then ordinal UTF-16, no more', () => {
    expect(nearestIds(['xyz', 'abd', 'b', 'abcd', 'ab', 'abc'], 'abc')).toEqual({
      values: ['abc', 'ab', 'abcd', 'abd', 'b', 'xyz'],
    });
    expect(nearestIds(['a', 'B'], 'c')).toEqual({ values: ['B', 'a'] });
    const ids = Array.from({ length: 32 }, (_, i) => `id${String(i).padStart(2, '0')}`);
    const r = nearestIds(ids, 'id05');
    expect('more' in r).toBe(false);
    expect('values' in r && r.values.length).toBe(32);
  });

  it('33 candidates: the 8 nearest plus more 25', () => {
    const ids = Array.from({ length: 33 }, (_, i) => `id${String(i).padStart(2, '0')}`).reverse();
    expect(nearestIds(ids, 'id05')).toEqual({
      values: ['id05', 'id00', 'id01', 'id02', 'id03', 'id04', 'id06', 'id07'],
      more: 25,
    });
  });
});

describe('PD9 nearestSteps', () => {
  it('32 or fewer steps: every step {name?, value} ascending by value, no more', () => {
    const steps: Steps = [
      { name: 'square', normalizedValue: 1 / 3 },
      { name: 'saw', normalizedValue: 0 },
      { name: 'noise', normalizedValue: 1 },
      { name: 'sine', normalizedValue: 2 / 3 },
    ];
    expect(nearestSteps(steps, 0.5)).toEqual({
      steps: [
        { name: 'saw', value: 0 }, { name: 'square', value: 1 / 3 }, { name: 'sine', value: 2 / 3 },
        { name: 'noise', value: 1 },
      ],
    });
    const unnamed: Steps = Array.from({ length: 32 }, (_, k) => ({ normalizedValue: (31 - k) / 31 }));
    const r = nearestSteps(unnamed, 0.5);
    expect(r).toEqual({ steps: Array.from({ length: 32 }, (_, k) => ({ value: k / 31 })) });
    expect('steps' in r && r.steps.every((s) => !('name' in s))).toBe(true);
  });

  it('the 301 steps k / 300: the 8 nearest by |value - offending|, unnamed, more 293', () => {
    const steps: Steps = Array.from({ length: 301 }, (_, k) => ({ normalizedValue: k / 300 }));
    // Distances from 0.501: 150 (0.001), 151 (0.00233), 149 (0.00433), 152 (0.00567), 148 (0.00767), 153 (0.009),
    // 147 (0.011), 154 (0.01233).
    expect(nearestSteps(steps, 0.5 + 1e-3)).toEqual({
      steps: [150, 151, 149, 152, 148, 153, 147, 154].map((k) => ({ value: k / 300 })),
      more: 293,
    });
  });

  it('ties: the lower value first', () => {
    // 33 steps k / 32; 33 / 64 lies exactly between 16 / 32 and 17 / 32 (every number here is exact in binary).
    const steps: Steps = Array.from({ length: 33 }, (_, k) => ({ normalizedValue: k / 32 }));
    expect(nearestSteps(steps, 33 / 64)).toEqual({
      steps: [16, 17, 15, 18, 14, 19, 13, 20].map((k) => ({ value: k / 32 })),
      more: 25,
    });
  });
});

describe('finding and reviewItem', () => {
  it('finding takes severity from the registry and omits value when not given', () => {
    const f = finding('value_out_of_range', '/segments/0/actions/1/value', {
      value: 1.5, allowed: { min: 0, max: 1 }, message: 'value 1.5 is outside 0..1',
    });
    expect(f).toEqual({
      ruleId: 'value_out_of_range', severity: 'error', path: '/segments/0/actions/1/value', value: 1.5,
      allowed: { min: 0, max: 1 }, fixHint: ruleOf('value_out_of_range').fixHint, message: 'value 1.5 is outside 0..1',
    });
    const w = finding('run_differs_from_target', '/targetDurationMs', {
      allowed: { description: 'within 25 %' }, message: 'm', fixHint: 'set targetDurationMs to 9000',
    });
    expect(w.severity).toBe('warning');
    expect(w.fixHint).toBe('set targetDurationMs to 9000');
    expect('value' in w).toBe(false);
    expect('value' in finding('unknown_preset', '/x', { value: 0, allowed: { values: [] }, message: 'm' })).toBe(true);
    expect(finding('unknown_preset', '/x', { value: null, allowed: { values: [] }, message: 'm' }).value).toBeNull();
  });

  it('reviewItem builds severity review with narrationId and reason', () => {
    const r = reviewItem('needs_review', '/narration/0/needsReview', {
      value: { reason: 'unsure' }, allowed: { description: 'd' }, message: 'm', narrationId: 'intro', reason: 'unsure',
    });
    expect(r).toEqual({
      ruleId: 'needs_review', severity: 'review', path: '/narration/0/needsReview', value: { reason: 'unsure' },
      allowed: { description: 'd' }, fixHint: ruleOf('needs_review').fixHint, message: 'm', narrationId: 'intro',
      reason: 'unsure',
    });
    const u = reviewItem('unreferenced_narration', '/narration/1', {
      allowed: { description: 'd' }, message: 'm', narrationId: 'outro',
    });
    expect(u.severity).toBe('review');
    expect(u.narrationId).toBe('outro');
    expect('reason' in u).toBe(false);
    expect('value' in u).toBe(false);
  });
});

describe('DS16 compareFindings', () => {
  const A = { description: 'd' } as const;
  const make = (): Finding[] => [
    finding('change_not_heard', '/segments/0/actions/0', { allowed: A, message: 'm' }),         // quality
    finding('unknown_parameter', '/segments/10/actions/0/parameterId', { allowed: A, message: 'm' }), // semantic
    finding('schema_violation', '/segments/1', { allowed: A, message: 'm' }),                      // schema
    finding('value_out_of_range', '/segments/2/actions/0/value', { allowed: A, message: 'm' }),   // semantic
    finding('not_json', '', { allowed: A, message: 'm' }),                                          // bytes
    finding('schema_version_unsupported', '/schemaVersion', { allowed: A, message: 'm' }),          // version
    finding('noncanonical_name', '/segments/1', { allowed: A, message: 'm' }),                     // schema
    finding('unknown_parameter', '/segments/2/actions/0/parameterId', { allowed: A, message: 'm' }), // semantic
    finding('plugin_mismatch', '/pluginId', { allowed: A, message: 'm' }),                          // semantic
  ];

  it('sorts by phase, then pointer, then rule ID', () => {
    const order = [...make()].sort(compareFindings).map((f) => `${f.ruleId} ${f.path}`);
    expect(order).toEqual([
      'not_json ',
      'schema_version_unsupported /schemaVersion',
      'noncanonical_name /segments/1',
      'schema_violation /segments/1',
      'plugin_mismatch /pluginId',
      'unknown_parameter /segments/2/actions/0/parameterId',
      'value_out_of_range /segments/2/actions/0/value',
      'unknown_parameter /segments/10/actions/0/parameterId',
      'change_not_heard /segments/0/actions/0',
    ]);
    // The order is total over these inputs: the reverse input sorts the same.
    expect([...make()].reverse().sort(compareFindings).map((f) => `${f.ruleId} ${f.path}`)).toEqual(order);
  });

  it('PD17: a semantic-phase schema_violation sorts among the semantic findings and serializes no phase', () => {
    const marker = finding('schema_violation', '/segments/0/actions/70', {
      value: 'm65', allowed: { min: 0, max: 64 }, message: 'm', phase: 'semantic',
    });
    const all = [...make(), marker].sort(compareFindings).map((f) => `${f.ruleId} ${f.path}`);
    expect(all).toEqual([
      'not_json ',
      'schema_version_unsupported /schemaVersion',
      'noncanonical_name /segments/1',
      'schema_violation /segments/1',
      'plugin_mismatch /pluginId',
      'schema_violation /segments/0/actions/70',
      'unknown_parameter /segments/2/actions/0/parameterId',
      'value_out_of_range /segments/2/actions/0/value',
      'unknown_parameter /segments/10/actions/0/parameterId',
      'change_not_heard /segments/0/actions/0',
    ]);
    expect(JSON.parse(JSON.stringify(marker))).toEqual({
      ruleId: 'schema_violation', severity: 'error', path: '/segments/0/actions/70', value: 'm65',
      allowed: { min: 0, max: 64 }, fixHint: ruleOf('schema_violation').fixHint, message: 'm',
    });
    expect(Object.keys(marker)).not.toContain('phase');
  });
});
