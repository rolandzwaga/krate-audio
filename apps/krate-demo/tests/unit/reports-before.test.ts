// The validation reports of the files that existed before Phase 25 are the same as before (specs/krate-demo-phase25
// tasks.md T041; plan section 7.3; SC-008). The reports, the snapshots they were made with and index.json were stored
// before the first code change by specs/krate-demo-phase25/evidence/store-reports-before.mjs, whose head comment describes
// index.json. Only the files of index.json are compared, so a file added later is not. A difference is a defect of the code
// that caused it; the stored files are never written again. Phase 22 raised two limits on purpose (its spec, FR-003), and every
// report prints the limits: exactly those two numbers are replaced in the stored text before it is compared.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { serializeReport } from '../../src/validator/report.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const APP_DIR = fileURLToPath(new URL('../../', import.meta.url));
const BEFORE_DIR = fileURLToPath(new URL('../../../../specs/krate-demo-phase25/evidence/records/reports-before/', import.meta.url));

/** "snapshot" as a context value: taken from the snapshot that is used. A document is otherwise the path of a JSON file. */
interface StoredContext extends Pick<ValidationContext, 'runConfiguration' | 'pluginFacts'> {
  readonly pluginBuild: 'snapshot' | ValidationContext['pluginBuild'];
  readonly presentationSchema?: string;
  readonly presentationCapabilities?: string;
}
interface StoredIndex {
  readonly snapshots: readonly { readonly name: string; readonly path: string }[];
  readonly files: readonly {
    readonly path: string; readonly sha256: string; readonly snapshot: string; readonly report: string; readonly context: StoredContext;
  }[];
}

const readJson = (file: string): unknown => JSON.parse(fs.readFileSync(file, 'utf8'));
const indexOf = (beforeDir: string): StoredIndex => readJson(path.join(beforeDir, 'index.json')) as StoredIndex;

function contextOf(stored: StoredContext, snapshot: Snapshot, snapshotSha256: string): ValidationContext {
  const { pluginBuild, presentationSchema, presentationCapabilities, ...values } = stored;
  const documentOf = (value: string, inSnapshot: 'schema' | 'capabilities'): unknown => (
    value === 'snapshot' ? snapshot.presentation?.[inSnapshot] : readJson(path.join(APP_DIR, value)));
  return {
    ...values,
    snapshot,
    snapshotSha256,
    pluginBuild: pluginBuild === 'snapshot'
      ? { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 } : pluginBuild,
    ...(presentationSchema === undefined ? {} : { presentationSchema: documentOf(presentationSchema, 'schema') }),
    ...(presentationCapabilities === undefined ? {}
      : { presentationCapabilities: documentOf(presentationCapabilities, 'capabilities') }),
  };
}

/** The two maximums that Phase 22 raised (FR-003): as a stored report prints them, and as a report prints them now. */
const RAISED_LIMITS = [
  ['"runDurationMsMax":600000,', '"runDurationMsMax":7680000,'],
  ['"targetDurationMsMax":600000,', '"targetDurationMsMax":7680000,'],
] as const;

/** A stored report with the two raised maximums; every other byte is as it was stored. */
function withRaisedLimits(stored: string): string {
  return RAISED_LIMITS.reduce((text, [before, now]) => {
    const parts = text.split(before);
    if (parts.length !== 2) throw new Error(`a stored report does not have ${before} exactly once`);
    return parts.join(now);
  }, stored);
}

/**
 * The report without what names one snapshot: the hashes of the snapshot file and the plugin bundle, and the revision of its
 * presentation schema (a new one of the plugin comes with a new snapshot, Phase 23). Nothing else is left out.
 */
function withoutSnapshotNames(serialized: string): string {
  const report = JSON.parse(serialized) as ValidationReport;
  return canonicalJson({
    ...report, snapshot: { ...report.snapshot, sha256: '' }, pluginBuild: { ...report.pluginBuild, bundleSha256: '' },
    ...(report.presentationSchema === undefined ? {} : { presentationSchema: { ...report.presentationSchema, schemaRevision: 0 } }),
  });
}

/** One line per file of the index that was changed or whose report is not the stored one. */
function differences(beforeDir: string, against: 'stored' | 'committed'): string[] {
  const index = indexOf(beforeDir);
  const snapshots = new Map(index.snapshots.map((s) => {
    const file = against === 'stored' ? path.join(beforeDir, 'snapshots', `${s.name}.json`) : path.join(APP_DIR, s.path);
    return [s.name, { snapshot: readSnapshot(file), sha256: sha256Hex(fs.readFileSync(file)) }];
  }));
  const compared = against === 'stored' ? (report: string) => report : withoutSnapshotNames;

  return index.files.flatMap((file) => {
    const used = snapshots.get(file.snapshot);
    if (used === undefined) throw new Error(`${file.path}: the index has no snapshot ${file.snapshot}`);
    const bytes = new Uint8Array(fs.readFileSync(path.join(APP_DIR, file.path)));
    if (sha256Hex(bytes) !== file.sha256) return [`${file.path}: the demo file was changed`];
    const { report } = validateDemo(bytes, contextOf(file.context, used.snapshot, used.sha256));
    const before = withRaisedLimits(fs.readFileSync(path.join(beforeDir, file.report), 'utf8'));
    return compared(serializeReport(report)) === compared(before) ? [] : [`${file.path}: the report differs`];
  });
}

describe('SC-008 the reports are the same as before', () => {
  const temp = useTempDir('krate-demo-p25-');

  it('SC-008 against the stored snapshots every report is byte-equal to the stored one with the two raised limits', () => {
    expect(indexOf(BEFORE_DIR).files).toHaveLength(164); // what the script stored (evidence/records/start.md section 6)
    expect(differences(BEFORE_DIR, 'stored')).toEqual([]);
  });

  it('SC-008 against the committed snapshots only the snapshot hash, the bundle hash and the schema revision differ', () => {
    expect(differences(BEFORE_DIR, 'committed')).toEqual([]);
  });

  it('SC-008 a planted change of one report byte is found', () => {
    const planted = path.join(temp.path, 'reports-before');
    fs.cpSync(BEFORE_DIR, planted, { recursive: true });
    const demoFile = 'authoring/examples/seraphis/walkthrough.json';
    const report = path.join(planted, 'reports', demoFile);
    const before = fs.readFileSync(report, 'utf8');
    const changed = before.replace('"omittedFindings":0', '"omittedFindings":1');
    expect(changed).not.toBe(before);
    fs.writeFileSync(report, changed);

    expect(differences(planted, 'stored')).toEqual([`${demoFile}: the report differs`]);
    expect(differences(planted, 'committed')).toEqual([`${demoFile}: the report differs`]);
  });
});
