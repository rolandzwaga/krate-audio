// lane-t8-trial.mjs -- lane T8: the external-LLM authoring trial on Profundum (specs/krate-demo-phase8 tasks.md T031;
// plan PD11, binding, and section 10 row T8; spec FR-050 to FR-052, FR-056, FR-056a, FR-057, FR-058, DS8, SC-016 to
// SC-018 and, through --self-test, SC-024 to SC-029). The user runs it; never an agent (only --self-test, which loads
// no plugin, starts no host, runs no cmake, pandoc, gen-site.js or git, and calls no LLM). Reads no stdin, asks
// nothing, opens no socket. The application contains no AI: the LLM is the user's, outside it.
//
// Usage:
//   node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs start
//   node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs round <replyFile> [--with-sentence]
//   node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs continue [--with-sentence]
//   node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs finish
//   node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --check [<recordDir>]
//   node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --self-test
//
// start     preconditions (exit 2 before any write): busyMachine() null; lane U6, P8 and U8 --check exit 0; the P8
//           build-tree Profundum.vst3 and krate_demo_host.exe exist; pandoc answers; `git remote get-url origin` gives
//           <owner>/<name>; the record directory does not exist. Then creates
//           specs/krate-demo/trials/<YYYY-MM-DD>-profundum-phase8-<n>/ (local date, n = 1 + the largest attempt), a
//           scratch directory laneTmp (its path in <record>/.trial-project) and, with TEMP / TMP = laneTmp for every
//           child: init, metadata, the snapshot and build copies, export-pack --out <record> (stdout to
//           pack-listing.txt), the pack's hashes against lane P8's result.json, gen-site.js --out <laneTmp>/site with
//           REPO=<owner>/<name>, supplyManual, request.md (the fixed template) and trial.json.
// round     stores the LLM's whole reply as rounds/<k>/reply.txt, extracts the single fenced json block as demo.json
//           (zero or several blocks: exit 2 naming the count, nothing stored, no round consumed; FR-056), validates it
//           through the real `krate-demo validate` child and in-process (the two renderings must agree), writes
//           round.json (the DS8 counts, the polish marker of FR-057) and, when the round has errors, message.txt: the
//           round's report.txt, followed by DS8's fixed sentence with --with-sentence.
// continue  writes message.txt for the latest round when it has 0 errors (polish rounds, FR-057).
// finish    writes record.md: the measured part and the user's fields empty (FR-051, FR-056a); removes laneTmp and
//           .trial-project.
// --check   every SC-016 / SC-029 condition and FR-056a's field (default: the newest attempt); prints
//           `record complete`, `meets the bar`, `milestone 3`, `milestone 4`; the verdict only through countTrial.
// --self-test  SC-024 to SC-029 over records planted under os.tmpdir() (removed after); last line
//           `lane-t8-selftest: PASS <n>/<n> checks`.
//
// Between rounds the user sends the LLM only the round's message.txt, unchanged. After a refused extraction the user may
// send exactly the format reminder "Return the whole file in one fenced code block marked json, and no other json
// block." (FR-056a): not a paste-back, not a round, counted only in record.md's `Format reminders sent:`. Any other
// message voids the trial, and so does any edit of a reply or of a file (DS8).
//
// Exit codes: 0 done / check passed; 1 a step or check failed (each reason printed); 2 usage, a failed precondition or
// a refused extraction (nothing written).

import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

import { validateCatalogShape } from '../../../apps/krate-demo/src/authoring/catalog-schema.ts';
import { loadValidationInputs } from '../../../apps/krate-demo/src/cli/validation-inputs.ts';
import { readSnapshot } from '../../../apps/krate-demo/src/metadata/snapshot.ts';
import { validateDemo } from '../../../apps/krate-demo/src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../../apps/krate-demo/src/validator/host-profile.ts';
import { renderReportText } from '../../../apps/krate-demo/src/validator/render-text.ts';
import { serializeReport } from '../../../apps/krate-demo/src/validator/report.ts';
import {
  busyMachine, checkLaneP8Record, checkLaneU8Judgement, countTrial, extractJsonBlock, REPO_ROOT, REQUEST_TEMPLATE,
  requestProblems, requireTool, TRIAL_COUNTING_SENTENCES, versionNeutralHash,
} from './lane-common.mjs';

const PLUGIN = 'profundum';
const TRIALS_DIR = 'specs/krate-demo/trials';
const ATTEMPT_RE = /^(\d{4}-\d{2}-\d{2})-profundum-phase8-(\d+)$/;
const PHASE_TREE = 'build/krate-demo-probes';
const MODULE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`;
const HOST_EXE = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const CLI = 'apps/krate-demo/src/cli/main.ts';   // package.json scripts["krate-demo"]
const U6_SCRIPT = 'specs/krate-demo-phase6/evidence/lane-u6-review.mjs';
const P8_SCRIPT = 'specs/krate-demo-phase8/evidence/lane-p8-pack.mjs';
const U8_SCRIPT = 'specs/krate-demo-phase8/evidence/lane-u8-review.mjs';
const P8_RESULT = 'specs/krate-demo-phase8/evidence/records/lane-p8/result.json';
const LANES_MD = 'specs/krate-demo-phase8/evidence/lanes.md';
const TRIAL_PROJECT = '.trial-project';
const LANE_TMP_PREFIX = 'krate-demo-lane-t8-';
const PACK_DIR = `${PLUGIN}-authoring-pack`;
// DS8: the one sentence a paste-back may add after the report.
const PASTE_SENTENCE = 'Fix the findings in this report and return the whole corrected file.';
const ROUND_FILES = ['reply.txt', 'demo.json', 'round.json', 'validation-report.json', 'report.txt'];

// DS8's three counts, over report.findings.
const INVENTED_ID_RULES = new Set(['unknown_parameter', 'unknown_preset', 'unknown_page', 'unknown_pattern',
  'unknown_feature', 'unknown_element', 'unknown_reference', 'plugin_mismatch']);
const ACTION_TYPE_PATH = /^\/segments\/\d+\/actions\/\d+\/(?:type|action)$/;
const UNSUPPORTED_RULES = new Set(['action_not_supported', 'midi_type_not_supported', 'presentation_unavailable']);

// record.md's user fields (PD11 `finish`, FR-056a). The per-round attestation is ROUND_ATTESTATION(k).
const FIELD_MODEL = 'Model';
const FIELD_PACK_SUPPLY = 'How the pack was supplied';
const FIELD_MANUAL_SUPPLY = 'How the manual was supplied';
const FIELD_TOKENS = 'Pack size in tokens';
const FIELD_TOKEN_SOURCE = 'Token count source';
const FIELD_REMINDERS = 'Format reminders sent';
const FIELD_R19 = 'Whole manual sufficed (R19)';
const FIELD_M3 = 'Milestone 3 (your judgement, beginning met or not met)';
const FIELD_M4 = 'Milestone 4 (your judgement, beginning met or not met)';
const ROUND_ATTESTATION = (k) => `Round ${k} file is the LLM's output, unedited`;

const USAGE = [
  'usage: node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs start',
  '       node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs round <replyFile> [--with-sentence]',
  '       node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs continue [--with-sentence]',
  '       node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs finish',
  '       node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --check [<recordDir>]',
  '       node specs/krate-demo-phase8/evidence/lane-t8-trial.mjs --self-test',
].join('\n');

const abs = (p) => path.resolve(REPO_ROOT, p);
const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const writeJsonFile = (file, value) => fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
const sameBytes = (a, b) => Buffer.compare(Buffer.from(a), Buffer.from(b)) === 0;

/** A copy of base with each override set, every letter case of an overridden name dropped (one Windows spelling). */
function envWith(base, overrides) {
  const drop = new Set(Object.keys(overrides).map((n) => n.toUpperCase()));
  return { ...Object.fromEntries(Object.entries(base).filter(([n]) => !drop.has(n.toUpperCase()))), ...overrides };
}

// ---- rounds ----------------------------------------------------------------------------------------------------------

const roundDir = (recordDir, k) => path.join(recordDir, 'rounds', String(k));

/** The stored round numbers, ascending (directories of digits only). */
function roundNumbers(recordDir) {
  const dir = path.join(recordDir, 'rounds');
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isDirectory() && /^[1-9][0-9]*$/.test(e.name))
    .map((e) => Number(e.name))
    .sort((a, b) => a - b);
}

/** DS8's counts and the error and warning rule IDs of one report (R8: lower bounds when findings were omitted). */
function roundCounts(report) {
  const findings = report.findings;
  const errorFindings = findings.filter((f) => f.severity === 'error');
  const warningFindings = findings.filter((f) => f.severity === 'warning');
  const ids = (list) => [...new Set(list.map((f) => f.ruleId))].sort();
  return {
    // A report is valid exactly when it has no error, listed or omitted (report.ts buildReport): an invalid report
    // whose listed findings are all warnings still has an error.
    errors: report.valid ? 0 : Math.max(1, errorFindings.length),
    warnings: warningFindings.length,
    reviewItems: report.reviewItems.length,
    omittedFindings: report.omittedFindings,
    countsAreLowerBounds: report.omittedFindings > 0,
    errorRuleIds: ids(errorFindings),
    warningRuleIds: ids(warningFindings),
    inventedIds: findings.filter((f) => INVENTED_ID_RULES.has(f.ruleId)).length,
    inventedActionTypes: findings.filter((f) => f.ruleId === 'schema_violation' && ACTION_TYPE_PATH.test(f.path)).length,
    unsupportedBehaviour: findings.filter((f) => UNSUPPORTED_RULES.has(f.ruleId)).length,
  };
}

/** The message a round sends back: report.txt's bytes, optionally followed by `\n`, DS8's sentence and `\n`. */
function messageBytes(reportText, withSentence) {
  const report = Buffer.from(reportText);
  return withSentence ? Buffer.concat([report, Buffer.from(`\n${PASTE_SENTENCE}\n`, 'utf8')]) : report;
}

