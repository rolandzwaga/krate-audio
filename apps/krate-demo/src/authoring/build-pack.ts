// The pack's files, built in memory from one snapshot (specs/krate-demo-phase8/plan.md section 3.2; FR-003, FR-004,
// FR-007, FR-013, FR-022, FR-030 to FR-032). Reads only; writes nothing. Deterministic: no clock, no environment, and no
// path in any output.

import * as fs from 'node:fs';

import type { Snapshot } from '../metadata/types.ts';
import { authoringView } from '../metadata/views.ts';
import type { DemoType } from '../validator/demo-types.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../validator/host-profile.ts';
import { tables } from '../validator/tables.ts';
import { bundleDemoFileSchema } from './bundle-schema.ts';
import { buildCatalog, serializeCatalog } from './catalog.ts';
import type { AuthoringCatalog } from './catalog.ts';
// The two checks are called through their module bindings so that authoring-pack-refusals.test.ts can replace each.
import { validateCatalogShape } from './catalog-schema.ts';
import { checkCatalogComplete } from './complete.ts';
import { PackError } from './errors.ts';
import { checkExamples, DEFAULT_EXAMPLES_ROOT, fittingExamples, loadExamples, typesWithoutExample } from './examples.ts';

export interface BuildPackInput {
  readonly snapshot: Snapshot;
  readonly snapshotSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly krateDemoVersion: string;
  readonly examplesRoot?: string;
  /** The finished bytes of changes.json (specs/krate-demo-phase22/spec.md FR-030); without them the pack has no such file. */
  readonly changes?: Uint8Array;
}

/** One pack file: `path` is `/`-separated and relative to the pack directory. */
export interface PackFile { readonly path: string; readonly bytes: Uint8Array }

export interface TextSize { readonly bytes: number; readonly characters: number }

/** The pack, and what the elements add to its catalog.json (specs/krate-demo-phase12/spec.md FR-034). */
export interface BuiltPack {
  readonly files: readonly PackFile[];
  readonly catalogSize: { readonly withElements: TextSize; readonly withoutElements: TextSize };
  /** The demo types the pack holds no example of, except the first type (specs/krate-demo-phase22/spec.md FR-008). */
  readonly typesWithoutExample: readonly DemoType[];
}

function readAuthoringDoc(name: string): Uint8Array {
  return new Uint8Array(fs.readFileSync(new URL(`../../authoring/${name}`, import.meta.url)));
}

/** The demo-file contract's `properties.schemaVersion.const`: the format version the pack documents. */
function formatVersion(): number {
  const schema: unknown = JSON.parse(
    fs.readFileSync(new URL('../../contracts/demo-file/demo-file.schema.json', import.meta.url), 'utf8'),
  );
  const version = (schema as { properties?: { schemaVersion?: { const?: unknown } } }).properties?.schemaVersion?.const;
  if (typeof version !== 'number') throw new Error('contracts/demo-file/demo-file.schema.json has no schemaVersion const');
  return version;
}

const utf8 = (text: string): Uint8Array => new TextEncoder().encode(text);

/** The characters are PD8's: Unicode code points of the UTF-8 decoding; `ignoreBOM: true` keeps a leading BOM, so it is counted. */
export function textSize(bytes: Uint8Array): TextSize {
  // Array.from iterates a string by code point, as the spread of PD8 does.
  const characters = Array.from(new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(bytes)).length;
  return { bytes: bytes.byteLength, characters };
}

/** The parts in PD8's order (ordinal by pack path): the two documents, the catalog, the changes, the schema, the examples. */
export function buildPack(input: BuildPackInput): readonly PackFile[] {
  return buildPackWithSizes(input).files;
}

export function buildPackWithSizes(input: BuildPackInput): BuiltPack {
  const { snapshot } = input;
  const view = authoringView(snapshot);
  const authoringTables = tables(snapshot);
  const catalog = buildCatalog({
    view,
    tables: authoringTables,
    snapshotSha256: input.snapshotSha256,
    pluginBuild: input.pluginBuild,
    krateDemoVersion: input.krateDemoVersion,
    formatVersion: formatVersion(),
  });

  const issues = validateCatalogShape(catalog);
  if (issues.length > 0) {
    const lines = issues.map((i) => `  ${i.instancePath === '' ? '/' : i.instancePath}: ${i.keyword}: ${i.message}`);
    throw new PackError('E_CATALOG_INVALID', ['catalog.json fails catalog.schema.json:', ...lines].join('\n'), 'catalog.json');
  }

  const differences = checkCatalogComplete(catalog, authoringTables);
  if (differences.length > 0) {
    const lines = differences.map((d) => `  ${d.message}`);
    throw new PackError(
      'E_CATALOG_INCOMPLETE',
      ["catalog.json differs from the validator's tables:", ...lines].join('\n'),
      'catalog.json',
    );
  }

  // Before the check, so that the coverage rule sees the set that is exported (specs/krate-demo-phase12/spec.md DS11).
  const examples = fittingExamples(loadExamples(input.examplesRoot ?? DEFAULT_EXAMPLES_ROOT, snapshot.plugin.id), catalog);
  checkExamples(examples, catalog, {
    snapshot,
    snapshotSha256: input.snapshotSha256,
    pluginBuild: input.pluginBuild,
    runConfiguration: DEFAULT_RUN_CONFIGURATION,
    ...(snapshot.presentation === undefined ? {} : {
      presentationSchema: snapshot.presentation.schema,
      presentationCapabilities: snapshot.presentation.capabilities,
    }),
  });

  const catalogBytes = utf8(serializeCatalog(catalog));
  const withoutElements: { -readonly [K in keyof AuthoringCatalog]: AuthoringCatalog[K] } = { ...catalog };
  delete withoutElements.elements;
  return {
    files: [
      { path: 'AUTHORING.md', bytes: readAuthoringDoc('AUTHORING.md') },
      { path: 'FORMAT.md', bytes: readAuthoringDoc('FORMAT.md') },
      { path: 'catalog.json', bytes: catalogBytes },
      ...(input.changes === undefined ? [] : [{ path: 'changes.json', bytes: input.changes }]),
      { path: 'demo-file.schema.json', bytes: utf8(`${JSON.stringify(bundleDemoFileSchema(), null, 2)}\n`) },
      ...examples.map((e) => ({ path: `examples/${e.name}`, bytes: e.bytes })),
    ],
    catalogSize: { withElements: textSize(catalogBytes), withoutElements: textSize(utf8(serializeCatalog(withoutElements))) },
    typesWithoutExample: typesWithoutExample(examples),
  };
}
