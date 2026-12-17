// SC-012: refusals of a system VST3 folder, an unusable module path, an artifact path out of the project, an unsafe
// key and a key that collides by letter case (specs/krate-demo-phase4/spec.md SC-012, FR-016 to FR-019, FR-093,
// FR-101; plan section 3.2.6, PD6, PD13 and section 7 row SC-012; rulings R-4, R-5; tasks.md T018).
// EXPECTED-RED until T023: `initCommand` and `createProject` are placeholders that throw `not implemented yet (T023 ...)`;
// runCli reports that as a defect (exit 1, no `krate-demo init: ` prefix, no root named), so every case fails now.
// The CLI cases start the real entry in a child process with the four FR-093 variables pointing at temp stubs; the
// expected root text comes from this file's own copy of the layout (launch-env.mjs:170-172), never from the code under
// test. No real VST3 folder is named, read or created.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { ProjectError } from '../../src/project/index.ts';
import type { ProjectErrorCode } from '../../src/project/index.ts';
import { runCliChild, withEnv } from '../helpers/cli.ts';
import type { ChildResult } from '../helpers/cli.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';
import type { Vst3Stubs } from '../helpers/vst3-stubs.ts';

type RootVariable = 'LOCALAPPDATA' | 'CommonProgramFiles' | 'CommonProgramFiles(x86)';

const VARIABLES: readonly RootVariable[] = ['LOCALAPPDATA', 'CommonProgramFiles', 'CommonProgramFiles(x86)'];

/** FR-017's three system VST3 folders below their variables, copied by hand (launch-env.mjs:170-172). */
const ROOT_BELOW: Readonly<Record<RootVariable, readonly string[]>> = {
  LOCALAPPDATA: ['Programs', 'Common', 'VST3'],
  CommonProgramFiles: ['VST3'],
  'CommonProgramFiles(x86)': ['VST3'],
};

/** The root FR-017's refusal names: `path.win32.resolve` of the stub variable plus its VST3 suffix. */
function stubRootText(stubs: Vst3Stubs, variable: RootVariable): string {
  return path.win32.resolve(path.win32.join(stubs.overrides[variable], ...ROOT_BELOW[variable]));
}

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

type SpellingName =
  | 'root-localappdata'
  | 'root-commonprogramfiles'
  | 'root-commonprogramfiles-x86'
  | 'upper-case'
  | 'forward-slashes'
  | 'dot-dot'
  | 'junction';

/** P1-01's seven refusal spellings (results.md:20-26, run-headless.mjs:415-424), each with the root it must match. */
const SPELLINGS: readonly (readonly [SpellingName, RootVariable])[] = [
  ['root-localappdata', 'LOCALAPPDATA'],
  ['root-commonprogramfiles', 'CommonProgramFiles'],
  ['root-commonprogramfiles-x86', 'CommonProgramFiles(x86)'],
  ['upper-case', 'CommonProgramFiles'],
  ['forward-slashes', 'LOCALAPPDATA'],
  ['dot-dot', 'CommonProgramFiles(x86)'],
  ['junction', 'CommonProgramFiles'],
];

/** Runs `action`, expects a ProjectError with `code`, and returns it. */
async function refusal(action: () => Promise<unknown>, code: ProjectErrorCode): Promise<ProjectError> {
  let caught: unknown;
  try {
    await action();
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code).toBe(code);
  return error;
}

/** As `refusal`, and project.json is byte-identical before and after (FR-024, plan section 3.9). */
async function refusedUnchanged(
  f: FixtureProject,
  action: () => Promise<unknown>,
  code: ProjectErrorCode,
): Promise<ProjectError> {
  const before = f.manifestBytes();
  const error = await refusal(action, code);
  expect(f.manifestBytes()).toEqual(before);
  return error;
}

