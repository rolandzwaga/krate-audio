// Tests for check-phase27.mjs (specs/krate-demo-phase27 tasks.md T093; plan 3.10; SC-015, SC-017, SC-019).
// Run: node --test specs/krate-demo-phase27/evidence/check-phase27.test.mjs
// A small finished phase is planted in memory. Each case changes one thing in a copy of it and expects exactly one rule to
// name it. The real tree is not looked at here: the script itself does that. One case reads a planted git repository.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { main, problemsOf, RULES, treeOf } from './check-phase27.mjs';
import { PLUGINS } from './lane-common.mjs';

const PHASE = 'specs/krate-demo-phase27';
const EV = `${PHASE}/evidence`;
const GATES = `${EV}/records/gates`;
const SKILL = '.claude/skills/vst-guide';
const LINT = 'tools/lint-plugin-editor-windows.js';
const MARK = 'editor-window-ok';
const HEAD = 'a'.repeat(40);
const SEVEN = ['vorago', 'iterum', 'gradus', 'innexus', 'membrum', 'disrumpo', 'ruinae'];

const table = (head, ...rows) => [head, head.map(() => '---'), ...rows].map((cells) => `| ${cells.join(' | ')} |`).join('\n');
const line = (step, command, exit, lastLine) => JSON.stringify({ step, head: HEAD, command, exit, lastLine });
const gate = (step, programs, { bin = '', exit = 0 } = {}) => line(step, `node tools/run-gate.js --share 4 ${bin}${programs}`, exit,
  exit === 0 ? `GATE GREEN ${programs.split(' ').map((name) => `${name} cases=3 assertions=9`).join(' | ')} wall=1s` : 'GATE RED 1 problem');

const BLIND = Array.from({ length: 8 }, (_, i) => [`Blind spot ${i + 1}, a \`static\` (in \`x/${i}.cpp:1-2\`)`, `FR-04${i}, and more`]);
const SPEC = [
  '  - **IT-1** [probe]: a defect.', '  - **IN-4** [not shown red]: another.',
  `- **FR-046. Exceptions** carry \`${MARK}: <reason>\`.`, '',
  table(['Below `plugins/shared/src/`', 'What it is', 'Why'], ['`ui/store.cpp:25`, :30', 'the map', 'per computer']), '',
  '- **FR-055. What no lint can see**, stated in the header.', '', table(['Blind spot', 'Covered by'], ...BLIND), '', '### F. Documents',
].join('\n');

const STATEMENTS = [
  '# Statements', '', '`compliance.md` must hold the text below in full.', '',
  '## IN-4', '', 'IN-4 is not shown red. `Innexus_DropTargetPerWindow` proves the fixed form.', '',
  '## Markers beyond FR-046', '',
  table(['File', 'Symbol', 'Reason in the marker', 'Why'], ['`plugins/shared/src/ui/watch.h`', 'counter', 'test counter', 'tests only']), '',
  '## Exclusions, by plugin', '',
  table(['Plugin', 'Excluded instances and reasons'], ...PLUGINS.map(({ prefix }) =>
    [prefix, prefix === 'Iterum' ? '`0:CFrame/1:Logo`: shows only a logo' : 'none'])), '',
  '## Other editor bugs', '',
  table(['Id', 'Candidate', 'Test', 'Outcome'], ['X-IT-1', 'a page', '`Iterum_Page`', 'red'],
    ['X-GR-1', 'dimming', '`Gradus_Dim`', 'not a bug']), '',
  '## Plugins without a fix', '', 'Seraphis: nothing was fixed. Profundum too. So also Vorago, Gradus, Membrum, Disrumpo.', '',
].join('\n');

const DEFECTS = [
  { id: 'IT-1', plugin: 'iterum', needs: [{ kind: 'differs' }] },
  { id: 'IN-4', plugin: 'innexus', needs: [], reason: 'headless' },
  { id: 'X-IT-1', plugin: 'iterum', needs: [{ case: 'Iterum_Page' }], outcome: 'red' },
  { id: 'X-GR-1', plugin: 'gradus', needs: [{ case: 'Gradus_Dim' }], outcome: 'not a bug' },
];

