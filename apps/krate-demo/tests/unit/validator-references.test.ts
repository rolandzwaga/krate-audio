// The references family (specs/krate-demo-phase7/tasks.md T052; spec FR-024, FR-030 `unknown_reference` and
// `unknown_feature`, DS12, ruling S3; plan section 3.10 "References"): presets, pages, patterns and features resolve
// against the catalog of their kind, a `{ catalog }` reference against every catalog ID (plan 3.7 `allIds`), and a
// `{ manual }` anchor is never resolved. Each refusal lists the nearest IDs of the kind (PD9).

import { describe, expect, it } from 'vitest';

import { indexCatalog } from '../../src/validator/catalog.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { nearestIds } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { demoBytes, exampleContext, exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';

const FAMILY: readonly RuleId[] = ['unknown_preset', 'unknown_page', 'unknown_pattern', 'unknown_feature', 'unknown_reference'];

const catalog = indexCatalog(exampleSnapshot());
const WAIT = { type: 'wait', durationMs: 1000 };

/** The references family's findings of a demo file under the default context. */
function familyFindings(doc: unknown): readonly Finding[] {
  return validateDemo(demoBytes(doc), exampleContext()).report.findings.filter((f) => FAMILY.includes(f.ruleId));
}

/** The one finding of `rule`, asserting it is alone in the family. */
function only(doc: unknown, rule: RuleId): Finding {
  const found = familyFindings(doc);
  expect(found.map((f) => `${f.ruleId} ${f.path}`)).toHaveLength(1);
  const f = found[0];
  if (f === undefined || f.ruleId !== rule) throw new Error(`expected one ${rule}, got ${JSON.stringify(found)}`);
  return f;
}

describe('FR-024 presets, pages and patterns', () => {
  it('an unknown entry presetId is unknown_preset at the entry, with the nearest presets', () => {
    const f = only(oneSegmentFile([WAIT], { segment: { entry: { presetId: 'preset.bass.rund' } } }), 'unknown_preset');
    expect(f.path).toBe('/segments/0/entry/presetId');
    expect(f.value).toBe('preset.bass.rund');
    expect(f.allowed).toEqual({ values: ['preset.bass.round', 'preset.pad.wide'] });
    expect(f.message).toContain('preset.bass.rund');
  });

  it('an unknown load_preset presetId is unknown_preset at the action', () => {
    const f = only(oneSegmentFile([{ type: 'load_preset', presetId: 'preset.pad.wid' }, WAIT]), 'unknown_preset');
    expect(f.path).toBe('/segments/0/actions/0/presetId');
    expect(f.allowed).toEqual({ values: ['preset.pad.wide', 'preset.bass.round'] });
  });

  it('known presets in the entry and in an action are accepted', () => {
    const doc = oneSegmentFile([{ type: 'load_preset', presetId: 'preset.bass.round' }, WAIT], {
      segment: { entry: { presetId: 'preset.pad.wide' } },
    });
    expect(familyFindings(doc)).toEqual([]);
  });

  it('a select_page of an unknown page is unknown_page at its pageId', () => {
    const f = only(oneSegmentFile([{ type: 'select_page', pageId: 'page.filtr' }, WAIT]), 'unknown_page');
    expect(f.path).toBe('/segments/0/actions/0/pageId');
    expect(f.value).toBe('page.filtr');
    expect(f.allowed).toEqual({ values: ['page.filter', 'page.main'] });
  });

  it('a select_page of a known page has no unknown_page', () => {
    expect(familyFindings(oneSegmentFile([{ type: 'select_page', pageId: 'page.main' }, WAIT]))).toEqual([]);
  });

  it('an entry pageId is resolved like a select_page: unknown_page at the entry, none for a known page', () => {
    const entry = (pageId: string): unknown => oneSegmentFile([WAIT], { segment: { entry: { pageId } } });
    const f = only(entry('page.filtr'), 'unknown_page');
    expect(f.path).toBe('/segments/0/entry/pageId');
    expect(f.value).toBe('page.filtr');
    expect(f.allowed).toEqual({ values: ['page.filter', 'page.main'] });
    expect(familyFindings(entry('page.filter'))).toEqual([]);
  });

  it('a play_pattern of an unknown pattern is unknown_pattern at its patternId', () => {
    const doc = oneSegmentFile([{ type: 'midi', action: 'play_pattern', patternId: 'pattern.low_puls' }, { type: 'wait', durationMs: 3000 }]);
    const f = only(doc, 'unknown_pattern');
    expect(f.path).toBe('/segments/0/actions/0/patternId');
    expect(f.value).toBe('pattern.low_puls');
    expect(f.allowed).toEqual({ values: ['pattern.low_pulse', 'pattern.chord_stab'] });
  });

  it('a play_pattern of a known pattern has no unknown_pattern', () => {
    const doc = oneSegmentFile([{ type: 'midi', action: 'play_pattern', patternId: 'pattern.low_pulse' }, { type: 'wait', durationMs: 3000 }]);
    expect(familyFindings(doc)).toEqual([]);
  });
});

