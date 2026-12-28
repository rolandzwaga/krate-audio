// `krate-demo metadata <projectDir> --host <exe> --sidecar <file>` (specs/krate-demo-phase6/plan.md section 3.20;
// FR-051, FR-055, FR-057): generate or regenerate the plugin metadata snapshot. The write order is PD9's: everything
// that can refuse happens in memory first (generation, the schema and stamp checks, reading the old snapshot), then
// both `.tmp` files are written, then renamed (plugin-build.json first), then both kinds are recorded, plugin-build
// first. A refused or failed generation therefore writes nothing in the project (SC-016). When the plugin version
// changed, the replaced snapshot is kept as the first file of the same write (Phase 22 FR-028).

import { randomBytes } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import { lockHeldLine, readLockState } from '../engine/jobs.ts';
import { readRunConfiguration } from '../engine/run-configuration.ts';
import type { Clock } from '../host/clock.ts';
import { HostAdapterError } from '../host/index.ts';
import type { HostLauncher } from '../host/launcher.ts';
import { diffSnapshots, formatChanges, readOldSnapshot } from '../metadata/diff.ts';
import { MetadataError } from '../metadata/errors.ts';
import { generate } from '../metadata/generate.ts';
import { DEFAULT_PATTERN_DIR } from '../metadata/patterns.ts';
import { serializeSnapshot } from '../metadata/snapshot.ts';
import type { BuildIdentity, Snapshot } from '../metadata/types.ts';
import { ProjectError } from '../project/errors.ts';
import { nodeFsOps } from '../project/fs-ops.ts';
import { openProject } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { validatePluginBuildShape } from '../project/schema.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';

export interface MetadataDeps {
  readonly launcher?: HostLauncher;
  readonly clock?: Clock;
}

const BUILD_PATH = expectedPath('plugin-build', undefined);
const SNAPSHOT_PATH = expectedPath('plugin-metadata', undefined);
/** Phase 22 FR-028: the snapshot that was current before the last change of the plugin version. Not an artifact kind. */
const PREVIOUS_SNAPSHOT_PATH = 'metadata/plugin-metadata.previous.json';
const STAMP_MEMBERS = ['module', 'pluginVersion', 'bundleSha256'] as const;
/** specs/krate-demo-phase12/spec.md FR-018. */
const NO_PRESENTATION_LINE = 'the plugin has no Presentation API: the snapshot has no presentation schema\n';

// Phase 4 PD12, as manifest.ts renames project.json: an indexer or antivirus holding the file open is retried; any
// other error fails at once.
const RENAME_ATTEMPTS = 5;
const RENAME_RETRY_MS = 50;
const TRANSIENT_RENAME_CODES: readonly unknown[] = ['EPERM', 'EACCES', 'EBUSY'];

async function renameWithRetry(from: string, to: string): Promise<void> {
  for (let attempt = 1; ; attempt += 1) {
    try {
      await nodeFsOps.rename(from, to);
      return;
    } catch (error) {
      const code = error instanceof Error && 'code' in error ? error.code : undefined;
      if (attempt >= RENAME_ATTEMPTS || !TRANSIENT_RENAME_CODES.includes(code)) throw error;
      await delay(RENAME_RETRY_MS);
    }
  }
}

/**
 * PD9 steps 2 and 3: writes every `<target>.<pid>.<8 hex>.tmp` (manifest.ts's temp name), then renames each over its
 * target in order. On any failure every temporary file is removed and E_WRITE_FAILED names the file and the cause.
 */
async function writeFilesAtomic(
  files: readonly { readonly target: string; readonly data: string | Uint8Array }[],
): Promise<void> {
  const tmp = (target: string): string => `${target}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`;
  const staged = files.map((f) => ({ ...f, tmp: tmp(f.target) }));
  let current = staged[0]?.target ?? '';
  try {
    for (const f of staged) {
      current = f.target;
      // nodeFsOps writes text only.
      if (typeof f.data === 'string') await nodeFsOps.writeFile(f.tmp, f.data);
      else await fs.promises.writeFile(f.tmp, f.data);
    }
    for (const f of staged) {
      current = f.target;
      await renameWithRetry(f.tmp, f.target);
    }
  } catch (error) {
    for (const f of staged) await nodeFsOps.rm(f.tmp);
    const cause = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_WRITE_FAILED', `${path.basename(current)} could not be written: ${cause}`, current);
  }
}

/**
 * PD9 step 1's checks of what is about to be written: plugin-build.json against its Phase 4 schema, and the snapshot's
 * `build` equal to it member for member (FR-036), as recording will check it (FR-052).
 */
function checkBuild(document: unknown, build: BuildIdentity, snapshot: Snapshot): void {
  const issue = validatePluginBuildShape(document)[0];
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? '/' : issue.instancePath;
    throw new ProjectError(
      'E_PLUGIN_BUILD_INVALID',
      `plugin-build fails its schema at ${at}: ${issue.keyword} (${issue.message})`,
      'plugin-build',
    );
  }
  for (const member of STAMP_MEMBERS) {
    if (snapshot.build[member] !== build[member]) {
      throw new ProjectError(
        'E_PLUGIN_METADATA_STAMP',
        `plugin-metadata build.${member} is ${snapshot.build[member]}, plugin-build ${member} is ${build[member]}`,
        'plugin-metadata',
      );
    }
  }
}

