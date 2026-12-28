// Argument parsing for the working subcommands and the usage errors (plan §3.8; FR-062, FR-013; Phase 6
// specs/krate-demo-phase6/plan.md section 3.20 adds `metadata`, FR-051, FR-057; Phase 7 specs/krate-demo-phase7/plan.md
// section 3.18 adds `validate` and `run`, FR-060, FR-061; Phase 8 specs/krate-demo-phase8/plan.md section 3.9 adds
// `export-pack`, FR-001; Phase 14 specs/krate-demo-phase14/plan.md section 3.13 adds `narration-script` and
// `import-voice`, DS1; Phase 12 specs/krate-demo-phase12/plan.md section 3.14 adds `presentation`, whose arguments
// presentation-args.ts parses; Phase 15 specs/krate-demo-phase15/plan.md section 3.11 adds `preview` and `export`;
// Phase 22 specs/krate-demo-phase22/plan.md sections 3.6 and 3.9 adds `catalog-diff`, `export --preset` and
// `export-pack --changes-from`).
// util.parseArgs with strict: true (https://nodejs.org/docs/latest-v24.x/api/util.html, util.parseArgs([config])):
// an unknown option throws ERR_PARSE_ARGS_UNKNOWN_OPTION, an option without its value
// ERR_PARSE_ARGS_INVALID_OPTION_VALUE (both measured on Node v24.23.0).

import { parseArgs } from 'node:util';

import { parsePresentationArgs } from './presentation-args.ts';
import type { ParsedPresentationCommand } from './presentation-args.ts';

export const TOP_USAGE = 'Usage: krate-demo <subcommand> [options]';
export const INIT_USAGE = 'Usage: krate-demo init <projectDir> --module <bundle.vst3>';
export const STATUS_USAGE = 'Usage: krate-demo status <projectDir>';
export const METADATA_USAGE =
  'Usage: krate-demo metadata <projectDir> --host <krate_demo_host.exe> --sidecar <metadata.json>';
export const VALIDATE_USAGE = 'Usage: krate-demo validate <projectDir>';
export const RUN_USAGE =
  'Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]';
export const EXPORT_PACK_USAGE =
  'Usage: krate-demo export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]';
export const NARRATION_SCRIPT_USAGE = 'Usage: krate-demo narration-script <projectDir> --out <dir>';
export const IMPORT_VOICE_USAGE =
  'Usage: krate-demo import-voice <projectDir> --from <dir> [--confirm-text <id>]...';
export const PREVIEW_USAGE = 'Usage: krate-demo preview <projectDir>';
export const EXPORT_USAGE = 'Usage: krate-demo export <projectDir> [--preset <id>]';
export const CATALOG_DIFF_USAGE =
  'Usage: krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...';
export const PRESENTATION_USAGE = `Usage: krate-demo presentation <operation> <projectDir> --host <krate_demo_host.exe>
  [--element <id>] [--action <action>] [--style <style>] [--duration-ms <n>] [--timeout-ms <n>] [--hold-ms <n>]
  [--change <element>:<property>=<true|false>]... [--operation-id <id>] [--before <step>]...`;

/** A command line the subcommand cannot run: `message` names the problem, `usage` is the subcommand's usage line. */
export class UsageError extends Error {
  override name = 'UsageError';
  readonly usage: string;

  constructor(message: string, usage: string) {
    super(message);
    this.usage = usage;
  }
}

export type CommandName =
  | 'init' | 'status' | 'metadata' | 'validate' | 'run' | 'export-pack' | 'narration-script' | 'import-voice'
  | 'preview' | 'export' | 'presentation' | 'catalog-diff';

