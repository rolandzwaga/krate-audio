// check-phase18.mjs -- the check of Krate Demo Phase 18's written results, records and commits (specs/krate-demo-phase18
// tasks.md T042, plan 3.9; spec FR-033, FR-034a, FR-035, SC-002, SC-018, SC-020, SC-024). Lane C18's last command, run by
// the main loop after collect-records.mjs. Reads files and runs git; writes nothing, asks nothing.
//
// CLI: node specs/krate-demo-phase18/evidence/check-phase18.mjs
//
// One function per check (CHECKS), each giving a list of problems. The script is specific to this phase (PD12): a later
// phase copies it and changes PLUGIN. The line counts of onboarding-cost.mjs are printed and decide nothing.
//
// What the two hand-written lists must say, so that this script can read it:
//   - a slow preset stands in the row E2 of exceptions.md as its ID and then "<N> ms", or "not audible" when it never was;
//   - the user's agreement to a change of the pipeline's definition stands in a G row that names the whole path of the file,
//     as "the user agreed on <yyyy-mm-dd>" or "the user's agreement of <yyyy-mm-dd>".
//
// Exit codes: 0 all thirteen checks give no problem; 1 a problem, one line each, the last line names the checks; 2 usage.
import fs from 'node:fs';
import path from 'node:path';
import { isDeepStrictEqual } from 'node:util';

import { checkRecord } from '../../krate-demo-phase16/evidence/trial-record.mjs';
import { countRounds } from '../../krate-demo-phase16/evidence/trial-rules.mjs';
import { abs, errText, git, phaseBase18, readAcceptanceData, readVersioned, TRIALS_DIR } from './lane-common.mjs';
import { decide, slowSentence } from './lane-m18.mjs';
import { countCost } from './onboarding-cost.mjs';
import { END_OF_PHASE_16, main as pipelineDiffMain } from './pipeline-diff.mjs';

const PLUGIN = 'seraphis';
const EARLIER_PLUGIN = 'profundum'; // recorded again on the same build (FR-029)

const NAME = 'check-phase18';
const USAGE = `usage: node specs/krate-demo-phase18/evidence/${NAME}.mjs (no argument)`;

const EVIDENCE = 'specs/krate-demo-phase18/evidence';
const RECORDS = `${EVIDENCE}/records`;
const ONSETS = `${RECORDS}/onsets.json`;
const DATA_FILE = `${EVIDENCE}/acceptance-${PLUGIN}.json`;
const APP = 'apps/krate-demo';
const EXAMPLES = `${APP}/authoring/examples/${PLUGIN}`;
const SNAPSHOT = `${APP}/tests/fixtures/demo-files/${PLUGIN}/plugin-metadata.json`;
const FORMAT_TEXTS = [`${APP}/authoring/FORMAT.md`, `${APP}/authoring/AUTHORING.md`];
const RULES = `${APP}/src/validator/rules.ts`;
const VERIFY = `${APP}/src/capture/verify.ts`;
const ROADMAP = 'specs/Krate-demo-roadmap.md';
const PHASE_10_SPEC = 'specs/krate-demo-phase10/spec.md';
const W17_RECORD = 'specs/krate-demo-phase17/evidence/records/lane-w17/result.json';

const TRIAL_NAME = new RegExp(`^\\d{4}-\\d{2}-\\d{2}-${PLUGIN}-phase16-(\\d+)$`);

const ids = (letter, count) => Array.from({ length: count }, (_, i) => `${letter}${i + 1}`);
/** The ten steps of plan §19.5 and the six measurable outcomes of the roadmap's Phase 18. */
export const ROW_IDS = [...ids('S', 10), ...ids('O', 6)];

const count = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`;

// ---- reading ------------------------------------------------------------------------------------------------------------

const cellsOf = (line) => line.trim().replace(/^\||\|$/g, '').split('|').map((cell) => cell.trim());
/** The rows of all tables of a text whose first column is "ID", as lists of cells, without their heads. */
const rowsOf = (text) => text.split('\n').filter((line) => line.startsWith('|')).map(cellsOf)
  .filter(([id]) => id !== 'ID' && !/^:?-+:?$/.test(id));
const withoutTicks = (cell) => cell.replace(/^`(.*)`$/, '$1');
/** The paths in a cell of exceptions.md. */
const pathsIn = (cell) => cell.split(/[`,;\s]+/).filter((part) => part !== '');

