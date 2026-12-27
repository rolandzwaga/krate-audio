// Tests for check-phase18.mjs (specs/krate-demo-phase18 tasks.md T042; plan 3.9 and 7.4; spec SC-014, SC-024).
// Run: node --test specs/krate-demo-phase18/evidence/check-phase18.test.mjs
// A finished phase is planted as a small git repository in the OS temporary folder, once with the remedy R2 and once without
// it. Each case changes one thing in its own copy and expects the check to name it. Starts git only.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { CHECKS, contextOf, main, opensDrawer, problemsOf, ROW_IDS } from './check-phase18.mjs';
import { git as runGit } from './lane-common.mjs';
import { decide, slowSentence } from './lane-m18.mjs';

const EV = 'specs/krate-demo-phase18/evidence';
const P16_RECORDS = 'specs/krate-demo-phase16/evidence/records';
const APP = 'apps/krate-demo';
const RULES = `${APP}/src/validator/rules.ts`;
const VERIFY = `${APP}/src/capture/verify.ts`;
const FORMAT = `${APP}/authoring/FORMAT.md`;
const AUTHORING = `${APP}/authoring/AUTHORING.md`;
const EXAMPLE = `${APP}/authoring/examples/seraphis/walkthrough.json`;
const SNAPSHOT = `${APP}/tests/fixtures/demo-files/seraphis/plugin-metadata.json`;
const SIDECAR = 'plugins/seraphis/demo/metadata.json';
const MANUAL = 'plugins/seraphis/MANUAL.md';
const PRESET_DEFS = 'tools/seraphis_preset_defs.h';
const WIRE_SCHEMA = 'plugins/seraphis/tests/data/presentation-schema.r1.txt';
const SPEC_10 = 'specs/krate-demo-phase10/spec.md';
const SPEC_13 = 'specs/krate-demo-phase13/spec.md';
const ROADMAP = 'specs/Krate-demo-roadmap.md';
const W17 = 'specs/krate-demo-phase17/evidence/records/lane-w17/result.json';
const DATA = `${EV}/acceptance-seraphis.json`;
const CONFIGURATION = `${EV}/projects/seraphis/run-configuration.json`;
const ONSETS = `${EV}/records/onsets.json`;
const REVIEW = `${EV}/records/sidecar-review.md`;
const EXCEPTIONS = `${EV}/exceptions.md`;
const ACCEPTANCE = `${EV}/acceptance.md`;
const START = `${EV}/records/start.md`;
const trialDir = (attempt) => `specs/krate-demo/trials/2026-12-2${attempt}-seraphis-phase16-${attempt}`;

const HOST = 'a'.repeat(64);
const DEMO = 'b'.repeat(64);
const OTHER = 'c'.repeat(64);
const BUILT = '1'.repeat(40);

const json = (value) => `${JSON.stringify(value, null, 2)}\n`;
const row = (...cells) => `| ${cells.join(' | ')} |`;
const tableOf = (head, rows) => [row(...head), row(...head.map(() => '---')), ...rows.map((cells) => row(...cells)), ''].join('\n');
const numbered = (n) => Array.from({ length: n }, (_, i) => `line ${i + 1}\n`).join('');

// ---- a repository -------------------------------------------------------------------------------------------------------

const temporary = () => fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-check-'));
const remove = (dir) => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });

function repository(root) {
  const git = (...args) => {
    const { status, stdout } = runGit(['-C', root, '-c', 'core.autocrlf=false', '-c', 'commit.gpgsign=false', '-c', 'user.name=t',
      '-c', 'user.email=t@example.invalid', '-c', 'advice.detachedHead=false', ...args]);
    assert.equal(status, 0, `git ${args.join(' ')}`);
    return stdout.trim();
  };
  const read = (file) => fs.readFileSync(path.join(root, file), 'utf8');
  const write = (files) => {
    for (const [file, content] of Object.entries(files)) {
      const at = path.join(root, file);
      fs.mkdirSync(path.dirname(at), { recursive: true });
      fs.writeFileSync(at, typeof content === 'string' ? content : json(content));
    }
  };
  return {
    root, git, read, write,
    commit: (files = {}) => {
      write(files);
      git('add', '-A');
      git('commit', '-q', '--allow-empty', '-m', 'planted');
      return git('rev-parse', 'HEAD');
    },
    replace: (file, from, to) => {
      const text = read(file);
      assert.ok(text.includes(from), `${file} does not hold "${from}"`);
      write({ [file]: text.replace(from, () => to) });
    },
    edit: (file, change) => {
      const value = JSON.parse(read(file));
      change(value);
      write({ [file]: value });
    },
    remove: (file) => fs.rmSync(path.join(root, file)),
  };
}

// ---- a finished phase ---------------------------------------------------------------------------------------------------

const PRESETS = Array.from({ length: 42 }, (_, i) => `preset.pads.tone_${i + 1}`);
const onsetRow = (id, passesToday, firstAudibleMs) => ({ id, passesToday, passesPerSegment: firstAudibleMs !== null, firstAudibleMs });

// Without the remedy the presets 1 and 2 are slow; with it (six fail today's check) only preset 1, which is never heard.
function onsetsOf(remedy) {
  const presets = PRESETS.map((id, i) => {
    if (remedy) return i === 0 ? onsetRow(id, false, null) : onsetRow(id, i >= 6, i < 6 ? 300 : 0);
    return i < 2 ? onsetRow(id, false, 900 + 50 * i) : onsetRow(id, true, 0);
  });
  const { id: _id, ...defaultSound } = onsetRow('', !remedy, remedy ? 500 : 0);
  return { schemaVersion: 1, lane: 'm18', plugin: 'seraphis', defaultSound, presets, decision: decide({ presets, defaultSound }) };
}
// One preset per line, as the lane writes it.
const onsetsText = (record) => json(record).replace(/\n    \{[^{}]*\}/g, (preset) => `\n    ${JSON.stringify(JSON.parse(preset))}`);

function sidecarOf({ presets, decision: { slow } }) {
  const entry = (id) => ({ id, description: 'What the manual says.' });
  return {
    schemaVersion: 1, parameters: ['macro.bloom', 'env.release'].map(entry), pages: [entry('page.cloud')],
    presets: presets.map((p) => ({ id: p.id, description: `A pad.${slow.includes(p.id) ? ` ${slowSentence(p)}` : ''}` })),
    features: [entry('feature.bloom')], scenarioHints: [entry('hint.open')],
  };
}

