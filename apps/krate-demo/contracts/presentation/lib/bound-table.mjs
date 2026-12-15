// FR-061 item 8: one row per bound keyword of the 15 wire schemas (plan §3.6). `file` is the schema file's stem
// (`common`, `element`, ...), `schemaPath` the keyword's JSON Pointer as boundKeywordsOf returns it
// (`/$defs/elementId/maxLength`), `fixture` a valid base document's path relative to the presentation directory.
// A `$ref`'d definition has one row at its definition site, exercised through one fixture that uses it. `pointer` is
// the instance path of the bounded value in that fixture; `atLimit` sits exactly on the bound, `pastLimit` one past it.

// Letters-only names (PD15): 0 -> a, 25 -> z, 26 -> aa, ...
function letterName(i) {
  let s = '';
  let n = i;
  do {
    s = String.fromCharCode(97 + (n % 26)) + s;
    n = Math.floor(n / 26) - 1;
  } while (n >= 0);
  return s;
}

// A valid letters-only element identifier of exactly `length` characters: segments of at most 48 letters (the
// segmentId bound) joined by dots, so only the length can fail.
function elementIdOfLength(length) {
  const segments = [];
  let left = length;
  for (let i = 0; left > 48; i++) {
    segments.push(letterName(i).repeat(48));
    left -= 49;
  }
  segments.push(letterName(segments.length).repeat(left));
  return segments.join('.');
}

const elementIds = (n) => Array.from({ length: n }, (_, i) => `el_${letterName(i)}`);
const segmentIds = (prefix, n) => Array.from({ length: n }, (_, i) => `${prefix}_${letterName(i)}`);
const changeResults = (n, outcome) =>
  elementIds(n).map((elementId) => ({ elementId, property: 'selected', outcome }));
const changes = (n) => elementIds(n).map((elementId) => ({ elementId, property: 'expanded', value: true }));
const controlElements = (n) =>
  elementIds(n).map((id) => ({ id, type: 'control', label: 'Control', actions: ['highlight'] }));
const stateElements = (n) => Object.fromEntries(elementIds(n).map((id) => [id, {}]));

const NEGOTIATE_REQUEST = 'fixtures/valid/negotiate-presentation-version.request.json';
const LIFECYCLE_RESPONSE = 'fixtures/valid/get-lifecycle-status.response.json';
const OPERATION_STATUS_REQUEST = 'fixtures/valid/get-operation-status.request.json';
const OPERATION_STATUS_RESPONSE = 'fixtures/valid/get-operation-status.response.completed.json';
const CAPABILITIES_RESPONSE = 'fixtures/valid/get-presentation-capabilities.response.json';
const SCHEMA_RESPONSE = 'fixtures/valid/get-presentation-schema.response.json';
const STATE_REQUEST = 'fixtures/valid/get-presentation-state.request.json';
const STATE_RESPONSE = 'fixtures/valid/get-presentation-state.response.json';
const SET_STATE_RESPONSE = 'fixtures/valid/set-presentation-state.response.rejected.json';
const EVENT_COMPLETED = 'fixtures/valid/event.action_completed.json';
const EVENT_FAILED = 'fixtures/valid/event.action_failed.json';
const ELEMENT = 'fixtures/addendum/s3.3-element.json';
const STATE = 'fixtures/addendum/s4.2-state.json';
const SELECT_REQUEST = 'fixtures/addendum/s4.3-select-request.json';
const HIGHLIGHT_REQUEST = 'fixtures/addendum/s4.3-highlight-request.json';
const CHANGE_LIST = 'fixtures/addendum/s4.4-change-list.json';

const SCROLL = '/state/elements/filter.advanced_scroll/scrollFraction';
const RESPONSE_PROPS = '/$defs/response/oneOf/0/properties';

