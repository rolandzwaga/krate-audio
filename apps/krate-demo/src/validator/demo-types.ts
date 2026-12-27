// The types of a demonstration (specs/krate-demo-phase22/spec.md FR-001, FR-002; plan.md section 3.1). The schema's
// enum and the documents are compared with this list by tests. No type has a shortest or a longest length.

export type DemoType = 'short_feature_walkthrough' | 'product_overview' | 'full_feature_walkthrough' | 'feature_deep_dive'
  | 'preset_showcase' | 'sound_design_tutorial' | 'promotional_clip' | 'feature_update';

/** In the order of FR-001. The one list in the code. */
export const DEMO_TYPES: readonly DemoType[] = Object.freeze<DemoType[]>([
  'short_feature_walkthrough', 'product_overview', 'full_feature_walkthrough', 'feature_deep_dive', 'preset_showcase',
  'sound_design_tutorial', 'promotional_clip', 'feature_update',
]);

/** The types whose template asks for talk, then listen. */
export const IN_DEPTH_TYPES: ReadonlySet<DemoType> = new Set<DemoType>(['feature_deep_dive', 'sound_design_tutorial']);