const changelog = (...entries) => ['# Changelog', '', '## [Unreleased]', '', '### Fixed', '', ...entries.map((e) => `- **${e}**`), '',
  '## [1.0.0]', '', '- old one', '- old two', '- old three', ''].join('\n');
const NEW_ENTRIES = { iterum: ['a', 'b', 'c'], innexus: ['a', 'b'], ruinae: ['a', 'picker'] };

/** The finished phase: { now: { file: text }, base: { file: text } }. */
function finished() {
  const now = {
    'CLAUDE.md': `\`EditorWindows\`, \`ViewSlot\`, \`checkEditorWindows\`, \`${LINT}\``,
    [`${SKILL}/THREAD-SAFETY.md`]: 'EditorWindows and ViewSlot, checkEditorWindows',
    [`${SKILL}/PITFALLS.md`]: ['### Pitfall 11: Views', '', `EditorWindows and ViewSlot, ${LINT}`, '', table(['Blind spot', 'Covered by'], ...BLIND),
      '', '### Pitfall 12: Other', ''].join('\n'),
    [`${SKILL}/UI-COMPONENTS.md`]: 'a counter',
    '.claude/skills/code-review/VST-REVIEW.md': 'EditorWindows',
    [LINT]: ['#!/usr/bin/env node', '// A lint.', ...BLIND.flatMap(([spot, by]) => [`//   ${spot}`, `//     -> ${by}`]), "'use strict';", ''].join('\n'),
    [`${PHASE}/spec.md`]: SPEC,
    [`${PHASE}/plan.md`]: table(['Id', 'Candidate'], ['X-IT-1', 'a'], ['X-GR-1', 'b']),
    [`${PHASE}/compliance.md`]: `# Compliance\n\nThe statements:\n\n${STATEMENTS.replace(/^## /gm, '### ')}`,
    [`${EV}/compliance-statements.md`]: STATEMENTS,
    [`${EV}/defects.json`]: JSON.stringify(DEFECTS),
    [`${EV}/moved-names.md`]: table(['old name', 'plugin', 'named in (P19 or P20 file)', 'replacement'],
      ['`Controller::oldPage()`', 'Vorago', '`specs/krate-demo-phase20/plan.md:585`', '`windows_.of(editor)`'],
      ['the active-editor pointer', 'Vorago', 'specs/krate-demo-phase20/plan.md:12', '`EditorWindows`']),
    'specs/krate-demo-phase20/plan.md': 'calls `oldPage()` once.\nThe active-editor pointer.',
    'plugins/vorago/src/controller/controller.cpp': 'windows_.of(editor)',
    'plugins/shared/src/ui/editor_windows.h': 'class EditorWindows {};',
    'plugins/shared/src/ui/store.cpp': `// ${MARK}: a\nstatic int a;\n// ${MARK}: b\nstatic int b;`,
    'plugins/shared/src/ui/watch.h': `// ${MARK}: test counter\nstatic int n;`,
    'plugins/iterum/tests/unit/vst/editor_windows_test.cpp': 'TEST_CASE("Iterum_Page",\n          "[iterum][ui]") {}',
    'plugins/gradus/tests/unit/ui/editor_windows_test.cpp': 'TEST_CASE("Gradus_Dim", "[gradus]") {}',
  };
  const base = {};
  for (const { folder } of PLUGINS) {
    now[`plugins/${folder}/version.json`] = base[`plugins/${folder}/version.json`] = '{}';
    base[`plugins/${folder}/CHANGELOG.md`] = changelog('a');
    now[`plugins/${folder}/CHANGELOG.md`] = changelog(...(NEW_ENTRIES[folder] ?? ['a']));
    now[`${EV}/records/probe-lists/${folder}.txt`] = `checked "0:CFrame"\n${folder === 'iterum' ? 'excluded "0:CFrame/1:Logo: shows only a logo"\n' : ''}`;
  }
  for (const step of ['2', '3', '4', '7', '8', '9', '10', '11', '12', '13', '14', '15', '16']) {
    now[`${GATES}/${step}.jsonl`] = [
      line(step, 'build/windows-x64-release/bin/Release/shared_tests.exe "a case"', 42, 'assertions: 1 | 1 failed'),
      gate(step, 'approval_tests'),
      gate(step, 'profundum_tests', { bin: '--bin build/krate-demo-probes/bin/Release ' }),
      gate(step, 'shared_tests plugin_tests'), ''].join('\n');
  }
  now[`${GATES}/5.jsonl`] = SEVEN.map((p) => line('5', `node ${EV}/red-run.mjs --plugin ${p} --write`, 0, 'RED RUN PASS')).join('\n');
  for (const p of SEVEN) now[`${EV}/red/${p}.txt`] = `command: node ${EV}/red-run.mjs --plugin ${p} --write\nHEAD: ${HEAD}\nX-IT-1: red\nRED RUN PASS\n`;
  for (const [id, name] of [['a27', 'asan'], ['p27', 'bundles'], ['w27', 'windows'], ['s27', 'compare']]) {
    now[`${EV}/lane-${id}-${name}.mjs`] = "import { runWithProfile } from './test-profile.mjs';";
    now[`${EV}/records/lane-${id}/result.json`] = JSON.stringify({ passed: true, lastLine: 'PASS', build: { command: 'cmake' } });
  }
  return { now, base };
}

