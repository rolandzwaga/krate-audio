// The report's text and its pins (specs/krate-demo-phase7/plan.md section 7.2 row `report-text.test.ts`, section 3.19,
// PD13; spec SC-006, SC-011, SC-023, FR-041 to FR-046; tasks.md T070). The pinned `.txt` renderings are written only by
// `npm run pin:reports` (tests/helpers/pin-report-texts.ts); this file reads them and never writes into the repo tree.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { serializeReport } from '../../src/validator/report.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { RULES } from '../../src/validator/rules.ts';
import { validateReportShape } from '../../src/validator/schemas.ts';
import { DEMO_FILES_DIR, demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';
import {
  OVER_200_CROWD, OVER_200_FILE, OVER_200_LATE_POINTER, over200Bytes, over200Document, reportFixtures, reportOf,
} from '../helpers/pin-report-texts.ts';

const FIXTURES = reportFixtures();
const PINNED = FIXTURES.filter((f) => f.pinFile !== undefined);

/** A pin as written by the renderer: LF, whatever the checkout did to it. */
function readPin(file: string): string {
  return fs.readFileSync(file, 'utf8').replaceAll('\r\n', '\n');
}

/** The first line where two texts differ, for a readable failure. */
function firstDifference(a: string, b: string): string {
  const x = a.split('\n');
  const y = b.split('\n');
  for (let i = 0; i < Math.max(x.length, y.length); i++) {
    if (x[i] !== y[i]) return `line ${String(i + 1)}: pinned ${JSON.stringify(x[i])}, rendered ${JSON.stringify(y[i])}`;
  }
  return 'equal';
}

/** Every `.txt` below `dir`, recursively. */
function listTexts(dir: string): string[] {
  return fs.readdirSync(dir, { withFileTypes: true }).flatMap((entry) => {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) return listTexts(full);
    return entry.isFile() && entry.name.endsWith('.txt') ? [full] : [];
  });
}

