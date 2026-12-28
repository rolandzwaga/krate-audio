// The trial record of Krate Demo Phase 16 and its check (specs/krate-demo-phase16 tasks.md T024; plan section 3.10; spec
// FR-013 to FR-015, FR-029). trial.mjs holds the commands and re-exports this file; v16-voice.mjs, acceptance.mjs and
// check-acceptance.mjs read a record through it. No CLI. Starts no process and needs no scratch folder. `recordDir` is
// absolute or relative to the repository. trial.json has version 1; Phase 8's records have none and are refused.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { isDeepStrictEqual } from 'node:util';

import { extractJsonBlock } from '../../krate-demo-phase8/evidence/lane-common.mjs';
import { abs, errText, loadApp, readVersioned } from './lane-common.mjs';
import * as trialRules from './trial-rules.mjs';

const app = await loadApp({
  'src/metadata/snapshot.ts': ['readSnapshot'],
  'src/validator/catalog.ts': ['indexCatalog'],
  'src/validator/gate.ts': ['validateDemo'],
  'src/validator/presentation-state.ts': ['indexSchema', 'visibleIn'],
  'src/validator/presentation-walk.ts': ['followView'],
  'src/validator/render-text.ts': ['renderReportText'],
  'src/validator/timeline.ts': ['releaseModel', 'resolveSegment'],
});

// What `start` stores beside trial.json and the pack.
const START_FILES = ['plugin-metadata.json', 'plugin-build.json', 'run-configuration.json', 'pack-listing.txt', 'manual.html',
  'request.md'];
const ROUND_FILES = ['reply.txt', 'demo.json', 'round.json', 'validation-report.json', 'report.txt'];

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
function readJson(file) {
  try {
    return JSON.parse(new TextDecoder().decode(fs.readFileSync(file)));   // drops a byte order mark, as the validator does
  } catch (err) {
    throw new Error(`${file} cannot be read (${errText(err)})`);
  }
}
const readText = (file) => fs.readFileSync(file, 'utf8');
const yesNo = (v) => (v ? 'yes' : 'no');
const listed = (list) => (list.length > 0 ? list.join(', ') : 'none');

const roundDir = (dir, n) => path.join(dir, 'rounds', String(n));

const roundEntries = (dir) => (fs.existsSync(path.join(dir, 'rounds')) ? fs.readdirSync(path.join(dir, 'rounds')) : []);
/** The numbers of the stored rounds, ascending. */
const roundNumbers = (dir) => roundEntries(dir).filter((name) => /^[1-9][0-9]*$/.test(name)).map(Number).sort((a, b) => a - b);

/** trial.json, version 1. Throws when it is missing, is no JSON or has another version, naming both versions. */
export const readTrial = (recordDir) => readVersioned(path.join(abs(recordDir), 'trial.json'), { what: 'trial record' });

const snapshotOf = (dir) => app.readSnapshot(path.join(dir, 'plugin-metadata.json'));

// Every stored round with its round.json and the missing points, found again from its demo.json.
function storedRounds(dir, trial, rules) {
  const snapshot = snapshotOf(dir);
  return roundNumbers(dir).map((n) => {
    const stored = readJson(path.join(roundDir(dir, n), 'round.json'));
    const missing = stored.errors > 0 ? []
      : rules.missingItems(readJson(path.join(roundDir(dir, n), 'demo.json')), snapshot, trial, app);
    return { ...stored, round: n, missing, stored };
  });
}

/** What trial.json says about the rounds: Phase 8's members with this phase's count. */
const trialRounds = (rounds, { polishRounds }) => rounds
  .map(({ round, errors }) => ({ round, errors, polish: polishRounds.includes(round) }));

const incompleteMessage = (missing, rules) => `${rules.incompleteSentence(missing)}\n`;

// ---- settle ----------------------------------------------------------------------------------------------------------

function writeChanged(file, text) {
  if (!fs.existsSync(file) || readText(file) !== text) fs.writeFileSync(file, text);
}
const jsonText = (value) => `${JSON.stringify(value, null, 2)}\n`;

