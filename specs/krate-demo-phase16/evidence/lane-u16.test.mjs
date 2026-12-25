// Tests for lane-u16.mjs (specs/krate-demo-phase16 tasks.md T027; spec SC-016, SC-023, FR-034).
// Run: node --test specs/krate-demo-phase16/evidence/lane-u16.test.mjs
// Planted records and a planted project in the OS temporary folder. The two forbidden roots are seams, so that no case
// writes to the real ones.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { abs, headCommit } from './lane-common.mjs';
import { main } from './lane-u16.mjs';

const EVIDENCE = import.meta.dirname;
const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');
const ANSWERS = ['yes', 'yes', 'no', 'yes', 'yes', 'yes'];

const PROJECT = {
  'project.json': '{ "schemaVersion": 1 }\n',
  'demo.json': '{ "title": "planted" }\n',
  'render/final-demo.mp4': 'the final video',
  'execution/runs/r1/one.wav': 'a recording',
  'execution/runs/r1/empty.log': '',
  'voice/first sentence.wav': 'a voice',
};

function writeFile(file, content) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' ? content : `${JSON.stringify(content, null, 2)}\n`);
}

// Every file below `dir` with its content, by relative path; links are not followed.
const tree = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .filter((d) => d.isFile()).map((d) => path.join(d.parentPath, d.name))
  .map((file) => [path.relative(dir, file).replaceAll('\\', '/'), fs.readFileSync(file, 'utf8')]));

// One planted situation: a data file, a passed A16 record, its project below the temporary root, and an empty folder to keep
// the project in.
function plant(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-u16-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  const p = {
    dir,
    repoRoot: path.join(dir, 'repository'),
    tmpRoot: path.join(dir, 'tmp'),
    recordsDir: path.join(dir, 'repository', 'records'),
    data: path.join(dir, 'repository', 'acceptance-alpha.json'),
    project: path.join(dir, 'tmp', 'alpha', 'lane-a16', 'project'),
    keep: path.join(dir, 'My Videos', 'kept'),
    lines: [],
  };
  p.a16 = path.join(p.recordsDir, 'lane-a16-alpha', 'result.json');
  p.u16 = path.join(p.recordsDir, 'lane-u16-alpha', 'record.json');
  p.video = path.join(p.project, 'render', 'final-demo.mp4');
  for (const [name, content] of Object.entries(PROJECT)) writeFile(path.join(p.project, name), content);
  fs.mkdirSync(p.keep, { recursive: true });
  writeFile(p.data, {
    schemaVersion: 1, plugin: 'alpha', bundle: 'build/Alpha.vst3', host: 'build/host.exe', sidecar: 'alpha/metadata.json',
    runConfiguration: 'alpha/run-configuration.json', manual: { file: 'alpha/manual.html', url: 'https://example.com/alpha.html' },
    demoFile: null, trialRecord: null, segmentEdit: null, narrationEdit: null,
  });
  p.a16Record = {
    schemaVersion: 1, lane: 'a16', plugin: 'alpha', head: 'a'.repeat(40), demoSha256: 'b'.repeat(64), verdict: 'passed', pass: true,
    checks: [], video: { file: p.video.replaceAll('\\', '/'), bytes: PROJECT['render/final-demo.mp4'].length,
      sha256: sha256(PROJECT['render/final-demo.mp4']) }, frames: [], commands: [], trace: 'trace.json',
  };
  writeFile(p.a16, p.a16Record);
  p.run = (args, seams = {}) => main(args, { say: (line) => p.lines.push(line), recordsDir: p.recordsDir, repoRoot: p.repoRoot,
    tmpRoot: p.tmpRoot, ...seams });
  p.record = () => JSON.parse(fs.readFileSync(p.u16, 'utf8'));
  // What the main loop does with the user's answers.
  p.answer = () => writeFile(p.u16, { ...p.record(), answers: ANSWERS });
  return p;
}

async function answered(t) {
  const p = plant(t);
  assert.equal(await p.run([p.data]), 0);
  p.answer();
  p.lines.length = 0;
  return p;
}

// Exit 2, a last line that says why, and not one file more, less or other than before.
async function refused(p, args, pattern, seams) {
  const before = tree(p.dir);
  p.lines.length = 0;
  assert.equal(await p.run(args, seams), 2, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-u16: refused: /);
  assert.match(p.lines.at(-1), pattern);
  assert.deepEqual(tree(p.dir), before);
}

// The questions as the spec's row has them.
function specQuestions() {
  const spec = fs.readFileSync(path.join(EVIDENCE, '..', 'spec.md'), 'utf8').replaceAll('\r\n', '\n');
  const row = spec.slice(spec.indexOf('- **SC-016 '), spec.indexOf('- **SC-017 '));
  return [...row.matchAll(/^ {2}\d\. (.+)$/gm)].map((m) => m[1]);
}

// ---- the questions ----------------------------------------------------------------------------------------------------