function reviewOf(sidecar, { decision: { slow } }, onsets) {
  const lines = onsets.split('\n');
  const rows = [
    ...sidecar.parameters.map(({ id }) => [id, 'parameter', `${MANUAL}:3`, 'pass']),
    ...sidecar.pages.map(({ id }) => [id, 'page', `${MANUAL}:4-6`, 'pass']),
    ...sidecar.presets.map(({ id }) => [id, 'preset', `${MANUAL}:7, ${PRESET_DEFS}:2-5${slow.includes(id)
      ? `, ${ONSETS}:${lines.findIndex((line) => line.includes(`"${id}"`) && line.includes('passesToday')) + 1}` : ''}`, 'pass']),
    ...sidecar.features.map(({ id }) => [id, 'feature', `${MANUAL}:20`, 'pass']),
    ...sidecar.scenarioHints.map(({ id }) => [id, 'hint', `${MANUAL}:1, ${WIRE_SCHEMA}:2, ${SPEC_13}:3`, 'pass']),
  ];
  return `# Review\n\n${tableOf(['ID', 'Kind', 'Source', 'Verdict'], rows)}`;
}

const HEAD = ['ID', 'What differs', 'Where it showed', 'Resolution', 'Files', 'Evidence', 'Status'];
const entryRow = (id, { what = 'a difference', resolution = 'data', files = '`a.json`' } = {}) =>
  [id, what, 'a phase', resolution, files, '`b.md:1`', 'resolved'];
function exceptionsOf({ presets, decision: { slow, remedy } }) {
  const named = slow.map((id) => `\`${id}\` ${presets.find((p) => p.id === id).firstAudibleMs ?? 'not audible'}${remedy ? '' : ' ms'}`);
  const rows = Array.from({ length: 8 }, (_, i) => entryRow(`E${i + 1}`));
  rows[1] = entryRow('E2', { what: `Slow: ${named.join(', ')}`, resolution: remedy ? 'contract: R2' : 'data' });
  rows.push(entryRow('R1', { resolution: 'contract' }));
  if (remedy) rows.push(entryRow('R2', { resolution: 'contract' }));
  return `# Exceptions\n\n## List 1\n\n${tableOf(HEAD, rows)}\n## List 2\n\n${tableOf(HEAD, [])}`;
}

const spec10 = (...under) => ['# Phase 10', '- **FR-074.** **Audible window.** Text of 2026-12-19.', '  more', ...(under[0] ?? []),
  '- **FR-075.** **Pause.**', '- **SC-026 (audible window). vitest.** Text:', '  - a case', ...(under[1] ?? []), '- **SC-027.** Text.', '']
  .join('\n');
const LINE = '  - **2026-12-26:** 0 asks for one audible window (Phase 18, Q1).';

const DRAWER = (said, how = 'the first complete file opens it') =>
  `- Lesson: the final file opens the drawer: ${said} | Resolution: no change: FR-026a, ${how}`;
const NAMED = '- Lesson: "phase16" in this folder\'s name is the script\'s name, the trial belongs to Phase 18 | Resolution: no change: DS6';
const demoOf = (opens) => ({ segments: [{ id: 'one', actions: [{ type: 'wait' },
  ...(opens ? [{ type: 'presentation', action: 'expand', elementId: 'drawer' }] : [])] }] });
/** The files of one trial that the check reads. rounds: { opens, complete, feedback }. */
function trialFiles(attempt, rounds, lessons) {
  const dir = trialDir(attempt);
  const files = { [`${dir}/record.md`]: `# Trial record\n\n## Lessons\n\n${lessons.join('\n')}\n` };
  rounds.forEach(({ opens = true, complete = true, feedback = false }, i) => {
    files[`${dir}/rounds/${i + 1}/round.json`] = { round: i + 1, errors: complete ? 0 : 2, missing: [], feedback };
    files[`${dir}/rounds/${i + 1}/demo.json`] = demoOf(opens);
  });
  return files;
}

const buildRecord = (plugin) => ({ schemaVersion: 1, lane: 'b16', plugin, head: BUILT, pass: true, binaries: { host: { sha256: HOST } } });
const acceptanceRecord = (plugin) => ({ schemaVersion: 1, lane: 'a16', plugin, demoSha256: DEMO, pass: true, checks: [
  { id: 's2.build', pass: true, detail: { hostSha256: HOST } }, { id: 's8.voice', pass: true, detail: { voices: 4 } }] });
const voiceRecord = (plugin) => ({ schemaVersion: 1, lane: 'v16', plugin, head: '2'.repeat(40), demoSha256: DEMO, pass: true,
  files: [1, 2, 3, 4].map((n) => ({ narrationId: `voice_${n}`, sha256: String(n).repeat(64) })) });
const RECORD_FILES = Object.fromEntries(['seraphis', 'profundum'].flatMap((plugin) => [
  [`${EV}/records/lane-b16-${plugin}/result.json`, buildRecord(plugin)],
  [`${EV}/records/lane-a16-${plugin}/result.json`, acceptanceRecord(plugin)],
  [`${EV}/records/lane-v16-${plugin}/record.json`, voiceRecord(plugin)],
]));
RECORD_FILES[`${EV}/records/lane-u16-seraphis/record.json`] = { schemaVersion: 1, lane: 'u16', plugin: 'seraphis', pass: true };

const A18 = 'records/lane-a16-seraphis/result.json';
const TRIAL_LINK = `../../krate-demo/trials/${path.basename(trialDir(1))}`;
const CITED = {
  ...Object.fromEntries(ROW_IDS.map((id) => [id, [A18]])), S1: [`${TRIAL_LINK}/record.md`, A18], S10: ['records/lane-u16-seraphis/record.json'],
  O2: ['pipeline-diff.md#table-1'], O4: [TRIAL_LINK], O5: ['onboarding.md'], O6: ['records/lane-a16-profundum/result.json'],
};
const acceptanceText = (cited = CITED) => `# Acceptance\n\n${tableOf(['ID', 'Claim', 'Evidence'],
  Object.entries(cited).map(([id, links]) => [id, `Claim ${id}`, links.map((link) => `[record](${link})`).join(', ')]))}`;

const dataOf = (trialRecord = trialDir(1)) => ({
  schemaVersion: 1, plugin: 'seraphis', bundle: 'build/Seraphis.vst3', host: 'build/host.exe', sidecar: SIDECAR, runConfiguration: CONFIGURATION,
  manual: { file: `${EV}/projects/seraphis/manual.html`, url: 'https://example.com/manual.html' },
  demoFile: `${trialRecord}/rounds/1/demo.json`, trialRecord,
  segmentEdit: { segmentId: 'one', actionIndex: 0, member: 'value', value: 0.5 }, narrationEdit: { narrationId: 'voice_1', text: 'Other.' },
});
const startText = (base) => `# Start\n\n## Phase base: ${base}\n`;
const roadmap = (status) => `# Roadmap\n\n### Phase 16: One\n\n**Status: ✅ COMPLETE**\n\n### Phase 17: Two\n\n${status}\n\n### Phase 18: Three\n`;
const CLOSED = '**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-27)** see';

