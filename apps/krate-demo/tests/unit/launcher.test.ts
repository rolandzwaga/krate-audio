// SC-020: krate-demo.cmd behaves as `node src/cli/main.ts` does (specs/krate-demo-phase16/spec.md FR-032; plan sections
// 3.7 and 7.4; tasks.md T012). Every case starts it by its path from a folder with a space in its name.

import { spawnSync } from 'node:child_process';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { createProject } from '../../src/project/index.ts';
import { runCliChild, withEnv } from '../helpers/cli.ts';
import type { ChildResult } from '../helpers/cli.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const LAUNCHER = fileURLToPath(new URL('../../krate-demo.cmd', import.meta.url));
const PACKAGE_JSON = fileURLToPath(new URL('../../package.json', import.meta.url));

interface Place {
  readonly cwd: string;
  readonly env: NodeJS.ProcessEnv;
}

/** Runs the launcher as a shell does; an argument with a space is typed in quotes. */
function runLauncher(args: readonly string[], { cwd, env }: Place): ChildResult {
  const typed = [`"${LAUNCHER}"`, ...args.map((arg) => (arg.includes(' ') ? `"${arg}"` : arg))].join(' ');
  const run = spawnSync('cmd.exe', ['/d', '/s', '/c', `"${typed}"`], {
    windowsVerbatimArguments: true,
    cwd,
    env,
    encoding: 'utf8',
    timeout: 20_000,
  });
  if (run.error !== undefined && run.signal === null) throw run.error;
  return { status: run.status, signal: run.signal, stdout: run.stdout, stderr: run.stderr };
}

describe('SC-020 the launcher', () => {
  const temp = useTempDir('krate-demo-p16-');

  /** The caller's folder, and an environment whose PATH finds the node that runs this test first. */
  const setup = (): Place => {
    const cwd = path.join(temp.path, 'the caller folder');
    fs.mkdirSync(cwd);
    const PATH = [path.dirname(process.execPath), process.env.PATH ?? ''].join(path.delimiter);
    return { cwd, env: withEnv(process.env, { ...stubVst3Roots(temp.path).overrides, PATH }) };
  };

  /** The launcher's result, already compared with the CLI's own for the same arguments and folder. */
  const sameAsCli = (args: readonly string[], place: Place): ChildResult => {
    const launched = runLauncher(args, place);
    expect(launched).toEqual(runCliChild(args, place));
    return launched;
  };

  it('--help', () => {
    const result = sameAsCli(['--help'], setup());
    expect(result.status).toBe(0);
    expect(result.stdout).toContain('Usage: krate-demo <subcommand> [options]');
  });

  it('a relative project path with a space', async () => {
    const place = setup();
    const bundle = path.join(temp.path, 'A.vst3');
    fs.mkdirSync(bundle);
    const projectDir = path.join(place.cwd, 'my project');
    await createProject(projectDir, bundle, { env: place.env });

    const result = sameAsCli(['status', 'my project'], place);
    expect(result.status).toBe(0);
    expect(result.stdout.split('\n')[0]).toBe(`project ${projectDir}`);
  });

  it('a failing command', () => {
    const place = setup();
    fs.mkdirSync(path.join(place.cwd, 'no project'));
    const result = sameAsCli(['status', 'no project'], place);
    expect(result.status).not.toBe(0);
    expect(result.stderr).toContain('krate-demo status: ');
  });

  it('a usage error', () => {
    const result = sameAsCli(['--bogus'], setup());
    expect(result.status).toBe(2);
    expect(result.stderr).toContain("unknown option '--bogus'");
  });

  it('no bin entry', () => {
    expect(JSON.parse(fs.readFileSync(PACKAGE_JSON, 'utf8'))).not.toHaveProperty('bin');
  });

  it('CRLF', () => {
    const lines = fs.readFileSync(LAUNCHER, 'latin1').split('\n');
    expect(lines.pop()).toBe(''); // the final line end
    expect(lines.length).toBeGreaterThan(0);
    for (const line of lines) expect(line).toMatch(/^[^\r]*\r$/);
  });
});