/** Writes round k from its parts into rounds/<k> (built under a partial name, then renamed); updates trial.json. */
function storeRound(recordDir, k, { reply, demo, report, reportText, withSentence, savedFile }) {
  const prior = roundNumbers(recordDir).map((n) => readJson(path.join(roundDir(recordDir, n), 'round.json')));
  const counts = roundCounts(report);
  const polish = prior.some((r) => r.errors === 0);
  const roundJson = {
    round: k,
    replySha256: sha256(reply),
    demoSha256: sha256(demo),
    ...counts,
    polish,
    withSentence: counts.errors > 0 ? withSentence : null,
    ...(savedFile === undefined ? {} : { savedFile: true }),
  };
  const rounds = path.join(recordDir, 'rounds');
  const partial = path.join(rounds, `.${k}.partial`);
  fs.rmSync(partial, { recursive: true, force: true });
  fs.mkdirSync(partial, { recursive: true });
  fs.writeFileSync(path.join(partial, 'reply.txt'), reply);
  fs.writeFileSync(path.join(partial, 'demo.json'), demo);
  fs.writeFileSync(path.join(partial, 'validation-report.json'), serializeReport(report));
  fs.writeFileSync(path.join(partial, 'report.txt'), reportText);
  writeJsonFile(path.join(partial, 'round.json'), roundJson);
  if (counts.errors > 0) fs.writeFileSync(path.join(partial, 'message.txt'), messageBytes(reportText, withSentence));
  fs.renameSync(partial, roundDir(recordDir, k));
  const trialFile = path.join(recordDir, 'trial.json');
  if (fs.existsSync(trialFile)) {
    const trial = readJson(trialFile);
    trial.rounds = [...(Array.isArray(trial.rounds) ? trial.rounds : []), { round: k, errors: counts.errors, polish }];
    writeJsonFile(trialFile, trial);
  }
  return roundJson;
}

/**
 * One round (PD11 `round`, FR-056): extract the single fenced json block of the reply, validate it in-process and
 * through the `krate-demo validate` child on projectDir (env: the child's environment), and store the round.
 * Resolves { code, lines, round }: code 2 on a refused extraction (nothing stored, no round consumed), 1 on a lane
 * failure (nothing stored), 0 when round <k> is stored. `savedFile` (Phase 16 FR-013): the demo file the LLM saved itself,
 * for a reply without a json block; its bytes are the round's demo.json.
 */
export async function runRound(recordDir, replyFile, { withSentence = false, projectDir, env, savedFile }) {
  if (!fs.existsSync(replyFile) || !fs.statSync(replyFile).isFile()) {
    return { code: 2, lines: [`reply file ${replyFile} missing`] };
  }
  if (savedFile !== undefined && !(fs.existsSync(savedFile) && fs.statSync(savedFile).isFile())) {
    return { code: 2, lines: [`saved file ${savedFile} missing`] };
  }
  const reply = fs.readFileSync(replyFile);
  const stored = roundNumbers(recordDir);
  const k = stored.length + 1;
  if (stored.some((n, i) => n !== i + 1)) return { code: 1, lines: [`rounds/ is not 1..${stored.length}: ${stored.join(', ')}`] };
  if (stored.length > 0 && !fs.existsSync(path.join(roundDir(recordDir, stored.length), 'message.txt'))) {
    return {
      code: 2,
      lines: [`round ${stored.length} has no message.txt, so nothing was sent back after it: run continue first`],
    };
  }

  const block = extractJsonBlock(reply);
  if (savedFile !== undefined && (block.ok || block.count > 0)) {
    return { code: 2, lines: ['the reply holds a json block: it is the file, and no saved file is taken'] };
  }
  const extract = savedFile === undefined ? block : { ok: true, bytes: fs.readFileSync(savedFile) };
  if (!extract.ok) {
    return {
      code: 2,
      lines: [
        `the reply holds ${extract.count} fenced json blocks, not one: nothing stored, round ${k} not consumed`,
        'you may send the LLM exactly: "Return the whole file in one fenced code block marked json, and no other json block." (count it in record.md "Format reminders sent:")',
      ],
    };
  }
  const demo = Buffer.from(extract.bytes);

  // One validator, two invocations (PD11 step 3): in-process, then the real command on the same files.
  fs.writeFileSync(path.join(projectDir, 'demo.json'), demo);
  const io = { cwd: projectDir, env, stdout: () => {}, stderr: () => {} };
  let inputs;
  try {
    inputs = await loadValidationInputs(projectDir, io);
  } catch (err) {
    return { code: 1, lines: [`the trial project cannot be validated: ${err instanceof Error ? err.message : String(err)}`] };
  }
  if (!sameBytes(inputs.demoBytes, demo)) return { code: 1, lines: ['demo.json changed while it was read'] };
  const { report } = validateDemo(inputs.demoBytes, inputs.context);
  const rendering = Buffer.from(renderReportText(report), 'utf8');
  const child = spawnSync(process.execPath, [abs(CLI), 'validate', projectDir], {
    cwd: REPO_ROOT, env, windowsHide: true, maxBuffer: 64 << 20, timeout: 300_000,
  });
  if (child.error || (child.status !== 0 && child.status !== 1)) {
    const why = child.error ? child.error.message : `exit ${String(child.status)}`;
    return { code: 1, lines: [`krate-demo validate failed (${why}): ${String(child.stderr ?? '').trim()}`] };
  }
  if (!sameBytes(child.stdout, rendering)) {
    return { code: 1, lines: ['krate-demo validate printed another report than the in-process validation of the same file'] };
  }
  if (report.demoFile.sha256 !== sha256(demo)) return { code: 1, lines: ['the report judges another demo.json'] };

  const roundJson = storeRound(recordDir, k, { reply, demo, report, reportText: child.stdout, withSentence, savedFile });
  const lines = [
    `round ${k} stored: ${roundJson.errors} errors, ${roundJson.warnings} warnings, ${roundJson.reviewItems} review items` +
      `${roundJson.countsAreLowerBounds ? ' (counts are lower bounds: findings omitted)' : ''}` +
      `${roundJson.polish ? ' (polish round, outside the count)' : ''}`,
  ];
  lines.push(roundJson.errors > 0
    ? `send the LLM ${path.join(roundDir(recordDir, k), 'message.txt')}, unchanged`
    : 'the round has 0 errors: finish, or continue into polish rounds');
  return { code: 0, lines, round: roundJson };
}

/** PD11 `continue`: message.txt for the latest round when it has 0 errors. Returns { code, lines }. */
function continueTrial(recordDir, { withSentence = false } = {}) {
  const stored = roundNumbers(recordDir);
  if (stored.length === 0) return { code: 2, lines: ['no round yet'] };
  const k = stored[stored.length - 1];
  const dir = roundDir(recordDir, k);
  const roundJson = readJson(path.join(dir, 'round.json'));
  if (roundJson.errors !== 0) return { code: 2, lines: [`round ${k} has errors: its message.txt is already written`] };
  if (fs.existsSync(path.join(dir, 'message.txt'))) return { code: 2, lines: [`round ${k} already has message.txt`] };
  fs.writeFileSync(path.join(dir, 'message.txt'), messageBytes(fs.readFileSync(path.join(dir, 'report.txt')), withSentence));
  writeJsonFile(path.join(dir, 'round.json'), { ...roundJson, withSentence });
  return { code: 0, lines: [`send the LLM ${path.join(dir, 'message.txt')}, unchanged`] };
}

// ---- the manual ------------------------------------------------------------------------------------------------------

/**
 * PD11 `supplyManual`: copies <siteDir>/profundum/manual.html byte for byte to <recordDir>/manual.html and sets
 * trial.json's manualSha256 (creating trial.json as { manualSha256 } when absent). Throws when the page is missing.
 */
export function supplyManual(siteDir, recordDir) {
  const source = path.join(siteDir, PLUGIN, 'manual.html');
  if (!fs.existsSync(source) || !fs.statSync(source).isFile()) throw new Error(`${source} missing: no generated manual`);
  const bytes = fs.readFileSync(source);
  fs.writeFileSync(path.join(recordDir, 'manual.html'), bytes);
  const manualSha256 = sha256(bytes);
  const trialFile = path.join(recordDir, 'trial.json');
  const trial = fs.existsSync(trialFile) ? readJson(trialFile) : {};
  writeJsonFile(trialFile, { ...trial, manualSha256 });
  return manualSha256;
}

// ---- record.md -------------------------------------------------------------------------------------------------------

const listOrNone = (list) => (list.length > 0 ? list.join(', ') : 'none');

/** pack-listing.txt's totals line, or null. */
function listingTotals(text) {
  const m = /^total files=(\d+) bytes=(\d+) characters=(\d+)$/m.exec(text);
  return m ? { files: Number(m[1]), bytes: Number(m[2]), characters: Number(m[3]) } : null;
}

/** The record's rounds with their counts recomputed from each validation-report.json. */
function recordRounds(recordDir) {
  return roundNumbers(recordDir).map((k) => {
    const dir = roundDir(recordDir, k);
    const report = readJson(path.join(dir, 'validation-report.json'));
    return { round: k, report, counts: roundCounts(report) };
  });
}

/** PD11 `finish`: the measured part and the user's fields, empty. */
function recordMarkdown(recordDir) {
  const rounds = recordRounds(recordDir);
  const verdict = countTrial(rounds.map((r) => ({ round: r.round, errors: r.counts.errors })));
  const listingFile = path.join(recordDir, 'pack-listing.txt');
  const listingText = fs.existsSync(listingFile) ? fs.readFileSync(listingFile, 'utf8') : '';
  const totals = listingTotals(listingText);
  const trial = fs.existsSync(path.join(recordDir, 'trial.json')) ? readJson(path.join(recordDir, 'trial.json')) : {};
  const first = rounds[0]?.counts;
  const yesNo = (b) => (b ? 'yes' : 'no');
  const lines = [
    `# Lane T8 trial record: ${path.basename(recordDir)}`,
    '',
    '## Measured (written by `lane-t8-trial.mjs finish`)',
    '',
    `- Pack: ${PACK_DIR}, ${totals ? `${totals.files} files, ${totals.bytes} bytes, ${totals.characters} characters` : 'no totals line'}` +
      ` (pack-listing.txt SHA-256 ${listingText === '' ? 'missing' : sha256(fs.readFileSync(listingFile))})`,
    `- Manual: manual.html SHA-256 ${trial.manualSha256 ?? 'missing'}`,
    `- Rounds: ${rounds.length}`,
    '',
    '| Round | Errors | Warnings | Review items | Invented IDs | Invented action types | Unsupported behaviour | Polish | Lower bounds |',
    '|---|---|---|---|---|---|---|---|---|',
    ...rounds.map((r) => `| ${r.round} | ${r.counts.errors} | ${r.counts.warnings} | ${r.counts.reviewItems} | ` +
      `${r.counts.inventedIds} | ${r.counts.inventedActionTypes} | ${r.counts.unsupportedBehaviour} | ` +
      `${yesNo(verdict.polishRounds.includes(r.round))} | ${yesNo(r.counts.countsAreLowerBounds)} |`),
    '',
    `First-round errors (rule IDs): ${listOrNone(first?.errorRuleIds ?? [])}`,
    `First-round warnings (rule IDs): ${listOrNone(first?.warningRuleIds ?? [])}`,
    `First valid round: ${verdict.firstValidRound ?? 'none'}`,
    `Paste-backs: ${verdict.pasteBacks ?? 'none'}`,
    `Meets the bar (at most five paste-backs): ${yesNo(verdict.meetsBar)}`,
    `Polish rounds: ${listOrNone(verdict.polishRounds.map(String))}`,
    '',
    '## Your fields',
    '',
    'Fill the text after each `: `. The manual supply must read `whole`; the token figure is a positive integer and its',
    'source the counter you read it from; each round attestation reads `yes`; `Format reminders sent:` is the number of',
    'format reminders you sent after a refused extraction (0 when none); each milestone begins with `met` or `not met`.',
    'Under `## Lessons`, one line per lesson: `- Lesson: <text> | Resolution: <commit> <path> [<path> ...]` or',
    '`- Lesson: <text> | Resolution: no change: <reason>`, or the single line `- none`.',
    '',
    `${FIELD_MODEL}: `,
    `${FIELD_PACK_SUPPLY}: `,
    `${FIELD_MANUAL_SUPPLY}: `,
    `${FIELD_TOKENS}: `,
    `${FIELD_TOKEN_SOURCE}: `,
    `${FIELD_REMINDERS}: `,
    ...rounds.map((r) => `${ROUND_ATTESTATION(r.round)}: `),
    `${FIELD_R19}: `,
    `${FIELD_M3}: `,
    `${FIELD_M4}: `,
    '',
    '## Lessons',
    '',
  ];
  return `${lines.join('\n')}\n`;
}

