// FR-051, FR-057, SC-015, SC-023: the `metadata` subcommand's command line, run as a child process through the module
// the `krate-demo` script names, and the Phase 4 `init` it must leave unchanged (specs/krate-demo-phase6/plan.md
// section 3.20, PD10, section 7.2 row `metadata-cli.test.ts`; tasks.md T040). A child cannot take an injected host,
// so every case here stops before a host would start; the generation itself is `metadata-command.test.ts`'s.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { createProject } from '../../src/project/index.ts';
import { runCliChild, withEnv } from '../helpers/cli.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

// The test's own copies of the usage lines (plan section 3.20; Phase 4 plan section 3.8).
const METADATA_USAGE = 'Usage: krate-demo metadata <projectDir> --host <krate_demo_host.exe> --sidecar <metadata.json>';
const INIT_USAGE = 'Usage: krate-demo init <projectDir> --module <bundle.vst3>';

// Phase 4 FR-059's table, copied by hand (export-pack left it in Phase 8, krate-demo-phase8 tasks.md T002;
// narration-script and import-voice in Phase 14, krate-demo-phase14 tasks.md T002).
const STUBS: readonly (readonly [string, number])[] = [
  ['preview', 15],
  ['export', 15],
];

const GOLDEN = fileURLToPath(new URL('../fixtures/metadata/init-manifest.phase4.json', import.meta.url));

function packageVersion(): string {
  const pkg: unknown = JSON.parse(fs.readFileSync(new URL('../../package.json', import.meta.url), 'utf8'));
  if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
    throw new Error('package.json has no string version');
  }
  return pkg.version;
}

/** A JSON string literal's content: the value JSON-escaped, without its quotes. */
function jsonEscaped(value: string): string {
  return JSON.stringify(value).slice(1, -1);
}

/** Exit 2, nothing on stdout, stderr exactly `krate-demo <sub>: <problem>`, the usage line and a final newline. */
function expectUsageError(
  result: ReturnType<typeof runCliChild>,
  sub: 'metadata' | 'init',
  named: string,
  usage: string,
): void {
  expect(result.signal).toBeNull();
  expect(result.status).toBe(2);
  expect(result.stdout).toBe('');
  const lines = result.stderr.split('\n');
  expect(lines).toHaveLength(3);
  expect(lines[0]?.startsWith(`krate-demo ${sub}: `)).toBe(true);
  expect(lines[0]).toContain(named);
  expect(lines[1]).toBe(usage);
  expect(lines[2]).toBe('');
}