function readIfExists(file: string): Uint8Array | undefined {
  try {
    return fs.readFileSync(file);
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') return undefined;
    throw error;
  }
}

/** The error's machine name: `name_` of a metadata or host error, `code` of a project error. */
function errorName(error: unknown): string | undefined {
  if (error instanceof MetadataError || error instanceof HostAdapterError) return error.name_;
  if (error instanceof ProjectError) return error.code;
  return undefined;
}

export async function metadataCommand(args: readonly string[], io: CliIo, deps?: MetadataDeps): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand('metadata', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo metadata: ${error.message}\n${error.usage}\n`);
    return 2;
  }

  let workDir: string | undefined;
  try {
    const dir = path.resolve(io.cwd, parsed.projectDir);
    // Phase 10 FR-053, PD11: a live or unreadable run lock refuses before any write and before any host starts.
    const lock = await readLockState(dir);
    if (lock.kind === 'live' || lock.kind === 'unreadable') {
      io.stderr(`${lockHeldLine('metadata', lock)}\n`);
      return 6;
    }
    const pm = await openProject(dir, { env: io.env });
    // Phase 10 FR-011: a project that has its run configuration already gets its seeds in these host sessions too.
    const cfg = await readRunConfiguration(dir);
    if (!cfg.ok && cfg.reason !== 'missing') {
      const at = cfg.pointer === undefined ? '' : `${cfg.pointer === '' ? '/' : cfg.pointer}: `;
      throw new ProjectError('E_RUN_CONFIGURATION', `${cfg.path}: ${at}${cfg.message}`, cfg.path);
    }
    const seeds = cfg.ok ? cfg.configuration.seeds : undefined;
    // FR-051: always a fresh directory under the OS temp directory, kept as the evidence of the host sessions.
    workDir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-metadata-'));
    for (const session of ['dump', 'sampling']) fs.mkdirSync(path.join(workDir, session));

    // PD9 step 1: everything that can refuse, in memory.
    const result = await generate({
      hostExe: path.resolve(io.cwd, parsed.host),
      modulePath: pm.pluginModule,
      sidecarPath: path.resolve(io.cwd, parsed.sidecar),
      patternDir: DEFAULT_PATTERN_DIR,
      workDir,
      ...(seeds === undefined ? {} : { seeds }),
      env: io.env,
      ...deps,
    });
    const { build, snapshot } = result;
    const buildDocument = {
      schemaVersion: 1,
      module: build.module,
      pluginVersion: build.pluginVersion,
      bundleSha256: build.bundleSha256,
    };
    checkBuild(buildDocument, build, snapshot);
    const buildFile = path.join(dir, ...BUILD_PATH.split('/'));
    const snapshotFile = path.join(dir, ...SNAPSHOT_PATH.split('/'));
    const oldBytes = readIfExists(snapshotFile);
    const old = oldBytes === undefined ? undefined : readOldSnapshot(oldBytes);
    const changes = old === undefined ? '' : formatChanges(diffSnapshots(old, snapshot));
    // Phase 22 FR-028: kept only when the version changes; an unreadable old snapshot has no known version.
    const previous = old?.ok === true && old.snapshot.plugin.version !== snapshot.plugin.version ? oldBytes : undefined;

    // PD9 steps 2 and 3.
    fs.mkdirSync(path.dirname(buildFile), { recursive: true });
    await writeFilesAtomic([
      ...(previous === undefined
        ? []
        : [{ target: path.join(dir, ...PREVIOUS_SNAPSHOT_PATH.split('/')), data: previous }]),
      { target: buildFile, data: `${JSON.stringify(buildDocument, null, 2)}\n` },
      { target: snapshotFile, data: serializeSnapshot(snapshot) },
    ]);

    // PD9 step 4: plugin-build first, the plugin-metadata row takes it as input (FR-051).
    await pm.record({ kind: 'plugin-build', path: BUILD_PATH });
    await pm.record({ kind: 'plugin-metadata', path: SNAPSHOT_PATH });

    const noPresentation = snapshot.presentation === undefined ? NO_PRESENTATION_LINE : '';
    const kept = previous === undefined ? '' : `previous snapshot: ${PREVIOUS_SNAPSHOT_PATH}\n`;
    io.stdout(`${result.report}${noPresentation}${changes}${kept}work directory: ${workDir}\n`);
    return 0;
  } catch (error) {
    const name = errorName(error);
    const message = (error instanceof Error ? error.message : String(error)).trimEnd();
    const work = workDir === undefined ? '' : `work directory: ${workDir}\n`;
    io.stderr(`krate-demo metadata: ${name === undefined ? '' : `${name}: `}${message}\n${work}`);
    return 1;
  }
}
