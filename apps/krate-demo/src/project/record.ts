// Recording (plan §3.3; FR-022 to FR-024, FR-039, FR-040, FR-100, FR-102, FR-103): PD6's nine checks in their fixed
// order, then the entry, and the atomic manifest write. Every refusal is thrown before any write. Phase 6
// (specs/krate-demo-phase6/plan.md PD7, PD8, 3.19): the plugin-metadata check and the replay-map part record. Phase 7
// (specs/krate-demo-phase7/plan.md 3.17, FR-062): the validation-report content check and the gate's `valid: true`.

import * as fs from 'node:fs';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { setFingerprint } from './canonical.ts';
import { ProjectError } from './errors.ts';
import type { FsOps } from './fs-ops.ts';
import { hashFile } from './hash.ts';
import type { HashOptions } from './hash.ts';
import type { ArtifactRef, RecordRequest } from './index.ts';
import { isSafeKey, sameKeyOnDisk } from './keys.ts';
import { validateSnapshotShape } from '../metadata/schemas.ts';
import { validateReportShape } from '../validator/schemas.ts';
import { expectedPath, isArtifactKind, PART_SOURCES, ruleOf } from './kinds.ts';
import type { ArtifactKind, KindRule } from './kinds.ts';
import { writeManifestAtomic } from './manifest.ts';
import type { ArtifactEntry, InputRecord, Manifest, ToolId } from './manifest.ts';
import { canonicalModule } from './module-path.ts';
import {
  extractProvenance,
  partFingerprint,
  readDemoDocument,
  SNAPSHOT_SCHEMA_VERSION,
  snapshotPartFingerprint,
} from './parts.ts';
import type { DemoDocument, ProvenanceResult } from './parts.ts';
import { isInside } from './paths.ts';
import { validatePluginBuildShape } from './schema.ts';
import { evaluate, firstProblem } from './staleness.ts';
import type { EntryVerdict, EvaluationContext } from './staleness.ts';
import { absolutePath, evaluationContext, verdictLookup } from './status.ts';

export interface RecordContext {
  readonly projectDir: string;
  readonly manifest: Manifest;
  readonly tool: ToolId;
  readonly fsOps: FsOps;
  readonly hash: HashOptions | undefined;
  readonly now: () => Date;
}

const PLUGIN_BUILD_SCHEMA_VERSION = 1;

function idOf(kind: ArtifactKind, key: string | undefined): string {
  return key === undefined ? kind : `${kind}:${key}`;
}

/** PD6 checks 1 and 2, shared with forget (FR-098): the kind is one of the twelve, the key present exactly when keyed. */
export function checkRef(ref: ArtifactRef): KindRule {
  const kind: string = ref.kind;
  if (!isArtifactKind(kind)) throw new ProjectError('E_KIND_UNKNOWN', `unknown artifact kind ${kind}`, kind);
  const rule = ruleOf(kind);
  if (rule.keyedBy !== null && ref.key === undefined) {
    throw new ProjectError('E_KEY_REQUIRED', `${kind} is keyed by ${rule.keyedBy} and needs a key`, kind);
  }
  if (rule.keyedBy === null && ref.key !== undefined) {
    throw new ProjectError('E_KEY_FORBIDDEN', `${kind} takes no key (given ${ref.key})`, idOf(kind, ref.key));
  }
  return rule;
}

/** PD6 check 3: FR-019's grammar, then no other entry of the kind whose key differs only in letter case (PD13). */
function checkKey(manifest: Manifest, kind: ArtifactKind, key: string | undefined): void {
  if (key === undefined) return;
  if (!isSafeKey(key)) throw new ProjectError('E_KEY_UNSAFE', `${kind} key ${key} is not a safe key`, idOf(kind, key));
  const other = manifest.artifacts.find(
    (e) => e.kind === kind && e.key !== undefined && e.key !== key && sameKeyOnDisk(e.key, key),
  );
  if (other?.key !== undefined) {
    throw new ProjectError(
      'E_KEY_COLLIDES',
      `${kind} key ${key} collides with the recorded key ${other.key} (keys differ only in case)`,
      idOf(kind, key),
    );
  }
}

function isNotFound(error: unknown): boolean {
  return error instanceof Error && 'code' in error && (error.code === 'ENOENT' || error.code === 'ENOTDIR');
}

/**
 * PD6 check 5 (FR-018): the real path of every directory on the way and of the file lies inside the project's real
 * path, so a junction out is refused. The walk stops at the first step that does not exist (check 6 names it).
 */
