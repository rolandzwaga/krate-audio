/**
 * Narration importer: import the supplied voice audio and fit it to the timeline (ruling S2; roadmap component table,
 * `Krate-demo-roadmap.md:262`). Built in Phase 14, which defines its operations.
 */
export interface NarrationImporter {
  readonly component: 'narration';
}
