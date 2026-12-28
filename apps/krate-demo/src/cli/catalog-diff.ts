// `krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...` (specs/krate-demo-phase22/plan.md
// section 3.6; spec FR-020 to FR-027): print what changed between two snapshots, then judge each demo file against the
// new one with the validator of `validate` and name the segments that use a changed entry. It only reads: no project, no
// lock, no file written, and it reaches no host, capture or FFmpeg module. CliIo and ExitCode are types only.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { changedDefaults, changedUses } from '../metadata/changed-uses.ts';
import { diffSnapshots, formatChanges, readOldSnapshot } from '../metadata/diff.ts';
import type { ChangeLine } from '../metadata/diff.ts';
import type { Snapshot } from '../metadata/types.ts';
import { sha256Hex } from '../project/hash.ts';
import { validateDemo } from '../validator/gate.ts';
import { schemaFindings } from '../validator/schema-findings.ts';
import { compareVersions } from '../validator/semantic-identity.ts';
import type { DemoFile } from '../validator/types.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { contextOf, runConfigurationOf } from './validation-inputs.ts';

interface ReadSnapshot { readonly snapshot: Snapshot; readonly sha256: string }

/** The two snapshots and what changed between them. */
interface Comparison { readonly old: Snapshot; readonly next: ReadSnapshot; readonly lines: readonly ChangeLine[] }

const messageOf = (error: unknown): string => (error instanceof Error ? error.message : String(error));

/** The snapshot of `file`, or the reason it is refused (FR-027). */
function readSnapshotFile(file: string): ReadSnapshot | string {
  let bytes: Uint8Array;
  try {
    bytes = fs.readFileSync(file);
  } catch (error) {
    return `could not be read: ${messageOf(error)}`;
  }
  const read = readOldSnapshot(bytes);
  return read.ok ? { snapshot: read.snapshot, sha256: sha256Hex(bytes) } : read.reason;
}

/** The document when it has the shape of a demo file; only then can its uses be found. */
function documentOf(bytes: Uint8Array): DemoFile | undefined {
  let doc: unknown;
  try {
    doc = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch {
    return undefined;
  }
  return schemaFindings(doc).invalidPointers.length === 0 ? (doc as DemoFile) : undefined;
}

/** FR-023 to FR-025: the verdict line of one demo file and the indented lines under it; true when it is `valid`. */
async function judgeDemo(file: string, { old, next, lines }: Comparison, io: CliIo): Promise<boolean> {
  const absolute = path.resolve(io.cwd, file);
  let bytes: Uint8Array;
  let runConfiguration;
  try {
    bytes = fs.readFileSync(absolute);
    runConfiguration = await runConfigurationOf(path.dirname(absolute));
  } catch (error) {
    io.stderr(`krate-demo catalog-diff: ${file}: could not be judged: ${messageOf(error)}\n`);
    return false;
  }

  const { report } = validateDemo(bytes, contextOf(next.snapshot, next.sha256, runConfiguration));
  const doc = documentOf(bytes);
  const uses = doc === undefined ? [] : changedUses(doc, lines, old);
  const version = next.snapshot.plugin.version;
  const sameVersion = compareVersions(old.plugin.version, version) === 0;
  // The author confirms a file by setting the new version; with equal versions that says nothing (FR-024, FR-025).
  const confirmed = !sameVersion && doc !== undefined && compareVersions(doc.pluginVersion, version) === 0;
  const verdict = !report.valid ? 'invalid'
    : !confirmed && uses.some((use) => use.weight === 'change') ? 'uses changes' : 'valid';

  const unconfirmable = verdict === 'uses changes' && sameVersion
    ? `; both snapshots have version ${version}, so pluginVersion cannot confirm this build` : '';
  const out = [`${file}: ${verdict}${unconfirmable}`];
  for (const f of report.findings) {
    if (f.severity === 'error') out.push(`  ${f.ruleId} at ${f.path === '' ? '(root)' : f.path}: ${f.message}`);
  }
  if (report.omittedFindings > 0) out.push(`  (${String(report.omittedFindings)} more findings not listed)`);
  if (doc === undefined) out.push('  uses of changed entries not listed: the file does not have the form of a demo file');
  for (const use of uses) {
    // A confirmed file keeps only what a reader should still look at.
    if (verdict === 'valid' && use.weight === 'change') continue;
    const prefix = use.weight === 'to_read' ? 'to read: ' : '';
    out.push(`  ${prefix}segment ${use.segmentId} at ${use.pointer}: ${formatChanges([use.line]).trimEnd()}`);
  }
  io.stdout(`${out.join('\n')}\n`);
  return verdict === 'valid';
}

export async function catalogDiffCommand(args: readonly string[], io: CliIo): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand('catalog-diff', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo catalog-diff: ${error.message}\n${error.usage}\n`);
    return 2;
  }
  const { oldSnapshot, newSnapshot, demos } = parsed;
  const refuse = (file: string, reason: string): ExitCode => {
    io.stderr(`krate-demo catalog-diff: ${file}: ${reason}\n`);
    return 1;
  };

  const old = readSnapshotFile(path.resolve(io.cwd, oldSnapshot));
  if (typeof old === 'string') return refuse(oldSnapshot, old);
  const next = readSnapshotFile(path.resolve(io.cwd, newSnapshot));
  if (typeof next === 'string') return refuse(newSnapshot, next);
  const { plugin: from } = old.snapshot;
  const { plugin: to } = next.snapshot;
  if (from.id !== to.id) return refuse(newSnapshot, `is of the plugin ${to.id}, but ${oldSnapshot} is of ${from.id}`);
  if (compareVersions(from.version, to.version) > 0) {
    io.stderr(`krate-demo catalog-diff: warning: ${oldSnapshot} has the higher version (${from.version}, ` +
      `${newSnapshot} has ${to.version}); compared as given\n`);
  }

  const lines = diffSnapshots({ ok: true, snapshot: old.snapshot }, next.snapshot);
  io.stdout(formatChanges(lines));
  for (const line of changedDefaults(lines)) {
    io.stdout(`note: the default of ${line.id ?? ''} changed; every segment starts from the default state, ` +
      'also one that does not name it\n');
  }

  let allValid = true;
  for (const demo of demos) {
    if (!(await judgeDemo(demo, { old: old.snapshot, next, lines }, io))) allValid = false;
  }
  return allValid ? 0 : 1;
}