/**
 * Makes round.json, trial.json and the last round's message.txt what FR-013 says; runs after every round and may run again
 * at any time. runRound counts polish rounds from the first valid round and knows neither missing points nor their message.
 * Only the last round's message can have been left by an interrupted command, so an earlier one is never touched: the check
 * must still see it. A message of a round marked as feedback is the user's and stays. `rules` is trial-rules.mjs.
 */
export function settle(recordDir, rules = trialRules) {
  const dir = abs(recordDir);
  const trial = readTrial(dir);
  const rounds = storedRounds(dir, trial, rules);
  const count = rules.countRounds(rounds);
  for (const { round, missing, stored } of rounds) {
    writeChanged(path.join(roundDir(dir, round), 'round.json'),
      jsonText({ ...stored, polish: count.polishRounds.includes(round), missing, feedback: stored.feedback === true }));
  }
  const last = rounds.at(-1);
  if (last !== undefined && last.errors === 0 && last.stored.feedback !== true) {
    const message = path.join(roundDir(dir, last.round), 'message.txt');
    if (last.missing.length > 0) writeChanged(message, incompleteMessage(last.missing, rules));
    else fs.rmSync(message, { force: true });   // feedback that stopped before its marker
  }
  for (const name of roundEntries(dir)) {
    // runRound builds a round under this name and renames it when it is whole.
    if (/^\.\d+\.partial$/.test(name)) fs.rmSync(path.join(dir, 'rounds', name), { recursive: true, force: true });
  }
  writeChanged(path.join(dir, 'trial.json'), jsonText({ ...trial, rounds: trialRounds(rounds, count) }));
}

// ---- record.md -------------------------------------------------------------------------------------------------------

// The user's fields, and what is wrong with a value: null when nothing is.
const notEmpty = (v) => (v === '' ? 'is empty' : null);
const RECORD_FIELDS = {
  Model: notEmpty,
  'How the pack was supplied': notEmpty,
  'How the manual was supplied': (v) => (v === 'whole' ? null : 'must read whole'),
  'Format reminders sent': (v) => (/^\d+$/.test(v) ? null : 'must be a number (0 when none)'),
};
const fieldsOf = (rounds) => ({
  ...RECORD_FIELDS,
  ...Object.fromEntries(rounds.map(({ round }) => [`Round ${round} file is the LLM's output, unedited`,
    (v) => (v === 'yes' ? null : 'must read yes')])),
});
const OWN_HEADING = '## Your fields';
const LESSONS_HEADING = '## Lessons';

/** The value after `<label>:`, trimmed; null without such a line. */
function fieldValue(text, label) {
  const line = text.split('\n').find((l) => l.startsWith(`${label}:`));
  return line === undefined ? null : line.slice(label.length + 1).trim();
}

const lessonLines = (text) => (text.split(`\n${LESSONS_HEADING}\n`)[1] ?? '').split('\n').filter((l) => l.trim() !== '');

