// Krate Demo Phase 27: the check of the documents and records (specs/krate-demo-phase27 tasks.md T093; plan 3.10; SC-015,
// SC-017, SC-019; FR-055, FR-057, FR-058, FR-064).
// Run: node specs/krate-demo-phase27/evidence/check-phase27.mjs
//
// One rule per clause (RULES). A rule takes a tree (treeOf) and returns its problems, one line each; one that has nothing
// to look at gives a problem too. A problem that starts with "open: " is one that only compliance.md or a lane can solve.
// Reads files and runs git; writes nothing and starts no plugin's code.
//
// What a rule cannot see: `changelogs` counts the new entries of a plugin against the defects that were fixed in it. It does
// not read whether an entry describes its defect.
//
// Exit 0: every rule holds; 1: a problem, the last line names the rules; 2: wrong usage, or the tree cannot be read.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { phaseBase, PLUGINS, REPO_ROOT } from './lane-common.mjs';

const PHASE = 'specs/krate-demo-phase27';
const EV = `${PHASE}/evidence`;
const GATES = `${EV}/records/gates`;
const SPEC = `${PHASE}/spec.md`;
const COMPLIANCE = `${PHASE}/compliance.md`;
const STATEMENTS = `${EV}/compliance-statements.md`;
const DEFECTS = `${EV}/defects.json`;
const SKILL = '.claude/skills/vst-guide';
const PITFALLS = `${SKILL}/PITFALLS.md`;
const LINT = 'tools/lint-plugin-editor-windows.js';

// Plan 8.1: the commits marked "gate", without 5, whose record is that of the red runs.
const GATE_STEPS = ['2', '3', '4', '7', '8', '9', '10', '11', '12', '13', '14', '15', '16'];
const ON_TREE_STEPS = ['14', '15']; // Seraphis, Profundum
const APPROVAL_STEPS = ['3', '8', '16'];
const RED_PLUGINS = ['vorago', 'iterum', 'gradus', 'innexus', 'membrum', 'disrumpo', 'ruinae'];
const LANES = { 'lane-a27': 'asan', 'lane-p27': 'bundles', 'lane-w27': 'windows', 'lane-s27': 'compare' };
const SETTINGS_RED = 'GATE RED settings';

// ---- the tree -------------------------------------------------------------------------------------------------------------

// Without the GIT_* variables of a hook, which would name another repository or index than `root`.
const GIT_ENV = Object.fromEntries(Object.entries(process.env).filter(([name]) => !name.startsWith('GIT_')));

/** What the rules read: the working tree at `root` and the commit `base`. Paths are relative to `root`, lines end in \n. */
export function treeOf({ root = REPO_ROOT, base = phaseBase() } = {}) {
  const git = (...args) => {
    const r = spawnSync('git', args, { cwd: root, env: GIT_ENV, encoding: 'utf8', windowsHide: true, maxBuffer: 256 << 20 });
    if (r.error || r.status !== 0) throw new Error(`git ${args.join(' ')}: ${r.error?.message ?? r.stderr.trim()}`);
    return r.stdout;
  };
  const list = (...args) => git(...args).split('\0').filter((file) => file !== '');
  const exists = (file) => fs.existsSync(path.join(root, file));
  return {
    exists,
    text: (file) => {
      if (!exists(file)) throw new Error(`${file} is missing`);
      return fs.readFileSync(path.join(root, file), 'utf8').replaceAll('\r\n', '\n');
    },
    /** The files below some folders, committed or not, without the ignored ones. */
    files: (...folders) => [...new Set(list('ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', ...folders))].filter(exists),
    baseText: (file) => git('show', `${base}:${file}`).replaceAll('\r\n', '\n'),
    /** Those of `files` that differ from the base, new and deleted ones too. */
    changed: (files) => [...list('diff', '--name-only', '--no-renames', '-z', base, '--', ...files),
      ...list('ls-files', '-z', '--others', '--exclude-standard', '--', ...files)],
  };
}

// ---- reading texts --------------------------------------------------------------------------------------------------------