/** The absolute laneTmp a record's .trial-project names, only when it is a lane T8 scratch directory under os.tmpdir(). */
function laneTmpOf(recordDir) {
  const file = path.join(recordDir, TRIAL_PROJECT);
  if (!fs.existsSync(file)) return null;
  const laneTmp = fs.readFileSync(file, 'utf8').trim();
  const tmp = path.resolve(os.tmpdir());
  const inside = path.isAbsolute(laneTmp) && path.dirname(path.resolve(laneTmp)).toLowerCase() === tmp.toLowerCase()
    && path.basename(laneTmp).startsWith(LANE_TMP_PREFIX);
  if (!inside) throw new Error(`${file} names ${laneTmp}, not a ${LANE_TMP_PREFIX}* directory under ${tmp}`);
  return laneTmp;
}

/** PD11 `finish`: record.md (refused when it exists or no round is stored), then laneTmp and .trial-project removed. */
function finishTrial(recordDir) {
  const recordMd = path.join(recordDir, 'record.md');
  if (fs.existsSync(recordMd)) return { code: 2, lines: [`${recordMd} exists: finish never overwrites the user's fields`] };
  if (roundNumbers(recordDir).length === 0) return { code: 2, lines: ['no round stored'] };
  const laneTmp = laneTmpOf(recordDir);
  fs.writeFileSync(recordMd, recordMarkdown(recordDir));
  if (laneTmp !== null) fs.rmSync(laneTmp, { recursive: true, force: true });
  fs.rmSync(path.join(recordDir, TRIAL_PROJECT), { force: true });
  return { code: 0, lines: [`wrote ${recordMd}: fill its fields, then run --check`] };
}

// ---- --check ---------------------------------------------------------------------------------------------------------

/** `<label>: <value>` of record.md (the first such line), trimmed; null when the line is absent. */
function fieldValue(text, label) {
  for (const line of text.split(/\r?\n/)) {
    if (line.startsWith(`${label}:`)) return line.slice(label.length + 1).trim();
  }
  return null;
}

/** The lines of a `## <heading>` section, up to the next `## ` heading. */
function sectionLines(text, heading) {
  const lines = text.split(/\r?\n/);
  const at = lines.findIndex((l) => l.trim() === `## ${heading}`);
  if (at < 0) return null;
  const rest = lines.slice(at + 1);
  const end = rest.findIndex((l) => l.startsWith('## '));
  return end < 0 ? rest : rest.slice(0, end);
}

/** `git cat-file -e <commit>^{commit}` and `git cat-file -e <commit>:<path>` (lesson resolutions, SC-018). */
function gitCommitHas(commit, repoPath) {
  const target = repoPath === undefined ? `${commit}^{commit}` : `${commit}:${repoPath}`;
  const r = spawnSync('git', ['cat-file', '-e', target], { cwd: REPO_ROOT, windowsHide: true });
  return !r.error && r.status === 0;
}

/**
 * Every SC-016 / SC-029 condition and FR-056a's field over one record (PD11 `--check`). Returns { problems,
 * meetsBar, pasteBacks, milestone3, milestone4 }. commitHas(commit, path?) is the lesson-commit test (git by default).
 */
