// The pack's examples: read from `<examplesRoot>/<pluginId>/`, checked in three stages, copied byte for byte
// (specs/krate-demo-phase8/plan.md section 3.6 and PD7; FR-030 to FR-032).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { validateDemo } from '../validator/gate.ts';
import type { ValidationContext } from '../validator/gate.ts';
import { renderReportText } from '../validator/render-text.ts';
import type { DemoFile } from '../validator/types.ts';
import type { AuthoringCatalog } from './catalog.ts';
import { PackError } from './errors.ts';

export interface ExampleFile { readonly name: string; readonly bytes: Uint8Array }

export const DEFAULT_EXAMPLES_ROOT: string = fileURLToPath(new URL('../../authoring/examples/', import.meta.url));

type CatalogKind = AuthoringCatalog['actions'][number];

/** `action-<type>.json` or `action-midi-<action>.json` (PD7 stage 1). */
const ACTION_NAME = /^action-(?:midi-)?[a-z_]+\.json$/;
/** `walkthrough*.json`. */
const WALKTHROUGH_NAME = /^walkthrough[^/]*\.json$/;

/** Ordinal UTF-16 comparison, never locale-aware. */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

/** The file name a catalog kind's example has; none for a kind with an action that is not MIDI (presentation). */
function fileNameOf(kind: CatalogKind): string | undefined {
  if (kind.type === 'midi') return `action-midi-${String(kind.action)}.json`;
  return kind.action === undefined ? `action-${kind.type}.json` : undefined;
}

/** The catalog's kinds by their example file name. */
function kindsByFileName(catalog: AuthoringCatalog): ReadonlyMap<string, CatalogKind> {
  const kinds = new Map<string, CatalogKind>();
  for (const kind of catalog.actions) {
    const name = fileNameOf(kind);
    if (name !== undefined) kinds.set(name, kind);
  }
  return kinds;
}

function labelOf(kind: CatalogKind): string {
  return kind.action === undefined ? kind.type : `${kind.type} ${kind.action}`;
}

/**
 * The directory's entries in ordinal name order, each regular file with its bytes. An entry that is not a regular file
 * (a subdirectory) is listed as `<name>/` with no bytes, so that checkExamples' first stage refuses it by name.
 * `E_NO_EXAMPLES` when the directory is missing or holds no regular file.
 */
export function loadExamples(examplesRoot: string, pluginId: string): readonly ExampleFile[] {
  const dir = path.join(examplesRoot, pluginId);
  let entries: fs.Dirent[];
  try {
    entries = fs.readdirSync(dir, { withFileTypes: true });
  } catch (error) {
    const code = (error as NodeJS.ErrnoException).code;
    if (code !== 'ENOENT' && code !== 'ENOTDIR') throw error;
    throw new PackError('E_NO_EXAMPLES', `No examples: the directory ${dir} does not exist`, dir);
  }
  if (!entries.some((e) => e.isFile())) {
    throw new PackError('E_NO_EXAMPLES', `No examples: the directory ${dir} holds no example file`, dir);
  }
  return entries
    .map((e): ExampleFile => e.isFile()
      ? { name: e.name, bytes: new Uint8Array(fs.readFileSync(path.join(dir, e.name))) }
      : { name: `${e.name}/`, bytes: new Uint8Array(0) })
    .sort((a, b) => ordinal(a.name, b.name));
}

/** One problem per line, each naming its file; `subject` lists the files. */
function refuse(code: 'E_EXAMPLE_COVERAGE' | 'E_EXAMPLE_INVALID', heading: string, problems: readonly { file: string; text: string }[]): never {
  throw new PackError(code, [heading, ...problems.map((p) => p.text)].join('\n'), problems.map((p) => p.file).join(', '));
}