const lastLineOf = (text) => text.split('\n').filter((line) => line.trim() !== '').at(-1)?.trim() ?? '';
const plain = (cell) => cell.replace(/[`*]/g, '').trim();
const inTicks = (cell) => [...cell.matchAll(/`([^`]+)`/g)].map((m) => m[1]);

/** The rows of the tables of a text, as lists of cells, without the head of each table. */
function rowsOf(text) {
  const lines = text.split('\n').map((line) => line.trim());
  const isRow = (line) => line?.startsWith('|');
  const isRule = (line) => /^\|(?:\s*:?-+:?\s*\|)+$/.test(line ?? '');
  return lines.filter((line, i) => isRow(line) && !isRule(line) && !isRule(lines[i + 1]))
    .map((line) => line.replace(/^\||\|$/g, '').split('|').map((cell) => cell.trim()));
}

/** The text between the first line that starts with `start` and the next line that fits `end`; '' without such a start. */
function between(text, start, end) {
  const lines = text.split('\n');
  const from = lines.findIndex((line) => line.startsWith(start));
  if (from < 0) return '';
  const to = lines.findIndex((line, i) => i > from && end.test(line));
  return lines.slice(from + 1, to < 0 ? undefined : to).join('\n');
}
const statement = (tree, heading) => between(tree.text(STATEMENTS), `## ${heading}`, /^## /);

function defectsOf(tree) {
  const defects = JSON.parse(tree.text(DEFECTS));
  if (!Array.isArray(defects) || defects.length === 0) throw new Error(`${DEFECTS} holds no list of defects`);
  return defects.map((defect) => ({ ...defect, plugin: defect.plugin.toLowerCase() }));
}

/** The rows of "Other editor bugs": { id, test, outcome }. */
const bugRows = (tree) => rowsOf(statement(tree, 'Other editor bugs'))
  .map(([id, , testName = '', outcome = '']) => ({ id: plain(id), test: plain(testName), outcome: plain(outcome) }));
const WAITS = /^waits for the user/i;

// ---- SC-015: the documents --------------------------------------------------------------------------------------------------

const SHARED_SOLUTION = [[/\bEditorWindows\b/, 'the shared solution, EditorWindows'], [/\bViewSlot\b/, 'the shared solution, ViewSlot']];
const PROBE_AND_LINT = [[/\bcheckEditorWindows\b|\beditor_windows_probe\.h\b/, 'the probe, checkEditorWindows'],
  [/\blint-plugin-editor-windows\.js\b/, 'the lint, lint-plugin-editor-windows.js']];

const notNamed = (where, text, names) => names.filter(([name]) => !name.test(text)).map(([, what]) => `${where} does not name ${what}`);
const linesWith = (file, text, words) => text.split('\n').flatMap((line, i) => {
  const word = words.exec(line)?.[0];
  return word ? [`${file} line ${i + 1} still teaches ${word}`] : [];
});

/** CLAUDE.md names the shared solution, the probe and the lint, and nothing of the old form. */
export function claudeMd(tree) {
  const text = tree.text('CLAUDE.md');
  return [...notNamed('CLAUDE.md', text, [...SHARED_SOLUTION, ...PROBE_AND_LINT]),
    ...linesWith('CLAUDE.md', text, /\b(?:activeEditor_|updateBannerView_|startPolling|stopPolling)\b/)];
}

/** The skill names them too; no file of it, and not the review guide (tasks.md, correction 20), has activeEditor_. */
export function skillFiles(tree) {
  const files = tree.files(SKILL).filter((file) => file.endsWith('.md'));
  return [
    // The two files that taught the old form (FR-056).
    ...[`${SKILL}/THREAD-SAFETY.md`, PITFALLS].flatMap((file) => notNamed(file, tree.text(file), SHARED_SOLUTION)),
    ...notNamed(`${SKILL}/`, files.map(tree.text).join('\n'), PROBE_AND_LINT),
    ...[...files, '.claude/skills/code-review/VST-REVIEW.md'].flatMap((file) => linesWith(file, tree.text(file), /\bactiveEditor_\b/)),
  ];
}

/** The rows of FR-055 stand word for word in the header of the lint and in Pitfall 11. */
export function blindSpots(tree) {
  const rows = rowsOf(between(tree.text(SPEC), '- **FR-055.', /^(?:- \*\*|#)/));
  if (rows.length !== 8) return [`${SPEC}: FR-055 has ${rows.length} rows, not 8`];
  const words = (text) => ` ${text.replace(/\W+/g, ' ').trim()} `; // comment signs, table lines and line ends do not count
  const header = /^(?:#!.*\n)?(?:\s*(?:\/\/.*|\/\*[\s\S]*?\*\/))*/.exec(tree.text(LINT))[0];
  const places = { [`the header of ${LINT}`]: header, [`Pitfall 11 of ${PITFALLS}`]: between(tree.text(PITFALLS), '### Pitfall 11', /^##/) };
  return Object.entries(places).flatMap(([place, text]) => rows.filter((row) => !words(text).includes(words(row.join(' '))))
    .map(([spot]) => `${place} does not hold the row "${spot}" of FR-055`));
}

/** Each plugin has a new entry per fixed defect, or the statements say that nothing was fixed in it (FR-057). */
export function changelogs(tree) {
  const defects = defectsOf(tree);
  const waiting = bugRows(tree).filter(({ outcome }) => WAITS.test(outcome)).map(({ id }) => id);
  const fixed = defects.filter(({ id, outcome }) => !id.startsWith('X-') || (outcome === 'red' && !waiting.includes(id)));
  fixed.push({ id: 'FR-031 (the pickers)', plugin: 'ruinae' }); // the only plugin that has them
  const withoutFix = statement(tree, 'Plugins without a fix');
  // The entries above the newest version that the phase base has: under [Unreleased], or under the version made of it.
  const released = (file) => /^## \[\d.*$/m.exec(tree.baseText(file))?.[0];
  const entries = (text, old) => (text.includes(old) ? text.slice(0, text.indexOf(old)) : text)
    .split('\n').filter((line) => /^[-*] /.test(line)).length;

  const known = defects.map(({ id }) => id);
  const missing = [...tree.text(SPEC).matchAll(/\*\*([A-Z]{2}-\d+)\*\*/g)].map((m) => m[1]).filter((id) => !known.includes(id));
  return [
    ...[...new Set(missing)].map((id) => `${id} of ${SPEC} is not in ${DEFECTS}`),
    ...PLUGINS.flatMap(({ folder, prefix }) => {
      const file = `plugins/${folder}/CHANGELOG.md`;
      const old = released(file);
      const added = entries(tree.text(file), old) - entries(tree.baseText(file), old);
      const ids = fixed.filter(({ plugin }) => plugin === folder).map(({ id }) => id);
      if (ids.length > 0) {
        return added >= ids.length ? []
          : [`${file}: ${ids.length} fix${ids.length === 1 ? '' : 'es'} (${ids.join(', ')}), ${added} new above the version of the phase base`];
      }
      return added > 0 || new RegExp(`\\b${prefix}\\b`).test(withoutFix) ? []
        : [`${file}: nothing new above the version of the phase base, and "Plugins without a fix" does not name ${prefix}`];
    }),
  ];
}

const VERSION = /"version": "(\d+\.\d+\.\d+)"/;
function isBump(tree, file) {
  const [now, base] = [tree.text(file), tree.baseText(file)];
  const [next, old] = [VERSION.exec(now)?.[1], VERSION.exec(base)?.[1]];
  const newest = /^## \[(\d[^\]]*)\]/m.exec(tree.text(file.replace('version.json', 'CHANGELOG.md')))?.[1];
  return Boolean(next && old) && now === base.replace(old, next) && newest === next;
}

/** A version.json differs from the phase base only in its version, which the CHANGELOG names first (user, 2026-12-28). */
export function versions(tree) {
  const files = PLUGINS.map(({ folder }) => `plugins/${folder}/version.json`);
  const missing = files.filter((file) => !tree.exists(file));
  return [...missing.map((file) => `${file} is missing`),
    ...tree.changed(files).filter((file) => !missing.includes(file) && !isBump(tree, file))
      .map((file) => `${file} differs from the phase base in more than a version that its CHANGELOG names`)];
}

/** Each old name of moved-names.md stands in the file of P19 or P20 that its row names, its replacement in the source. */
export function movedNames(tree) {
  const file = `${EV}/moved-names.md`;
  const rows = rowsOf(tree.text(file));
  if (rows.length === 0) return [`${file} has no row`];
  const isWord = (name) => new RegExp(`\\b${name}\\b`);
  const sources = new Map();
  const sourceOf = (folder) => {
    if (!sources.has(folder)) {
      sources.set(folder, new Set(tree.files(`plugins/${folder}/src`).filter((name) => /\.(?:h|cpp|mm)$/.test(name))
        .flatMap((name) => tree.text(name).match(/[A-Za-z_]\w*/g) ?? [])));
    }
    return sources.get(folder);
  };

  return rows.flatMap(([old, plugin = '', namedIn = '', replacement = '']) => {
    const say = (what) => `${file}, "${plain(old)}": ${what}`;
    const problems = [];
    const named = [...namedIn.matchAll(/(?:specs\/)?(krate-demo-phase(?:19|20)\/[\w./-]*\w\.(?:md|json))/g)].map((m) => `specs/${m[1]}`);
    if (named.length === 0) problems.push(say('names no file below specs/krate-demo-phase19/ or specs/krate-demo-phase20/'));
    else {
      const texts = named.map(tree.text);
      const names = inTicks(old).length > 0 ? inTicks(old) : [old];
      for (const name of names) {
        // `A::b()` stands there as b, whatever the class or the arguments; words are looked for as they are.
        const last = /^(?:.*(?:::|\.|->))?(\w+)$/.exec(name.replace(/\(.*$/, '').trim())?.[1];
        const wanted = last ? isWord(last) : { test: (text) => text.toLowerCase().includes(name.toLowerCase()) };
        if (!texts.some((text) => wanted.test(text))) problems.push(say(`${name} is not in ${named.join(', ')}`));
      }
    }
    const folder = plain(plugin).toLowerCase();
    if (folder !== 'shared' && !PLUGINS.some((p) => p.folder === folder)) return [...problems, say(`"${plugin}" is no plugin`)];
    const words = inTicks(replacement).flatMap((code) => code.match(/[A-Za-z_]\w*/g) ?? []);
    if (words.length === 0) problems.push(say('names no replacement in backticks'));
    const missing = [...new Set(words)].filter((word) => !sourceOf(folder).has(word) && !sourceOf('shared').has(word));
    if (missing.length > 0) problems.push(say(`the source has no ${missing.join(', ')}`));
    return problems;
  });
}

// ---- SC-017: the records ----------------------------------------------------------------------------------------------------

/** Every line of records/gates/<step>.jsonl: { step, at, run }; `run` is undefined when the line is no record of the step. */
function gateLines(tree) {
  return tree.files(GATES).filter((file) => file.endsWith('.jsonl')).flatMap((file) => {
    const name = path.posix.basename(file);
    const step = name.slice(0, -'.jsonl'.length);
    return tree.text(file).split('\n').flatMap((line, i) => {
      if (line.trim() === '') return [];
      let run;
      try {
        run = JSON.parse(line);
      } catch { /* reported by gateRecords */ }
      const good = run?.step === step && /^[0-9a-f]{40}$/.test(run.head) && Number.isInteger(run.exit)
        && typeof run.command === 'string' && typeof run.lastLine === 'string';
      return [{ step, at: `${name}:${i + 1}`, run: good ? run : undefined }];
    });
  });
}
const wordsOf = (command) => (command.match(/"[^"]*"|\S+/g) ?? []).map((word) => word.replace(/^"(.*)"$/, '$1').replaceAll('\\', '/'));

/** Each step with a gate has a record whose last run is green; two steps have one in the ON tree, three the approvals. */
export function gateRecords(tree) {
  const lines = gateLines(tree);
  const broken = lines.filter(({ run }) => !run).map(({ at }) => `${at} is no record of its step`);
  return [...broken, ...GATE_STEPS.flatMap((step) => {
    const runs = lines.filter((line) => line.step === step && line.run).map(({ run }) => run);
    if (runs.length === 0) return [`step ${step}: no record`];
    const problems = [];
    const { exit, lastLine } = runs.at(-1);
    if (exit !== 0) problems.push(`step ${step}: the last run ended with exit ${exit}: ${lastLine}`);
    const green = runs.filter((run) => run.exit === 0);
    const inOnTree = ({ command }) => /--bin[ =]\S*\bbuild\/krate-demo-probes\/bin\/Release\b/.test(command.replaceAll('\\', '/'));
    if (ON_TREE_STEPS.includes(step) && !green.some(inOnTree)) {
      problems.push(`step ${step}: no green run with --bin build/krate-demo-probes/bin/Release`);
    }
    // The last line of a gate names the programs that ran a case; the command names all that were offered.
    if (APPROVAL_STEPS.includes(step) && !green.some((run) => /^GATE GREEN\b.*\bapproval_tests cases=[1-9]/.test(run.lastLine))) {
      problems.push(`step ${step}: no green gate that ran a case of approval_tests`);
    }
    return problems;
  })];
}

/** Step 5, whose cases are red on purpose: the verdict of red-run.mjs for each of the seven, in the record and in red/. */
export function redRuns(tree) {
  const runs = gateLines(tree).filter(({ step, run }) => step === '5' && run).map(({ run }) => run);
  return RED_PLUGINS.flatMap((plugin) => {
    const problems = [];
    const ofPlugin = ({ command }) => /\bred-run\.mjs\b/.test(command) && new RegExp(`--plugin ${plugin}\\b`).test(command);
    const last = runs.filter(ofPlugin).at(-1);
    if (!last) problems.push(`${plugin}: no run of red-run.mjs in 5.jsonl`);
    else if (last.exit !== 0 || last.lastLine !== 'RED RUN PASS') problems.push(`${plugin}: the last run in 5.jsonl: ${last.lastLine}`);

    const file = `${EV}/red/${plugin}.txt`;
    if (!tree.exists(file)) return [...problems, `${file} is missing`];
    const text = tree.text(file);
    if (lastLineOf(text) !== 'RED RUN PASS') problems.push(`${file} ends with "${lastLineOf(text)}"`);
    if (!ofPlugin({ command: text }) || !/\b[0-9a-f]{40}\b/.test(text)) problems.push(`${file} does not name its command and commit`);
    return problems;
  });
}

const isTestProgram = (word) => /(?:^|\/)\w+_tests(?:\.exe)?$/i.test(word);

/** Only test-profile.mjs writes these records, so each command in them ran in the profile; each must start a test. */
export function commands(tree) {
  const lines = gateLines(tree).filter(({ run }) => run);
  if (lines.length === 0) return [`${GATES} holds no record`];
  const startsTest = ([program = '', ...args]) => isTestProgram(program)
    || (/(?:^|\/)node(?:\.exe)?$/i.test(program) && /(?:^|\/)(?:tools\/run-gate\.js|red-run\.mjs)$/.test(args[0] ?? ''))
    || (/(?:^|\/)cdb\.exe$/i.test(program) && args.some(isTestProgram)); // a test program below the debugger
  return lines.filter(({ run }) => !startsTest(wordsOf(run.command)))
    .map(({ at, run }) => `${at} starts no test program, gate or red-run.mjs: ${run.command}`);
}

const laneRecord = (lane) => `${EV}/records/${lane}/result.json`;

/** No run ended because the seeded settings changed. */
export function settings(tree) {
  const ends = [
    ...gateLines(tree).filter(({ run }) => run).map(({ at, run }) => [at, run.lastLine]),
    ...Object.keys(LANES).filter((lane) => tree.exists(laneRecord(lane)))
      .map((lane) => [laneRecord(lane), JSON.parse(tree.text(laneRecord(lane))).lastLine ?? '']),
  ];
  if (ends.length === 0) return [`${GATES} holds no record`];
  return ends.filter(([, lastLine]) => lastLine.startsWith(SETTINGS_RED)).map(([at, lastLine]) => `${at}: ${lastLine}`);
}

/** Each lane's script uses the profile, and its record holds the commands. Whether a lane passed is its own SC. */
export function lanes(tree) {
  return Object.entries(LANES).flatMap(([lane, name]) => {
    const problems = [];
    const script = `${EV}/${lane}-${name}.mjs`;
    if (!tree.exists(script)) problems.push(`${script} is missing`);
    else if (!/^import [^;]* from '\.\/test-profile\.mjs';/m.test(tree.text(script))) problems.push(`${script} does not import test-profile.mjs`);
    if (!tree.exists(laneRecord(lane))) problems.push(`open: ${laneRecord(lane)}: the lane has not run`);
    else if (!/"command": *"[^"]/.test(tree.text(laneRecord(lane)))) problems.push(`${laneRecord(lane)} holds no command`);
    return problems;
  });
}

// ---- the statements and SC-019 ----------------------------------------------------------------------------------------------

/** IN-4, the one defect without a red run, has its reason and the case that proves the fixed form. */
export function statementIn4(tree) {
  const text = statement(tree, 'IN-4');
  return /\bInnexus_DropTargetPerWindow\b/.test(text) && /not shown red/i.test(text) ? []
    : [`${STATEMENTS}: the section IN-4 must say that it is not shown red, and name Innexus_DropTargetPerWindow`];
}

/** The row of each plugin names every view that the probe printed as excluded, with its words. */
export function statementExclusions(tree) {
  const rows = rowsOf(statement(tree, 'Exclusions, by plugin'));
  return PLUGINS.flatMap(({ folder, prefix }) => {
    const text = plain(rows.find(([name]) => plain(name) === prefix)?.[1] ?? '');
    if (text === '') return [`${STATEMENTS}: no exclusions row for ${prefix}`];
    if (/^open\b/i.test(text)) return [`${STATEMENTS}: exclusions of ${prefix}: ${text}`];
    const file = `${EV}/records/probe-lists/${folder}.txt`;
    if (!tree.exists(file)) return [`${file} is missing`];
    const list = tree.text(file);
    if (!/^checked "/m.test(list)) return [`${file} lists no checked view`];
    return [...list.matchAll(/^excluded "(.*)"$/gm)].map((m) => m[1].replace(/\\(.)/g, '$1'))
      .filter((entry) => !entry.split(': shows only ').every((part) => text.includes(plain(part))))
      .map((entry) => `${STATEMENTS}: exclusions of ${prefix}: not named: ${entry}`);
  });
}

/** Each editor-window-ok marker of the tree is in the table of FR-046 or has a row with its reason; no row is left over. */
export function statementMarkers(tree) {
  const allowed = new Map(rowsOf(between(tree.text(SPEC), '- **FR-046.', /^- \*\*/))
    .map(([places]) => [`plugins/shared/src/${/`([^`:]+)/.exec(places)?.[1]}`, places.match(/:\d+/g)?.length ?? 0]));
  if (allowed.size === 0) return [`${SPEC}: FR-046 has no table`];
  const found = new Map();
  for (const file of tree.files('plugins', 'tests', 'dsp').filter((name) => /\.(?:h|cpp|mm)$/.test(name))) {
    const reasons = [...tree.text(file).matchAll(/editor-window-ok:[ \t]*(.*)/g)].map((m) => plain(m[1]));
    if (reasons.length > 0) found.set(file, reasons);
  }
  const rows = rowsOf(statement(tree, 'Markers beyond FR-046')).map(([file, , reason = '']) => ({ file: plain(file).replace(/:\d+$/, ''), reason: plain(reason) }));

  return [...new Set([...allowed.keys(), ...found.keys(), ...rows.map(({ file }) => file)])].flatMap((file) => {
    const reasons = found.get(file) ?? [];
    const own = rows.filter((row) => row.file === file);
    const listed = (allowed.get(file) ?? 0) + own.length;
    if (reasons.length !== listed) return [`${file} has ${reasons.length} marker(s), FR-046 and ${STATEMENTS} list ${listed}`];
    return own.filter(({ reason }) => !reasons.some((text) => text !== '' && reason.includes(text)))
      .map(({ reason }) => `${file}: the row says "${reason}", the markers say "${reasons.join('", "')}"`);
  });
}

/** Each X- id has an outcome: red and fixed, not a bug, or waiting for the user with what the fix would need. */
export function statementBugs(tree) {
  const defects = defectsOf(tree).filter(({ id }) => id.startsWith('X-'));
  const rows = bugRows(tree);
  const planned = rowsOf(tree.text(`${PHASE}/plan.md`)).map(([id]) => plain(id)).filter((id) => /^X-[A-Z]{2}-\d+$/.test(id));
  const ids = [...new Set([...planned, ...defects.map(({ id }) => id), ...rows.map(({ id }) => id)])];
  if (ids.length === 0) return ['no X- id in the plan, in defects.json or in the statements'];

  // The tags of a case, or undefined when no test file of the plugin has it.
  const tagsOf = (plugin, name) => tree.files(`plugins/${plugin}/tests`).filter((file) => file.endsWith('.cpp'))
    .map((file) => new RegExp(`\\bTEST_CASE(?:_METHOD)?\\s*\\((?:\\s*\\w+\\s*,)?\\s*"${name}"\\s*,\\s*"([^"]*)"`).exec(tree.text(file))?.[1])
    .find((tags) => tags !== undefined);

  return ids.flatMap((id) => {
    const defect = defects.find((entry) => entry.id === id);
    const row = rows.find((entry) => entry.id === id);
    if (!defect || !row) return [`${id} has no ${defect ? `row in ${STATEMENTS}` : `entry in ${DEFECTS}`}`];
    const { outcome } = row;
    const waits = WAITS.test(outcome);
    const verdict = waits ? 'red' : /^(?:red|not a bug)\b/i.exec(outcome)?.[0].toLowerCase();
    if (!verdict) return [`${id}: the outcome is "${outcome}"`];

    const problems = [];
    if (defect.outcome !== verdict) problems.push(`${id}: the outcome is "${outcome}", in defects.json "${defect.outcome ?? 'none'}"`);
    if (waits && !/\w+\W+\w+/.test(outcome.replace(WAITS, ''))) problems.push(`${id} waits for the user, but not what its fix would need`);
    const red = `${EV}/red/${defect.plugin}.txt`;
    if (verdict === 'red' && !(tree.exists(red) && new RegExp(`(?<![\\w-])${id}\\b`).test(tree.text(red)))) problems.push(`${id} is not in ${red}`);
    if (!waits) { // the case is then one of the gate, which gateRecords wants green
      const tags = row.test === '' ? undefined : tagsOf(defect.plugin, row.test);
      if (tags === undefined) problems.push(`${id}: plugins/${defect.plugin}/tests has no case "${row.test}"`);
      else if (tags.includes('[.')) problems.push(`${id}: the case ${row.test} is still hidden`);
    }
    return problems;
  });
}

/** compliance.md holds the sections of the statements line by line; the level of a heading and spaces do not count. */
export function compliance(tree) {
  const even = (line) => line.replace(/^#+\s*/, '').replace(/\s+/g, ' ').trim();
  const text = tree.text(STATEMENTS);
  const lines = text.slice(text.search(/^## /m)).split('\n').map(even).filter((line) => /\w/.test(line));
  if (!/^## /m.test(text)) return [`${STATEMENTS} has no section`];
  if (!tree.exists(COMPLIANCE)) return [`open: ${COMPLIANCE} is not written yet`];
  const held = new Set(tree.text(COMPLIANCE).split('\n').map(even));
  return lines.filter((line) => !held.has(line)).map((line) => `${COMPLIANCE} does not hold the statement: ${line}`);
}

// ---- the command line -------------------------------------------------------------------------------------------------------

export const RULES = {
  claudeMd, skillFiles, blindSpots, changelogs, versions, movedNames, // SC-015
  gateRecords, redRuns, commands, settings, lanes, // SC-017
  statementIn4, statementExclusions, statementMarkers, statementBugs, compliance, // SC-019, and what compliance.md must hold
};

/** { rule: [problem] } of every rule. A file that a rule needs and cannot read is a problem of that rule. */
export function problemsOf(tree) {
  return Object.fromEntries(Object.entries(RULES).map(([name, rule]) => {
    try {
      return [name, rule(tree)];
    } catch (error) {
      return [name, [error.message]];
    }
  }));
}

/** Returns the exit code. `tree` and `say` are for the tests. */
export function main(argv, { tree = treeOf, say = console.log } = {}) {
  if (argv.length > 0) {
    console.error('usage: node specs/krate-demo-phase27/evidence/check-phase27.mjs (no argument)');
    return 2;
  }
  let result;
  try {
    result = problemsOf(tree());
  } catch (error) {
    console.error(`check-phase27: nothing checked: ${error.message}`);
    return 2;
  }
  for (const [rule, problems] of Object.entries(result)) {
    if (problems.length === 0) say(`${rule}: ok`);
    for (const problem of problems) say(`${rule}: ${problem}`);
  }
  const red = Object.keys(result).filter((rule) => result[rule].length > 0);
  if (red.length === 0) {
    say(`CHECK PHASE 27 PASS: ${Object.keys(RULES).length} rules`);
    return 0;
  }
  const onlyOpen = Object.values(result).flat().every((problem) => problem.startsWith('open: '));
  say(`CHECK PHASE 27 FAIL: ${red.join(', ')}${onlyOpen ? ' (only what compliance.md or a lane can give)' : ''}`);
  return 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