// The part of record.md that comes from the other files; the check writes it again and compares.
function measuredPart(dir, trial, rounds) {
  const count = trialRules.countRounds(rounds);
  const request = readText(path.join(dir, 'request.md')).replaceAll('\r\n', '\n');
  const last = rounds.at(-1);
  const demo = last?.errors === 0 ? readJson(path.join(roundDir(dir, last.round), 'demo.json')) : undefined;
  return [
    `# Trial record: ${trial.date}-${trial.plugin}-phase16-${trial.attempt}`,
    '',
    '## Measured (written by `trial.mjs finish`)',
    '',
    `- Data file: ${trial.dataFile}`,
    `- Pack: pack-listing.txt SHA-256 ${sha256(fs.readFileSync(path.join(dir, 'pack-listing.txt')))}`,
    `- Manual: manual.html SHA-256 ${trial.manualSha256}, ${trial.manualUrl}`,
    `- Run configuration: run-configuration.json SHA-256 ${trial.runConfigurationSha256}`,
    `- Rounds: ${rounds.length}`,
    '',
    '| Round | Errors | Warnings | Review items | Missing points | Polish | Feedback |',
    '|---|---|---|---|---|---|---|',
    ...rounds.map((r) => `| ${r.round} | ${r.errors} | ${r.warnings} | ${r.reviewItems} | ${listed(r.missing)} | `
      + `${yesNo(count.polishRounds.includes(r.round))} | ${yesNo(r.feedback)} |`),
    '',
    `First-round errors (rule IDs): ${listed(rounds[0]?.errorRuleIds ?? [])}`,
    `First complete round: ${count.barRound ?? 'none'}`,
    `Paste-backs: ${count.pasteBacks ?? 'none'}`,
    `Meets the bar (at most five paste-backs): ${yesNo(count.meetsBar)}`,
    `Polish rounds: ${listed(count.polishRounds)}`,
    '',
    '| | In the request | In the last file |',
    '|---|---|---|',
    `| Video type / demoType | ${fieldValue(request, 'Video type')} | ${demo?.demoType ?? 'none'} |`,
    `| Approximate duration / targetDurationMs | ${fieldValue(request, 'Approximate duration')} | ${demo?.targetDurationMs ?? 'none'} |`,
    '',
    '',
  ].join('\n');
}

/**
 * record.md as `finish` writes it, after settle: the measured part and the user's fields. What an earlier record.md of this
 * trial already has in the fields and under "## Lessons" is kept, so a `finish` after feedback loses nothing.
 */
export function recordMarkdown(recordDir) {
  const dir = abs(recordDir);
  const trial = readTrial(dir);
  const rounds = storedRounds(dir, trial, trialRules);
  const file = path.join(dir, 'record.md');
  const earlier = fs.existsSync(file) ? readText(file).replaceAll('\r\n', '\n') : '';
  return `${measuredPart(dir, trial, rounds)}${[
    OWN_HEADING,
    '',
    'Fill in the text after each `:`. The manual must have been supplied whole; each round\'s line reads `yes`; the reminders are',
    'the ones about the format of a reply, 0 when none. Under "Lessons" write one line per lesson, or the single line `- none`:',
    '`- Lesson: <text> | Resolution: <commit> <path> [<path> ...]` or `- Lesson: <text> | Resolution: no change: <reason>`.',
    '',
    ...Object.keys(fieldsOf(rounds)).map((label) => `${label}: ${fieldValue(earlier, label) ?? ''}`.trimEnd()),
    '',
    LESSONS_HEADING,
    '',
    ...lessonLines(earlier),
  ].join('\n').trimEnd()}\n`;
}

function recordProblems(dir, trial, rounds) {
  const text = readText(path.join(dir, 'record.md')).replaceAll('\r\n', '\n');
  const problems = [];
  if (!text.startsWith(`${measuredPart(dir, trial, rounds)}${OWN_HEADING}\n`)) {
    problems.push('record.md: the measured part is not what the stored files give (run finish again)');
  }
  for (const [label, rule] of Object.entries(fieldsOf(rounds))) {
    const value = fieldValue(text, label);
    const wrong = value === null ? 'is missing' : rule(value);
    if (wrong !== null) problems.push(`record.md: "${label}:" ${wrong}`);
  }
  const lessons = lessonLines(text);
  if (lessons.length === 0) problems.push('record.md: no lesson line (write "- none" when there is none)');
  if (lessons.length === 1 && lessons[0].trim() === '- none') return problems;
  for (const line of lessons) {
    if (!/^- Lesson: \S.* \| Resolution: (?:no change: \S|[0-9a-f]{7,40} \S)/.test(line)) {
      problems.push(`record.md: lesson "${line}" has no resolution of the form "<commit> <path>" or "no change: <reason>"`);
    }
  }
  return problems;
}

// ---- the check -------------------------------------------------------------------------------------------------------

// What Phase 8 counts in a report (specs/krate-demo-phase8/evidence/lane-t8-trial.mjs:83-87, :137-156), from this side.
const INVENTED_ID_RULES = ['unknown_parameter', 'unknown_preset', 'unknown_page', 'unknown_pattern', 'unknown_feature',
  'unknown_element', 'unknown_reference', 'plugin_mismatch'];
