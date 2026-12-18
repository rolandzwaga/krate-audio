// FR-040 (`tables`), tasks.md correction 3: the authoring tables over the example snapshot, which Phase 8's
// catalog.json reads (specs/krate-demo-phase7/plan.md section 3.15; tasks.md T024).

import { describe, expect, it } from 'vitest';

import { stepsOf } from '../../src/validator/catalog.ts';
import { createDemoFileValidator } from '../../src/validator/index.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { RULES } from '../../src/validator/rules.ts';
import { tables } from '../../src/validator/tables.ts';
import { ACTION_KINDS, TIMING_CLASS } from '../../src/validator/types.ts';
import { exampleSnapshot } from '../helpers/demo-files.ts';

const snapshot = exampleSnapshot();
const t = tables(snapshot);

describe('tables(exampleSnapshot()).actions', () => {
  it('lists the 22 ACTION_KINDS in order with their timing class', () => {
    expect(t.actions).toHaveLength(22);
    expect(t.actions.map((a) => ({ type: a.type, action: a.action }))).toEqual(
      ACTION_KINDS.map((k) => ({ type: k.type, action: k.action })),
    );
    for (const [i, kind] of ACTION_KINDS.entries()) {
      expect(t.actions[i]?.timingClass).toBe(TIMING_CLASS(kind));
    }
  });

  it('marks select_page and every presentation action unsupported, every other kind supported', () => {
    for (const a of t.actions) {
      const unsupported = a.type === 'select_page' || a.type === 'presentation';
      expect(a.supported, `${a.type}${a.action === undefined ? '' : `/${a.action}`}`).toBe(!unsupported);
    }
    expect(t.actions.filter((a) => !a.supported)).toHaveLength(13);
  });

  it('carries no action member on a kind without one', () => {
    for (const a of t.actions.filter((x) => x.type !== 'midi' && x.type !== 'presentation')) {
      expect(Object.hasOwn(a, 'action')).toBe(false);
    }
  });
});

describe('tables(exampleSnapshot()).limits and .rules', () => {
  it('limits deep-equal LIMITS', () => {
    expect(t.limits).toEqual(LIMITS);
  });

  it('rules list every registry row with id, severity, trigger and fixHint, in registry order', () => {
    expect(t.rules).toEqual(
      RULES.map((r) => ({ id: r.id, severity: r.severity, trigger: r.trigger, fixHint: r.fixHint })),
    );
    expect(t.rules).toHaveLength(56);
  });
});

describe('tables(exampleSnapshot()).catalog', () => {
  it('gives each parameter its id, type, steps, isAutomatable and isReadOnly in snapshot order', () => {
    expect(t.catalog.parameters).toEqual(
      snapshot.authoring.parameters.map((p) => ({
        id: p.id,
        type: p.type,
        steps: stepsOf(p),
        isAutomatable: p.isAutomatable,
        isReadOnly: p.isReadOnly,
      })),
    );
    expect(t.catalog.parameters).toHaveLength(8);
    const cutoff = t.catalog.parameters.find((p) => p.id === 'filter.cutoff');
    expect(cutoff?.steps).toBe('continuous');
    const wave = t.catalog.parameters.find((p) => p.id === 'osc.wave');
    expect(Array.isArray(wave?.steps)).toBe(true);
  });

  it('lists presets, pages, features and patterns as ID lists in snapshot order', () => {
    expect(t.catalog.presets).toEqual(snapshot.authoring.presets.map((p) => p.id));
    expect(t.catalog.pages).toEqual(snapshot.authoring.pages.map((p) => p.id));
    expect(t.catalog.features).toEqual(snapshot.authoring.features.map((f) => f.id));
    expect(t.catalog.patterns).toEqual(snapshot.authoring.patterns.map((p) => p.id));
    for (const list of [t.catalog.presets, t.catalog.pages, t.catalog.features, t.catalog.patterns]) {
      expect(list.length).toBeGreaterThan(0);
    }
  });
});

describe('createDemoFileValidator().tables', () => {
  it('is the same function', () => {
    // toHaveProperty compares by Object.is, and reads the member without separating a method from its object.
    expect(createDemoFileValidator()).toHaveProperty('tables', tables);
  });
});
