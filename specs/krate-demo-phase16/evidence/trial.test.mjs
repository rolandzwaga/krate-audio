// Tests for trial.mjs (specs/krate-demo-phase16 tasks.md T031; plan section 3.10; spec SC-010 and SC-021).
// Run: node --test specs/krate-demo-phase16/evidence/trial.test.mjs
// Everything lives in a temporary folder: a planted repository, its trials and the scratch projects. The planted `init`,
// `metadata` and `export-pack` run in this process on the fixture plugin; each round starts the application's real
// `validate`. No plugin, no host, no git.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after } from 'node:test';

import { abs, buildProblems, loadApp, PHASE_TREE } from './lane-common.mjs';
import { demoLacking, fillRecord, invalidDemo, plantedDemo, plantTrial } from './planted-trial.mjs';
import { checkRecord, confirmationProblem, main, makeProject, settle } from './trial.mjs';
import * as trialRecord from './trial-record.mjs';
import { incompleteSentence, requestText } from './trial-rules.mjs';

const ROOT = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-trial-'));
after(() => fs.rmSync(ROOT, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
// Every folder that a command of a test could write to.
const ENV_DIR = path.join(ROOT, 'env');
fs.mkdirSync(ENV_DIR);
for (const name of ['APPDATA', 'LOCALAPPDATA', 'ProgramData', 'TEMP', 'TMP']) process.env[name] = ENV_DIR;

const app = await loadApp({
  'src/cli/export-pack.ts': ['exportPackCommand'],
  'src/metadata/bundle-hash.ts': ['bundleSha256'],
  'tests/helpers/authoring-fixtures.ts': ['AUTHORING_EXAMPLES_DIR'],
  'tests/helpers/fixture-project.ts': ['buildFixtureProject'],
});
const FIXTURE_DIR = 'apps/krate-demo/tests/fixtures/demo-files/fixture-reference';
const DATE = '2026-12-25';
const FEEDBACK = 'Bitte langsamer: "slower", please.\r\n';

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
const tempDir = () => fs.mkdtempSync(path.join(ROOT, 'case-'));
const read = (dir, name) => fs.readFileSync(path.join(dir, name), 'utf8');
const readJson = (dir, name) => JSON.parse(read(dir, name));
const write = (dir, name, value) => {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof value === 'string' || Buffer.isBuffer(value) ? value : `${JSON.stringify(value, null, 2)}\n`);
  return file;
};
const change = (dir, name, members) => write(dir, name, { ...readJson(dir, name), ...members });
const listing = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .map((e) => [path.join(e.parentPath, e.name), e.isFile() ? fs.readFileSync(path.join(e.parentPath, e.name), 'latin1') : 'folder']).sort());

// ---- a planted repository -------------------------------------------------------------------------------------------

const manualOf = (plugin) => Buffer.from(`\uFEFF<!DOCTYPE html>\r\n<h2 id="output-gain">Gain of ${plugin}</h2>\n`, 'utf8');
const B16 = (plugin) => `specs/krate-demo-phase16/evidence/records/lane-b16-${plugin}/result.json`;

