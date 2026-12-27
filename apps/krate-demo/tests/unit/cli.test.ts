// SC-011: the CLI shell, run as a child process through the module the `krate-demo` script names
// (specs/krate-demo-phase4/spec.md FR-057 to FR-062, FR-052, FR-013; plan section 3.8 and section 7; tasks.md T011).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { CATALOG_DIFF_USAGE, EXPORT_USAGE as CODE_EXPORT_USAGE, parseCommand } from '../../src/cli/usage.ts';
import { runCliChild, withEnv } from '../helpers/cli.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const TEN = ['init', 'export-pack', 'validate', 'run', 'presentation', 'narration-script', 'import-voice', 'preview', 'export',
  'status'];

// krate-demo-phase16 FR-006, SC-008: the workflow steps (plan section 15) that each subcommand's help line names.
const STEPS: readonly (readonly [string, readonly number[]])[] = [
  ['init', [1]],
  ['metadata', [1]],
  ['export-pack', [1]],
  ['validate', [5, 6]],
  ['run', [7, 10]],
  ['narration-script', [8]],
  ['import-voice', [8, 10]],
  ['preview', [9]],
  ['export', [10]],
  ['presentation', []],
  ['catalog-diff', []],
  ['status', []],
];

const TOP_USAGE = 'Usage: krate-demo <subcommand> [options]';
const INIT_USAGE = 'Usage: krate-demo init <projectDir> --module <bundle.vst3>';
const STATUS_USAGE = 'Usage: krate-demo status <projectDir>';
// krate-demo-phase15 FR-001.
const PREVIEW_USAGE = 'Usage: krate-demo preview <projectDir>';
// With krate-demo-phase22 plan section 3.9.
const EXPORT_USAGE = 'Usage: krate-demo export <projectDir> [--preset <id>]';
// krate-demo-phase22 FR-020.
const DIFF_USAGE = 'Usage: krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...';
// krate-demo-phase12 plan section 3.14.
const PRESENTATION_USAGE = `Usage: krate-demo presentation <operation> <projectDir> --host <krate_demo_host.exe>
  [--element <id>] [--action <action>] [--style <style>] [--duration-ms <n>] [--timeout-ms <n>] [--hold-ms <n>]
  [--change <element>:<property>=<true|false>]... [--operation-id <id>] [--before <step>]...`;

function packageVersion(): string {
  const file = fileURLToPath(new URL('../../package.json', import.meta.url));
  const pkg: unknown = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
    throw new Error('package.json has no string version');
  }
  return pkg.version;
}

