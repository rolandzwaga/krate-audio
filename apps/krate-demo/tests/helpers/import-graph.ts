// The runtime import graph of a source module (specs/krate-demo-phase7/plan.md PD14, section 7.2 row
// `run-gate-cli.test.ts`; spec FR-061, SC-014). An edge is an `import ... from`, a side-effect `import '...'`, an
// `export ... from` or an `import('...')`. A whole-statement `import type` / `export type` is erased and is not an edge;
// `import { type X } from` is kept under `verbatimModuleSyntax` (tsconfig.json) and is one. Comments are stripped first.
// Only relative specifiers are followed; `node:` built-ins and packages are not this package's source.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { stripComments } from './strip-comments.ts';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));

/** `import` / `export`, an optional whole-statement `type`, an import or export clause, then `from '<specifier>'`. */
const FROM_STATEMENT = /\b(?:import|export)\s+(type\s+)?[\w\s{},*$]*?\s*from\s*['"]([^'"]+)['"]/g;
/** A side-effect import: `import '<specifier>'`. */
const BARE_IMPORT = /\bimport\s*['"]([^'"]+)['"]/g;
/** A dynamic import: `import('<specifier>')`. */
const DYNAMIC_IMPORT = /\bimport\s*\(\s*['"]([^'"]+)['"]\s*\)/g;

/** The specifiers of the runtime edges of one module's text, in order of appearance per statement form. */
export function runtimeSpecifiers(text: string): string[] {
  const code = stripComments(text);
  const out: string[] = [];
  for (const m of code.matchAll(FROM_STATEMENT)) {
    if (m[1] === undefined && m[2] !== undefined) out.push(m[2]);
  }
  for (const m of code.matchAll(BARE_IMPORT)) if (m[1] !== undefined) out.push(m[1]);
  for (const m of code.matchAll(DYNAMIC_IMPORT)) if (m[1] !== undefined) out.push(m[1]);
  return out;
}

function packageRelative(file: string): string {
  return path.relative(PACKAGE_DIR, file).split(path.sep).join('/');
}

/**
 * The modules `entry` reaches through runtime edges, `entry` included, as package-relative paths with forward slashes
 * (`src/cli/run-gate.ts`). A relative specifier that names no file throws: a missed edge must not pass as "not reached".
 */
export function runtimeImportGraph(entry: string): Set<string> {
  const seen = new Set<string>();
  const pending = [path.resolve(PACKAGE_DIR, entry)];
  for (let file = pending.pop(); file !== undefined; file = pending.pop()) {
    const id = packageRelative(file);
    if (seen.has(id)) continue;
    seen.add(id);
    for (const specifier of runtimeSpecifiers(fs.readFileSync(file, 'utf8'))) {
      if (!specifier.startsWith('./') && !specifier.startsWith('../')) continue;
      const target = path.resolve(path.dirname(file), specifier);
      if (!fs.existsSync(target)) throw new Error(`${id}: import '${specifier}' names no file (${target})`);
      pending.push(target);
    }
  }
  return seen;
}