/** A tree in memory with the functions of treeOf. */
const planted = ({ now, base }) => ({
  exists: (file) => file in now,
  text: (file) => {
    if (!(file in now)) throw new Error(`${file} is missing`);
    return now[file];
  },
  files: (...folders) => Object.keys(now).filter((file) => folders.some((folder) => file.startsWith(`${folder}/`))),
  baseText: (file) => {
    if (!(file in base)) throw new Error(`${file} is not in the phase base`);
    return base[file];
  },
  changed: (files) => files.filter((file) => now[file] !== base[file]),
});

/** Changes one thing in the finished phase; `rule` alone must then give problems, one of them fitting `wanted`. */
const covered = new Set();
function negative(name, rule, wanted, change) {
  covered.add(rule);
  test(`${rule}: ${name}`, () => {
    const phase = finished();
    change(phase.now, phase.base);
    const result = problemsOf(planted(phase));
    const red = Object.keys(result).filter((key) => result[key].length > 0);
    assert.deepEqual(red, [rule], JSON.stringify(result, null, 2));
    assert.ok(result[rule].some((problem) => wanted.test(problem)), result[rule].join('\n'));
  });
}
const replaceIn = (file, from, to) => (now) => {
  assert.ok(now[file].includes(from), `${file} does not hold "${from}"`);
  now[file] = now[file].replace(from, () => to);
};
/** The statements and the compliance.md that holds them, changed alike. */
const inStatements = (from, to) => (now) => {
  replaceIn(`${EV}/compliance-statements.md`, from, to)(now);
  replaceIn(`${PHASE}/compliance.md`, from, to)(now);
};
const append = (step, ...lines) => (now) => { now[`${GATES}/${step}.jsonl`] += `${lines.join('\n')}\n`; };

test('the finished phase is green', () => {
  assert.deepEqual(problemsOf(planted(finished())), Object.fromEntries(Object.keys(RULES).map((rule) => [rule, []])));
});

test('a rule that has nothing to look at is red', () => {
  const result = problemsOf(planted({ now: {}, base: {} }));
  for (const [rule, problems] of Object.entries(result)) assert.ok(problems.length > 0, `${rule} is green on an empty tree`);
});

// ---- SC-015 ---------------------------------------------------------------------------------------------------------------

negative('the lint is not named', 'claudeMd', /lint/, replaceIn('CLAUDE.md', LINT, 'a lint'));
negative('the probe is not named', 'claudeMd', /probe/, replaceIn('CLAUDE.md', 'checkEditorWindows', 'a probe'));
negative('the shared solution is not named', 'claudeMd', /EditorWindows/, replaceIn('CLAUDE.md', '`EditorWindows`', 'it'));
for (const old of ['activeEditor_', 'updateBannerView_', 'startPolling()', 'stopPolling()']) {
  negative(`still teaches ${old}`, 'claudeMd', /line 2/, (now) => { now['CLAUDE.md'] += `\n${old}`; });
}

negative('an example with activeEditor_', 'skillFiles', /UI-COMPONENTS\.md.*activeEditor_/,
  (now) => { now[`${SKILL}/UI-COMPONENTS.md`] += '\nactiveEditor_ = editor;'; });
