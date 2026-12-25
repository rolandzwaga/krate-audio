// The presentation members of the execution log (specs/krate-demo-phase12/tasks.md T019; plan section 4.5; FR-037,
// FR-047, FR-048, FR-051; SC-020): the builder writes them in the schema's order, and the deterministic view drops the
// steps' times, the operation identifiers and the completion times but keeps the states.

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import type { WarningName } from '../../src/engine/categories.ts';
import { EngineError } from '../../src/engine/errors.ts';
import { buildExecutionLog, compareDeterministicViews, readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ActionPresentation, ExecutionLog, ExecutionLogParts, PresentationLog } from '../../src/engine/execution-log.ts';

const FIXTURES = new URL('../../contracts/execution/fixtures/valid/execution-log/', import.meta.url);

const readText = (file: string): string => fs.readFileSync(new URL(file, FIXTURES), 'utf8');

/** The Phase 12 fixture, whose members are in the schema's order. */
const FIXTURE = readExecutionLog(readText('presentation.json'));

function presentationOf(log: ExecutionLog): PresentationLog {
  if (log.presentation === undefined) throw new Error('the log has no presentation');
  return log.presentation;
}

const PRESENTATION = presentationOf(FIXTURE);

function build(log: ExecutionLog): ExecutionLog {
  const parts: Partial<ExecutionLog> = { ...log };
  Reflect.deleteProperty(parts, 'schemaVersion');
  return buildExecutionLog(parts as ExecutionLogParts);
}

const withPresentation = (change: Partial<PresentationLog>): ExecutionLog =>
  ({ ...FIXTURE, presentation: { ...PRESENTATION, ...change } });

/** The fixture with `change` applied to the `live.presentation` of every action that has one. */
function withActions(change: (p: ActionPresentation) => ActionPresentation): ExecutionLog {
  return { ...FIXTURE, actions: FIXTURE.actions.map((a) => (a.live?.presentation === undefined ? a
    : { ...a, live: { ...a.live, presentation: change(a.live.presentation) } })) };
}

/** `value` with its own members in reverse order. */
function reversed<T extends object>(value: T): T {
  return Object.fromEntries(Object.entries(value).reverse()) as T;
}

describe('execution log: the presentation members (krate-demo-phase12 FR-037, FR-047, FR-051)', () => {
  it('buildExecutionLog writes the new members in the schema\'s order', () => {
    const { schema, capturedState, verifiedState, restoredState } = PRESENTATION;
    if (schema === undefined || capturedState === undefined || verifiedState === undefined || restoredState === undefined) {
      throw new Error('the fixture lacks a member of presentation');
    }
    const given: ExecutionLog = reversed({
      ...FIXTURE,
      presentation: reversed({ schema: reversed(schema), steps: PRESENTATION.steps.map(reversed),
        capturedState: reversed(capturedState), verifiedState: reversed(verifiedState),
        restoredState: reversed(restoredState) }),
      actions: withActions(reversed).actions,
      findings: FIXTURE.findings.map((f) => (f.presentation === undefined ? f : { ...f, presentation: reversed(f.presentation) })),
    });
    expect(JSON.stringify(given)).not.toBe(JSON.stringify(FIXTURE));
    const log = build(given);
    expect(Object.keys(log).at(-1)).toBe('presentation');
    expect(JSON.stringify(log, null, 2)).toBe(JSON.stringify(FIXTURE, null, 2));
  });

  it('puts presentation behind the other members of a live record and of a finding', () => {
    const log = build({
      ...FIXTURE,
      actions: FIXTURE.actions.map((a) => (a.live === undefined ? a : { ...a, live: reversed(a.live) })),
      findings: FIXTURE.findings.map(reversed),
    });
    const withIt = [...log.actions.map((a) => a.live), ...log.findings].filter((v) => v?.presentation !== undefined);
    expect(withIt).toHaveLength(3);
    for (const value of withIt) expect(Object.keys(value ?? {}).at(-1)).toBe('presentation');
  });

  it('writes the selected tabs of a state sorted', () => {
    const log = build(withPresentation({ capturedState: { selected: ['page.main', 'main.filter_tab'], expanded: {} } }));
    expect(presentationOf(log).capturedState).toEqual({ selected: ['main.filter_tab', 'page.main'], expanded: {} });
  });

  it('leaves out a state that was never queried, and the whole member when the attempt gives none', () => {
    const log = build({ ...FIXTURE, presentation: { steps: PRESENTATION.steps } });
    expect(Object.keys(presentationOf(log))).toEqual(['steps']);
    const before = readExecutionLog(readText('completed.json'));
    expect(Object.hasOwn(build(before), 'presentation')).toBe(false);
  });

  it('refuses seven steps and an unknown member with EngineError(invariant) that names the place', () => {
    const refusal = (log: ExecutionLog): string => {
      try {
        build(log);
      } catch (error) {
        if (error instanceof EngineError && error.name_ === 'invariant') return error.message;
        throw error;
      }
      throw new Error('buildExecutionLog accepted the log');
    };
    expect(refusal(withPresentation({ steps: PRESENTATION.steps.slice(1) }))).toContain('/presentation/steps');
    const extra = { ...PRESENTATION, note: 'x' };
    expect(refusal({ ...FIXTURE, presentation: extra })).toContain('/presentation must NOT have additional properties (note)');
  });

  it.each(['presentation_changed_unexpectedly', 'presentation_schema_differs', 'presentation_reset_failed',
    'presentation_events_dropped'] satisfies WarningName[])('writes the warning %s (PD12)', (name) => {
    const warnings = [{ name, message: 'main.mod_panel', segmentId: 'intro' }];
    expect(build({ ...FIXTURE, warnings }).warnings).toEqual(warnings);
  });
});

describe('execution log: the deterministic view of the presentation members', () => {
  it('two logs that differ only in step times, operationId and completedAt have equal views', () => {
    const steps = PRESENTATION.steps.map((s) => (s.at === null ? s : { ...s, at: '2026-12-20T09:00:59.900Z' }));
    const { actions } = withActions((p) => ({ ...p, operationId: p.operationId + 10, completedAt: '2026-12-20T09:01:05.000Z' }));
    const other = build({ ...withPresentation({ steps }), actions });
    expect(presentationOf(other).steps).not.toEqual(PRESENTATION.steps);
    expect(other.actions).not.toEqual(FIXTURE.actions);
    expect(compareDeterministicViews(FIXTURE, other)).toEqual({ equal: true });
  });

  it.each<[string, Partial<PresentationLog>]>([
    ['/presentation/verifiedState/selected/0', { verifiedState: { selected: ['page.filter'], expanded: { 'main.mod_panel': true } } }],
    ['/presentation/verifiedState/expanded/main.mod_panel',
      { verifiedState: { selected: ['page.main'], expanded: { 'main.mod_panel': false } } }],
    ['/presentation/steps/5/result',
      { steps: PRESENTATION.steps.map((s) => (s.name === 'select_page' ? { ...s, result: 'ok' } : s)) }],
    ['/presentation/schema/schemaRevision',
      { schema: { pluginId: 'example_synth', schemaRevision: 3, schemaGeneration: 1 } }],
  ])('a difference at %s gives different views', (pointer, change) => {
    expect(compareDeterministicViews(FIXTURE, build(withPresentation(change)))).toEqual({ equal: false, pointer });
  });
});
