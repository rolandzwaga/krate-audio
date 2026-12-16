// The specification document's required content, as data (T017; FR-001, FR-061 item 10, SC-001, SC-002, SC-018,
// SC-021). Source: specs/krate-demo-phase2/plan.md §3.7 (the 20 sections, the phrase column, the eight added
// "Proved by" rows) and the spec rows it cites. Plain data, no I/O; presentation-wire.test.mjs reads it.
// Contract v1 (Krate Demo Phase 3, T153; FR-068, FR-104, SC-021): specs/krate-demo-phase3/plan.md §3.10 and PD12
// (the status line, the covering command with --bin, the four sections appended after "Proved by", the two
// dispatch sentences).
//
// Row shapes:
// - DOC_SECTIONS[i]: { heading, phrases }; every phrase is a literal that must occur in that section's body.
// - OPERATIONS_TABLE.rows[i]: [operation, 'yes' | 'no', 'query' | 'mutating'].
// - ERROR_CODE_TABLE.rows[i]: [code, disposition] (FR-048, backticks stripped).
// - CHECK_STEP_TABLE.rows[i]: [step, code] (FR-029, in order; the check text is not compared).
// - INITIAL_STATE_TABLE.rows[i]: [step words, operation names[]] (add. §8.1 steps paired with FR-046's operations;
//   an empty list = a host step with no presentation operation).
// - PROVED_BY_TABLE.rows[i]: { fr, phases }; phases [] = any of 3, 11, 17 is accepted.

export const DOC_RELATIVE_PATH = 'specs/krate-demo/contracts/presentation-api.md';

export const DOC_TITLE = '# Krate Presentation API';

export const DOC_STATUS_LINE = '**Status:** v1 (API 1.0), frozen by Krate Demo Phase 3.';

// FR-066's command, without its `# gate-all-ok:` comment (spec.md FR-066). `--bin`: the default tree is OFF and its
// shared_tests has no [presentation] case (Phase 3 FR-111); the same text as FR066_COMMAND in lib/wire-checks.mjs.
const FR066_COMMAND_TEXT =
  "node tools/run-gate.js --scope all --share 4 --bin build/krate-demo-probes/bin/Release --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests";

// Phase 3 FR-104 / SC-021: the v0 sentence must be gone, and its scoped form present exactly once.
export const UNSCOPED_DISPATCH_SENTENCE = 'There is no generic dispatch by method name.';
export const SCOPED_DISPATCH_SENTENCE = 'The C++ provider has no generic dispatch by method name';

