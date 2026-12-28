// `krate-demo import-voice <projectDir> --from <dir> [--confirm-text <id>]...` (specs/krate-demo-phase14/plan.md sections
// 3.9 and 3.13, PD13; spec FR-007 to FR-017, FR-035): the refusals, the project lock, the printed lines and the narration
// track around `NarrationImporter.importVoice`. CliIo and ExitCode are types only.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { isDeepStrictEqual } from 'node:util';

import { nodeEngineFs } from '../engine/fs.ts';
import { lockHeldLine, newRunId, readLockState, recoverStale, removeLock, takeLock } from '../engine/jobs.ts';
import { systemClock } from '../host/clock.ts';
import { createNarrationImporter } from '../narration/importer.ts';
import type {
  FitSegment, FreezeHold, ImportVoiceResult, NarrationImporter, NarrationProject,
} from '../narration/index.ts';
import { sha256Hex } from '../project/hash.ts';
import { openProject } from '../project/index.ts';
import type { ArtifactEntry, ProjectManager } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { isFolderInProject, loadNarrationProject } from './narration-inputs.ts';
import type { NarrationInputs } from './narration-inputs.ts';
import type { NarrationCommandDeps } from './narration-script.ts';
import type { CliIo, ExitCode } from './run.ts';
import { IMPORT_VOICE_USAGE, parseCommand, UsageError } from './usage.ts';
import { failureLine } from './validation-inputs.ts';

const PREFIX = 'krate-demo import-voice:';
const RUN_COMMAND = 'krate-demo run <projectDir> --host <exe>';
const IMPORT_COMMAND = 'krate-demo import-voice <projectDir> --from <dir>';

const voiceEntries = (pm: ProjectManager): readonly ArtifactEntry[] => pm.entries().filter((e) => e.kind === 'voice-audio');

/** The project to write through, or why nothing may be written. */
type Begun =
  | { readonly ok: true; readonly project: NarrationProject }
  | { readonly ok: false; readonly exitCode: ExitCode; readonly line: string };

/**
 * PD13: the lock, then the project as it is now. A run may have finished while the files were converted, and its entries
 * have to survive. `onTaken` gets the ID the lock is removed with, also when the project is refused after it.
 */
async function beginWrite(inputs: NarrationInputs, commandLine: readonly string[], io: CliIo,
  onTaken: (runId: string) => void): Promise<Begun> {
  const { projectDir } = inputs;
  const state = await readLockState(projectDir);
  if (state.kind === 'live' || state.kind === 'unreadable') {
    return { ok: false, exitCode: 6, line: lockHeldLine('import-voice', state) };
  }
  if (state.kind === 'stale') {
    const warning = await recoverStale(projectDir, state, nodeEngineFs, systemClock);
    if (warning !== null) io.stderr(`${PREFIX} warning: ${warning.name}: ${warning.message}\n`);
  }
  const now = new Date();
  const runId = newRunId(now);
  const lock = { schemaVersion: 1, runId, pid: process.pid, startedAt: now.toISOString(), commandLine } as const;
  if (await takeLock(projectDir, lock, nodeEngineFs) === 'exists') {
    return { ok: false, exitCode: 6,
      line: `${PREFIX} precondition_failed: lock_held: another command has just taken the project's lock` };
  }
  onTaken(runId);

  const pm = await openProject(projectDir, { env: io.env });
  const demoFile = path.join(projectDir, ...expectedPath('demo-file', undefined).split('/'));
  if (!fs.existsSync(demoFile) || sha256Hex(fs.readFileSync(demoFile)) !== inputs.demoSha256
    || !isDeepStrictEqual(voiceEntries(pm), voiceEntries(inputs.pm))) {
    return { ok: false, exitCode: 1,
      line: `${PREFIX} the project changed while the files were converted; run import-voice again` };
  }
  return { ok: true, project: { pm, demo: inputs.demo } };
}

const textOf = (lines: readonly string[]): string => lines.map((line) => `${line}\n`).join('');
const namesOf = (ids: readonly string[]): string => (ids.length === 0 ? 'none' : ids.join(', '));
const msOf = (ms: number): string => `${String(Math.round(ms))} ms`;

function importLines(result: Extract<ImportVoiceResult, { readonly kind: 'imported' }>): readonly string[] {
  return [
    ...result.imported.map((v) => `imported ${v.narrationSegmentId} from ${v.fileName}: ${msOf(v.durationMs)}, ` +
      `estimated ${msOf(v.estimatedDurationMs)}`),
    ...result.unchanged.map((v) => `unchanged ${v.narrationSegmentId} (${v.fileName})`),
    ...result.skipped.map((v) => `skipped ${v.narrationSegmentId} (${v.fileName}): ${v.reason}: record the current ` +
      `text, or accept this file with --confirm-text ${v.narrationSegmentId}`),
    ...result.ignored.map((fileName) => `ignored ${fileName}`),
    ...result.warnings.map((w) => `warning ${w.narrationSegmentId}: ${w.name}: ${w.detail}`),
    ...result.forgotten.map((id) => `forgotten ${id}: demo.json no longer has it; its files stay in voice/`),
  ];
}

const placeOf = ({ marker, place }: FreezeHold): string =>
  marker ?? (place === 'narration_wait' ? 'the narration wait' : 'the end');