negative('activeEditor_ in the review guide', 'skillFiles', /VST-REVIEW\.md.*activeEditor_/,
  (now) => { now['.claude/skills/code-review/VST-REVIEW.md'] += '\nactiveEditor_ = nullptr'; });
negative('no file names the probe', 'skillFiles', /probe/, replaceIn(`${SKILL}/THREAD-SAFETY.md`, 'checkEditorWindows', ''));
negative('THREAD-SAFETY.md without the shared solution', 'skillFiles', /THREAD-SAFETY\.md.*ViewSlot/,
  replaceIn(`${SKILL}/THREAD-SAFETY.md`, 'ViewSlot', 'slots'));

negative('a row is missing in the header of the lint', 'blindSpots', /lint-plugin-editor-windows\.js.*Blind spot 3/,
  replaceIn(LINT, '//   Blind spot 3', '//   Blind area 3'));
negative('a row stands below the header only', 'blindSpots', /Blind spot 8/, (now) => {
  now[LINT] = now[LINT].replace('//   Blind spot 8', "const a = 1;\n//   Blind spot 8");
});
negative('Pitfall 11 has another cover', 'blindSpots', /Pitfall 11.*Blind spot 5/, replaceIn(`${SKILL}/PITFALLS.md`, 'FR-044, and more', 'nothing'));
negative('the row stands in Pitfall 12', 'blindSpots', /Pitfall 11.*Blind spot 8/, (now) => {
  const file = `${SKILL}/PITFALLS.md`;
  const row = now[file].split('\n').find((text) => text.includes('Blind spot 8'));
  now[file] = `${now[file].replace(row, '')}${row}\n`;
});

negative('a fixed defect has no entry', 'changelogs', /innexus.*1 fix.*IN-4.*0 new/, (now) => {
  now['plugins/innexus/CHANGELOG.md'] = changelog('a');
});
negative('a red X- id has no entry', 'changelogs', /iterum.*2 fixes.*X-IT-1.*1 new/, (now) => {
  now['plugins/iterum/CHANGELOG.md'] = changelog('a', 'b');
});
negative('the picker fix is not in Ruinae', 'changelogs', /ruinae.*FR-031/, (now) => { now['plugins/ruinae/CHANGELOG.md'] = changelog('a'); });
negative('an entry below a released version does not count', 'changelogs', /innexus/, (now) => {
  now['plugins/innexus/CHANGELOG.md'] = `${changelog('a')}- **new, but at the wrong place**\n`;
});
negative('nothing fixed, and nobody says so', 'changelogs', /seraphis.*Plugins without a fix/, inStatements('Seraphis: nothing', 'Nothing'));
negative('a defect of the spec is not in defects.json', 'changelogs', /IT-9/, (now) => { now[`${PHASE}/spec.md`] += '\n**IT-9** [probe]: x'; });

negative('more than a version changed', 'versions', /plugins\/gradus\/version\.json/, (now) => { now['plugins/gradus/version.json'] = '{"version":"2"}'; });
const bumped = (next, heading) => {
  const phase = finished();
  const text = (version) => `{\n  "version": "${version}",\n  "name": "Iterum"\n}\n`;
  phase.base['plugins/iterum/version.json'] = text('1.0.0');
  phase.now['plugins/iterum/version.json'] = next;
  phase.now['plugins/iterum/CHANGELOG.md'] = phase.now['plugins/iterum/CHANGELOG.md'].replace('## [Unreleased]', heading);
  return { result: problemsOf(planted(phase)), text };
};
test('versions and changelogs: a bump that the CHANGELOG names is allowed, and its entries count', () => {
  const { text } = bumped('', '');
  const { result } = bumped(text('1.0.1'), '## [1.0.1] - 2026-12-28');
  assert.deepEqual([result.versions, result.changelogs], [[], []]);
});
test('versions: a bump without its CHANGELOG heading, or with another change, is red', () => {
  const { text } = bumped('', '');
  assert.match(bumped(text('1.0.1'), '## [Unreleased]').result.versions.join(), /iterum/);
  assert.match(bumped(text('1.0.1').replace('Iterum', 'Other'), '## [1.0.1] - 2026-12-28').result.versions.join(), /iterum/);
});