/** What the checks read. The seams are for the tests; `checkTrial` gives what is wrong with a trial's folder. */
export function contextOf({ repo = abs('.'), say = console.log, end16 = END_OF_PHASE_16, checkTrial = checkRecord } = {}) {
  const at = (file) => path.join(repo, file);
  const exists = (file) => fs.existsSync(at(file));
  const text = (file) => fs.readFileSync(at(file), 'utf8').replaceAll('\r\n', '\n');
  const run = (args) => git(['-C', repo, '-c', 'core.safecrlf=false', ...args]);
  const out = (...args) => {
    const { status, stdout } = run(args);
    if (status !== 0) throw new Error(`git ${args.join(' ')} ended with exit code ${status}`);
    return stdout;
  };
  /** A question that git answers with exit code 0 for yes and 1 for no. */
  const asks = (...args) => {
    const { status } = run(args);
    if (status !== 0 && status !== 1) throw new Error(`git ${args.join(' ')} ended with exit code ${status}`);
    return status === 0;
  };
  /** Paths, from a git command with -z. */
  const paths = (...args) => out(...args).split('\0').filter((file) => file !== '');
  /** The text of a file in a commit's tree; undefined when it is not there. */
  const inTree = (commit, file) => (paths('ls-tree', '--name-only', '-z', commit, '--', file).length === 0 ? undefined
    : out('show', `${commit}:${file}`).replaceAll('\r\n', '\n'));

  return {
    repo, say, end16, at, exists, text, asks, paths, inTree,
    checkTrial: (dir) => checkTrial(at(dir)),
    /** Commits, the oldest first. */
    commits: (...args) => out('log', '--topo-order', '--reverse', '--full-history', '--format=%H', ...args)
      .split('\n').filter((line) => line !== ''),
    isAncestor: (older, newer) => asks('merge-base', '--is-ancestor', older, newer),
    filesOf: (commit) => paths('diff-tree', '--root', '--no-commit-id', '--name-only', '--no-renames', '-r', '-z', commit),
    base: () => phaseBase18(at(`${RECORDS}/start.md`)),
    /** The acceptance data; its trial members may be null. */
    data: () => readAcceptanceData(at(DATA_FILE), { needsTrial: false }),
    sidecar: (data) => JSON.parse(text(data.sidecar)),
    onsets: () => readVersioned(at(ONSETS), { what: 'onset record' }),
    /** exceptions.md by row: { id, resolution, files, evidence, status, cells }. */
    exceptions: () => rowsOf(text(`${EVIDENCE}/exceptions.md`)).map((cells) => {
      const [id, , , resolution = '', files = '', evidence = '', status = ''] = cells;
      return { id, resolution, files, evidence, status, cells };
    }),
    /** A lane's record in this phase's folder; throws when it cannot be read, is about another plugin or did not pass. */
    record: (lane, plugin, name = 'result.json') => {
      const file = `${RECORDS}/lane-${lane}-${plugin}/${name}`;
      const value = readVersioned(at(file), { what: 'lane record' });
      if (value.plugin !== plugin) throw new Error(`${file} is about ${value.plugin}`);
      if (value.pass !== true) throw new Error(`${file} did not pass`);
      return value;
    },
    /** Every trial of the plugin: { attempt, dir }, by attempt. */
    attempts: () => (exists(TRIALS_DIR) ? fs.readdirSync(at(TRIALS_DIR)) : [])
      .map((name) => ({ dir: `${TRIALS_DIR}/${name}`, attempt: Number(TRIAL_NAME.exec(name)?.[1]) }))
      .filter(({ attempt }) => !Number.isNaN(attempt)).sort((a, b) => a.attempt - b.attempt),
  };
}

// ---- acceptanceRows -----------------------------------------------------------------------------------------------------