/** Plants the whole phase and gives { root, end16, base }. */
function build(remedy) {
  const p = repository(temporary());
  p.git('init', '-q');
  const end16 = p.commit({
    [RULES]: 'one\n', [VERIFY]: 'one\n', [FORMAT]: 'one\n', [AUTHORING]: 'one\n', [`${APP}/contracts/demo-file/demo-file.schema.json`]: '{}\n',
    [`${APP}/host/src/main.cpp`]: 'one\n', 'plugins/shared/src/presentation/api.h': 'one\n', 'plugins/seraphis/src/a.cpp': 'one\n',
    [MANUAL]: numbered(20), [PRESET_DEFS]: numbered(5), [WIRE_SCHEMA]: numbered(5), [SPEC_13]: numbered(5), [SPEC_10]: spec10(),
    [`${P16_RECORDS}/lane-v16-profundum/record.json`]: voiceRecord('profundum'), [W17]: { passed: true }, [ROADMAP]: roadmap(CLOSED),
  });
  const base = p.commit({ 'specs/krate-demo-phase18/spec.md': 'spec\n' });

  const record = onsetsOf(remedy);
  const onsets = onsetsText(record);
  const sidecar = sidecarOf(record);
  p.commit({ [START]: startText(base), [SIDECAR]: sidecar, [RULES]: 'two\n', [FORMAT]: 'two\n', [AUTHORING]: 'two\n' });
  p.commit({ [SNAPSHOT]: '{}\n', [ONSETS]: onsets });
  const configuration = { schemaVersion: 1, ...(remedy ? { audibleWindowMs: 0 } : {}) };
  p.commit({ [CONFIGURATION]: configuration, ...(remedy ? { [VERIFY]: 'one\nsoundExpected\n', [SPEC_10]: spec10([LINE], [LINE]) } : {}) });
  p.commit({ [EXAMPLE]: '{}\n' });
  const changed = [RULES, FORMAT, AUTHORING, ...(remedy ? [VERIFY] : [])];
  p.commit({
    [REVIEW]: reviewOf(sidecar, record, onsets), [EXCEPTIONS]: exceptionsOf(record), [ACCEPTANCE]: acceptanceText(), [DATA]: dataOf(),
    [`${EV}/projects/seraphis/manual.html`]: '<p>\n', [`${EV}/projects/seraphis/lane-data.json`]: '{}\n', [`${EV}/onboarding.md`]: 'counts\n',
    [`${EV}/pipeline-diff.md`]: `## Table 1\n\n${tableOf(['File', 'Class', 'ID', 'Why'], changed.map((file) => [file, 'contract', 'R1', 'why']))}`
      + `\n## Table 2\n\n## Table 3\n\n${tableOf(['File', 'Phases'], [[SNAPSHOT, '18'], [EXAMPLE, '18']])}`,
    ...RECORD_FILES, ...trialFiles(1, [{}], [DRAWER('yes'), NAMED]),
  });
  return { root: p.root, end16, base };
}

const masters = { true: build(true), false: build(false) };
test.after(() => Object.values(masters).forEach(({ root }) => remove(root)));

/** A copy of the planted phase, for one case. */
function plant(t, { remedy = false } = {}) {
  const { root: master, end16, base } = masters[remedy];
  const root = temporary();
  t.after(() => remove(root));
  fs.cpSync(master, root, { recursive: true });
  const lines = [];
  const seams = { repo: root, end16, checkTrial: () => [], say: (line) => lines.push(line) };
  return {
    ...repository(root), base, lines, seams,
    problems: (name, more) => problemsOf(name, contextOf({ ...seams, ...more })),
    run: (argv = []) => ({ code: main(argv, seams), lines }),
  };
}

/** These are exactly the problems, each with all of its parts. */
function are(problems, ...wanted) {
  assert.equal(problems.length, wanted.length, problems.join('\n') || 'no problem');
  wanted.forEach((parts, i) => {
    for (const part of [parts].flat()) assert.ok(problems[i].includes(part), `"${problems[i]}" does not say "${part}"`);
  });
}

// ---- the whole ----------------------------------------------------------------------------------------------------------

for (const remedy of [false, true]) {
  test(`a finished phase ${remedy ? 'with' : 'without'} the remedy passes all thirteen checks`, (t) => {
    const { code, lines } = plant(t, { remedy }).run();
    assert.equal(code, 0, lines.join('\n'));
    assert.equal(Object.keys(CHECKS).length, 13);
    assert.deepEqual(lines.filter((line) => line.endsWith(': ok')), Object.keys(CHECKS).map((name) => `${name}: ok`));
    assert.ok(lines.some((line) => /^ {2}Sidecar: \d+ in 1 file$/.test(line)), lines.join('\n'));
    assert.equal(lines.at(-1), 'check-phase18: PASS 13 of 13 checks');
  });
}

test('a problem is printed, the last line names its check, and the exit code is 1', (t) => {
  const p = plant(t);
  p.remove(`${EV}/projects/seraphis/manual.html`);
  p.write({ [`${EV}/lanes.md`]: 'your voice\n' });
  const { code, lines } = p.run();
  assert.equal(code, 1);
  assert.ok(lines.some((line) => line.startsWith('  ') && line.includes('manual.html is missing')), lines.join('\n'));
  assert.equal(lines.at(-1), 'check-phase18: FAIL 2 of 13 checks: dataFile, voiceWording');
});

test('the line counts decide nothing', (t) => {
  const p = plant(t);
  p.remove(`${EV}/projects/seraphis/lane-data.json`);
  const { code, lines } = p.run();
  assert.equal(code, 0, lines.join('\n'));
  assert.ok(lines.some((line) => line.includes('not counted')), lines.join('\n'));
});

test('an argument is refused, and nothing is checked', (t) => {
  const { code, lines } = plant(t).run(['--check']);
  assert.equal(code, 2);
  assert.equal(lines.length, 1);
  assert.match(lines[0], /usage: node specs\/krate-demo-phase18\/evidence\/check-phase18\.mjs/);
});

// ---- acceptanceRows -----------------------------------------------------------------------------------------------------

test('acceptanceRows: each missing row, a row twice, an open row, a row that does not belong', (t) => {
  const p = plant(t);
  assert.equal(ROW_IDS.length, 16);
  for (const id of ROW_IDS) {
    const { [id]: _gone, ...rest } = CITED;
    p.write({ [ACCEPTANCE]: acceptanceText(rest) });
    are(p.problems('acceptanceRows'), [`${id}: `, 'the row is missing']);
  }
  p.write({ [ACCEPTANCE]: `${acceptanceText()}${row('S3', 'again', `[a](${A18})`)}\n` });
  are(p.problems('acceptanceRows'), ['S3: ', 'more than one row']);
  p.write({ [ACCEPTANCE]: `${acceptanceText()}${row('O7', 'more', `[a](${A18})`)}\n` });
  are(p.problems('acceptanceRows'), ['O7: ', 'no such row']);
  p.write({ [ACCEPTANCE]: acceptanceText().replace(/^\| S4 .*$/m, row('S4', 'Claim', 'open: lane A18')) });
  are(p.problems('acceptanceRows'), 'S4: open: lane A18');
});

