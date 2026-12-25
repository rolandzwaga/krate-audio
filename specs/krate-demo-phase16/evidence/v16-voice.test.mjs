// Tests for v16-voice.mjs (specs/krate-demo-phase16 tasks.md T032; spec SC-021's V16 case and SC-022).
// Run: node --test specs/krate-demo-phase16/evidence/v16-voice.test.mjs
// Planted trial records, projects and voice folders in the OS temporary folder. The application's two commands are played by
// a double, except in the case that starts the real `narration-script`. No host, no FFmpeg, no real voice file.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { abs, headCommit, loadApp } from './lane-common.mjs';
import { plantedDemo, plantTrial } from './planted-trial.mjs';
import { main, runApplication } from './v16-voice.mjs';

const app = await loadApp({ 'src/narration/script.ts': ['buildScript'], 'tests/helpers/fixture-project.ts': ['buildFixtureProject'] });

const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
function writeFile(file, content) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' || Buffer.isBuffer(content) ? content : `${JSON.stringify(content, null, 2)}\n`);
}
function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-v16-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}
// Every file below `dir` with its content, by relative path; links are not followed.
const tree = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .filter((d) => d.isFile()).map((d) => path.join(d.parentPath, d.name))
  .map((file) => [path.relative(dir, file).replaceAll('\\', '/'), fs.readFileSync(file, 'utf8')]));

const RAMP = 'gain_ramp_voice';
const SWEEP = 'gain_sweep_voice';
const NEW_TEXT = 'Now the Gain sweeps while two notes hold.';
const changedDemo = () => plantedDemo((demo) => { demo.narration[1].text = NEW_TEXT; });
const VOICES = { [`${RAMP}.wav`]: 'the ramp, spoken', [`${SWEEP}.WAV`]: 'the sweep, spoken' };

// A planted repository and temporary folder with a finished trial of `plugin`, its project, its data file and a voice folder.
async function plant(t, { plugin = 'alpha', dir = tempDir(t), ...trial } = {}) {
  const p = {
    dir, plugin, repoRoot: path.join(dir, 'repository'), scratch: path.join(dir, 'tmp', 'phase'), voices: path.join(dir, 'My Voices', 'takes'),
    lines: [], calls: [],
  };
  p.data = path.join(p.repoRoot, `acceptance-${plugin}.json`);
  p.recordFile = path.join(p.repoRoot, `specs/krate-demo-phase16/evidence/records/lane-v16-${plugin}/record.json`);
  p.project = path.join(p.scratch, plugin, 'trial', '1', 'project');
  p.out = path.join(p.scratch, plugin, 'lane-v16');
  p.plantTrial = async (options) => {
    const trials = path.join(p.repoRoot, 'trials');
    fs.rmSync(trials, { recursive: true, force: true });
    fs.mkdirSync(trials, { recursive: true });
    p.trial = await plantTrial(trials, { plugin, ...options });
    const rounds = path.join(p.trial, 'rounds');
    p.demoFile = path.join(rounds, String(fs.readdirSync(rounds).length), 'demo.json');
    writeFile(path.join(p.project, 'demo.json'), fs.readFileSync(p.demoFile));
    const relative = (file) => path.relative(p.repoRoot, file).replaceAll('\\', '/');
    writeFile(p.data, {
      schemaVersion: 1, plugin, bundle: 'build/Planted.vst3', host: 'build/host.exe', sidecar: 'planted/metadata.json',
      runConfiguration: 'planted/run-configuration.json', manual: { file: 'planted/manual.html', url: 'https://example.com/m.html' },
      demoFile: relative(p.demoFile), trialRecord: relative(p.trial),
      segmentEdit: { segmentId: 'gain_ramp', actionIndex: 1, member: 'value', value: 0.5 },
      narrationEdit: { narrationId: RAMP, text: 'Another text.' },
    });
  };
  await p.plantTrial(trial);
  for (const [name, content] of Object.entries(VOICES)) writeFile(path.join(p.voices, name), content);
  p.voice = (name, content) => writeFile(path.join(p.voices, name), content);
  p.record = () => readJson(p.recordFile);
  p.run = (argv, seams = {}) => {
    p.lines.length = 0;
    p.calls.length = 0;
    return main(argv, { say: (line) => p.lines.push(line), repoRoot: p.repoRoot, scratch: p.scratch, application: double(p), ...seams });
  };
  p.prepare = (seams) => p.run(['prepare', p.data], seams);
  p.check = (folder = p.voices, seams) => p.run(['check', p.data, folder], seams);
  return p;
}