/** Two plugins, each with its data file, manual, run configuration, bundle, host and lane B16's record. */
function plantRepo() {
  const root = tempDir();
  const repo = path.join(root, 'repo');
  fs.mkdirSync(path.join(root, 'trials'));
  for (const plugin of ['alpha', 'beta']) {
    const data = {
      schemaVersion: 1, plugin, bundle: `${PHASE_TREE}/${plugin}.vst3`, host: `${PHASE_TREE}/${plugin}-host.exe`,
      sidecar: `planted/${plugin}/metadata.json`, runConfiguration: `planted/${plugin}/run-configuration.json`,
      manual: { file: `planted/${plugin}/page.html`, url: `https://example.com/${plugin}/manual.html` },
      demoFile: null, trialRecord: null, segmentEdit: null, narrationEdit: null,
    };
    write(repo, `planted/${plugin}.json`, data);
    write(repo, data.manual.file, manualOf(plugin));
    write(repo, data.runConfiguration, { ...readJson(abs(FIXTURE_DIR), 'run-configuration.json'),
      seeds: [{ relativePath: `${plugin}/state.json`, content: '{"last": 0}\n', sessionStartKeys: ['last'] }] });
    const binaries = { host: data.host, plugin: `${data.bundle}/Contents/x86_64-win/${plugin}.vst3` };
    for (const [key, file] of Object.entries(binaries)) binaries[key] = { path: file, sha256: sha256(fs.readFileSync(write(repo, file, file))) };
    write(repo, B16(plugin), { schemaVersion: 1, lane: 'b16', plugin, head: 'a'.repeat(40), pass: true, binaries });
  }
  return { root, repo, trialsDir: path.join(root, 'trials'), scratch: path.join(root, 'scratch') };
}

/** Stands in for the command line: init, metadata and export-pack on the fixture plugin. `calls` gets what each one saw. */
function plantedCommands(calls, { fail, title } = {}) {
  const projects = new Map();
  return async (label, args, { env }) => {
    const [command, project] = args;
    const option = (name) => args[args.indexOf(name) + 1];
    const configuration = path.join(project, 'run-configuration.json');
    calls.push({ command, args, env, configuration: fs.existsSync(configuration) ? fs.readFileSync(configuration, 'utf8') : null });
    const ended = (exitCode, stdout = '', stderr = '') => ({ label, exitCode, timedOut: false, wallMs: 1, stdout, stderr });
    if (command === fail) return ended(1, '', `planted: ${command} failed\n`);
    if (command === 'init') {
      const wanted = readJson(abs(FIXTURE_DIR), 'plugin-metadata.json');
      wanted.presentation.schema.elements.push({ actions: ['highlight', 'clear_highlight'], id: 'controls.bypass_control',
        label: title ?? 'Bypass', parent: 'main.controls_tab', relatedParameters: ['output.bypass'], type: 'control' });
      // The pack holds one example of every action, and one of them loads this preset.
      wanted.authoring.presets.push({ id: 'preset.init', name: 'Init', category: 'Basic' });
      wanted.adapter.presets.push({ presetId: 'preset.init', path: path.join(ENV_DIR, 'Init.vstpreset'), sha256: '1'.repeat(64) });
      const build = { pluginVersion: wanted.build.pluginVersion, bundleSha256: app.bundleSha256(option('--module')) };
      const made = await app.buildFixtureProject(path.dirname(project), { record: 'none',
        snapshot: (own) => ({ ...wanted, build: { ...own.build, ...build } }) });
      assert.equal(made.dir, project);
      for (const name of ['demo.json', 'metadata', 'validation']) fs.rmSync(path.join(project, name), { recursive: true, force: true });
      projects.set(project, made);
      return ended(0);
    }
    const made = projects.get(project);
    if (command === 'metadata') {
      made.writeArtifact('plugin-build', undefined, `${JSON.stringify({ schemaVersion: 1, ...made.snapshot().build }, null, 2)}\n`);
      made.writeSnapshot(made.snapshot());
      for (const kind of ['plugin-build', 'plugin-metadata']) await made.record(kind);
      return ended(0);
    }
    const out = { stdout: '', stderr: '' };
    const io = { cwd: project, env: { ...process.env, ...env }, stdout: (s) => { out.stdout += s; }, stderr: (s) => { out.stderr += s; } };
    const code = await app.exportPackCommand(args.slice(1), io, { examplesRoot: app.AUTHORING_EXAMPLES_DIR });
    return ended(code, out.stdout, out.stderr);
  };
}