describe('krate-demo metadata: the command line (FR-051, FR-057, SC-015)', () => {
  const temp = useTempDir('krate-demo-p6-metadata-cli-');

  /** A working directory holding a host stand-in and a sidecar file, and the stubbed environment. */
  const setup = (): { readonly cwd: string; readonly env: NodeJS.ProcessEnv } => {
    const cwd = path.join(temp.path, 'cwd');
    fs.mkdirSync(cwd);
    fs.writeFileSync(path.join(cwd, 'host.exe'), 'stand-in\n');
    fs.writeFileSync(path.join(cwd, 'metadata.json'), '{}\n');
    return { cwd, env: withEnv(process.env, stubVst3Roots(temp.path).overrides) };
  };

  // [case, args after `metadata`, what the first line must name]
  const USAGE_CASES: readonly (readonly [string, readonly string[], string])[] = [
    ['without --host', ['proj', '--sidecar', 'metadata.json'], '--host'],
    ['without --sidecar', ['proj', '--host', 'host.exe'], '--sidecar'],
    ['without --host and --sidecar', ['proj'], '--host'],
    ['without <projectDir>', ['--host', 'host.exe', '--sidecar', 'metadata.json'], '<projectDir>'],
    ['with an extra positional', ['proj', 'extra', '--host', 'host.exe', '--sidecar', 'metadata.json'], "'extra'"],
    ['with an unknown option', ['proj', '--host', 'host.exe', '--sidecar', 'metadata.json', '--bogus'], "unknown option '--bogus'"],
    ['with --host and no value', ['proj', '--sidecar', 'metadata.json', '--host'], "'--host'"],
    ['with init\'s --module', ['proj', '--host', 'host.exe', '--sidecar', 'metadata.json', '--module', 'X.vst3'], "unknown option '--module'"],
  ];

  it.each(USAGE_CASES)('metadata %s exits 2 naming the problem', (_name, args, named) => {
    const { cwd, env } = setup();
    const before = listTree(cwd);

    expectUsageError(runCliChild(['metadata', ...args], { cwd, env }), 'metadata', named, METADATA_USAGE);
    expect(listTree(cwd)).toEqual(before);
    expect(fs.existsSync(path.join(cwd, 'proj'))).toBe(false);
  });

  it('a second run without --sidecar is a usage error: a project that already holds a snapshot is left alone', async () => {
    const { cwd, env } = setup();
    const fixture = await buildFixtureProject(path.join(temp.path, 'fixture'), { record: 'roots' });
    const before = listTree(fixture.dir);

    const result = runCliChild(['metadata', fixture.dir, '--host', 'host.exe'], { cwd, env });

    expectUsageError(result, 'metadata', '--sidecar', METADATA_USAGE);
    expect(listTree(fixture.dir)).toEqual(before);
  });

  it('--help lists metadata (PD10: `krate-demo help` is `--help`)', () => {
    const { cwd, env } = setup();
    for (const args of [['--help'], []]) {
      const result = runCliChild(args, { cwd, env });
      expect(result.status).toBe(0);
      expect(result.stderr).toBe('');
      const lines = result.stdout.split('\n');
      const line = lines.find((l) => l.startsWith('  metadata '));
      expect(line).toBeDefined();
      expect(line).toContain('<projectDir> --host <exe> --sidecar <file>');
      expect(line).not.toContain('not implemented');
      // It sits right after init's line.
      const at = lines.indexOf(line ?? '');
      expect(lines[at - 1]?.startsWith('  init ')).toBe(true);
      expect(lines.filter((l) => l.startsWith('  presentation '))).toHaveLength(1); // krate-demo-phase12 FR-054
    }
    // There is no `help` subcommand.
    const help = runCliChild(['help'], { cwd, env });
    expect(help.status).toBe(2);
    expect(help.stderr).toContain("unknown subcommand 'help'");
  });

  it('the two stubs still exit 3 with their lines', () => {
    const { cwd, env } = setup();
    for (const [stub, phase] of STUBS) {
      const result = runCliChild([stub], { cwd, env });
      expect(result.status).toBe(3);
      expect(result.stdout).toBe('');
      expect(result.stderr).toBe(`krate-demo ${stub}: not implemented yet (roadmap Phase ${String(phase)})\n`);
    }
  });

  it('init usage text and arguments unchanged: no --host, no --sidecar, and it generates nothing', () => {
    const { cwd, env } = setup();
    fs.mkdirSync(path.join(cwd, 'X.vst3'));

    expectUsageError(runCliChild(['init'], { cwd, env }), 'init', '<projectDir>', INIT_USAGE);
    expectUsageError(runCliChild(['init', 'p'], { cwd, env }), 'init', '--module', INIT_USAGE);
    for (const extra of [['--host', 'host.exe'], ['--sidecar', 'metadata.json']]) {
      const result = runCliChild(['init', 'p', '--module', 'X.vst3', ...extra], { cwd, env });
      expectUsageError(result, 'init', `unknown option '${extra[0] ?? ''}'`, INIT_USAGE);
    }
    expect(fs.existsSync(path.join(cwd, 'p'))).toBe(false);

    const ok = runCliChild(['init', 'p', '--module', 'X.vst3'], { cwd, env });
    expect(ok.status).toBe(0);
    expect(ok.stderr).toBe('');
    const dir = path.join(cwd, 'p');
    const module = fs.realpathSync.native(path.join(cwd, 'X.vst3'));
    expect(ok.stdout).toBe(`initialised ${dir} for ${module}\n`);
    // Phase 4's directory skeleton and one file: nothing in metadata/.
    expect(listTree(dir).filter((e) => e.kind === 'file').map((e) => e.path)).toEqual(['project.json']);
    const manifest = JSON.parse(fs.readFileSync(path.join(dir, 'project.json'), 'utf8')) as { artifacts: unknown[] };
    expect(manifest.artifacts).toEqual([]);
  });

  it("init's manifest bytes equal Phase 4's (SC-023)", async () => {
    // Exactly the capture of T001 (specs/krate-demo-phase6/evidence/records/capture-init-manifest.mjs).
    const stub = path.join(temp.path, 'X.vst3');
    fs.mkdirSync(stub);
    const env = withEnv(process.env, stubVst3Roots(temp.path).overrides);
    const dir = path.join(temp.path, 'p');
    await createProject(dir, stub, { env, now: () => new Date('2026-01-01T00:00:00.000Z') });

    const golden = fs.readFileSync(GOLDEN, 'utf8');
    expect(golden.split('<MODULE>')).toHaveLength(2);
    expect(golden.split('<VERSION>')).toHaveLength(2);
    const expected = golden
      .replace('<MODULE>', () => jsonEscaped(fs.realpathSync.native(stub)))
      .replace('<VERSION>', () => jsonEscaped(packageVersion()));
    expect(fs.readFileSync(path.join(dir, 'project.json'))).toEqual(Buffer.from(expected, 'utf8'));
  });
});