// The application's two commands: the same files, and the folder's path in the output, as an error of it could have it.
function double(p, { exitCode = 0, skip = [] } = {}) {
  return (label, args, { cwd }) => {
    p.calls.push(args);
    const [command, projectDir, option, value] = args;
    const demo = readJson(path.join(projectDir, 'demo.json'));
    if (exitCode === 0 && command === 'narration-script') {
      assert.equal(option, '--out');
      writeFile(path.join(value, 'narration-script.json'), app.buildScript(demo, undefined, { krateDemo: '0.1.0' }));
    }
    if (command === 'import-voice') assert.equal(option, '--from');
    if (exitCode === 0 && command === 'import-voice') {
      const from = path.resolve(cwd, value);
      for (const { id, text } of demo.narration.filter((n) => !skip.includes(n.id))) {
        const name = fs.readdirSync(from).find((n) => path.parse(n).name === id);
        writeFile(path.join(projectDir, 'voice', `${id}.json`), {
          schemaVersion: 1, narrationSegmentId: id,
          wav: { sha256: 'a'.repeat(64), frames: 96000, channels: 1, sampleRate: 48000, durationMs: 2000 },
          measured: { leadingSilenceMs: 0, trailingSilenceMs: 0, peakDbfs: -6 },
          source: { fileName: name, sha256: sha256(fs.readFileSync(path.join(from, name))), container: 'wav', codec: 'pcm_s16le' },
          textSha256: sha256(text), tools: { ffmpeg: 'ffmpeg version 0', krateDemo: '0.1.0' },
        });
      }
    }
    return { label, exitCode, timedOut: false, wallMs: 1, stdout: `${command} in ${cwd}\n`,
      stderr: exitCode === 0 ? '' : `planted failure at ${cwd.replaceAll('\\', '/').toUpperCase()}\n` };
  };
}

// Exit 2, the reason in the last line, the application not started and not one file other than before.
async function refused(p, argv, pattern) {
  const before = tree(p.dir);
  assert.equal(await p.run(argv), 2, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-v16: refused: /);
  assert.match(p.lines.at(-1), pattern);
  assert.deepEqual(p.calls, []);
  assert.deepEqual(tree(p.dir), before);
}
const bothRefused = async (p, pattern) => {
  await refused(p, ['prepare', p.data], pattern);
  await refused(p, ['check', p.data, p.voices], pattern);
};

// Exit 1 with exactly these failed checks, the record as it was. Gives the output.
async function failed(p, ids, seams) {
  const before = fs.existsSync(p.recordFile) ? fs.readFileSync(p.recordFile, 'utf8') : null;
  assert.equal(await p.check(p.voices, seams), 1, p.lines.join('\n'));
  assert.match(p.lines.at(-1), new RegExp(`^lane-v16: FAIL ${ids.join(', ')} \\(`));
  assert.equal(fs.existsSync(p.recordFile) ? fs.readFileSync(p.recordFile, 'utf8') : null, before);
  const output = p.lines.join('\n');
  assert.doesNotMatch(output, /My Voices/i);
  return output;
}

// The file prepare writes for the user to read from.
const asked = (p) => [...fs.readFileSync(path.join(p.out, 'to-record.txt'), 'utf8').matchAll(/^File: (\S+)\.wav$/gm)].map((m) => m[1]);

// ---- preconditions ----------------------------------------------------------------------------------------------------

test('no confirmation, one for another demo.json, a data file with another demo file: both commands refuse', async (t) => {
  const p = await plant(t, { confirmation: false });
  await bothRefused(p, /no confirmation of the last round/);

  const trialFile = path.join(p.trial, 'trial.json');
  const trial = readJson(trialFile);
  writeFile(trialFile, { ...trial, confirmation: { demoSha256: 'b'.repeat(64), at: '2026-12-25T12:05:00.000Z' } });
  await bothRefused(p, /the confirmation is for another demo\.json/);

  writeFile(trialFile, { ...trial, confirmation: { demoSha256: sha256(fs.readFileSync(p.demoFile)), at: '2026-12-25T12:05:00.000Z' } });
  assert.equal(await p.prepare(), 0, p.lines.join('\n')); // the confirmation was all that was missing
  writeFile(path.join(p.repoRoot, 'another.json'), changedDemo());
  const data = readJson(p.data);
  writeFile(p.data, { ...data, demoFile: 'another.json' });
  await bothRefused(p, /another\.json is not the confirmed demo\.json/);
  writeFile(p.data, { ...data, demoFile: null });
  await bothRefused(p, /demoFile still null/);
  writeFile(p.data, { ...data, schemaVersion: 2 });
  await bothRefused(p, /schemaVersion 2, this script reads 1/);
  writeFile(p.data, { ...data, plugin: 'beta' });
  await bothRefused(p, /is a trial of alpha, the data file is about beta/);
});

