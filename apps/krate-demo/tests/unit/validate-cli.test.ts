// FR-060, SC-013, DS17, PD15: `krate-demo validate <projectDir>`, run as a child process through the module the
// `krate-demo` script names (specs/krate-demo-phase7/plan.md section 3.18, PD15, section 7.2 row `validate-cli.test.ts`;
// tasks.md T062). Projects come from `buildFixtureProject` with the example snapshot (its `build` kept from the fixture),
// so the demo files below set `pluginVersion` to the fixture build's 1.0.0.

import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { openProject } from '../../src/project/index.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { runCliChild } from '../helpers/cli.ts';
import { exampleSnapshot, readFixtureJson } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import type { ListingEntry } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// The test's own copy of the usage line (plan section 3.18).
const VALIDATE_USAGE = 'Usage: krate-demo validate <projectDir>';
const REPORT_PATH = 'validation/validation-report.json';
const REPO_ROOT = fileURLToPath(new URL('../../../..', import.meta.url));

/** A rule fixture's demo file with `pluginVersion` set to the fixture build's version. */
function ruleDemo(relative: string): Record<string, unknown> {
  const doc = readFixtureJson(relative);
  if (typeof doc !== 'object' || doc === null || Array.isArray(doc)) throw new Error(`${relative} is not an object`);
  return { ...(doc as Record<string, unknown>), pluginVersion: '1.0.0' };
}

/** Valid, with one review item (`needs_review`). */
const VALID_DEMO = (): Record<string, unknown> => ruleDemo('rules/needs_review/flagged.json');
/** Invalid: one `duplicate_id` error. */
const INVALID_DEMO = (): Record<string, unknown> => ruleDemo('rules/duplicate_id/reject.json');
/** Invalid, and recording it refuses `E_PROVENANCE_BOUNDS`. */
const PROVENANCE_DEMO = (): Record<string, unknown> => ruleDemo('rules/provenance_out_of_bounds/reject.json');

