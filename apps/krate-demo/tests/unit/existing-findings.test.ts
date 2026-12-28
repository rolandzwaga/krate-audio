// The validator's findings on the demo files that existed before Phase 22 are the same as before (specs/krate-demo-phase22
// tasks.md T010; plan section 7.2 row 003, PD26; spec SC-003). phase22-base-findings.json was written once, with the code of
// the phase base, by specs/krate-demo-phase22/evidence/write-base-findings.mjs, whose head comment describes its members.
// Only its rows are compared, so a file added later is not. A difference is a defect of the code that caused it. The one
// allowed difference is a file that passed the old maximum of 600 000 ms (FR-003): none did at the phase base.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { isDeepStrictEqual } from 'node:util';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { loadRuleFixture } from '../helpers/demo-files.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const FIXTURE_FILE = fileURLToPath(new URL('../fixtures/validation/phase22-base-findings.json', import.meta.url));

interface RowFinding { readonly rule: string; readonly path: string; readonly severity: string }
interface RowContext extends Pick<ValidationContext, 'runConfiguration'> {
  readonly snapshot: string;
  readonly presentationSchema?: string;
  readonly presentationCapabilities?: string;
  readonly ruleContext?: string;
  readonly presets?: { readonly authoring: Snapshot['authoring']['presets']; readonly adapter: Snapshot['adapter']['presets'] };
}
interface Row { readonly path: string; readonly context: RowContext; readonly findings: readonly RowFinding[] }

const abs = (file: string): string => path.join(REPO_ROOT, file);
const readJson = (file: string): unknown => JSON.parse(fs.readFileSync(file, 'utf8'));

/** None without the fixture, so that the cases below fail by an assertion. */
const rows: readonly Row[] = fs.existsSync(FIXTURE_FILE) ? (readJson(FIXTURE_FILE) as { readonly rows: readonly Row[] }).rows : [];

const snapshots = new Map<string, { readonly snapshot: Snapshot; readonly sha256: string }>();
function snapshotAt(file: string): { readonly snapshot: Snapshot; readonly sha256: string } {
  const known = snapshots.get(file) ?? { snapshot: readSnapshot(abs(file)), sha256: sha256Hex(fs.readFileSync(abs(file))) };
  snapshots.set(file, known);
  return known;
}

function contextOf(row: Row): ValidationContext {
  const { snapshot: snapshotFile, presentationSchema, presentationCapabilities, ruleContext, presets, runConfiguration } = row.context;
  const { snapshot, sha256 } = snapshotAt(snapshotFile);
  const documentOf = (value: string, inSnapshot: 'schema' | 'capabilities'): unknown => (
    value === 'snapshot' ? snapshot.presentation?.[inSnapshot] : readJson(abs(value)));
  const kind = path.posix.basename(row.path, '.json') as 'accept' | 'reject' | 'flagged';
  return {
    snapshot: presets === undefined ? snapshot : {
      ...snapshot,
      authoring: { ...snapshot.authoring, presets: presets.authoring },
      adapter: { ...snapshot.adapter, presets: presets.adapter },
    },
    snapshotSha256: sha256,
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    ...(runConfiguration === undefined ? {} : { runConfiguration }),
    ...(presentationSchema === undefined ? {} : { presentationSchema: documentOf(presentationSchema, 'schema') }),
    ...(presentationCapabilities === undefined ? {}
      : { presentationCapabilities: documentOf(presentationCapabilities, 'capabilities') }),
    ...(ruleContext === undefined ? {} : loadRuleFixture(path.posix.basename(path.posix.dirname(ruleContext))).contextFor(kind)),
  };
}

/** What differs from the row today; empty when nothing does. */
function differences(row: Row): string[] {
  if (!fs.existsSync(abs(row.path))) return [`${row.path}: the file is missing`];
  const { report } = validateDemo(new Uint8Array(fs.readFileSync(abs(row.path))), contextOf(row));
  const today = [...report.findings, ...report.reviewItems].map((f): RowFinding => ({ rule: f.ruleId, path: f.path, severity: f.severity }));
  if (isDeepStrictEqual(today, row.findings)) return [];
  const text = (f: RowFinding): string => `${f.severity} ${f.rule} "${f.path}"`;
  const before = new Set(row.findings.map(text));
  const now = new Set(today.map(text));
  return [
    `${row.path}: ${String(row.findings.length)} findings before, ${String(today.length)} today, or another order`,
    ...[...before].filter((f) => !now.has(f)).map((f) => `gone: ${f}`),
    ...[...now].filter((f) => !before.has(f)).map((f) => `new: ${f}`),
  ];
}

const FIXTURES = 'apps/krate-demo/tests/fixtures';
const EXAMPLES = 'apps/krate-demo/authoring/examples';
const TRIALS = 'specs/krate-demo/trials';
/** Every folder of SC-003 that holds demo files, and the two files that an LLM wrote. */
const SOURCES = [
  `${EXAMPLES}/profundum/`,
  `${EXAMPLES}/seraphis/`,
  `${FIXTURES}/authoring/examples/example_synth/`,
  `${FIXTURES}/authoring/examples/fixture/`,
  `${FIXTURES}/demo-files/cap/`,
  `${FIXTURES}/demo-files/example/`,
  `${FIXTURES}/demo-files/fixture-reference/`,
  `${FIXTURES}/demo-files/profundum/`,
  `${FIXTURES}/demo-files/profundum-reference/`,
  `${FIXTURES}/demo-files/rules/`,
  `${FIXTURES}/narration/`,
  `${TRIALS}/2026-12-18-profundum-phase8-1/rounds/1/demo.json`,
  `${TRIALS}/2026-12-25-profundum-phase16-1/rounds/1/demo.json`,
];

describe('SC-003 the findings of the existing demo files', () => {
  it.each(rows.map((row) => [row.path, row] as const))('SC-003 %s', (_, row) => {
    expect(differences(row)).toEqual([]);
  });

  it('SC-003 every source has rows', () => {
    expect(SOURCES.filter((source) => !rows.some((row) => row.path.startsWith(source)))).toEqual([]);

    const trials = rows.filter((row) => row.path.startsWith(`${TRIALS}/`));
    expect(trials.map((row) => row.context.snapshot)).toEqual(
      trials.map((row) => row.path.replace('rounds/1/demo.json', 'plugin-metadata.json')));

    // A rule folder gives its accept file and its reject or flagged file.
    const inRules = rows.filter((row) => row.path.startsWith(`${FIXTURES}/demo-files/rules/`)).map((row) => row.path);
    const folders = [...new Set(inRules.map((file) => path.posix.dirname(file)))];
    expect(folders.filter((dir) => !inRules.includes(`${dir}/accept.json`)
      || !(inRules.includes(`${dir}/reject.json`) || inRules.includes(`${dir}/flagged.json`)))).toEqual([]);

    const severities = new Set(rows.flatMap((row) => row.findings.map((f) => f.severity)));
    expect([...severities].sort()).toEqual(['error', 'review', 'warning']);
  });

  it('SC-003 a planted difference is reported', () => {
    const row = rows.find((r) => r.findings.length > 0);
    const [removed, ...rest] = row?.findings ?? [];
    expect(removed).toBeDefined();
    if (row === undefined || removed === undefined) return;
    expect(differences(row)).toEqual([]);
    expect(differences({ ...row, findings: rest })).toContain(`new: ${removed.severity} ${removed.rule} "${removed.path}"`);
    expect(differences({ ...row, path: `${row.path}.gone` })).toEqual([`${row.path}.gone: the file is missing`]);
  });
});
