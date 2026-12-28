// The adapter's typed error (specs/krate-demo-phase5/plan.md section 3.21 `errors.ts`; FR-084, FR-091, FR-106).

/** FR-084's host error names (plan section 3.3), Phase 12's two (its spec FR-010), Phase 25's (its spec FR-005), then the
 * adapter's own. */
export type HostErrorName =
  | 'protocol_version_mismatch' | 'module_path_refused' | 'module_load_failed' | 'class_not_found'
  | 'no_plugin_loaded' | 'plugin_already_loaded' | 'unknown_parameter' | 'value_out_of_range'
  | 'parameter_read_only' | 'ramp_not_automatable' | 'unsupported_event_type' | 'no_event_bus'
  | 'schedule_in_past' | 'block_capacity_exceeded' | 'not_processing' | 'processing_active'
  | 'preset_refused' | 'editor_unavailable' | 'unsupported' | 'invalid_configuration'
  | 'presentation_not_supported' | 'presentation_transport_failed'
  | 'controller_not_mapped'
  | 'UnknownParameter' | 'UnknownPreset' | 'ParameterMapMismatch' | 'SeedPathRefused'
  | 'host_crashed' | 'host_hung' | 'host_aborted' | 'host_protocol_violation'
  | 'missing_note_off';

/** `data.refusedAnswer` of the `host_protocol_violation` that an answer broke: the call, and its result as it came. */
export interface RefusedAnswer { readonly method: string; readonly result: unknown }

export class HostAdapterError extends Error {
  readonly name_: HostErrorName;
  readonly data?: unknown;

  constructor(name: HostErrorName, message: string, data?: unknown) {
    super(message);
    this.name = 'HostAdapterError';
    this.name_ = name;
    this.data = data;
  }
}

/** The running host is too old for `what`, as in "send pitchBend" (specs/krate-demo-phase25/plan.md section 3.8, FR-013). */
export function olderHostError(hostVersion: string, what: string): HostAdapterError {
  return new HostAdapterError('unsupported_event_type',
    `the host ${hostVersion} does not ${what}: it is older than the application; build or install the host again`);
}