test('acceptanceRows: no link, a link to no record, a link out of the repository', (t) => {
  const p = plant(t);
  const cite = (id, ...links) => {
    p.write({ [ACCEPTANCE]: acceptanceText({ ...CITED, [id]: links }) });
    return p.problems('acceptanceRows');
  };
  are(cite('S5'), ['S5: ', 'no link']);
  are(cite('S5', 'records/lane-h18/result.json'), ['S5: ', 'records/lane-h18/result.json', 'is missing']);
  for (const link of ['https://example.com/a.json', '/a.json', '../../../../a.json']) are(cite('S5', link), ['S5: ', 'no path inside the repository']);
  are(cite('S5', 'records/lane-a16-profundum/result.json'), ['S5: ', 'is about profundum']);
});

test('acceptanceRows: a record that did not pass', (t) => {
  const p = plant(t);
  const users = `${EV}/records/lane-u16-seraphis/record.json`;
  p.edit(users, (record) => { record.pass = false; });
  are(p.problems('acceptanceRows'), ['S10: ', users, 'did not pass']);
  p.edit(users, (record) => { delete record.pass; });
  are(p.problems('acceptanceRows'), ['S10: ', users, 'did not pass']);
  p.edit(users, (record) => { Object.assign(record, { pass: true, schemaVersion: 2 }); });
  are(p.problems('acceptanceRows'), ['S10: ', users, 'schemaVersion 2']);
});

test('acceptanceRows: the rows that only one record can prove', (t) => {
  const p = plant(t);
  for (const [id, record] of [['S10', 'lane-u16-seraphis'], ['O1', 'lane-a16-seraphis'], ['O4', trialDir(1)], ['O6', 'lane-a16-profundum']]) {
    p.write({ [ACCEPTANCE]: acceptanceText({ ...CITED, [id]: ['records/lane-b16-seraphis/result.json'] }) });
    are(p.problems('acceptanceRows'), [`${id}: does not cite`, record]);
  }
});

test('acceptanceRows: the trial is checked by Phase 16\'s own check', (t) => {
  const p = plant(t);
  are(p.problems('acceptanceRows', { checkTrial: (dir) => [`planted in ${path.basename(dir)}`] }),
    ['S1: ', 'planted in 2026-12-21-seraphis-phase16-1'], ['O4: ', 'planted in 2026-12-21-seraphis-phase16-1']);
  // Without the seam it is checkRecord, which misses the planted trial's trial.json.
  are(p.problems('acceptanceRows', { checkTrial: undefined }), ['S1: ', 'trial.json'], ['O4: ', 'trial.json']);
});

// ---- exceptions ---------------------------------------------------------------------------------------------------------

test('exceptions: an ID twice, no resolution, an open row, a missing row, an empty cell', (t) => {
  const p = plant(t);
  const original = p.read(EXCEPTIONS);
  const line = (id) => original.split('\n').find((text) => text.startsWith(`| ${id} |`));
  const change = (id, to) => {
    p.write({ [EXCEPTIONS]: original });
    p.replace(EXCEPTIONS, line(id), to(line(id)));
    return p.problems('exceptions');
  };
  are(change('E3', (text) => `${text}\n${text}`), ['E3: ', 'twice']);
  are(change('E3', (text) => text.replace('| data |', '|  |')), ['E3: ', 'no resolution']);
  are(change('E3', (text) => text.replace('| data |', '| later |')), ['E3: ', '"later"', 'no resolution']);
  are(change('E3', (text) => text.replace('resolved', 'open')), ['E3: ', '"open"']);
  are(change('E3', () => ''), ['E3: ', 'missing']);
  are(change('R1', () => ''), ['R1: ', 'missing']);
  are(change('E3', (text) => text.replace('`a.json`', '')), ['E3: ', 'files']);
  are(change('E3', (text) => text.replace('`b.md:1`', '')), ['E3: ', 'evidence']);
  are(change('E3', (text) => `${text}\n${text.replace('E3', 'X1')}`), ['X1: ', 'no ID']);
  are(change('E3', (text) => `${text} one more |`), ['E3: ', '8 cells']);
  are(change('E3', (text) => `${text}\n${row(...entryRow('G1', { resolution: 'accepted' }))}`));
});

test('exceptions: a slow preset that is not named, or without its milliseconds', (t) => {
  const p = plant(t);
  p.replace(EXCEPTIONS, '`preset.pads.tone_2` 950 ms', 'another');
  are(p.problems('exceptions'), ['E2: ', 'does not name', 'preset.pads.tone_2']);
  p.replace(EXCEPTIONS, 'another', '`preset.pads.tone_2`');
  are(p.problems('exceptions'), ['E2: ', 'preset.pads.tone_2', '"950 ms"']);
  // The number of the other preset, and a preset whose ID only starts the same.
  p.replace(EXCEPTIONS, '`preset.pads.tone_2`', '`preset.pads.tone_2` 900 ms, `preset.pads.tone_20` 950 ms');
  are(p.problems('exceptions'), ['E2: ', 'preset.pads.tone_2', '"950 ms"']);

  const never = plant(t, { remedy: true });
  never.replace(EXCEPTIONS, 'not audible', 'slow');
  are(never.problems('exceptions'), ['E2: ', 'preset.pads.tone_1', '"not audible"']);
});

// ---- pipelineDiff, exitCriterion ----------------------------------------------------------------------------------------

test('pipelineDiff passes on the problems of pipeline-diff.mjs', (t) => {
  const p = plant(t);
  p.write({ [`${APP}/src/new.ts`]: 'new\n' });
  const problems = p.problems('pipelineDiff');
  assert.ok(problems.some((text) => text.includes(`${APP}/src/new.ts`) && text.includes('not listed')), problems.join('\n'));
  p.remove(`${EV}/pipeline-diff.md`);
  assert.ok(p.problems('pipelineDiff')[0].includes('pipeline-diff.md is missing'));
});

test('exitCriterion: a changed file of FR-034a, committed, changed or new', (t) => {
  const p = plant(t);
  const host = `${APP}/host/src/main.cpp`;
  const added = `${APP}/contracts/presentation/new.schema.json`;
  p.commit({ [host]: 'two\n' });
  p.write({ 'plugins/shared/src/presentation/api.h': 'two\n', [added]: '{}\n', [`${APP}/src/cli/other.ts`]: 'not in the list\n' });
  are(p.problems('exitCriterion'), [host, 'no G entry'], ['plugins/shared/src/presentation/api.h', 'no G entry'], [added, 'no G entry']);
  assert.deepEqual(p.lines, []);
});