export const BOUND_ROWS = [
  // common
  { file: 'common', schemaPath: '/$defs/elementId/maxLength', keyword: 'maxLength', fixture: SELECT_REQUEST,
    pointer: '/elementId', atLimit: elementIdOfLength(128), pastLimit: elementIdOfLength(129) },
  { file: 'common', schemaPath: '/$defs/segmentId/maxLength', keyword: 'maxLength', fixture: HIGHLIGHT_REQUEST,
    pointer: '/arguments/style', atLimit: 'a'.repeat(48), pastLimit: 'a'.repeat(49) },
  { file: 'common', schemaPath: '/$defs/apiVersion/properties/major/minimum', keyword: 'minimum',
    fixture: NEGOTIATE_REQUEST, pointer: '/min/major', atLimit: 0, pastLimit: -1 },
  { file: 'common', schemaPath: '/$defs/apiVersion/properties/minor/minimum', keyword: 'minimum',
    fixture: NEGOTIATE_REQUEST, pointer: '/min/minor', atLimit: 0, pastLimit: -1 },
  { file: 'common', schemaPath: '/$defs/apiVersionV0/properties/minor/minimum', keyword: 'minimum',
    fixture: LIFECYCLE_RESPONSE, pointer: '/apiVersion/minor', atLimit: 0, pastLimit: -1 },
  { file: 'common', schemaPath: '/$defs/operationId/minimum', keyword: 'minimum', fixture: OPERATION_STATUS_REQUEST,
    pointer: '/operationId', atLimit: 1, pastLimit: 0 },
  { file: 'common', schemaPath: '/$defs/schemaRevision/minimum', keyword: 'minimum', fixture: STATE_RESPONSE,
    pointer: '/schemaRevision', atLimit: 1, pastLimit: 0 },
  { file: 'common', schemaPath: '/$defs/schemaRevision/maximum', keyword: 'maximum', fixture: STATE_RESPONSE,
    pointer: '/schemaRevision', atLimit: 2147483647, pastLimit: 2147483648 },
  { file: 'common', schemaPath: '/$defs/schemaGeneration/minimum', keyword: 'minimum', fixture: STATE_RESPONSE,
    pointer: '/schemaGeneration', atLimit: 1, pastLimit: 0 },
  { file: 'common', schemaPath: '/$defs/schemaGeneration/maximum', keyword: 'maximum', fixture: STATE_RESPONSE,
    pointer: '/schemaGeneration', atLimit: 2147483647, pastLimit: 2147483648 },
  { file: 'common', schemaPath: '/$defs/timeoutMs/minimum', keyword: 'minimum', fixture: SELECT_REQUEST,
    pointer: '/timeoutMs', atLimit: 1, pastLimit: 0 },
  { file: 'common', schemaPath: '/$defs/timeoutMs/maximum', keyword: 'maximum', fixture: SELECT_REQUEST,
    pointer: '/timeoutMs', atLimit: 60000, pastLimit: 60001 },
  { file: 'common', schemaPath: '/$defs/scrollFraction/properties/vertical/minimum', keyword: 'minimum',
    fixture: STATE_RESPONSE, pointer: `${SCROLL}/vertical`, atLimit: 0, pastLimit: -0.5 },
  { file: 'common', schemaPath: '/$defs/scrollFraction/properties/vertical/maximum', keyword: 'maximum',
    fixture: STATE_RESPONSE, pointer: `${SCROLL}/vertical`, atLimit: 1, pastLimit: 1.5 },
  { file: 'common', schemaPath: '/$defs/scrollFraction/properties/horizontal/minimum', keyword: 'minimum',
    fixture: STATE_RESPONSE, pointer: `${SCROLL}/horizontal`, atLimit: 0, pastLimit: -0.5 },
  { file: 'common', schemaPath: '/$defs/scrollFraction/properties/horizontal/maximum', keyword: 'maximum',
    fixture: STATE_RESPONSE, pointer: `${SCROLL}/horizontal`, atLimit: 1, pastLimit: 1.5 },
  { file: 'common', schemaPath: '/$defs/error/properties/message/maxLength', keyword: 'maxLength',
    fixture: EVENT_FAILED, pointer: '/error/message', atLimit: 'a'.repeat(512), pastLimit: 'a'.repeat(513) },

  // element
  { file: 'element', schemaPath: '/properties/label/maxLength', keyword: 'maxLength', fixture: ELEMENT,
    pointer: '/label', atLimit: 'a'.repeat(64), pastLimit: 'a'.repeat(65) },
  { file: 'element', schemaPath: '/properties/label/minLength', keyword: 'minLength', fixture: ELEMENT,
    pointer: '/label', atLimit: 'a', pastLimit: '' },
  { file: 'element', schemaPath: '/properties/description/maxLength', keyword: 'maxLength', fixture: ELEMENT,
    pointer: '/description', atLimit: 'a'.repeat(512), pastLimit: 'a'.repeat(513) },
  { file: 'element', schemaPath: '/properties/relatedParameters/maxItems', keyword: 'maxItems', fixture: ELEMENT,
    pointer: '/relatedParameters', atLimit: elementIds(16), pastLimit: elementIds(17) },
  { file: 'element', schemaPath: '/properties/tags/maxItems', keyword: 'maxItems', fixture: ELEMENT,
    pointer: '/tags', atLimit: segmentIds('tag', 16), pastLimit: segmentIds('tag', 17) },

  // event
  { file: 'event', schemaPath: '/properties/sequence/minimum', keyword: 'minimum', fixture: EVENT_COMPLETED,
    pointer: '/sequence', atLimit: 1, pastLimit: 0 },

  // operations
  { file: 'get-lifecycle-status', schemaPath: `${RESPONSE_PROPS}/nonTerminalOperations/minimum`, keyword: 'minimum',
    fixture: LIFECYCLE_RESPONSE, pointer: '/nonTerminalOperations', atLimit: 0, pastLimit: -1 },
  { file: 'get-lifecycle-status', schemaPath: `${RESPONSE_PROPS}/nonTerminalOperations/maximum`, keyword: 'maximum',
    fixture: LIFECYCLE_RESPONSE, pointer: '/nonTerminalOperations', atLimit: 256, pastLimit: 257 },
  { file: 'get-operation-status', schemaPath: `${RESPONSE_PROPS}/results/maxItems`, keyword: 'maxItems',
    fixture: OPERATION_STATUS_RESPONSE, pointer: '/results',
    atLimit: changeResults(64, 'applied'), pastLimit: changeResults(65, 'applied') },
  { file: 'get-presentation-capabilities', schemaPath: `${RESPONSE_PROPS}/highlightStyles/maxItems`, keyword: 'maxItems',
    fixture: CAPABILITIES_RESPONSE, pointer: '/highlightStyles',
    atLimit: segmentIds('style', 16), pastLimit: segmentIds('style', 17) },
  { file: 'get-presentation-capabilities', schemaPath: `${RESPONSE_PROPS}/maxHighlights/minimum`, keyword: 'minimum',
    fixture: CAPABILITIES_RESPONSE, pointer: '/maxHighlights', atLimit: 1, pastLimit: 0 },
  { file: 'get-presentation-capabilities', schemaPath: `${RESPONSE_PROPS}/maxHighlights/maximum`, keyword: 'maximum',
    fixture: CAPABILITIES_RESPONSE, pointer: '/maxHighlights', atLimit: 32, pastLimit: 33 },
  { file: 'get-presentation-schema', schemaPath: `${RESPONSE_PROPS}/elements/maxItems`, keyword: 'maxItems',
    fixture: SCHEMA_RESPONSE, pointer: '/elements', atLimit: controlElements(4096), pastLimit: controlElements(4097) },
  { file: 'get-presentation-schema', schemaPath: `${RESPONSE_PROPS}/highlightStyles/maxItems`, keyword: 'maxItems',
    fixture: SCHEMA_RESPONSE, pointer: '/highlightStyles',
    atLimit: segmentIds('style', 16), pastLimit: segmentIds('style', 17) },
  { file: 'get-presentation-state', schemaPath: '/$defs/request/properties/elementIds/maxItems', keyword: 'maxItems',
    fixture: STATE_REQUEST, pointer: '/elementIds', atLimit: elementIds(4096), pastLimit: elementIds(4097) },
  { file: 'perform-presentation-action',
    schemaPath: '/$defs/request/properties/arguments/properties/durationMs/minimum', keyword: 'minimum',
    fixture: HIGHLIGHT_REQUEST, pointer: '/arguments/durationMs', atLimit: 1, pastLimit: 0 },
  { file: 'perform-presentation-action',
    schemaPath: '/$defs/request/properties/arguments/properties/durationMs/maximum', keyword: 'maximum',
    fixture: HIGHLIGHT_REQUEST, pointer: '/arguments/durationMs', atLimit: 600000, pastLimit: 600001 },
  { file: 'set-presentation-state', schemaPath: '/$defs/request/properties/changes/maxItems', keyword: 'maxItems',
    fixture: CHANGE_LIST, pointer: '/changes', atLimit: changes(64), pastLimit: changes(65) },
  { file: 'set-presentation-state', schemaPath: '/$defs/request/properties/changes/minItems', keyword: 'minItems',
    fixture: CHANGE_LIST, pointer: '/changes', atLimit: changes(1), pastLimit: [] },
  { file: 'set-presentation-state', schemaPath: '/$defs/response/properties/results/maxItems', keyword: 'maxItems',
    fixture: SET_STATE_RESPONSE, pointer: '/results',
    atLimit: changeResults(64, 'not_applied'), pastLimit: changeResults(65, 'not_applied') },

  // state
  { file: 'state', schemaPath: '/properties/elements/maxProperties', keyword: 'maxProperties', fixture: STATE,
    pointer: '/elements', atLimit: stateElements(4096), pastLimit: stateElements(4097) },
];