negative('the list is empty', 'movedNames', /no row/, (now) => { now[`${EV}/moved-names.md`] = table(['old name', 'plugin', 'named in', 'replacement']); });
negative('the old name is not in the named file', 'movedNames', /oldPage.*phase20\/plan\.md/,
  replaceIn('specs/krate-demo-phase20/plan.md', 'oldPage()', 'otherPage()'));
negative('the named file is of another phase', 'movedNames', /names no file/,
  replaceIn(`${EV}/moved-names.md`, 'specs/krate-demo-phase20/plan.md:585', 'specs/krate-demo-phase18/plan.md:1'));
negative('the replacement is not in the source', 'movedNames', /pageOf/, replaceIn(`${EV}/moved-names.md`, 'windows_.of(editor)', 'windows_.pageOf(editor)'));
negative('the replacement is prose', 'movedNames', /no replacement/, replaceIn(`${EV}/moved-names.md`, '`EditorWindows`', 'none'));

// ---- SC-017 ---------------------------------------------------------------------------------------------------------------

negative('a step has no record', 'gateRecords', /step 9: no record/, (now) => { delete now[`${GATES}/9.jsonl`]; });
negative('the last run is red', 'gateRecords', /step 7.*exit 1/, append('7', gate('7', 'vorago_tests', { exit: 1 })));
negative('step 14 has no run in the ON tree', 'gateRecords', /step 14.*krate-demo-probes/,
  replaceIn(`${GATES}/14.jsonl`, '--bin build/krate-demo-probes/bin/Release ', ''));
negative('step 15 has only a red run in the ON tree', 'gateRecords', /step 15.*krate-demo-probes/, (now) => {
  const lines = now[`${GATES}/15.jsonl`].split('\n');
  lines[2] = gate('15', 'profundum_tests', { bin: '--bin build/krate-demo-probes/bin/Release ', exit: 1 });
  now[`${GATES}/15.jsonl`] = lines.join('\n');
});
negative('step 8 names approval_tests, but no case of it ran', 'gateRecords', /step 8.*approval_tests/,
  replaceIn(`${GATES}/8.jsonl`, 'GATE GREEN approval_tests cases=3', 'GATE GREEN shared_tests cases=3'));
negative('a line that is no JSON', 'gateRecords', /7\.jsonl:5/, append('7', '{"step":', gate('7', 'vorago_tests')));
negative('a line of another step', 'gateRecords', /7\.jsonl:5.*step/, append('7', gate('8', 'vorago_tests')));

negative('a red run is missing in the record', 'redRuns', /ruinae.*5\.jsonl/, replaceIn(`${GATES}/5.jsonl`, '--plugin ruinae', '--plugin other'));
negative('the last red run of a plugin failed', 'redRuns', /gradus.*FAIL/,
  append('5', '', line('5', `node ${EV}/red-run.mjs --plugin gradus --write`, 1, 'RED RUN FAIL GR-1')));
negative('a file says FAIL', 'redRuns', /red\/vorago\.txt.*FAIL/, replaceIn(`${EV}/red/vorago.txt`, 'RED RUN PASS', 'RED RUN FAIL VO-1'));
negative('a file is missing', 'redRuns', /red\/membrum\.txt/, (now) => { delete now[`${EV}/red/membrum.txt`]; });
negative('a file does not name its command', 'redRuns', /red\/iterum\.txt.*command/, replaceIn(`${EV}/red/iterum.txt`, 'red-run.mjs', 'x.mjs'));

for (const command of ['node tools/gen-symbols.js', 'cmake --build build --target shared_tests', 'cdb.exe -cf cmds.txt']) {
  negative(`"${command}" is no start of a test`, 'commands', /7\.jsonl:5/, append('7', line('7', command, 0, 'ok'), gate('7', 'vorago_tests')));
}
test('commands: a test program below the debugger or with a quoted path is a start of a test', () => {
  const phase = finished();
  append('7', line('7', '"C:/Program Files (x86)/Debuggers/cdb.exe" -cf F:\\tmp\\c.txt F:\\x\\plugin_tests.exe "a case"', 0, 'ok'),
    line('7', '"F:/a folder/vorago_tests.exe" [ui]', 0, 'ok'), gate('7', 'vorago_tests'))(phase.now);
  assert.deepEqual(problemsOf(planted(phase)).commands, []);
});