test('exitCriterion: a G entry with the user\'s agreement is printed as an exception, not hidden', (t) => {
  const p = plant(t);
  const host = `${APP}/host/src/main.cpp`;
  p.write({ [host]: 'two\n' });
  const original = p.read(EXCEPTIONS);
  const withEntry = (...cells) => {
    p.write({ [EXCEPTIONS]: `${original}${row(...cells)}\n` });
    return p.problems('exitCriterion');
  };
  const files = `\`${host}\`, \`b.md\``;
  for (const what of ['a defect; the user agreed on 2026-12-28', 'a defect (the user\'s agreement of 2026-12-28)']) {
    p.lines.length = 0;
    are(withEntry(...entryRow('G1', { what, files })));
    assert.equal(p.lines.length, 1);
    assert.match(p.lines[0], /exception to the exit criterion.*host\/src\/main\.cpp \(G1\)/);
  }
  for (const what of ['a defect', 'a defect; it needs the user\'s agreement']) are(withEntry(...entryRow('G1', { what, files })), [host, 'G1 does not say']);
  const agreed = 'the user agreed on 2026-12-28';
  are(withEntry(...entryRow('G1', { what: agreed, files: `\`${APP}/host/src/main.cpp.txt\`` })), [host, 'no G entry']);
  are(withEntry(...entryRow('E9', { what: agreed, files })), [host, 'no G entry']);
});

// ---- sidecarReview ------------------------------------------------------------------------------------------------------

test('sidecarReview: a missing ID, a double one, an unknown one, a wrong kind, a verdict that is no pass', (t) => {
  const p = plant(t);
  const original = p.read(REVIEW);
  const change = (id, to) => {
    p.write({ [REVIEW]: original });
    const line = original.split('\n').find((text) => text.startsWith(`| ${id} |`));
    p.replace(REVIEW, line, to(line));
    return p.problems('sidecarReview');
  };
  for (const id of ['env.release', 'page.cloud', 'preset.pads.tone_7', 'feature.bloom', 'hint.open']) are(change(id, () => ''), [`${id}: `, 'no row']);
  are(change('env.release', (text) => `${text}\n${text}`), ['env.release: ', '2 rows']);
  are(change('env.release', (text) => `${text}\n${text.replace('env.release', 'env.invented')}`), ['env.invented: ', 'no such ID']);
  are(change('env.release', (text) => text.replace('parameter', 'page')), ['env.release: ', 'is a parameter']);
  are(change('env.release', (text) => text.replace('| pass |', '| fail: a guess |')), ['env.release: ', '"fail: a guess"']);
  are(change('env.release', (text) => text.replace('| pass |', '|  |')), ['env.release: ', 'verdict']);
  are(change('env.release', (text) => text.replace('env.release', '`env.release`').replace(`${MANUAL}:3`, `\`${MANUAL}:3\``)));
});

test('sidecarReview: a line that does not exist, and a file that is no source for the kind', (t) => {
  const p = plant(t);
  const original = p.read(REVIEW);
  const cite = (id, source) => {
    p.write({ [REVIEW]: original.split('\n').map((line) => {
      const cells = line.split(' | ');
      return cells[0] === `| ${id}` ? [cells[0], cells[1], source, cells[3]].join(' | ') : line;
    }).join('\n') });
    return p.problems('sidecarReview');
  };
  are(cite('env.release', `${MANUAL}:20`));
  for (const lines of ['21', '19-21', '0', '5-4']) are(cite('env.release', `${MANUAL}:${lines}`), ['env.release: ', `${MANUAL}:${lines}`, 'no such line']);
  for (const source of ['', MANUAL, `${MANUAL}:a`]) are(cite('env.release', source), ['env.release: ', 'is not <path>:<line>']);
  for (const id of ['env.release', 'page.cloud', 'feature.bloom', 'hint.open']) {
    are(cite(id, `${MANUAL}:1, ${PRESET_DEFS}:2`), [`${id}: `, PRESET_DEFS, 'no source for a']);
  }
  are(cite('env.release', `${WIRE_SCHEMA}:1`), ['env.release: ', WIRE_SCHEMA, 'no source for a parameter']);
  p.remove(SPEC_13);
  p.write({ [REVIEW]: original });
  are(p.problems('sidecarReview'), ['hint.open: ', SPEC_13, 'does not exist']);
});

test('sidecarReview: a slow preset cites its own line of the onsets', (t) => {
  const p = plant(t);
  const cited = new RegExp(`(\\| preset\\.pads\\.tone_1 \\|.*), ${ONSETS}:(\\d+)`);
  const original = p.read(REVIEW);
  const line = Number(cited.exec(original)[2]);
  p.write({ [REVIEW]: original.replace(cited, '$1') });
  are(p.problems('sidecarReview'), ['preset.pads.tone_1: ', 'does not cite']);
  p.write({ [REVIEW]: original.replace(cited, `$1, ${ONSETS}:${line + 1}`) });
  are(p.problems('sidecarReview'), ['preset.pads.tone_1: ', 'not about preset.pads.tone_1']);
  p.write({ [REVIEW]: original.replace(/(\| preset\.pads\.tone_9 \| preset \| )/, `$1${ONSETS}:${line}, `) });
  are(p.problems('sidecarReview'), ['preset.pads.tone_9: ', 'no source for a preset']);
});

// ---- onsets -------------------------------------------------------------------------------------------------------------

test('onsets: another version, 41 rows, no default row, a row that is not whole', (t) => {
  const p = plant(t);
  const original = p.read(ONSETS);
  const change = (edit) => {
    p.write({ [ONSETS]: original });
    p.edit(ONSETS, edit);
    return p.problems('onsets');
  };
  are(change((record) => { record.schemaVersion = 2; }), ['onsets.json', 'schemaVersion 2']);
  are(change((record) => { record.plugin = 'profundum'; }), 'is about profundum');
  are(change((record) => { record.presets.pop(); }), ['41 preset rows', '42'], ['preset.pads.tone_42: ', 'no row']);
  are(change((record) => { record.presets[41] = { ...record.presets[40] }; }), ['preset.pads.tone_41: ', 'more than one'], ['preset.pads.tone_42: ', 'no row']);
  are(change((record) => { delete record.defaultSound; }), 'no row for the default sound');
  are(change((record) => { delete record.presets[4].passesPerSegment; }), ['preset.pads.tone_5: ', 'not whole']);
  p.remove(ONSETS);
  are(p.problems('onsets'), 'onsets.json');
});

