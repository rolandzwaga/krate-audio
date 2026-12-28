// check-acceptance.mjs -- the check of acceptance.md, the acceptance record of Krate Demo Phase 16 (specs/krate-demo-phase16
// tasks.md T034, plan §3.13; spec FR-026, FR-027, SC-012, SC-017). The main loop runs it after lane U16. Reads files only.
//
// CLI: node specs/krate-demo-phase16/evidence/check-acceptance.mjs
//
// acceptance.md has one table row `| ID | Claim | Evidence |` per step of plan §19.5 (S), goal of plan §2 (G) and clause of
// plan §24 (D). The evidence is one or more links, relative to the file. A row that starts with "open" is open. A link to
// lane T16's trial (its folder or a file in it) or to the record of lane B16, V16, A16 or U16 has that record checked.
//
// Exit codes: 0 every row has evidence and every cited record passed; 1 a problem, one line each; 2 usage, or no file.
import fs from 'node:fs';
import path from 'node:path';

import { errText, readVersioned } from './lane-common.mjs';
import { checkRecord } from './trial-record.mjs';

const NAME = 'check-acceptance';
const USAGE = `usage: node specs/krate-demo-phase16/evidence/${NAME}.mjs (no argument)`;
const FILE = path.join(import.meta.dirname, 'acceptance.md');

const rowIds = (letter, count) => Array.from({ length: count }, (_, i) => `${letter}${i + 1}`);
export const ROW_IDS = [...rowIds('S', 10), ...rowIds('G', 13), ...rowIds('D', 7)];

// The rows whose evidence is a certain lane's record (FR-026; step 10 is the user's review).
const FIXED = { G1: 'T16', G2: 'T16', G4: 'T16', G5: 'T16', S10: 'U16' };
// Cited somewhere in any case. B16's record is checked when it is cited.
const NEEDED = ['T16', 'V16', 'A16', 'U16'];
const OUTSIDE = 'outside the application';

/** Reads what acceptance.md cites; `dir` is the folder that its links start from. */
export function seamsFor(dir) {
  const at = (target) => path.resolve(dir, target);
  return {
    // With `what`, a record of version 1.
    read: (target, what) => (what === undefined ? JSON.parse(fs.readFileSync(at(target), 'utf8')) : readVersioned(at(target), { what })),
    exists: (target) => fs.existsSync(at(target)),
    checkTrial: (target) => checkRecord(at(target)),
  };
}

// The lane whose record a link cites, and that record: the trial's folder or the lane's JSON file. null for any other file.
function laneOf(target) {
  const trial = /^(?:.*\/)?\d{4}-\d{2}-\d{2}-[a-z0-9]+-phase\d+-\d+(?=\/|$)/i.exec(target);
  if (trial) return { lane: 'T16', record: trial[0] };
  const lane = /(?:^|\/)lane-([bvau]16)-[a-z0-9]+\/(?:result|record)\.json$/i.exec(target);
  return lane && { lane: lane[1].toUpperCase(), record: target };
}