describe('FR-030 features and references', () => {
  it('an unknown featureIds entry is unknown_feature at that entry', () => {
    const f = only(oneSegmentFile([WAIT], { segment: { featureIds: ['feature.oscillator', 'feature.filtr'] } }), 'unknown_feature');
    expect(f.path).toBe('/segments/0/featureIds/1');
    expect(f.value).toBe('feature.filtr');
    expect(f.allowed).toEqual({ values: ['feature.filter', 'feature.oscillator'] });
  });

  it('a { catalog } reference to a scenario hint is accepted (allIds)', () => {
    const doc = oneSegmentFile([WAIT], { narration: { references: [{ catalog: 'hint.filter_sweep' }] } });
    expect(familyFindings(doc)).toEqual([]);
  });

  it('S3: a { manual } anchor is never resolved, whether or not the manual has it', () => {
    const doc = oneSegmentFile([WAIT], {
      segment: { documentationReferences: [{ manual: 'no-such-section' }] },
      narration: { references: [{ manual: 'filter-section' }] },
    });
    expect(familyFindings(doc)).toEqual([]);
  });

  it('a { catalog: "filter.cutof" } narration reference is unknown_reference with the nearest catalog IDs', () => {
    const f = only(oneSegmentFile([WAIT], { narration: { references: [{ catalog: 'filter.cutof' }] } }), 'unknown_reference');
    expect(f.path).toBe('/narration/0/references/0/catalog');
    expect(f.value).toBe('filter.cutof');
    expect(f.allowed).toEqual(nearestIds([...catalog.allIds], 'filter.cutof'));
    // Every catalog ID of every kind is a candidate (17 in the example, below the cut of PD9), the nearest first.
    if (!('values' in f.allowed)) throw new Error('values expected');
    expect(f.allowed.values).toEqual(expect.arrayContaining(['hint.filter_sweep', 'preset.pad.wide', 'pattern.low_pulse']));
    expect(f.allowed.values).toHaveLength(17);
    expect(f.allowed.values[0]).toBe('filter.cutoff');
    expect(f.allowed.more).toBeUndefined();
  });

  it('a segment documentationReferences entry is resolved the same way', () => {
    const f = only(oneSegmentFile([WAIT], { segment: { documentationReferences: [{ manual: 'filter' }, { catalog: 'page.mian' }] } }), 'unknown_reference');
    expect(f.path).toBe('/segments/0/documentationReferences/1/catalog');
    expect(f.value).toBe('page.mian');
  });

  it('PD8: a reference the schema refuses is not resolved', () => {
    const doc = oneSegmentFile([WAIT], { narration: { references: [{ catalog: 'filter.cutof', manual: 'filter' }] } });
    const report = validateDemo(demoBytes(doc), exampleContext()).report;
    expect(report.findings.map((f) => `${f.ruleId} ${f.path}`)).toContain('schema_violation /narration/0/references/0');
    expect(report.findings.filter((f) => FAMILY.includes(f.ruleId))).toEqual([]);
  });
});