negative('a gate that touched the settings, repeated green', 'settings', /3\.jsonl:5/,
  append('3', line('3', 'node tools/run-gate.js shared_tests', 1, 'GATE RED settings: the seeded update_state.json of Iterum changed'), gate('3', 'shared_tests')));
negative('a lane that touched the settings', 'settings', /lane-p27/,
  replaceIn(`${EV}/records/lane-p27/result.json`, '"PASS"', '"GATE RED settings: Iterum"'));

negative('a lane has not run', 'lanes', /^open: .*lane-w27/, (now) => { delete now[`${EV}/records/lane-w27/result.json`]; });
negative('a record without a command', 'lanes', /lane-a27.*command/, replaceIn(`${EV}/records/lane-a27/result.json`, '"command"', '"text"'));
negative('a script without the profile', 'lanes', /lane-s27-compare\.mjs/, replaceIn(`${EV}/lane-s27-compare.mjs`, './test-profile.mjs', './other.mjs'));

// ---- SC-019 and the statements ---------------------------------------------------------------------------------------------

negative('the reason is gone', 'statementIn4', /IN-4/, inStatements('`Innexus_DropTargetPerWindow` proves the fixed form.', 'It is so.'));

negative('a plugin is still open', 'statementExclusions', /Vorago.*open/, inStatements('| Vorago | none |', '| Vorago | open (T150) |'));
negative('a plugin has no row', 'statementExclusions', /Membrum/, inStatements('| Membrum | none |\n', ''));
negative('an excluded view is not named', 'statementExclusions', /Iterum.*1:Logo/, inStatements('`0:CFrame/1:Logo`: shows only a logo', 'none'));
negative('the printed list is missing', 'statementExclusions', /probe-lists\/gradus\.txt/, (now) => { delete now[`${EV}/records/probe-lists/gradus.txt`]; });
negative('the printed list is empty', 'statementExclusions', /probe-lists\/gradus\.txt/, (now) => { now[`${EV}/records/probe-lists/gradus.txt`] = '\n'; });

negative('a marker in a file that no table names', 'statementMarkers', /new\.h/, (now) => { now['plugins/iterum/src/ui/new.h'] = `// ${MARK}: x`; });
negative('one marker more in a file of FR-046', 'statementMarkers', /store\.cpp.*3/, (now) => { now['plugins/shared/src/ui/store.cpp'] += `\n// ${MARK}: c`; });
negative('a row without a marker', 'statementMarkers', /watch\.h/, (now) => { now['plugins/shared/src/ui/watch.h'] = ''; });
negative('the row gives another reason', 'statementMarkers', /watch\.h.*test counter/, inStatements('| test counter |', '| a reason |'));

negative('an outcome is open', 'statementBugs', /X-GR-1.*open/, inStatements('| not a bug |', '| open |'));
negative('a candidate has no row', 'statementBugs', /X-GR-1/, inStatements('| X-GR-1 | dimming | `Gradus_Dim` | not a bug |\n', ''));
negative('the row and defects.json differ', 'statementBugs', /X-GR-1.*defects\.json/, inStatements('| not a bug |', '| waits for the user: the fix would need a parameter |'));
negative('no red line', 'statementBugs', /X-IT-1.*red\/iterum\.txt/, replaceIn(`${EV}/red/iterum.txt`, 'X-IT-1', 'IT-1'));
negative('the case is still hidden', 'statementBugs', /Iterum_Page.*hidden/,
  replaceIn('plugins/iterum/tests/unit/vst/editor_windows_test.cpp', '"[iterum]', '"[.][iterum]'));
negative('the case does not exist', 'statementBugs', /Gradus_Dim/, (now) => { now['plugins/gradus/tests/unit/ui/editor_windows_test.cpp'] = ''; });
// The fix that waits is not made, so its plugin also has one entry less: iterum keeps two new ones, which is allowed.
negative('waits, without what the fix would need', 'statementBugs', /X-IT-1.*would need/, inStatements('| red |', '| waits for the user |'));
test('statementBugs: a bug that waits for the user is complete with what its fix would need, and needs no entry', () => {
  const phase = finished();
  inStatements('| red |', '| waits for the user: the fix would need a new parameter |')(phase.now);
  replaceIn('plugins/iterum/tests/unit/vst/editor_windows_test.cpp', '"[iterum]', '"[.][iterum]')(phase.now);
  phase.now['plugins/iterum/CHANGELOG.md'] = changelog('a', 'b');
  const result = problemsOf(planted(phase));
  assert.deepEqual([result.statementBugs, result.changelogs], [[], []]);
});

