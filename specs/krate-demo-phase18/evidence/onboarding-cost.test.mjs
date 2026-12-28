// Tests for onboarding-cost.mjs (specs/krate-demo-phase18 tasks.md T031; plan 3.9, 7.4; SC-014, FR-032).
// Run: node --test specs/krate-demo-phase18/evidence/onboarding-cost.test.mjs
// Everything is planted for an invented plugin in a git repository in a temporary folder. Starts git only.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { git } from './lane-common.mjs';
import { BEGIN, countCost, END, guardedLines, lineCount, main } from './onboarding-cost.mjs';

const EV = 'specs/later-phase/evidence';
const P16 = 'specs/krate-demo-phase16/evidence';
const APP = 'apps/krate-demo';
const SRC = 'plugins/alpha/src';
const DATA_FILE = `${EV}/acceptance-alpha.json`;

const DATA = {
  schemaVersion: 1, plugin: 'alpha', bundle: 'build/t/Alpha.vst3', host: 'build/t/host.exe', sidecar: 'plugins/alpha/demo/metadata.json',
  runConfiguration: `${EV}/projects/alpha/run-configuration.json`,
  manual: { file: `${EV}/projects/alpha/manual.html`, url: 'https://example.com/alpha/manual.html' },
  demoFile: null, trialRecord: null, segmentEdit: null, narrationEdit: null,
};
const DATA_TEXT = `${JSON.stringify(DATA, null, 2)}\n`;
const DATA_LINES = DATA_TEXT.split('\n').length - 1;

/** `n` lines, each ended by a newline. */
const lines = (n) => Array.from({ length: n }, (_, i) => `line ${i}\n`).join('');

function write(repo, files) {
  for (const [name, content] of Object.entries(files)) {
    const file = path.join(repo, name);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, content);
  }
}

function runGit(repo, ...args) {
  const { status, stdout } = git(['-C', repo, '-c', 'user.name=t', '-c', 'user.email=t@example.com', '-c', 'commit.gpgsign=false',
    '-c', 'core.safecrlf=false', ...args]);
  assert.equal(status, 0, args.join(' '));
  return stdout.trim();
}

function commit(repo) {
  runGit(repo, 'add', '-A');
  runGit(repo, 'commit', '-q', '-m', 'planted');
  return runGit(repo, 'rev-parse', 'HEAD');
}

