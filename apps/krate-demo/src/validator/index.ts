import type { Snapshot } from '../metadata/types.ts';
import { validateDemo } from './gate.ts';
import type { ValidationContext, ValidationResult } from './gate.ts';
import { renderReportText } from './render-text.ts';
import type { ValidationReport } from './report.ts';
import { tables } from './tables.ts';
import type { AuthoringTables } from './tables.ts';

/**
 * Demo file validator: reject invalid or unsupported instructions; the only gate (ruling S4) (roadmap component table,
 * `Krate-demo-roadmap.md:257`). Built in Phase 7: it validates a demo file against the plugin's metadata snapshot,
 * the host profile and the run configuration, writes the actionable report and issues the hash-bound result the
 * engine's entry point takes.
 */
export interface DemoFileValidator {
  readonly component: 'validator';
  validate(bytes: Uint8Array, context: ValidationContext): ValidationResult;
  renderText(report: ValidationReport): string;
  tables(snapshot: Snapshot): AuthoringTables;
}

export function createDemoFileValidator(): DemoFileValidator {
  return { component: 'validator', validate: validateDemo, renderText: renderReportText, tables };
}

export { validateDemo, isIssued } from './gate.ts';
export type { ValidatedDemo, ValidationContext, ValidationResult } from './gate.ts';
export type { AuthoringTables } from './tables.ts';
export type { Finding, ReviewItem } from './findings.ts';
export type { OutlineSegment, ValidationReport } from './report.ts';
export type { HostProfile, PluginFacts, RunConfiguration } from './host-profile.ts';
export type { Limits } from './limits.ts';
export type { RuleId, Severity } from './rules.ts';
export type { AcceptedPresentationSchema } from './presentation-intake.ts';
export type { HighlightModel, PresentationIndex, ViewModel, ViewStep } from './presentation-state.ts';
export type { WalkProblem } from './presentation-walk.ts';