function sha256(bytes: Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function gitStatus(): string {
  return execFileSync('git', ['status', '--porcelain'], { cwd: REPO_ROOT, encoding: 'utf8' });
}

/** A listing without the two paths `validate` writes; directories without their mtime (a rename touches it). */
function unchangedPart(listing: readonly ListingEntry[]): unknown[] {
  return listing
    .filter((e) => e.path !== REPORT_PATH && e.path !== 'project.json')
    .map((e) => (e.kind === 'dir' ? { path: e.path, kind: e.kind } : e));
}

function readReport(fix: FixtureProject): ValidationReport {
  return JSON.parse(fs.readFileSync(fix.absPathOf('validation-report'), 'utf8')) as ValidationReport;
}

describe('krate-demo validate (FR-060, SC-013, DS17, PD15)', () => {
  const temp = useTempDir('krate-demo-p7-validate-cli-');

  /** The fixture project: example snapshot with the fixture's build, the three roots recorded. */
  const project = (record: 'roots' | 'none' = 'roots'): Promise<FixtureProject> =>
    buildFixtureProject(temp.path, { snapshot: (s) => ({ ...exampleSnapshot(), build: s.build }), record });

  const validate = (fix: FixtureProject): ReturnType<typeof runCliChild> =>
    runCliChild(['validate', fix.dir], { cwd: temp.path, env: fix.env });

  it('SC-013 validate', async () => {
    const gitBefore = gitStatus();

    // A valid file: exit 0; both kinds recorded; the rendering of the written report on stdout.
    const fix = await project();
    fix.writeDemo(VALID_DEMO());
    const demoSha = sha256(fs.readFileSync(fix.absPathOf('demo-file')));
    const first = validate(fix);
    expect(first.signal).toBeNull();
    expect(first.stderr).toBe('');
    expect(first.status).toBe(0);
    const reportBytes = fs.readFileSync(fix.absPathOf('validation-report'));
    const report = readReport(fix);
    expect(report.valid).toBe(true);
    expect(report.demoFile.sha256).toBe(demoSha);
    expect(report.reviewItems.length).toBeGreaterThan(0);
    expect(report.outline.length).toBeGreaterThan(0);
    expect(first.stdout).toBe(renderReportText(report));
    for (const item of report.reviewItems) expect(first.stdout).toContain(`REVIEW ${item.ruleId} at ${item.path}`);
    for (const segment of report.outline) {
      expect(first.stdout).toContain(`segment ${segment.id} "${segment.title}"`);
      for (const action of segment.actions) expect(first.stdout).toContain(action.path);
    }
    const pm = await openProject(fix.dir, { env: fix.env });
    const entry = (kind: 'demo-file' | 'validation-report'): unknown =>
      pm.entries().find((e) => e.kind === kind && e.key === undefined);
    expect(entry('demo-file')).toMatchObject({ path: 'demo.json', sha256: demoSha });
    expect(entry('validation-report')).toMatchObject({ path: REPORT_PATH, sha256: sha256(reportBytes) });
    expect((await pm.status()).lines.find((l) => l.kind === 'validation-report')?.state).toBe('current');

    // Two runs give byte-identical reports.
    const second = validate(fix);
    expect(second.status).toBe(0);
    expect(second.stdout).toBe(first.stdout);
    expect(fs.readFileSync(fix.absPathOf('validation-report')).equals(reportBytes)).toBe(true);

    // An invalid file: exit 1, the report still written and recorded, every finding on stdout.
    fix.writeDemo(INVALID_DEMO());
    const invalid = validate(fix);
    expect(invalid.signal).toBeNull();
    expect(invalid.status).toBe(1);
    const bad = readReport(fix);
    expect(bad.valid).toBe(false);
    expect(bad.findings.length).toBeGreaterThan(0);
    expect(invalid.stdout).toBe(renderReportText(bad));
    for (const f of bad.findings) {
      expect(invalid.stdout).toContain(`${f.severity.toUpperCase()} ${f.ruleId} at ${f.path}`);
      expect(invalid.stdout).toContain(f.message);
    }
    const after = await openProject(fix.dir, { env: fix.env });
    const recorded = after.entries().find((e) => e.kind === 'validation-report' && e.key === undefined);
    expect(recorded?.sha256).toBe(sha256(fs.readFileSync(fix.absPathOf('validation-report'))));

    // The repository is untouched.
    expect(gitStatus()).toBe(gitBefore);
  });

  it('SC-013 without a current snapshot: exit 1 naming krate-demo metadata, nothing written', async () => {
    const fix = await project('none');
    fix.writeDemo(VALID_DEMO());
    const before = listTree(fix.dir);
    const result = validate(fix);
    expect(result.signal).toBeNull();
    expect(result.status).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr).toMatch(/^krate-demo validate: /);
    expect(result.stderr).toContain('krate-demo metadata');
    expect(listTree(fix.dir)).toEqual(before);
  });

  it('FR-060 validate writes only the report and the manifest', async () => {
    const fix = await project();
    fix.writeDemo(VALID_DEMO());
    const before = listTree(fix.dir);
    const result = validate(fix);
    expect(result.status).toBe(0);
    const after = listTree(fix.dir);
    expect(unchangedPart(after)).toEqual(unchangedPart(before));
    expect(after.map((e) => e.path)).toEqual(before.map((e) => e.path));
    const shaOf = (listing: readonly ListingEntry[], p: string): string | undefined =>
      listing.find((e) => e.path === p)?.sha256;
    expect(shaOf(after, REPORT_PATH)).not.toBe(shaOf(before, REPORT_PATH));
    expect(shaOf(after, 'project.json')).not.toBe(shaOf(before, 'project.json'));
  });

  it('DS17 a plugin-build that is not current', async () => {
    const fix = await project();
    fix.writeDemo(VALID_DEMO());
    const buildFile = fix.absPathOf('plugin-build');
    fs.writeFileSync(buildFile, `${fs.readFileSync(buildFile, 'utf8')}\n`);
    const before = listTree(fix.dir);
    const result = validate(fix);
    expect(result.signal).toBeNull();
    expect(result.status).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr).toContain('krate-demo metadata');
    expect(listTree(fix.dir)).toEqual(before);
  });

  it('PD15 provenance refusal writes nothing', async () => {
    const fix = await project();
    fix.writeDemo(PROVENANCE_DEMO());
    const before = listTree(fix.dir);
    const result = validate(fix);
    expect(result.signal).toBeNull();
    expect(result.status).toBe(1);
    // The rendering on stdout (it names the validator's own finding), the refusal on stderr.
    expect(result.stdout).toContain('ERROR provenance_out_of_bounds at /provenance');
    expect(result.stdout).toMatch(/^krate-demo validation report: INVALID/);
    expect(result.stderr).toMatch(/^krate-demo validate: E_PROVENANCE_BOUNDS: /);
    expect(listTree(fix.dir)).toEqual(before);
  });

  it('a usage error (no <projectDir>) exits 2 with VALIDATE_USAGE', () => {
    const result = runCliChild(['validate'], { cwd: temp.path, env: process.env });
    expect(result.signal).toBeNull();
    expect(result.status).toBe(2);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(`krate-demo validate: missing <projectDir>\n${VALIDATE_USAGE}\n`);
    expect(fs.readdirSync(temp.path)).toEqual([]);
  });
});
