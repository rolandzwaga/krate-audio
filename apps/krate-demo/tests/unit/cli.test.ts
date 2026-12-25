// SC-011: the CLI shell, run as a child process through the module the `krate-demo` script names
// (specs/krate-demo-phase4/spec.md FR-057 to FR-062, FR-052, FR-013; plan section 3.8 and section 7; tasks.md T011).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { runCliChild, withEnv } from '../helpers/cli.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

// The test's own copy of FR-059's table (export-pack left it in Phase 8, krate-demo-phase8 tasks.md T002;
// narration-script and import-voice in Phase 14, krate-demo-phase14 tasks.md T002).
const STUBS: readonly (readonly [string, number])[] = [
  ['preview', 15],
  ['export', 15],
];

const TEN = ['init', 'export-pack', 'validate', 'run', 'presentation', 'narration-script', 'import-voice', 'preview', 'export',
  'status'];

const TOP_USAGE = 'Usage: krate-demo <subcommand> [options]';
const INIT_USAGE = 'Usage: krate-demo init <projectDir> --module <bundle.vst3>';
const STATUS_USAGE = 'Usage: krate-demo status <projectDir>';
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

  it.each(STUBS)('%s exits 3 naming Phase %i', (stub, phase) => {
    const { cwd, env } = setup();
    fs.writeFileSync(path.join(cwd, 'note.txt'), 'cwd content');
    const project = path.join(temp.path, 'project');
    fs.mkdirSync(project);
    fs.writeFileSync(path.join(project, 'project.json'), '{"schemaVersion":1}\n');
    fs.mkdirSync(path.join(project, 'plans'));
    fs.writeFileSync(path.join(project, 'plans', 'demo.json'), '{}\n');
    const cwdBefore = listTree(cwd);
    const projectBefore = listTree(project);
    const expected = `krate-demo ${stub}: not implemented yet (roadmap Phase ${String(phase)})\n`;

    for (const args of [[stub], [stub, project, '--anything']]) {
      const result = runCliChild(args, { cwd, env });
      expect(result.signal).toBeNull();
      expect(result.status).toBe(3);
      expect(result.stderr).toBe(expected);
      expect(result.stdout).toBe('');
    }

    expect(listTree(cwd)).toEqual(cwdBefore);
    expect(listTree(project)).toEqual(projectBefore);
  });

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
      for (const [stub, phase] of STUBS) {
        const line = lines.find((l) => l.startsWith(`  ${stub} `));
        expect(line).toContain(`roadmap Phase ${String(phase)}`);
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
      expect(result.stdout).toContain('steps 2 to 5');
      expect(result.stdout).toContain('calls no model');
    }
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

  // [args, subcommand, what the first line must name]
  const USAGE_CASES: readonly (readonly [readonly string[], 'init' | 'status', string])[] = [
    [['init'], 'init', '<projectDir>'],
    [['init', 'p'], 'init', '--module'],
    [['init', 'p', '--module'], 'init', '--module'],
    [['init', 'p', 'q', '--module', 'X.vst3'], 'init', "'q'"],
    [['status'], 'status', '<projectDir>'],
    [['status', 'a', 'b'], 'status', "'b'"],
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
    expect(lines[1]).toBe(sub === 'init' ? INIT_USAGE : STATUS_USAGE);
    expect(lines[2]).toBe('');
    expect(listTree(cwd)).toEqual(before);
  });
});
