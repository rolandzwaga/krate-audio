// Plugin selection: the module path check (specs/krate-demo-phase4/spec.md FR-016, FR-017, FR-103; plan §3.2.6; R16
// fail closed; tasks.md T010). Every env is a plain object built here, never process.env; the system roots are stubs
// under the test's temp directory (FR-093), so no real VST3 folder is ever named.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { ProjectError } from '../../src/project/errors.ts';
import type { ProjectErrorCode } from '../../src/project/errors.ts';
import { canonicalModule, checkModulePath, systemVst3Roots } from '../../src/project/module-path.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';
import type { Vst3Stubs } from '../helpers/vst3-stubs.ts';

const VARIABLES = ['LOCALAPPDATA', 'CommonProgramFiles', 'CommonProgramFiles(x86)'] as const;

function stubEnv(stubs: Vst3Stubs): NodeJS.ProcessEnv {
  return { ...stubs.overrides, KRATE_DEMO_CANARY: 'canary-value-not-to-print', Path: 'C:\\canary\\path' };
}

function withoutVariable(env: NodeJS.ProcessEnv, variable: string): NodeJS.ProcessEnv {
  const copy: NodeJS.ProcessEnv = {};
  for (const [k, v] of Object.entries(env)) if (k.toUpperCase() !== variable.toUpperCase()) copy[k] = v;
  return copy;
}

/** Runs `fn`, expects a ProjectError with `code`, and returns it. */
function refusal(fn: () => unknown, code: ProjectErrorCode): ProjectError {
  let caught: unknown;
  try {
    fn();
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code).toBe(code);
  return error;
}

