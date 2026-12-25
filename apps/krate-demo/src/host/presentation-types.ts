// The Presentation API's documents as the host carries them (specs/krate-demo-phase12/plan.md sections 3.4, 3.5; FR-009,
// FR-014): the types of contracts/presentation/*.schema.json, API major 1. The host passes each document unchanged and
// `validateIncoming` has checked it against those schemas before any of these types is claimed for it. Nothing here
// carries a screen position.

export interface PresentationApiVersion { readonly major: 1; readonly minor: number }

// ---- The contract's names (common.schema.json) ----------------------------------------------------------------------

export type PresentationElementType =
  | 'tab' | 'popup' | 'panel' | 'section' | 'control' | 'tooltip' | 'scroll_container' | 'region';

export type PresentationActionType =
  | 'select' | 'open' | 'close' | 'expand' | 'collapse' | 'highlight' | 'clear_highlight' | 'show_tooltip'
  | 'hide_tooltip' | 'scroll_to';

export type PresentationCapability =
  | 'tab_selection' | 'popup_control' | 'panel_expansion' | 'highlighting' | 'tooltip_control' | 'scroll_to_element'
  | 'state_inspection' | 'state_restoration' | 'async_completion' | 'event_notifications';

/** The state properties a request may change. */
export type PresentationStateProperty = 'selected' | 'open' | 'expanded' | 'highlighted' | 'tooltipVisible';

export type PresentationOperationKind =
  | 'perform_presentation_action' | 'set_presentation_state' | 'clear_all_highlights' | 'reset_presentation_state';

export type PresentationOperationName =
  | PresentationOperationKind
  | 'negotiate_presentation_version' | 'get_presentation_capabilities' | 'get_lifecycle_status'
  | 'get_presentation_schema' | 'get_presentation_state' | 'get_operation_status' | 'cancel_operation';

export type PresentationOperationStatus = 'accepted' | 'pending' | 'completed' | 'failed' | 'cancelled';

// ---- Errors ---------------------------------------------------------------------------------------------------------

/** The contract's ten error codes. */
export type ContractErrorCode =
  | 'unsupported_api_version' | 'unknown_element' | 'unsupported_action' | 'invalid_action_arguments'
  | 'editor_unavailable' | 'element_unavailable' | 'action_execution_failed' | 'operation_timeout'
  | 'operation_cancelled' | 'schema_revision_mismatch';

export interface ContractError {
  readonly code: ContractErrorCode;
  readonly message: string;
  readonly reason?: string;
  readonly elementId?: string;
  readonly action?: string;
  readonly expectedSchemaRevision?: number;
  readonly actualSchemaRevision?: number;
  readonly expectedSchemaGeneration?: number;
  readonly actualSchemaGeneration?: number;
}

/** The answer of a plugin that refuses an operation as a whole (`$defs.errorResponseV1`). */
export interface ContractErrorDocument {
  readonly apiVersion: PresentationApiVersion;
  readonly error: ContractError;
}

// ---- Capabilities, schema, state ------------------------------------------------------------------------------------

export interface PresentationCapabilities {
  readonly apiVersion: PresentationApiVersion;
  readonly pluginId: string;
  readonly capabilities: readonly PresentationCapability[];
  readonly highlightStyles: readonly string[];
  readonly maxHighlights: number;
  readonly editorIndependentOperations: readonly PresentationOperationName[];
}

/** One element of the schema (element.schema.json). */
export interface PresentationElement {
  readonly id: string;
  readonly type: PresentationElementType;
  readonly label: string;
  readonly description?: string;
  readonly parent?: string;
  readonly actions: readonly PresentationActionType[];
  /** Semantic parameter IDs of the plugin's metadata. */
  readonly relatedParameters?: readonly string[];
  readonly tags?: readonly string[];
  readonly default?: { readonly selected?: boolean; readonly expanded?: boolean };
}

export interface PresentationSchemaDocument {
  readonly apiVersion: PresentationApiVersion;
  readonly pluginId: string;
  readonly schemaRevision: number;
  readonly schemaGeneration: number;
  readonly elements: readonly PresentationElement[];
  readonly actionTypes: readonly PresentationActionType[];
  readonly capabilities: readonly PresentationCapability[];
  readonly highlightStyles: readonly string[];
}

