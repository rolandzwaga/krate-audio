// Tests for trial.mjs (specs/krate-demo-phase22 tasks.md T058; plan section 10, T22; spec "Rules of T22", SC-031).
// Run: node --test specs/krate-demo-phase22/evidence/trial.test.mjs
// Everything lies in a temporary folder. The planted `init`, `metadata` and `export-pack` run in this process, with the
// committed Profundum snapshot; each round starts the application's real `validate`. No plugin and no host.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after } from 'node:test';

import { abs, laneConfiguration, loadApp } from './lane-common.mjs';
import { main } from './trial.mjs';
import { incompleteMessage, PASTE_SENTENCE, requestText, SENTENCES } from './trial-rules.mjs';

const ROOT = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p22-trial-'));
after(() => fs.rmSync(ROOT, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
// Every folder that a command of a test could write to.
const ENV_DIR = path.join(ROOT, 'env');
fs.mkdirSync(ENV_DIR);
for (const name of ['APPDATA', 'LOCALAPPDATA', 'ProgramData', 'TEMP', 'TMP']) process.env[name] = ENV_DIR;

const app = await loadApp({
  'src/authoring/catalog.ts': ['buildCatalog', 'serializeCatalog'],
  'src/metadata/bundle-hash.ts': ['bundleSha256'],
  'src/metadata/views.ts': ['authoringView'],
  'src/validator/tables.ts': ['tables'],
  'tests/helpers/fixture-project.ts': ['buildFixtureProject'],
  'tests/helpers/type-demos.ts': ['typeDemo'],
});

const DATE = '2026-12-28';
const SEVEN = ['product_overview', 'full_feature_walkthrough', 'feature_deep_dive', 'preset_showcase', 'sound_design_tutorial',
  'promotional_clip', 'feature_update'];
const PACK = 'profundum-authoring-pack';
const SNAPSHOT = JSON.parse(fs.readFileSync(abs('apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json'), 'utf8'));
const { version: VERSION } = SNAPSHOT.plugin;   // 1.1.3.1

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
const MANUAL = fs.readFileSync(abs('specs/krate-demo-phase16/evidence/projects/profundum/manual.html'));
const GIVEN = { manualUrl: 'https://krateaudio.com/profundum/manual.html', manualSha256: sha256(MANUAL) };

const read = (dir, name) => fs.readFileSync(path.join(dir, name), 'utf8');
const readJson = (dir, name) => JSON.parse(read(dir, name));
function write(dir, name, value) {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof value === 'string' || Buffer.isBuffer(value) ? value : `${JSON.stringify(value, null, 2)}\n`);
  return file;
}
/** Changes a JSON file of a record in place. */
function edit(dir, name, change) {
  const value = readJson(dir, name);
  change(value);
  write(dir, name, value);
}

// ---- a planted place ------------------------------------------------------------------------------------------------

function plantPlace() {
  const root = fs.mkdtempSync(path.join(ROOT, 'case-'));
  const module = path.join(root, 'build', 'Profundum.vst3');
  // As the SDK writes it: with commas that JSON does not allow.
  write(module, 'Contents/Resources/moduleinfo.json', `{ "Name": "Profundum", "Version": "9.9.9", "Classes": [
    { "CID": "A", "Category": "Audio Module Class", "Name": "Profundum", "Version": "${VERSION}", "Snapshots": [ ], },
    { "CID": "B", "Category": "Component Controller Class", "Version": "8.8.8", }, ], }\n`);
  const place = { root, module, host: write(root, 'build/host.exe', 'host'), trialsDir: path.join(root, 'trials'),
    scratch: path.join(root, 'scratch') };
  fs.mkdirSync(place.trialsDir);
  return place;
}

/** The pack that export-pack writes, with only the files that the trial reads, and its listing. */
function plantPack(project, out, oldFile) {
  const bytes = fs.readFileSync(path.join(project, 'metadata', 'plugin-metadata.json'));
  const snapshot = JSON.parse(bytes);
  const files = { 'catalog.json': app.serializeCatalog(app.buildCatalog({
    view: app.authoringView(snapshot), tables: app.tables(snapshot), snapshotSha256: sha256(bytes),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    krateDemoVersion: '0.1.0', formatVersion: 1,
  })) };
  if (oldFile !== undefined) {
    const old = fs.readFileSync(oldFile);
    files['changes.json'] = `${JSON.stringify({ schemaVersion: 1, pluginId: snapshot.plugin.id,
      from: { pluginVersion: JSON.parse(old).plugin.version, snapshotSha256: sha256(old) },
      to: { pluginVersion: snapshot.plugin.version, snapshotSha256: sha256(bytes) }, changes: [] })}\n`;
  }
  for (const [name, text] of Object.entries(files)) write(path.join(out, PACK), name, text);
  return [`pack ${PACK}`, ...Object.entries(files)
    .map(([name, text]) => `file ${name} bytes=${Buffer.byteLength(text)} characters=${text.length} sha256=${sha256(text)}`), ''].join('\n');
}

/** Stands in for the command line. `calls` gets every argument list; the command `fail` ends with exit code 1. */
function plantedRun(calls, fail) {
  let made;
  return async (label, args) => {
    calls.push(args);
    const [command, project] = args;
    const option = (name) => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
    const ended = (exitCode, stdout, stderr) => ({ label, exitCode, timedOut: false, wallMs: 1, stdout, stderr });
    if (command === fail) return ended(1, '', `planted: ${command} failed\n`);
    if (command === 'export-pack') return ended(0, plantPack(project, option('--out'), option('--changes-from')), '');
    if (command === 'init') {
      const build = { pluginVersion: VERSION, bundleSha256: app.bundleSha256(option('--module')) };
      made = await app.buildFixtureProject(path.dirname(project), { record: 'none',
        snapshot: (own) => ({ ...SNAPSHOT, build: { ...own.build, ...build } }) });
      assert.equal(made.dir, project);
      for (const name of ['demo.json', 'metadata', 'validation']) fs.rmSync(path.join(project, name), { recursive: true, force: true });
    } else {
      assert.equal(command, 'metadata');
      made.writeArtifact('plugin-build', undefined, `${JSON.stringify({ schemaVersion: 1, ...made.snapshot().build }, null, 2)}\n`);
      made.writeSnapshot(made.snapshot());
      for (const kind of ['plugin-build', 'plugin-metadata']) await made.record(kind);
    }
    return ended(0, '', '');
  };
}

/** main() at a place: { code, lines, text, calls }. */
async function lane(place, argv, { fail, ...seams } = {}) {
  const lines = [];
  const calls = [];
  const { module, host, trialsDir, scratch } = place;
  const code = await main(argv, { say: (line) => lines.push(line), today: () => DATE, busy: () => null,
    run: plantedRun(calls, fail), module, host, trialsDir, scratch, ...seams });
  return { code, lines, text: lines.join('\n'), calls };
}

async function passes(place, argv, seams) {
  const result = await lane(place, argv, seams);
  assert.equal(result.code, 0, result.text);
  return result;
}

/** Exit 2 with the reason in the last line, nothing started and nothing written. */
async function refused(place, argv, pattern, seams) {
  const files = () => fs.readdirSync(place.root, { recursive: true }).sort();
  const before = files();
  const result = await lane(place, argv, seams);
  assert.equal(result.code, 2, result.text);
  assert.match(result.text, pattern);
  assert.deepEqual(result.calls, []);
  assert.deepEqual(files(), before);
}

const recordOf = (place, type, n = 1) => path.join(place.trialsDir, `${DATE}-profundum-phase22-${type}-${n}`);
async function started(type) {
  const place = plantPlace();
  await passes(place, ['start', type]);
  return { place, dir: recordOf(place, type) };
}

/** A valid file of the type with three segments, each with a wait for the voice and a note after it; then changed. */
function demoOf(type, change = () => {}) {
  const demo = JSON.parse(JSON.stringify(app.typeDemo(type, 360_000, 'used'))
    .replaceAll('filter.cutoff', 'macro.mass').replaceAll('example_synth', 'profundum').replaceAll('1.2.0.0', VERSION));
  assert.equal(demo.segments.length, 3);
  demo.provenance = { ...GIVEN, model: 'Example model 1' };
  change(demo);
  return demo;
}
const invalid = (type) => demoOf(type, (demo) => { demo.pluginId = 'another_synth'; });
/** The third segment only waits: its note no longer follows a wait for the voice. */
const twoUsedWaits = (type) => demoOf(type, (demo) => demo.segments[2].actions.forEach((a) => { delete a.untilNarrationEnds; }));

function round(place, dir, demo) {
  const reply = typeof demo === 'string' ? demo : `Here is the file.\n\n\`\`\`json\n${JSON.stringify(demo, null, 2)}\n\`\`\`\n`;
  return lane(place, ['round', dir, write(place.root, 'reply.txt', reply)]);
}
async function stored(place, dir, demo) {
  const result = await round(place, dir, demo);
  assert.equal(result.code, 0, result.text);
  return result.text;
}

/** The IDs of the checks that fail; the exit code and the last line must agree with them. */
async function failing(place, dir) {
  const { code, lines, text } = await lane(place, ['--check', dir]);
  const ids = lines.map((line) => /^FAIL (\w+):/.exec(line)?.[1]).filter((id) => id !== undefined);
  assert.equal(code, ids.length === 0 ? 0 : 1, text);
  assert.match(lines.at(-1), ids.length === 0 ? /^lane-t22: PASS (\d+)\/\1 checks$/ : new RegExp(`^lane-t22: FAIL ${ids.join(', ')} `));
  return ids;
}
/** The same for a copy of the record with one fault. */
async function failingWith(place, dir, fault) {
  const copy = path.join(fs.mkdtempSync(path.join(place.root, 'copy-')), path.basename(dir));
  fs.cpSync(dir, copy, { recursive: true });
  fault(copy);
  return failing(place, copy);
}

// ---- start ----------------------------------------------------------------------------------------------------------

test('start: the record, the calls and the request, character for character', async () => {
  const place = plantPlace();
  const { calls, text } = await passes(place, ['start', 'product_overview']);
  const dir = recordOf(place, 'product_overview');
  assert.deepEqual(fs.readdirSync(place.trialsDir), [path.basename(dir)]);
  assert.deepEqual(fs.readdirSync(dir).sort(), ['manual.html', 'pack-listing.txt', 'plugin-build.json', 'plugin-metadata.json',
    PACK, 'request.md', 'run-configuration.json', 'trial.json']);
  assert.equal(read(dir, 'request.md'), requestText({ ...GIVEN, type: 'product_overview' }));
  assert.ok(fs.readFileSync(path.join(dir, 'manual.html')).equals(MANUAL));
  assert.ok(fs.readFileSync(path.join(dir, 'run-configuration.json')).equals(await laneConfiguration()));

  assert.deepEqual(calls.map(([command]) => command), ['init', 'metadata', 'export-pack']);
  assert.ok(calls.every(([, project]) => project.startsWith(place.scratch)));
  assert.ok(!calls[2].includes('--changes-from'));
  const trial = readJson(dir, 'trial.json');
  assert.deepEqual([trial.schemaVersion, trial.type, trial.date, trial.attempt, trial.rounds], [1, 'product_overview', DATE, 1, []]);
  assert.ok(!('oldSnapshot' in trial));
  for (const word of [PACK, 'manual.html', 'request.md']) assert.ok(text.includes(word), word);

  // The attempts of a type are counted, whatever the date.
  await passes(place, ['start', 'product_overview'], { today: () => '2026-12-29' });
  await passes(place, ['start', 'preset_showcase']);
  assert.deepEqual(fs.readdirSync(place.trialsDir).sort(), [path.basename(dir), `${DATE}-profundum-phase22-preset_showcase-1`,
    '2026-12-29-profundum-phase22-product_overview-2'].sort());
});

test('start refuses: usage, an unknown type and a missing precondition', async (t) => {
  const place = plantPlace();
  for (const type of ['tutorial', 'short_feature_walkthrough', 'toString']) {
    await refused(place, ['start', type], new RegExp(`unknown type "${type}".*${SEVEN.join(', ')}`));
  }
  const old = write(place.root, 'old.json', SNAPSHOT);
  for (const type of SEVEN.slice(0, -1)) await refused(place, ['start', type, '--old-snapshot', old], /usage: .*feature_update/s);
  for (const argv of [[], ['go'], ['start'], ['start', 'feature_update', '--old-snapshot'], ['start', 'feature_update', old],
    ['start', '--old-snapshot', old], ['round', 'x'], ['--check'], ['--check', 'x', 'y'], ['round', 'x', 'y', '--file']]) {
    await refused(place, argv, /usage: /);
  }
  await refused(place, ['--check', path.join(place.root, 'none')], /none.*trial\.json/);
  await refused(place, ['round', path.join(place.root, 'none'), 'reply.txt'], /none.*trial\.json/);

  await t.test('no seed in the run configuration', async () => {
    const folder = path.join(place.root, 'configuration');
    const configuration = JSON.parse(await laneConfiguration());
    write(folder, 'run-configuration.json', { ...configuration, seeds: undefined });
    await refused(place, ['start', 'product_overview'], /no seeds.*network/, { configuration: () => laneConfiguration(folder) });
  });
  await refused(place, ['start', 'product_overview'], /busy: planted\.exe/, { busy: () => 'planted.exe' });
  fs.rmSync(place.host);
  await refused(place, ['start', 'product_overview'], /host\.exe is missing.*lane B22/);
});

test('start refuses an old snapshot that is no snapshot, of another plugin or not lower', async () => {
  const place = plantPlace();
  const changed = (change) => {
    const copy = structuredClone(SNAPSHOT);
    change(copy);
    return copy;
  };
  const cases = [
    ['{', /not JSON/],
    [changed((s) => { s.schemaVersion = 2; }), /version 2, this build reads 1/],
    [changed((s) => { delete s.build; }), /schema-invalid/],
    [changed((s) => { s.plugin.id = 'seraphis'; s.plugin.version = '1.0.0.0'; }), /of seraphis, not of profundum/],
    [SNAPSHOT, /1\.1\.3\.1 is not lower than 1\.1\.3\.1/],
    [changed((s) => { s.plugin.version = '1.1.10.0'; }), /1\.1\.10\.0 is not lower than 1\.1\.3\.1/],
  ];
  for (const [value, pattern] of cases) {
    await refused(place, ['start', 'feature_update', '--old-snapshot', write(place.root, 'old.json', value)], pattern);
  }
  await refused(place, ['start', 'feature_update', '--old-snapshot', path.join(place.root, 'none.json')], /none\.json/);
});

test('a step of start that fails gives exit 1 and leaves no record', async () => {
  const place = plantPlace();
  for (const fail of ['init', 'metadata', 'export-pack']) {
    const { code, lines } = await lane(place, ['start', 'product_overview'], { fail });
    assert.equal(code, 1);
    assert.match(lines.at(-1), new RegExp(`^lane-t22: FAIL: .*planted: ${fail} failed`));
    assert.deepEqual(fs.readdirSync(place.trialsDir), [], fail);
  }
  await passes(place, ['start', 'product_overview']);
  assert.ok(fs.existsSync(recordOf(place, 'product_overview')));
});

test('start feature_update: the pack is made from the old snapshot, and the record says which one', async () => {
  const place = plantPlace();
  const { calls } = await passes(place, ['start', 'feature_update']);
  const dir = recordOf(place, 'feature_update');
  const old = path.join(dir, 'old-snapshot.json');
  assert.deepEqual(calls[2].slice(-2), ['--changes-from', old]);
  assert.deepEqual(readJson(dir, 'trial.json').oldSnapshot, { origin: 'changed copy', sha256: sha256(fs.readFileSync(old)) });
  assert.equal(readJson(dir, 'old-snapshot.json').plugin.version, '1.1.3.0');

  const lower = structuredClone(SNAPSHOT);
  lower.plugin.version = '1.0.9.7';
  const real = write(place.root, 'real.json', lower);
  await passes(place, ['start', 'feature_update', '--old-snapshot', real]);
  const second = recordOf(place, 'feature_update', 2);
  assert.equal(read(second, 'old-snapshot.json'), fs.readFileSync(real, 'utf8'));
  assert.deepEqual(readJson(second, 'trial.json').oldSnapshot, { origin: 'real', sha256: sha256(fs.readFileSync(real)) });
});

// ---- rounds and the check -------------------------------------------------------------------------------------------

test('an in-depth trial: errors, another type, two waits, then a file that passes', async () => {
  const type = 'feature_deep_dive';
  const { place, dir } = await started(type);
  const message = (n) => read(dir, `rounds/${n}/message.txt`);
  write(dir, 'request.md', read(dir, 'request.md').replace('Tone:', 'Tone: calm, 50 % slower: really').replaceAll('\n', '\r\n'));

  // No round without exactly one json block.
  const none = await round(place, dir, 'Sorry, no file.\n');
  assert.equal(none.code, 2, none.text);
  assert.match(none.text, /holds 0 fenced json blocks/);
  assert.match(none.text, /Return the whole file in one fenced code block marked json/);
  assert.doesNotMatch(none.text, /record\.md/);
  assert.ok(!fs.existsSync(path.join(dir, 'rounds')));

  const first = await stored(place, dir, invalid(type));
  assert.equal(message(1), `${read(dir, 'rounds/1/report.txt')}\n${PASTE_SENTENCE}\n`);
  assert.ok(first.includes(message(1).trimEnd()), 'the next message is printed');
  assert.deepEqual(await failing(place, dir), ['bar', 'file']);

  const second = await stored(place, dir, demoOf('product_overview'));
  assert.equal(message(2), `${incompleteMessage([SENTENCES.type])}\n`);
  assert.ok(second.includes(SENTENCES.type));
  assert.deepEqual(await failing(place, dir), ['bar', 'file']);

  const third = await stored(place, dir, twoUsedWaits(type));
  assert.equal(message(3), `${incompleteMessage([SENTENCES.narrationWaits])}\n`);
  assert.ok(third.includes(SENTENCES.narrationWaits));
  assert.deepEqual(await failing(place, dir), ['bar', 'file']);

  const last = await stored(place, dir, demoOf(type));
  assert.match(last, /paste-backs: 3/);
  assert.ok(!fs.existsSync(path.join(dir, 'rounds/4/message.txt')));
  assert.deepEqual(await failing(place, dir), []);
  const closed = await round(place, dir, demoOf(type));
  assert.equal(closed.code, 2);
  assert.match(closed.text, /--check/);
  assert.equal(fs.readdirSync(path.join(dir, 'rounds')).length, 4);

  const append = (name, text) => (copy) => fs.appendFileSync(path.join(copy, name), text);
  const replace = (name, from, to) => (copy) => {
    assert.ok(read(copy, name).includes(from), `${name} has ${from}`);
    write(copy, name, read(copy, name).replace(from, () => to));
  };
  const faults = [
    ['replies', append('rounds/4/reply.txt', '\n')],
    ['replies', replace('rounds/2/reply.txt', 'Here is', 'Here was')],
    ['replies', replace('rounds/4/demo.json', 'Part 1', 'Part one')],
    // The reply edited together with its hash.
    ['replies', (copy) => {
      replace('rounds/4/reply.txt', 'Part 1', 'Part one')(copy);
      edit(copy, 'rounds/4/round.json', (r) => { r.replySha256 = sha256(read(copy, 'rounds/4/reply.txt')); });
    }],
    ['replies', append('rounds/3/message.txt', 'Use macro.mass.\n')],
    ['replies', (copy) => fs.rmSync(path.join(copy, 'rounds/1/message.txt'))],
    ['replies', replace('rounds/1/report.txt', 'another_synth', 'some_synth')],
    ['request', replace('request.md', 'Write one', 'Write a good')],
    ['request', replace('request.md', `Video type: ${type}`, 'Video type: product_overview')],
    ['request', replace('request.md', 'Musical style:', 'Musical style: use macro.mass')],
    ['request', append('request.md', 'Make it loud.\n')],
    ['record', append('manual.html', ' ')],
    ['record', append('plugin-metadata.json', ' ')],
    ['record', append(`${PACK}/catalog.json`, ' ')],
    ['record', append(`${PACK}/hint.md`, 'more')],
    ['record', (copy) => fs.rmSync(path.join(copy, 'pack-listing.txt'))],
  ];
  for (const [id, fault] of faults) {
    const ids = await failingWith(place, dir, fault);
    assert.ok(ids.includes(id), `${fault}: ${ids}`);
  }
  assert.deepEqual(await failingWith(place, dir, () => {}), [], 'the same record without a fault');
});

test('a file without the provenance of the request does not pass', async () => {
  const { place, dir } = await started('preset_showcase');
  await stored(place, dir, demoOf('preset_showcase', (demo) => { delete demo.provenance.model; }));
  assert.equal(read(dir, 'rounds/1/message.txt'), `${incompleteMessage([SENTENCES.provenance])}\n`);
  assert.deepEqual(await failing(place, dir), ['bar', 'file']);
  await stored(place, dir, demoOf('preset_showcase'));
  assert.deepEqual(await failing(place, dir), []);
});

test('a type that is not in-depth needs no wait for the voice', async () => {
  const { place, dir } = await started('promotional_clip');
  await stored(place, dir, demoOf('promotional_clip', (demo) => demo.segments
    .forEach((s) => s.actions.forEach((a) => { delete a.untilNarrationEnds; }))));
  assert.deepEqual(await failing(place, dir), []);
});

test('the bar: round 6 passes, round 7 does not', async () => {
  const { place, dir } = await started('product_overview');
  for (let n = 1; n <= 5; n++) {
    assert.doesNotMatch(await stored(place, dir, n % 2 === 1 ? invalid('product_overview') : demoOf('preset_showcase')), /misses the bar/);
  }
  const late = path.join(place.root, 'late', path.basename(dir));
  fs.cpSync(dir, late, { recursive: true });

  await stored(place, dir, demoOf('product_overview'));
  assert.deepEqual(await failing(place, dir), []);

  assert.match(await stored(place, late, demoOf('preset_showcase')), /misses the bar/);
  await stored(place, late, demoOf('product_overview'));
  assert.deepEqual(await failing(place, late), ['bar']);
});

test('a request that names a control of the plugin is refused before a round is stored', async () => {
  const { place, dir } = await started('product_overview');
  write(dir, 'request.md', read(dir, 'request.md').replace('Tone:', 'Tone: with macro.mass'));
  const { code, text } = await round(place, dir, demoOf('product_overview'));
  assert.equal(code, 2);
  assert.match(text, /request\.md.*macro\.mass/);
  assert.ok(!fs.existsSync(path.join(dir, 'rounds')));
});

test('feature_update: changes.json comes from the recorded old snapshot and names two versions', async () => {
  const { place, dir } = await started('feature_update');
  await stored(place, dir, demoOf('feature_update'));
  assert.deepEqual(await failing(place, dir), []);

  // The listing and its hash follow, so that only the content is wrong.
  const changes = (change) => (copy) => {
    const name = `${PACK}/changes.json`;
    const before = sha256(read(copy, name));
    edit(copy, name, change);
    write(copy, 'pack-listing.txt', read(copy, 'pack-listing.txt').replace(before, sha256(read(copy, name))));
    edit(copy, 'trial.json', (t) => { t.files['pack-listing.txt'] = sha256(read(copy, 'pack-listing.txt')); });
  };
  const trial = (change) => (copy) => edit(copy, 'trial.json', change);
  const faults = {
    'no origin': trial((t) => { delete t.oldSnapshot.origin; }),
    'another origin': trial((t) => { t.oldSnapshot.origin = 'made up'; }),
    'no old snapshot in trial.json': trial((t) => { delete t.oldSnapshot; }),
    'an old snapshot that was changed': (copy) => fs.appendFileSync(path.join(copy, 'old-snapshot.json'), ' '),
    'equal versions': changes((c) => { c.from.pluginVersion = c.to.pluginVersion; }),
    'another old snapshot': changes((c) => { c.from.snapshotSha256 = 'a1'.repeat(32); }),
    'version 2': changes((c) => { c.schemaVersion = 2; }),
  };
  for (const [name, fault] of Object.entries(faults)) assert.deepEqual(await failingWith(place, dir, fault), ['changes'], name);
  assert.deepEqual(await failingWith(place, dir, changes(() => {})), [], 'the same change of the files without a fault');
});

test('a project that is gone is made again, but not with another build', async () => {
  const { place, dir } = await started('product_overview');
  await stored(place, dir, invalid('product_overview'));
  fs.rmSync(place.scratch, { recursive: true });
  const added = write(place.module, 'Contents/added.txt', 'another build');
  const other = await round(place, dir, demoOf('product_overview'));
  assert.equal(other.code, 2);
  assert.match(other.text, /another build.*start a new trial/);
  assert.deepEqual(other.calls, []);

  fs.rmSync(added);
  const again = await round(place, dir, demoOf('product_overview'));
  assert.equal(again.code, 0, again.text);
  assert.deepEqual(again.calls.map(([command]) => command), ['init', 'metadata']);
  assert.deepEqual(await failing(place, dir), []);
});

test('an interrupted round is put right by the next command', async () => {
  const { place, dir } = await started('product_overview');
  await stored(place, dir, demoOf('preset_showcase'));
  const whole = ['trial.json', 'rounds/1/round.json', 'rounds/1/message.txt'].map((name) => [name, read(dir, name)]);
  // What runRound alone leaves of a valid file.
  fs.rmSync(path.join(dir, 'rounds/1/message.txt'));
  edit(dir, 'rounds/1/round.json', (r) => { delete r.lacking; });
  edit(dir, 'trial.json', (t) => { t.rounds = []; });
  assert.equal((await round(place, dir, 'no file\n')).code, 2);
  for (const [name, text] of whole) assert.equal(read(dir, name), text, name);
});