function makeBundle(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

describe('systemVst3Roots', () => {
  const temp = useTempDir();

  it('builds the three roots from an env whose keys are in other letter cases', () => {
    const stubs = stubVst3Roots(temp.path);
    const env: NodeJS.ProcessEnv = {
      localappdata: stubs.overrides.LOCALAPPDATA,
      COMMONPROGRAMFILES: stubs.overrides.CommonProgramFiles,
      'commonprogramfiles(X86)': stubs.overrides['CommonProgramFiles(x86)'],
    };
    expect(systemVst3Roots(env)).toEqual([
      { variable: 'LOCALAPPDATA', root: stubs.roots.local },
      { variable: 'CommonProgramFiles', root: stubs.roots.common },
      { variable: 'CommonProgramFiles(x86)', root: stubs.roots.common86 },
    ]);
  });

  it.each(VARIABLES)('%s unset or empty fails closed with E_MODULE_ROOT_UNKNOWN', (variable) => {
    const stubs = stubVst3Roots(temp.path);
    const full = stubEnv(stubs);
    const unset = withoutVariable(full, variable);
    const empty = { ...unset, [variable]: '' };
    for (const env of [unset, empty]) {
      const error = refusal(() => systemVst3Roots(env), 'E_MODULE_ROOT_UNKNOWN');
      expect(error.message).toContain(variable);
      for (const value of Object.values(full)) {
        if (value !== undefined && value !== '') expect(error.message).not.toContain(value);
      }
    }
  });

  it.each(VARIABLES)('checkModulePath builds the roots first: %s unset refuses even a valid bundle', (variable) => {
    const stubs = stubVst3Roots(temp.path);
    const bundle = makeBundle(path.join(temp.path, 'build', 'Good.vst3'));
    const env = withoutVariable(stubEnv(stubs), variable);
    refusal(() => checkModulePath(bundle, temp.path, env), 'E_MODULE_ROOT_UNKNOWN');
    refusal(() => checkModulePath(path.join(temp.path, 'missing.vst3'), temp.path, env), 'E_MODULE_ROOT_UNKNOWN');
  });
});

describe('checkModulePath', () => {
  const temp = useTempDir();

  it('refuses the seven P1-01 spellings of a Stub.vst3 directory, naming the matched root and variable', () => {
    const stubs = stubVst3Roots(temp.path);
    const env = stubEnv(stubs);
    const stub = {
      local: makeBundle(path.join(stubs.roots.local, 'Stub.vst3')),
      common: makeBundle(path.join(stubs.roots.common, 'Stub.vst3')),
      common86: makeBundle(path.join(stubs.roots.common86, 'Stub.vst3')),
    };
    const base = path.join(temp.path, 'vst3-stubs');
    fs.mkdirSync(path.join(base, 'elsewhere'));
    const junction = path.join(base, 'junction-to-vst3');
    temp.junction(junction, stubs.roots.common);

    const local = { root: stubs.roots.local, variable: 'LOCALAPPDATA' };
    const common = { root: stubs.roots.common, variable: 'CommonProgramFiles' };
    const common86 = { root: stubs.roots.common86, variable: 'CommonProgramFiles(x86)' };
    const cases = [
      { name: 'root-localappdata', module: stub.local, matched: local },
      { name: 'root-commonprogramfiles', module: stub.common, matched: common },
      { name: 'root-commonprogramfiles-x86', module: stub.common86, matched: common86 },
      { name: 'upper-case', module: stub.common.toUpperCase(), matched: common },
      { name: 'forward-slashes', module: stub.local.split('\\').join('/'), matched: local },
      // Built as text so nothing collapses the `..` before the check resolves it.
      { name: 'dot-dot', module: `${base}\\elsewhere\\..\\commonprogramfiles-x86\\VST3\\Stub.vst3`, matched: common86 },
      { name: 'junction', module: path.join(junction, 'Stub.vst3'), matched: common },
    ];
    for (const c of cases) {
      const error = refusal(() => checkModulePath(c.module, temp.path, env), 'E_MODULE_SYSTEM_FOLDER');
      const rootText = path.win32.resolve(c.matched.root);
      expect(error.message, c.name).toContain(rootText);
      expect(error.message, c.name).toContain(`%${c.matched.variable}%`);
      expect(error.message, c.name).toBe(
        `refused: ${c.module} is at or under ${rootText} (system VST3 folder, from %${c.matched.variable}%)`,
      );
      expect(error.message, c.name).not.toContain('canary');
    }
  });

  it('refuses a system root itself (at, not only under)', () => {
    const stubs = stubVst3Roots(temp.path);
    const env = stubEnv(stubs);
    for (const root of [stubs.roots.local, stubs.roots.common, `${stubs.roots.common86}\\`, stubs.roots.local.toLowerCase()]) {
      refusal(() => checkModulePath(root, temp.path, env), 'E_MODULE_SYSTEM_FOLDER');
    }
  });

  it('refuses a missing path under a system root as a system-folder path', () => {
    const stubs = stubVst3Roots(temp.path);
    const missing = path.join(stubs.roots.common, 'Absent.vst3');
    refusal(() => checkModulePath(missing, temp.path, stubEnv(stubs)), 'E_MODULE_SYSTEM_FOLDER');
  });

  it('does not refuse a sibling whose name only starts with a root name', () => {
    const stubs = stubVst3Roots(temp.path);
    const sibling = makeBundle(`${stubs.roots.common}-other\\Good.vst3`);
    expect(checkModulePath(sibling, temp.path, stubEnv(stubs))).toBe(sibling);
  });

  it('E_MODULE_MISSING for a path that does not exist', () => {
    const stubs = stubVst3Roots(temp.path);
    const error = refusal(
      () => checkModulePath(path.join(temp.path, 'build', 'Absent.vst3'), temp.path, stubEnv(stubs)),
      'E_MODULE_MISSING',
    );
    expect(error.message).not.toContain('canary');
  });

  it('E_MODULE_NOT_BUNDLE for a directory not ending in .vst3 and for a FILE named X.vst3', () => {
    const stubs = stubVst3Roots(temp.path);
    const env = stubEnv(stubs);
    const dir = makeBundle(path.join(temp.path, 'build', 'NotABundle'));
    refusal(() => checkModulePath(dir, temp.path, env), 'E_MODULE_NOT_BUNDLE');
    const file = path.join(temp.path, 'build', 'X.vst3');
    fs.writeFileSync(file, 'not a bundle directory\n');
    refusal(() => checkModulePath(file, temp.path, env), 'E_MODULE_NOT_BUNDLE');
  });

  it('returns the real path of a valid bundle: relative input, other letter case of the suffix, a junction resolved', () => {
    const stubs = stubVst3Roots(temp.path);
    const env = stubEnv(stubs);
    const bundle = makeBundle(path.join(temp.path, 'build', 'Good.vst3'));
    const upper = makeBundle(path.join(temp.path, 'build', 'Loud.VST3'));
    const link = path.join(temp.path, 'link-to-build');
    temp.junction(link, path.join(temp.path, 'build'));

    expect(checkModulePath(bundle, temp.path, env)).toBe(bundle);
    expect(checkModulePath('build\\Good.vst3', temp.path, env)).toBe(bundle);
    expect(checkModulePath('build/Good.vst3', temp.path, env)).toBe(bundle);
    expect(checkModulePath(upper, temp.path, env)).toBe(upper);
    expect(checkModulePath(path.join(link, 'Good.vst3'), temp.path, env)).toBe(bundle);
    expect(checkModulePath('link-to-build\\Good.vst3', temp.path, env)).toBe(bundle);
  });

  it('reads nothing inside the bundle: an empty bundle directory is accepted', () => {
    const stubs = stubVst3Roots(temp.path);
    const bundle = makeBundle(path.join(temp.path, 'build', 'Empty.vst3'));
    expect(fs.readdirSync(bundle)).toEqual([]);
    expect(checkModulePath(bundle, temp.path, stubEnv(stubs))).toBe(bundle);
  });
});

describe('canonicalModule', () => {
  const temp = useTempDir();

  it('gives one value for the real path, a junction spelling, forward slashes and another letter case', () => {
    const bundle = makeBundle(path.join(temp.path, 'build', 'Good.vst3'));
    const link = path.join(temp.path, 'link-to-build');
    temp.junction(link, path.join(temp.path, 'build'));
    const expected = bundle.toLowerCase();
    for (const spelling of [
      bundle,
      path.join(link, 'Good.vst3'),
      bundle.split('\\').join('/'),
      bundle.toUpperCase(),
      `${temp.path}\\elsewhere\\..\\build\\Good.vst3`,
    ]) {
      expect(canonicalModule(spelling), spelling).toBe(expected);
    }
  });

  it('falls back to the lower-cased text for a path that does not exist', () => {
    const absent = path.join(temp.path, 'Gone', 'Absent.VST3');
    const expected = path.win32.resolve(absent).toLowerCase();
    expect(canonicalModule(absent)).toBe(expected);
    expect(canonicalModule(absent.split('\\').join('/'))).toBe(expected);
    expect(canonicalModule(absent.toUpperCase())).toBe(expected);
  });
});
