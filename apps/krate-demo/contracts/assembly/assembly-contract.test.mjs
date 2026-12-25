// The assembly contracts (Krate Demo Phase 15, T010): specs/krate-demo-phase15/spec.md SC-008, FR-020, FR-021, FR-023,
// FR-035 (the schema's barrier) and FR-058 to FR-060; plan specs/krate-demo-phase15/plan.md sections 4.1 and 4.2.
// Two schemas: render-configuration (fixtures named configuration-*) and assembly (fixtures named assembly-*). Every
// fixtures/valid/*.json passes its schema. Every fixtures/invalid/*.json fails with exactly the [keyword, instancePath]
// pairs fixtures/invalid/index.json names for it.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const CONTRACTS_DIR = path.join(CONTRACT_DIR, '..');
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');
const INVALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'invalid');

/** By the fixture names' prefix. */
const SCHEMAS = {
  configuration: { file: 'render-configuration.schema.json', id: 'urn:krate-demo:render-configuration:v1' },
  assembly: { file: 'assembly.schema.json', id: 'urn:krate-demo:assembly:v1' },
};

const VALID_FILES = [
  'assembly-full.json', 'assembly-minimal.json', 'assembly-preview.json',
  'configuration-codec-h264.json', 'configuration-codec-hevc.json',
  'configuration-edges-high.json', 'configuration-edges-low.json',
  'configuration-empty.json',
  'configuration-frame-rate-30.json', 'configuration-frame-rate-60.json',
  'configuration-full.json',
  'configuration-size-1280x720.json', 'configuration-size-1920x1080.json', 'configuration-size-2560x1440.json',
];
const INVALID_COUNT = 78;

// Ajv from the orchestrator package, as contracts/catalog/catalog-contract.test.mjs does.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function readSchema(name) {
  return readJson(path.join(CONTRACT_DIR, SCHEMAS[name].file));
}

function readValid(file) {
  return readJson(path.join(VALID_DIR, file));
}

function fixtureFiles(dir) {
  return fs.readdirSync(dir).filter((f) => f.endsWith('.json') && f !== 'index.json').sort();
}

function sortPairs(pairs) {
  return pairs.map((pair) => JSON.stringify(pair)).sort();
}

let ajv;
/** A schema's validator. The assembly's `settings` refer to the render configuration, so both are in one instance. */
function validator(name) {
  if (ajv === undefined) {
    ajv = new Ajv2020({ strict: true, allErrors: true });
    ajv.addSchema(readSchema('configuration'));
    ajv.addSchema(readSchema('assembly'));
  }
  return ajv.getSchema(SCHEMAS[name].id);
}

function errorsOf(name, doc) {
  const validate = validator(name);
  return validate(doc) ? [] : sortPairs(validate.errors.map((e) => [e.keyword, e.instancePath]));
}

/** The exact sorted [keyword, instancePath] pairs of a fixture under the schema its name says; [] when it passes. */
function errorPairs(dir, file) {
  return errorsOf(file.split('-')[0], readJson(path.join(dir, file)));
}

/** Every subschema of `type: object`, with its place in the schema. */
function objectSchemas(node, at = '#') {
  if (node === null || typeof node !== 'object') return [];
  const here = node.type === 'object' ? [[at, node]] : [];
  return here.concat(Object.entries(node).flatMap(([key, child]) => objectSchemas(child, `${at}/${key}`)));
}

for (const [name, { file, id }] of Object.entries(SCHEMAS)) {
  test(`${file}: draft 2020-12, its $id, schemaVersion const 1`, () => {
    const schema = readSchema(name);
    assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
    assert.equal(schema.$id, id);
    assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  });

  test(`${file}: compiles under Ajv strict`, () => {
    assert.equal(typeof validator(name), 'function');
  });

  test(`${file}: closed at every level`, () => {
    const objects = objectSchemas(readSchema(name));
    assert.equal(objects[0]?.[0], '#');
    for (const [at, schema] of objects) assert.equal(schema.additionalProperties, false, at);
  });
}

test('render-configuration.schema.json: only schemaVersion is required', () => {
  const objects = objectSchemas(readSchema('configuration'));
  assert.deepEqual(objects.map(([at, schema]) => [at, schema.required ?? []]),
    [['#', ['schemaVersion']], ['#/properties/output', []]]);
});

test('assembly.schema.json: every member is required', () => {
  for (const [at, schema] of objectSchemas(readSchema('assembly'))) {
    assert.deepEqual([...schema.required].sort(), Object.keys(schema.properties).sort(), at);
  }
});

test('the assembly\'s settings are every member of the render configuration', () => {
  const configuration = readSchema('configuration').properties;
  const settings = readSchema('assembly').$defs.settings.properties;
  assert.deepEqual(['schemaVersion', ...Object.keys(settings)].sort(), Object.keys(configuration).sort());
  assert.deepEqual(Object.keys(settings.output.properties).sort(), Object.keys(configuration.output.properties).sort());
});

test('a cue\'s narrationSegmentId is the demo file\'s ID', () => {
  const demoFile = readJson(path.join(CONTRACTS_DIR, 'demo-file', 'demo-file.schema.json'));
  assert.deepEqual(readSchema('assembly').$defs.demoId, demoFile.$defs.demoId);
});

test('the valid fixture set is exactly the named files', () => {
  assert.deepEqual(fixtureFiles(VALID_DIR), VALID_FILES);
});