test('the trial\'s project: gone, or with another demo.json, is refused', async (t) => {
  const p = await plant(t);
  writeFile(path.join(p.project, 'demo.json'), changedDemo());
  await bothRefused(p, /project does not hold the confirmed demo\.json/);
  fs.rmSync(p.project, { recursive: true });
  await bothRefused(p, /project does not hold the confirmed demo\.json/);
});

test('usage: exit 2, and no argument is repeated', async (t) => {
  const p = await plant(t);
  for (const argv of [[], ['prepare'], ['prepare', p.data, p.voices], ['check', p.data], ['check', p.voices, p.data],
    ['check', p.data, p.voices, 'more'], ['import', p.data], [p.data, p.voices]]) {
    await refused(p, argv, /usage: /);
    assert.doesNotMatch(p.lines.join('\n'), /My Voices/i);
  }
});

test('an earlier record of version 2 is refused with both versions', async (t) => {
  const p = await plant(t);
  assert.equal(await p.check(), 0, p.lines.join('\n'));
  writeFile(p.recordFile, { ...p.record(), schemaVersion: 2 });
  await bothRefused(p, /schemaVersion 2, this script reads 1/);
});

test('refused folders: missing, a file, inside the repository or the temporary folder, a junction into either', async (t) => {
  const p = await plant(t);
  const check = (folder, pattern) => refused(p, ['check', p.data, folder], pattern);
  await check(path.join(p.dir, 'My Voices', 'missing'), /no such folder/);
  await check(path.join(p.voices, `${RAMP}.wav`), /no such folder/);
  for (const [name, root] of [['the repository', p.repoRoot], ['the temporary folder', path.dirname(p.scratch)]]) {
    const inside = path.join(root, 'voices');
    fs.cpSync(p.voices, inside, { recursive: true });
    const link = path.join(p.dir, `link to ${path.basename(root)}`);
    fs.symlinkSync(root, link, 'junction');
    for (const folder of [inside, inside.toUpperCase(), root, path.join(link, 'voices')]) {
      await check(folder, new RegExp(`inside ${name}`));
    }
  }
  // A folder whose name only starts like a root is not inside it.
  const beside = `${p.repoRoot}-voices`;
  fs.cpSync(p.voices, beside, { recursive: true });
  assert.equal(await p.check(beside), 0, p.lines.join('\n'));
});

// ---- prepare ----------------------------------------------------------------------------------------------------------

test('prepare: every entry on the first run, exactly the changed one after a record, none when nothing changed', async (t) => {
  const p = await plant(t);
  assert.equal(await p.prepare(), 0, p.lines.join('\n'));
  assert.deepEqual(p.calls, [['narration-script', p.project, '--out', p.out]]);
  assert.match(p.lines.at(-1), /^lane-v16: PASS 1\/1 checks$/);
  assert.deepEqual(asked(p), [RAMP, SWEEP]);
  assert.ok(!fs.existsSync(p.recordFile));

  assert.equal(await p.check(), 0, p.lines.join('\n'));
  assert.equal(await p.prepare(), 0);
  assert.deepEqual(asked(p), []);

  // Content feedback after the confirmation: the same trial, a second round with one other text.
  await p.plantTrial({ rounds: [{ demo: plantedDemo(), feedback: 'Say it shorter.\n' }, { demo: changedDemo() }] });
  const record = fs.readFileSync(p.recordFile, 'utf8');
  assert.equal(await p.prepare(), 0, p.lines.join('\n'));
  assert.deepEqual(asked(p), [SWEEP]);
  const output = p.lines.join('\n');
  assert.deepEqual(p.lines.filter((l) => l.startsWith('record ')), [`record ${SWEEP}.wav: ${NEW_TEXT}`]);
  assert.match(output, new RegExp(`^keep ${RAMP}\\.wav$`, 'm'));
  assert.match(output, new RegExp(`^replace or remove ${SWEEP}\\.WAV`, 'm'));
  assert.ok(fs.readFileSync(path.join(p.out, 'to-record.txt'), 'utf8').includes(NEW_TEXT));
  assert.equal(fs.readFileSync(p.recordFile, 'utf8'), record);
});

test('prepare: an ID that changed is asked for, with the text it had', async (t) => {
  const p = await plant(t);
  assert.equal(await p.check(), 0, p.lines.join('\n'));
  const record = p.record();
  record.files[0].narrationId = 'earlier_id';
  writeFile(p.recordFile, record);
  assert.equal(await p.prepare(), 0);
  assert.deepEqual(asked(p), [RAMP]);
});

