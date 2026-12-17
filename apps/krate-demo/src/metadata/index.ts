/**
 * Plugin metadata provider: supply authoritative parameter and UI / page information (roadmap component table,
 * `Krate-demo-roadmap.md:255`). Built in Phase 6, which defines its operations.
 */
export interface MetadataProvider {
  readonly component: 'metadata';
}