describe('SC-011 CLI', () => {
  const temp = useTempDir();

  /** A fresh working directory and the environment every child gets (system VST3 roots pointed at temp stubs). */
  const setup = (): { readonly cwd: string; readonly env: NodeJS.ProcessEnv } => {
    const cwd = path.join(temp.path, 'cwd');
    fs.mkdirSync(cwd);
    const env = withEnv(process.env, stubVst3Roots(temp.path).overrides);
    return { cwd, env };
  };

  it('unknown subcommand exits 2', () => {
    const { cwd, env } = setup();
    const result = runCliChild(['frobnicate'], { cwd, env });
    expect(result.status).toBe(2);
    expect(result.stderr).toBe(`krate-demo: unknown subcommand 'frobnicate'\n${TOP_USAGE}\n`);
    expect(result.stdout).toBe('');
  });

  it('unknown option exits 2', () => {
    const { cwd, env } = setup();
    const top = runCliChild(['--bogus'], { cwd, env });
    expect(top.status).toBe(2);
    expect(top.stderr).toBe(`krate-demo: unknown option '--bogus'\n${TOP_USAGE}\n`);

    const dir = path.join(cwd, 'proj');
    const sub = runCliChild(['status', dir, '--bogus'], { cwd, env });
    expect(sub.status).toBe(2);
    expect(sub.stderr).toBe(`krate-demo status: unknown option '--bogus'\n${STATUS_USAGE}\n`);
    expect(fs.existsSync(dir)).toBe(false);
  });

  it('--help and no arguments list ten subcommands', () => {
    const { cwd, env } = setup();
    for (const args of [['--help'], []]) {
      const result = runCliChild(args, { cwd, env });
      expect(result.status).toBe(0);
      expect(result.stderr).toBe('');
      const lines = result.stdout.split('\n');
      for (const name of TEN) {
        expect(lines.some((line) => line.startsWith(`  ${name} `))).toBe(true);
      }
      // Phase 8 plan section 7.2: export-pack is a working subcommand now, with its arguments on its help line.
      const exportPack = lines.find((l) => l.startsWith('  export-pack '));
      expect(exportPack).toContain('<projectDir> --out <parentDir>');
      expect(exportPack).not.toContain('not implemented');
      // Phase 14 (krate-demo-phase14 DS1): so are the two narration commands.
      for (const [name, usage] of [
        ['narration-script', '<projectDir> --out <dir>'],
        ['import-voice', '<projectDir> --from <dir> [--confirm-text <id>]...'],
      ] as const) {
        const line = lines.find((l) => l.startsWith(`  ${name} `));
        expect(line).toContain(usage);
        expect(line).not.toContain('not implemented');
      }
      // Phase 12 (krate-demo-phase12 FR-054): one Presentation API operation from the command line.
      const presentation = lines.find((l) => l.startsWith('  presentation '));
      expect(presentation).toContain('<operation> <projectDir> --host <exe>');
      expect(presentation).not.toContain('not implemented');
      // Phase 15 (krate-demo-phase15 plan section 3.11): the two render commands.
      expect(lines).toContain('  preview <projectDir>  render a small preview, also while voice files are missing (step 9)');
      expect(lines).toContain('  export <projectDir> [--preset <id>]  render the final video with subtitles and chapters, '
        + 'or with --preset the video for one destination (step 10)');
      // Phase 22 (krate-demo-phase22 FR-020, FR-030): the comparison of two snapshots, and the pack that lists the changes.
      expect(lines.find((l) => l.startsWith('  catalog-diff '))).toContain('<old snapshot> <new snapshot> [--demo <demo.json>]...');
      expect(exportPack).toContain('[--changes-from <old snapshot>]');
      // Phase 16 (krate-demo-phase16 FR-006): the step of each subcommand, the guide and the launcher.
      for (const [name, steps] of STEPS) {
        const own = lines.filter((l) => l.startsWith(`  ${name} `));
        expect(own, name).toHaveLength(1);
        const named = [...(own[0] ?? '').matchAll(/\bsteps? (\d+)(?: and (\d+))?/g)]
          .flatMap((m) => m.slice(1))
          .filter(Boolean)
          .map(Number);
        expect(named, name).toEqual(steps);
      }
      expect(result.stdout).toContain('GUIDE.md');
      expect(result.stdout).toContain('krate-demo.cmd');
      expect(result.stdout).toContain('steps 2 to 5');
      expect(result.stdout).toContain('calls no model');
    }
  });

  it('no word of the help text says "not implemented"', () => {
    const { cwd, env } = setup();
    const result = runCliChild(['--help'], { cwd, env });
    expect(result.status).toBe(0);
    expect(result.stdout).toContain(TOP_USAGE);
    expect(result.stdout).not.toMatch(/not implemented/i);
  });

  it('--version prints the package version', () => {
    const { cwd, env } = setup();
    const result = runCliChild(['--version'], { cwd, env });
    expect(result.status).toBe(0);
    expect(result.stdout).toBe(`${packageVersion()}\n`);
    expect(result.stdout).toBe('0.1.0\n');
    expect(result.stderr).toBe('');
  });

  it('presentation without arguments exits 2 with its usage', () => {
    const { cwd, env } = setup();
    const before = listTree(cwd);
    const result = runCliChild(['presentation'], { cwd, env });
    expect(result.status).toBe(2);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(`krate-demo presentation: missing <operation>\n${PRESENTATION_USAGE}\n`);
    expect(listTree(cwd)).toEqual(before);
  });

  const USAGE = { init: INIT_USAGE, status: STATUS_USAGE, preview: PREVIEW_USAGE, export: EXPORT_USAGE,
    'catalog-diff': DIFF_USAGE } as const;

  // [args, subcommand, what the first line must name]
  const USAGE_CASES: readonly (readonly [readonly string[], keyof typeof USAGE, string])[] = [
    [['init'], 'init', '<projectDir>'],
    [['init', 'p'], 'init', '--module'],
    [['init', 'p', '--module'], 'init', '--module'],
    [['init', 'p', 'q', '--module', 'X.vst3'], 'init', "'q'"],
    [['status'], 'status', '<projectDir>'],
    [['status', 'a', 'b'], 'status', "'b'"],
    [['preview'], 'preview', 'missing <projectDir>'],
    [['preview', 'a', 'b'], 'preview', "unexpected argument 'b'"],
    [['preview', 'a', '--bogus'], 'preview', "unknown option '--bogus'"],
    [['export'], 'export', 'missing <projectDir>'],
    [['export', 'a', 'b'], 'export', "unexpected argument 'b'"],
    [['export', 'a', '--bogus'], 'export', "unknown option '--bogus'"],
    [['export', 'a', '--preset'], 'export', "option '--preset' needs a value"],
    [['export', 'a', '--preset', 'web', '--preset', 'web'], 'export', "option '--preset' is given more than once"],
    [['catalog-diff'], 'catalog-diff', 'missing <old snapshot>'],
    [['catalog-diff', 'a'], 'catalog-diff', 'missing <new snapshot>'],
    [['catalog-diff', 'a', 'b', 'c'], 'catalog-diff', "unexpected argument 'c'"],
    [['catalog-diff', 'a', 'b', '--bogus'], 'catalog-diff', "unknown option '--bogus'"],
    [['catalog-diff', 'a', 'b', '--demo'], 'catalog-diff', "option '--demo' needs a value"],
  ];

  it.each(USAGE_CASES)('usage error exits 2: %j', (args, sub, named) => {
    const { cwd, env } = setup();
    fs.mkdirSync(path.join(cwd, 'X.vst3'));
    const before = listTree(cwd);

    const result = runCliChild(args, { cwd, env });

    expect(result.status).toBe(2);
    expect(result.stdout).toBe('');
    const lines = result.stderr.split('\n');
    expect(lines).toHaveLength(3);
    expect(lines[0]?.startsWith(`krate-demo ${sub}: `)).toBe(true);
    expect(lines[0]).toContain(named);
    expect(lines[1]).toBe(USAGE[sub]);
    expect(lines[2]).toBe('');
    expect(listTree(cwd)).toEqual(before);
  });
});

describe('krate-demo-phase22: the new arguments', () => {
  it('catalog-diff takes two files, and --demo in order', () => {
    expect(parseCommand('catalog-diff', ['a', 'b'])).toStrictEqual(
      { sub: 'catalog-diff', oldSnapshot: 'a', newSnapshot: 'b', demos: [] });
    expect(parseCommand('catalog-diff', ['a', 'b', '--demo', 'y', '--demo', 'x']).demos).toEqual(['y', 'x']);
  });

  it('export has a preset only when it is given', () => {
    expect(parseCommand('export', ['p'])).toStrictEqual({ sub: 'export', projectDir: 'p' });
    expect(parseCommand('export', ['p', '--preset', 'web'])).toStrictEqual({ sub: 'export', projectDir: 'p', preset: 'web' });
  });

  it('the usage lines are exported', () => {
    expect(CATALOG_DIFF_USAGE).toBe(DIFF_USAGE);
    expect(CODE_EXPORT_USAGE).toBe(EXPORT_USAGE);
  });
});