export const DOC_SECTIONS = [
  {
    heading: 'Purpose and the three control domains',
    phrases: ['audio control', 'presentation control', 'orchestration'],
  },
  {
    heading: 'Design principles',
    // add. §16, specs/ai_vst_demo_production_system_plan.md:2008-2017, spelled as there.
    phrases: [
      'Semantic, not positional',
      'Plugin-owned presentation',
      'Separate audio and presentation state',
      'Discoverable capabilities',
      'Versioned contract',
      'Asynchronous execution',
      'Observable state',
      'Framework independence',
      'MCP independence',
      'Reusable beyond video',
      'no orchestration protocol',
    ],
  },
  {
    heading: 'Versioning',
    phrases: [
      '0.1',
      'negotiate_presentation_version',
      'unsupported_api_version',
      'requests and events carry no apiVersion',
      'before a successful negotiation',
    ],
  },
  {
    heading: 'Identifiers',
    // add. §3.1 good examples, specs/ai_vst_demo_production_system_plan.md:1269-1276.
    phrases: [
      'main.oscillator_tab',
      'main.filter_tab',
      'main.envelopes_tab',
      'oscillator.waveform_popup',
      'oscillator.routing_panel',
      'filter.filter_type_popup',
      'filter.cutoff_control',
      'modulation.matrix_tab',
      'Phase 12',
      'never reset',
      'schemaGeneration',
      'new identifier',
    ],
  },
  {
    heading: 'Element types',
    // FR-005's eight types, add. §3.2 order.
    phrases: [
      'tab',
      'popup',
      'panel',
      'section',
      'control',
      'tooltip',
      'scroll_container',
      'region',
      'synonym',
    ],
  },
  {
    heading: 'Element metadata',
    phrases: ['relatedParameters', 'tab group', 'editor-independent', 'never carries'],
  },
  {
    heading: 'Operations',
    phrases: [
      'not_applied',
      'reset_presentation_state',
      'published snapshot',
      'never returns accepted',
      'operation identifier',
    ],
  },
  {
    heading: 'State and state authority',
    phrases: ['authoritative', 'element_unavailable', 'tab switch', 'at most one popup', 'no-op success'],
  },
  {
    heading: 'Events',
    // FR-021's six events, add. §5.1 order.
    phrases: [
      'presentation_state_changed',
      'selected_tab_changed',
      'element_visibility_changed',
      'action_completed',
      'action_failed',
      'schema_changed',
      'exactly one terminal event',
      'drops an event',
    ],
  },
  {
    heading: 'Operations and statuses',
    // FR-030's five statuses.
    phrases: [
      'accepted',
      'pending',
      'completed',
      'failed',
      'cancelled',
      'too_many_pending_operations',
      '256',
      'operation_timeout',
      'timeoutMs',
      'alreadyTerminal',
      'not per editor',
      'never reused',
    ],
  },
  {
    heading: 'Threads',
    phrases: ['UI thread', 'audio thread', 'ivsteditcontroller.h', 'P1-03'],
  },
  {
    heading: 'Highlighting',
    phrases: ['demo_focus', 'durationMs', 'clear_all_highlights', 'too_many_highlights'],
  },
  {
    heading: 'Relation to parameters',
    phrases: [
      'not a second automation mechanism',
      'no second parameter state',
      'bypasses no parameter-change handling',
      'unrelated plugin state',
      'genuinely',
      'whose selection is a plugin parameter',
      'only through the host parameter',
      'Mode',
      'kModeId',
      'plugin_ids.h:57',
      'editor.uidesc:704-706',
    ],
  },
  {
    heading: 'Lifecycle, capture and restoration',
    phrases: [
      'editor_closed',
      'operation_cancelled',
      'editor_unavailable',
      'setPresentationEventSink(nullptr)',
      'selected',
      'expanded',
      'open',
      'highlighted',
      'tooltipVisible',
      'state_restoration',
      'default state',
    ],
  },
  {
    heading: 'Errors',
    phrases: ['eight steps'],
  },
  {
    heading: 'Security and bounds',
    // The test also requires every FR-052 forbidden name, backticked (FORBIDDEN_NAMES in wire-checks.mjs).
    phrases: ['closed'],
  },
  {
    heading: 'Wire form',
    phrases: ['2^53', FR066_COMMAND_TEXT],
  },
  {
    heading: 'Review checklist',
    phrases: ['<parent id>.tooltip', 'parameter-backed', 'delay.mode_selector'],
  },
  {
    heading: 'Profundum: which actions truly require GUI control',
    phrases: [], // checked through R11_REQUIREMENTS
  },
  {
    heading: 'Proved by',
    phrases: [], // checked as a table through PROVED_BY_TABLE
  },
  // Appended by Phase 3 (PD12), in this order, so the indexes above do not move.
  {
    heading: 'Changes from v0',
    phrases: ['P3-01', 'kApiVersion', 'reentrant_call', 'kMaxRequestBytes', 'kPresentationEventReceiverUuid'],
  },
  {
    heading: 'VST3 transport',
    phrases: [
      'IPresentationTransport',
      'IPresentationEventReceiver',
      'invokePresentationOperation',
      'closed set of eleven',
      'ISizeableStream',
      'kMaxRequestBytes',
      'reentrant_call',
      'any non-audio thread',
      'version step',
    ],
  },
  {
    heading: 'Popups, tooltips and highlights',
    phrases: [
      'setupGenericOptionMenu(true)',
      'an API-opened tooltip is a plugin-drawn in-frame view',
      'native option menu',
      'platform tooltip',
      'mouse use included',
    ],
  },
  {
    heading: 'Packaging',
    phrases: ['KRATE_PRESENTATION_API', '#if KRATE_PRESENTATION_API', 'controller or editor', 'by explicit path',
      'real UID'],
  },
];

export const OPERATIONS_TABLE = {
  header: ['Operation', 'Editor-independent', 'Kind'],
  rows: [
    ['negotiate_presentation_version', 'yes', 'query'],
    ['get_presentation_capabilities', 'yes', 'query'],
    ['get_lifecycle_status', 'yes', 'query'],
    ['get_presentation_schema', 'yes', 'query'],
    ['get_presentation_state', 'no', 'query'],
    ['get_operation_status', 'yes', 'query'],
    ['cancel_operation', 'yes', 'mutating'],
    ['perform_presentation_action', 'no', 'mutating'],
    ['set_presentation_state', 'no', 'mutating'],
    ['clear_all_highlights', 'no', 'mutating'],
    ['reset_presentation_state', 'no', 'mutating'],
  ],
};