function checkContained(projectDir: string, relative: string, id: string): void {
  const projectReal = fs.realpathSync.native(projectDir);
  const segments = relative.split('/');
  for (let i = 1; i <= segments.length; i += 1) {
    let real: string;
    try {
      real = fs.realpathSync.native(path.join(projectDir, ...segments.slice(0, i)));
    } catch (error) {
      if (isNotFound(error)) return;
      throw error;
    }
    if (!isInside(projectReal, real)) {
      throw new ProjectError('E_PATH_ESCAPES', `${id}: ${relative} leads outside the project directory`, id);
    }
  }
}

/** PD6 check 6: the file exists and is a regular file. */
async function checkRegularFile(file: string, relative: string, id: string): Promise<void> {
  let isFile = false;
  try {
    isFile = (await fsp.stat(file)).isFile();
  } catch (error) {
    if (!isNotFound(error)) throw error;
  }
  if (!isFile) throw new ProjectError('E_FILE_MISSING', `${id}: ${relative} does not exist or is not a regular file`, id);
}

/** PD6 check 7 for plugin-build (FR-039, FR-103): JSON, version, schema, then the module; returns its schemaVersion. */
async function checkPluginBuild(file: string, manifest: Manifest): Promise<number> {
  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(await fsp.readFile(file)));
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_PLUGIN_BUILD_INVALID', `plugin-build is not JSON: ${reason}`, 'plugin-build');
  }
  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (typeof found === 'number' && found !== PLUGIN_BUILD_SCHEMA_VERSION) {
      throw new ProjectError(
        'E_PLUGIN_BUILD_VERSION',
        `plugin-build schemaVersion: found ${String(found)}, this build reads ${String(PLUGIN_BUILD_SCHEMA_VERSION)}`,
        'plugin-build',
      );
    }
  }
  const issue = validatePluginBuildShape(value)[0];
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? '/' : issue.instancePath;
    throw new ProjectError(
      'E_PLUGIN_BUILD_INVALID',
      `plugin-build fails its schema at ${at}: ${issue.keyword} (${issue.message})`,
      'plugin-build',
    );
  }
  // The schema has passed: an object with a string module.
  const build = value as { readonly module: string };
  if (canonicalModule(build.module) !== canonicalModule(manifest.plugin.module)) {
    throw new ProjectError(
      'E_MODULE_MISMATCH',
      `plugin-build names module ${build.module}, but the project's plugin is ${manifest.plugin.module}`,
      'plugin-build',
    );
  }
  return PLUGIN_BUILD_SCHEMA_VERSION;
}

/** The members of the snapshot's `build` and of plugin-build.json that must be equal (Phase 6 PD8, FR-052). */
const STAMP_MEMBERS = ['module', 'pluginVersion', 'bundleSha256'] as const;

/**
 * PD6 check 7 for plugin-metadata (Phase 6 PD8, FR-052, FR-056): JSON, schemaVersion 1 (before the schema), the
 * snapshot schema, then its `build` equal to the current plugin-build entry's file, member for member. Returns the
 * snapshot's schemaVersion, the entry's formatVersion.
 */
async function checkPluginMetadata(file: string, projectDir: string, manifest: Manifest): Promise<number> {
  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(await fsp.readFile(file)));
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_PLUGIN_METADATA_INVALID', `plugin-metadata is not JSON: ${reason}`, 'plugin-metadata');
  }
  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (typeof found === 'number' && found !== SNAPSHOT_SCHEMA_VERSION) {
      throw new ProjectError(
        'E_PLUGIN_METADATA_VERSION',
        `plugin-metadata schemaVersion: found ${String(found)}, this build reads ${String(SNAPSHOT_SCHEMA_VERSION)}`,
        'plugin-metadata',
      );
    }
  }
  const issues = validateSnapshotShape(value);
  if (issues.length > 0) {
    const listed = issues.map((i) => `${i.instancePath === '' ? '/' : i.instancePath}: ${i.keyword} (${i.message})`);
    throw new ProjectError(
      'E_PLUGIN_METADATA_INVALID',
      `plugin-metadata fails its schema: ${listed.join('; ')}`,
      'plugin-metadata',
    );
  }

  const buildEntry = unkeyedEntry(manifest, 'plugin-build');
  if (buildEntry === undefined) {
    throw new ProjectError(
      'E_PLUGIN_METADATA_STAMP',
      'plugin-metadata build stamp cannot be checked: plugin-build not recorded',
      'plugin-metadata',
    );
  }
  let recorded: unknown;
  try {
    recorded = JSON.parse(await fsp.readFile(absolutePath(projectDir, buildEntry.path), 'utf8'));
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new ProjectError(
      'E_PLUGIN_METADATA_STAMP',
      `plugin-metadata build stamp cannot be checked: ${buildEntry.path} is not readable JSON (${reason})`,
      'plugin-metadata',
    );
  }
  // The schema has passed: `build` is an object of three strings.
  const stamp = (value as { readonly build: Readonly<Record<string, string>> }).build;
  const build = typeof recorded === 'object' && recorded !== null ? (recorded as Readonly<Record<string, unknown>>) : {};
  const shown = (v: unknown): string => (typeof v === 'string' ? v : v === undefined ? 'absent' : JSON.stringify(v));
  for (const member of STAMP_MEMBERS) {
    if (stamp[member] !== build[member]) {
      throw new ProjectError(
        'E_PLUGIN_METADATA_STAMP',
        `plugin-metadata build.${member} is ${shown(stamp[member])}, plugin-build ${member} is ${shown(build[member])}`,
        'plugin-metadata',
      );
    }
  }
  return SNAPSHOT_SCHEMA_VERSION;
}

