// Plugin selection: the module path check (plan §3.2.6; spec FR-016, FR-017, FR-103). The three system VST3 roots are
// those of apps/krate-demo/probes/driver/launch-env.mjs:169-173 `protectedRoots`, built from the environment at run
// time and failing closed like its `requireEnv` (:33-36): a root that cannot be built cannot be checked. The refusal
// spellings are P1-01's (specs/krate-demo/probes/results.md:20-26). Nothing inside the bundle is read (FR-016).

import * as fs from 'node:fs';
import * as path from 'node:path';

import { ProjectError } from './errors.ts';

export interface SystemVst3Root {
  readonly variable: 'LOCALAPPDATA' | 'CommonProgramFiles' | 'CommonProgramFiles(x86)';
  readonly root: string;
}

const ROOT_LAYOUT: readonly { readonly variable: SystemVst3Root['variable']; readonly below: readonly string[] }[] = [
  { variable: 'LOCALAPPDATA', below: ['Programs', 'Common', 'VST3'] },
  { variable: 'CommonProgramFiles', below: ['VST3'] },
  { variable: 'CommonProgramFiles(x86)', below: ['VST3'] },
];

/** Windows environment names are case-insensitive, but an env object is a plain object: exact name first. */
function envValue(env: NodeJS.ProcessEnv, name: string): string | undefined {
  if (Object.hasOwn(env, name)) return env[name];
  const upper = name.toUpperCase();
  const key = Object.keys(env).find((k) => k.toUpperCase() === upper);
  return key === undefined ? undefined : env[key];
}

/** The three system VST3 roots; throws E_MODULE_ROOT_UNKNOWN (naming the variable, never a value) when one is unset or empty. */
export function systemVst3Roots(env: NodeJS.ProcessEnv): readonly SystemVst3Root[] {
  return ROOT_LAYOUT.map(({ variable, below }) => {
    const value = envValue(env, variable);
    if (value === undefined || value === '') {
      throw new ProjectError(
        'E_MODULE_ROOT_UNKNOWN',
        `environment variable ${variable} is not set: the system VST3 folder under %${variable}% cannot be checked`,
        variable,
      );
    }
    return { variable, root: path.win32.join(value, ...below) };
  });
}

function isNotFound(error: unknown): boolean {
  return error instanceof Error && 'code' in error && (error.code === 'ENOENT' || error.code === 'ENOTDIR');
}

/** The real path (junctions, links and 8.3 names resolved) when `p` exists, else undefined. */
function realPathOf(p: string): string | undefined {
  try {
    return fs.realpathSync.native(p);
  } catch (error) {
    if (isNotFound(error)) return undefined;
    throw error;
  }
}

function isAtOrUnder(candidate: string, root: string): boolean {
  return candidate === root || candidate.startsWith(`${root}\\`);
}

/** Checks a `--module` argument (plan §3.2.6 steps 1 to 4) and returns the path to store: the bundle's real path. */
export function checkModulePath(input: string, cwd: string, env: NodeJS.ProcessEnv): string {
  const roots = systemVst3Roots(env);

  const textual = path.win32.resolve(cwd, input);
  const real = realPathOf(textual);
  const candidates = [textual, real ?? textual].map((p) => p.toLowerCase());

  for (const { variable, root } of roots) {
    const rootText = path.win32.resolve(root);
    const rootReal = realPathOf(rootText) ?? rootText;
    for (const r of [rootText, rootReal]) {
      const rootLower = r.toLowerCase();
      if (candidates.some((c) => isAtOrUnder(c, rootLower))) {
        throw new ProjectError(
          'E_MODULE_SYSTEM_FOLDER',
          `refused: ${input} is at or under ${rootText} (system VST3 folder, from %${variable}%)`,
          input,
        );
      }
    }
  }

  if (real === undefined) {
    throw new ProjectError('E_MODULE_MISSING', `module ${input} does not exist`, input);
  }
  if (!fs.statSync(real).isDirectory() || !path.win32.basename(real).toLowerCase().endsWith('.vst3')) {
    throw new ProjectError('E_MODULE_NOT_BUNDLE', `module ${input} is not a .vst3 bundle directory`, input);
  }
  return real;
}

/** FR-103's comparison form: the real path when it exists, else the resolved text; lower-cased either way. */
export function canonicalModule(p: string): string {
  const textual = path.win32.resolve(p);
  return (realPathOf(textual) ?? textual).toLowerCase();
}