describe('report text', () => {
  it('SC-006 pinned renderings', () => {
    // One pin per registry rule (reject, or flagged for a review rule), the Profundum fixture and the cap file.
    expect(PINNED).toHaveLength(RULES.length + 2);
    const expectedPins = PINNED.map((f) => f.pinFile).sort();
    expect(listTexts(DEMO_FILES_DIR).sort(), 'no stale pin beside the fixtures').toEqual(expectedPins);

    const problems: string[] = [];
    for (const fixture of PINNED) {
      const pinFile = fixture.pinFile;
      if (pinFile === undefined) continue;
      if (!fs.existsSync(pinFile)) {
        problems.push(`${fixture.name}: no pin (run npm run pin:reports)`);
        continue;
      }
      const pinned = readPin(pinFile);
      const rendered = renderReportText(reportOf(fixture));
      if (pinned !== rendered) problems.push(`${fixture.name}: ${firstDifference(pinned, rendered)}`);
    }
    expect(problems).toEqual([]);
  });

  it('SC-006 every rule pin shows its rule, its path and a fix hint', () => {
    const problems: string[] = [];
    for (const fixture of PINNED) {
      if (fixture.rule === undefined || fixture.pinFile === undefined || !fs.existsSync(fixture.pinFile)) {
        if (fixture.rule !== undefined) problems.push(`${fixture.name}: no pin`);
        continue;
      }
      const lines = readPin(fixture.pinFile).split('\n');
      const { id, severity, expectPath } = fixture.rule;
      // plan 3.13: a finding is `<SEVERITY> <ruleId> at <path>` then value, allowed and `fix:`; a review item is one
      // `REVIEW <ruleId> at <path> (narration <id>): ...` line.
      const head = `${severity.toUpperCase()} ${id} at ${expectPath}`;
      const at = lines.findIndex((l) => (severity === 'review' ? l.startsWith(`${head} (narration `) : l === head));
      if (at < 0) {
        problems.push(`${fixture.name}: no line "${head}"`);
        continue;
      }
      if (severity !== 'review' && !/^ {2}fix: \S/.test(lines[at + 3] ?? '')) problems.push(`${fixture.name}: no fix hint`);
    }
    expect(problems).toEqual([]);
  });

  it('SC-006 the 200 cap', () => {
    const bytes = new Uint8Array(fs.readFileSync(OVER_200_FILE));
    expect(Buffer.from(bytes).equals(Buffer.from(over200Bytes())), 'over-200.json is the pin script\'s file').toBe(true);

    const report = validateDemo(bytes, exampleContext()).report;
    expect(report.valid).toBe(false);
    expect(report.findings).toHaveLength(LIMITS.reportFindingsMax);

    // The late schema finding is kept, and first: the schema phase sorts before the semantic phase (DS16).
    const [first, ...rest] = report.findings;
    expect(first?.ruleId).toBe('schema_violation');
    expect(first?.path).toBe(OVER_200_LATE_POINTER);
    expect(first?.value).toBe('loud');

    // The kept semantic findings are the crowd's actions 0 to 198, in numeric (never ordinal) pointer order.
    expect(rest.map((f) => f.ruleId)).toEqual(Array.from({ length: 199 }, () => 'unknown_parameter'));
    expect(rest.map((f) => f.path)).toEqual(Array.from({ length: 199 }, (_, i) => `/segments/0/actions/${String(i)}/parameterId`));

    // The total: one unknown_parameter per crowd action, the late schema_violation, and one quality warning
    // (too_many_simultaneous_changes). The composition is read on a crowd small enough to fit under the cap.
    const small = validateDemo(demoBytes(over200Document(150)), exampleContext()).report;
    expect(small.omittedFindings).toBe(0);
    const counts = new Map<string, number>();
    for (const f of small.findings) counts.set(f.ruleId, (counts.get(f.ruleId) ?? 0) + 1);
    expect(Object.fromEntries(counts)).toEqual({ schema_violation: 1, unknown_parameter: 150, too_many_simultaneous_changes: 1 });
    const total = OVER_200_CROWD + 2;
    expect(report.omittedFindings).toBe(total - LIMITS.reportFindingsMax);

    expect(validateReportShape(report)).toEqual([]);
    const pinFile = path.join(path.dirname(OVER_200_FILE), 'over-200.txt');
    expect(fs.existsSync(pinFile), 'cap/over-200.txt (run npm run pin:reports)').toBe(true);
    const rendered = renderReportText(report);
    expect(rendered).toContain(`(${String(total - LIMITS.reportFindingsMax)} more findings not listed)\n`);
    expect(readPin(pinFile)).toBe(rendered);
  });

  it('SC-011 every report validates against the report schema', () => {
    const kinds = new Set(FIXTURES.map((f) => f.kind));
    expect([...kinds].sort()).toEqual(['accept', 'cap', 'flagged', 'profundum', 'reject']);
    const problems: string[] = [];
    for (const fixture of FIXTURES) {
      const issues = validateReportShape(reportOf(fixture));
      if (issues.length > 0) problems.push(`${fixture.name}: ${JSON.stringify(issues)}`);
    }
    expect(problems).toEqual([]);
  });

  it('SC-023 outline times', () => {
    const doc = oneSegmentFile([
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.3 },
      { type: 'wait', durationMs: 500 },
      { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 1000 },
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.8, rampDurationMs: 2000 },
      { type: 'wait', durationMs: 3000 },
    ], { targetDurationMs: 3500 });
    const report = validateDemo(demoBytes(doc), exampleContext()).report;
    expect(report.findings.filter((f) => f.severity === 'error')).toEqual([]);
    expect(report.findings.filter((f) => f.severity === 'warning')).toEqual([]);
    expect(report.valid).toBe(true);
    expect(validateReportShape(report)).toEqual([]);

    expect(report.outline).toHaveLength(1);
    expect(report.outline[0]?.durationMs).toBe(3500);
    expect(report.outline[0]?.actions).toEqual([
      { path: '/segments/0/actions/0', type: 'set_parameter', atMs: 0 },
      { path: '/segments/0/actions/1', type: 'wait', atMs: 0 },
      { path: '/segments/0/actions/2', type: 'midi', action: 'play_note', atMs: 500, endMs: 1500 },
      { path: '/segments/0/actions/3', type: 'set_parameter', atMs: 500, endMs: 2500 },
      { path: '/segments/0/actions/4', type: 'wait', atMs: 500 },
    ]);

    const lines = renderReportText(report).split('\n');
    const at = lines.indexOf('  0 ms  set_parameter  /segments/0/actions/0');
    expect(at).toBeGreaterThan(0);
    expect(lines.slice(at, at + 5)).toEqual([
      '  0 ms  set_parameter  /segments/0/actions/0',
      '  0 ms  wait  /segments/0/actions/1',
      '  500 ms to 1500 ms  midi play_note  /segments/0/actions/2',
      '  500 ms to 2500 ms  set_parameter  /segments/0/actions/3',
      '  500 ms  wait  /segments/0/actions/4',
    ]);
  });

  it('FR-045 determinism', () => {
    const timestamp = /\d{4}-\d{2}-\d{2}T\d{2}:\d{2}/;
    const drivePath = /[A-Za-z]:[\\/]/;
    const roots = [DEMO_FILES_DIR, os.tmpdir(), os.homedir(), process.cwd()]
      .flatMap((p) => [p, p.replaceAll('\\', '/'), JSON.stringify(p).slice(1, -1)]);
    const problems: string[] = [];
    for (const fixture of FIXTURES) {
      const once: ValidationReport = reportOf(fixture);
      const twice: ValidationReport = reportOf(fixture);
      const json = serializeReport(once);
      if (json !== serializeReport(twice)) problems.push(`${fixture.name}: the two reports differ`);
      if (renderReportText(once) !== renderReportText(twice)) problems.push(`${fixture.name}: the two renderings differ`);
      if (timestamp.test(json)) problems.push(`${fixture.name}: a timestamp`);
      if (drivePath.test(json) || roots.some((r) => json.includes(r))) problems.push(`${fixture.name}: an absolute path`);
    }
    expect(FIXTURES.length).toBeGreaterThan(RULES.length * 2);
    expect(problems).toEqual([]);
  });
});