/** Stage 1 (PD7): names only, no document read. */
function nameProblems(examples: readonly ExampleFile[], catalog: AuthoringCatalog): { file: string; text: string }[] {
  const kinds = kindsByFileName(catalog);
  const names = new Set(examples.map((e) => e.name));
  const problems: { file: string; text: string }[] = [];
  for (const { name } of examples) {
    if (name.endsWith('/')) {
      problems.push({ file: name, text: `  ${name}: not a regular file, so not an example name` });
    } else if (WALKTHROUGH_NAME.test(name)) {
      continue;
    } else if (!ACTION_NAME.test(name)) {
      problems.push({ file: name, text: `  ${name}: not an example name (walkthrough*.json, action-<type>.json or action-midi-<action>.json)` });
    } else {
      const kind = kinds.get(name);
      if (kind === undefined) {
        problems.push({ file: name, text: `  ${name}: names no action kind of the catalog` });
      } else if (!kind.supported) {
        problems.push({ file: name, text: `  ${name}: names the action kind ${labelOf(kind)}, which the catalog marks unsupported` });
      }
    }
  }
  for (const [name, kind] of kinds) {
    if (kind.supported && !names.has(name)) {
      problems.push({ file: name, text: `  ${name}: missing; the catalog's supported action kind ${labelOf(kind)} needs one example` });
    }
  }
  if (![...names].some((name) => WALKTHROUGH_NAME.test(name))) {
    problems.push({ file: 'walkthrough*.json', text: '  walkthrough*.json: missing; at least one walkthrough is needed' });
  }
  return problems.sort((a, b) => ordinal(a.file, b.file));
}

/** Stage 3 (PD7): what the valid documents hold. */
function contentProblems(examples: readonly ExampleFile[], catalog: AuthoringCatalog): { file: string; text: string }[] {
  const kinds = kindsByFileName(catalog);
  const problems: { file: string; text: string }[] = [];
  const walkthroughs: string[] = [];
  let fullWalkthrough = false;
  for (const { name, bytes } of examples) {
    // Stage 2 passed, so every document is valid UTF-8 JSON that the schema accepted.
    const doc = JSON.parse(new TextDecoder('utf-8').decode(bytes)) as DemoFile;
    if (WALKTHROUGH_NAME.test(name)) {
      walkthroughs.push(name);
      if (doc.demoType === 'short_feature_walkthrough' && doc.segments.length >= 2) fullWalkthrough = true;
      continue;
    }
    const kind = kinds.get(name);
    if (kind === undefined) continue; // stage 1 refused every other name
    const holds = doc.segments.some((s) => s.actions.some((a) =>
      a.type === kind.type && (kind.action === undefined || ('action' in a && a.action === kind.action))));
    if (!holds) problems.push({ file: name, text: `  ${name}: holds no ${labelOf(kind)} action` });
  }
  if (!fullWalkthrough) {
    const file = walkthroughs.join(', ');
    problems.push({ file, text: `  ${file}: no walkthrough has demoType short_feature_walkthrough and at least two segments` });
  }
  return problems;
}

/**
 * PD7: three stages in order (names, validity at the 0 / 0 / 0 bar, content coverage), each refusing before the next
 * starts and listing every problem it found. Reads no file.
 */
export function checkExamples(examples: readonly ExampleFile[], catalog: AuthoringCatalog, context: ValidationContext): void {
  const names = nameProblems(examples, catalog);
  if (names.length > 0) refuse('E_EXAMPLE_COVERAGE', 'The examples do not cover the catalog:', names);

  const invalid: { file: string; text: string }[] = [];
  for (const { name, bytes } of examples) {
    const { report } = validateDemo(bytes, context);
    if (report.findings.length === 0 && report.omittedFindings === 0 && report.reviewItems.length === 0) continue;
    invalid.push({ file: name, text: `${name}:\n${renderReportText(report)}` });
  }
  if (invalid.length > 0) {
    refuse('E_EXAMPLE_INVALID', 'Every example must validate with 0 errors, 0 warnings and 0 review items:', invalid);
  }

  const content = contentProblems(examples, catalog);
  if (content.length > 0) refuse('E_EXAMPLE_COVERAGE', 'The examples do not cover the catalog:', content);
}