/** The targets of the links in a cell, without their anchors. */
const linksOf = (cell) => [...cell.matchAll(/\]\(([^)]*)\)/g)].map((m) => m[1].replace(/#.*$/, '').trim()).filter((target) => target !== '');

function acceptanceRows(ctx) {
  const problems = [];
  const { trialRecord } = ctx.data();
  // The rows that only one record can prove.
  const fixed = {
    S10: `${RECORDS}/lane-u16-${PLUGIN}/record.json`, O1: `${RECORDS}/lane-a16-${PLUGIN}/result.json`,
    O4: trialRecord ?? 'the trial, which the data file does not name yet', O6: `${RECORDS}/lane-a16-${EARLIER_PLUGIN}/result.json`,
  };

  /** What is wrong with a cited file; [] when it is a record that passed, or a file without a verdict. */
  const wrongWith = (target, id) => {
    if (target.startsWith('../') || path.isAbsolute(target)) return ['is no path inside the repository'];
    if (!ctx.exists(target)) return ['is missing'];
    if (trialRecord !== null && `${target}/`.startsWith(`${trialRecord}/`)) return ctx.checkTrial(trialRecord);
    if (!target.endsWith('.json')) return [];
    const isRecord = /\/(?:result|record)\.json$/.test(target);
    const value = isRecord && target.startsWith(`${RECORDS}/`) ? readVersioned(ctx.at(target), { what: 'record' }) : JSON.parse(ctx.text(target));
    const verdict = value.pass ?? value.passed;
    const wrong = verdict === true || (verdict === undefined && !isRecord) ? [] : ['did not pass'];
    if (id.startsWith('S') && isRecord && value.plugin !== undefined && value.plugin !== PLUGIN) wrong.push(`is about ${value.plugin}`);
    return wrong;
  };

  const rows = rowsOf(ctx.text(`${EVIDENCE}/acceptance.md`));
  for (const [id] of rows) if (!ROW_IDS.includes(id)) problems.push(`${id}: no such row`);
  for (const id of ROW_IDS) {
    const say = (what) => problems.push(`${id}: ${what}`);
    const own = rows.filter((cells) => cells[0] === id);
    if (own.length !== 1) {
      say(own.length === 0 ? 'the row is missing' : 'more than one row');
      continue;
    }
    const [, claim, evidence = ''] = own[0];
    if (own[0].length !== 3 || claim === '') say('the row is not "| ID | Claim | Evidence |"');
    else if (/^open\b/i.test(evidence)) say(evidence);
    else {
      const targets = linksOf(evidence).map((target) => (/^(?:[a-z][a-z0-9+.-]*:|[\\/])/i.test(target) ? `../${target}`
        : path.posix.join(EVIDENCE, target).replace(/\/$/, '')));
      if (targets.length === 0) say('no link to a record');
      if (fixed[id] !== undefined && !targets.some((target) => `${target}/`.startsWith(`${fixed[id]}/`))) say(`does not cite ${fixed[id]}`);
      for (const target of new Set(targets)) {
        try {
          for (const wrong of wrongWith(target, id)) say(`${target}: ${wrong}`);
        } catch (err) {
          say(`${target}: ${errText(err)}`);
        }
      }
    }
  }
  return problems;
}

// ---- exceptions ---------------------------------------------------------------------------------------------------------

const FIRST_ENTRIES = [...ids('E', 8), 'R1']; // FR-030

/** The presets that a text names, each with the words up to the next one. */
function namedPresets(text) {
  const found = [...text.matchAll(/\bpreset(?:\.[a-z0-9_]+)+/g)];
  return found.map((m, i) => ({ id: m[0], words: text.slice(m.index + m[0].length, found[i + 1]?.index) }));
}

function exceptions(ctx) {
  const problems = [];
  const rows = ctx.exceptions();
  for (const id of FIRST_ENTRIES) if (!rows.some((row) => row.id === id)) problems.push(`${id}: the row is missing`);
  const seen = new Set();
  for (const { id, resolution, files, evidence, status, cells } of rows) {
    const say = (what) => problems.push(`${id}: ${what}`);
    if (!/^[ERG]\d+$/.test(id)) say('is no ID of the form E1, R1 or G1');
    if (seen.has(id)) say('the ID is there twice');
    seen.add(id);
    if (cells.length !== 7) say(`the row has ${cells.length} cells, not 7`);
    if (!/^(?:data|contract|accepted)(?:: \S.*)?$/.test(resolution)) say(`"${resolution}" is no resolution`);
    if (files === '') say('names no files');
    if (evidence === '') say('has no evidence');
    if (status !== 'resolved') say(`the status is "${status}", not "resolved"`);
  }

  if (!ctx.exists(ONSETS)) return problems; // the check `onsets` says so
  const { presets, decision } = ctx.onsets();
  const named = namedPresets(rows.filter((row) => row.id === 'E2').flatMap((row) => row.cells).join(' '));
  for (const id of decision.slow) {
    const { firstAudibleMs } = presets.find((row) => row.id === id);
    const [wanted, words] = firstAudibleMs === null ? [/not audible/i, 'not audible']
      : [new RegExp(`\\b${firstAudibleMs} ms\\b`), `${firstAudibleMs} ms`];
    const own = named.filter((preset) => preset.id === id);
    if (own.length === 0) problems.push(`E2: does not name the slow preset ${id}`);
    else if (!own.some((preset) => wanted.test(preset.words))) problems.push(`E2: names the slow preset ${id} without "${words}"`);
  }
  return problems;
}

// ---- pipelineDiff, exitCriterion ----------------------------------------------------------------------------------------

function pipelineDiff({ repo, base, end16 }) {
  const lines = [];
  const code = pipelineDiffMain(['--check'], { root: repo, base: base(), end16, say: (line) => lines.push(line) });
  return code === 0 ? [] : lines;
}

/** The files that define what the pipeline is (FR-034a). */
const DEFINITION = [
  ...['contracts/demo-file/', 'contracts/host-protocol/', 'contracts/presentation/', 'src/cli/main.ts', 'src/cli/usage.ts',
    'src/project/kinds.ts', 'host/src/'].map((file) => `${APP}/${file}`),
  'plugins/shared/src/presentation/',
];
const AGREED = /\buser(?:'s agreement| agreed)\b[^.;]{0,20}\d{4}-\d{2}-\d{2}/i;

function exitCriterion(ctx) {
  const changed = [
    ...ctx.paths('diff', '--name-only', '--no-renames', '-z', ctx.base(), '--', ...DEFINITION),
    ...ctx.paths('ls-files', '--others', '--exclude-standard', '-z', '--', ...DEFINITION),
  ];
  const general = ctx.exceptions().filter(({ id }) => id.startsWith('G'));
  return changed.flatMap((file) => {
    const entries = general.filter(({ files }) => pathsIn(files).includes(file));
    const agreed = entries.find(({ cells }) => cells.some((cell) => AGREED.test(cell)));
    if (agreed === undefined) {
      return [`${file} changed since the phase base, and ${entries.length === 0 ? 'no G entry names it'
        : `${entries.map(({ id }) => id).join(', ')} does not say "the user agreed on <yyyy-mm-dd>"`}`];
    }
    ctx.say(`exception to the exit criterion, with the user's agreement: ${file} (${agreed.id})`);
    return [];
  });
}

// ---- sidecarReview ------------------------------------------------------------------------------------------------------

const MANUAL = `plugins/${PLUGIN}/MANUAL.md`;
/** The files that count as a source, by kind (FR-005). The onset record counts for a slow preset, too. */
const SOURCES = {
  parameter: [MANUAL], page: [MANUAL], feature: [MANUAL],
  preset: [MANUAL, `tools/${PLUGIN}_preset_defs.h`],
  hint: [MANUAL, `plugins/${PLUGIN}/tests/data/presentation-schema.r1.txt`, 'specs/krate-demo-phase13/spec.md'],
};

function sidecarReview(ctx) {
  const problems = [];
  const sidecar = ctx.sidecar(ctx.data());
  const kinds = new Map(Object.entries({
    parameter: sidecar.parameters, page: sidecar.pages, preset: sidecar.presets, feature: sidecar.features, hint: sidecar.scenarioHints,
  }).flatMap(([kind, entries]) => entries.map(({ id }) => [id, kind])));
  const slow = ctx.exists(ONSETS) ? ctx.onsets().decision.slow : [];

  const files = new Map(); // file to its lines
  const linesOf = (file) => {
    if (!files.has(file)) files.set(file, ctx.text(file).replace(/\n$/, '').split('\n'));
    return files.get(file);
  };
  const sourceProblem = (source, id, kind) => {
    const m = /^(.+?):(\d+)(?:-(\d+))?$/.exec(withoutTicks(source));
    if (m === null) return 'is not <path>:<line> or <path>:<line>-<line>';
    const [file, from, to] = [m[1], Number(m[2]), Number(m[3] ?? m[2])];
    const isOnsets = file === ONSETS && slow.includes(id);
    if (!isOnsets && !SOURCES[kind].includes(file)) return `is no source for a ${kind}`;
    if (!ctx.exists(file)) return 'the file does not exist';
    if (from < 1 || to < from || to > linesOf(file).length) return `no such line, the file has ${linesOf(file).length}`;
    return isOnsets && !linesOf(file).slice(from - 1, to).some((line) => line.includes(`"${id}"`)) ? `the line is not about ${id}` : null;
  };

  const rows = rowsOf(ctx.text(`${RECORDS}/sidecar-review.md`)).map(([id, ...rest]) => [withoutTicks(id), ...rest]);
  for (const id of kinds.keys()) {
    const own = rows.filter((cells) => cells[0] === id).length;
    if (own !== 1) problems.push(`${id}: ${own === 0 ? 'no row' : `${own} rows, there must be one`}`);
  }
  for (const [id, kind, source = '', verdict] of rows) {
    const say = (what) => problems.push(`${id}: ${what}`);
    if (!kinds.has(id)) {
      say('the sidecar has no such ID');
      continue;
    }
    if (kind !== kinds.get(id)) say(`is a ${kinds.get(id)}, not a "${kind}"`);
    if (verdict !== 'pass') say(`the verdict is "${verdict ?? ''}", not "pass"`);
    for (const part of source.split(/,\s*/)) {
      const wrong = sourceProblem(part, id, kinds.get(id));
      if (wrong !== null) say(`the source "${part}" ${wrong}`);
    }
    if (slow.includes(id) && !source.includes(`${ONSETS}:`)) say(`is slow to start and does not cite its line of ${ONSETS}`);
  }
  return problems;
}

// ---- onsets -------------------------------------------------------------------------------------------------------------

const RULING_DATE = '2026-12-26'; // the user's ruling on audibleWindowMs 0
const AMENDED = ['FR-074', 'SC-026'];
const SLOW_SENTENCE = /Slow to start: first audible after|Not audible in the first/;

/** Does the item `id` of a spec hold a line with the ruling's date? */
function isAmended(spec, id) {
  const lines = spec.split('\n');
  const start = lines.findIndex((line) => new RegExp(`^- \\*\\*${id}\\b`).test(line));
  if (start < 0) return false;
  const after = lines.slice(start + 1);
  const end = after.findIndex((line) => /^(?:- \*\*(?:FR|SC)-|#)/.test(line));
  return after.slice(0, end < 0 ? undefined : end).some((line) => line.includes(RULING_DATE));
}

/** The two lines in Phase 10's spec and the code of R2 came in one commit. */
function amendmentProblems(ctx) {
  const now = ctx.text(PHASE_10_SPEC);
  const missing = AMENDED.filter((id) => !isAmended(now, id));
  if (missing.length > 0) return missing.map((id) => `${PHASE_10_SPEC}: no line of ${RULING_DATE} under ${id}`);
  const [commit] = ctx.commits('-SsoundExpected', `${ctx.base()}..HEAD`, '--', VERIFY);
  if (commit === undefined) return [`no commit since the phase base brings soundExpected into ${VERIFY}`];
  const [after, before] = [commit, `${commit}^`].map((tree) => ctx.inTree(tree, PHASE_10_SPEC) ?? '');
  return AMENDED.filter((id) => !isAmended(after, id) || isAmended(before, id))
    .map((id) => `${PHASE_10_SPEC}: the line under ${id} is not from commit ${commit}, which brings soundExpected into ${VERIFY}`);
}

function onsets(ctx) {
  const data = ctx.data();
  const { presets: described } = ctx.sidecar(data);
  const record = ctx.onsets();
  const problems = [];
  if (record.plugin !== PLUGIN) problems.push(`${ONSETS} is about ${record.plugin}`);

  // ---- the rows and the decision
  const isRow = (row) => typeof row?.passesToday === 'boolean' && typeof row.passesPerSegment === 'boolean'
    && (row.firstAudibleMs === null || Number.isInteger(row.firstAudibleMs));
  if (!isRow(record.defaultSound)) problems.push('no row for the default sound');
  const presets = Array.isArray(record.presets) ? record.presets : [];
  if (presets.length !== described.length) problems.push(`${count(presets.length, 'preset row')}, the sidecar has ${described.length} presets`);
  for (const { id } of described) {
    const own = presets.filter((row) => row.id === id);
    if (own.length === 0) problems.push(`${id}: no row`);
    else if (own.length > 1) problems.push(`${id}: more than one row`);
    else if (!isRow(own[0])) problems.push(`${id}: the row is not whole`);
  }
  if (problems.length > 0) return problems;
  const decision = decide(record);
  for (const name of new Set([...Object.keys(decision), ...Object.keys(record.decision ?? {})])) {
    if (!isDeepStrictEqual(record.decision?.[name], decision[name])) {
      problems.push(`decision.${name} is ${JSON.stringify(record.decision?.[name])}, the rows give ${JSON.stringify(decision[name])}`);
    }
  }
  if (decision.stop) problems.push('the decision is to stop and ask the user (FR-024)');

  // ---- what must agree with it
  const { remedy, slow } = decision;
  const configuration = JSON.parse(ctx.text(data.runConfiguration));
  if (configuration.audibleWindowMs !== (remedy ? 0 : undefined)) {
    problems.push(`${data.runConfiguration}: audibleWindowMs is ${configuration.audibleWindowMs ?? 'absent'}, it must be ${remedy ? '0' : 'absent'}`);
  }
  const state = remedy ? 'is not there, and the measurement asks for it' : 'is there, and the measurement does not ask for it';
  if (ctx.text(VERIFY).includes('soundExpected') !== remedy) problems.push(`${VERIFY}: R2 (soundExpected) ${state}`);
  if (ctx.exceptions().some(({ id }) => id === 'R2') !== remedy) problems.push(`exceptions.md: the row R2 ${state}`);
  for (const { id, description } of described) {
    const sentence = slowSentence(presets.find((row) => row.id === id));
    if (slow.includes(id) && !description.endsWith(sentence)) problems.push(`${id}: the description does not end with "${sentence}"`);
    if (!slow.includes(id) && SLOW_SENTENCE.test(description)) problems.push(`${id}: the description says that it starts slowly, and it passes`);
  }
  if (remedy) problems.push(...amendmentProblems(ctx));
  else if (!ctx.asks('diff', '--quiet', ctx.base(), '--', PHASE_10_SPEC)) {
    problems.push(`${PHASE_10_SPEC} changed since the phase base, and the measurement does not ask for R2`);
  }
  return problems;
}

// ---- dataFile, startRecord ----------------------------------------------------------------------------------------------

function dataFile(ctx) {
  const data = readAcceptanceData(ctx.at(DATA_FILE));
  return [
    ...(data.plugin === PLUGIN ? [] : [`${DATA_FILE} is about ${data.plugin}`]),
    ...(ctx.exists(data.manual.file) ? [] : [`${data.manual.file} is missing (lane W18)`]),
  ];
}

/** The status line of Phase 17 in the roadmap's text; undefined when there is none. */
function phase17Status(roadmap) {
  const lines = roadmap.split('\n');
  const start = lines.findIndex((line) => /^### Phase 17\b/.test(line));
  if (start < 0) return undefined;
  const after = lines.slice(start + 1);
  const end = after.findIndex((line) => /^#{1,3} /.test(line));
  return after.slice(0, end < 0 ? undefined : end).find((line) => line.startsWith('**Status:'));
}

function startRecord(ctx) {
  const base = ctx.base();
  const problems = [];
  if (!ctx.isAncestor(base, 'HEAD')) problems.push(`the phase base ${base} is not in this branch's history`);
  if (!phase17Status(ctx.inTree(base, ROADMAP) ?? '')?.startsWith('**Status: ✅ COMPLETE')) {
    problems.push(`${ROADMAP} in the phase base ${base} has no COMPLETE status line under Phase 17`);
  }
  const passedIn = (commit) => {
    const text = ctx.inTree(commit, W17_RECORD);
    return text !== undefined && JSON.parse(text).passed === true;
  };
  const w17 = ctx.commits('HEAD', '--', W17_RECORD).find(passedIn);
  if (w17 === undefined) return [...problems, `no commit has a passed ${W17_RECORD}`];
  if (!ctx.isAncestor(w17, base)) problems.push(`the phase base ${base} does not contain W17's commit ${w17}`);
  for (const commit of ctx.commits('HEAD', '--', 'specs/krate-demo-phase18/', `plugins/${PLUGIN}/demo/`)) {
    if (!ctx.isAncestor(w17, commit)) problems.push(`commit ${commit} belongs to this phase and does not contain W17's commit ${w17}`);
  }
  return problems;
}

// ---- trialRecords -------------------------------------------------------------------------------------------------------

const PANEL = 'drawer';
const DRAWER_LINE = '- Lesson: the final file opens the drawer:';
const DRAWER_FORM = new RegExp(`^${DRAWER_LINE} (yes|no) \\| Resolution: no change: FR-026a, `
  + '(?:the first complete file opens it|one feedback about it, after round (\\d+))$');
const NAME_LINE = '- Lesson: "phase16" in this folder\'s name is the script\'s name, the trial belongs to Phase 18 | Resolution: no change: DS6';

/** Does a demo file open the drawer, in a segment's entry or by an action? */
export const opensDrawer = ({ segments }) => segments.some(({ entry, actions }) =>
  (entry?.panels ?? []).some((panel) => panel.elementId === PANEL && panel.expanded === true)
  || actions.some((a) => a.type === 'presentation' && a.action === 'expand' && a.elementId === PANEL));

function lastAttemptProblems(ctx, dir) {
  const read = (file) => JSON.parse(ctx.text(`${dir}/rounds/${file}`).replace(/^\uFEFF/, ''));
  const rounds = fs.readdirSync(ctx.at(`${dir}/rounds`)).filter((name) => /^[1-9]\d*$/.test(name)).map(Number).sort((a, b) => a - b)
    .map((round) => ({ ...read(`${round}/round.json`), round }));
  const { barRound } = countRounds(rounds);
  if (barRound === null) return ['no round is complete'];
  const opens = (round) => opensDrawer(read(`${round}/demo.json`));

  const problems = [];
  const lines = ctx.text(`${dir}/record.md`).split('\n').map((line) => line.trimEnd());
  const names = lines.filter((line) => line === NAME_LINE).length;
  if (names !== 1) problems.push(`record.md has ${count(names, 'line')} "${NAME_LINE}", there must be one`);
  const own = lines.filter((line) => line.startsWith(DRAWER_LINE));
  if (own.length !== 1) return [...problems, `record.md has ${count(own.length, 'line')} "${DRAWER_LINE} ...", there must be one`];
  const form = DRAWER_FORM.exec(own[0]);
  if (form === null) return [...problems, `record.md: "${own[0]}" has not the form of plan section 10`];

  const [, said, after] = form;
  const last = rounds.at(-1).round;
  const found = opens(last) ? 'yes' : 'no';
  if (said !== found) problems.push(`record.md says "${said}" for the drawer, round ${last}'s demo.json gives "${found}"`);
  if (opens(barRound)) {
    if (after !== undefined) {
      problems.push(`record.md names a feedback after round ${after}, and the first complete file (round ${barRound}) opens the drawer`);
    }
  } else if (after === undefined) {
    problems.push(`the first complete file (round ${barRound}) does not open the drawer, and record.md names no feedback about it`);
  } else {
    const round = rounds.find((r) => r.round === Number(after));
    if (round === undefined) problems.push(`record.md names a feedback after round ${after}, which does not exist`);
    else if (round.round < barRound) problems.push(`record.md names a feedback after round ${after}, before the first complete round ${barRound}`);
    else if (round.feedback !== true) problems.push(`round ${after} is not marked as feedback, and record.md names one after it`);
  }
  return problems;
}

/** An attempt that missed the bar must have led to a corrected text or datum (FR-027). `allowed` holds the paths that count. */
function earlierAttemptProblems(ctx, dir, allowed) {
  if (!ctx.exists(`${dir}/record.md`)) return ['record.md is missing'];
  const lessons = ctx.text(`${dir}/record.md`).split('\n')
    .map((line) => /^- Lesson: \S.* \| Resolution: ([0-9a-f]{7,40}) (\S.*)$/.exec(line.trimEnd())).filter((m) => m !== null);
  if (lessons.length === 0) return ['record.md has no lesson with a commit and the path of the corrected text or data'];
  const wrong = lessons.map(([, commit, listed]) => {
    if (!ctx.asks('rev-parse', '--verify', '--quiet', `${commit}^{commit}`)) return `commit ${commit} does not exist`;
    const changed = ctx.filesOf(commit);
    const corrected = listed.split(/\s+/).filter((file) => changed.includes(file));
    if (corrected.length === 0) return `commit ${commit} does not change ${listed}`;
    return corrected.some((file) => allowed.includes(file)) ? null
      : `${corrected.join(', ')} is no format text, not the sidecar and in no G or E entry`;
  });
  return wrong.includes(null) ? [] : wrong.map((what) => `record.md: ${what}`);
}

function trialRecords(ctx) {
  const data = ctx.data();
  if (data.trialRecord === null) return [`${DATA_FILE} names no trial yet (lane T18)`];
  const problems = [];
  const attempts = ctx.attempts();
  const numbers = attempts.map(({ attempt }) => attempt);
  if (numbers.some((n, i) => n !== i + 1)) problems.push(`the attempts are not 1 to ${numbers.length}: ${numbers.join(', ')}`);
  const last = attempts.at(-1);
  if (last?.dir !== data.trialRecord) return [...problems, `${DATA_FILE} names ${data.trialRecord}, the last attempt is ${last?.dir ?? 'not there'}`];

  const allowed = [...FORMAT_TEXTS, data.sidecar,
    ...ctx.exceptions().filter(({ id }) => /^[EG]/.test(id)).flatMap(({ files }) => pathsIn(files))];
  for (const { dir } of attempts) {
    const found = dir === last.dir ? lastAttemptProblems(ctx, dir) : earlierAttemptProblems(ctx, dir, allowed);
    problems.push(...found.map((what) => `${dir}: ${what}`));
  }
  return problems;
}

// ---- sameBuild ----------------------------------------------------------------------------------------------------------

function sameBuild(ctx) {
  const problems = [];
  const plugins = [PLUGIN, EARLIER_PLUGIN];
  const [ours, earlier] = plugins.map((plugin) => ctx.record('b16', plugin));
  const [, p18] = plugins.map((plugin, i) => {
    const acceptance = ctx.record('a16', plugin);
    const host = [ours, earlier][i].binaries.host.sha256;
    const used = acceptance.checks.find(({ id }) => id === 's2.build')?.detail?.hostSha256;
    if (used !== host) problems.push(`lane-a16-${plugin} used the host ${used}, lane-b16-${plugin} built ${host}`);
    return acceptance;
  });
  if (ours.head !== earlier.head) problems.push(`two commits were built: ${PLUGIN} ${ours.head}, ${EARLIER_PLUGIN} ${earlier.head}`);
  if (ours.binaries.host.sha256 !== earlier.binaries.host.sha256) {
    problems.push(`two hosts were built: ${PLUGIN} ${ours.binaries.host.sha256}, ${EARLIER_PLUGIN} ${earlier.binaries.host.sha256}`);
  }

  // P18's own check s8.voice compares each imported file with V16's record, so its record holds the count only.
  const voices = ctx.record('v16', EARLIER_PLUGIN, 'record.json');
  const { pass, detail } = p18.checks.find(({ id }) => id === 's8.voice') ?? {};
  if (pass !== true || detail?.voices !== voices.files.length || p18.demoSha256 !== voices.demoSha256) {
    problems.push(`lane-a16-${EARLIER_PLUGIN} was not recorded with the ${voices.files.length} voice files of lane-v16-${EARLIER_PLUGIN}`);
  }
  // Phase 16's four. Other files are right only when lane V16 has checked them in a run of its own (SC-023).
  const before = JSON.parse(ctx.inTree(ctx.base(), `specs/krate-demo-phase16/evidence/records/lane-v16-${EARLIER_PLUGIN}/record.json`));
  if (voices.files.length !== before.files.length) {
    problems.push(`lane-v16-${EARLIER_PLUGIN} has ${voices.files.length} voice files, not ${before.files.length}`);
  }
  const other = voices.files.filter(({ narrationId, sha256 }) => before.files.find((f) => f.narrationId === narrationId)?.sha256 !== sha256);
  if (other.length > 0 && voices.head === before.head) {
    problems.push(...other.map(({ narrationId, sha256 }) => `lane-v16-${EARLIER_PLUGIN}: ${narrationId} ${sha256} is not Phase 16's voice file`));
  } else if (other.length > 0) ctx.say(`replaced voice files, checked by lane V16 again: ${other.map(({ narrationId }) => narrationId).join(', ')}`);
  return problems;
}

// ---- the commits --------------------------------------------------------------------------------------------------------

function textsInOneCommit(ctx) {
  const commits = ctx.commits(`${ctx.base()}..HEAD`, '--', RULES);
  if (commits.length === 0) return [`no commit since the phase base changes ${RULES}`];
  return commits.flatMap((commit) => {
    const changed = ctx.filesOf(commit);
    return FORMAT_TEXTS.filter((file) => !changed.includes(file)).map((file) => `commit ${commit} changes ${RULES} and not ${file}`);
  });
}

function snapshotBeforeExamples(ctx) {
  const [first] = ctx.commits('--diff-filter=A', 'HEAD', '--', `${EXAMPLES}/`);
  if (first === undefined) return [`no commit adds a file under ${EXAMPLES}/`];
  return ctx.inTree(first, SNAPSHOT) === undefined ? [`commit ${first} adds the first example, and its tree has no ${SNAPSHOT}`] : [];
}

// ---- voiceWording -------------------------------------------------------------------------------------------------------

function voiceWording(ctx) {
  const files = fs.readdirSync(ctx.at(EVIDENCE), { recursive: true }).filter((file) => /\.md$/i.test(file))
    .map((file) => `${EVIDENCE}/${file.replaceAll('\\', '/')}`);
  files.push(...ctx.attempts().map(({ dir }) => `${dir}/record.md`).filter(ctx.exists));
  return files.flatMap((file) => {
    const text = ctx.text(file);
    return [...text.matchAll(/\b(?:your|user['’]s)\s+voice/gi)]
      .map((m) => `${file}:${text.slice(0, m.index).split('\n').length}: says "${m[0].replace(/\s+/g, ' ')}"`);
  });
}

// ---- the command --------------------------------------------------------------------------------------------------------

export const CHECKS = { acceptanceRows, exceptions, pipelineDiff, exitCriterion, sidecarReview, onsets, dataFile, startRecord,
  trialRecords, sameBuild, textsInOneCommit, snapshotBeforeExamples, voiceWording };

/** The problems of one check; what cannot be read is one, too. */
export function problemsOf(name, ctx) {
  try {
    return CHECKS[name](ctx);
  } catch (err) {
    return [errText(err)];
  }
}

function sayLineCounts({ say, repo, base }) {
  say('line counts, a report that decides nothing:');
  try {
    const rows = countCost({ repo, base: base(), dataFile: DATA_FILE });
    for (const { part, files, lines } of rows) say(`  ${part}: ${lines} in ${count(files, 'file')}`);
  } catch (err) {
    say(`  not counted: ${errText(err)}`);
  }
}

/** The command; gives the exit code. The seams are those of contextOf. */
export function main(argv, seams) {
  const ctx = contextOf(seams);
  const { say } = ctx;
  if (argv.length > 0) {
    say(`${NAME}: refused: ${USAGE}`);
    return 2;
  }
  const names = Object.keys(CHECKS);
  const failed = names.filter((name) => {
    const problems = problemsOf(name, ctx);
    say(`${name}: ${problems.length === 0 ? 'ok' : count(problems.length, 'problem')}`);
    for (const problem of problems) say(`  ${problem}`);
    return problems.length > 0;
  });
  sayLineCounts(ctx);
  say(failed.length === 0 ? `${NAME}: PASS ${names.length} of ${names.length} checks`
    : `${NAME}: FAIL ${failed.length} of ${names.length} checks: ${failed.join(', ')}`);
  return failed.length === 0 ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
