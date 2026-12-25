// The metadata catalog's typed error (specs/krate-demo-phase6/plan.md section 3.1; FR-033). It mirrors
// `HostAdapterError` (src/host/errors.ts): a machine name in `name_`, the plain-text reason in `message`, and data.

/** Every refusal this phase names (plan section 3.1). */
export type MetadataErrorName =
  | 'schema_version' | 'sidecar_invalid' | 'pattern_invalid' | 'snapshot_invalid'
  | 'class_mismatch' | 'drift' | 'dump_unstable' | 'baseline_not_restored'
  | 'hidden_parameter_mapped' | 'duplicate_mapping' | 'duplicate_id' | 'unknown_reference' | 'page_cycle'
  | 'enumeration_unnamed' | 'preset_root_missing' | 'preset_root_outside' | 'duplicate_preset_file'
  | 'foreign_preset' | 'preset_unreadable' | 'bundle_link_refused' | 'pattern_file_name'
  | 'presentation_schema_invalid'; // specs/krate-demo-phase12/spec.md FR-019

/** FR-033's drift kinds. `class_mismatch` is also raised on its own, never inside a `drift` list (plan section 3.1). */
export type DriftKind =
  | 'parameter_added' | 'parameter_removed' | 'parameter_renamed' | 'preset_added' | 'preset_removed' | 'class_mismatch';

export interface DriftFinding {
  readonly kind: DriftKind;
  readonly detail: string;
  readonly vstId?: number;
  readonly title?: string;
  readonly file?: string;
}

export class MetadataError extends Error {
  readonly name_: MetadataErrorName;
  /** E.g. `{ findings: DriftFinding[] }` for `drift`, `{ parameters, against }` for `baseline_not_restored`. */
  readonly data?: unknown;

  constructor(name: MetadataErrorName, message: string, data?: unknown) {
    super(message);
    this.name = 'MetadataError';
    this.name_ = name;
    this.data = data;
  }
}
