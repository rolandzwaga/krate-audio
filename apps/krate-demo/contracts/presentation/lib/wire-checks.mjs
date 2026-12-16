// Pure check functions for the Presentation API wire test (T016; FR-061 items 1 to 11, FR-022, FR-024, FR-052;
// plan specs/krate-demo-phase2/plan.md §3.6). No I/O: presentation-wire.test.mjs reads the files and passes text or
// parsed JSON in, and its teeth cases run the same functions on planted in-memory inputs.

// FR-052: no field of the header or of a wire schema carries one of these names.
export const FORBIDDEN_NAMES = [
  'x', 'y', 'width', 'height', 'left', 'top', 'right', 'bottom', 'rect', 'bounds', 'origin', 'size', 'position',
  'point', 'coordinates', 'pixels', 'handle',
];

// FR-022 / FR-061 item 6: the only headers presentation_contract.h may include.
export const ALLOWED_STD_HEADERS = [
  'array', 'compare', 'cstddef', 'cstdint', 'optional', 'string', 'string_view', 'vector',
];

// FR-024: the eleven operations, setPresentationEventSink, and the sink's onPresentationEvent.
export const INTERFACE_METHODS = [
  'negotiatePresentationVersion', 'getPresentationCapabilities', 'getLifecycleStatus', 'getPresentationSchema',
  'getPresentationState', 'performPresentationAction', 'setPresentationState', 'getOperationStatus',
  'cancelOperation', 'clearAllHighlights', 'resetPresentationState', 'setPresentationEventSink',
  'onPresentationEvent',
];

// FR-022: the header's first comment line, exactly.
export const HEADER_FIRST_COMMENT =
  '// Presentation API contract v1 (API 1.0), frozen by Krate Demo Phase 3. ' +
  'Specification: specs/krate-demo/contracts/presentation-api.md';

// FR-066: the covering run, without its `# gate-all-ok:` comment.
export const FR066_COMMAND =
  "node tools/run-gate.js --scope all --share 4 --bin build/krate-demo-probes/bin/Release --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests";

const GATE_ALL_OK_MARKER = 'gate-all-ok:';

// ---------------------------------------------------------------------------------------------------------------
// JSON Schema walking. Only schema positions are visited: the keys of a `properties` map are names, its values are
// subschemas; `const`, `enum`, `default` and `examples` hold instance data and are never walked.
// ---------------------------------------------------------------------------------------------------------------

const SCHEMA_MAP_KEYWORDS = ['properties', 'patternProperties', '$defs', 'definitions', 'dependentSchemas'];
const SCHEMA_SINGLE_KEYWORDS = [
  'items', 'additionalItems', 'additionalProperties', 'unevaluatedItems', 'unevaluatedProperties', 'propertyNames',
  'contains', 'not', 'if', 'then', 'else', 'contentSchema',
];
const SCHEMA_ARRAY_KEYWORDS = ['allOf', 'anyOf', 'oneOf', 'prefixItems'];