negative('it is not written yet', 'compliance', /^open: /, (now) => { delete now[`${PHASE}/compliance.md`]; });
negative('a statement is missing in it', 'compliance', /IN-4 is not shown red/, replaceIn(`${PHASE}/compliance.md`, 'IN-4 is not shown red.', 'All is red.'));

test('every rule has a seeded negative', () => assert.deepEqual([...covered].sort(), Object.keys(RULES).sort()));

// ---- the command line ------------------------------------------------------------------------------------------------------

function run(change = () => {}, argv = []) {
  const phase = finished();
  change(phase.now);
  const lines = [];
  return { code: main(argv, { tree: () => planted(phase), say: (text) => lines.push(text) }), lines };
}

test('the command line: 0 and PASS, 1 and the names of the red rules, 2 for an argument or a tree that cannot be read', () => {
  const green = run();
  assert.deepEqual([green.code, green.lines.at(-1)], [0, `CHECK PHASE 27 PASS: ${Object.keys(RULES).length} rules`]);
  const red = run((now) => { now['plugins/gradus/version.json'] = 'x'; delete now[`${PHASE}/compliance.md`]; });
  assert.equal(red.code, 1);
  assert.equal(red.lines.at(-1), 'CHECK PHASE 27 FAIL: versions, compliance');
  assert.equal(run(undefined, ['--all']).code, 2);
  assert.equal(main([], { tree: () => { throw new Error('no start record'); }, say: () => {} }), 2);
});

test('the last line says when only compliance.md or a lane is missing', () => {
  const { code, lines } = run((now) => { delete now[`${PHASE}/compliance.md`]; delete now[`${EV}/records/lane-s27/result.json`]; });
  assert.equal(code, 1);
  assert.equal(lines.at(-1), 'CHECK PHASE 27 FAIL: lanes, compliance (only what compliance.md or a lane can give)');
});

test('treeOf reads the working tree, untracked files and the phase base', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p27-check-'));
  try {
    const env = Object.fromEntries(Object.entries(process.env).filter(([name]) => !name.startsWith('GIT_')));
    const git = (...args) => {
      const r = spawnSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@example.invalid', '-c', 'commit.gpgsign=false',
        '-c', 'core.autocrlf=false', ...args], { cwd: root, env, encoding: 'utf8' });
      assert.equal(r.status, 0, r.stderr);
      return r.stdout.trim();
    };
    const write = (file, text) => {
      fs.mkdirSync(path.dirname(path.join(root, file)), { recursive: true });
      fs.writeFileSync(path.join(root, file), text);
    };
    git('init', '-q');
    for (const file of ['a/kept.md', 'a/edited.md', 'a/gone.md', 'a/committed.md']) write(file, 'one\r\ntwo\n');
    git('add', '-A');
    git('commit', '-q', '-m', 'base');
    const base = git('rev-parse', 'HEAD');
    write('a/committed.md', 'later');
    git('commit', '-q', '-a', '-m', 'later');
    write('a/edited.md', 'now');
    write('a/new.md', 'new');
    fs.rmSync(path.join(root, 'a/gone.md'));

    const tree = treeOf({ root, base });
    assert.deepEqual(tree.files('a').sort(), ['a/committed.md', 'a/edited.md', 'a/kept.md', 'a/new.md']);
    assert.equal(tree.text('a/kept.md'), 'one\ntwo\n');
    assert.equal(tree.baseText('a/committed.md'), 'one\ntwo\n');
    assert.equal(tree.exists('a/gone.md'), false);
    assert.throws(() => tree.text('a/gone.md'), /a\/gone\.md is missing/);
    assert.throws(() => tree.baseText('a/new.md'), /a\/new\.md/);
    assert.deepEqual(tree.changed(['a/kept.md', 'a/edited.md', 'a/gone.md', 'a/committed.md', 'a/new.md']).sort(),
      ['a/committed.md', 'a/edited.md', 'a/gone.md', 'a/new.md']);
  } finally {
    fs.rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
});