test('the questions: the video, the six questions word for word, and an open record', async (t) => {
  const p = plant(t);
  assert.equal(await p.run([p.data]), 0);
  const questions = specQuestions();
  assert.equal(questions.length, 6);
  const output = p.lines.join('\n');
  for (const part of [p.a16Record.video.file, p.a16Record.video.sha256, ...questions]) assert.ok(output.includes(part), part);
  assert.match(p.lines.at(-1), /^lane-u16: PASS 1\/1 checks$/);
  assert.deepEqual(p.record(), { schemaVersion: 1, lane: 'u16', plugin: 'alpha', head: headCommit(),
    videoSha256: p.a16Record.video.sha256, questions, answers: null, pass: false, keptCopy: null });
  assert.equal(Object.keys(p.record())[0], 'schemaVersion');
  assert.deepEqual(tree(p.project), PROJECT);
});

test('the questions again: a checked copy stays recorded, answers about another video are replaced', async (t) => {
  const p = plant(t);
  await p.run([p.data]);
  assert.equal(await p.run([p.data, '--keep', p.keep]), 0, p.lines.join('\n'));
  const { keptCopy } = p.record();
  assert.notEqual(keptCopy, null);
  assert.equal(await p.run([p.data]), 0);
  assert.deepEqual(p.record().keptCopy, keptCopy);

  p.answer();
  fs.writeFileSync(p.video, 'a repeated A16');
  writeFile(p.a16, { ...p.a16Record, video: { ...p.a16Record.video, sha256: sha256('a repeated A16') } });
  await refused(p, [p.data, '--keep', path.join(p.dir, 'second')], /another video/);
  assert.equal(await p.run([p.data]), 0);
  const { videoSha256, answers, keptCopy: kept } = p.record();
  assert.deepEqual({ videoSha256, answers, kept }, { videoSha256: sha256('a repeated A16'), answers: null, kept: null });
});

test('refused: exit 2 and nothing written', async (t) => {
  const p = plant(t);
  const withA16 = async (record, pattern) => {
    writeFile(p.a16, record);
    await refused(p, [p.data], pattern);
    writeFile(p.a16, p.a16Record);
  };
  fs.rmSync(p.a16);
  await refused(p, [p.data], /lane A16/);
  await withA16({ ...p.a16Record, verdict: 'pending-judgement', pass: false }, /has not passed/);
  await withA16({ ...p.a16Record, schemaVersion: 2 }, /schemaVersion 2, this script reads 1/);
  await withA16({ ...p.a16Record, plugin: 'beta' }, /beta/);
  await withA16({ ...p.a16Record, video: { ...p.a16Record.video, sha256: 'c'.repeat(64) } }, /is not the one lane A16 checked/);
  await withA16({ ...p.a16Record, video: { ...p.a16Record.video, file: `${p.a16Record.video.file}.gone` } }, /missing/);
  await refused(p, [p.data, '--keep', p.keep], /without --keep first/); // no U16 record yet

  assert.equal(await p.run([p.data]), 0);
  const open = p.record();
  writeFile(p.u16, { ...open, schemaVersion: 2 });
  await refused(p, [p.data], /schemaVersion 2, this script reads 1/);
  await refused(p, [p.data, '--keep', p.keep], /schemaVersion 2, this script reads 1/);
  writeFile(p.u16, { ...open, answers: ANSWERS });
  await refused(p, [p.data], /already has answers/);
  writeFile(p.data, { ...JSON.parse(fs.readFileSync(p.data, 'utf8')), schemaVersion: 2 });
  await refused(p, [p.data], /schemaVersion 2, this script reads 1/);
});

test('refused: usage, which repeats no argument', async (t) => {
  const p = plant(t);
  for (const args of [[], [p.data, '--keep'], [p.data, p.keep], ['--keep', p.keep, p.data], [p.data, '--keep', p.keep, 'more'],
    [p.keep], [p.keep, '--keep', p.data], [p.data, '--keep', 'kept']]) {
    await refused(p, args, /usage: /);
    assert.ok(!p.lines.join('\n').toLowerCase().includes('kept'), p.lines.join('\n'));
  }
});

// ---- the copy ---------------------------------------------------------------------------------------------------------

test('keep: every file is copied and checked, the answers stay', async (t) => {
  const p = await answered(t);
  const before = p.record();
  const start = Date.now();
  assert.equal(await p.run([p.data, '--keep', p.keep]), 0, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-u16: PASS 2\/2 checks$/);
  assert.deepEqual(tree(p.keep), PROJECT);
  const { keptCopy, ...rest } = p.record();
  assert.deepEqual({ ...rest, keptCopy: null }, before);
  assert.deepEqual(Object.keys(keptCopy), ['files', 'bytes', 'checkedAt']);
  assert.equal(keptCopy.files, 6);
  assert.equal(keptCopy.bytes, Object.values(PROJECT).join('').length);
  assert.ok(Date.parse(keptCopy.checkedAt) >= start);

  const fresh = path.join(p.dir, 'not', 'there yet'); // a folder that does not exist is made
  assert.equal(await p.run([p.data, '--keep', fresh]), 0, p.lines.join('\n'));
  assert.deepEqual(tree(fresh), PROJECT);
});

