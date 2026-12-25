import { buildPack } from './build-pack.ts';
import type { BuildPackInput, PackFile } from './build-pack.ts';
import { exportPack } from './export.ts';
import type { ExportPackOptions, ExportPackResult } from './export.ts';

/**
 * Authoring pack exporter: give the file's author the format specification and the valid names (ruling S1; roadmap
 * component table, `Krate-demo-roadmap.md:265`). Built in Phase 8: it writes the pack an author is handed, from the
 * project's metadata snapshot, which the validator also judges with.
 */
export interface AuthoringPackExporter {
  readonly component: 'authoring';
  buildPack(input: BuildPackInput): readonly PackFile[];
  exportPack(options: ExportPackOptions): Promise<ExportPackResult>;
}

export function createAuthoringPackExporter(): AuthoringPackExporter {
  return { component: 'authoring', buildPack, exportPack };
}

export type { BuildPackInput, PackFile } from './build-pack.ts';
export type { AuthoringCatalog, CatalogElement } from './catalog.ts';
export type { ExportPackOptions, ExportPackResult, PackFileFacts } from './export.ts';
export { PackError } from './errors.ts';
export type { PackErrorCode } from './errors.ts';