/** main() on the planted repository: { code, lines, text, calls }. */
async function trial({ repo, trialsDir, scratch }, argv, { planted, ...seams } = {}) {
  const lines = [];
  const calls = [];
  const run = plantedCommands(calls, planted);
  const code = await main(argv, {
    say: (line) => lines.push(line), repo, trialsDir, scratch, today: () => DATE, busy: () => null,
    makeProject: (project, options) => makeProject(project, options, run),
    // The real check of the record, on the planted binaries and without git.
    problems: (record) => buildProblems({ ...record, binaries: Object.fromEntries(Object.entries(record.binaries ?? {})
      .map(([key, b]) => [key, { ...b, path: path.join(repo, b.path) }])) }, { gitDiffQuiet: () => 0 }),
    ...seams,
  });
  return { code, lines, text: lines.join('\n'), calls };
}

async function passes(place, argv, seams) {
  const result = await trial(place, argv, seams);
  assert.equal(result.code, 0, result.text);
  return result;
}

// Exit 2, nothing started, nothing changed on disk, and the reason in the last line.
async function refused(place, argv, pattern, seams) {
  const before = listing(place.root);
  const result = await trial(place, argv, seams);
  assert.equal(result.code, 2, result.text);
  assert.match(result.lines.at(-1), /^lane-t16: refused: /);
  assert.match(result.lines.at(-1), pattern);
  assert.deepEqual(result.calls, []);
  assert.deepEqual(listing(place.root), before);
  return result;
}

const replyOf = (place, demo, name = 'reply.txt') => write(place.root, name,
  typeof demo === 'string' ? demo : `Here is the file.\n\n\`\`\`json\n${JSON.stringify(demo, null, 2)}\n\`\`\`\n`);
// A planted file for a trial that was given alpha's manual.
const forAlpha = (demo) => ({ ...demo, provenance: { ...demo.provenance, manualSha256: sha256(manualOf('alpha')) } });

// ---- start -------------------------------------------------------------------------------------------------------------

