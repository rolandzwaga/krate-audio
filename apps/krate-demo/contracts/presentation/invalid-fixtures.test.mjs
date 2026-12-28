// Invalid wire fixtures (Krate Demo Phase 3, T061; FR-025, SC-004; plan specs/krate-demo-phase3/plan.md PD8 and §3.8).
// fixtures/invalid/index.json names, per document, the schema `$defs` entry it targets and the error the C++ codec
// returns (`Presentation_CodecRejectsInvalidFixtures` reads the same index). This test proves the Ajv half.
// Setup, once, outside every gate: `npm ci --prefix apps/krate-demo/contracts`. Run, no network:
//   node --test "apps/krate-demo/contracts/presentation/*.test.mjs"
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module); no network module, no fetch.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const PRESENTATION_DIR = import.meta.dirname;
const CONTRACTS_DIR = path.join(import.meta.dirname, '..');
const INVALID_DIR = path.join(PRESENTATION_DIR, 'fixtures', 'invalid');
const VALID_DIR = path.join(PRESENTATION_DIR, 'fixtures', 'valid');
const INDEX_FILE = 'index.json';

// Ajv only from this exact path, at exactly 8.20.0, as presentation-wire.test.mjs loads it (Phase 2 PD14).
const AJV_PKG = path.join(CONTRACTS_DIR, 'node_modules', 'ajv', 'package.json');
if (!fs.existsSync(AJV_PKG) || JSON.parse(fs.readFileSync(AJV_PKG, 'utf8')).version !== '8.20.0') {
  throw new Error('Ajv 8.20.0 is not installed: run `npm ci --prefix apps/krate-demo/contracts`');
}

const { errorsContain } = await import('./lib/wire-checks.mjs');

// The fifteen documents of plan §3.8, each with the one shape it breaks:
//   ajv     [keyword, instancePath]: Ajv rejects it with this error (among others a oneOf may add);
//   parse   the text is not JSON (a document that decodes to nothing is a step-1 failure, PD8);
//   order   negotiation step 1, `min` greater than `max` (specs/krate-demo/contracts/presentation-api.md:86): no
//           JSON Schema 2020-12 keyword compares two values, so the schema accepts the document and the codec
//           rejects it (FR-025 covers "every document ... that the schema rejects"; this one is the codec's alone).
//   literal text the file must hold verbatim.
const SCROLL = '/state/elements/filter.advanced_scroll/scrollFraction';
const EXPECTED = {
  'perform-presentation-action.request.unknown-key.json': { ajv: ['additionalProperties', ''] },
  'perform-presentation-action.request.missing-action.json': { ajv: ['required', ''] },
  'perform-presentation-action.request.bad-element-id.json': { ajv: ['pattern', '/elementId'] },
  'perform-presentation-action.request.element-id-too-long.json': { ajv: ['maxLength', '/elementId'] },
  'perform-presentation-action.request.duration-too-large.json': { ajv: ['maximum', '/arguments/durationMs'] },
  'perform-presentation-action.request.timeout-zero.json': { ajv: ['minimum', '/timeoutMs'] },
  'set-presentation-state.request.no-changes.json': { ajv: ['minItems', '/changes'] },
  'set-presentation-state.request.too-many-changes.json': { ajv: ['maxItems', '/changes'] },
  'get-presentation-state.request.too-many-elements.json': { ajv: ['maxItems', '/elementIds'] },
  'get-operation-status.request.negative-id.json': { ajv: ['minimum', '/operationId'] },
  'negotiate-presentation-version.request.min-above-max.json': { order: true },
  'not-json.request.json': { parse: true },
  'get-presentation-state.response.scroll-above-one.json': { ajv: ['maximum', `${SCROLL}/vertical`] },
  'get-presentation-state.response.scroll-below-zero.json': { ajv: ['minimum', `${SCROLL}/horizontal`] },
  // JSON.parse reads 1e999 as Infinity; Ajv's strict number type is `typeof == "number" && isFinite(...)`
  // (node_modules/ajv/lib/compile/validate/dataType.ts:174, Ajv 8.20.0), so the rejection is `type`, not `maximum`.
  'get-presentation-state.response.scroll-overflow.json': { ajv: ['type', `${SCROLL}/vertical`], literal: '1e999' },
};

const CODEC_ERROR = { request: 'invalid_action_arguments', response: 'decode' };
const SCHEMA_REF = /^([a-z-]+)#\/\$defs\/(request|response)$/;

function readText(p) {
  return fs.readFileSync(p, 'utf8').replace(/\r\n/g, '\n');
}

function parseOrNull(text) {
  try {
    return { doc: JSON.parse(text) };
  } catch {
    return null;
  }
}

// Every schema file, keyed by its stem; each compiled under the `$id` it declares, so no version URN is written here.
function loadSchemas() {
  const ajvModule = createRequire(AJV_PKG)('./dist/2020');
  const Ajv2020 = ajvModule.default ?? ajvModule;
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  const ids = {};
  for (const f of fs.readdirSync(PRESENTATION_DIR).filter((n) => n.endsWith('.schema.json'))) {
    const schema = JSON.parse(readText(path.join(PRESENTATION_DIR, f)));
    ids[f.slice(0, -'.schema.json'.length)] = schema.$id;
    ajv.addSchema(schema);
  }
  return { ajv, ids };
}

function readIndex() {
  const p = path.join(INVALID_DIR, INDEX_FILE);
  assert.ok(fs.existsSync(p), `${INDEX_FILE} is missing from fixtures/invalid/`);
  const rows = JSON.parse(readText(p));
  assert.ok(Array.isArray(rows), `${INDEX_FILE} must be an array of rows`);
  return rows;
}