for (const file of VALID_FILES) {
  test(`valid: ${file}`, () => {
    assert.deepEqual(errorPairs(VALID_DIR, file), []);
  });
}

test('every limit of FR-059 at its edge', () => {
  const low = readValid('configuration-edges-low.json');
  const high = readValid('configuration-edges-high.json');
  const edges = {
    openingTitleMs: [0, 10000], closingCardMs: [0, 10000], sectionTitleMs: [0, 10000],
    voiceLevelDb: [-24, 12], pluginLevelDb: [-24, 12], loweringDb: [0, 40],
    targetLufs: [-30, -9], truePeakDbtp: [-9, -0.5],
  };
  for (const [member, [min, max]] of Object.entries(edges)) {
    assert.equal(low[member], min, member);
    assert.equal(high[member], max, member);
  }
  // FR-032: 1 to 4 lines of 1 to 80 characters, counted as code points.
  assert.deepEqual(low.closingLines.map((line) => [...line].length), [1]);
  assert.deepEqual(high.closingLines.map((line) => [...line].length), [80, 80, 80, 80]);
  assert.ok(high.closingLines.some((line) => line.length > 80), 'no line has a character beyond U+FFFF');
  // The lower edge of a section title that is shown.
  assert.equal(readValid('configuration-full.json').sectionTitleMs, 1000);
});

test('every output value passes; 1280 x 1024, 50 fps and av1 fail', () => {
  const errors = (output) => errorsOf('configuration', { schemaVersion: 1, output });
  for (const [width, height] of [[1280, 720], [1920, 1080], [2560, 1440]]) {
    for (const frameRate of [30, 60]) {
      for (const codec of ['h264', 'hevc']) {
        assert.deepEqual(errors({ size: { width, height }, frameRate, codec }), []);
      }
    }
  }
  assert.deepEqual(errors({ size: { width: 1280, height: 1024 } }), sortPairs([['enum', '/output/size']]));
  assert.deepEqual(errors({ frameRate: 50 }), sortPairs([['enum', '/output/frameRate']]));
  assert.deepEqual(errors({ codec: 'av1' }), sortPairs([['enum', '/output/codec']]));
});

// Other tests read these files as real assemblies, so their numbers have to agree with each other.
for (const file of VALID_FILES.filter((name) => name.startsWith('assembly-'))) {
  test(`${file}: its numbers agree with each other`, () => {
    const { format, totalFrames, files, pieces, texts, cues, chapters, audio } = readValid(file);
    let frame = 0;
    for (const piece of pieces) {
      assert.equal(piece.fromFrame, frame);
      frame += piece.frames;
    }
    assert.equal(frame, totalFrames);
    for (const { placement } of pieces.filter((piece) => piece.kind !== 'card')) {
      assert.ok(placement.x + placement.width <= format.width && placement.y + placement.height <= format.height);
    }
    for (const text of texts) assert.ok(text.fromFrame < text.toFrame && text.toFrame <= totalFrames, text.lines[0]);

    const totalMs = audio.totalSamples / 48;
    let ms = 0;
    for (const chapter of chapters) {
      assert.equal(chapter.startMs, ms);
      ms = chapter.endMs;
    }
    assert.equal(ms, totalMs);
    for (const cue of cues) assert.ok(cue.startMs < cue.endMs && cue.endMs <= totalMs);

    for (const part of audio.plugin) {
      assert.equal(part.samples, Math.round((part.toSample - part.fromSample) * 48000 / part.sourceRate));
      assert.ok(part.atSample + part.samples <= audio.totalSamples);
    }
    const curve = audio.gainCurve.map((point) => point.atSample);
    assert.deepEqual(curve, [...curve].sort((a, b) => a - b));
    assert.ok(curve.every((at) => at <= audio.totalSamples));

    const named = new Set([audio.voice.file, ...audio.plugin.map((part) => part.file),
      ...pieces.flatMap((piece) => (piece.kind === 'card' ? [] : [piece.file]))]);
    assert.deepEqual(files.map((entry) => entry.path), [...named].sort());
  });
}

test('assembly-full.json has every kind of piece and every role of text', () => {
  const { pieces, texts } = readValid('assembly-full.json');
  assert.deepEqual([...new Set(pieces.map((piece) => piece.kind))].sort(), ['card', 'held', 'run']);
  assert.deepEqual([...new Set(texts.map((text) => text.role))].sort(),
    ['closing_line', 'opening_title', 'section_title', 'subtitle']);
});

test('every invalid file is listed', () => {
  const index = readJson(path.join(INVALID_DIR, 'index.json'));
  const files = fixtureFiles(INVALID_DIR);
  assert.deepEqual(Object.keys(index).sort(), files);
  assert.equal(files.length, INVALID_COUNT);
  for (const [file, pairs] of Object.entries(index)) {
    assert.ok(Array.isArray(pairs) && pairs.length > 0, `${file} names no pair`);
    for (const pair of pairs) assert.ok(Array.isArray(pair) && pair.length === 2, `${file}: ${JSON.stringify(pair)}`);
  }
});

const INDEX_FILE = path.join(INVALID_DIR, 'index.json');
const INVALID_INDEX = fs.existsSync(INDEX_FILE) ? readJson(INDEX_FILE) : {};
for (const [file, pairs] of Object.entries(INVALID_INDEX)) {
  test(`invalid: ${file} fails with exactly ${pairs.map(([k, p]) => `${k} at '${p}'`).join(', ')}`, () => {
    assert.deepEqual(errorPairs(INVALID_DIR, file), sortPairs(pairs));
  });
}