// FR-048's table, disposition text verbatim without backticks.
export const ERROR_CODE_TABLE = {
  header: ['Code', 'Disposition'],
  rows: [
    [
      'unsupported_api_version',
      'abort presentation use; continue with parameters, MIDI and host operations only (plan §8, line 516)',
    ],
    ['unknown_element', 'revise'],
    ['unsupported_action', 'revise'],
    ['invalid_action_arguments', 'revise'],
    ['editor_unavailable', 'retry after the host opens the editor'],
    ['element_unavailable', 'retry after making it available (select its tab), else revise'],
    ['action_execution_failed', 'retry once, then abort the scene'],
    ['operation_timeout', 'retry once, then abort the scene'],
    ['operation_cancelled', 'none (the host cancelled it or the editor closed)'],
    ['schema_revision_mismatch', 'fetch the schema again, validate again, then retry'],
  ],
};

// FR-029's eight request-check steps, in order.
export const CHECK_STEP_TABLE = {
  header: ['Step', 'Check', 'Code'],
  rows: [
    ['1', 'invalid_action_arguments'],
    ['2', 'editor_unavailable'],
    ['3', 'schema_revision_mismatch'],
    ['4', 'unknown_element'],
    ['5', 'unsupported_action'],
    ['6', 'invalid_action_arguments'],
    ['7', 'element_unavailable'],
    ['8', 'action_execution_failed'],
  ],
};

// add. §8.1 (specs/ai_vst_demo_production_system_plan.md:1668-1675) paired with FR-046's operations.
export const INITIAL_STATE_TABLE = {
  header: ['Step', 'Operation'],
  rows: [
    ['Open the plugin editor', []],
    ['Discover the presentation schema', ['get_presentation_schema']],
    ['Query the current state', ['get_presentation_state']],
    ['Clear temporary highlights', ['clear_all_highlights']],
    ['Close transient popups', ['reset_presentation_state', 'set_presentation_state']],
    ['Select the required initial page', ['reset_presentation_state', 'set_presentation_state']],
    ['Expand or collapse relevant panels', ['reset_presentation_state', 'set_presentation_state']],
    ['Verify the resulting state', ['get_presentation_state']],
  ],
};

export const WIRE_FORM_TABLE = {
  header: ['Wire document', 'C++', 'Operation'],
};

export const PROVED_BY_TABLE = {
  header: ['FR', 'Behaviour stated now, proved later', 'Proved by'],
  rows: [
    // SC-018 item 7's list: any of Phases 3, 11, 17 is accepted.
    { fr: 'FR-016', phases: [] },
    { fr: 'FR-017', phases: [] },
    { fr: 'FR-031', phases: [] },
    { fr: 'FR-032', phases: [] },
    { fr: 'FR-033', phases: [] },
    { fr: 'FR-034', phases: [] },
    { fr: 'FR-040', phases: [] },
    { fr: 'FR-093', phases: [] },
    { fr: 'FR-043', phases: [] },
    { fr: 'FR-044', phases: [] },
    { fr: 'FR-045', phases: [] },
    { fr: 'FR-049', phases: [] },
    { fr: 'FR-028', phases: [] },
    { fr: 'FR-029', phases: [] },
    { fr: 'FR-037', phases: [] },
    { fr: 'FR-038', phases: [] },
    { fr: 'FR-039', phases: [] },
    { fr: 'FR-019', phases: [] }, // the DS5 reset
    { fr: 'FR-020', phases: [] }, // the conformance rule
    // The eight rows plan §3.7 adds, with their phases.
    { fr: 'FR-011', phases: [3, 11, 17] },
    { fr: 'FR-012', phases: [3, 11, 17] },
    { fr: 'FR-014', phases: [11, 17] },
    { fr: 'FR-015', phases: [3, 17] },
    { fr: 'FR-018', phases: [11, 17] },
    { fr: 'FR-035', phases: [11, 17] },
    { fr: 'FR-036', phases: [11, 17] },
    { fr: 'FR-048', phases: [11, 17] },
  ],
};

// Plan §3.7 row 19 (FR-090 to FR-092, SC-002).
export const R11_REQUIREMENTS = [
  // The seven plan §8 phrases.
  'Select a plugin page',
  'Open or close a preset browser',
  'Resize the plugin window',
  'Open a settings panel',
  'Show a tooltip or help overlay',
  'Focus the plugin window',
  'Set a known UI scale or theme',
  // Counts.
  '13',
  '129',
  '0 scroll',
  // FR-091 exclusions.
  'Compare',
  'Copy',
  '1001',
  'kMsgCompare',
  'kMsgCopyEndpoint',
  'endpoint-name',
  'parameter control',
  'editor zoom',
  'update check',
  'never a presentation action',
  // file:line citations of plan §1.1.
  'editor.uidesc:142',
  'editor.uidesc:208',
  'editor.uidesc:146',
  'controller.cpp:283',
  'controller.cpp:295',
  'panel_sub_controller.h',
];
