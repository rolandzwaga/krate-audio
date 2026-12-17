/**
 * Presentation adapter: handle visual-only host / plugin presentation actions (roadmap component table,
 * `Krate-demo-roadmap.md:260`). Built in Phases 5 (host level), 11 and 12; Phase 5 defines its operations.
 */
export interface PresentationAdapter {
  readonly component: 'presentation';
}