const UNSUPPORTED_RULES = ['action_not_supported', 'midi_type_not_supported', 'presentation_unavailable'];
const ACTION_TYPE_PATH = /^\/segments\/\d+\/actions\/\d+\/(?:type|action)$/;

function countsOf(report) {
  const having = (test) => report.findings.filter(test);
  const errors = having((f) => f.severity === 'error');
  const warnings = having((f) => f.severity === 'warning');
  const ids = (findings) => [...new Set(findings.map((f) => f.ruleId))].sort();
  return {
    // An invalid report can list warnings only, when its errors are among the omitted findings.
    errors: report.valid ? 0 : Math.max(1, errors.length),
    warnings: warnings.length,
    reviewItems: report.reviewItems.length,
    omittedFindings: report.omittedFindings,
    countsAreLowerBounds: report.omittedFindings > 0,
    errorRuleIds: ids(errors),
    warningRuleIds: ids(warnings),
    inventedIds: having((f) => INVENTED_ID_RULES.includes(f.ruleId)).length,
    inventedActionTypes: having((f) => f.ruleId === 'schema_violation' && ACTION_TYPE_PATH.test(f.path)).length,
    unsupportedBehaviour: having((f) => UNSUPPORTED_RULES.includes(f.ruleId)).length,
  };
}

// pack-listing.txt against the pack's folder, both ways.
function packProblems(dir, pack) {
  const wanted = new Map([...readText(path.join(dir, 'pack-listing.txt')).matchAll(/^file (\S+) .*sha256=([0-9a-f]{64})\r?$/gm)]
    .map((m) => [m[1], m[2]]));
  const root = path.join(dir, pack);
  const found = new Map((fs.existsSync(root) ? fs.readdirSync(root, { recursive: true, withFileTypes: true }) : [])
    .filter((e) => e.isFile()).map((e) => path.join(e.parentPath, e.name))
    .map((file) => [path.relative(root, file).split(path.sep).join('/'), sha256(fs.readFileSync(file))]));
  return [...new Set([...wanted.keys(), ...found.keys(), 'catalog.json'])]
    .filter((name) => !found.has(name) || found.get(name) !== wanted.get(name))
    .map((name) => `${pack}/${name} ${found.has(name) ? 'is not the file pack-listing.txt lists' : 'missing'}`);
}

// null, or what is wrong with the message that went back after a round (FR-015).
function messageProblem({ round, errors, missing, feedback }, isLast, message, reportText) {
  const complete = errors === 0 && missing.length === 0;
  // The first complete round is the bar round, so a complete round is never before it.
  if (feedback && !complete) return 'the feedback marker is allowed only on a complete round, from the bar round on';
  if (complete && isLast) return message === null && !feedback ? null : 'message.txt or feedback with no round after it';
  if (message === null) return `message.txt missing, and round ${round} ${isLast ? 'needs an answer' : 'is not the last one'}`;
  if (complete) {
    if (!feedback) return 'message.txt after a complete round without the feedback marker';
    return message.trim() === '' ? 'message.txt is empty' : null;
  }
  if (errors > 0) {
    return [reportText, `${reportText}\n${trialRules.PASTE_SENTENCE}\n`].includes(message) ? null
      : 'message.txt is not report.txt, optionally followed by the fixed sentence';
  }
  return message === incompleteMessage(missing, trialRules) ? null
    : `message.txt is not the fixed sentence with the missing points ${listed(missing)}`;
}