/** PD6 check 7 for demo-file (FR-040): the provenance bounds. A demo file that is not JSON records, with none. */
async function checkDemoFile(file: string): Promise<ProvenanceResult> {
  const result = extractProvenance(readDemoDocument(await fsp.readFile(file)));
  if (result.kind === 'out-of-bounds') {
    throw new ProjectError(
      'E_PROVENANCE_BOUNDS',
      `demo-file provenance ${result.bound} bound: ${result.detail}`,
      'demo-file',
    );
  }
  return result;
}

/**
 * The code a record-time reason carries (plan §3.6); the subject is the input it names. An unusable snapshot part is
 * E_PART_UNUSABLE as an unusable demo-file part is (Phase 6 3.19), its subject `plugin-metadata part replay-map`.
 */
function inputRefusal(id: string, reason: string): ProjectError {
  const unusable = /^((?:plugin-metadata )?part \S+) (?:absent|unreadable|version \S+, reads 1)$/.exec(reason);
  const subject = unusable?.[1] ?? reason.slice(0, reason.lastIndexOf(' '));
  const code = reason.endsWith(' not recorded')
    ? 'E_INPUT_NOT_RECORDED'
    : unusable !== null
      ? 'E_PART_UNUSABLE'
      : 'E_INPUT_NOT_CURRENT';
  return new ProjectError(code, `cannot record ${id}: ${reason}`, subject);
}

function unkeyedEntry(manifest: Manifest, kind: ArtifactKind): ArtifactEntry | undefined {
  return manifest.artifacts.find((e) => e.kind === kind && e.key === undefined);
}

/** The whole demo-file input a validation report recorded (plan §3.3: the record-time snapshot only). */
function judgedDemoSha256(report: ArtifactEntry): string | undefined {
  for (const input of report.inputs) {
    if (input.kind === 'demo-file' && 'sha256' in input) return input.sha256;
  }
  return undefined;
}

/** Reads a file as strict UTF-8 JSON (a decoding or syntax error throws). */
async function readJsonFile(file: string): Promise<unknown> {
  return JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(await fsp.readFile(file)));
}

function reasonOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

/**
 * PD6 check 9 (FR-100): a current validation report whose recorded demo-file input is the current demo-file; then
 * (Phase 7 FR-062, plan 3.17) the report says `valid: true`.
 */
async function checkGate(ctx: EvaluationContext, verdictOf: (id: string) => EntryVerdict, id: string): Promise<string> {
  const report = unkeyedEntry(ctx.manifest, 'validation-report');
  const demo = unkeyedEntry(ctx.manifest, 'demo-file');
  let problem =
    report === undefined
      ? 'not recorded'
      : verdictOf('validation-report').state !== 'current'
        ? verdictOf('validation-report').state
        : demo === undefined || judgedDemoSha256(report) !== demo.sha256
          ? 'recorded for another demo-file'
          : undefined;
  if (report !== undefined && problem === undefined) {
    let value: unknown;
    try {
      value = await readJsonFile(absolutePath(ctx.projectDir, report.path));
    } catch (error) {
      problem = `is not readable JSON (${reasonOf(error)})`;
    }
    const valid = typeof value === 'object' && value !== null && 'valid' in value ? value.valid : undefined;
    if (problem === undefined && valid !== true) problem = 'has errors';
  }
  if (report === undefined || problem !== undefined) {
    throw new ProjectError(
      'E_NOT_GATED',
      `cannot record ${id}: not gated by a current validation-report (validation-report ${problem ?? 'not recorded'})`,
      'validation-report',
    );
  }
  return report.sha256;
}