/** One element's state; a property the element does not have is absent. */
export interface PresentationElementState {
  readonly selected?: boolean;
  readonly open?: boolean;
  readonly expanded?: boolean;
  readonly visible?: boolean;
  readonly available?: boolean;
  readonly highlighted?: { readonly style: string; readonly persistent: boolean };
  readonly tooltipVisible?: boolean;
  /** How far a container is scrolled, 0 to 1 on each axis. */
  readonly scrollFraction?: { readonly vertical: number; readonly horizontal: number };
}

export interface PresentationStateDocument {
  readonly apiVersion: PresentationApiVersion;
  readonly schemaRevision: number;
  readonly schemaGeneration: number;
  readonly state: {
    readonly selectedTab?: string;
    readonly presentationMode?: string;
    readonly elements: Readonly<Record<string, PresentationElementState>>;
  };
}

// ---- Requests -------------------------------------------------------------------------------------------------------

/** `get_presentation_schema` and `get_presentation_capabilities` take an empty document. */
export type EmptyRequest = Readonly<Record<string, never>>;

export interface StateQuery { readonly elementIds?: readonly string[] }

/** The request of `clear_all_highlights` and `reset_presentation_state`. */
export interface OperationOptions { readonly timeoutMs?: number }

/** The schema a changing request was written against; the plugin refuses another with `schema_revision_mismatch`. */
interface SchemaBoundRequest extends OperationOptions {
  readonly schemaRevision?: number;
  readonly schemaGeneration?: number;
}

export interface ActionRequest extends SchemaBoundRequest {
  readonly elementId: string;
  readonly action: PresentationActionType;
  /** Only with `highlight`. Without `durationMs` the highlight stays until it is cleared. */
  readonly arguments?: { readonly style?: string; readonly durationMs?: number };
}

export interface StateChange {
  readonly elementId: string;
  readonly property: PresentationStateProperty;
  /** `selected` takes only true: a tab is left by selecting another. */
  readonly value: boolean;
}

export interface StateChangeRequest extends SchemaBoundRequest {
  readonly changes: readonly StateChange[];
}

// ---- Operations -----------------------------------------------------------------------------------------------------

/** What became of one change of a `set_presentation_state` request; `error` is there exactly when it failed. */
export interface StateChangeResult {
  readonly elementId: string;
  readonly property: PresentationStateProperty;
  readonly outcome: 'applied' | 'not_applied' | 'failed';
  readonly error?: ContractError;
}

/** The first answer to a changing request; `error` is there exactly when `status` is `failed`. */
export interface StartedOperation {
  readonly apiVersion: PresentationApiVersion;
  readonly operationId: number;
  readonly status: Exclude<PresentationOperationStatus, 'cancelled'>;
  /** Only for `set_presentation_state`. */
  readonly results?: readonly StateChangeResult[];
  readonly error?: ContractError;
}

/** An operation's record (`get_operation_status`); `error` is there exactly when it failed or was cancelled. */
export interface OperationRecord {
  readonly apiVersion: PresentationApiVersion;
  readonly operationId: number;
  readonly operation: PresentationOperationKind;
  readonly status: PresentationOperationStatus;
  readonly elementId?: string;
  readonly action?: PresentationActionType;
  readonly results?: readonly StateChangeResult[];
  readonly error?: ContractError;
}

// ---- Events ---------------------------------------------------------------------------------------------------------

interface PresentationEventMembers {
  readonly sequence: number;
  readonly elementId?: string;
  readonly state?: PresentationElementState;
  /** The operation that caused the event; absent when nothing the host asked for did. */
  readonly operationId?: number;
  readonly status?: PresentationOperationStatus;
  readonly error?: ContractError;
  readonly schemaRevision?: number;
  readonly schemaGeneration?: number;
}

/** One event (event.schema.json), with the members its `type` always carries. */
export type PresentationEvent = PresentationEventMembers & (
  | {
      readonly type: 'presentation_state_changed' | 'selected_tab_changed' | 'element_visibility_changed';
      readonly elementId: string;
      readonly state: PresentationElementState;
    }
  | { readonly type: 'action_completed'; readonly operationId: number; readonly status: 'completed' }
  | {
      readonly type: 'action_failed';
      readonly operationId: number;
      readonly status: 'failed' | 'cancelled';
      readonly error: ContractError;
    }
  | { readonly type: 'schema_changed'; readonly schemaRevision: number; readonly schemaGeneration: number }
);
