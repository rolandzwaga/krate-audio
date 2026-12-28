// The pack's examples: read from `<examplesRoot>/<pluginId>/`, checked in three stages, copied byte for byte
// (specs/krate-demo-phase8/plan.md section 3.6 and PD7; FR-030 to FR-032). The examples of the demo types, which no pack
// needs: specs/krate-demo-phase22/plan.md section 3.6 and PD24, FR-008.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { indexCatalog } from '../validator/catalog.ts';
import { DEMO_TYPES, IN_DEPTH_TYPES } from '../validator/demo-types.ts';
import type { DemoType } from '../validator/demo-types.ts';
import { validateDemo } from '../validator/gate.ts';
import type { ValidationContext } from '../validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../validator/host-profile.ts';
import { renderReportText } from '../validator/render-text.ts';
import { PLUGIN_MIDI_ACTIONS } from '../validator/tables.ts';
import { hasUsedNarrationWait, releaseModel, resolveSegment } from '../validator/timeline.ts';
import type { DemoFile } from '../validator/types.ts';
import type { AuthoringCatalog } from './catalog.ts';
import { PackError } from './errors.ts';

export interface ExampleFile { readonly name: string; readonly bytes: Uint8Array }

export const DEFAULT_EXAMPLES_ROOT: string = fileURLToPath(new URL('../../authoring/examples/', import.meta.url));

type CatalogKind = AuthoringCatalog['actions'][number];

/** `action-<type>.json`, `action-midi-<action>.json` or `action-presentation-<action>.json` (PD7 stage 1). */
const ACTION_NAME = /^action-(?:midi-|presentation-)?[a-z_]+\.json$/;
/** `walkthrough*.json`. */
const WALKTHROUGH_NAME = /^walkthrough[^/]*\.json$/;
/** `type-<demoType>.json`. */
const TYPE_NAME = /^type-([a-z_]+)\.json$/;

/** The types that can have an example of their own; the walkthroughs are the examples of the first type. */
const EXAMPLE_TYPES: readonly DemoType[] = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough');

/** Ordinal UTF-16 comparison, never locale-aware. */
function ordinal(a: string, b: string): number {
  return a < b ? -1 : a > b ? 1 : 0;
}

/** The file name a catalog kind's example has. */
function fileNameOf(kind: CatalogKind): string {
  return kind.action === undefined ? `action-${kind.type}.json` : `action-${kind.type}-${kind.action}.json`;
}

/** The catalog's kinds by their example file name. */
function kindsByFileName(catalog: AuthoringCatalog): ReadonlyMap<string, CatalogKind> {
  return new Map(catalog.actions.map((kind) => [fileNameOf(kind), kind]));
}

/** The type that a `type-*.json` names, undefined when it is none of EXAMPLE_TYPES. */
function typeOfName(name: string): DemoType | undefined {
  const named = TYPE_NAME.exec(name)?.[1];
  return EXAMPLE_TYPES.find((type) => type === named);
}