function checkRecord(recordDir, { commitHas = gitCommitHas } = {}) {
  const problems = [];
  const at = (name) => path.join(recordDir, name);
  const exists = (name) => fs.existsSync(at(name));
  const out = { problems, meetsBar: false, pasteBacks: null, milestone3: 'not met', milestone4: 'not met' };

  if (exists(TRIAL_PROJECT)) problems.push(`${TRIAL_PROJECT} exists: the trial is still open (run finish)`);

  // trial.json, the record's snapshot and build.
  let trial = {};
  if (!exists('trial.json')) problems.push('trial.json missing');
  else trial = readJson(at('trial.json'));
  let snapshotSha256 = null;
  let context = null;
  if (!exists('plugin-metadata.json') || !exists('plugin-build.json')) {
    problems.push('plugin-metadata.json or plugin-build.json missing (the trial project\'s snapshot and build)');
  } else {
    snapshotSha256 = sha256(fs.readFileSync(at('plugin-metadata.json')));
    const build = readJson(at('plugin-build.json'));
    context = {
      snapshot: readSnapshot(at('plugin-metadata.json')),
      snapshotSha256,
      pluginBuild: { pluginVersion: build.pluginVersion, bundleSha256: build.bundleSha256 },
      runConfiguration: DEFAULT_RUN_CONFIGURATION,
    };
  }

  // The pack and its listing (FR-051).
  let catalog = null;
  const listingFile = 'pack-listing.txt';
  if (!exists(PACK_DIR) || !exists(listingFile)) {
    problems.push(`${PACK_DIR}/ or ${listingFile} missing`);
  } else {
    const listingBytes = fs.readFileSync(at(listingFile));
    if (trial.packListingSha256 !== sha256(listingBytes)) problems.push('trial.json packListingSha256 differs from pack-listing.txt');
    const listed = new Map();
    for (const m of listingBytes.toString('utf8').matchAll(/^file (\S+) bytes=\d+ characters=\d+ sha256=([0-9a-f]{64})$/gm)) {
      listed.set(m[1], m[2]);
    }
    const onDisk = new Map();
    const walk = (dir, prefix) => {
      for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
        const rel = prefix === '' ? e.name : `${prefix}/${e.name}`;
        if (e.isDirectory()) walk(path.join(dir, e.name), rel);
        else onDisk.set(rel, sha256(fs.readFileSync(path.join(dir, e.name))));
      }
    };
    walk(at(PACK_DIR), '');
    for (const [rel, hash] of onDisk) if (listed.get(rel) !== hash) problems.push(`${PACK_DIR}/${rel} is not the file pack-listing.txt lists`);
    for (const rel of listed.keys()) if (!onDisk.has(rel)) problems.push(`${PACK_DIR}/${rel} listed but missing`);
    if (!onDisk.has('catalog.json')) problems.push(`${PACK_DIR}/catalog.json missing`);
    else {
      catalog = readJson(at(`${PACK_DIR}/catalog.json`));
      for (const issue of validateCatalogShape(catalog)) {
        problems.push(`catalog.json fails its schema at ${issue.instancePath || '/'}: ${issue.keyword} (${issue.message})`);
      }
      if (snapshotSha256 !== null && catalog?.snapshot?.sha256 !== snapshotSha256) {
        problems.push('catalog.json was not exported from the record\'s plugin-metadata.json');
      }
    }
  }

  // request.md (FR-050, Q4).
  if (!exists('request.md')) problems.push('request.md missing');
  else if (catalog !== null) for (const p of requestProblems(fs.readFileSync(at('request.md'), 'utf8'), catalog)) problems.push(`request.md: ${p}`);

  // The manual (FR-050, Q8, SC-029).
  for (const e of fs.readdirSync(recordDir, { withFileTypes: true })) {
    if (e.isFile() && /manual/i.test(e.name) && e.name !== 'manual.html') problems.push(`the manual supplied is ${e.name}, not manual.html`);
  }
  if (!exists('manual.html')) problems.push('manual.html missing: no copy of the manual supplied');
  else if (trial.manualSha256 !== sha256(fs.readFileSync(at('manual.html')))) {
    problems.push('manual.html SHA-256 differs from trial.json manualSha256');
  }

  // The rounds (FR-051, FR-056, FR-057, DS8).
  const numbers = roundNumbers(recordDir);
  if (fs.existsSync(at('rounds'))) {
    for (const e of fs.readdirSync(at('rounds'))) if (!/^[1-9][0-9]*$/.test(e)) problems.push(`rounds/${e} is not a round`);
  }
  if (numbers.length === 0) problems.push('no round stored');
  if (numbers.some((n, i) => n !== i + 1)) problems.push(`rounds are not 1..${numbers.length}: ${numbers.join(', ')}`);
  const rounds = [];
  for (const k of numbers) {
    const dir = roundDir(recordDir, k);
    const missing = ROUND_FILES.filter((f) => !fs.existsSync(path.join(dir, f)));
    if (missing.length > 0) {
      problems.push(`round ${k}: ${missing.join(', ')} missing`);
      continue;
    }
    const roundJson = readJson(path.join(dir, 'round.json'));
    const reply = fs.readFileSync(path.join(dir, 'reply.txt'));
    const demo = fs.readFileSync(path.join(dir, 'demo.json'));
    const report = readJson(path.join(dir, 'validation-report.json'));
    const reportText = fs.readFileSync(path.join(dir, 'report.txt'));
    if (roundJson.round !== k) problems.push(`round ${k}: round.json says round ${String(roundJson.round)}`);
    if (sha256(reply) !== roundJson.replySha256) problems.push(`round ${k}: reply.txt SHA-256 differs from the recorded one`);
    if (sha256(demo) !== roundJson.demoSha256) problems.push(`round ${k}: demo.json SHA-256 differs from the recorded one`);
    const extract = extractJsonBlock(reply);
    if (!extract.ok) problems.push(`round ${k}: reply.txt holds ${extract.count} fenced json blocks`);
    else if (!sameBytes(extract.bytes, demo)) problems.push(`round ${k}: demo.json is not the re-extraction of reply.txt`);
    if (report.demoFile?.sha256 !== sha256(demo)) problems.push(`round ${k}: validation-report.json judges another demo.json`);
    if (snapshotSha256 !== null && report.snapshot?.sha256 !== snapshotSha256) {
      problems.push(`round ${k}: validation-report.json judges another snapshot than plugin-metadata.json`);
    }
    if (!sameBytes(Buffer.from(renderReportText(report), 'utf8'), reportText)) {
      problems.push(`round ${k}: report.txt is not the rendering of validation-report.json`);
    }
    const counts = roundCounts(report);
    for (const member of ['errors', 'warnings', 'reviewItems', 'omittedFindings', 'countsAreLowerBounds', 'errorRuleIds',
      'inventedIds', 'inventedActionTypes', 'unsupportedBehaviour']) {
      if (JSON.stringify(roundJson[member]) !== JSON.stringify(counts[member])) {
        problems.push(`round ${k}: round.json ${member} ${JSON.stringify(roundJson[member])}, the report gives ${JSON.stringify(counts[member])}`);
      }
    }
    const isLast = k === numbers[numbers.length - 1];
    const hasMessage = fs.existsSync(path.join(dir, 'message.txt'));
    if (!hasMessage && (counts.errors > 0 || !isLast)) problems.push(`round ${k}: message.txt missing`);
    if (hasMessage && counts.errors === 0 && isLast) problems.push(`round ${k}: message.txt with no round after it`);
    if (hasMessage) {
      const message = fs.readFileSync(path.join(dir, 'message.txt'));
      if (!sameBytes(message, messageBytes(reportText, false)) && !sameBytes(message, messageBytes(reportText, true))) {
        problems.push(`round ${k}: message.txt is not report.txt, optionally followed by the fixed sentence`);
      }
    }
    rounds.push({ round: k, roundJson, demo, counts });
  }
  const verdict = countTrial(rounds.map((r) => ({ round: r.round, errors: r.counts.errors })));
  for (const r of rounds) {
    const polish = verdict.polishRounds.includes(r.round);
    if (polish && r.roundJson.polish !== true) problems.push(`round ${r.round}: a polish round without the polish marker`);
    if (!polish && r.roundJson.polish !== false) problems.push(`round ${r.round}: the polish marker on a counted round`);
  }
  const trialRounds = rounds.map((r) => ({ round: r.round, errors: r.counts.errors, polish: verdict.polishRounds.includes(r.round) }));
  if (JSON.stringify(trial.rounds) !== JSON.stringify(trialRounds)) problems.push('trial.json rounds differ from the stored rounds');

  // The bar file, validated again (FR-052).
  let barValid = false;
  if (verdict.firstValidRound !== null && context !== null) {
    const bar = rounds.find((r) => r.round === verdict.firstValidRound);
    const { report } = validateDemo(new Uint8Array(bar.demo), context);
    barValid = report.valid;
    if (!barValid) problems.push(`round ${bar.round}: the bar file has errors against plugin-metadata.json`);
  }
  out.meetsBar = verdict.meetsBar && barValid;
  out.pasteBacks = verdict.pasteBacks;

  // record.md: the measured part and the user's fields (FR-051, FR-054, FR-056a, DS7, R19).
  if (!exists('record.md')) {
    problems.push('record.md missing (run finish)');
    return out;
  }
  const md = fs.readFileSync(at('record.md'), 'utf8');
  const expectLine = (label, value) => {
    const found = fieldValue(md, label);
    if (found === null) problems.push(`record.md: "${label}:" missing`);
    else if (found !== value) problems.push(`record.md: "${label}: ${found}", the rounds give "${value}"`);
  };
  expectLine('First-round errors (rule IDs)', listOrNone(rounds[0]?.counts.errorRuleIds ?? []));
  expectLine('First valid round', String(verdict.firstValidRound ?? 'none'));
  expectLine('Paste-backs', String(verdict.pasteBacks ?? 'none'));
  expectLine('Meets the bar (at most five paste-backs)', verdict.meetsBar ? 'yes' : 'no');
  expectLine('Polish rounds', listOrNone(verdict.polishRounds.map(String)));
  for (const r of rounds) if (!md.split(/\r?\n/).some((l) => l.startsWith(`| ${r.round} |`))) problems.push(`record.md: no counts row for round ${r.round}`);

  const field = (label, test, rule) => {
    const value = fieldValue(md, label);
    if (value === null) problems.push(`record.md: "${label}:" missing`);
    else if (!test(value)) problems.push(`record.md: "${label}: ${value}" ${rule}`);
    return value;
  };
  const filled = (v) => v !== '';
  field(FIELD_MODEL, filled, 'is empty');
  field(FIELD_PACK_SUPPLY, filled, 'is empty');
  field(FIELD_MANUAL_SUPPLY, (v) => v === 'whole', 'must read whole');
  field(FIELD_TOKENS, (v) => /^[1-9][0-9]*$/.test(v), 'is not a positive integer');
  field(FIELD_TOKEN_SOURCE, filled, 'is empty');
  field(FIELD_REMINDERS, (v) => /^(?:0|[1-9][0-9]*)$/.test(v), 'is not a non-negative integer');
  for (const r of rounds) field(ROUND_ATTESTATION(r.round), (v) => v === 'yes', 'must read yes');
  field(FIELD_R19, (v) => /^(?:yes|no)\b/.test(v), 'must begin with yes or no');
  const milestone = (v) => (/^not met\b/i.test(v) ? 'not met' : /^met\b/i.test(v) ? 'met' : null);
  const m3 = field(FIELD_M3, (v) => milestone(v) !== null, 'must begin with met or not met');
  const m4 = field(FIELD_M4, (v) => milestone(v) !== null, 'must begin with met or not met');
  out.milestone3 = (m3 !== null && milestone(m3)) || 'not met';
  out.milestone4 = (m4 !== null && milestone(m4)) || 'not met';

  const lessons = sectionLines(md, 'Lessons');
  const items = (lessons ?? []).filter((l) => l.startsWith('- '));
  if (lessons === null) problems.push('record.md: "## Lessons" missing');
  else if (items.length === 0) problems.push('record.md: no lesson line (write "- none" when there is none)');
  else if (!(items.length === 1 && items[0].trim() === '- none')) {
    for (const item of items) {
      const m = /^- Lesson: (.+?) \| Resolution: (.+)$/.exec(item.trim());
      if (!m || m[1].trim() === '') {
        problems.push(`record.md: lesson line "${item}" is not "- Lesson: <text> | Resolution: ..."`);
        continue;
      }
      const resolution = m[2].trim();
      if (/^no change: \S/.test(resolution)) continue;
      const [commit, ...paths] = resolution.split(/\s+/);
      if (!/^[0-9a-f]{7,40}$/.test(commit) || paths.length === 0) {
        problems.push(`record.md: resolution "${resolution}" is neither "<commit> <path> ..." nor "no change: <reason>"`);
      } else if (!commitHas(commit)) {
        problems.push(`record.md: resolution commit ${commit} does not resolve`);
      } else {
        for (const p of paths) if (!commitHas(commit, p)) problems.push(`record.md: commit ${commit} holds no ${p}`);
      }
    }
  }
  return out;
}

/** The newest attempt directory (by date, then attempt number), or null. */
function newestAttempt() {
  const dir = abs(TRIALS_DIR);
  if (!fs.existsSync(dir)) return null;
  const attempts = fs.readdirSync(dir).map((name) => ({ name, m: ATTEMPT_RE.exec(name) })).filter((a) => a.m)
    .sort((a, b) => (a.m[1] < b.m[1] ? -1 : a.m[1] > b.m[1] ? 1 : Number(a.m[2]) - Number(b.m[2])));
  return attempts.length > 0 ? path.join(dir, attempts[attempts.length - 1].name) : null;
}

function checkCommand(recordArg) {
  const recordDir = recordArg === undefined ? newestAttempt() : path.resolve(recordArg);
  if (recordDir === null || !fs.existsSync(recordDir)) {
    console.log(`lane-t8-trial: refused: no trial record${recordArg === undefined ? ` under ${TRIALS_DIR}` : ` at ${recordArg}`}`);
    return 2;
  }
  const result = checkRecord(recordDir);
  for (const p of result.problems) console.log(`FAIL ${p}`);
  const complete = result.problems.length === 0;
  console.log(`record: ${path.relative(REPO_ROOT, recordDir).split(path.sep).join('/')}`);
  console.log(`record complete: ${complete ? 'yes' : 'no'}`);
  console.log(`meets the bar: ${result.meetsBar ? 'yes' : 'no'} (${result.pasteBacks === null ? 'no valid round' : `${result.pasteBacks} paste-backs`})`);
  console.log(`milestone 3: ${result.milestone3}`);
  console.log(`milestone 4: ${result.milestone4}`);
  return complete && result.meetsBar && result.milestone3 === 'met' && result.milestone4 === 'met' ? 0 : 1;
}

// ---- the open trial and start --------------------------------------------------------------------------------------

/** The one record with a .trial-project, its laneTmp, project and child environment; throws otherwise. */
function openTrial() {
  const dir = abs(TRIALS_DIR);
  const open = fs.existsSync(dir)
    ? fs.readdirSync(dir).filter((n) => ATTEMPT_RE.test(n) && fs.existsSync(path.join(dir, n, TRIAL_PROJECT)))
    : [];
  if (open.length !== 1) throw new Error(`${open.length} open trials under ${TRIALS_DIR} (start one, or finish the others)`);
  const recordDir = path.join(dir, open[0]);
  const laneTmp = laneTmpOf(recordDir);
  return { recordDir, projectDir: path.join(laneTmp, 'project'), env: envWith(process.env, { TEMP: laneTmp, TMP: laneTmp }) };
}

function runNodeScript(script, args, env = process.env) {
  return spawnSync(process.execPath, [abs(script), ...args], {
    cwd: REPO_ROOT, env, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20, timeout: 3_600_000,
  });
}

