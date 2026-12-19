// `krate-demo metadata` under a live run lock (specs/krate-demo-phase10/spec.md FR-053, DS10; plan section 3.3, PD11;
// tasks.md T041; SC-011 `live lock refuses metadata`): exit 6 with the lock_held line before any write and before any
// host spawn. In-process `metadataCommand` with the fake launcher (tests/helpers/fake-host-process.ts:76); everything
// lives in the test's temp directory. That the same launcher seam spawns without a lock is metadata-command.test.ts's.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { metadataCommand } from '../../src/cli/metadata.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { lockHeldLine, readLockState } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import { createProject } from '../../src/project/index.ts';
import { withEnv } from '../helpers/cli.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const LOCK = ['execution', 'run.lock'];

describe('metadata refuses on a live lock (FR-053, PD11, SC-011)', () => {
  const temp = useTempDir('krate-demo-p10-metadata-lock-');

  interface Setup {
    readonly cwd: string;
    readonly env: NodeJS.ProcessEnv;
    readonly projectDir: string;
    readonly lockFile: string;
  }

  async function setup(): Promise<Setup> {
    const root = temp.path;
    const env = withEnv(process.env, stubVst3Roots(root).overrides);
    const bundle = path.join(root, 'bundles', 'A.vst3');
    fs.mkdirSync(bundle, { recursive: true });
    const cwd = path.join(root, 'cwd');
    fs.mkdirSync(cwd);
    fs.writeFileSync(path.join(cwd, 'host.exe'), 'stand-in\n');
    fs.writeFileSync(path.join(cwd, 'metadata.json'), '{}\n');
    const projectDir = path.join(root, 'project');
    await createProject(projectDir, bundle, { env });
    return { cwd, env, projectDir, lockFile: path.join(projectDir, ...LOCK) };
  }

  async function run(s: Setup): Promise<{ code: ExitCode; stdout: string; stderr: string; spawns: number }> {
    const out: string[] = [];
    const err: string[] = [];
    const io: CliIo = { cwd: s.cwd, env: s.env, stdout: (t) => out.push(t), stderr: (t) => err.push(t) };
    const fake = fakeLauncher(() => new FakeHostCore());
    const code = await metadataCommand([s.projectDir, '--host', 'host.exe', '--sidecar', 'metadata.json'], io, {
      launcher: fake.launcher, clock: systemClock,
    });
    return { code, stdout: out.join(''), stderr: err.join(''), spawns: fake.spawns.length };
  }

  it('SC-011 live lock refuses metadata: exit 6 before any write and before any host spawn', async () => {
    const s = await setup();
    const lock = {
      schemaVersion: 1, runId: '20261219T100000Z-a1b2', pid: process.pid, startedAt: '2026-12-19T10:00:00.000Z',
      commandLine: ['krate-demo', 'run', s.projectDir],
    };
    fs.mkdirSync(path.dirname(s.lockFile), { recursive: true });
    fs.writeFileSync(s.lockFile, `${JSON.stringify(lock, null, 2)}\n`);
    // The module's default probe answers for the test's own pid: alive.
    const state = await readLockState(s.projectDir);
    if (state.kind !== 'live') throw new Error(`expected a live lock, read ${state.kind}`);
    const before = listTree(s.projectDir);

    const result = await run(s);

    expect(result.code).toBe(6);
    expect(result.spawns).toBe(0);
    expect(result.stdout).toBe('');
    expect(result.stderr).toBe(`${lockHeldLine('metadata', state)}\n`);
    expect(result.stderr).toContain(s.lockFile);
    expect(result.stderr).toContain(`pid ${String(process.pid)}`);
    // No work directory was made (it is named on every other exit path).
    expect(result.stderr).not.toContain('work directory');
    expect(listTree(s.projectDir)).toEqual(before);
  });

  it('PD11 an unreadable lock is refused as a live one: exit 6, no spawn, nothing written', async () => {
    const s = await setup();
    fs.mkdirSync(path.dirname(s.lockFile), { recursive: true });
    fs.writeFileSync(s.lockFile, '{"schemaVersion": 2}\n');
    const before = listTree(s.projectDir);

    const result = await run(s);

    expect(result.code).toBe(6);
    expect(result.spawns).toBe(0);
    expect(result.stdout).toBe('');
    expect(result.stderr).toMatch(/^krate-demo metadata: precondition_failed: lock_held: /);
    expect(result.stderr).toContain(s.lockFile);
    expect(listTree(s.projectDir)).toEqual(before);
  });
});