// One stored round, everything found again from its files; adds to `problems` and gives the facts the count needs.
function checkRound(dir, n, trial, context, problems) {
  const at = (name) => path.join(roundDir(dir, n), name);
  const report = readJson(at('validation-report.json'));
  const reply = fs.readFileSync(at('reply.txt'));
  const demo = fs.readFileSync(at('demo.json'));
  const stored = readJson(at('round.json'));
  const say = (text) => problems.push(`round ${n}: ${text}`);

  if (stored.round !== n) say(`round.json says round ${stored.round}`);
  if (sha256(reply) !== stored.replySha256) say('reply.txt SHA-256 differs from the recorded one');
  if (sha256(demo) !== stored.demoSha256) say('demo.json SHA-256 differs from the recorded one');
  const block = extractJsonBlock(reply);
  const blocks = block.ok ? 1 : block.count;
  if (stored.savedFile === true) {   // FR-013: the LLM saved the file itself
    if (blocks > 0) say(`round.json says savedFile, and reply.txt holds ${blocks} json blocks`);
  } else if (!block.ok) say(`reply.txt holds ${blocks} json blocks`);
  else if (!demo.equals(block.bytes)) say('demo.json is not the json block of reply.txt');
  if (report.demoFile?.sha256 !== sha256(demo)) say('validation-report.json judges another demo.json');
  if (report.snapshot?.sha256 !== context.snapshotSha256) {
    say('validation-report.json judges another snapshot than plugin-metadata.json');
  }
  if (!isDeepStrictEqual(report.runConfiguration, context.runConfiguration)) {
    say('validation-report.json judges under another run configuration than run-configuration.json');
  }
  if (app.renderReportText(report) !== readText(at('report.txt'))) {
    say('report.txt is not the rendering of validation-report.json');
  }

  const counts = countsOf(report);
  for (const [member, value] of Object.entries(counts)) {
    if (!isDeepStrictEqual(stored[member], value)) {
      say(`round.json ${member} ${JSON.stringify(stored[member])}, the report gives ${JSON.stringify(value)}`);
    }
  }
  // A report that calls the file valid is not believed: the acceptance file and the bar rest on it.
  if (counts.errors === 0 && !app.validateDemo(new Uint8Array(demo), context).report.valid) {
    say('demo.json has errors against plugin-metadata.json, and its report has none');
    counts.errors = 1;
  }
  const missing = counts.errors > 0 ? [] : trialRules.missingItems(readJson(at('demo.json')), context.snapshot, trial, app);
  if (!isDeepStrictEqual(stored.missing, missing)) {
    say(`round.json missing ${JSON.stringify(stored.missing)}, the file gives ${JSON.stringify(missing)}`);
  }
  if (typeof stored.feedback !== 'boolean') say('round.json feedback is neither true nor false');
  return { ...counts, round: n, missing, feedback: stored.feedback === true, polish: stored.polish };
}

function roundsProblems(dir, trial, context) {
  const problems = [];
  const numbers = roundNumbers(dir);
  if (numbers.length === 0) return { problems: ['no round is stored'], rounds: null };
  for (const name of roundEntries(dir)) {
    if (!numbers.includes(Number(name))) problems.push(`rounds/${name} is no round`);
  }
  if (numbers.some((n, i) => n !== i + 1)) {
    return { problems: [...problems, `rounds/ is not 1 to ${numbers.length}: ${numbers.join(', ')}`], rounds: null };
  }
  const gaps = numbers.flatMap((n) => ROUND_FILES
    .filter((f) => !fs.existsSync(path.join(roundDir(dir, n), f))).map((f) => `round ${n}: ${f} missing`));
  if (gaps.length > 0) return { problems: [...problems, ...gaps], rounds: null };

  const rounds = numbers.map((n) => checkRound(dir, n, trial, context, problems));
  const count = trialRules.countRounds(rounds);
  for (const r of rounds) {
    const polish = count.polishRounds.includes(r.round);
    if (r.polish !== polish) problems.push(`round ${r.round}: round.json polish ${r.polish}, the count gives ${polish}`);
    const message = path.join(roundDir(dir, r.round), 'message.txt');
    const wrong = messageProblem(r, r === rounds.at(-1), fs.existsSync(message) ? readText(message) : null,
      readText(path.join(roundDir(dir, r.round), 'report.txt')));
    if (wrong !== null) problems.push(`round ${r.round}: ${wrong}`);
  }
  if (!isDeepStrictEqual(trial.rounds, trialRounds(rounds, count))) {
    problems.push('trial.json rounds differ from the stored rounds');
  }
  if (!count.meetsBar) {
    const first = count.barRound === null ? 'no round is complete' : `the first complete round is round ${count.barRound}`;
    problems.push(`${first}: the trial misses the bar (round 6)`);
  }
  if (!count.lastComplete) problems.push(`the last round (${numbers.length}) is not complete`);
  return { problems, rounds };
}