function compareVersions(a, b) {
  return a.major !== b.major ? a.major - b.major : a.minor - b.minor;
}

// Leaf paths where two JSON values differ.
function leafDifferences(a, b, at = '') {
  const isObj = (v) => v !== null && typeof v === 'object';
  if (!isObj(a) || !isObj(b) || Array.isArray(a) !== Array.isArray(b)) {
    return Object.is(a, b) ? [] : [at];
  }
  const keys = new Set([...Object.keys(a), ...Object.keys(b)]);
  return [...keys].flatMap((k) => leafDifferences(a[k], b[k], `${at}/${k}`));
}

test('invalid fixtures: index rows are the fifteen documents of plan §3.8', () => {
  const rows = readIndex();
  const failures = [];
  for (const row of rows) {
    const keys = Object.keys(row).sort();
    if (JSON.stringify(keys) !== JSON.stringify(['codecError', 'file', 'schema'])) {
      failures.push(`${JSON.stringify(row)}: keys must be exactly file, schema, codecError`);
    }
  }
  const files = rows.map((r) => r.file);
  assert.equal(new Set(files).size, files.length, 'a file is listed twice in index.json');
  assert.deepEqual([...files].sort(), Object.keys(EXPECTED).sort(), 'index.json must list exactly the plan §3.8 files');
  const onDisk = fs.readdirSync(INVALID_DIR).filter((f) => f !== INDEX_FILE).sort();
  assert.deepEqual(onDisk, [...files].sort(), 'every file in fixtures/invalid/ except index.json has exactly one row');
  assert.deepEqual(failures, []);
});

test('invalid fixtures: each row names its schema entry and codec error, and Ajv rejects the document', () => {
  const rows = readIndex();
  const { ajv, ids } = loadSchemas();
  const failures = [];
  for (const { file, schema, codecError } of rows) {
    const expected = EXPECTED[file];
    if (!expected) {
      failures.push(`${file}: not a plan §3.8 document`);
      continue;
    }
    const m = SCHEMA_REF.exec(schema ?? '');
    if (!m) {
      failures.push(`${file}: schema '${schema}' is not '<stem>#/$defs/request|response'`);
      continue;
    }
    const [, stem, def] = m;
    if (!file.includes(`.${def}.`)) failures.push(`${file}: file name does not say '${def}'`);
    if (!file.startsWith('not-json.') && !file.startsWith(`${stem}.`)) {
      failures.push(`${file}: file name does not start with its schema stem '${stem}'`);
    }
    if (codecError !== CODEC_ERROR[def]) {
      failures.push(`${file}: codecError '${codecError}', expected '${CODEC_ERROR[def]}' for a ${def}`);
    }
    if (!ids[stem]) {
      failures.push(`${file}: no schema file '${stem}.schema.json'`);
      continue;
    }
    const filePath = path.join(INVALID_DIR, file);
    if (!fs.existsSync(filePath)) {
      failures.push(`${file}: listed in index.json but missing`);
      continue;
    }
    const text = readText(filePath);
    if (expected.literal && !text.includes(expected.literal)) {
      failures.push(`${file}: does not hold the literal ${expected.literal}`);
    }
    const parsed = parseOrNull(text);
    if (expected.parse) {
      if (parsed) failures.push(`${file}: parses as JSON, expected text that does not`);
      continue;
    }
    if (!parsed) {
      failures.push(`${file}: is not JSON`);
      continue;
    }
    const validate = ajv.getSchema(`${ids[stem]}#/$defs/${def}`);
    if (typeof validate !== 'function') {
      failures.push(`${file}: no compiled schema for ${stem}#/$defs/${def}`);
      continue;
    }
    const valid = validate(parsed.doc);
    const errors = validate.errors ?? [];
    if (expected.order) {
      // One shape only: everything but the order of min and max is schema-valid.
      if (!valid) failures.push(`${file}: Ajv rejects it for more than min > max: ${JSON.stringify(errors)}`);
      const { min, max } = parsed.doc;
      if (!(min && max && compareVersions(min, max) > 0)) failures.push(`${file}: min is not greater than max`);
      continue;
    }
    if (valid) {
      failures.push(`${file}: accepted by Ajv against ${stem}#/$defs/${def}`);
      continue;
    }
    const [keyword, instancePath] = expected.ajv;
    if (!errorsContain(errors, keyword, instancePath)) {
      failures.push(`${file}: no ${keyword} at '${instancePath}'; got ` +
        JSON.stringify(errors.map((e) => ({ keyword: e.keyword, instancePath: e.instancePath }))));
    }
  }
  assert.deepEqual(failures, []);
});

test('invalid fixtures: each response is its valid fixture with one value changed', () => {
  const failures = [];
  for (const { file, schema } of readIndex().filter((r) => SCHEMA_REF.exec(r.schema ?? '')?.[2] === 'response')) {
    const stem = SCHEMA_REF.exec(schema)[1];
    const validPath = path.join(VALID_DIR, `${stem}.response.json`);
    const filePath = path.join(INVALID_DIR, file);
    if (!fs.existsSync(validPath) || !fs.existsSync(filePath)) {
      failures.push(`${file}: missing it or its valid fixture ${stem}.response.json`);
      continue;
    }
    const diff = leafDifferences(JSON.parse(readText(validPath)), JSON.parse(readText(filePath)));
    if (diff.length !== 1) failures.push(`${file}: differs from the valid fixture at ${JSON.stringify(diff)}`);
  }
  assert.deepEqual(failures, []);
});
