// `krate-demo run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]` (specs/krate-demo-phase10/spec.md
// FR-061 to FR-063, FR-073, FR-077; plan section 3.13, PD7, PD12, PD13): the command, its stdin and signal controls, the
// printed run report and the progress lines. Its static imports reach no host module and no capture controller: the
// engine loads both by `import()` once stage 1 has passed (src/engine/defaults.ts, PD7), so an invalid file starts
// nothing. CliIo and ExitCode come from run.ts as types only (Phase 7 PD14).

import * as path from 'node:path';
import { createInterface } from 'node:readline';

import { createExecutionEngine } from '../engine/index.ts';
import type { DryRunOutline, EngineDeps, ExecutionEngine, RunRequest, RunResult } from '../engine/index.ts';
import type { Warning } from '../engine/categories.ts';
import type { LoggedFinding } from '../engine/execution-log.ts';
import { lockHeldLine, readLockState } from '../engine/jobs.ts';
import type { RunEvent, RunRecord } from '../engine/jobs.ts';
import { readRunConfiguration } from '../engine/run-configuration.ts';
import { canonicalJson } from '../project/canonical.ts';
import { ProjectError } from '../project/errors.ts';
import { expectedPath } from '../project/kinds.ts';
import type { Allowed } from '../validator/findings.ts';
import { renderReportText } from '../validator/render-text.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, RUN_USAGE, UsageError } from './usage.ts';
import { failureLine } from './validation-inputs.ts';

export interface LineSource extends AsyncIterable<string> { close(): void }
export interface SignalSeam {
  on(name: 'SIGINT' | 'SIGBREAK', handler: () => void): void;
  off(name: 'SIGINT' | 'SIGBREAK', handler: () => void): void;
}

/** `process.on` / `process.off`. */
export const processSignals: SignalSeam = {
  on: (name, handler) => {
    process.on(name, handler);
  },
  off: (name, handler) => {
    process.off(name, handler);
  },
};

/**
 * node:readline over `input` with `crlfDelay: Infinity`, so CR LF is one line break
 * (https://nodejs.org/docs/latest-v24.x/api/readline.html, readline.createInterface(options)). The interface starts
 * reading at once, so every `'line'` event is queued and the iterator drains the queue: no line is lost before the
 * iteration starts. The iteration ends at the interface's `'close'` (end of input, or `close()`, which calls
 * `rl.close()`).
 */
export function readlineLines(input: NodeJS.ReadableStream): LineSource {
  const rl = createInterface({ input, crlfDelay: Infinity });
  const queue: string[] = [];
  let closed = false;
  let wake: (() => void) | null = null;
  const notify = (): void => {
    const w = wake;
    wake = null;
    w?.();
  };
  rl.on('line', (line) => {
    queue.push(line);
    notify();
  });
  rl.on('close', () => {
    closed = true;
    notify();
  });
  return {
    async *[Symbol.asyncIterator]() {
      for (;;) {
        const line = queue.shift();
        if (line !== undefined) {
          yield line;
          continue;
        }
        if (closed) return;
        await new Promise<void>((resolve) => {
          wake = resolve;
        });
      }
    },
    close() {
      rl.close();
    },
  };
}

/**
 * One stdin line (FR-073): `pause`, `continue` and `abort`, trimmed and case-sensitive, call the engine; any other line
 * prints one warning line and is ignored.
 */
export function handleStdinLine(line: string, engine: Pick<ExecutionEngine, 'pause' | 'continue' | 'abort'>,
  stderr: (text: string) => void): void {
  const command = line.trim();
  if (command === 'pause') engine.pause();
  else if (command === 'continue') engine.continue();
  else if (command === 'abort') engine.abort('stdin abort');
  else stderr(`krate-demo run: ignored stdin line '${line}' (pause, continue, abort)\n`);
}

export interface RunCommandDeps { readonly engine?: Partial<EngineDeps> }

/** plan section 3.2: `krate-demo run: <path>: <reason>[ at <pointer>]: <message>`. */
function runConfigurationLine(read: { readonly path: string; readonly reason: string; readonly pointer?: string;
  readonly message: string }): string {
  const at = read.pointer === undefined || read.pointer === '' ? '' : ` at ${read.pointer}`;
  return `krate-demo run: ${read.path}: ${read.reason}${at}: ${read.message}\n`;
}