const notRelative = (target) => /^(?:[a-z][a-z0-9+.-]*:|[\\/])/i.test(target);
// The targets of the links in a cell, without anchor. A link to nothing, or to an anchor in acceptance.md itself, is none.
const linksOf = (cell) => [...cell.matchAll(/\]\(([^)]*)\)/g)].map((m) => m[1].replace(/#.*$/, '').trim())
  .filter((target) => target !== '')
  .map((target) => (notRelative(target) ? target : path.posix.normalize(target).replace(/\/$/, '')));

// The rows of all tables: { id, cells }.
const rowsOf = (text) => text.split(/\r?\n/).filter((line) => /^\s*\|/.test(line))
  .map((line) => line.trim().replace(/^\||\|$/g, '').split('|').map((cell) => cell.trim()))
  .filter(([id]) => id !== 'ID' && !/^:?-+:?$/.test(id))
  .map((cells) => ({ id: cells[0], cells }));

function rowProblem({ id, cells }) {
  if (cells.length !== 3) return 'the row does not have three cells';
  const [, claim, evidence] = cells;
  if (claim === '') return 'no claim';
  if (id === 'D1' && !claim.includes(OUTSIDE)) return `the claim does not say "${OUTSIDE}"`;
  if (/^open\b/i.test(evidence)) return 'open';
  return linksOf(evidence).length > 0 ? null : 'no link to its evidence';
}

// U16's verdict is worked out from the answers, which the main loop wrote by hand together with `pass`.
function reviewProblems({ answers, pass }) {
  const accepted = Array.isArray(answers) && answers.length === 6 && answers.every((answer) => answer === 'yes');
  const problems = accepted ? [] : [`the answers are not six times "yes": ${JSON.stringify(answers)}`];
  if (pass !== accepted) problems.push(`pass ${JSON.stringify(pass)} disagrees with the answers`);
  return problems;
}

/**
 * Everything that is wrong with the text of acceptance.md; [] is a pass. The seams get a link's target as the file has it.
 * What no row cites is reported only when every row has its evidence: an open row says it already.
 */
export function acceptanceProblems(text, { read, exists, checkTrial } = seamsFor(path.dirname(FILE))) {
  const problems = [];
  const rows = rowsOf(text);
  const cited = new Map(); // target to the IDs of its rows
  let whole = true;
  for (const id of ROW_IDS) {
    const own = rows.filter((row) => row.id === id);
    const wrong = own.length === 0 ? 'the row is missing' : own.length > 1 ? 'more than one row' : rowProblem(own[0]);
    if (wrong !== null) {
      problems.push(`${id}: ${wrong}`);
      whole = false;
      continue;
    }
    const links = linksOf(own[0].cells[2]);
    for (const target of new Set(links)) cited.set(target, [...(cited.get(target) ?? []), id]);
    const lane = FIXED[id];
    if (lane !== undefined && !links.some((target) => laneOf(target)?.lane === lane)) {
      problems.push(`${id}: does not cite lane ${lane}'s record`);
    }
  }
  for (const { id } of rows) if (!ROW_IDS.includes(id)) problems.push(`${id}: no such row`);

  // ---- the cited files ------------------------------------------------------------------------------------------------
  const records = new Map(); // record to { lane, checked, value }; value is null when it cannot be used
  for (const [target, ids] of cited) {
    const say = (what, about = target) => problems.push(`${about}: ${what} (cited by ${ids.join(', ')})`);
    const found = laneOf(target);
    if (found && !records.has(found.record)) records.set(found.record, { lane: found.lane, checked: false, value: null });
    if (notRelative(target)) {
      say('is no relative path');
    } else if (!exists(target)) {
      say('is missing');
    } else if (!found) {
      if (!/\.json$/i.test(target)) continue;
      try {
        const { pass } = read(target);
        if (pass !== undefined && pass !== true) say('did not pass');
      } catch (err) {
        say(`cannot be read (${errText(err)})`);
      }
    } else if (!records.get(found.record).checked) {
      const entry = records.get(found.record);
      entry.checked = true;
      try {
        if (found.lane === 'T16') {
          const wrong = checkTrial(found.record);
          for (const problem of wrong) say(problem, found.record);
          if (wrong.length === 0) entry.value = read(`${found.record}/trial.json`, 'trial record');
        } else {
          entry.value = read(target, `lane ${found.lane}'s record`);
          if (found.lane === 'U16') for (const problem of reviewProblems(entry.value)) say(problem);
          else if (entry.value.pass !== true) say('did not pass');
        }
      } catch (err) {
        say(errText(err));
      }
    }
  }

  // ---- the records together -------------------------------------------------------------------------------------------
  const only = {}; // lane to its one record, { file, value }
  for (const lane of new Set([...records.values()].map((entry) => entry.lane))) {
    const own = [...records].filter(([, entry]) => entry.lane === lane);
    if (own.length > 1) problems.push(`lane ${lane}: more than one record is cited: ${own.map(([file]) => file).join(', ')}`);
    else only[lane] = { file: own[0][0], value: own[0][1].value };
  }
  if (whole) {
    const lanes = new Set([...records.values()].map((entry) => entry.lane));
    for (const lane of NEEDED) if (!lanes.has(lane)) problems.push(`lane ${lane}: its record is not cited`);
  }
  const usable = [...records].filter(([, { value }]) => value !== null);
  if (new Set(usable.map(([, { value }]) => value.plugin)).size > 1) {
    problems.push(`the records are about different plugins: ${usable.map(([file, { value }]) => `${file} ${value.plugin}`).join(', ')}`);
  }
  // checkTrial compared the confirmation with the last round's demo.json, so its hash is that file's.
  const demo = only.T16?.value?.confirmation.demoSha256;
  for (const lane of ['V16', 'A16']) {
    const value = only[lane]?.value;
    if (demo !== undefined && value && value.demoSha256 !== demo) {
      problems.push(`${only[lane].file}: is for the demo file ${value.demoSha256}, the trial's last demo.json is ${demo}`);
    }
  }
  const [run, review] = [only.A16?.value, only.U16?.value];
  if (run && review && review.videoSha256 !== run.video?.sha256) {
    problems.push(`${only.U16.file}: is about the video ${review.videoSha256}, lane A16's video is ${run.video?.sha256}`);
  }
  return problems;
}

/** The command; gives the exit code. The seams are for the tests. */
export function main(argv, { file = FILE, say = console.log } = {}) {
  let text;
  try {
    if (argv.length > 0) throw new Error(USAGE);
    text = fs.readFileSync(file, 'utf8');
  } catch (err) {
    say(`${NAME}: refused: ${errText(err)}`);
    return 2;
  }
  const problems = acceptanceProblems(text, seamsFor(path.dirname(file)));
  for (const problem of problems) say(problem);
  say(problems.length === 0
    ? `${NAME}: PASS ${ROW_IDS.length}/${ROW_IDS.length} rows (10 of 10 steps, 13 of 13 goals, 7 of 7 clauses)`
    : `${NAME}: FAIL ${problems.length} problem${problems.length === 1 ? '' : 's'}`);
  return problems.length === 0 ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