test('start: the record, and the project with its run configuration before metadata', async () => {
  const place = plantRepo();
  const { repo, trialsDir, scratch } = place;
  const first = await passes(place, ['start', 'planted/alpha.json']);
  const dir = path.join(trialsDir, `${DATE}-alpha-phase16-1`);
  assert.deepEqual(fs.readdirSync(trialsDir), [path.basename(dir)]);
  assert.deepEqual(fs.readdirSync(dir).sort(), ['fixture-authoring-pack', 'manual.html', 'pack-listing.txt', 'plugin-build.json',
    'plugin-metadata.json', 'request.md', 'run-configuration.json', 'trial.json']);

  const manual = manualOf('alpha');
  assert.ok(fs.readFileSync(path.join(dir, 'manual.html')).equals(manual), 'byte for byte');
  const manualUrl = 'https://example.com/alpha/manual.html';
  const configuration = read(repo, 'planted/alpha/run-configuration.json');
  assert.equal(read(dir, 'run-configuration.json'), configuration);
  assert.equal(read(dir, 'request.md'), requestText({ manualUrl, manualSha256: sha256(manual) }));
  assert.ok(read(dir, 'request.md').includes('a clearly visible change'));
  const stored = readJson(dir, 'trial.json');
  assert.equal(Object.keys(stored)[0], 'schemaVersion');
  assert.deepEqual(stored, {
    schemaVersion: 1, attempt: 1, date: DATE, plugin: 'alpha', packListingSha256: sha256(read(dir, 'pack-listing.txt')),
    manualSha256: sha256(manual), rounds: [], dataFile: 'planted/alpha.json', manualUrl, runConfigurationSha256: sha256(configuration),
  });

  const project = path.join(scratch, 'alpha', 'trial', '1', 'project');
  const at = (name) => path.join(repo, name);
  assert.deepEqual(first.calls.map((c) => c.args), [
    ['init', project, '--module', at(`${PHASE_TREE}/alpha.vst3`)],
    ['metadata', project, '--host', at(`${PHASE_TREE}/alpha-host.exe`), '--sidecar', at('planted/alpha/metadata.json')],
    ['export-pack', project, '--out', dir],
  ]);
  assert.deepEqual(first.calls.map((c) => c.configuration), [null, configuration, configuration]);
  for (const { env } of first.calls) for (const name of ['TEMP', 'TMP']) assert.ok(env[name].startsWith(scratch), `${name} ${env[name]}`);
  assert.match(first.text, /request\.md/);
  assert.match(first.text, /fixture-authoring-pack\//);

  const kept = listing(dir);
  await passes(place, ['start', 'planted/alpha.json']);
  assert.deepEqual(fs.readdirSync(trialsDir).map((name) => name.slice(-1)), ['1', '2']);
  assert.deepEqual(listing(dir), kept, 'the first attempt is not touched');
  await passes(place, ['start', 'planted/alpha.json'], { today: () => '2026-12-26' });
  assert.ok(fs.existsSync(path.join(trialsDir, '2026-12-26-alpha-phase16-3')), 'another date goes on counting: the number names the project');
});

test('a second data file with other values is followed by the same script', async () => {
  const place = plantRepo();
  await passes(place, ['start', 'planted/alpha.json']);
  const { calls } = await passes(place, ['start', 'planted/beta.json']);
  const dir = path.join(place.trialsDir, `${DATE}-beta-phase16-1`);
  assert.ok(fs.readFileSync(path.join(dir, 'manual.html')).equals(manualOf('beta')));
  assert.equal(readJson(dir, 'trial.json').manualUrl, 'https://example.com/beta/manual.html');
  assert.equal(readJson(dir, 'trial.json').dataFile, 'planted/beta.json');
  assert.equal(calls[1].configuration, read(place.repo, 'planted/beta/run-configuration.json'));
  assert.ok(calls[0].args[3].endsWith('beta.vst3') && calls[1].args[3].endsWith('beta-host.exe'));
});

test('start refused: nothing started and nothing written', async (t) => {
  const start = ['start', 'planted/alpha.json'];
  const configurationFile = 'planted/alpha/run-configuration.json';
  const cases = [
    ['no manual', /manual .*page\.html is missing/, ({ repo }) => fs.rmSync(path.join(repo, 'planted/alpha/page.html'))],
    ['no record of lane B16', /run lane B16 first/, ({ repo }) => fs.rmSync(path.join(repo, B16('alpha')))],
    ['a build that did not pass', /run lane B16 first .*did not pass/, ({ repo }) => change(repo, B16('alpha'), { pass: false })],
    ['a record of version 2', /schemaVersion 2, this script reads 1/, ({ repo }) => change(repo, B16('alpha'), { schemaVersion: 2 })],
    ['a changed host', /alpha-host\.exe \(host\) changed/, ({ repo }) => write(repo, `${PHASE_TREE}/alpha-host.exe`, 'another')],
    ['a record of another plugin', /about beta/, ({ repo }) => fs.copyFileSync(path.join(repo, B16('beta')), path.join(repo, B16('alpha')))],
    ['a build of another bundle', /another plugin or host/, ({ repo }) => change(repo, 'planted/alpha.json', { bundle: `${PHASE_TREE}/other.vst3` })],
    ['no run configuration', /run configuration .* missing/, ({ repo }) => fs.rmSync(path.join(repo, configurationFile))],
    ['one the application refuses', /run configuration .* invalid/, ({ repo }) => change(repo, configurationFile, { retries: 9 })],
    ['one without seeds', /no seeds/, ({ repo }) => change(repo, configurationFile, { seeds: undefined })],
    ['one without a usable seed', /sessionStartKeys/, ({ repo }) => change(repo, configurationFile, { seeds: [{ relativePath: 'a.json', content: '{}' }] })],
    ['one the rounds cannot be validated under', /"process"/, ({ repo }) => change(repo, configurationFile,
      { process: { ...readJson(repo, configurationFile).process, sampleRate: 96000 } })],
    ['a data file of version 2', /schemaVersion 2, this script reads 1/, ({ repo }) => change(repo, 'planted/alpha.json', { schemaVersion: 2 })],
  ];
  for (const [name, pattern, edit] of cases) {
    const place = plantRepo();
    edit(place);
    await t.test(name, () => refused(place, start, pattern));
  }
  const place = plantRepo();
  await refused(place, start, /busy: planted\.exe runs/, { busy: () => 'planted.exe runs' });
  write(place.trialsDir, `${DATE}-alpha-phase16-1/trial.json`, 'the user\'s');
  await refused(place, start, /already exists/, { attempt: 1 });
  await refused(place, ['start', write(place.root, 'outside.json', readJson(place.repo, 'planted/alpha.json'))], /outside the repository/);
});

test('usage', async () => {
  const place = plantRepo();
  for (const argv of [[], ['start'], ['go'], ['toString'], ['round'], ['round', 'a.txt', 'b.txt'], ['finish', 'x'], ['finish', '--with-sentence'],
    ['round', '--unknown'], ['round', 'a.txt', '--file'], ['finish', '--file', 'demo.json'], ['finish', '--trial'], ['start', 'planted/alpha.json', '--trial', 'x'], ['check']]) {
    await refused(place, argv, /usage: /);
  }
  await refused(place, ['finish'], /no trial of this phase/);
});

test('a step of start that fails removes the new folder, and the next start works', async () => {
  const place = plantRepo();
  for (const fail of ['init', 'metadata', 'export-pack']) {
    const { code, lines } = await trial(place, ['start', 'planted/alpha.json'], { planted: { fail } });
    assert.equal(code, 1);
    assert.match(lines.at(-1), new RegExp(`^lane-t16: FAIL: krate-demo ${fail} ended with exit code 1: planted: ${fail} failed$`));
    assert.deepEqual(fs.readdirSync(place.trialsDir), [], fail);
  }
  await passes(place, ['start', 'planted/alpha.json']);
  assert.deepEqual(fs.readdirSync(place.trialsDir), [`${DATE}-alpha-phase16-1`]);
});

// ---- a whole trial -----------------------------------------------------------------------------------------------------

test('a whole trial: rounds, a lost project, feedback, finish, confirm, --check', async () => {
  const place = plantRepo();
  await passes(place, ['start', 'planted/alpha.json']);
  const dir = path.join(place.trialsDir, `${DATE}-alpha-phase16-1`);
  write(dir, 'request.md', read(dir, 'request.md').replace('Approximate duration:', 'Approximate duration: about 8 seconds'));
  const message = (n) => read(dir, `rounds/${n}/message.txt`);
  const roundJson = (n) => readJson(dir, `rounds/${n}/round.json`);
  const round = (demo, ...options) => trial(place, ['round', replyOf(place, demo), ...options]);

  // A reply without exactly one block is no round, and the reminder is printed.
  const complete = forAlpha(plantedDemo());
  const block = `\`\`\`json\n${JSON.stringify(complete)}\n\`\`\`\n`;
  for (const [reply, count] of [['Sorry, no file.\n', 0], [`${block}\n${block}`, 2]]) {
    const record = listing(dir);
    const none = await round(reply);
    assert.equal(none.code, 2, none.text);
    assert.match(none.text, new RegExp(`holds ${count} fenced json blocks`));
    assert.match(none.text, /Return the whole file in one fenced code block marked json, and no other json block\./);
    assert.deepEqual(listing(dir), record);
  }

  const first = await round(forAlpha(invalidDemo()), '--with-sentence');
  assert.equal(first.code, 0, first.text);
  assert.match(first.text, /round 1 stored: \d+ errors/);
  assert.match(first.text, /send the LLM .*message\.txt, unchanged/);
  assert.ok(message(1).startsWith(read(dir, 'rounds/1/report.txt')));

  const second = await round(forAlpha(demoLacking(3, 5)));
  assert.equal(second.code, 0, second.text);
  assert.equal(message(2), `${incompleteSentence([3, 5])}\n`);
  assert.deepEqual([roundJson(2).polish, roundJson(2).missing], [false, [3, 5]]);
  assert.match(second.text, /valid, missing points 3, 5/);
  assert.match(second.text, /send the LLM .*message\.txt, unchanged/);
  assert.doesNotMatch(second.text, /continue|finish/, 'not runRound\'s next step');
  await refused(place, ['finish'], /round 2 is not complete: missing points 3, 5/);
  await refused(place, ['confirm'], /round 2 is not complete/);

  // The project is gone: the same steps again, the run configuration before metadata.
  const scratch = path.join(place.scratch, 'alpha', 'trial', '1');
  const bundle = path.join(place.repo, PHASE_TREE, 'alpha.vst3', 'Contents', 'x86_64-win', 'alpha.vst3');
  const bytes = fs.readFileSync(bundle);
  fs.rmSync(scratch, { recursive: true });
  fs.writeFileSync(bundle, 'another build');
  await refused(place, ['round', replyOf(place, complete)], /another build than the trial's/);
  fs.writeFileSync(bundle, bytes);
  const third = await round(complete);
  assert.equal(third.code, 0, third.text);
  assert.deepEqual(third.calls.map((c) => [c.command, c.configuration]), [['init', null], ['metadata', read(dir, 'run-configuration.json')]]);
  assert.match(third.text, /round 3 stored: valid, complete/);
  assert.match(third.text, /paste-backs to the first complete round: 2/);
  assert.match(third.text, /finish.*feedback/);
  assert.equal(roundJson(3).polish, false);
  assert.ok(!fs.existsSync(path.join(dir, 'rounds/3/message.txt')));
  await refused(place, ['round', replyOf(place, complete)], /round 3 is complete and nothing was sent back/);

  await passes(place, ['finish']);
  await passes(place, ['confirm']);
  assert.ok('confirmation' in readJson(dir, 'trial.json'));

  // Feedback after finish: the bytes as they are, the finished state and the confirmation gone, the next round is polish.
  const given = await passes(place, ['feedback', write(place.root, 'feedback.txt', FEEDBACK)]);
  assert.match(given.text, /finish and confirm are needed once more/);
  assert.equal(message(3), FEEDBACK);
  assert.equal(roundJson(3).feedback, true);
  assert.deepEqual(['finishedAt', 'confirmation'].filter((m) => m in readJson(dir, 'trial.json')), []);
  await refused(place, ['finish'], /round 3 was answered with feedback/);
  await refused(place, ['confirm'], /round 3 was answered with feedback/);

  const slower = structuredClone(complete);
  slower.title = 'A slower one';
  const fourth = await round(slower);
  assert.equal(fourth.code, 0, fourth.text);
  assert.deepEqual(fourth.calls, [], 'the project is still there');
  assert.match(fourth.text, /round 4 stored \(polish round/);
  assert.match(fourth.text, /paste-backs to the first complete round: 2/);
  assert.deepEqual(readJson(dir, 'trial.json').rounds.map((r) => r.polish), [false, false, false, true]);

  const finished = await passes(place, ['finish']);
  assert.ok(finished.lines.includes('Paste-backs: 2'), finished.text);
  assert.ok(finished.lines.includes('| Video type / demoType | short_feature_walkthrough | short_feature_walkthrough |'));
  assert.ok(finished.lines.includes('| Approximate duration / targetDurationMs | about 8 seconds | 7500 |'));
  fillRecord(dir);

  const open = await trial(place, ['--check']);
  assert.equal(open.code, 1);
  assert.match(open.text, /no confirmation of the last round/);
  assert.match(open.lines.at(-1), /^lane-t16: FAIL record /);

  const confirmed = await passes(place, ['confirm']);
  // The outline of FR-002: title, purpose and duration of each segment, the durations as the validator resolved them.
  const { outline } = readJson(dir, 'rounds/4/validation-report.json');
  assert.equal(outline.length, slower.segments.length);
  for (const [i, { title, purpose }] of slower.segments.entries()) {
    assert.ok(outline[i].durationMs > 0, title);
    assert.ok(confirmed.lines.includes(`  ${i + 1}. ${title} (${outline[i].durationMs} ms): ${purpose}`), confirmed.text);
  }
  for (const { text } of slower.narration) assert.ok(confirmed.text.includes(text), text);
  const { demoSha256, at } = readJson(dir, 'trial.json').confirmation;
  assert.equal(demoSha256, sha256(fs.readFileSync(path.join(dir, 'rounds/4/demo.json'))));
  assert.ok(Math.abs(Date.now() - Date.parse(at)) < 60_000, at);

  const before = listing(place.root);
  const checked = await passes(place, ['--check']);
  assert.ok(checked.lines.includes('paste-backs: 2'), checked.text);
  assert.equal(checked.lines.at(-1), 'lane-t16: PASS 1/1 checks');
  assert.deepEqual(listing(place.root), before, 'the check writes nothing');
});

test('a file the LLM saved itself: stored with its reply, and only when the reply has no block', async () => {
  const place = plantRepo();
  await passes(place, ['start', 'planted/alpha.json']);
  const dir = path.join(place.trialsDir, `${DATE}-alpha-phase16-1`);
  write(dir, 'request.md', read(dir, 'request.md').replace('Approximate duration:', 'Approximate duration: about 8 seconds'));
  const demo = `${JSON.stringify(forAlpha(plantedDemo()), null, 1)}\n`;
  const saved = write(place.root, 'saved/demo.json', demo);
  const said = 'The demo is saved as demo.json.\n';

  await refused(place, ['round', replyOf(place, forAlpha(plantedDemo())), '--file', saved], /holds a json block/);
  await refused(place, ['round', replyOf(place, said), '--file', path.join(place.root, 'gone.json')], /gone\.json missing/);

  const stored = await passes(place, ['round', replyOf(place, said), '--file', saved]);
  assert.match(stored.text, /round 1 stored: valid, complete/);
  assert.equal(read(dir, 'rounds/1/reply.txt'), said);
  assert.equal(read(dir, 'rounds/1/demo.json'), demo);
  assert.equal(readJson(dir, 'rounds/1/round.json').savedFile, true);

  // The check says nothing about the reply; without the marker it does.
  const check = async () => (await trial(place, ['--check'])).text;
  assert.doesNotMatch(await check(), /reply\.txt/);
  const { savedFile, ...unmarked } = readJson(dir, 'rounds/1/round.json');
  assert.equal(savedFile, true);
  write(dir, 'rounds/1/round.json', unmarked);
  assert.match(await check(), /round 1: reply\.txt holds 0 json blocks/);
});

test('the project made again has other metadata: refused, and no round is stored', async () => {
  const place = plantRepo();
  await passes(place, ['start', 'planted/alpha.json']);
  const dir = path.join(place.trialsDir, `${DATE}-alpha-phase16-1`);
  const record = listing(dir);
  fs.rmSync(place.scratch, { recursive: true });
  const { code, lines } = await trial(place, ['round', replyOf(place, plantedDemo())], { planted: { title: 'Another label' } });
  assert.equal(code, 2);
  assert.match(lines.at(-1), /other plugin metadata than the trial's/);
  assert.deepEqual(listing(dir), record);
});

// ---- the commands on planted records --------------------------------------------------------------------------------------

const INVALID = { demo: invalidDemo() };
const INCOMPLETE = { demo: demoLacking(5) };
const COMPLETE = { demo: plantedDemo() };

test('feedback refused: before the bar, after an incomplete or invalid round, or empty', async (t) => {
  for (const [name, rounds, pattern] of [
    ['no complete round yet', [INCOMPLETE], /round 1 is not complete: missing points 5/],
    ['an invalid first round', [INVALID], /round 1 is not complete: \d+ errors/],
    ['an incomplete polish round', [{ ...COMPLETE, feedback: FEEDBACK }, INCOMPLETE], /round 2 is not complete: missing points 5/],
    ['an invalid polish round', [{ ...COMPLETE, feedback: FEEDBACK }, INVALID], /round 2 is not complete: \d+ errors/],
  ]) {
    const place = plantRepo();
    await plantTrial(place.trialsDir, { rounds, finished: false });
    const file = write(place.root, 'feedback.txt', FEEDBACK);
    await t.test(name, () => refused(place, ['feedback', file], pattern));
  }
  const place = plantRepo();
  await plantTrial(place.trialsDir, { rounds: [COMPLETE] });
  await refused(place, ['feedback', write(place.root, 'empty.txt', '')], /empty/);
  await refused(place, ['feedback', write(place.root, 'blank.txt', ' \r\n')], /empty/);
  await refused(place, ['feedback', path.join(place.root, 'no-such.txt')], /no-such\.txt/);
});

test('round 6 without a complete file: the trial misses the bar', async () => {
  const place = plantRepo();
  await passes(place, ['start', 'planted/alpha.json']);
  const planted = await plantTrial(path.join(place.root, 'planted'), { rounds: Array.from({ length: 5 }, () => INVALID), finished: false });
  const dir = path.join(place.trialsDir, `${DATE}-alpha-phase16-1`);
  fs.cpSync(path.join(planted, 'rounds'), path.join(dir, 'rounds'), { recursive: true });
  const sixth = await passes(place, ['round', replyOf(place, forAlpha(demoLacking(5)))]);
  assert.match(sixth.text, /misses the bar \(round 6\)/);
  assert.doesNotMatch(sixth.text, /send the LLM/);
});

test('which trial: the newest, the one named, and two plugins of one date', async () => {
  const place = plantRepo();
  const planted = await plantTrial(place.trialsDir, { rounds: [COMPLETE] });
  const as = (name) => fs.cpSync(planted, path.join(place.trialsDir, name), { recursive: true });
  as('2026-12-24-beta-phase16-3');
  as('2026-12-25-alpha-phase16-10');
  as('2026-12-25-alpha-phase16-9');
  as('2026-12-26-alpha-phase8-1');
  const newest = await passes(place, ['--check']);
  assert.ok(newest.lines[0].endsWith('2026-12-25-alpha-phase16-10'), newest.lines[0]);
  const named = await passes(place, ['--check', '--trial', planted]);
  assert.ok(named.lines[0].endsWith(path.basename(planted)), named.lines[0]);

  as('2026-12-25-beta-phase16-1');
  for (const command of ['--check', 'finish', 'confirm']) await refused(place, [command], /more than one trial of 2026-12-25: .*--trial/);
  await passes(place, ['--trial', path.join(place.trialsDir, '2026-12-25-beta-phase16-1'), '--check']);
});

test('versions: a trial of another version is refused by every command, both versions named', async () => {
  const place = plantRepo();
  const dir = await plantTrial(place.trialsDir, { rounds: [COMPLETE] });
  const reply = replyOf(place, plantedDemo());
  for (const [schemaVersion, found] of [[undefined, '\\(none\\)'], [2, '2']]) {
    change(dir, 'trial.json', { schemaVersion });
    for (const argv of [['round', reply], ['feedback', reply], ['finish'], ['confirm'], ['--check']]) {
      await refused(place, argv, new RegExp(`schemaVersion ${found}, this script reads 1`));
    }
  }
});

test('the functions of the record are exported here too', () => {
  assert.deepEqual([settle, checkRecord, confirmationProblem], [trialRecord.settle, trialRecord.checkRecord, trialRecord.confirmationProblem]);
});

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a file for ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['trial.mjs', 'trial.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(new URL(file, import.meta.url), 'utf8')), [], file);
  }
});