function segmentLine({ segmentId, startMs, holds, result, missingMs }: FitSegment): string {
  const held = holds.length === 0
    ? 'no holds'
    : `holds ${holds.map((h) => `${msOf(h.holdMs)} at ${placeOf(h)}`).join(', ')}`;
  let fix = '';
  if (result === 'needs_rerecording') fix = `, ${msOf(missingMs)} missing: run ${RUN_COMMAND} --segment ${segmentId}`;
  if (result === 'does_not_fit') fix = `, ${msOf(missingMs)} missing: shorten the text or lengthen the demonstration`;
  return `segment ${segmentId}: starts at ${msOf(startMs)}; ${held}; ${result}${fix}`;
}

/** FR-035: builds the track when everything is there; the lines are the fit, or what is missing and the next command. */
async function finishTrack(importer: NarrationImporter, target: NarrationProject): Promise<readonly string[]> {
  const project = { ...target, status: await target.pm.status() };
  const { segments, missingRecordings } = await importer.readiness(project);
  const voices = segments.filter((s) => s.voiceState !== 'current').map((s) =>
    `${s.narrationSegmentId} (${s.voiceState}${s.voiceReason === undefined ? '' : `: ${s.voiceReason}`})`);
  // The track's input is every execution log of the project, so one of a removed segment blocks it. `run` forgets those
  // (Phase 10 FR-070), whichever segment it records.
  const removed = project.status.lines.flatMap(({ kind, key }) =>
    (kind === 'execution-log' && key !== undefined && !segments.some((s) => s.segmentId === key) ? [key] : []));
  if (voices.length > 0 || missingRecordings.length > 0 || removed.length > 0) {
    const toRecord = missingRecordings.length > 0 ? missingRecordings : segments.slice(0, 1).map((s) => s.segmentId);
    const run = `run ${RUN_COMMAND} ${toRecord.map((id) => `--segment ${id}`).join(' ')}, then import the same folder again`;
    return [
      'no narration track yet:',
      ...(voices.length === 0 ? [] : [`  no current voice file: ${voices.join(', ')}; run ${IMPORT_COMMAND}`]),
      ...(missingRecordings.length === 0 ? [] : [`  no current recording: ${missingRecordings.join(', ')}; ${run}`]),
      ...(removed.length === 0 ? [] : [`  removed from demo.json but still recorded: ${removed.join(', ')}; ${run}`]),
    ];
  }
  const fit = await importer.fit(project);
  const track = await importer.buildNarrationTrack(project, fit);
  return [
    ...fit.items.flatMap((item) => (item.kind === 'segment' ? [segmentLine(item)] : [])),
    `narration track ${track.path}: ${msOf(fit.durationMs)}`,
  ];
}

export async function importVoiceCommand(args: readonly string[], io: CliIo,
  deps?: NarrationCommandDeps): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand('import-voice', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`${PREFIX} ${error.message}\n${error.usage}\n`);
    return 2;
  }
  const { confirmText } = parsed;

  try {
    const projectDir = path.resolve(io.cwd, parsed.projectDir);
    const lock = await readLockState(projectDir);
    if (lock.kind === 'live' || lock.kind === 'unreadable') {
      io.stderr(`${lockHeldLine('import-voice', lock)}\n`);
      return 6;
    }
    const inputs = await loadNarrationProject(projectDir, io.env);
    const unknown = confirmText.filter((id) => !inputs.demo.narration.some((n) => n.id === id));
    if (unknown.length > 0) {
      io.stderr(`${PREFIX} --confirm-text: demo.json has no narration segment ` +
        `${unknown.map((id) => `'${id}'`).join(', ')}\n${IMPORT_VOICE_USAGE}\n`);
      return 2;
    }
    const fromDir = path.resolve(io.cwd, parsed.from);
    if (isFolderInProject(inputs.projectDir, fromDir)) {
      io.stderr(`${PREFIX} the --from folder is inside the project; choose a folder outside it\n`);
      return 1;
    }

    const importer = (deps?.createNarration ?? createNarrationImporter)();
    const held: { runId?: string; begun?: Begun } = {};
    try {
      const result = await importer.importVoice(inputs, {
        fromDir, confirmText, env: io.env,
        beginWrite: async () => {
          const begun = await beginWrite(inputs, ['krate-demo', 'import-voice', ...args], io, (runId) => {
            held.runId = runId;
          });
          held.begun = begun;
          return begun.ok ? begun.project : null;
        },
      });
      if (result.kind === 'refused') {
        io.stderr(textOf([...result.refusals.map((r) => `${PREFIX} ${r.fileName}: ${r.reason}: ${r.detail}`),
          ...result.ignored.map((fileName) => `${PREFIX} ignored ${fileName}`)]));
        return 1;
      }
      if (result.kind === 'stopped') {
        io.stderr(textOf([`${PREFIX} ${result.message}`, `replaced: ${namesOf(result.replaced)}`,
          `not replaced: ${namesOf(result.notReplaced)}`]));
        return 1;
      }
      const { begun } = held;
      if (begun?.ok === false) {
        io.stderr(`${begun.line}\n`);
        return begun.exitCode;
      }
      if (begun === undefined || result.kind === 'not_started') throw new Error('the importer broke the beginWrite contract');

      // Printed before the track is built: a track that fails does not take back the import.
      io.stdout(textOf(importLines(result)));
      io.stdout(textOf(await finishTrack(importer, begun.project)));
      return 0;
    } finally {
      if (held.runId !== undefined) await removeLock(inputs.projectDir, held.runId, nodeEngineFs);
    }
  } catch (error) {
    io.stderr(failureLine('import-voice', error));
    return 1;
  }
}