function requestOf(parsed: { readonly projectDir: string; readonly host: string; readonly dryRun: boolean;
  readonly segments: readonly string[]; readonly resume: boolean }, args: readonly string[], io: CliIo,
  projectDir: string): RunRequest {
  const segmentMode = parsed.segments.length > 0;
  return {
    projectDir,
    hostExe: path.resolve(io.cwd, parsed.host),
    mode: parsed.resume ? 'resume' : segmentMode ? 'segments' : 'full',
    ...(segmentMode ? { segmentIds: parsed.segments } : {}),
    dryRun: parsed.dryRun,
    env: io.env,
    commandLine: ['krate-demo', 'run', ...args],
  };
}

/** Plan section 3.13 flow step 7: what each result kind prints. */
async function printResult(result: RunResult, io: CliIo, projectDir: string, fs: EngineDeps['fs'] | undefined): Promise<void> {
  switch (result.kind) {
    case 'usage':
      io.stderr(`krate-demo run: ${result.message}\n${RUN_USAGE}\n`);
      return;
    case 'stage1_failed':
      io.stdout(renderReportText(result.report));
      return;
    case 'lock_held': {
      // The lock as it is now gives the full line (its start time and the delete command, plan section 3.3).
      const state = await readLockState(projectDir, fs);
      io.stderr(state.kind === 'live' || state.kind === 'unreadable'
        ? `${lockHeldLine('run', state)}\n`
        : `krate-demo run: precondition_failed: lock_held: ${result.lockPath} was held by run ${result.runId}, ` +
          `pid ${String(result.pid)}\n`);
      return;
    }
    case 'dry_run':
      io.stdout(renderDryRunOutline(result.outline));
      return;
    case 'dry_run_refused':
      io.stderr(`krate-demo run: precondition_failed: demo_file_changed: ${result.message}\n`);
      return;
    case 'ran':
      if (result.stage2Report !== undefined) io.stdout(renderReportText(result.stage2Report));
      io.stdout(renderRunReport(result.record));
      return;
  }
}