/** A phase base, a commit after it, and a working tree with changed, deleted and untracked files. */
function plantedRepo(t) {
  const repo = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-cost-'));
  t.after(() => fs.rmSync(repo, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  runGit(repo, 'init', '-q');
  write(repo, {
    [`${APP}/src/a.ts`]: lines(10),
    [`${APP}/src/gone.ts`]: lines(3),
    [`${APP}/src/same.ts`]: lines(50),
    [`${APP}/tests/unit/a.test.ts`]: lines(8),
    [`${APP}/authoring/examples/beta/walkthrough.json`]: lines(4),
    [`${P16}/trial-rules.mjs`]: lines(6),
    [`${P16}/trial-rules.test.mjs`]: lines(6),
    [`${SRC}/controller/presentation_schema.cpp`]: lines(20),
    [`${SRC}/ui/presentation_adapter.h`]: lines(7),
    [`${SRC}/controller/controller.cpp`]: `${lines(5)}#if KRATE_PRESENTATION_API\n${lines(2)}#endif\n${lines(5)}`,
    [`${SRC}/processor/processor.cpp`]: lines(30),
    'plugins/beta/src/ui/presentation_adapter.h': lines(70),
    'README.md': lines(5),
  });
  const base = commit(repo);

  write(repo, { [`${APP}/src/a.ts`]: `${lines(10)}one more\n` });
  commit(repo);

  write(repo, {
    [`${APP}/src/a.ts`]: `${lines(9)}changed\none more\n`, // against the base 2 added, 1 removed
    [`${APP}/src/new.ts`]: lines(12), // untracked
    [`${P16}/trial-rules.mjs`]: `${lines(6)}more\n`, // 1 added
    [`${P16}/trial-rules.test.mjs`]: `${lines(6)}more\nmore\n`, // 2 added: a test
    [`${P16}/acceptance.md`]: lines(90), // no script
    [`${APP}/tests/unit/a.test.ts`]: lines(5), // 3 removed
    [`${APP}/tests/fixtures/new.json`]: lines(40), // untracked
    [`${APP}/authoring/examples/alpha/walkthrough.json`]: lines(11), // untracked: an example, so not among the tests
    [`${APP}/authoring/examples/alpha/action.json`]: lines(2),
    [DATA.sidecar]: lines(31),
    [DATA.runConfiguration]: lines(13),
    [`${EV}/projects/alpha/lane-data.json`]: lines(9),
    [DATA.manual.file]: lines(500),
    [DATA_FILE]: DATA_TEXT,
    'README.md': lines(60),
  });
  fs.rmSync(path.join(repo, `${APP}/src/gone.ts`)); // 3 removed
  return { repo, base, dataFile: DATA_FILE, file: path.join(repo, 'onboarding.md') };
}

function run(argv, seams) {
  const said = [];
  const code = main(argv, { ...seams, say: (line) => said.push(line) });
  return { code, out: said.join('\n'), last: said.at(-1) };
}

// ---- counting ---------------------------------------------------------------------------------------------------------

test('lineCount: the newline-terminated lines', () => {
  const count = (text) => lineCount(Buffer.from(text));
  assert.equal(count(''), 0);
  assert.equal(count('a\nb\n'), 2);
  assert.equal(count('a\r\nb\r\n'), 2);
  assert.equal(count('a\n\nb'), 2); // the last line has no newline
  assert.equal(count('PNG\n\0\n\n'), 0); // binary: git diff --numstat gives no number either
});

test('guardedLines: the blocks of the presentation build, without what is built when it is off', () => {
  assert.equal(guardedLines(lines(4)), 0);
  assert.equal(guardedLines('a\n#if KRATE_PRESENTATION_API\nb\n#endif\nc\n'), 3);
  assert.equal(guardedLines('#if KRATE_PRESENTATION_API\r\nb\r\n#else\r\nc\r\n#endif\r\nd\r\n'), 4); // without c and d
  assert.equal(guardedLines('#if KRATE_PRESENTATION_API\n#ifdef X\nb\n#else\nc\n#endif\nd\n#endif  // end\ne\n'), 8);
  assert.equal(guardedLines('#if OTHER\nb\n#endif\n#if KRATE_PRESENTATION_API\nb\n#endif\n'), 3);
});

test('planted files are counted to the line', (t) => {
  const rows = countCost(plantedRepo(t));
  assert.deepEqual(Object.fromEntries(rows.map((row) => [row.id, [row.files, row.lines]])), {
    sidecar: [1, 31],
    configuration: [3, 13 + 9 + DATA_LINES], // without the manual's 500 lines
    examples: [2, 11 + 2],
    pipeline: [4, (2 + 1) + 3 + 12 + 1], // a.ts, gone.ts, new.ts, trial-rules.mjs
    tests: [3, 2 + 3 + 40], // trial-rules.test.mjs, a.test.ts, new.json
    presentation: [3, 20 + 7 + 4], // two files of its own and one block of controller.cpp
  });
  const how = Object.fromEntries(rows.map((row) => [row.id, row.how]));
  assert.match(how.pipeline, /15 added, 4 removed/);
  assert.match(how.tests, /42 added, 3 removed/);
  assert.match(how.configuration, /run-configuration\.json.*lane-data\.json.*acceptance-alpha\.json/);
  assert.doesNotMatch(how.configuration, /manual\.html/);
});

test('the numbers stay when the working tree is committed', (t) => {
  const seams = plantedRepo(t);
  const before = countCost(seams);
  commit(seams.repo);
  assert.deepEqual(countCost(seams), before);
});

// ---- the command ------------------------------------------------------------------------------------------------------

const blockOf = (out) => out.slice(out.indexOf(BEGIN), out.indexOf(END) + END.length);

test('without --check: prints the table between the markers and writes nothing', (t) => {
  const seams = plantedRepo(t);
  const { code, out } = run([], seams);
  assert.equal(code, 0);
  const table = blockOf(out).split('\n').filter((line) => line.startsWith('|'));
  assert.equal(table.length, 2 + 6);
  assert.deepEqual(table.filter((line) => line.includes(`${SRC}/`)).length, 1); // the presentation code: a line of its own
  assert.ok(!fs.existsSync(seams.file));
});

test('--check: 0 for an equal table, 1 when it differs, naming the row', (t) => {
  const seams = plantedRepo(t);
  const block = blockOf(run([], seams).out);
  const check = (text) => {
    fs.writeFileSync(seams.file, text);
    return run(['--check'], seams);
  };

  const equal = check(`# Cost\n\nText before.\n\n${block}\n\nText after.\n`);
  assert.equal(equal.code, 0, equal.out);
  assert.match(equal.last, /^onboarding-cost: PASS/);
  assert.equal(check(`# Cost\n\n${block}\n`.replaceAll('\n', '\r\n')).code, 0); // a checkout with CRLF

  assert.ok(block.includes('| 31 |'));
  const wrong = check(`${block.replace('| 31 |', '| 32 |')}\n`);
  assert.equal(wrong.code, 1);
  assert.match(wrong.out, /Sidecar.*\| 31 \|/);
  assert.match(wrong.last, /^onboarding-cost: FAIL/);
  const without = check(`${block.split('\n').filter((line) => !line.startsWith('| Tests')).join('\n')}\n`);
  assert.equal(without.code, 1);
  assert.match(without.out, /\| Tests/);

  // Only what is between the two markers counts, and they are there once.
  assert.equal(check(`${block.replace(BEGIN, '').replace(END, '')}\n`).code, 1);
  assert.equal(check(`${block}\n${block}\n`).code, 1);

  // A later change makes a table wrong that was right.
  assert.equal(check(`${block}\n`).code, 0);
  fs.appendFileSync(path.join(seams.repo, DATA.sidecar), 'one more\n');
  const stale = run(['--check'], seams);
  assert.equal(stale.code, 1);
  assert.match(stale.out, /Sidecar.*\| 32 \|/);
});

test('no number is a bar', (t) => {
  const seams = plantedRepo(t);
  write(seams.repo, { [`${APP}/src/new.ts`]: lines(50_000), [DATA.sidecar]: lines(1) });
  const { code, out } = run([], seams);
  assert.equal(code, 0);
  fs.writeFileSync(seams.file, out);
  assert.equal(run(['--check'], seams).code, 0);
});

test('refused with exit code 2, naming what is missing', (t) => {
  const seams = plantedRepo(t);
  const refused = (argv, change, pattern) => {
    const { code, last } = run(argv, { ...seams, ...change });
    assert.equal(code, 2, last);
    assert.match(last, pattern);
  };
  refused(['--write'], {}, /usage:/);
  refused(['--check', '--check'], {}, /usage:/);
  refused(['--check'], {}, /onboarding\.md/); // not written yet
  refused([], { dataFile: `${EV}/none.json` }, /none\.json/);
  refused([], { base: 'e'.repeat(40) }, /e{40}/);
  fs.rmSync(path.join(seams.repo, DATA.sidecar));
  refused([], {}, /alpha[\\/]demo[\\/]metadata\.json/);
});
