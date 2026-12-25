// SC-022 and SC-023 of specs/krate-demo-phase12 (FR-061, FR-062, PD20; tasks.md T024): the two probe checks run here, so
// that CI runs them without a workflow edit. Each is started as a child process, as the spec names it: from the repository
// root, by the Node that runs the tests.

import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

const REPO_ROOT = fileURLToPath(new URL('../../../..', import.meta.url));
const EVIDENCE = 'specs/krate-demo-phase12/evidence';

const CHECKS = [
  { name: 'no-input-injection', newRoots: ['apps/krate-demo/host/src', EVIDENCE] },
  { name: 'no-ai-no-network', newRoots: [EVIDENCE] },
];

function runCheck(name: string, args: readonly string[]): { status: number | null; stdout: string; output: string } {
  const run = spawnSync(process.execPath, [`apps/krate-demo/probes/checks/${name}.mjs`, ...args], {
    cwd: REPO_ROOT,
    encoding: 'utf8',
  });
  return { status: run.status, stdout: run.stdout, output: `${run.stdout}${run.stderr}` };
}

describe.each(CHECKS)('probes/checks/$name.mjs', ({ name, newRoots }) => {
  it('finds nothing in the tree, and reads the Phase 12 roots', () => {
    const { status, stdout, output } = runCheck(name, []);
    expect(status, output).toBe(0);
    const roots = stdout.split(/\r?\n/).filter((line) => line.startsWith('root: ')).map((line) => line.slice('root: '.length));
    expect(roots).toEqual(expect.arrayContaining(newRoots));
  });

  it('passes its self-test', () => {
    const { status, output } = runCheck(name, ['--self-test']);
    expect(status, output).toBe(0);
  });
});