export async function runRunCommand(args: readonly string[], io: CliIo, deps?: RunCommandDeps): Promise<ExitCode> {
  // 1. The arguments.
  let parsed;
  try {
    parsed = parseCommand('run', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo run: ${error.message}\n${error.usage}\n`);
    return 2;
  }
  const projectDir = path.resolve(io.cwd, parsed.projectDir);
  const fs = deps?.engine?.fs;

  // 2. The run configuration (FR-009): any refusal is a usage error, before any lock, host or write.
  const configuration = await readRunConfiguration(projectDir, fs);
  if (!configuration.ok) {
    io.stderr(runConfigurationLine(configuration));
    return 2;
  }

  // 3. The engine; 4. the controls.
  const engine = createExecutionEngine({
    onWarning: (warning) => {
      io.stderr(`krate-demo run: warning ${warningText(warning)}\n`);
    },
    ...deps?.engine,
  });
  const signals = io.signals ?? processSignals;
  const onSigint = (): void => {
    engine.abort('signal SIGINT');
  };
  const onSigbreak = (): void => {
    engine.abort('signal SIGBREAK');
  };
  signals.on('SIGINT', onSigint);
  signals.on('SIGBREAK', onSigbreak);
  const lines = io.stdinLines?.();
  if (lines !== undefined) {
    void (async () => {
      for await (const line of lines) handleStdinLine(line, engine, io.stderr);
    })().catch((error: unknown) => {
      io.stderr(`krate-demo run: stdin: ${error instanceof Error ? error.message : String(error)}\n`);
    });
  }
  const unsubscribe = engine.onEvent((event) => {
    const line = progressLine(event);
    if (line !== null) io.stderr(line);
  });

  // 5. The run; 6. the controls are unbound before anything is printed.
  let result: RunResult;
  try {
    result = await engine.run(requestOf(parsed, args, io, projectDir));
  } catch (error) {
    // A thrown input refusal is FR-003's `input_not_current` (plan section 3.9 row `requireCurrentInputs`), exit 6;
    // anything else names itself through the shared failure line, exit 1, as Phase 7's gate did.
    if (error instanceof ProjectError && (error.code === 'E_INPUT_NOT_RECORDED' || error.code === 'E_INPUT_NOT_CURRENT')) {
      io.stderr(`krate-demo run: precondition_failed: input_not_current: ${error.message}\n`);
      return 6;
    }
    io.stderr(failureLine('run', error));
    return 1;
  } finally {
    unsubscribe();
    signals.off('SIGINT', onSigint);
    signals.off('SIGBREAK', onSigbreak);
    lines?.close();
  }

  // 7. What the result prints; 8. its exit code.
  await printResult(result, io, projectDir, fs);
  return result.exitCode;
}

// ---- Rendering ------------------------------------------------------------------------------------------------------

/** `<category>` or `<category>: <reason>`. */
function categoryText(category: string, reason: string | null): string {
  return reason === null ? category : `${category}: ${reason}`;
}

/** ` (<category>[: <reason>])`, empty without a category. */
function categorySuffix(category: string | null, reason: string | null): string {
  return category === null ? '' : ` (${categoryText(category, reason)})`;
}

function renderAllowed(allowed: Allowed): string {
  const more = (n: number | undefined): string => (n !== undefined && n > 0 ? ` (and ${String(n)} more)` : '');
  if ('min' in allowed) return `${String(allowed.min)}..${String(allowed.max)}`;
  if ('values' in allowed) return allowed.values.map(String).join(', ') + more(allowed.more);
  if ('steps' in allowed) {
    const steps = allowed.steps.map((s) => (s.name === undefined ? String(s.value) : `${s.name} (${String(s.value)})`));
    return steps.join(', ') + more(allowed.more);
  }
  return allowed.description;
}

/**
 * FR-037: the validation report's text form of a finding (src/validator/render-text.ts `findingBlock`), with the action,
 * its element and the contract's error code when a presentation action or an initial step failed
 * (specs/krate-demo-phase12/spec.md FR-051).
 */
function findingLines(f: LoggedFinding): string[] {
  const p = f.presentation;
  return [
    `${f.severity.toUpperCase()} ${f.ruleId} at ${f.path}`,
    `  value: ${f.value === undefined ? '(absent)' : canonicalJson(f.value)}`,
    ...(p === undefined ? [] : [
      `  action: ${p.action}`,
      ...(p.elementId === undefined ? [] : [`  element: ${p.elementId}`]),
      `  error: ${categoryText(p.errorCode, p.reason ?? null)}`,
    ]),
    `  allowed: ${renderAllowed(f.allowed)}`,
    `  fix: ${f.fixHint}`,
    `  ${f.message}`,
  ];
}

/** `<name>[ (segment <id>)]: <message>`. */
function warningText(w: Warning): string {
  return `${w.name}${w.segmentId === null ? '' : ` (segment ${w.segmentId})`}: ${w.message}`;
}

const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;

/**
 * FR-063, pinned by SC-018: the run's state and exit code, then per segment the id, outcome, category, attempts and
 * the recorded paths (a completed or kept segment's three replay kinds), the findings in the validation report's text
 * form, and the warnings. LF only, one final newline.
 */
export function renderRunReport(record: RunRecord): string {
  const exit = record.exitCode === null ? 'none' : String(record.exitCode);
  const sections: string[][] = [[
    `krate-demo run report: run ${record.runId} ${record.state}${categorySuffix(record.category, record.reason)}, exit ${exit}`,
    `demo.json sha256 ${record.demoSha256}`,
    `run configuration sha256 ${record.runConfigurationSha256}`,
  ]];

  if (record.segments.length === 0) {
    sections.push(['Segments: none']);
  } else {
    sections.push(['Segments', ...record.segments.flatMap((s) => {
      const count = `${String(s.attempts.length)} attempt${s.attempts.length === 1 ? '' : 's'}`;
      const recorded = s.outcome === 'completed' || s.outcome === 'kept'
        ? REPLAY_KINDS.map((kind) => `  recorded ${expectedPath(kind, s.id)}`)
        : [];
      return [
        `segment ${s.id}: ${s.outcome}${categorySuffix(s.category, s.reason)}, ${count}`,
        ...s.attempts.map((a) => `  attempt ${String(a.attempt)}: ${a.outcome}${categorySuffix(a.category, a.reason)}, ${a.dir}`),
        ...recorded,
      ];
    })]);
  }

  sections.push(record.findings.length === 0 ? ['Findings: none'] : ['Findings', ...record.findings.flatMap(findingLines)]);
  sections.push(record.warnings.length === 0
    ? ['Warnings: none']
    : ['Warnings', ...record.warnings.map(warningText)]);

  return sections.map((lines) => lines.join('\n')).join('\n\n') + '\n';
}

/**
 * FR-063: one stderr line per segment-level event of DS10 (a segment started, its entry applied, or ended) and per
 * control event (a retry, a pause, a continue), null for the run-level and the within-take events, which the run event
 * log keeps.
 */
export function progressLine(event: RunEvent): string | null {
  switch (event.type) {
    case 'segment_started':
      return `krate-demo run: segment ${event.segmentId} started, attempt ${String(event.attempt)}\n`;
    case 'entry_applied':
      return `krate-demo run: segment ${event.segmentId} entry applied\n`;
    case 'segment_ended':
      return `krate-demo run: segment ${event.segmentId} ${event.outcome}${categorySuffix(event.category, event.reason)}\n`;
    case 'retry_scheduled':
      return `krate-demo run: segment ${event.segmentId} retries as attempt ${String(event.nextAttempt)} after ` +
        `${categoryText(event.category, event.reason)}\n`;
    case 'paused':
      return event.segmentId === null
        ? 'krate-demo run: paused between segments\n'
        : `krate-demo run: paused in segment ${event.segmentId}\n`;
    case 'continued':
      return event.segmentId === null
        ? 'krate-demo run: continued\n'
        : `krate-demo run: continued, segment ${event.segmentId} runs again\n`;
    default:
      return null;
  }
}

type OutlineSegment = DryRunOutline['segments'][number];

/** Where a hold is: at its marker, at the end of its wait, or at the segment's end. */
function holdPlace(s: OutlineSegment, actionIndex: number | null): string {
  if (actionIndex === null) return 'at the end of the segment';
  const marker = s.narration.holdPoints.find((p) => p.actionIndex === actionIndex)?.marker ?? null;
  const at = marker === null ? 'at the end of a wait' : `at marker ${marker}`;
  return `${at}  /segments/${String(s.index)}/actions/${String(actionIndex)}`;
}

/** specs/krate-demo-phase14/spec.md FR-024: the voice state, what sets the timing and why, and each hold. */
function narrationLines(s: OutlineSegment): string[] {
  const n = s.narration;
  const reason = n.reason === undefined ? '' : ` (${n.reason})`;
  return [
    `  narration ${n.narrationSegmentId}: voice ${n.voiceState}, timing from the ${n.source}${reason}`,
    ...n.holds.map((h) => `  hold ${String(h.holdMs)} ms ${holdPlace(s, h.actionIndex)}`),
  ];
}

/**
 * FR-014's outline as text: per segment its duration, actions, live actions, run-time starts, markers and narration
 * timing, then the warnings. The holds come from stage 1's facts, so the last line says that they can still move.
 */
export function renderDryRunOutline(outline: DryRunOutline): string {
  const lines = [`krate-demo run --dry-run: demo.json sha256 ${outline.demoSha256}, ${String(outline.segments.length)} segments`];
  for (const s of outline.segments) {
    lines.push(`segment ${s.id} (index ${String(s.index)}): ${String(s.durationMs)} ms, ${String(s.durationSamples)} ` +
      `samples, ${String(s.actionCount)} actions`);
    for (const a of s.liveActions) lines.push(`  live ${a.type} at ${String(a.atMs)} ms  ${a.path}`);
    for (const r of s.runTimeStarts) lines.push(`  run-time start ${r.parameter}, cleared by ${r.clearedBy}  ${r.path}`);
    for (const m of s.markers) lines.push(`  marker ${m.marker} at ${String(m.atMs)} ms  ${m.path}`);
    lines.push(...narrationLines(s));
  }
  for (const w of outline.warnings) lines.push(`warning ${warningText(w)}`);
  lines.push("The loaded plugin's facts can still move a hold.");
  return `${lines.join('\n')}\n`;
}