describe('SC-012 refusals', () => {
  const tmp = useTempDir();

  /** The stub roots, the child env that points the four FR-093 variables at them, and a `Stub.vst3` DIRECTORY in each. */
  const setup = (): {
    readonly stubs: Vst3Stubs;
    readonly env: NodeJS.ProcessEnv;
    readonly stub: Readonly<Record<RootVariable, string>>;
  } => {
    const stubs = stubVst3Roots(tmp.path);
    const env = withEnv(process.env, stubs.overrides);
    const stub = {
      LOCALAPPDATA: makeDir(path.join(stubRootText(stubs, 'LOCALAPPDATA'), 'Stub.vst3')),
      CommonProgramFiles: makeDir(path.join(stubRootText(stubs, 'CommonProgramFiles'), 'Stub.vst3')),
      'CommonProgramFiles(x86)': makeDir(path.join(stubRootText(stubs, 'CommonProgramFiles(x86)'), 'Stub.vst3')),
    };
    return { stubs, env, stub };
  };

  /** The `--module` text of one P1-01 spelling; the `..` and junction spellings get their directories here. */
  const spelling = (name: SpellingName, stubs: Vst3Stubs, stub: Readonly<Record<RootVariable, string>>): string => {
    switch (name) {
      case 'root-localappdata':
        return stub.LOCALAPPDATA;
      case 'root-commonprogramfiles':
        return stub.CommonProgramFiles;
      case 'root-commonprogramfiles-x86':
        return stub['CommonProgramFiles(x86)'];
      case 'upper-case':
        return stub.CommonProgramFiles.toUpperCase();
      case 'forward-slashes':
        return stub.LOCALAPPDATA.split('\\').join('/');
      case 'dot-dot': {
        // Built as text so nothing collapses the `..` before the child resolves it.
        const x86 = stubs.overrides['CommonProgramFiles(x86)'];
        const parent = path.dirname(x86);
        makeDir(path.join(parent, 'elsewhere'));
        return `${parent}\\elsewhere\\..\\${path.basename(x86)}\\VST3\\Stub.vst3`;
      }
      case 'junction': {
        const link = path.join(tmp.path, 'junction-to-vst3');
        tmp.junction(link, stubRootText(stubs, 'CommonProgramFiles'));
        return path.join(link, 'Stub.vst3');
      }
    }
  };

  /** Runs `init <tmp>/p --module <module>` in a child; asserts exit 1, the `init` prefix, and nothing created. */
  const refusedInit = (module: string, env: NodeJS.ProcessEnv): ChildResult => {
    const target = path.join(tmp.path, 'p');
    const before = listTree(tmp.path);
    const result = runCliChild(['init', target, '--module', module], { cwd: tmp.path, env });
    expect(result.signal).toBeNull();
    expect(result.status).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr.startsWith('krate-demo init: '), result.stderr).toBe(true);
    expect(fs.existsSync(target)).toBe(false);
    expect(listTree(tmp.path)).toEqual(before);
    return result;
  };

  it.each(SPELLINGS)('refuses the P1-01 spelling %s, naming the stub root of %s', (name, variable) => {
    const { stubs, env, stub } = setup();
    const module = spelling(name, stubs, stub);
    const result = refusedInit(module, env);
    // FR-017 / R-5: the message names the root the child read (the stub, never the real folder) and its variable.
    expect(result.stderr).toContain(stubRootText(stubs, variable));
    expect(result.stderr).toContain(`%${variable}%`);
  });

  it('refuses a non-.vst3 directory', () => {
    const { env } = setup();
    const dir = makeDir(path.join(tmp.path, 'build', 'NotABundle'));
    const result = refusedInit(dir, env);
    expect(result.stderr).toContain(dir);
  });

  it('refuses a missing path', () => {
    const { env } = setup();
    const missing = path.join(tmp.path, 'build', 'Absent.vst3');
    const result = refusedInit(missing, env);
    expect(result.stderr).toContain(missing);
    expect(fs.existsSync(missing)).toBe(false);
  });

  // Fail-closed roots (plan section 3.2.6, R16). Measured 2026-12-17 (T018, node v24.23.0, Windows 10.0.26200): a Node
  // child spawned with the variable removed in every letter case by withEnv, or set to '', keeps it removed or empty
  // for LOCALAPPDATA and CommonProgramFiles(x86); for CommonProgramFiles only when CommonProgramW6432 is removed too
  // (with CommonProgramW6432 present, Windows re-creates CommonProgramFiles from it in the child even when it was set
  // to '', the precedent of run-headless.mjs:426-430). So every variable has a child row here, CommonProgramFiles with
  // CommonProgramW6432 removed beside it; none needs T010's in-process substitute.
  it.each(VARIABLES)('fails closed when %s is removed or empty', (variable) => {
    const { stubs } = setup();
    const bundle = makeDir(path.join(tmp.path, 'build', 'Good.vst3'));
    const alsoRemoved = variable === 'CommonProgramFiles' ? ['CommonProgramW6432'] : [];
    const full = withEnv(process.env, stubs.overrides);
    const removed = withEnv(full, {}, [variable, ...alsoRemoved]);
    const empty = withEnv(full, { [variable]: '' }, alsoRemoved);
    for (const env of [removed, empty]) {
      const result = refusedInit(bundle, env);
      // E_MODULE_ROOT_UNKNOWN names the variable and its reason, never a value (plan section 3.2.6).
      expect(result.stderr).toContain(`environment variable ${variable} is not set`);
      for (const value of Object.values(stubs.overrides)) expect(result.stderr).not.toContain(value);
    }
  });

  it('refuses an artifact path that is absolute or holds ..', async () => {
    const f = await buildFixtureProject(tmp.path);
    const absolute = f.absPathOf('screen-recording', 's1');
    await refusedUnchanged(
      f,
      () => f.pm.record({ kind: 'screen-recording', key: 's1', path: absolute }),
      'E_PATH_NOT_KIND_PATH',
    );
    for (const dotted of ['media/../media/segments/s1/screen-recording.mkv', '../project/media/segments/s1/screen-recording.mkv']) {
      const error = await refusedUnchanged(
        f,
        () => f.pm.record({ kind: 'screen-recording', key: 's1', path: dotted }),
        'E_PATH_NOT_KIND_PATH',
      );
      expect(error.message).toContain('media/segments/s1/screen-recording.mkv');
    }
    await refusedUnchanged(f, () => f.pm.record({ kind: 'demo-file', path: '../project/demo.json' }), 'E_PATH_NOT_KIND_PATH');
  });

  it('refuses a junction inside the project that leads out of it', async () => {
    const f = await buildFixtureProject(tmp.path);
    const segmentDir = path.dirname(f.absPathOf('screen-recording', 's1'));
    const outside = makeDir(path.join(tmp.path, 'outside', 's1'));
    fs.writeFileSync(path.join(outside, 'screen-recording.mkv'), 'outside the project\n');
    fs.rmSync(segmentDir, { recursive: true, force: true });
    tmp.junction(segmentDir, outside);
    expect(fs.existsSync(f.absPathOf('screen-recording', 's1'))).toBe(true);
    await refusedUnchanged(f, () => f.record('screen-recording', 's1'), 'E_PATH_ESCAPES');
  });

  it.each(['con', 'a/b', '.x', 'k'.repeat(65)])('refuses the unsafe key %s', async (key) => {
    const f = await buildFixtureProject(tmp.path);
    await refusedUnchanged(
      f,
      () => f.pm.record({ kind: 'screen-recording', key, path: `media/segments/${key}/screen-recording.mkv` }),
      'E_KEY_UNSAFE',
    );
  });

  it('refuses a key that differs from a recorded one only in letter case (PD13)', async () => {
    const f = await buildFixtureProject(tmp.path);
    const file = f.absPathOf('screen-recording', 's1');
    const fileBytes = fs.readFileSync(file);
    const error = await refusedUnchanged(
      f,
      () => f.pm.record({ kind: 'screen-recording', key: 'S1', path: 'media/segments/S1/screen-recording.mkv' }),
      'E_KEY_COLLIDES',
    );
    expect(error.message).toContain('S1');
    expect(error.message).toContain('s1');
    expect(fs.readFileSync(file)).toEqual(fileBytes);
  });

  it('a demo.json with segment ids Intro and intro implies one not-recorded triple, for Intro', async () => {
    const f = await buildFixtureProject(tmp.path, { record: 'roots' });
    const demo = f.demo();
    const [first] = demo.segments;
    if (first === undefined) throw new Error('fixture demo has no segment');
    f.writeDemo({
      ...demo,
      segments: [
        { ...first, id: 'Intro' },
        { ...first, id: 'intro', startTimeMs: 12000 },
      ],
      narration: [],
    });
    await f.record('demo-file');
    const report = await f.pm.status();
    const notRecorded = report.lines
      .filter((line) => line.state === 'not-recorded')
      .map((line) => `${line.kind}:${line.key ?? ''}`);
    expect(notRecorded).toEqual(['execution-log:Intro', 'screen-recording:Intro', 'plugin-audio:Intro']);
  });
});