const REPORT_SCHEMA_VERSION = 1;

/** The `sha256` of the whole input record of `kind` (the validation-report row's inputs are all whole). */
function wholeInputSha256(inputs: readonly InputRecord[], kind: ArtifactKind): string | undefined {
  for (const input of inputs) {
    if (input.kind === kind && 'sha256' in input) return input.sha256;
  }
  return undefined;
}

/**
 * Phase 7 plan 3.17 (FR-062), after check 8 for validation-report: UTF-8 JSON, schemaVersion 1 (before the schema),
 * the report schema, then the demo-file, snapshot and bundle hashes the report names equal to the inputs `record`
 * writes for it and to the bundleSha256 of `buildFile` (the current plugin-build entry's file, check 8).
 */
async function checkValidationReport(file: string, inputs: readonly InputRecord[], buildFile: string): Promise<void> {
  const refuse = (detail: string): ProjectError =>
    new ProjectError('E_REPORT_INVALID', `validation-report ${detail}`, 'validation-report');
  let value: unknown;
  try {
    value = await readJsonFile(file);
  } catch (error) {
    throw refuse(`is not JSON: ${reasonOf(error)}`);
  }
  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (found !== REPORT_SCHEMA_VERSION) {
      throw refuse(`schemaVersion: found ${JSON.stringify(found)}, this build reads ${String(REPORT_SCHEMA_VERSION)}`);
    }
  }
  const issues = validateReportShape(value);
  if (issues.length > 0) {
    const listed = issues.map((i) => `${i.instancePath === '' ? '/' : i.instancePath}: ${i.keyword} (${i.message})`);
    throw refuse(`fails its schema: ${listed.join('; ')}`);
  }
  // The schema has passed: the three members are objects with hash strings.
  const report = value as {
    readonly demoFile: { readonly sha256: string };
    readonly snapshot: { readonly sha256: string };
    readonly pluginBuild: { readonly bundleSha256: string };
  };

  let build: unknown;
  try {
    build = await readJsonFile(buildFile);
  } catch (error) {
    throw refuse(`cannot be checked: plugin-build is not readable JSON (${reasonOf(error)})`);
  }
  const bundleSha256 =
    typeof build === 'object' && build !== null && 'bundleSha256' in build && typeof build.bundleSha256 === 'string'
      ? build.bundleSha256
      : undefined;

  const bindings: readonly (readonly [string, string, string, string | undefined])[] = [
    ['demoFile.sha256', report.demoFile.sha256, 'the demo-file input', wholeInputSha256(inputs, 'demo-file')],
    ['snapshot.sha256', report.snapshot.sha256, 'the plugin-metadata input', wholeInputSha256(inputs, 'plugin-metadata')],
    ['pluginBuild.bundleSha256', report.pluginBuild.bundleSha256, 'plugin-build bundleSha256', bundleSha256],
  ];
  for (const [member, named, what, expected] of bindings) {
    if (named !== expected) throw refuse(`${member} is ${named}, ${what} is ${expected ?? 'absent'}`);
  }
}

/**
 * The input records of the rule, in table order, from the current entries, the demo.json and the snapshot on disk
 * (FR-047; Phase 6 PD7 for the snapshot's part).
 */
function inputRecords(rule: KindRule, key: string | undefined, ctx: EvaluationContext): InputRecord[] {
  const demo: DemoDocument = ctx.demo ?? { readable: false };
  return rule.inputs.map((input): InputRecord => {
    if (input.type === 'whole') {
      const current = unkeyedEntry(ctx.manifest, input.kind);
      if (current === undefined) throw new Error(`record: input ${input.kind} has no entry after the input check`);
      return { kind: input.kind, sha256: current.sha256 };
    }
    if (input.type === 'set') {
      const members = ctx.manifest.artifacts.filter((e) => e.kind === input.kind);
      return {
        kind: input.kind,
        set: true,
        fingerprint: setFingerprint(members.map((m) => ({ key: m.key ?? '', sha256: m.sha256 }))),
      };
    }
    if (input.part === 'replay-map') {
      const snapshotEntry = unkeyedEntry(ctx.manifest, PART_SOURCES[input.part].source);
      if (snapshotEntry === undefined) {
        throw new Error('record: a snapshot part has no plugin-metadata entry after the input check');
      }
      return {
        kind: 'plugin-metadata',
        part: input.part,
        fingerprint: snapshotPartFingerprint(ctx.snapshot ?? { readable: false }, input.part),
        snapshotSha256: snapshotEntry.sha256,
      };
    }
    const part = PART_SOURCES[input.part].keyed && key !== undefined ? `${input.part}:${key}` : input.part;
    const demoEntry = unkeyedEntry(ctx.manifest, 'demo-file');
    if (demoEntry === undefined) throw new Error('record: a part input has no demo-file entry after the input check');
    return { kind: 'demo-file', part, fingerprint: partFingerprint(demo, part), demoFileSha256: demoEntry.sha256 };
  });
}