test('prepare: the application fails, exit 1', async (t) => {
  const p = await plant(t);
  assert.equal(await p.prepare({ application: double(p, { exitCode: 1 }) }), 1);
  assert.match(p.lines.at(-1), /^lane-v16: FAIL script /);
  assert.ok(!fs.existsSync(path.join(p.out, 'to-record.txt')));
});

// ---- check ------------------------------------------------------------------------------------------------------------

test('check: one accepted file per entry gives the record', async (t) => {
  const p = await plant(t);
  p.voice('notes.txt', 'ignored');
  p.voice('narration-script.txt', 'ignored');
  const before = tree(p.voices);
  assert.equal(await p.check(), 0, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-v16: PASS 4\/4 checks$/);
  assert.equal(p.calls.length, 1);
  assert.deepEqual(p.calls[0].slice(0, 2), ['import-voice', p.project]);
  assert.deepEqual(tree(p.voices), before);
  const [ramp, sweep] = readJson(p.demoFile).narration;
  const entry = (narration, name, kept) => ({ narrationId: narration.id, text: narration.text, name,
    bytes: VOICES[name].length, sha256: sha256(VOICES[name]), durationMs: 2000, kept });
  const wanted = {
    schemaVersion: 1, lane: 'v16', plugin: 'alpha', head: headCommit(), demoSha256: sha256(fs.readFileSync(p.demoFile)),
    trialRecord: readJson(p.data).trialRecord, pass: true,
    files: [entry(ramp, `${RAMP}.wav`, false), entry(sweep, `${SWEEP}.WAV`, false)],
  };
  assert.deepEqual(p.record(), wanted);
  assert.deepEqual(Object.keys(p.record()), Object.keys(wanted));

  // The same files again are the kept ones.
  assert.equal(await p.check(), 0);
  assert.deepEqual(p.record().files.map((f) => f.kept), [true, true]);
});

test('check: a missing file, two for one entry, unknown names: each named, the application not started', async (t) => {
  const p = await plant(t);
  fs.rmSync(path.join(p.voices, `${SWEEP}.WAV`));
  assert.match(await failed(p, [`file.${SWEEP}`, 'voices']), /"problem":"no file"/);
  p.voice(`${SWEEP}.aiff`, 'an unknown extension');
  assert.match(await failed(p, [`file.${SWEEP}`, 'files.refused', 'voices']), new RegExp(`${SWEEP}\\.aiff`));
  fs.rmSync(path.join(p.voices, `${SWEEP}.aiff`));
  p.voice(`${SWEEP}.wav`, VOICES[`${SWEEP}.WAV`]);

  p.voice(`${RAMP}.mp3`, 'a second one');
  const two = await failed(p, [`file.${RAMP}`, 'voices']);
  for (const name of [`${RAMP}.mp3`, `${RAMP}.wav`]) assert.ok(two.includes(name), two);
  fs.rmSync(path.join(p.voices, `${RAMP}.mp3`));

  for (const name of ['another.wav', 'Gain_Ramp_Voice.flac']) { // no entry has this ID, or not in this letter case
    p.voice(name, 'x');
    assert.ok((await failed(p, ['files.refused', 'voices'])).includes(name));
    fs.rmSync(path.join(p.voices, name));
  }
  assert.deepEqual(p.calls, []);
  assert.equal(await p.check(), 0, p.lines.join('\n'));
});

test('check after a change of one text: the kept file has its recorded hash, the other is a new one', async (t) => {
  const p = await plant(t);
  assert.equal(await p.check(), 0, p.lines.join('\n'));
  await p.plantTrial({ rounds: [{ demo: plantedDemo(), feedback: 'Say it shorter.\n' }, { demo: changedDemo() }] });

  assert.match(await failed(p, [`file.${SWEEP}`, 'voices']), new RegExp(`${SWEEP}\\.WAV.*earlier text`));
  p.voice(`${SWEEP}.WAV`, 'the new sweep, spoken');
  p.voice(`${RAMP}.wav`, 'the ramp, spoken again');
  assert.match(await failed(p, [`file.${RAMP}`, 'voices']), new RegExp(`${RAMP}\\.wav.*not the recorded file`));
  p.voice(`${RAMP}.wav`, VOICES[`${RAMP}.wav`]);
  assert.equal(await p.check(), 0, p.lines.join('\n'));
  const { files, demoSha256 } = p.record();
  assert.deepEqual(files.map((f) => [f.narrationId, f.kept]), [[RAMP, true], [SWEEP, false]]);
  assert.equal(files[1].text, NEW_TEXT);
  assert.equal(demoSha256, sha256(fs.readFileSync(p.demoFile)));
});