/**
 * Why the user's confirmation (FR-029) does not hold for the last round's demo.json; null when it does. An unreadable
 * record or one of another version is a reason too.
 */
export function confirmationProblem(recordDir) {
  const dir = abs(recordDir);
  try {
    const { confirmation } = readTrial(dir);
    const last = roundNumbers(dir).at(-1);
    if (last === undefined) return 'no round is stored';
    if (confirmation === undefined || confirmation === null) return 'no confirmation of the last round (run confirm)';
    if (confirmation.demoSha256 !== sha256(fs.readFileSync(path.join(roundDir(dir, last), 'demo.json')))) {
      return `the confirmation is for another demo.json than round ${last}'s (run confirm again)`;
    }
    return Number.isNaN(Date.parse(confirmation.at)) ? 'the confirmation has no time (run confirm again)' : null;
  } catch (err) {
    return errText(err);
  }
}

function contentProblems(dir, trial) {
  const file = (name) => path.join(dir, name);
  const missing = START_FILES.filter((name) => !fs.existsSync(file(name)));
  if (missing.length > 0) return missing.map((name) => `${name} missing`);

  const problems = [];
  for (const [name, member] of [['pack-listing.txt', 'packListingSha256'], ['manual.html', 'manualSha256'],
    ['run-configuration.json', 'runConfigurationSha256']]) {
    if (sha256(fs.readFileSync(file(name))) !== trial[member]) problems.push(`${name} SHA-256 differs from trial.json ${member}`);
  }
  const snapshot = snapshotOf(dir);
  const context = {
    snapshot,
    snapshotSha256: sha256(fs.readFileSync(file('plugin-metadata.json'))),
    pluginBuild: readVersioned(file('plugin-build.json'), { what: 'plugin build' }),
    runConfiguration: readVersioned(file('run-configuration.json'), { what: 'run configuration' }).process,
    presentationSchema: snapshot.presentation?.schema,
    presentationCapabilities: snapshot.presentation?.capabilities,
  };

  const pack = `${snapshot.plugin.id}-authoring-pack`;
  const packWrong = packProblems(dir, pack);
  problems.push(...packWrong);
  if (packWrong.length === 0) {
    const catalog = readJson(path.join(dir, pack, 'catalog.json'));
    if (catalog.snapshot?.sha256 !== context.snapshotSha256) {
      problems.push(`${pack}/catalog.json is not from plugin-metadata.json`);
    }
  }
  // The same names as in the pack's catalog, which comes from this snapshot.
  problems.push(...trialRules.requestProblems16(readText(file('request.md')), snapshot.authoring, trial)
    .map((p) => `request.md: ${p}`));

  const { problems: roundsWrong, rounds } = roundsProblems(dir, trial, context);
  problems.push(...roundsWrong);
  if (trial.finishedAt === undefined || !fs.existsSync(file('record.md'))) problems.push('the trial is not finished (run finish)');
  else if (rounds !== null) problems.push(...recordProblems(dir, trial, rounds));
  return problems;
}

/** Everything that is wrong with a trial record; [] is a pass (FR-015, plan section 3.10). Writes nothing. */
export function checkRecord(recordDir) {
  const dir = abs(recordDir);
  let trial;
  try {
    trial = readTrial(dir);
  } catch (err) {
    return [errText(err)];
  }
  const problems = [];
  try {
    problems.push(...contentProblems(dir, trial));
  } catch (err) {
    problems.push(errText(err));   // a file that cannot be read; the rest is not checked
  }
  const confirmation = confirmationProblem(dir);
  if (confirmation !== null && !problems.includes(confirmation)) problems.push(confirmation);
  return problems;
}