export type ParsedCommand =
  | { readonly sub: 'init'; readonly projectDir: string; readonly module: string }
  | { readonly sub: 'status'; readonly projectDir: string }
  | { readonly sub: 'metadata'; readonly projectDir: string; readonly host: string; readonly sidecar: string }
  | { readonly sub: 'validate'; readonly projectDir: string }
  | { readonly sub: 'run'; readonly projectDir: string; readonly host: string; readonly dryRun: boolean;
      readonly segments: readonly string[]; readonly resume: boolean }
  | { readonly sub: 'export-pack'; readonly projectDir: string; readonly out: string; readonly changesFrom?: string }
  | { readonly sub: 'narration-script'; readonly projectDir: string; readonly out: string }
  | { readonly sub: 'import-voice'; readonly projectDir: string; readonly from: string;
      readonly confirmText: readonly string[] }
  | { readonly sub: 'preview'; readonly projectDir: string }
  | { readonly sub: 'export'; readonly projectDir: string; readonly preset?: string }
  | { readonly sub: 'catalog-diff'; readonly oldSnapshot: string; readonly newSnapshot: string;
      readonly demos: readonly string[] }
  | ParsedPresentationCommand;

const USAGE: Readonly<Record<CommandName, string>> = {
  init: INIT_USAGE,
  status: STATUS_USAGE,
  metadata: METADATA_USAGE,
  validate: VALIDATE_USAGE,
  run: RUN_USAGE,
  'export-pack': EXPORT_PACK_USAGE,
  'narration-script': NARRATION_SCRIPT_USAGE,
  'import-voice': IMPORT_VOICE_USAGE,
  preview: PREVIEW_USAGE,
  export: EXPORT_USAGE,
  presentation: PRESENTATION_USAGE,
  'catalog-diff': CATALOG_DIFF_USAGE,
};

function errorCode(error: unknown): unknown {
  return error instanceof Error && 'code' in error ? error.code : undefined;
}

/** The problem a parseArgs error names, in this CLI's words. */
export function parseProblem(error: unknown): string {
  const message = error instanceof Error ? error.message : String(error);
  const quoted = /'([^']+)'/.exec(message)?.[1];
  const code = errorCode(error);
  if (code === 'ERR_PARSE_ARGS_UNKNOWN_OPTION' && quoted !== undefined) return `unknown option '${quoted}'`;
  if (code === 'ERR_PARSE_ARGS_INVALID_OPTION_VALUE' && quoted !== undefined) {
    return `option '${quoted.split(' ')[0] ?? quoted}' needs a value`;
  }
  return message.split('\n')[0] ?? message;
}