test('refused folders: exit 2 and nothing copied', async (t) => {
  const p = await answered(t);
  const roots = { 'the repository': p.repoRoot, 'the temporary folder': p.tmpRoot };
  for (const [name, root] of Object.entries(roots)) {
    const inside = path.join(root, 'kept');
    fs.mkdirSync(inside);
    const link = path.join(p.dir, `link to ${path.basename(root)}`);
    fs.symlinkSync(root, link, 'junction');
    for (const folder of [inside, inside.toUpperCase(), path.join(root, 'new', 'one'), root, path.join(link, 'kept'), path.join(link, 'new')]) {
      await refused(p, [p.data, '--keep', folder], new RegExp(`inside ${name}`));
      assert.deepEqual(fs.readdirSync(inside), []);
      assert.ok(!fs.existsSync(path.join(root, 'new')));
    }
  }
  // The roots themselves may be reached through a link too.
  await refused(p, [p.data, '--keep', path.join(p.repoRoot, 'kept')], /inside the repository/,
    { repoRoot: path.join(p.dir, 'link to repository') });

  writeFile(path.join(p.keep, 'mine.txt'), 'the user\'s own');
  await refused(p, [p.data, '--keep', p.keep], /not empty/);
  await refused(p, [p.data, '--keep', path.join(p.keep, 'mine.txt')], /no folder/);
  // A folder whose name only starts like a root is not inside it.
  assert.equal(await p.run([p.data, '--keep', `${p.repoRoot}-kept`]), 0, p.lines.join('\n'));
});

test('a copy changed before the check: exit 1 and no copy recorded', async (t) => {
  const p = await answered(t);
  const before = fs.readFileSync(p.u16, 'utf8');
  const cases = {
    'execution/runs/r1/one.wav': (file) => fs.writeFileSync(file, 'A recording'), // the same size
    'voice/first sentence.wav': (file) => fs.rmSync(file),
    'voice/another.wav': (file) => fs.writeFileSync(file, 'x'),
  };
  for (const [i, [name, change]] of Object.entries(cases).entries()) {
    const folder = path.join(p.dir, `kept ${i}`);
    p.lines.length = 0;
    assert.equal(await p.run([p.data, '--keep', folder], { beforeCheck: () => change(path.join(folder, name)) }), 1, name);
    assert.match(p.lines.at(-1), /^lane-u16: FAIL copy /);
    assert.ok(p.lines.some((line) => line.startsWith('FAIL copy') && line.includes(name)), p.lines.join('\n'));
    assert.equal(p.record().keptCopy, null);
    assert.equal(fs.readFileSync(p.u16, 'utf8'), before);
  }
});

test('the folder\'s path is in no output line and in no file, in any spelling', async (t) => {
  const p = await answered(t);
  const link = path.join(p.dir, 'way in');
  fs.symlinkSync(path.dirname(p.keep), link, 'junction');
  // Every spelling of the path holds one of these names.
  const checkClean = () => {
    const files = { ...tree(p.recordsDir), ...tree(p.project), output: p.lines.join('\n') };
    for (const [where, text] of Object.entries(files)) assert.doesNotMatch(text, /[\\/]kept|My Videos|way in/i, where);
  };
  const failWith = (folder) => () => {
    throw new Error(`EIO: ${folder}, ${folder.replaceAll('\\', '/')}, ${JSON.stringify(folder)}, ${folder.toUpperCase()}, ${
      fs.realpathSync.native(folder)}`);
  };
  for (const folder of [p.keep, `${p.keep}\\`, p.keep.replaceAll('\\', '/'), path.join(link, 'kept'), path.join(link, 'kept new')]) {
    p.lines.length = 0;
    assert.equal(await p.run([p.data, '--keep', folder], { beforeCheck: failWith(path.resolve(folder)) }), 1, p.lines.join('\n'));
    assert.ok(p.lines.some((line) => line.includes('<keep>')), p.lines.join('\n')); // the error is there, the path is not
    checkClean();
    assert.equal(await p.run([p.data, '--keep', folder]), 2); // not empty now
    checkClean();
    fs.rmSync(folder, { recursive: true });
    assert.equal(await p.run([p.data, '--keep', folder]), 0, p.lines.join('\n'));
    checkClean();
    fs.rmSync(folder, { recursive: true });
  }

  // Below a link that leads nowhere: no part of the path is named.
  fs.rmdirSync(path.dirname(p.keep));
  await refused(p, [p.data, '--keep', path.join(link, 'kept')], /cannot be reached/);
  checkClean();
});

// ---- names ------------------------------------------------------------------------------------------------------------

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a video of ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['lane-u16.mjs', 'lane-u16.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(path.join(EVIDENCE, file), 'utf8')), [], file);
  }
});