test('check: the application refuses a file, or leaves one out with exit 0', async (t) => {
  const p = await plant(t);
  assert.match(await failed(p, ['voices'], { application: double(p, { exitCode: 1 }) }), /planted failure/);
  const output = await failed(p, ['voices'], { application: double(p, { skip: [SWEEP] }) });
  assert.match(output, new RegExp(`FAIL voices.*${SWEEP}\\.WAV`));
  // A voice of another file or text, from an earlier import, does not count.
  assert.equal(await p.check(), 0, p.lines.join('\n'));
  fs.rmSync(p.recordFile);
  p.voice(`${SWEEP}.WAV`, 'another take');
  await failed(p, ['voices'], { application: double(p, { skip: [SWEEP] }) });
});

test('the folder\'s path is in no file and in no output line', async (t) => {
  const p = await plant(t);
  const link = path.join(p.dir, 'way in');
  fs.symlinkSync(path.dirname(p.voices), link, 'junction');
  for (const folder of [p.voices, `${p.voices}\\`, p.voices.replaceAll('\\', '/'), p.voices.toUpperCase(), path.join(link, 'takes')]) {
    for (const seams of [{}, { application: double(p, { exitCode: 1 }) }]) {
      assert.equal(await p.check(folder, seams), 'application' in seams ? 1 : 0, p.lines.join('\n'));
      const output = p.lines.join('\n');
      assert.ok(output.includes('<voices>'), output); // the application's line is there, the path is not
      for (const [where, text] of Object.entries({ ...tree(p.repoRoot), ...tree(path.dirname(p.scratch)), output,
        arguments: JSON.stringify(p.calls) })) {
        assert.doesNotMatch(text, /[\\/]takes|My Voices|way in/i, where);
      }
    }
  }
});

test('two plugins: beta is asked for all of its entries, and alpha\'s record stays', async (t) => {
  const alpha = await plant(t);
  assert.equal(await alpha.check(), 0, alpha.lines.join('\n'));
  const record = fs.readFileSync(alpha.recordFile, 'utf8');
  const beta = await plant(t, { plugin: 'beta', dir: alpha.dir });
  assert.equal(await beta.prepare(), 0, beta.lines.join('\n'));
  assert.deepEqual(asked(beta), [RAMP, SWEEP]);
  assert.equal(await beta.check(), 0, beta.lines.join('\n'));
  assert.deepEqual(beta.record().files.map((f) => f.kept), [false, false]);
  assert.equal(fs.readFileSync(alpha.recordFile, 'utf8'), record);
});

// ---- the real application ---------------------------------------------------------------------------------------------

test('the real narration-script on a validated project', async (t) => {
  const p = await plant(t);
  const snapshot = readJson(path.join(p.trial, 'plugin-metadata.json'));
  const fixture = await app.buildFixtureProject(path.join(p.dir, 'tmp', 'fixture'), { record: 'none',
    snapshot: (own) => ({ ...snapshot, build: { ...own.build, pluginVersion: snapshot.build.pluginVersion } }) });
  fixture.writeArtifact('plugin-build', undefined, `${JSON.stringify({ schemaVersion: 1, ...fixture.snapshot().build })}\n`);
  fs.copyFileSync(p.demoFile, path.join(fixture.dir, 'demo.json'));
  for (const kind of ['demo-file', 'plugin-build', 'plugin-metadata', 'validation-report']) await fixture.record(kind);
  fs.rmSync(p.project, { recursive: true });
  fs.renameSync(fixture.dir, p.project);

  // The script's own way to start the application, with every folder it could write to inside this case's own.
  const env = Object.fromEntries(['APPDATA', 'LOCALAPPDATA', 'ProgramData', 'TEMP', 'TMP'].map((name) => [name, path.join(p.dir, 'tmp')]));
  const application = (label, args, options) => runApplication(label, args, { ...options, env });
  assert.equal(await p.prepare({ application }), 0, p.lines.join('\n'));
  assert.deepEqual(asked(p), [RAMP, SWEEP]);

  // import-voice gets as far as looking for FFmpeg, which this case hides.
  const hidden = (label, args, options) => runApplication(label, args, { ...options, env: { ...env, KRATE_DEMO_FFMPEG: p.dir } });
  assert.match(await failed(p, ['voices'], { application: hidden }), /import-voice.*ffmpeg not found/);
});

// ---- names ------------------------------------------------------------------------------------------------------------

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`the voices of ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['v16-voice.mjs', 'v16-voice.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(path.join(import.meta.dirname, file), 'utf8')), [], file);
  }
});