/** The types of EXAMPLE_TYPES that no file of `examples` is named for. */
export function typesWithoutExample(examples: readonly ExampleFile[]): readonly DemoType[] {
  const named = new Set(examples.map((e) => typeOfName(e.name)));
  return EXAMPLE_TYPES.filter((type) => !named.has(type));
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

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/**
 * The document's segments. Runs before validation, so nothing about the shape is known; none for bytes that are no
 * JSON, which checkExamples then refuses.
 */
function segmentsOf(bytes: Uint8Array): readonly Record<string, unknown>[] {
  let doc: unknown;
  try {
    doc = JSON.parse(new TextDecoder('utf-8').decode(bytes));
  } catch {
    return [];
  }
  const segments: unknown = isRecord(doc) ? doc.segments : undefined;
  return Array.isArray(segments) ? segments.filter(isRecord) : [];
}

function actionsOf(segment: Record<string, unknown>): readonly Record<string, unknown>[] {
  return Array.isArray(segment.actions) ? segment.actions.filter(isRecord) : [];
}

/** Whether the document uses `select_page`, `presentation`, `entry.pageId` or `entry.panels`. */
function usesPresentation(bytes: Uint8Array): boolean {
  return segmentsOf(bytes).some((segment) => {
    const { entry } = segment;
    if (isRecord(entry) && ('pageId' in entry || 'panels' in entry)) return true;
    return actionsOf(segment).some((a) => a.type === 'select_page' || a.type === 'presentation');
  });
}

/** Whether the document uses a `midi` action that needs a controller or a program of the plugin. */
function usesPluginMidi(bytes: Uint8Array): boolean {
  return segmentsOf(bytes).some((segment) => actionsOf(segment).some((a) =>
    a.type === 'midi' && typeof a.action === 'string' && PLUGIN_MIDI_ACTIONS.has(a.action)));
}

/**
 * The examples that a plugin with this catalog can have: without elements (no presentation schema) none that uses
 * `select_page`, `presentation`, `entry.pageId` or `entry.panels` (specs/krate-demo-phase12/plan.md section 3.9, DS11);
 * without `midiControllers` (a snapshot that does not say what the plugin listens to) none that uses one of the six
 * controller and program actions (specs/krate-demo-phase25/plan.md section 3.13). The others as they are, in their order.
 */
export function fittingExamples(examples: readonly ExampleFile[], catalog: AuthoringCatalog): readonly ExampleFile[] {
  const hasElements = (catalog.elements ?? []).length > 0;
  const saysMidi = catalog.midiControllers !== undefined;
  return examples.filter((e) => (hasElements || !usesPresentation(e.bytes)) && (saysMidi || !usesPluginMidi(e.bytes)));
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
    } else if (TYPE_NAME.test(name)) {
      if (typeOfName(name) === undefined) {
        problems.push({ file: name, text: `  ${name}: names no demo type with an example of its own (${EXAMPLE_TYPES.join(', ')})` });
      }
    } else if (!ACTION_NAME.test(name)) {
      problems.push({ file: name, text: `  ${name}: not an example name (walkthrough*.json, type-<demoType>.json, action-<type>.json, action-midi-<action>.json or action-presentation-<action>.json)` });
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

/**
 * What the valid example of `type` lacks (krate-demo-phase22 FR-008). The validator only warns of a missing narration
 * wait when `demoType` is an in-depth type; here the name decides, so a wrong `demoType` does not hide it.
 */
function typeProblems(name: string, type: DemoType, doc: DemoFile, context: ValidationContext): { file: string; text: string }[] {
  const problems: { file: string; text: string }[] = [];
  if (doc.demoType !== type) {
    problems.push({ file: name, text: `  ${name}: its demoType is ${doc.demoType ?? 'absent'}, not ${type}` });
  }
  if (IN_DEPTH_TYPES.has(type)) {
    const catalog = indexCatalog(context.snapshot);
    const release = releaseModel(context.runConfiguration ?? DEFAULT_RUN_CONFIGURATION, context.pluginFacts);
    if (!doc.segments.some((s, i) => hasUsedNarrationWait(resolveSegment(s, i, catalog, release)))) {
      problems.push({ file: name, text: `  ${name}: no segment has a wait with untilNarrationEnds and a note after it` });
    }
  }
  return problems;
}

/** Stage 3 (PD7): what the valid documents hold. */
function contentProblems(
  examples: readonly ExampleFile[], catalog: AuthoringCatalog, context: ValidationContext,
): { file: string; text: string }[] {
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
    const type = typeOfName(name);
    if (type !== undefined) {
      problems.push(...typeProblems(name, type, doc, context));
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

  const content = contentProblems(examples, catalog, context);
  if (content.length > 0) refuse('E_EXAMPLE_COVERAGE', 'The examples do not cover the catalog:', content);
}
