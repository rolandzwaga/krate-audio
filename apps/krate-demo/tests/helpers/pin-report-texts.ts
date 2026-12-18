// The pin script (specs/krate-demo-phase7/plan.md PD13 and section 3.19; tasks.md T070): `npm run pin:reports` (from
// apps/krate-demo) writes `cap/over-200.json`, then validates every pinned fixture under the context the tests use and
// writes `renderReportText(report)` (LF) beside it. It writes only below tests/fixtures/demo-files/; no test runs it.
// Imported by tests/unit/report-text.test.ts for the fixture list and the contexts, so both read the same inputs.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { RULES } from '../../src/validator/rules.ts';
import type { RuleId, Severity } from '../../src/validator/rules.ts';
import { DEMO_FILES_DIR, RULES_DIR, demoBytes, exampleContext, loadRuleFixture } from './demo-files.ts';

export type FixtureKind = 'accept' | 'reject' | 'flagged' | 'profundum' | 'cap';

/** One demo file the report tests validate; `pinFile` when its rendering is pinned. */
export interface ReportFixture {
  readonly name: string;
  readonly kind: FixtureKind;
  readonly demoFile: string;
  readonly pinFile?: string;
  readonly rule?: { readonly id: RuleId; readonly severity: Severity; readonly expectPath: string };
  context(): ValidationContext;
}

const PROFUNDUM_DIR = path.join(DEMO_FILES_DIR, 'profundum');
const CAP_DIR = path.join(DEMO_FILES_DIR, 'cap');

/** Plan 3.19's cap file: `crowd` holds OVER_200_CROWD sets of unknown parameters, `late` ends in a string value. */
export const OVER_200_FILE = path.join(CAP_DIR, 'over-200.json');
export const OVER_200_CROWD = 300;
export const OVER_200_LATE_POINTER = '/segments/1/actions/1/value';

/** SC-003's context (tests/unit/validator-profundum.test.ts): the snapshot copy, its SHA-256, its `build`, no facts. */
function profundumContext(): ValidationContext {
  const file = path.join(PROFUNDUM_DIR, 'plugin-metadata.json');
  const snapshot = readSnapshot(file);
  return {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(file)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
  };
}

/** A schema-valid catalog ID for crowd entry `i`: letters only (the element-ID pattern refuses three digits in a row). */
function crowdId(i: number): string {
  const letters = 'abcdefghijklmnopqrstuvwxyz';
  return `missing.param_${letters[Math.floor(i / 26)] ?? 'z'}${letters[i % 26] ?? 'z'}`;
}

function segmentOf(id: string, startTimeMs: number, actions: readonly unknown[]): Record<string, unknown> {
  return {
    id, title: id, purpose: 'Show the filter.', documentationReferences: [{ catalog: 'filter.cutoff' }], startTimeMs,
    actions: [...actions], narrationSegmentId: `${id}_voice`,
  };
}

function narrationOf(id: string): Record<string, unknown> {
  return {
    id: `${id}_voice`, demoSegmentId: id, text: 'This is the filter.', estimatedDurationMs: 1000,
    references: [{ catalog: 'filter.cutoff' }],
  };
}

/**
 * Plan 3.19's cap file with `crowd` sets of unknown parameter IDs (`/segments/0/actions/0` on), then a note that sounds
 * over them (so no change goes unheard) and a wait; the second segment's last action carries a string `value`, one
 * `schema_violation` at OVER_200_LATE_POINTER, which sorts after every crowd pointer but is in the earlier phase.
 */
export function over200Document(crowd = OVER_200_CROWD): Record<string, unknown> {
  const sets = Array.from({ length: crowd }, (_, i) => ({ type: 'set_parameter', parameterId: crowdId(i), value: 0.5 }));
  return {
    schemaVersion: 1,
    pluginId: 'example_synth',
    pluginVersion: '1.2.0.0',
    title: 'More than 200 findings',
    targetDurationMs: 4000,
    segments: [
      segmentOf('crowd', 0, [
        ...sets,
        { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 },
        { type: 'wait', durationMs: 3000 },
      ]),
      segmentOf('late', 3000, [
        { type: 'wait', durationMs: 1000 },
        { type: 'set_parameter', parameterId: 'filter.cutoff', value: 'loud' },
      ]),
    ],
    narration: [narrationOf('crowd'), narrationOf('late')],
  };
}

/** The bytes `over-200.json` is written as. */
export function over200Bytes(): Uint8Array {
  return demoBytes(over200Document());
}

/**
 * Every demo file whose report the tests check (SC-011): each rule fixture's accept and its reject (a review rule's
 * flagged), the Profundum fixture and the cap file. The reject (or flagged) file, the Profundum fixture and the cap
 * file are pinned (SC-006). A rule fixture is validated under its `context.json` (tasks.md correction 8).
 */
export function reportFixtures(): ReportFixture[] {
  const out: ReportFixture[] = [];
  for (const rule of RULES) {
    const dir = path.join(RULES_DIR, rule.id);
    const fixture = loadRuleFixture(rule.id);
    const pinnedKind = rule.severity === 'review' ? 'flagged' : 'reject';
    out.push({
      name: `rules/${rule.id}/accept`, kind: 'accept', demoFile: path.join(dir, 'accept.json'),
      context: () => exampleContext(fixture.contextFor('accept')),
    });
    out.push({
      name: `rules/${rule.id}/${pinnedKind}`, kind: pinnedKind, demoFile: path.join(dir, `${pinnedKind}.json`),
      pinFile: path.join(dir, `${pinnedKind}.txt`),
      rule: { id: rule.id, severity: rule.severity, expectPath: fixture.expectPath ?? '(no expect.json)' },
      context: () => exampleContext(fixture.contextFor(pinnedKind)),
    });
  }
  out.push({
    name: 'profundum', kind: 'profundum', demoFile: path.join(PROFUNDUM_DIR, 'demo.json'),
    pinFile: path.join(PROFUNDUM_DIR, 'report.txt'), context: profundumContext,
  });
  out.push({
    name: 'cap/over-200', kind: 'cap', demoFile: OVER_200_FILE, pinFile: path.join(CAP_DIR, 'over-200.txt'),
    context: () => exampleContext(),
  });
  return out;
}

/** The fixture's bytes, as read from disk, validated under its context. */
export function reportOf(fixture: ReportFixture): ValidationReport {
  return validateDemo(new Uint8Array(fs.readFileSync(fixture.demoFile)), fixture.context()).report;
}

/** Writes `bytes` at `file`, which must lie below tests/fixtures/demo-files/. */
function writeBelowFixtures(file: string, bytes: string | Uint8Array): void {
  const relative = path.relative(DEMO_FILES_DIR, file);
  if (relative.startsWith('..') || path.isAbsolute(relative)) throw new Error(`refusing to write outside the fixtures: ${file}`);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, bytes);
}

function main(): void {
  writeBelowFixtures(OVER_200_FILE, over200Bytes());
  let written = 0;
  for (const fixture of reportFixtures()) {
    if (fixture.pinFile === undefined) continue;
    writeBelowFixtures(fixture.pinFile, renderReportText(reportOf(fixture)));
    written += 1;
  }
  process.stdout.write(`pin:reports wrote ${path.relative(process.cwd(), OVER_200_FILE)} and ${String(written)} pins\n`);
}

// `import.meta.main` (Node 24.2.0, https://nodejs.org/api/esm.html#importmetamain): true only when run as the entry,
// so the test can import this module without writing anything.
if (import.meta.main) main();
