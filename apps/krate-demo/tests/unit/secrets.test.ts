// SC-016: no secret leaves the environment (specs/krate-demo-phase4/spec.md SC-016, FR-080 to FR-082; plan sections
// 3.8, 3.9 and section 7 row SC-016; ruling R-5; tasks.md T018). EXPECTED-RED until T023: `initCommand`,
// `statusCommand` and `createProject` are placeholders that throw `not implemented yet (T023 ...)`, so `init` and
// `status` exit 1 and the fixture cannot be built.
// The secret is 32 random hex characters generated at run time (never written to the repository) under a
// password-like name. The schema half of SC-016 (the `password` entry member) is the contract test's (T006).

import { randomBytes } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCliChild, withEnv } from '../helpers/cli.ts';
import type { ChildResult } from '../helpers/cli.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const SECRET_NAME = 'KRATE_DEMO_TEST_SECRET';

/** The three FR-017 root variables and CommonProgramW6432: the only environment text a refusal may print (R-5). */
const PERMITTED_VARIABLES = new Set(
  ['LOCALAPPDATA', 'CommonProgramFiles', 'CommonProgramFiles(x86)', 'CommonProgramW6432'].map((n) => n.toUpperCase()),
);

function freshSecret(): string {
  return randomBytes(16).toString('hex');
}

/** Every regular file under `dir` (links not followed). */
function filesUnder(dir: string): string[] {
  const files: string[] = [];
  const walk = (d: string): void => {
    for (const name of fs.readdirSync(d)) {
      const full = path.join(d, name);
      const st = fs.lstatSync(full);
      if (st.isDirectory()) walk(full);
      else if (st.isFile()) files.push(full);
    }
  };
  walk(dir);
  return files;
}

/** The secret's bytes (UTF-8 and UTF-16LE) occur in no file under `dir`. */
function expectNoSecretIn(dir: string, secret: string): void {
  const needles = [Buffer.from(secret, 'utf8'), Buffer.from(secret, 'utf16le')];
  const files = filesUnder(dir);
  expect(files.length).toBeGreaterThan(0);
  for (const file of files) {
    const bytes = fs.readFileSync(file);
    for (const needle of needles) expect(bytes.includes(needle), file).toBe(false);
  }
}

function expectNotPrinted(result: ChildResult, secret: string): void {
  expect(result.stdout).not.toContain(secret);
  expect(result.stderr).not.toContain(secret);
}

/** Sets process.env[name] for the duration of `action`, restoring the previous state in `finally`. */
async function withProcessEnv(name: string, value: string, action: () => Promise<void>): Promise<void> {
  const had = Object.hasOwn(process.env, name);
  const previous = process.env[name];
  process.env[name] = value;
  try {
    await action();
  } finally {
    if (had && previous !== undefined) process.env[name] = previous;
    else Reflect.deleteProperty(process.env, name);
  }
}

describe('SC-016 secrets', () => {
  const tmp = useTempDir();

  it('a secret in the environment reaches no file and no printed line of init, record and status', async () => {
    const secret = freshSecret();
    const before = process.env[SECRET_NAME];
    await withProcessEnv(SECRET_NAME, secret, async () => {
      // In process: the fixture's project is created and every kind recorded (recordAll) with the secret in
      // process.env and in the env the project manager reads.
      const f = await buildFixtureProject(tmp.path);
      expect(f.env[SECRET_NAME]).toBe(secret);
      const env = withEnv(f.env, { [SECRET_NAME]: secret });

      // Child processes: init of a second project, then status of the recorded one; each must succeed first.
      const second = path.join(tmp.path, 'second');
      const init = runCliChild(['init', second, '--module', f.module], { cwd: tmp.path, env });
      expect(init.stderr).toBe('');
      expect(init.status).toBe(0);
      const status = runCliChild(['status', f.dir], { cwd: tmp.path, env });
      expect(status.stderr).toBe('');
      expect(status.status).toBe(0);
      expect(status.stdout).toContain('summary: ');

      expectNotPrinted(init, secret);
      expectNotPrinted(status, secret);
      expectNoSecretIn(f.dir, secret);
      expectNoSecretIn(second, secret);
    });
    expect(process.env[SECRET_NAME]).toBe(before);
  });

  it('the FR-017 refusal prints the matched stub root and no other environment value', () => {
    const secret = freshSecret();
    const stubs = stubVst3Roots(tmp.path);
    const rootText = path.win32.resolve(path.win32.join(stubs.overrides.CommonProgramFiles, 'VST3'));
    const module = path.join(rootText, 'Stub.vst3');
    fs.mkdirSync(module, { recursive: true });
    const env = withEnv(process.env, { ...stubs.overrides, [SECRET_NAME]: secret });
    const target = path.join(tmp.path, 'p');

    const result = runCliChild(['init', target, '--module', module], { cwd: tmp.path, env });
    expect(result.status).toBe(1);
    expect(result.stderr.startsWith('krate-demo init: '), result.stderr).toBe(true);
    expect(result.stderr).toContain(rootText);
    expect(result.stderr).toContain('%CommonProgramFiles%');
    expectNotPrinted(result, secret);
    expect(fs.existsSync(target)).toBe(false);

    // What remains once the permitted texts are taken out: the matched root (R-5), the user's own `--module`
    // argument (FR-064) and the command's prefix. The temp tree lies under %TEMP% and the prefix is the package
    // name, so those texts can hold another variable's value without the command having echoed it.
    // The module first: it holds the root text.
    const residue = result.stderr
      .split(module)
      .join('<module>')
      .split(rootText)
      .join('<root>')
      .replace('krate-demo init: ', '<prefix>');
    expect(residue).toContain('<root>');
    for (const [name, value] of Object.entries(env)) {
      if (PERMITTED_VARIABLES.has(name.toUpperCase())) continue;
      if (value === undefined || value.length < 8) continue;
      expect(residue, name).not.toContain(value);
    }
  });
});
