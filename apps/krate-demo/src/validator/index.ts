/**
 * Demo file validator: reject invalid or unsupported instructions; the only gate (ruling S4) (roadmap component
 * table, `Krate-demo-roadmap.md:257`). Built in Phase 7, which defines its operations.
 */
export interface DemoFileValidator {
  readonly component: 'validator';
}