/** `git remote get-url origin` as <owner>/<name>, or null. */
function originRepo() {
  const r = spawnSync('git', ['remote', 'get-url', 'origin'], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  if (r.error || r.status !== 0) return null;
  const m = /[/:]([^/:\s]+)\/([^/\s]+?)(?:\.git)?\/?$/.exec(r.stdout.trim());
  return m ? `${m[1]}/${m[2]}` : null;
}

function localDate() {
  const d = new Date();
  const two = (n) => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${two(d.getMonth() + 1)}-${two(d.getDate())}`;
}

function nextAttempt() {
  const dir = abs(TRIALS_DIR);
  const numbers = fs.existsSync(dir) ? fs.readdirSync(dir).map((n) => ATTEMPT_RE.exec(n)).filter(Boolean).map((m) => Number(m[2])) : [];
  return numbers.length > 0 ? Math.max(...numbers) + 1 : 1;
}

async function startCommand() {
  const refuse = (why) => {
    console.log(`lane-t8-trial: refused: ${why}`);
    return 2;
  };
  // Preconditions, in PD11's order; nothing is written before all hold.
  let busy;
  try {
    busy = busyMachine();
  } catch (err) {
    return refuse(err.message);
  }
  if (busy !== null) return refuse(`the machine is busy: ${busy}`);
  if (runNodeScript(U6_SCRIPT, ['--check']).status !== 0) return refuse(`run lane U6 first (${U6_SCRIPT} --check fails)`);
  if (runNodeScript(P8_SCRIPT, ['--check']).status !== 0) return refuse(`run lane P8 first (${P8_SCRIPT} --check fails)`);
  if (runNodeScript(U8_SCRIPT, ['--check']).status !== 0) return refuse(`run lane U8 first (${U8_SCRIPT} --check fails)`);
  for (const f of [MODULE, HOST_EXE]) if (!fs.existsSync(abs(f))) return refuse(`${f} missing (run lane P8 first)`);
  try {
    requireTool('pandoc', ['pandoc', '--version'], 'pandoc ');
  } catch (err) {
    return refuse(err.message);
  }
  const repo = originRepo();
  if (repo === null) return refuse('git remote get-url origin gives no <owner>/<name>');
  const name = `${localDate()}-profundum-phase8-${nextAttempt()}`;
  const recordDir = abs(`${TRIALS_DIR}/${name}`);
  if (fs.existsSync(recordDir)) return refuse(`${TRIALS_DIR}/${name} exists`);

  const laneTmp = fs.mkdtempSync(path.join(os.tmpdir(), LANE_TMP_PREFIX));
  const env = envWith(process.env, { TEMP: laneTmp, TMP: laneTmp });
  const project = path.join(laneTmp, 'project');
  fs.mkdirSync(recordDir, { recursive: true });
  fs.writeFileSync(path.join(recordDir, TRIAL_PROJECT), laneTmp);
  const abandon = (code, why) => {
    console.log(`lane-t8-trial: ${code === 2 ? 'refused' : 'FAIL'}: ${why}`);
    fs.rmSync(recordDir, { recursive: true, force: true });
    fs.rmSync(laneTmp, { recursive: true, force: true });
    return code;
  };
  const cli = (args) => {
    const r = runNodeScript(CLI, args, env);
    if (r.error || r.status !== 0) throw new Error(`krate-demo ${args[0]} exited ${String(r.status)}: ${(r.stderr ?? '').trim()}`);
    return r.stdout;
  };
  try {
    cli(['init', project, '--module', abs(MODULE)]);
    cli(['metadata', project, '--host', abs(HOST_EXE), '--sidecar', abs(SIDECAR)]);
    fs.copyFileSync(path.join(project, 'metadata', 'plugin-metadata.json'), path.join(recordDir, 'plugin-metadata.json'));
    fs.copyFileSync(path.join(project, 'metadata', 'plugin-build.json'), path.join(recordDir, 'plugin-build.json'));
    const listingText = cli(['export-pack', project, '--out', recordDir]);
    fs.writeFileSync(path.join(recordDir, 'pack-listing.txt'), listingText);
  } catch (err) {
    return abandon(1, err.message);
  }
  // The pack must be the one lane P8 checked (SC-014).
  let p8;
  try {
    p8 = readJson(abs(P8_RESULT));
  } catch (err) {
    return abandon(1, `${P8_RESULT} unreadable: ${err.message}`);
  }
  const packFiles = p8.packFiles ?? {};
  const actual = {};
  const walk = (dir, prefix) => {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const rel = prefix === '' ? e.name : `${prefix}/${e.name}`;
      if (e.isDirectory()) walk(path.join(dir, e.name), rel);
      else actual[rel] = sha256(fs.readFileSync(path.join(dir, e.name)));
    }
  };
  walk(path.join(recordDir, PACK_DIR), '');
  const keys = new Set([...Object.keys(packFiles), ...Object.keys(actual)]);
  for (const k of keys) if (packFiles[k] !== actual[k]) return abandon(1, `the pack differs from lane P8's (${k}): run lane P8 again`);
  // The manual: the generated page, whole (FR-050, Q8; tools/gen-site.js usage, REPO=<owner/name>).
  const site = runNodeScript('tools/gen-site.js', ['--out', path.join(laneTmp, 'site')], envWith(env, { REPO: repo }));
  if (site.error || site.status !== 0) return abandon(2, `tools/gen-site.js exited ${String(site.status)}: ${(site.stderr ?? '').trim()}`);
  try {
    supplyManual(path.join(laneTmp, 'site'), recordDir);
  } catch (err) {
    return abandon(2, err.message);
  }
  fs.writeFileSync(path.join(recordDir, 'request.md'), REQUEST_TEMPLATE);
  const trial = readJson(path.join(recordDir, 'trial.json'));
  const m = ATTEMPT_RE.exec(name);
  writeJsonFile(path.join(recordDir, 'trial.json'), {
    attempt: Number(m[2]),
    date: m[1],
    plugin: PLUGIN,
    packListingSha256: sha256(fs.readFileSync(path.join(recordDir, 'pack-listing.txt'))),
    manualSha256: trial.manualSha256,
    rounds: [],
  });
  const rel = path.relative(REPO_ROOT, recordDir).split(path.sep).join('/');
  process.stdout.write(fs.readFileSync(path.join(recordDir, 'pack-listing.txt'), 'utf8'));
  console.log(`lane-t8-trial: trial ${rel} started`);
  console.log(`  1. fill the field values of ${rel}/request.md (the text after each ": "; Approximate duration is required)`);
  console.log(`  2. give the LLM of your choice ${rel}/${PACK_DIR}/, the whole ${rel}/manual.html in one piece, and request.md`);
  console.log('  3. save each whole reply unchanged and run: lane-t8-trial.mjs round <replyFile> [--with-sentence]');
  return 0;
}

// ---- --self-test -----------------------------------------------------------------------------------------------------

async function selfTest() {
  const { buildFixtureProject } = await import('../../../apps/krate-demo/tests/helpers/fixture-project.ts');
  const { buildCatalog, serializeCatalog } = await import('../../../apps/krate-demo/src/authoring/catalog.ts');
  const { authoringView } = await import('../../../apps/krate-demo/src/metadata/views.ts');
  const { tables } = await import('../../../apps/krate-demo/src/validator/tables.ts');

  const PROFUNDUM_DIR = abs('apps/krate-demo/tests/fixtures/demo-files/profundum');
  const profSnapshotBytes = fs.readFileSync(path.join(PROFUNDUM_DIR, 'plugin-metadata.json'));
  const profSnapshot = readSnapshot(path.join(PROFUNDUM_DIR, 'plugin-metadata.json'));
  const profDemo = fs.readFileSync(path.join(PROFUNDUM_DIR, 'demo.json'));

  const results = [];
  const check = (name, ok, detail = '') => {
    results.push({ name, ok: Boolean(ok) });
    if (!ok) console.log(`FAIL ${name}${detail === '' ? '' : `: ${detail}`}`);
  };
  const hasProblem = (problems, re) => problems.some((p) => re.test(p));

  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-t8-selftest-'));
  try {
    const catalogFor = (snapshot, snapshotSha256) => buildCatalog({
      view: authoringView(snapshot), tables: tables(snapshot), snapshotSha256,
      pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
      krateDemoVersion: '0.1.0', formatVersion: 1,
    });
    const profCatalog = catalogFor(profSnapshot, sha256(profSnapshotBytes));
    const request = (values) => REQUEST_TEMPLATE.split('\n').map((line) => {
      const m = /^([^:]+):$/.exec(line);
      return m && values[m[1]] !== undefined ? `${line} ${values[m[1]]}` : line;
    }).join('\n');
    // SC-026's accept case, as the spec words it.
    const PHRASE = 'deep sub bass with a sharp attack';
    const filledRequest = request({ 'Approximate duration': PHRASE, Audience: PHRASE, Tone: PHRASE, Depth: PHRASE, 'Musical style': PHRASE });
    // The request of the planted records, whose content no record check is about.
    const plantedRequest = request({ 'Approximate duration': 'about 60 seconds', Audience: 'producers', Tone: 'calm', Depth: 'overview', 'Musical style': 'slow low notes' });

    /** A planted record: snapshot, build, pack, listing, manual (through supplyManual), request and trial.json. */
    const plantRecord = (dir, { snapshotBytes, buildBytes }) => {
      fs.mkdirSync(path.join(dir, PACK_DIR), { recursive: true });
      fs.writeFileSync(path.join(dir, 'plugin-metadata.json'), snapshotBytes);
      fs.writeFileSync(path.join(dir, 'plugin-build.json'), buildBytes);
      const snapshot = readSnapshot(path.join(dir, 'plugin-metadata.json'));
      const catalogBytes = Buffer.from(serializeCatalog(catalogFor(snapshot, sha256(snapshotBytes))), 'utf8');
      fs.writeFileSync(path.join(dir, PACK_DIR, 'catalog.json'), catalogBytes);
      const listingText = [`pack ${PACK_DIR}`,
        `file catalog.json bytes=${catalogBytes.length} characters=${[...catalogBytes.toString('utf8')].length} sha256=${sha256(catalogBytes)}`,
        `total files=1 bytes=${catalogBytes.length} characters=${[...catalogBytes.toString('utf8')].length}`,
        `snapshot sha256=${sha256(snapshotBytes)}`, `plugin ${PLUGIN} ${snapshot.plugin.version}`, ''].join('\n');
      fs.writeFileSync(path.join(dir, 'pack-listing.txt'), listingText);
      const site = path.join(dir, '..', `${path.basename(dir)}-site`);
      fs.mkdirSync(path.join(site, PLUGIN), { recursive: true });
      fs.writeFileSync(path.join(site, PLUGIN, 'manual.html'), '<!DOCTYPE html>\n<h2 id="the-mass">The Mass</h2>\n');
      const manualSha256 = supplyManual(site, dir);
      fs.writeFileSync(path.join(dir, 'request.md'), plantedRequest);
      writeJsonFile(path.join(dir, 'trial.json'), {
        attempt: 1, date: '2026-12-18', plugin: PLUGIN, packListingSha256: sha256(Buffer.from(listingText, 'utf8')),
        manualSha256, rounds: [],
      });
    };
    const fillRecord = (dir, overrides = {}, lessons = ['- none']) => {
      const text = fs.readFileSync(path.join(dir, 'record.md'), 'utf8');
      const values = {
        [FIELD_MODEL]: 'Example model 1', [FIELD_PACK_SUPPLY]: 'the pack directory, attached as files',
        [FIELD_MANUAL_SUPPLY]: 'whole', [FIELD_TOKENS]: '61234', [FIELD_TOKEN_SOURCE]: 'the interface token counter',
        [FIELD_REMINDERS]: '0', [FIELD_R19]: 'yes', [FIELD_M3]: 'met: it described the plugin from the pack',
        [FIELD_M4]: 'met: a valid short demo', ...overrides,
      };
      const lines = text.split('\n').flatMap((line) => {
        const m = /^(.+): $/.exec(line);
        if (!m) return [line];
        const label = m[1];
        const value = /^Round \d+ file is the LLM's output, unedited$/.test(label) ? (overrides[label] ?? 'yes') : values[label];
        if (value === null) return [];
        return [value === undefined ? line : `${label}: ${value}`];
      });
      fs.writeFileSync(path.join(dir, 'record.md'), `${lines.join('\n').replace(/\n+$/, '\n')}${lessons.join('\n')}\n`);
    };
    const reply = (demoBytes, prose = 'Here is the file.') => Buffer.concat([
      Buffer.from(`${prose}\n\n\`\`\`json\n`, 'utf8'), Buffer.from(demoBytes), Buffer.from('```\n\nThat is all.\n', 'utf8')]);
    const writeReply = (name, bytes) => {
      const file = path.join(root, 'replies', name);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, bytes);
      return file;
    };
    const mutate = (file, fn) => {
      const before = fs.readFileSync(file);
      fs.writeFileSync(file, fn(Buffer.from(before)));
      return () => fs.writeFileSync(file, before);
    };
    const flipLastByte = (b) => {
      const c = Buffer.from(b);
      c[c.length - 2] = c[c.length - 2] === 0x20 ? 0x09 : 0x20;
      return c;
    };
    const noLessonCommits = () => false;

    // ---- extraction (FR-056) ----
    const ex = (text) => extractJsonBlock(Buffer.from(text, 'utf8'));
    {
      const one = ex('prose\n```json\n{"a":1}\n```\nmore\n');
      check('extract: one block gives the bytes between the fences', one.ok && Buffer.from(one.bytes).toString('utf8') === '{"a":1}\n');
      const crlf = ex('p\r\n``` JSON  extra\r\n{ }\r\n  ```  \r\n');
      check('extract: CRLF, info "JSON extra", indented closer', crlf.ok && Buffer.from(crlf.bytes).toString('utf8') === '{ }\r\n');
      const tilde = ex('~~~~json\n```\n[1]\n~~~~\n');
      check('extract: a tilde fence closes only on tildes', tilde.ok && Buffer.from(tilde.bytes).toString('utf8') === '```\n[1]\n');
      check('extract: zero blocks', !ex('no fence here\n```js\nx\n```\n').ok && ex('none\n').count === 0);
      check('extract: two blocks', ex('```json\n1\n```\n```json\n2\n```\n').count === 2);
      check('extract: an unclosed opening is not a block', ex('```json\n{}\n').count === 0);
      check('extract: four leading spaces are no fence', ex('    ```json\n{}\n    ```\n').count === 0);
      check('extract: "jsonc" is not json', ex('```jsonc\n{}\n```\n').count === 0);
    }

    // ---- SC-024: rounds over a planted project ----
    {
      const fix = await buildFixtureProject(path.join(root, 'fixture'), {
        snapshot: (s) => ({ ...profSnapshot, build: { ...s.build, pluginVersion: profSnapshot.build.pluginVersion } }),
        record: 'none',
      });
      // plugin-build.json names the snapshot's plugin version, as a real `metadata` run writes it (the Profundum
      // demo file's pluginVersion is 1.1.3.1; the fixture default 1.0.0 would refuse it as newer than the build).
      const build = { schemaVersion: 1, ...fix.snapshot().build };
      fix.writeArtifact('plugin-build', undefined, `${JSON.stringify(build, null, 2)}\n`);
      await fix.record('demo-file');
      await fix.record('plugin-build');
      await fix.record('plugin-metadata');
      const rec = path.join(root, 'record-sc024');
      plantRecord(rec, { snapshotBytes: fs.readFileSync(fix.absPathOf('plugin-metadata')), buildBytes: fs.readFileSync(fix.absPathOf('plugin-build')) });
      const opts = { withSentence: false, projectDir: fix.dir, env: fix.env };
      const listRounds = () => (fs.existsSync(path.join(rec, 'rounds')) ? fs.readdirSync(path.join(rec, 'rounds')).sort() : []);

      const zero = await runRound(rec, writeReply('zero.txt', 'I could not write the file.\n'), opts);
      check('SC-024 zero blocks: exit 2 naming the count', zero.code === 2 && /holds 0 fenced json blocks/.test(zero.lines[0]), zero.lines.join(' | '));
      check('SC-024 zero blocks: nothing stored', listRounds().length === 0);
      const two = await runRound(rec, writeReply('two.txt', '```json\n{}\n```\nand\n```json\n{}\n```\n'), opts);
      check('SC-024 two blocks: exit 2 naming the count', two.code === 2 && /holds 2 fenced json blocks/.test(two.lines[0]), two.lines.join(' | '));
      check('SC-024 two blocks: nothing stored, round 1 not consumed', listRounds().length === 0 && /round 1 not consumed/.test(two.lines[0]));

      const notJson = await runRound(rec, writeReply('not-json.txt', 'Here:\n```json\nnot json\n```\n'), { ...opts, withSentence: true });
      const r1 = path.join(rec, 'rounds', '1');
      const r1Report = notJson.code === 0 ? readJson(path.join(r1, 'validation-report.json')) : null;
      check('SC-024 not json: stored as round 1', notJson.code === 0 && notJson.round?.round === 1, notJson.lines.join(' | '));
      check('SC-024 not json: validated to not_json, counted', r1Report !== null && r1Report.findings.some((f) => f.ruleId === 'not_json')
        && notJson.round.errors === 1 && notJson.round.errorRuleIds.join() === 'not_json');
      check('SC-024 not json: message.txt is report.txt and the sentence', notJson.code === 0 && sameBytes(
        fs.readFileSync(path.join(r1, 'message.txt')), messageBytes(fs.readFileSync(path.join(r1, 'report.txt')), true)));

      const zeroAgain = await runRound(rec, writeReply('zero2.txt', 'Sorry.\n'), opts);
      check('SC-024 a refusal after round 1 consumes no round number', zeroAgain.code === 2 && /round 2 not consumed/.test(zeroAgain.lines[0])
        && listRounds().join() === '1');

      const validReply = reply(profDemo, 'Here is the demo file for the plugin.');
      const valid = await runRound(rec, writeReply('valid.txt', validReply), opts);
      const r2 = path.join(rec, 'rounds', '2');
      check('SC-024 valid reply stored as round 2 with 0 errors', valid.code === 0 && valid.round?.round === 2 && valid.round.errors === 0, valid.lines.join(' | '));
      if (valid.code === 0) {
        check('SC-024 demo.json equals the bytes between the fences (SHA-256)', sha256(fs.readFileSync(path.join(r2, 'demo.json'))) === sha256(profDemo));
        check('SC-024 reply.txt equals the whole reply', sameBytes(fs.readFileSync(path.join(r2, 'reply.txt')), validReply));
        const inputs = await loadValidationInputs(fix.dir, { cwd: fix.dir, env: fix.env, stdout: () => {}, stderr: () => {} });
        const { report } = validateDemo(new Uint8Array(profDemo), inputs.context);
        check('SC-024 report.txt equals renderReportText of the in-process report',
          sameBytes(fs.readFileSync(path.join(r2, 'report.txt')), Buffer.from(renderReportText(report), 'utf8')));
        check('SC-024 the valid round has no message.txt and no polish marker',
          !fs.existsSync(path.join(r2, 'message.txt')) && valid.round.polish === false);
      }

      // finish: record.md written, laneTmp and .trial-project removed.
      const laneTmp = fs.mkdtempSync(path.join(os.tmpdir(), LANE_TMP_PREFIX));
      fs.writeFileSync(path.join(rec, TRIAL_PROJECT), laneTmp);
      const finished = finishTrial(rec);
      check('finish writes record.md and removes laneTmp and .trial-project', finished.code === 0 && fs.existsSync(path.join(rec, 'record.md'))
        && !fs.existsSync(laneTmp) && !fs.existsSync(path.join(rec, TRIAL_PROJECT)), finished.lines.join(' | '));
      const recordText = fs.readFileSync(path.join(rec, 'record.md'), 'utf8');
      check('finish lists "Format reminders sent: " among the empty user fields', recordText.split('\n').includes(`${FIELD_REMINDERS}: `));
      check('finish refuses a second time', finishTrial(rec).code === 2);
      const unfilled = fs.readFileSync(path.join(rec, 'record.md'));
      fillRecord(rec);
      const base = checkRecord(rec, { commitHas: noLessonCommits });
      check('SC-024 the complete record passes --check', base.problems.length === 0 && base.meetsBar && base.pasteBacks === 1
        && base.milestone3 === 'met' && base.milestone4 === 'met', base.problems.join(' | '));

      let restore = mutate(path.join(r2, 'demo.json'), flipLastByte);
      check('SC-024 --check fails a demo.json edited by one byte', hasProblem(checkRecord(rec, { commitHas: noLessonCommits }).problems, /round 2: demo\.json/));
      restore();
      restore = mutate(path.join(r2, 'reply.txt'), flipLastByte);
      check('SC-024 --check fails a reply.txt edited by one byte', hasProblem(checkRecord(rec, { commitHas: noLessonCommits }).problems, /round 2: reply\.txt SHA-256/));
      restore();

      // FR-056a: the reminder field.
      const recordMd = path.join(rec, 'record.md');
      const filled = fs.readFileSync(recordMd);
      const withReminders = (value) => {
        fs.writeFileSync(recordMd, filled.toString('utf8').replace(/^Format reminders sent: .*$/m, value === null ? '' : `Format reminders sent: ${value}`));
        const r = checkRecord(rec, { commitHas: noLessonCommits });
        fs.writeFileSync(recordMd, filled);
        return r.problems;
      };
      check('SC-024 --check fails a record.md without "Format reminders sent:"', hasProblem(withReminders(null), /"Format reminders sent:" missing/));
      check('SC-024 --check fails "Format reminders sent: two"', hasProblem(withReminders('two'), /Format reminders sent: two" is not a non-negative integer/));
      check('SC-024 --check fails "Format reminders sent: -1"', hasProblem(withReminders('-1'), /Format reminders sent: -1" is not a non-negative integer/));
      check('SC-024 --check passes "Format reminders sent: 0"', withReminders('0').length === 0);
      check('SC-024 --check passes "Format reminders sent: 2"', withReminders('2').length === 0);

      // DS8's message rule and the user fields.
      restore = mutate(path.join(r1, 'message.txt'), (b) => Buffer.concat([b, Buffer.from('Use preset.sub.heavy_mass.\n')]));
      check('DS8 --check fails a message.txt with added text', hasProblem(checkRecord(rec, { commitHas: noLessonCommits }).problems, /round 1: message\.txt is not report\.txt/));
      restore();
      fs.writeFileSync(recordMd, unfilled);
      fillRecord(rec, { [FIELD_TOKENS]: 'not reported' });
      check('DS7 --check fails a token figure "not reported"', hasProblem(checkRecord(rec, { commitHas: noLessonCommits }).problems, /Pack size in tokens: not reported/));
      fs.writeFileSync(recordMd, unfilled);
      fillRecord(rec, { [ROUND_ATTESTATION(2)]: 'no' });
      check('DS8 --check fails an attestation that is not yes', hasProblem(checkRecord(rec, { commitHas: noLessonCommits }).problems, /Round 2 file is the LLM's output, unedited: no/));
      fs.writeFileSync(recordMd, filled);
      fs.writeFileSync(recordMd, filled.toString('utf8').replace(/^- none$/m, '- Lesson: the hints were thin | Resolution: abc1234 apps/krate-demo/authoring/AUTHORING.md'));
      check('SC-018 --check fails a lesson whose commit does not resolve', hasProblem(checkRecord(rec, { commitHas: noLessonCommits }).problems, /commit abc1234 does not resolve/));
      check('SC-018 --check passes a lesson whose commit holds its path', checkRecord(rec, { commitHas: () => true }).problems.length === 0);
      fs.writeFileSync(recordMd, filled);
    }

    // ---- SC-025 polish rounds, SC-029 manual: planted trials over the Profundum snapshot copy ----
    const profBuildBytes = Buffer.from(`${JSON.stringify({ schemaVersion: 1, ...profSnapshot.build }, null, 2)}\n`, 'utf8');
    const profContext = {
      snapshot: profSnapshot, snapshotSha256: sha256(profSnapshotBytes),
      pluginBuild: { pluginVersion: profSnapshot.build.pluginVersion, bundleSha256: profSnapshot.build.bundleSha256 },
      runConfiguration: DEFAULT_RUN_CONFIGURATION,
    };
    const profDoc = JSON.parse(profDemo.toString('utf8'));
    const demoText = (doc) => Buffer.from(`${JSON.stringify(doc, null, 2)}\n`, 'utf8');
    const invented = structuredClone(profDoc);
    invented.segments[0].actions = invented.segments[0].actions.map((a) => (a.type === 'set_parameter' ? { ...a, parameterId: 'macro.invented_knob' } : a));
    const inventedBytes = demoText(invented);
    const olderVersion = demoText({ ...profDoc, pluginVersion: '1.1.3.0' });
    /** Plants round k from demo bytes through storeRound (the code runRound stores with), then continue when asked. */
    const plantRound = (dir, k, demoBytes, { continueAfter = false, withSentence = false } = {}) => {
      const { report } = validateDemo(new Uint8Array(demoBytes), profContext);
      storeRound(dir, k, { reply: reply(demoBytes), demo: demoBytes, report, reportText: Buffer.from(renderReportText(report), 'utf8'), withSentence });
      if (continueAfter) continueTrial(dir, { withSentence });
    };
    const plantTrial = (name, rounds) => {
      const dir = path.join(root, name);
      plantRecord(dir, { snapshotBytes: profSnapshotBytes, buildBytes: profBuildBytes });
      rounds.forEach((r, i) => plantRound(dir, i + 1, r.demo, r));
      fs.writeFileSync(path.join(dir, 'record.md'), recordMarkdown(dir));
      fillRecord(dir);
      return dir;
    };
    {
      const inventedReport = validateDemo(new Uint8Array(inventedBytes), profContext).report;
      const counts = roundCounts(inventedReport);
      check('DS8 an invented parameter ID is counted as an invented ID', counts.errors > 0 && counts.inventedIds > 0, JSON.stringify(counts));

      const dir = plantTrial('record-sc025', [
        { demo: inventedBytes }, { demo: profDemo, continueAfter: true }, { demo: inventedBytes, withSentence: true }]);
      const rounds = [1, 2, 3].map((k) => readJson(path.join(roundDir(dir, k), 'round.json')));
      const verdict = countTrial(rounds.map((r) => ({ round: r.round, errors: r.errors })));
      check('SC-025 round 2 first valid: meetsBar with 1 paste-back', verdict.meetsBar && verdict.pasteBacks === 1 && verdict.firstValidRound === 2);
      check('SC-025 round 3 is marked polish and counted nowhere', rounds[2].polish === true && verdict.polishRounds.join() === '3'
        && rounds[0].polish === false && rounds[1].polish === false);
      const base = checkRecord(dir, { commitHas: noLessonCommits });
      check('SC-025 the planted trial passes --check', base.problems.length === 0 && base.meetsBar && base.pasteBacks === 1, base.problems.join(' | '));
      const r3 = path.join(roundDir(dir, 3), 'round.json');
      let restore = mutate(r3, (b) => Buffer.from(b.toString('utf8').replace('"polish": true', '"polish": false')));
      check('SC-025 --check fails when round 3 lacks the marker', hasProblem(checkRecord(dir, { commitHas: noLessonCommits }).problems, /round 3: a polish round without the polish marker/));
      restore();
      restore = mutate(path.join(roundDir(dir, 2), 'round.json'), (b) => Buffer.from(b.toString('utf8').replace('"polish": false', '"polish": true')));
      check('SC-025 --check fails when round 2 has the marker', hasProblem(checkRecord(dir, { commitHas: noLessonCommits }).problems, /round 2: the polish marker on a counted round/));
      restore();
      restore = mutate(path.join(dir, 'record.md'), (b) => Buffer.from(b.toString('utf8').replace(/^Polish rounds: .*\n/m, '')));
      check('SC-025 --check fails when record.md omits the polish list', hasProblem(checkRecord(dir, { commitHas: noLessonCommits }).problems, /"Polish rounds:" missing/));
      restore();

      const warn = plantTrial('record-sc025-warnings', [{ demo: olderVersion }]);
      const warnRound = readJson(path.join(roundDir(warn, 1), 'round.json'));
      const warnCheck = checkRecord(warn, { commitHas: noLessonCommits });
      check('SC-025 a first valid round with only warnings and review items meets the bar there',
        warnRound.errors === 0 && warnRound.warnings > 0 && warnRound.reviewItems > 0 && warnCheck.problems.length === 0
        && warnCheck.meetsBar && warnCheck.pasteBacks === 0, `${JSON.stringify(warnRound)} ${warnCheck.problems.join(' | ')}`);

      // SC-029: the manual.
      const site = path.join(root, 'site');
      fs.mkdirSync(path.join(site, PLUGIN), { recursive: true });
      const page = Buffer.from('<!DOCTYPE html>\n<h2 id="mass">Mass</h2>\r\n', 'utf8');
      fs.writeFileSync(path.join(site, PLUGIN, 'manual.html'), page);
      const target = path.join(root, 'supply');
      fs.mkdirSync(target);
      const hash = supplyManual(site, target);
      check('SC-029 start\'s supplyManual copies manual.html byte for byte', sameBytes(fs.readFileSync(path.join(target, 'manual.html')), page));
      check('SC-029 supplyManual writes the copy\'s SHA-256 into trial.json', hash === sha256(page) && readJson(path.join(target, 'trial.json')).manualSha256 === sha256(page));
      let threw = false;
      try {
        supplyManual(path.join(root, 'no-site'), target);
      } catch {
        threw = true;
      }
      check('SC-029 supplyManual throws on a missing manual.html', threw);
      const manual = path.join(warn, 'manual.html');
      const manualBytes = fs.readFileSync(manual);
      fs.renameSync(manual, path.join(warn, 'manual.md'));
      check('SC-029 --check fails a manual that is not manual.html', hasProblem(checkRecord(warn, { commitHas: noLessonCommits }).problems, /the manual supplied is manual\.md/));
      fs.rmSync(path.join(warn, 'manual.md'));
      check('SC-029 --check fails a record with no copy', hasProblem(checkRecord(warn, { commitHas: noLessonCommits }).problems, /manual\.html missing/));
      fs.writeFileSync(manual, Buffer.concat([manualBytes, Buffer.from(' ')]));
      check('SC-029 --check fails a recorded SHA-256 that differs from the copy\'s', hasProblem(checkRecord(warn, { commitHas: noLessonCommits }).problems, /manual\.html SHA-256 differs/));
      fs.writeFileSync(manual, manualBytes);
      restore = mutate(path.join(warn, 'record.md'), (b) => Buffer.from(b.toString('utf8').replace(/^How the manual was supplied: .*$/m, 'How the manual was supplied: in sections')));
      check('SC-029 --check fails a supply field that is not whole', hasProblem(checkRecord(warn, { commitHas: noLessonCommits }).problems, /How the manual was supplied: in sections" must read whole/));
      restore();
      check('SC-029 the restored record passes again', checkRecord(warn, { commitHas: noLessonCommits }).problems.length === 0);
    }

    // ---- SC-026: the request check over the Profundum catalog ----
    {
      const twoWord = profCatalog.parameters.map((p) => p.name).find((n) => n.trim().split(/\s+/).length >= 2);
      const problemsOf = (values) => requestProblems(request({ 'Approximate duration': 'about 60 seconds', ...values }), profCatalog);
      const accepted = requestProblems(filledRequest, profCatalog);
      check('SC-026 accepts "deep sub bass with a sharp attack" (a single-word name in ordinary wording)', accepted.length === 0, accepted.join(' | '));
      check('SC-026 rejects a dotted catalog ID', problemsOf({ Audience: 'fans of global.output_gain' }).length > 0);
      check('SC-026 rejects a dotted catalog ID in upper case', problemsOf({ Tone: 'GLOBAL.OUTPUT_GAIN all the way' }).length > 0);
      check('SC-026 rejects a dotted catalog ID inside a longer word', problemsOf({ Depth: 'xglobal.output_gainy' }).length > 0);
      check(`SC-026 rejects the multi-word name "${twoWord}" in another letter case`, problemsOf({ 'Musical style': `a slow ${twoWord.toUpperCase()} ride` }).length > 0);
      const glued = `super${twoWord.split(/\s+/)[0].toLowerCase()} ${twoWord.split(/\s+/).slice(1).join(' ').toLowerCase()}ful`;
      check(`SC-026 accepts "${twoWord}" only as part of a longer word ("${glued}")`, problemsOf({ 'Musical style': glued }).length === 0,
        problemsOf({ 'Musical style': glued }).join(' | '));
      check('SC-026 rejects a changed fixed text', requestProblems(filledRequest.replace('# Request', '# Requests'), profCatalog).length > 0
        && requestProblems(filledRequest.replace('Video type: short_feature_walkthrough', 'Video type: tutorial'), profCatalog).length > 0);
      check('SC-026 rejects an added field', requestProblems(filledRequest.replace('Musical style:', 'Key: C minor\nMusical style:'), profCatalog).length > 0);
      check('FR-050 rejects an empty Approximate duration', requestProblems(request({}), profCatalog).length > 0);
    }

    // ---- SC-027: counting ----
    {
      const list = (n, firstValid) => Array.from({ length: n }, (_, i) => ({ round: i + 1, errors: firstValid !== null && i + 1 >= firstValid ? 0 : 3 }));
      const c1 = countTrial(list(1, 1));
      check('SC-027 valid in round 1: 0 paste-backs, meetsBar', c1.firstValidRound === 1 && c1.pasteBacks === 0 && c1.meetsBar === true);
      const c6 = countTrial(list(6, 6));
      check('SC-027 valid in round 6: 5 paste-backs, meetsBar', c6.pasteBacks === 5 && c6.meetsBar === true);
      const c7 = countTrial(list(7, 7));
      check('SC-027 valid in round 7: 6 paste-backs, not meetsBar', c7.pasteBacks === 6 && c7.meetsBar === false);
      const cn = countTrial(list(4, null));
      check('SC-027 no valid round: firstValidRound null, not meetsBar', cn.firstValidRound === null && cn.pasteBacks === null && cn.meetsBar === false);
      const lanes = fs.existsSync(abs(LANES_MD)) ? fs.readFileSync(abs(LANES_MD), 'utf8') : '';
      const section = (sectionLines(lanes, 'Trial counting') ?? []).join('\n');
      check('SC-027 lanes.md holds a "## Trial counting" section', section.trim() !== '');
      check('SC-027 five rule sentences', TRIAL_COUNTING_SENTENCES.length === 5);
      for (const [i, s] of TRIAL_COUNTING_SENTENCES.entries()) check(`SC-027 "Trial counting" holds sentence ${i + 1} verbatim`, section.includes(s), s);
    }

    // ---- SC-028: the version-neutral hash, lane U8's and lane P8's checks ----
    {
      const exampleDir = 'apps/krate-demo/authoring/examples/profundum';
      const names = fs.readdirSync(abs(exampleDir)).sort().slice(0, 2);
      const examplePaths = names.map((n) => `${exampleDir}/${n}`);
      const original = Object.fromEntries([
        ['apps/krate-demo/authoring/AUTHORING.md', fs.readFileSync(abs('apps/krate-demo/authoring/AUTHORING.md'))],
        ['apps/krate-demo/authoring/FORMAT.md', fs.readFileSync(abs('apps/krate-demo/authoring/FORMAT.md'))],
        ...examplePaths.map((p) => [p, fs.readFileSync(abs(p))]),
      ]);
      const first = original[examplePaths[0]];
      const versionEdit = Buffer.from(first.toString('utf8').replace(/("pluginVersion":\s*")[^"]*"/, '$11.1.3.2"'), 'utf8');
      const otherEdit = Buffer.from(first.toString('utf8').replace(/("title":\s*")/, '$1X'), 'utf8');
      check('SC-028 the planted edits differ from the original', !sameBytes(versionEdit, first) && !sameBytes(otherEdit, first));
      check('SC-028 versionNeutralHash equal across a pluginVersion-only edit', versionNeutralHash(first) !== null && versionNeutralHash(first) === versionNeutralHash(versionEdit));
      check('SC-028 versionNeutralHash differs for any other one-byte change', versionNeutralHash(otherEdit) !== versionNeutralHash(first));
      check('SC-028 versionNeutralHash is null for a file that is not JSON', versionNeutralHash(Buffer.from('not json')) === null);
      const reader = (overrides = {}) => (p) => overrides[p] ?? original[p] ?? null;

      const judgement = (verdicts = {}, omit = null, extra = null) => [
        '# Lane U8: Profundum example review (SC-015)', '',
        `AUTHORING.md SHA-256: ${sha256(original['apps/krate-demo/authoring/AUTHORING.md'])}`,
        `FORMAT.md SHA-256: ${sha256(original['apps/krate-demo/authoring/FORMAT.md'])}`, '',
        ...[...examplePaths, ...(extra ? [extra] : [])].filter((p) => p !== omit).flatMap((p) => [
          `## Example ${p}`, '', `Version-neutral SHA-256: ${versionNeutralHash(original[p] ?? Buffer.from('{}'))}`, '',
          `Verdict: ${verdicts[p] ?? 'accepted'}`, '']),
      ].join('\n');
      const u8 = (text, overrides) => checkLaneU8Judgement(text, examplePaths, reader(overrides));
      check('SC-028 U8 passes with every verdict accepted', u8(judgement()).length === 0, u8(judgement()).join(' | '));
      check('SC-028 U8 passes after a pluginVersion-only edit', u8(judgement(), { [examplePaths[0]]: versionEdit }).length === 0);
      check('SC-028 U8 fails after any other edit', u8(judgement(), { [examplePaths[0]]: otherEdit }).length === 1);
      check('SC-028 U8 fails when AUTHORING.md differs', u8(judgement(), { 'apps/krate-demo/authoring/AUTHORING.md': Buffer.from('changed') }).length === 1);
      check('SC-028 U8 fails when FORMAT.md differs', u8(judgement(), { 'apps/krate-demo/authoring/FORMAT.md': Buffer.from('changed') }).length === 1);
      check('SC-015 U8 fails an empty Verdict with one problem', u8(judgement({ [examplePaths[0]]: '' })).length === 1);
      check('SC-015 U8 fails a corrections verdict with one problem', u8(judgement({ [examplePaths[1]]: 'say "lighter" not "thinner"' })).length === 1);
      check('SC-015 U8 fails a committed example with no section with one problem', u8(judgement({}, examplePaths[1])).length === 1);
      check('SC-015 U8 fails a section for a file that is not a committed example', u8(judgement({}, null, `${exampleDir}/not-an-example.json`)).length >= 1);

      const p8 = {
        head: 'a'.repeat(40), phaseBase: 'b'.repeat(40), pass: true, lastLine: 'lane-p8-pack: PASS 9/9 checks', pluginId: PLUGIN,
        bundleSha256: 'c'.repeat(64), snapshotSha256: 'd'.repeat(64),
        packFiles: {
          'AUTHORING.md': sha256(original['apps/krate-demo/authoring/AUTHORING.md']),
          'FORMAT.md': sha256(original['apps/krate-demo/authoring/FORMAT.md']),
          'catalog.json': 'e'.repeat(64), 'demo-file.schema.json': 'f'.repeat(64),
          ...Object.fromEntries(names.map((n, i) => [`examples/${n}`, sha256(original[examplePaths[i]])])),
        },
      };
      check('SC-028 P8 passes on the planted record', checkLaneP8Record(p8, reader()).length === 0, checkLaneP8Record(p8, reader()).join(' | '));
      check('SC-028 P8 fails after the same pluginVersion-only edit (exact hashes)', checkLaneP8Record(p8, reader({ [examplePaths[0]]: versionEdit })).length === 1);
      check('SC-014 P8 fails a record that did not pass', checkLaneP8Record({ ...p8, pass: false }, reader()).length >= 1);
    }
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }

  const passed = results.filter((r) => r.ok).length;
  console.log(`lane-t8-selftest: ${passed === results.length ? 'PASS' : 'FAIL'} ${passed}/${results.length} checks`);
  return passed === results.length ? 0 : 1;
}

// ---- main ------------------------------------------------------------------------------------------------------------

async function main(argv) {
  const [command, ...rest] = argv;
  const usage = (why) => {
    process.stderr.write(`lane-t8-trial: ${why}\n${USAGE}\n`);
    return 2;
  };
  const sentence = (args) => {
    const flags = args.filter((a) => a.startsWith('--'));
    return flags.every((f) => f === '--with-sentence') ? { ok: true, withSentence: flags.length > 0 } : { ok: false };
  };
  switch (command) {
    case '--self-test':
      return rest.length === 0 ? selfTest() : usage('--self-test takes no argument');
    case '--check':
      return rest.length <= 1 ? checkCommand(rest[0]) : usage('--check takes at most one record directory');
    case 'start':
      return rest.length === 0 ? startCommand() : usage('start takes no argument');
    case 'round': {
      const files = rest.filter((a) => !a.startsWith('--'));
      const s = sentence(rest);
      if (files.length !== 1 || !s.ok) return usage('round takes one reply file and optionally --with-sentence');
      let trial;
      try {
        trial = openTrial();
      } catch (err) {
        return usage(err.message);
      }
      const r = await runRound(trial.recordDir, path.resolve(files[0]), { withSentence: s.withSentence, projectDir: trial.projectDir, env: trial.env });
      for (const line of r.lines) console.log(`lane-t8-trial: ${line}`);
      return r.code;
    }
    case 'continue':
    case 'finish': {
      const s = sentence(rest);
      if (command === 'finish' ? rest.length > 0 : rest.some((a) => !a.startsWith('--')) || !s.ok) return usage(`${command}: unexpected argument`);
      let trial;
      try {
        trial = openTrial();
      } catch (err) {
        return usage(err.message);
      }
      const r = command === 'finish' ? finishTrial(trial.recordDir) : continueTrial(trial.recordDir, { withSentence: s.withSentence });
      for (const line of r.lines) console.log(`lane-t8-trial: ${line}`);
      return r.code;
    }
    default:
      return usage(command === undefined ? 'no command' : `unknown command "${command}"`);
  }
}

if (process.argv[1] !== undefined && import.meta.url === pathToFileURL(path.resolve(process.argv[1])).href) {
  process.exitCode = await main(process.argv.slice(2));
}