test('onsets: a stored decision or slow list that the rows do not give', (t) => {
  const p = plant(t);
  const original = p.read(ONSETS);
  const store = (member, value) => {
    p.write({ [ONSETS]: original });
    p.edit(ONSETS, (record) => { record.decision[member] = value; });
    return p.problems('onsets');
  };
  are(store('slow', ['preset.pads.tone_1']), ['decision.slow', 'preset.pads.tone_2']);
  are(store('remedy', true), ['decision.remedy', 'true', 'false']);
  are(store('needed', 37), ['decision.needed', '37', '38']);
  are(store('passing', 42), ['decision.passing', '42', '40']);
  are(store('more', 1), 'decision.more');
});

test('onsets: the decision to stop', (t) => {
  const p = plant(t, { remedy: true });
  p.edit(ONSETS, (record) => {
    record.defaultSound = { passesToday: false, passesPerSegment: false, firstAudibleMs: null };
    record.decision = decide(record);
  });
  are(p.problems('onsets'), 'stop and ask the user');
});

test('onsets: the configuration, the state of R2 and the descriptions agree with the decision', (t) => {
  const without = plant(t);
  without.write({ [CONFIGURATION]: { schemaVersion: 1, audibleWindowMs: 0 } });
  are(without.problems('onsets'), ['run-configuration.json', 'audibleWindowMs is 0', 'absent']);
  without.write({ [CONFIGURATION]: { schemaVersion: 1 }, [VERIFY]: 'soundExpected\n' });
  are(without.problems('onsets'), [VERIFY, 'is there']);
  without.write({ [VERIFY]: 'one\n', [EXCEPTIONS]: `${without.read(EXCEPTIONS)}${row(...entryRow('R2'))}\n` });
  are(without.problems('onsets'), ['R2', 'is there']);

  const withR2 = plant(t, { remedy: true });
  withR2.write({ [CONFIGURATION]: { schemaVersion: 1, audibleWindowMs: 250 } });
  are(withR2.problems('onsets'), ['run-configuration.json', 'audibleWindowMs is 250', 'must be 0']);
  withR2.write({ [CONFIGURATION]: { schemaVersion: 1, audibleWindowMs: 0 }, [VERIFY]: 'one\n' });
  are(withR2.problems('onsets'), [VERIFY, 'is not there']);
  withR2.write({ [VERIFY]: 'soundExpected\n' });
  withR2.replace(EXCEPTIONS, '| R2 |', '| E9 |');
  are(withR2.problems('onsets'), ['R2', 'is not there']);
});

test('onsets: the presets that their descriptions call slow are the slow ones, with their numbers', (t) => {
  const p = plant(t);
  const original = p.read(SIDECAR);
  const describe = (index, description) => {
    p.write({ [SIDECAR]: original });
    p.edit(SIDECAR, ({ presets }) => { presets[index].description = description; });
    return p.problems('onsets');
  };
  are(describe(0, 'A pad.'), ['preset.pads.tone_1: ', 'about 900 ms']);
  are(describe(0, 'A pad. Slow to start: first audible after about 950 ms.'), ['preset.pads.tone_1: ', 'about 900 ms']);
  are(describe(9, 'A pad. Slow to start: first audible after about 900 ms.'), ['preset.pads.tone_10: ', 'it passes']);
  are(describe(9, 'A pad. Not audible in the first 5 s.'), ['preset.pads.tone_10: ', 'it passes']);
});

test('onsets with the remedy: the two lines in Phase 10\'s spec', (t) => {
  const p = plant(t, { remedy: true });
  p.write({ [SPEC_10]: spec10([LINE], []) });
  are(p.problems('onsets'), [SPEC_10, 'SC-026']);
  p.write({ [SPEC_10]: spec10([], [LINE]) });
  are(p.problems('onsets'), [SPEC_10, 'FR-074']);
  p.write({ [SPEC_10]: spec10([LINE.replace('2026-12-26', '2026-12-27')], [LINE]) });
  are(p.problems('onsets'), [SPEC_10, 'FR-074']);
});

test('onsets with the remedy: a line in another commit than the code', (t) => {
  const code = { [VERIFY]: 'one\nsoundExpected\n' };
  const both = { [SPEC_10]: spec10([LINE], [LINE]) };
  /** The same files, but the commits after the phase base are these. */
  const commits = (...steps) => {
    const p = plant(t, { remedy: true });
    const branch = p.git('rev-parse', 'HEAD');
    p.git('checkout', '-q', '--detach', p.base);
    for (const files of steps) p.commit(files);
    p.git('checkout', branch, '--', '.');
    return p.problems('onsets');
  };
  are(commits({ ...code, ...both }));
  const wrong = (id) => [SPEC_10, id, 'is not from commit', 'soundExpected'];
  are(commits(code, both), wrong('FR-074'), wrong('SC-026'));
  are(commits(both, code), wrong('FR-074'), wrong('SC-026'));
  are(commits({ ...code, [SPEC_10]: spec10([LINE], []) }, both), wrong('SC-026'));
  are(commits({}), ['no commit', 'soundExpected']);
});

test('onsets without the remedy: a changed Phase 10 file', (t) => {
  const p = plant(t);
  p.write({ [SPEC_10]: spec10([LINE], []) });
  are(p.problems('onsets'), [SPEC_10, 'changed since the phase base']);
  p.commit();
  are(p.problems('onsets'), [SPEC_10, 'changed since the phase base']);
});

// ---- dataFile -----------------------------------------------------------------------------------------------------------

test('dataFile: trial members that are null, and no manual page', (t) => {
  const p = plant(t);
  for (const member of ['demoFile', 'trialRecord', 'segmentEdit', 'narrationEdit']) {
    p.write({ [DATA]: { ...dataOf(), [member]: null } });
    are(p.problems('dataFile'), ['acceptance-seraphis.json', member, 'null']);
  }
  p.write({ [DATA]: { ...dataOf(), plugin: 'profundum' } });
  are(p.problems('dataFile'), 'is about profundum');
  p.write({ [DATA]: dataOf() });
  p.remove(`${EV}/projects/seraphis/manual.html`);
  are(p.problems('dataFile'), ['manual.html', 'is missing']);
});

// ---- startRecord --------------------------------------------------------------------------------------------------------

/** A repository with one commit per step; start.md names the commit of the step `base`. */
function history(t, steps, base) {
  const p = repository(temporary());
  t.after(() => remove(p.root));
  p.git('init', '-q');
  const commits = steps.map((files) => p.commit(files));
  p.write({ [START]: startText(commits[base]) });
  return { commits, problems: problemsOf('startRecord', contextOf({ repo: p.root })) };
}
const FAILED_W17 = { [W17]: { passed: false } };
const PASSED_W17 = { [W17]: { passed: true } };
const PHASE_17_CLOSED = { [ROADMAP]: roadmap(CLOSED) };
const OF_THIS_PHASE = { 'specs/krate-demo-phase18/spec.md': 'spec\n' };