function escapePointerToken(token) {
  return String(token).replace(/~/g, '~0').replace(/\//g, '~1');
}

function unescapePointerToken(token) {
  return token.replace(/~1/g, '/').replace(/~0/g, '~');
}

function isPlainObject(value) {
  return value !== null && typeof value === 'object' && !Array.isArray(value);
}

// Calls visit(subschema, pointer) for the root and every subschema below it, depth first.
function walkSchema(schema, visit, pointer = '') {
  if (!isPlainObject(schema)) return;   // boolean schemas hold nothing to check
  visit(schema, pointer);
  for (const keyword of SCHEMA_MAP_KEYWORDS) {
    if (!isPlainObject(schema[keyword])) continue;
    for (const [name, sub] of Object.entries(schema[keyword])) {
      walkSchema(sub, visit, `${pointer}/${escapePointerToken(keyword)}/${escapePointerToken(name)}`);
    }
  }
  for (const keyword of SCHEMA_SINGLE_KEYWORDS) {
    const sub = schema[keyword];
    if (Array.isArray(sub)) {   // draft-04 style tuple `items`
      sub.forEach((s, i) => walkSchema(s, visit, `${pointer}/${keyword}/${i}`));
    } else {
      walkSchema(sub, visit, `${pointer}/${keyword}`);
    }
  }
  for (const keyword of SCHEMA_ARRAY_KEYWORDS) {
    if (!Array.isArray(schema[keyword])) continue;
    schema[keyword].forEach((s, i) => walkSchema(s, visit, `${pointer}/${keyword}/${i}`));
  }
}

// FR-055 / FR-061 item 1: the JSON Pointer of every subschema with `"type": "object"` and a `properties` key that
// lacks `additionalProperties: false`. Applicator subschemas inside if / then / else / not carry no `type` and are
// exempt by construction (plan §3.5).
export function objectSchemasMissingClosedness(schema) {
  const missing = [];
  walkSchema(schema, (sub, pointer) => {
    if (sub.type === 'object' && Object.hasOwn(sub, 'properties') && sub.additionalProperties !== false) {
      missing.push(pointer);
    }
  });
  return missing;
}

// FR-052 / FR-061 item 5: every key of `properties`, `patternProperties` and `$defs`, and every entry of `required`,
// at any depth, whose name is in `names`.
export function forbiddenPropertyNames(schema, names) {
  const forbidden = new Set(names);
  const hits = [];
  walkSchema(schema, (sub, pointer) => {
    for (const keyword of ['properties', 'patternProperties', '$defs']) {
      if (!isPlainObject(sub[keyword])) continue;
      for (const name of Object.keys(sub[keyword])) {
        if (forbidden.has(name)) {
          hits.push({ path: `${pointer}/${escapePointerToken(keyword)}/${escapePointerToken(name)}`, name });
        }
      }
    }
    if (Array.isArray(sub.required)) {
      sub.required.forEach((name, i) => {
        if (forbidden.has(name)) hits.push({ path: `${pointer}/required/${i}`, name });
      });
    }
  });
  return hits;
}

const BOUND_KEYWORDS = ['maxLength', 'minLength', 'maxItems', 'minItems', 'maxProperties', 'minimum', 'maximum'];

// FR-061 item 8: every bound keyword with its JSON Pointer from the file root. `schemaPath` is the pointer of the
// keyword itself (for example `/$defs/elementId/maxLength`, the form of tasks.md's wire pointer table without the
// `<file>#` prefix); lib/bound-table.mjs rows use the same form.
export function boundKeywordsOf(schema) {
  const found = [];
  walkSchema(schema, (sub, pointer) => {
    for (const keyword of BOUND_KEYWORDS) {
      if (Object.hasOwn(sub, keyword)) {
        found.push({ schemaPath: `${pointer}/${keyword}`, keyword, value: sub[keyword] });
      }
    }
  });
  return found;
}

// ---------------------------------------------------------------------------------------------------------------
// Ajv error lists
// ---------------------------------------------------------------------------------------------------------------

function jsonEqual(a, b) {
  if (a === b) return true;
  if (typeof a !== typeof b || a === null || b === null || typeof a !== 'object') return false;
  if (Array.isArray(a) !== Array.isArray(b)) return false;
  const ka = Object.keys(a);
  const kb = Object.keys(b);
  if (ka.length !== kb.length) return false;
  return ka.every((k) => Object.hasOwn(b, k) && jsonEqual(a[k], b[k]));
}

// True when one error has this keyword at this instancePath and, if `params` is given, every key of `params` equals
// the error's params entry (subset match).
export function errorsContain(errors, keyword, instancePath, params) {
  if (!Array.isArray(errors)) return false;
  return errors.some((e) => e.keyword === keyword && e.instancePath === instancePath &&
    (params === undefined ||
      Object.entries(params).every(([k, v]) => e.params !== undefined && jsonEqual(e.params[k], v))));
}

// ---------------------------------------------------------------------------------------------------------------
// C++ header checks (FR-022, FR-024, FR-052; FR-061 item 6)
// ---------------------------------------------------------------------------------------------------------------

function normaliseLineEnds(text) {
  return text.replace(/\r\n/g, '\n');
}

// Removes comments and the contents of string and character literals; newlines are kept, so line structure survives.
function stripCommentsAndStrings(text) {
  let out = '';
  let i = 0;
  const n = text.length;
  while (i < n) {
    const c = text[i];
    const next = text[i + 1];
    if (c === '/' && next === '/') {
      while (i < n && text[i] !== '\n') i++;
    } else if (c === '/' && next === '*') {
      i += 2;
      while (i < n && !(text[i] === '*' && text[i + 1] === '/')) {
        if (text[i] === '\n') out += '\n';
        i++;
      }
      i += 2;
      out += ' ';
    } else if (c === 'R' && next === '"' && !/[\w]/.test(text[i - 1] ?? '')) {
      const open = text.indexOf('(', i + 2);
      const delimiter = open < 0 ? '' : text.slice(i + 2, open);
      const close = open < 0 ? -1 : text.indexOf(`)${delimiter}"`, open + 1);
      const end = close < 0 ? n : close + delimiter.length + 2;
      for (const ch of text.slice(i, end)) if (ch === '\n') out += '\n';
      out += '""';
      i = end;
    } else if (c === '"' || (c === "'" && !/[0-9]/.test(text[i - 1] ?? ''))) {   // a digit before ' = separator
      i++;
      while (i < n && text[i] !== c && text[i] !== '\n') {
        if (text[i] === '\\') i++;
        i++;
      }
      i++;
      out += c + c;
    } else {
      out += c;
      i++;
    }
  }
  return out;
}

// Every `#include` line that is not `#include <name>` with `name` in `allowed`.
export function headerIncludeViolations(text, allowed) {
  const ok = new Set(allowed);
  const violations = [];
  for (const line of normaliseLineEnds(text).split('\n')) {
    const trimmed = line.trim();
    if (!/^#\s*include\b/.test(trimmed)) continue;
    const m = /^#\s*include\s*<([^<>\s]+)>\s*(?:\/\/.*)?$/.exec(trimmed);
    if (!m || !ok.has(m[1])) violations.push(trimmed);
  }
  return violations;
}

function escapeRegExp(s) {
  return s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

// Plan §3.6's member-declaration regex over comment- and string-stripped text: a declaration ending in `;`, `=`,
// `{` or `[` whose declared name is one of `names`. `id.size()` is a call, not a declaration, and is not a hit.
export function headerForbiddenMembers(text, names) {
  const stripped = stripCommentsAndStrings(normaliseLineEnds(text));
  const re = new RegExp(`^\\s*[\\w:<>,\\s*&]+\\s+(${names.map(escapeRegExp).join('|')})\\s*(?:[;={\\[])`, 'gm');
  const hits = [];
  for (const m of stripped.matchAll(re)) hits.push(m[1]);
  return hits;
}

// FR-022 / FR-066: the first comment line after `#pragma once` equals HEADER_FIRST_COMMENT; after a blank line, a
// second, separate `//` comment block contains FR066_COMMAND and the `gate-all-ok:` marker.
export function headerHeadViolations(text) {
  const lines = normaliseLineEnds(text).split('\n');
  const violations = [];
  const pragma = lines.findIndex((l) => l.trim() === '#pragma once');
  if (pragma < 0) return ['no #pragma once line'];

  let i = pragma + 1;
  while (i < lines.length && lines[i].trim() === '') i++;
  if (i >= lines.length || lines[i] !== HEADER_FIRST_COMMENT) {
    violations.push(`the first comment after #pragma once is not the FR-022 line: ${JSON.stringify(lines[i] ?? '')}`);
  }
  // The first comment block: the run of `//` lines starting there.
  while (i < lines.length && lines[i].trim().startsWith('//')) i++;

  const blankStart = i;
  while (i < lines.length && lines[i].trim() === '') i++;
  if (i === blankStart) {
    violations.push('no blank line separates the second comment from the first');
  }
  const second = [];
  while (i < lines.length && lines[i].trim().startsWith('//')) second.push(lines[i++]);
  if (second.length === 0) {
    violations.push('no second comment block after the first comment');
    return violations;
  }
  const block = second.join('\n');
  if (!block.includes(FR066_COMMAND)) violations.push('the second comment does not carry the FR-066 command');
  if (!block.includes(GATE_ALL_OK_MARKER)) violations.push('the second comment does not carry gate-all-ok:');
  return violations;
}

// FR-024: the names of methods whose declaration's preceding line does not start with `// Thread:`, or that have no
// declaration. A declaration is a non-comment line naming the method followed by `(`.
export function methodThreadCommentViolations(text, methods) {
  const lines = normaliseLineEnds(text).split('\n');
  const violations = [];
  for (const method of methods) {
    const re = new RegExp(`\\b${escapeRegExp(method)}\\s*\\(`);
    const declarations = [];
    lines.forEach((line, i) => {
      if (!line.trim().startsWith('//') && re.test(line)) declarations.push(i);
    });
    const ok = declarations.length > 0 &&
      declarations.every((i) => i > 0 && lines[i - 1].trim().startsWith('// Thread:'));
    if (!ok) violations.push(method);
  }
  return violations;
}

// ---------------------------------------------------------------------------------------------------------------
// Markdown (FR-061 item 10)
// ---------------------------------------------------------------------------------------------------------------

// Splits on lines beginning `## `. Every `\r\n` is replaced by `\n` first (PD18). Text before the first `## ` line
// belongs to no section.
export function docSections(markdown) {
  const sections = [];
  let current = null;
  for (const line of normaliseLineEnds(markdown).split('\n')) {
    if (line.startsWith('## ')) {
      current = { heading: line.slice(3).trim(), lines: [] };
      sections.push(current);
    } else if (current) {
      current.lines.push(line);
    }
  }
  return sections.map((s) => ({ heading: s.heading, body: s.lines.join('\n') }));
}

function splitTableRow(line) {
  let s = line.trim();
  if (s.startsWith('|')) s = s.slice(1);
  if (s.endsWith('|') && !s.endsWith('\\|')) s = s.slice(0, -1);
  const cells = [];
  let cell = '';
  for (let i = 0; i < s.length; i++) {
    if (s[i] === '\\' && s[i + 1] === '|') {
      cell += '|';
      i++;
    } else if (s[i] === '|') {
      cells.push(cell.trim());
      cell = '';
    } else {
      cell += s[i];
    }
  }
  cells.push(cell.trim());
  return cells;
}

const TABLE_SEPARATOR = /^\|?\s*:?-+:?\s*(?:\|\s*:?-+:?\s*)*\|?$/;

// Every pipe table: a header line, a separator line (dropped), then the rows; cells trimmed.
export function parseMarkdownTables(text) {
  const lines = normaliseLineEnds(text).split('\n');
  const tables = [];
  let i = 0;
  while (i < lines.length) {
    const line = lines[i].trim();
    const sep = (lines[i + 1] ?? '').trim();
    if (line.startsWith('|') && TABLE_SEPARATOR.test(sep) && sep.includes('-')) {
      const header = splitTableRow(line);
      const rows = [];
      i += 2;
      while (i < lines.length && lines[i].trim().startsWith('|')) rows.push(splitTableRow(lines[i++]));
      tables.push({ header, rows });
    } else {
      i++;
    }
  }
  return tables;
}

// ---------------------------------------------------------------------------------------------------------------
// Fixtures and JSON Pointers
// ---------------------------------------------------------------------------------------------------------------

const URN = 'urn:krate-demo:presentation:v1:';

// plan §3.5.3: the seven addendum fixtures and the schema each validates against.
const ADDENDUM_SCHEMA = {
  's3.3-element.json': `${URN}element`,
  's4.2-state.json': `${URN}state`,
  's4.3-select-request.json': `${URN}perform-presentation-action#/$defs/request`,
  's4.3-highlight-request.json': `${URN}perform-presentation-action#/$defs/request`,
  's6-highlight-request.json': `${URN}perform-presentation-action#/$defs/request`,
  's4.4-change-list.json': `${URN}set-presentation-state#/$defs/request`,
  's7-control-element.json': `${URN}element`,
};

// The schema reference (for Ajv's getSchema) of a fixture, from its path relative to the presentation directory.
export function schemaRefForFixture(relPath) {
  const p = relPath.replace(/\\/g, '/');
  let m = /^fixtures\/valid\/event\.[a-z_]+\.json$/.exec(p);
  if (m) return `${URN}event`;
  m = /^fixtures\/valid\/([a-z-]+)\.(request|response)(?:\.[a-z_]+)?\.json$/.exec(p);
  if (m) return `${URN}${m[1]}#/$defs/${m[2]}`;
  m = /^fixtures\/addendum\/([^/]+)$/.exec(p);
  if (m && Object.hasOwn(ADDENDUM_SCHEMA, m[1])) return ADDENDUM_SCHEMA[m[1]];
  throw new Error(`no schema is known for fixture ${relPath}`);
}

function pointerTokens(pointer) {
  if (pointer === '') return [];
  if (!pointer.startsWith('/')) throw new Error(`not a JSON Pointer: ${JSON.stringify(pointer)}`);
  return pointer.slice(1).split('/').map(unescapePointerToken);
}

function parentAndKey(obj, pointer) {
  const tokens = pointerTokens(pointer);
  if (tokens.length === 0) throw new Error('the root cannot be set or deleted in place');
  let parent = obj;
  for (const token of tokens.slice(0, -1)) {
    if (parent === null || typeof parent !== 'object' || !Object.hasOwn(parent, token)) {
      throw new Error(`JSON Pointer ${pointer} does not resolve at ${JSON.stringify(token)}`);
    }
    parent = parent[token];
  }
  if (parent === null || typeof parent !== 'object') {
    throw new Error(`JSON Pointer ${pointer} has no container for its last token`);
  }
  return { parent, key: tokens[tokens.length - 1] };
}

// Sets the value at `pointer` (RFC 6901); every token but the last must already resolve.
export function setAtPointer(obj, pointer, value) {
  const { parent, key } = parentAndKey(obj, pointer);
  if (Array.isArray(parent)) {
    const index = Number(key);
    if (!/^(?:0|[1-9][0-9]*)$/.test(key) || index > parent.length) {
      throw new Error(`JSON Pointer ${pointer}: bad array index ${JSON.stringify(key)}`);
    }
    parent[index] = value;
  } else {
    parent[key] = value;
  }
  return obj;
}

// Deletes the member or array element at `pointer`; it must exist.
export function deletePointer(obj, pointer) {
  const { parent, key } = parentAndKey(obj, pointer);
  if (!Object.hasOwn(parent, key)) throw new Error(`JSON Pointer ${pointer} does not resolve`);
  if (Array.isArray(parent)) parent.splice(Number(key), 1);
  else delete parent[key];
  return obj;
}