/**
 * Runs PD6's nine checks, then writes the manifest with the new entry. Returns the manifest written and the entry as
 * written; the caller replaces its in-memory manifest only after this resolves (PD11).
 */
export async function record(
  ctx: RecordContext,
  request: RecordRequest,
): Promise<{ readonly manifest: Manifest; readonly entry: ArtifactEntry }> {
  const { projectDir, manifest } = ctx;
  const rule = checkRef(request); // 1, 2
  const kind = rule.kind;
  const key = request.key;
  const id = idOf(kind, key);
  checkKey(manifest, kind, key); // 3

  const expected = expectedPath(kind, key); // 4
  if (request.path !== expected) {
    throw new ProjectError('E_PATH_NOT_KIND_PATH', `${id}: path ${request.path}, expected ${expected}`, id);
  }
  checkContained(projectDir, expected, id); // 5
  const file = absolutePath(projectDir, expected);
  await checkRegularFile(file, expected, id); // 6

  // 7: the kind's own check.
  let formatVersion = request.formatVersion ?? null;
  let provenance: ProvenanceResult | undefined;
  if (kind === 'plugin-build') formatVersion = await checkPluginBuild(file, manifest);
  if (kind === 'plugin-metadata') formatVersion = await checkPluginMetadata(file, projectDir, manifest);
  if (kind === 'demo-file') provenance = await checkDemoFile(file);

  // 8 and 9: the inputs through the same function status uses, then the replay gate.
  let inputs: InputRecord[] = [];
  let gatedBy: string | undefined;
  if (rule.inputs.length > 0 || rule.replay) {
    const evaluation = await evaluationContext(projectDir, manifest, ctx.hash);
    const verdictOf = verdictLookup(evaluate(evaluation));
    const reason = firstProblem(rule, key, null, evaluation, verdictOf);
    if (reason !== undefined) throw inputRefusal(id, reason);
    if (rule.replay) gatedBy = await checkGate(evaluation, verdictOf, id);
    inputs = inputRecords(rule, key, evaluation);
  }
  if (kind === 'validation-report') {
    const build = unkeyedEntry(manifest, 'plugin-build');
    if (build === undefined) throw new Error('record: validation-report has no plugin-build entry after the input check');
    await checkValidationReport(file, inputs, absolutePath(projectDir, build.path));
  }

  const { sha256, bytes } = await hashFile(file, ctx.hash);
  const entry: ArtifactEntry = {
    kind,
    ...(key === undefined ? {} : { key }),
    path: expected,
    sha256,
    bytes,
    recordedAt: ctx.now().toISOString(),
    recordedBy: ctx.tool,
    formatVersion,
    inputs,
    ...(gatedBy === undefined ? {} : { gatedBy }),
  };

  // The new entry replaces any of the same (kind, key); a demo-file record copies or removes the provenance (FR-040).
  const artifacts = [...manifest.artifacts.filter((e) => !(e.kind === kind && e.key === key)), entry];
  const kept =
    provenance === undefined
      ? manifest.provenance
      : provenance.kind === 'copy'
        ? provenance.provenance
        : undefined;
  const next: Manifest = {
    schemaVersion: manifest.schemaVersion,
    tool: manifest.tool,
    createdAt: manifest.createdAt,
    plugin: manifest.plugin,
    ...(kept === undefined ? {} : { provenance: kept }),
    artifacts,
  };
  const written = await writeManifestAtomic(projectDir, next, ctx.fsOps);
  const writtenEntry = written.artifacts.find((e) => e.kind === kind && e.key === key);
  if (writtenEntry === undefined) throw new Error(`record: ${id} is not in the manifest written`);
  return { manifest: written, entry: writtenEntry };
}