test('startRecord: the right order, also with a W17 record that failed first and one that was written again', (t) => {
  const again = { [W17]: { passed: true, again: true } };
  are(history(t, [FAILED_W17, PASSED_W17, PHASE_17_CLOSED, OF_THIS_PHASE, { [SIDECAR]: '{}\n' }, again], 3).problems);
});

test('startRecord: a phase base without W17\'s commit', (t) => {
  const { commits, problems } = history(t, [PHASE_17_CLOSED, FAILED_W17, PASSED_W17, OF_THIS_PHASE], 1);
  are(problems, [commits[1], 'does not contain W17\'s commit', commits[2]]);
});

test('startRecord: a W17 record that did not pass, and none', (t) => {
  are(history(t, [PHASE_17_CLOSED, FAILED_W17, OF_THIS_PHASE], 2).problems, ['no commit has a passed', W17]);
  are(history(t, [PHASE_17_CLOSED, OF_THIS_PHASE], 1).problems, ['no commit has a passed', W17]);
});

test('startRecord: Phase 17 without its status line', (t) => {
  for (const status of ['', '**Status: OPEN**']) {
    are(history(t, [PASSED_W17, { [ROADMAP]: roadmap(status) }, OF_THIS_PHASE], 2).problems, [ROADMAP, 'no COMPLETE status line']);
  }
  // Closed only after the base.
  are(history(t, [PASSED_W17, OF_THIS_PHASE, PHASE_17_CLOSED], 1).problems, [ROADMAP, 'no COMPLETE status line']);
});

test('startRecord: a commit of this phase from before W17 that is part of the base', (t) => {
  for (const early of [OF_THIS_PHASE, { [SIDECAR]: '{}\n' }]) {
    const { commits, problems } = history(t, [early, PASSED_W17, PHASE_17_CLOSED], 2);
    are(problems, [`commit ${commits[0]}`, 'does not contain W17\'s commit']);
  }
});

test('startRecord: start.md without a base', (t) => {
  const p = plant(t);
  p.write({ [START]: '# Start\n' });
  are(p.problems('startRecord'), 'Phase base');
});

// ---- trialRecords -------------------------------------------------------------------------------------------------------

test('a file opens the drawer in an entry or by an expand', () => {
  const entry = (panels) => ({ segments: [{ actions: [], entry: { panels } }] });
  const action = (a) => ({ segments: [{ actions: [] }, { actions: [{ type: 'presentation', ...a }] }] });
  assert.equal(opensDrawer(entry([{ elementId: 'drawer', expanded: true }])), true);
  assert.equal(opensDrawer(entry([{ elementId: 'drawer', expanded: false }, { elementId: 'other', expanded: true }])), false);
  assert.equal(opensDrawer(action({ action: 'expand', elementId: 'drawer' })), true);
  assert.equal(opensDrawer(action({ action: 'collapse', elementId: 'drawer' })), false);
  assert.equal(opensDrawer(action({ action: 'expand', elementId: 'other' })), false);
});

/** The only trial has these rounds and lessons. */
function trialProblems(t, rounds, lessons) {
  const p = plant(t);
  fs.rmSync(path.join(p.root, trialDir(1)), { recursive: true });
  p.write(trialFiles(1, rounds, lessons));
  return p.problems('trialRecords');
}

test('trialRecords: a good record of each form', (t) => {
  const broken = { complete: false };
  are(trialProblems(t, [broken, {}], [DRAWER('yes'), NAMED]));
  const feedback = (n) => `one feedback about it, after round ${n}`;
  are(trialProblems(t, [broken, { opens: false, feedback: true }, {}], [DRAWER('yes', feedback(2)), NAMED]));
  // The feedback about the drawer is the second one, and it did not help.
  are(trialProblems(t, [{ opens: false, feedback: true }, { opens: false, feedback: true }, { opens: false }],
    ['- Lesson: more | Resolution: no change: a reason', NAMED, DRAWER('no', feedback(2))]));
});

test('trialRecords: no drawer line, two of them, one in another form, no line about the name', (t) => {
  const folder = trialDir(1);
  are(trialProblems(t, [{}], [NAMED]), [folder, '0 lines', 'opens the drawer']);
  are(trialProblems(t, [{}], [DRAWER('yes'), DRAWER('yes'), NAMED]), [folder, '2 lines', 'opens the drawer']);
  are(trialProblems(t, [{}], [DRAWER('perhaps'), NAMED]), [folder, 'has not the form']);
  are(trialProblems(t, [{}], [DRAWER('yes')]), [folder, '0 lines', '"phase16"']);
});

test('trialRecords: a line that says something else than the last file', (t) => {
  const after = 'one feedback about it, after round 1';
  are(trialProblems(t, [{ opens: false, feedback: true }, { opens: false }], [DRAWER('yes', after), NAMED]), [trialDir(1), 'says "yes"', 'round 2', '"no"']);
  are(trialProblems(t, [{}], [DRAWER('no'), NAMED]), [trialDir(1), 'says "no"', '"yes"']);
});

test('trialRecords: the feedback round about the drawer', (t) => {
  const after = (n) => `one feedback about it, after round ${n}`;
  const closed = { opens: false };
  are(trialProblems(t, [closed], [DRAWER('no'), NAMED]), ['round 1', 'names no feedback']);
  are(trialProblems(t, [closed, {}], [DRAWER('yes', after(1)), NAMED]), ['round 1', 'not marked as feedback']);
  are(trialProblems(t, [{ ...closed, feedback: true }, {}], [DRAWER('yes', after(3)), NAMED]), ['round 3', 'does not exist']);
  are(trialProblems(t, [{ ...closed, complete: false, feedback: true }, closed, {}], [DRAWER('yes', after(1)), NAMED]), ['round 1', 'before the first complete round 2']);
  are(trialProblems(t, [{ feedback: true }, {}], [DRAWER('yes', after(1)), NAMED]), ['round 1', 'opens the drawer']);
  are(trialProblems(t, [{ complete: false }], [DRAWER('yes'), NAMED]), 'no round is complete');
});

