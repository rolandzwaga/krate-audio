/**
 * Authoring pack exporter: give the file's author the format specification and the valid names (ruling S1; roadmap
 * component table, `Krate-demo-roadmap.md:265`). Built in Phase 8, which defines its operations.
 */
export interface AuthoringPackExporter {
  readonly component: 'authoring';
}
