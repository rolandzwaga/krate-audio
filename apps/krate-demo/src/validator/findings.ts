// Findings, review items and their order (specs/krate-demo-phase7/plan.md section 3.6, PD9, PD17; spec DS16;
// tasks.md correction 5). `finding()` takes severity and phase from the registry; a semantic-phase `schema_violation`
// passes its phase, kept in a module-private WeakMap, never as a member of the finding.

import type { Steps } from './catalog.ts';
import { comparePointers } from './pointer.ts';
import { ruleOf } from './rules.ts';
import type { RuleId, RulePhase, Severity } from './rules.ts';

export type Allowed =
  | { readonly min: number; readonly max: number }
  | { readonly values: readonly (string | number)[]; readonly more?: number }
  | { readonly steps: readonly { readonly name?: string; readonly value: number }[]; readonly more?: number } // PD9
  | { readonly description: string };

export interface Finding {
  readonly ruleId: RuleId; readonly severity: Severity; readonly path: string; readonly value?: unknown;
  readonly allowed: Allowed; readonly fixHint: string; readonly message: string;
}

export interface ReviewItem extends Finding { readonly severity: 'review'; readonly narrationId: string; readonly reason?: string }

/**
 * DS16's finding form for a run-time failure (DS9): outside the registry, so the validator cannot emit it. Phase 10 adds
 * `entry_state_failed` (specs/krate-demo-phase10/plan.md section 3.9; FR-037, R10) and `editor_unavailable` (FR-071:
 * the finding at `/segments/<i>` carrying the host error's name and message).
 */
export interface RunTimeFinding {
  readonly ruleId: 'action_failed' | 'entry_state_failed' | 'editor_unavailable'; readonly severity: 'error';
  readonly path: string; readonly value?: unknown;
  readonly allowed: Allowed; readonly fixHint: string; readonly message: string;
}

/** Correction 5: the phase a finding was built with when it is not the registry's; never a member of the finding. */
const PHASE_OF = new WeakMap<Finding, RulePhase>();

/** DS16's phase order. */
const PHASE_RANK: Readonly<Record<RulePhase, number>> = { bytes: 0, version: 1, schema: 2, semantic: 3, quality: 4 };

/** PD9 / DS16: a list over `LIST_MAX` entries is cut to the `CUT_TO` nearest plus `more`. */
const LIST_MAX = 32;
const CUT_TO = 8;

/** DS16's member order; `value` only when given (a missing member has none). */
function form(
  rule: RuleId, severity: Severity, path: string,
  parts: { readonly value?: unknown; readonly allowed: Allowed; readonly message: string; readonly fixHint?: string },
): Finding {
  return {
    ruleId: rule, severity, path, ...(parts.value === undefined ? {} : { value: parts.value }),
    allowed: parts.allowed, fixHint: parts.fixHint ?? ruleOf(rule).fixHint, message: parts.message,
  };
}

export function finding(
  rule: RuleId, path: string, parts: { readonly value?: unknown; readonly allowed: Allowed; readonly message: string; readonly fixHint?: string; readonly phase?: RulePhase },
): Finding {
  const f = form(rule, ruleOf(rule).severity, path, parts);
  if (parts.phase !== undefined) PHASE_OF.set(f, parts.phase);
  return f;
}

export function reviewItem(
  rule: RuleId, path: string, parts: { readonly value?: unknown; readonly allowed: Allowed; readonly message: string; readonly fixHint?: string; readonly narrationId: string; readonly reason?: string },
): ReviewItem {
  return {
    ...form(rule, 'review', path, parts), severity: 'review', narrationId: parts.narrationId,
    ...(parts.reason === undefined ? {} : { reason: parts.reason }),
  };
}

/** Ordinal UTF-16 comparison, never locale-aware. */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

/** Levenshtein distance with unit costs, over UTF-16 code units. */
function levenshtein(a: string, b: string): number {
  let prev = Array.from({ length: b.length + 1 }, (_, j) => j);
  for (let i = 1; i <= a.length; i++) {
    const row = [i];
    for (let j = 1; j <= b.length; j++) {
      const cost = a[i - 1] === b[j - 1] ? 0 : 1;
      row.push(Math.min((prev[j] ?? 0) + 1, (row[j - 1] ?? 0) + 1, (prev[j - 1] ?? 0) + cost));
    }
    prev = row;
  }
  return prev[b.length] ?? 0;
}

/** PD9: the catalog IDs of one kind by Levenshtein distance, ties ordinal; above 32 the 8 nearest plus `more`. */
export function nearestIds(candidates: readonly string[], offending: string): Allowed {
  const ranked = candidates
    .map((id) => ({ id, d: levenshtein(id, offending) }))
    .sort((x, y) => x.d - y.d || ordinal(x.id, y.id))
    .map((x) => x.id);
  if (ranked.length <= LIST_MAX) return { values: ranked };
  return { values: ranked.slice(0, CUT_TO), more: ranked.length - CUT_TO };
}

/**
 * PD9: the `steps` shape, every step by name and value in ascending value; above 32 steps the 8 nearest by
 * `|value - offending|` (ties lower value first), nearest first, plus `more`. A continuous parameter has no steps, so
 * its normalized range is returned.
 */
export function nearestSteps(steps: Steps, offending: number): Allowed {
  if (steps === 'continuous') return { min: 0, max: 1 };
  const listed = steps
    .map((s) => (s.name === undefined ? { value: s.normalizedValue } : { name: s.name, value: s.normalizedValue }))
    .sort((x, y) => x.value - y.value);
  if (listed.length <= LIST_MAX) return { steps: listed };
  const nearest = [...listed].sort(
    (x, y) => Math.abs(x.value - offending) - Math.abs(y.value - offending) || x.value - y.value,
  );
  return { steps: nearest.slice(0, CUT_TO), more: listed.length - CUT_TO };
}

/** DS16: phase (the one the finding was built with, else the registry's), then pointer, then rule ID. */
export function compareFindings(a: Finding, b: Finding): number {
  const rank = (f: Finding): number => PHASE_RANK[PHASE_OF.get(f) ?? ruleOf(f.ruleId).phase];
  return rank(a) - rank(b) || comparePointers(a.path, b.path) || ordinal(a.ruleId, b.ruleId);
}