test('trialRecords: an earlier attempt names the corrected text or datum', (t) => {
  const p = plant(t);
  const corrected = p.commit({ [FORMAT]: 'three\n' });
  const other = p.commit({ 'README.md': 'other\n' });
  p.write({ [DATA]: dataOf(trialDir(2)), ...trialFiles(2, [{}], [DRAWER('yes'), NAMED]) });
  const earlier = (...lessons) => {
    p.write(trialFiles(1, [{ complete: false }], lessons));
    return p.problems('trialRecords');
  };
  const lesson = (resolution) => `- Lesson: a rule was not clear | Resolution: ${resolution}`;
  const folder = trialDir(1);
  are(earlier(lesson(`${corrected.slice(0, 9)} ${FORMAT}`), lesson('no change: a reason')));
  are(earlier(lesson(`${corrected} ${FORMAT} README.md`), lesson(`${other} README.md`)));
  are(earlier(lesson('no change: a reason')), [folder, 'no lesson with a commit']);
  are(earlier('- none'), [folder, 'no lesson with a commit']);
  are(earlier(lesson(`${'d'.repeat(40)} ${FORMAT}`)), [folder, 'does not exist']);
  are(earlier(lesson(`${other} ${FORMAT}`)), [folder, `does not change ${FORMAT}`]);
  are(earlier(lesson(`${other} README.md`)), [folder, 'README.md', 'in no G or E entry']);
  p.write({ [EXCEPTIONS]: `${p.read(EXCEPTIONS)}${row(...entryRow('G1', { files: '`README.md`' }))}\n` });
  are(earlier(lesson(`${other} README.md`)));
  p.remove(`${folder}/record.md`);
  are(p.problems('trialRecords'), [folder, 'record.md is missing']);
});

test('trialRecords: the data file names the last attempt, and no number is left out', (t) => {
  const p = plant(t);
  p.write({ [DATA]: { ...dataOf(), trialRecord: null } });
  are(p.problems('trialRecords'), ['acceptance-seraphis.json', 'no trial yet']);
  p.write({ [DATA]: dataOf(), ...trialFiles(2, [{}], [DRAWER('yes'), NAMED]) });
  are(p.problems('trialRecords'), [trialDir(1), `the last attempt is ${trialDir(2)}`]);
  fs.rmSync(path.join(p.root, trialDir(1)), { recursive: true });
  p.write({ [DATA]: dataOf(trialDir(2)) });
  are(p.problems('trialRecords'), 'not 1 to 1: 2');
});

// ---- sameBuild ----------------------------------------------------------------------------------------------------------

test('sameBuild: two commits, two hosts, a record that did not pass', (t) => {
  const p = plant(t);
  const at = (lane, name = 'result.json') => `${EV}/records/lane-${lane}/${name}`;
  const change = (file, edit) => {
    const original = p.read(file);
    p.edit(file, edit);
    const problems = p.problems('sameBuild');
    p.write({ [file]: original });
    return problems;
  };
  are(change(at('b16-profundum'), (record) => { record.head = '3'.repeat(40); }), ['two commits', BUILT, '3'.repeat(40)]);
  are(change(at('a16-profundum'), (record) => { record.checks[0].detail.hostSha256 = OTHER; }), ['lane-a16-profundum', OTHER, HOST]);
  for (const lane of ['b16-seraphis', 'b16-profundum', 'a16-seraphis', 'a16-profundum']) {
    are(change(at(lane), (record) => { record.pass = false; }), [`lane-${lane}`, 'did not pass']);
  }
  p.edit(at('b16-profundum'), (record) => { record.binaries.host.sha256 = OTHER; });
  are(p.problems('sameBuild'), 'lane-a16-profundum used the host', ['two hosts', HOST, OTHER]);
  p.remove(at('b16-seraphis'));
  are(p.problems('sameBuild'), 'lane-b16-seraphis');
});

test('sameBuild: Profundum\'s voices are Phase 16\'s four, or lane V16 has checked new ones', (t) => {
  const p = plant(t);
  const file = `${EV}/records/lane-v16-profundum/record.json`;
  p.edit(file, (record) => { record.files[2].sha256 = OTHER; });
  are(p.problems('sameBuild'), ['lane-v16-profundum', 'voice_3', OTHER]);
  assert.deepEqual(p.lines, []);
  p.edit(file, (record) => { record.head = '4'.repeat(40); });
  are(p.problems('sameBuild'));
  assert.equal(p.lines.length, 1);
  assert.match(p.lines[0], /replaced voice files.*voice_3/);

  const others = plant(t);
  others.edit(`${EV}/records/lane-a16-profundum/result.json`, (record) => { record.checks[1].pass = false; });
  are(others.problems('sameBuild'), ['lane-a16-profundum', 'not recorded with the 4 voice files']);
  others.edit(`${EV}/records/lane-a16-profundum/result.json`, (record) => { Object.assign(record, { demoSha256: OTHER }).checks[1].pass = true; });
  are(others.problems('sameBuild'), ['lane-a16-profundum', 'not recorded with the 4 voice files']);
});

// ---- the commits --------------------------------------------------------------------------------------------------------

test('textsInOneCommit: a commit with rules.ts alone, or without one of the texts', (t) => {
  const p = plant(t);
  const alone = p.commit({ [RULES]: 'three\n' });
  are(p.problems('textsInOneCommit'), [alone, FORMAT], [alone, AUTHORING]);

  const half = plant(t);
  const commit = half.commit({ [RULES]: 'three\n', [FORMAT]: 'three\n' });
  are(half.problems('textsInOneCommit'), [commit, AUTHORING]);

  half.git('checkout', '-q', '--detach', half.base);
  half.write({ [START]: startText(half.base) });
  are(half.problems('textsInOneCommit'), ['no commit', RULES]);
});

test('snapshotBeforeExamples: examples in a commit without the snapshot, and none', (t) => {
  const p = plant(t);
  p.git('checkout', '-q', '--detach', p.base);
  are(p.problems('snapshotBeforeExamples'), 'no commit adds a file');
  const early = p.commit({ [EXAMPLE]: '{}\n' });
  p.commit({ [SNAPSHOT]: '{}\n' });
  are(p.problems('snapshotBeforeExamples'), [early, SNAPSHOT]);

  // In one commit both are there.
  p.git('checkout', '-q', '--detach', p.base);
  p.commit({ [EXAMPLE]: '{}\n', [SNAPSHOT]: '{}\n' });
  are(p.problems('snapshotBeforeExamples'));
});

// ---- voiceWording -------------------------------------------------------------------------------------------------------

test('voiceWording: both phrases, in the Markdown of evidence/ and in the trial\'s record.md', (t) => {
  const p = plant(t);
  const record = `${trialDir(1)}/record.md`;
  const original = p.read(record);
  for (const phrase of ['your voice', 'user\'s voice']) {
    for (const file of [`${EV}/lanes.md`, `${EV}/records/lane-h18/judgement.md`]) {
      p.write({ [file]: `# Title\n\nPut ${phrase} files there.\n` });
      are(p.problems('voiceWording'), [`${file}:3`, `"${phrase}"`]);
      p.remove(file);
    }
    p.write({ [record]: `${original}${phrase}\n` });
    are(p.problems('voiceWording'), [record, `"${phrase}"`]);
    p.write({ [record]: original });
  }
  p.write({ [`${EV}/lanes.md`]: 'The voice files. Your\nvoice, and the user’s voice.\n', [`${EV}/a.txt`]: 'your voice\n' });
  are(p.problems('voiceWording'), ['lanes.md:1', '"Your voice"'], ['lanes.md:2', '"user’s voice"']);
});