/** Parses the arguments after `sub`; throws UsageError for anything FR-062 calls a usage error. */
export function parseCommand<S extends CommandName>(sub: S, args: readonly string[]): Extract<ParsedCommand, { sub: S }>;
export function parseCommand(sub: CommandName, args: readonly string[]): ParsedCommand {
  if (sub === 'presentation') return parsePresentationArgs(args);
  const usage = USAGE[sub];
  const strictParse = <T>(parse: () => T): T => {
    try {
      return parse();
    } catch (error) {
      throw new UsageError(parseProblem(error), usage);
    }
  };
  const onePositional = (positionals: readonly string[]): string => {
    const [projectDir, extra] = positionals;
    if (projectDir === undefined) throw new UsageError('missing <projectDir>', usage);
    if (extra !== undefined) throw new UsageError(`unexpected argument '${extra}'`, usage);
    return projectDir;
  };
  // parseArgs takes the last value of a repeated option in silence, so such an option is read with `multiple`.
  const atMostOnce = (option: string, given: readonly string[] | undefined): string | undefined => {
    if (given !== undefined && given.length > 1) throw new UsageError(`option '--${option}' is given more than once`, usage);
    return given?.[0];
  };

  if (sub === 'status' || sub === 'validate' || sub === 'preview') {
    const { positionals } = strictParse(() =>
      parseArgs({ args: [...args], options: {}, strict: true, allowPositionals: true }),
    );
    return { sub, projectDir: onePositional(positionals) };
  }
  if (sub === 'export') {
    const { values, positionals } = strictParse(() =>
      parseArgs({
        args: [...args],
        options: { preset: { type: 'string', multiple: true } },
        strict: true,
        allowPositionals: true,
      }),
    );
    const projectDir = onePositional(positionals);
    const preset = atMostOnce('preset', values.preset);
    return { sub, projectDir, ...(preset === undefined ? {} : { preset }) };
  }
  if (sub === 'catalog-diff') {
    const { values, positionals } = strictParse(() =>
      parseArgs({
        args: [...args],
        options: { demo: { type: 'string', multiple: true } },
        strict: true,
        allowPositionals: true,
      }),
    );
    const [oldSnapshot, newSnapshot, extra] = positionals;
    if (oldSnapshot === undefined) throw new UsageError('missing <old snapshot>', usage);
    if (newSnapshot === undefined) throw new UsageError('missing <new snapshot>', usage);
    if (extra !== undefined) throw new UsageError(`unexpected argument '${extra}'`, usage);
    return { sub, oldSnapshot, newSnapshot, demos: values.demo ?? [] };
  }
  if (sub === 'run') {
    // Phase 10 FR-061, FR-077: one mode per run; --resume takes no --segment and no --dry-run.
    const { values, positionals } = strictParse(() =>
      parseArgs({
        args: [...args],
        options: {
          host: { type: 'string' },
          'dry-run': { type: 'boolean' },
          segment: { type: 'string', multiple: true },
          resume: { type: 'boolean' },
        },
        strict: true,
        allowPositionals: true,
      }),
    );
    const projectDir = onePositional(positionals);
    if (values.host === undefined) throw new UsageError('missing --host <exe>', usage);
    const dryRun = values['dry-run'] === true;
    const resume = values.resume === true;
    const segments = values.segment ?? [];
    if (dryRun && resume) throw new UsageError('--dry-run cannot be combined with --resume', usage);
    if (resume && segments.length > 0) throw new UsageError('--resume cannot be combined with --segment', usage);
    return { sub, projectDir, host: values.host, dryRun, segments, resume };
  }
  if (sub === 'metadata') {
    // --host and --sidecar are required on every run, regeneration included (FR-057).
    const { values, positionals } = strictParse(() =>
      parseArgs({
        args: [...args],
        options: { host: { type: 'string' }, sidecar: { type: 'string' } },
        strict: true,
        allowPositionals: true,
      }),
    );
    const projectDir = onePositional(positionals);
    if (values.host === undefined) throw new UsageError('missing --host <exe>', usage);
    if (values.sidecar === undefined) throw new UsageError('missing --sidecar <file>', usage);
    return { sub, projectDir, host: values.host, sidecar: values.sidecar };
  }
  if (sub === 'export-pack') {
    const { values, positionals } = strictParse(() =>
      parseArgs({
        args: [...args],
        options: { out: { type: 'string' }, 'changes-from': { type: 'string', multiple: true } },
        strict: true,
        allowPositionals: true,
      }),
    );
    const projectDir = onePositional(positionals);
    if (values.out === undefined) throw new UsageError('missing --out <parentDir>', usage);
    const changesFrom = atMostOnce('changes-from', values['changes-from']);
    return { sub, projectDir, out: values.out, ...(changesFrom === undefined ? {} : { changesFrom }) };
  }
  if (sub === 'narration-script') {
    const { values, positionals } = strictParse(() =>
      parseArgs({ args: [...args], options: { out: { type: 'string' } }, strict: true, allowPositionals: true }),
    );
    const projectDir = onePositional(positionals);
    if (values.out === undefined) throw new UsageError('missing --out <dir>', usage);
    return { sub, projectDir, out: values.out };
  }
  if (sub === 'import-voice') {
    const { values, positionals } = strictParse(() =>
      parseArgs({
        args: [...args],
        options: { from: { type: 'string' }, 'confirm-text': { type: 'string', multiple: true } },
        strict: true,
        allowPositionals: true,
      }),
    );
    const projectDir = onePositional(positionals);
    if (values.from === undefined) throw new UsageError('missing --from <dir>', usage);
    return { sub, projectDir, from: values.from, confirmText: values['confirm-text'] ?? [] };
  }
  const { values, positionals } = strictParse(() =>
    parseArgs({ args: [...args], options: { module: { type: 'string' } }, strict: true, allowPositionals: true }),
  );
  const projectDir = onePositional(positionals);
  if (values.module === undefined) throw new UsageError('missing required option --module <bundle.vst3>', usage);
  return { sub, projectDir, module: values.module };
}
