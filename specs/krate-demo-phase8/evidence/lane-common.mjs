// Shared helpers of the Krate Demo Phase 8 lane scripts (specs/krate-demo-phase8 tasks.md T031; plan PD12, binding).
// Exports only, no CLI; frozen after G5 for T042 (lane-p8-pack.mjs, lane-u8-review.mjs) and lane-t8-trial.mjs.
// Re-exports Phase 6's helpers (specs/krate-demo-phase6/evidence/lane-common.mjs:11-15: busyMachine, requireTool,
// REPO_ROOT, PHASE_TREE, sha256File, writeJson, headCommit, listing, compareListings, checkInstallsOff) and defines this
// phase's RECORDS_DIR and phaseBase() (Phase 6's regex, :23-28), the trial counting rule (FR-058), the version-neutral
// hash (FR-059), the reply extraction (FR-056), the request check (FR-050, Q4) and the pass rules of lanes P8 and U8.
// canonicalJson comes from apps/krate-demo/src/project/canonical.ts (Node's type stripping), so the version-neutral hash
// uses the application's one canonical form. Reads no stdin, asks nothing, opens no socket.
//
// The two record formats the check functions read (T042 writes them):
//
// records/lane-p8/result.json (checkLaneP8Record):
//   { "head": "<40 hex>", "phaseBase": "<hex>", "pass": true | false, "lastLine": "...", "pluginId": "profundum",
//     "bundleSha256": "<64 hex>", "snapshotSha256": "<64 hex>",
//     "packFiles": { "<pack path>": "<64 hex>", ... } }
//   packFiles holds every pack file by its '/'-separated pack path (AUTHORING.md, FORMAT.md, catalog.json,
//   demo-file.schema.json, examples/<name>). The committed sources compared exactly: AUTHORING.md and FORMAT.md are
//   apps/krate-demo/authoring/<name>; examples/<name> is apps/krate-demo/authoring/examples/<pluginId>/<name>.
//
// records/lane-u8/judgement.md (checkLaneU8Judgement), one line each, anywhere before the first section:
//   AUTHORING.md SHA-256: <64 hex>
//   FORMAT.md SHA-256: <64 hex>
// then one section per reviewed example, its heading the repository path:
//   ## Example apps/krate-demo/authoring/examples/<pluginId>/<name>
//   Version-neutral SHA-256: <64 hex>
//   Verdict: <accepted, or the corrections wanted>
import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

import { canonicalJson } from '../../../apps/krate-demo/src/project/canonical.ts';
import { REPO_ROOT } from '../../krate-demo-phase6/evidence/lane-common.mjs';

export {
  busyMachine, requireTool, REPO_ROOT, PHASE_TREE,
  sha256File, writeJson, headCommit,
  listing, compareListings, checkInstallsOff,
} from '../../krate-demo-phase6/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase8/evidence/records';

const START_RECORD = `${RECORDS_DIR}/start.md`;
const AUTHORING_DIR = 'apps/krate-demo/authoring';

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');

// The phase base written by T001 into records/start.md (`## Phase base: <hash>`); throws when absent. Same regex as
// Phase 6's phaseBase (specs/krate-demo-phase6/evidence/lane-common.mjs:25).
export function phaseBase() {
  const text = fs.readFileSync(path.resolve(REPO_ROOT, START_RECORD), 'utf8');
  const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(text);
  if (!m) throw new Error(`${START_RECORD}: no "Phase base:" line`);
  return m[1];
}

// ---- counting (FR-058, DS8) ----------------------------------------------------------------------------------------

// The five rule sentences lanes.md "## Trial counting" holds verbatim (FR-058, SC-027; Phases 18 and 22 reuse them).
export const TRIAL_COUNTING_SENTENCES = Object.freeze([
  'A round is one validation of a file the LLM returned.',
  'Round 1 is the LLM\'s first file and is not a paste-back.',
  'A trial that is valid in round n used n - 1 paste-backs.',
  'The bar is at most five paste-backs: the file must have 0 errors by round 6.',
  'Rounds after the first round with 0 errors are polish rounds, outside the count.',
]);

// The bar: at most five paste-backs, so the first round with 0 errors is round 6 or earlier (DS8, Q3).
const LAST_ROUND_WITHIN_BAR = 6;

// rounds: [{ round, errors }] in order. -> { firstValidRound: number | null, pasteBacks: number | null,
// polishRounds: number[], meetsBar: boolean }. The verdict of lane T8 is computed only here (FR-058).
export function countTrial(rounds) {
  const first = rounds.find((r) => r.errors === 0);
  const firstValidRound = first === undefined ? null : first.round;
  return {
    firstValidRound,
    pasteBacks: firstValidRound === null ? null : firstValidRound - 1,
    polishRounds: firstValidRound === null ? [] : rounds.filter((r) => r.round > firstValidRound).map((r) => r.round),
    meetsBar: firstValidRound !== null && firstValidRound <= LAST_ROUND_WITHIN_BAR,
  };
}

// ---- the version-neutral hash (FR-059) -----------------------------------------------------------------------------

// SHA-256 of canonicalJson(the parsed file with its top-level pluginVersion member removed); null for a file that is not
// UTF-8 JSON.
export function versionNeutralHash(bytes) {
  let value;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch {
    return null;
  }
  if (typeof value === 'object' && value !== null && !Array.isArray(value)) {
    const { pluginVersion: _dropped, ...rest } = value;
    value = rest;
  }
  return sha256(canonicalJson(value));
}

// ---- the reply extraction (FR-056, PD11 step 1) --------------------------------------------------------------------

const SPACE = 0x20;
const TAB = 0x09;
const BACKTICK = 0x60;
const TILDE = 0x7e;

// The lines of buf split at \n; a \r before the \n belongs to the line ending. { start, contentEnd, next }.
function linesOf(buf) {
  const lines = [];
  let start = 0;
  while (start < buf.length) {
    const nl = buf.indexOf(0x0a, start);
    const end = nl < 0 ? buf.length : nl;
    const contentEnd = end > start && buf[end - 1] === 0x0d ? end - 1 : end;
    lines.push({ start, contentEnd, next: nl < 0 ? buf.length : nl + 1 });
    start = nl < 0 ? buf.length : nl + 1;
  }
  return lines;
}

// Leading spaces of a line, then the index after them; null when there are more than 3 (an indented code line).
function afterIndent(buf, line) {
  let i = line.start;
  while (i < line.contentEnd && buf[i] === SPACE) i++;
  return i - line.start > 3 ? null : i;
}

// A CommonMark opening fence (https://spec.commonmark.org/0.31.2/#fenced-code-blocks): at most 3 spaces, 3 or more
// backticks or tildes, an info string (no backtick after a backtick fence). -> { ch, n, word } or null.
function openingFence(buf, line) {
  let i = afterIndent(buf, line);
  if (i === null) return null;
  const ch = buf[i];
  if (ch !== BACKTICK && ch !== TILDE) return null;
  let n = 0;
  while (i < line.contentEnd && buf[i] === ch) {
    i++;
    n++;
  }
  if (n < 3) return null;
  const info = buf.subarray(i, line.contentEnd);
  if (ch === BACKTICK && info.includes(BACKTICK)) return null;
  const word = info.toString('utf8').trim().split(/[ \t]+/)[0] ?? '';
  return { ch, n, word };
}

// A closing fence for `fence`: at most 3 spaces, the same character at least as many times, then only spaces or tabs.
function isClosingFence(buf, line, fence) {
  let i = afterIndent(buf, line);
  if (i === null) return false;
  let n = 0;
  while (i < line.contentEnd && buf[i] === fence.ch) {
    i++;
    n++;
  }
  if (n < fence.n) return false;
  for (; i < line.contentEnd; i++) if (buf[i] !== SPACE && buf[i] !== TAB) return false;
  return true;
}

// The single fenced code block whose info string's first word is `json` (case-insensitive), on bytes: from the byte
// after the opening line's \n to the first byte of the closing line, exactly. An opening without a closing line is not a
// block; a fence of another language is skipped whole. -> { ok: true, bytes } | { ok: false, count } (count 0 or >= 2).
export function extractJsonBlock(bytes) {
  const buf = Buffer.isBuffer(bytes) ? bytes : Buffer.from(bytes);
  const lines = linesOf(buf);
  const blocks = [];
  for (let i = 0; i < lines.length; i++) {
    const fence = openingFence(buf, lines[i]);
    if (fence === null) continue;
    let close = -1;
    for (let j = i + 1; j < lines.length; j++) {
      if (isClosingFence(buf, lines[j], fence)) {
        close = j;
        break;
      }
    }
    if (close < 0) continue;
    if (fence.word.toLowerCase() === 'json') blocks.push({ from: lines[i].next, to: lines[close].start });
    i = close;
  }
  if (blocks.length !== 1) return { ok: false, count: blocks.length };
  return { ok: true, bytes: new Uint8Array(buf.subarray(blocks[0].from, blocks[0].to)) };
}

// ---- the request (FR-050, Q4, Q8) -----------------------------------------------------------------------------------

// request.md as `start` writes it (PD11's fixed template). The user edits only the text after a field's `: `.
export const REQUEST_TEMPLATE = [
  '# Request',
  '',
  'Write one demo file for the plugin of the attached authoring pack, from the pack and the attached manual.',
  '',
  'Video type: short_feature_walkthrough',
  'Approximate duration:',
  'Audience:',
  'Tone:',
  'Depth:',
  'Musical style:',
  '',
].join('\n');

const REQUEST_FIELDS = ['Video type', 'Approximate duration', 'Audience', 'Tone', 'Depth', 'Musical style'];
const FIXED_FIELDS = { 'Video type': 'short_feature_walkthrough' };   // Q8
const REQUIRED_FIELDS = ['Approximate duration'];
const NAMED_LISTS = ['parameters', 'presets', 'pages', 'features', 'patterns'];

const escapeRegExp = (s) => s.replace(/[.*+?^${}()|[\]\\/]/g, '\\$&');

// The lines of a text without line endings; a final empty line (the closing newline) dropped.
function requestLines(text) {
  const lines = text.split('\n').map((l) => (l.endsWith('\r') ? l.slice(0, -1) : l));
  if (lines.length > 0 && lines[lines.length - 1] === '') lines.pop();
  return lines;
}

// FR-050: the fixed text equals the template, no field is added, `Video type` keeps its value, `Approximate duration`
// is not empty, and no field value holds a catalog ID with a `.` (case-insensitive substring) or a name of two or more
// words (parameter, preset, page, feature or pattern `name`, scenario-hint `title`) as whole words. -> string[].
export function requestProblems(text, catalog) {
  const problems = [];
  const template = requestLines(REQUEST_TEMPLATE);
  const lines = requestLines(text);
  if (lines.length !== template.length) {
    problems.push(`${lines.length} lines, the template has ${template.length}: a line or a field was added or removed`);
  }
  const values = [];
  for (let i = 0; i < Math.min(lines.length, template.length); i++) {
    const t = /^([^:]+):$/.exec(template[i]) ?? /^([^:]+): /.exec(template[i]);
    const label = t !== null && REQUEST_FIELDS.includes(t[1]) ? t[1] : null;
    if (label === null) {
      if (lines[i] !== template[i]) problems.push(`line ${i + 1} "${lines[i]}" differs from the template's "${template[i]}"`);
      continue;
    }
    const m = new RegExp(`^${escapeRegExp(label)}:(?: (.*))?$`).exec(lines[i]);
    if (m === null) {
      problems.push(`line ${i + 1} "${lines[i]}" is not the field "${label}:"`);
      continue;
    }
    const value = (m[1] ?? '').trim();
    if (FIXED_FIELDS[label] !== undefined && value !== FIXED_FIELDS[label]) {
      problems.push(`"${label}" must read ${FIXED_FIELDS[label]}`);
    } else if (FIXED_FIELDS[label] === undefined) {
      if (REQUIRED_FIELDS.includes(label) && value === '') problems.push(`"${label}" is empty`);
      values.push({ label, value });
    }
  }

  const entries = [
    ...NAMED_LISTS.flatMap((list) => (Array.isArray(catalog?.[list]) ? catalog[list] : []).map((e) => ({ id: e.id, name: e.name }))),
    ...(Array.isArray(catalog?.scenarioHints) ? catalog.scenarioHints : []).map((h) => ({ id: h.id, name: h.title })),
  ];
  const ids = entries.map((e) => e.id).filter((id) => typeof id === 'string' && id.includes('.'));
  const names = entries.map((e) => e.name).filter((n) => typeof n === 'string')
    .map((n) => n.trim().split(/\s+/)).filter((words) => words.length >= 2)
    .map((words) => ({
      name: words.join(' '),
      re: new RegExp(`(?<![\\p{L}\\p{N}_])${words.map(escapeRegExp).join('\\s+')}(?![\\p{L}\\p{N}_])`, 'iu'),
    }));
  for (const { label, value } of values) {
    const lower = value.toLowerCase();
    for (const id of ids) if (lower.includes(id.toLowerCase())) problems.push(`"${label}" names the catalog ID ${id}`);
    for (const { name, re } of names) if (re.test(value)) problems.push(`"${label}" names the catalog name "${name}"`);
  }
  return problems;
}

// ---- the committed files and the lane P8 / U8 pass rules ------------------------------------------------------------

// The committed bytes of a repository path as a checkout of HEAD writes them (`git cat-file --filters HEAD:<path>`,
// lane U6's form, specs/krate-demo-phase6/evidence/lane-u6-review.mjs:19-24); null when HEAD has no such file.
export function committedBytes(repoPath) {
  const r = spawnSync('git', ['cat-file', '--filters', `HEAD:${repoPath}`], {
    cwd: REPO_ROOT, windowsHide: true, maxBuffer: 64 << 20,
  });
  return r.error || r.status !== 0 ? null : r.stdout;
}

const isHex64 = (v) => typeof v === 'string' && /^[0-9a-f]{64}$/.test(v);

// Lane P8's `--check` (SC-014): `pass` is true and every recorded source hash (FORMAT.md, AUTHORING.md, each example)
// equals the committed file's, exactly. readCommitted(repoPath) -> bytes | null. -> string[] problems.
export function checkLaneP8Record(result, readCommitted) {
  const problems = [];
  if (typeof result !== 'object' || result === null) return ['result.json is not an object'];
  if (result.pass !== true) problems.push(`lane P8 did not pass: ${result.lastLine ?? 'no last line'}`);
  const files = result.packFiles;
  if (typeof files !== 'object' || files === null || Array.isArray(files)) return [...problems, 'packFiles missing'];
  const pluginId = typeof result.pluginId === 'string' && result.pluginId !== '' ? result.pluginId : null;
  if (pluginId === null) problems.push('pluginId missing');
  const sources = [];
  for (const name of ['AUTHORING.md', 'FORMAT.md']) {
    if (!(name in files)) problems.push(`packFiles has no ${name}`);
    else sources.push([name, `${AUTHORING_DIR}/${name}`]);
  }
  const examples = Object.keys(files).filter((p) => p.startsWith('examples/'));
  if (examples.length === 0) problems.push('packFiles has no example');
  if (pluginId !== null) for (const p of examples) sources.push([p, `${AUTHORING_DIR}/examples/${pluginId}/${p.slice('examples/'.length)}`]);
  for (const [packPath, repoPath] of sources) {
    const recorded = files[packPath];
    const bytes = readCommitted(repoPath);
    if (!isHex64(recorded)) problems.push(`${packPath}: no recorded SHA-256`);
    else if (bytes === null) problems.push(`${repoPath} is not committed`);
    else if (sha256(bytes) !== recorded) problems.push(`${packPath}: recorded ${recorded}, the committed ${repoPath} is ${sha256(bytes)}`);
  }
  return problems;
}

// Lane U8's `--check` (SC-015, FR-059): every committed example (examplePaths: repository paths) has a section, no
// section names another file, every `Verdict:` reads exactly `accepted` after trimming, every recorded version-neutral
// hash equals the committed example's, and the recorded AUTHORING.md and FORMAT.md SHA-256 equal the committed files'
// (exact). readCommitted(repoPath) -> bytes | null. -> string[] problems.
export function checkLaneU8Judgement(text, examplePaths, readCommitted) {
  const problems = [];
  const head = text.split(/^## /m)[0];
  for (const name of ['AUTHORING.md', 'FORMAT.md']) {
    const m = new RegExp(`^${escapeRegExp(name)} SHA-256:\\s*\`?([0-9a-f]{64})\`?\\s*$`, 'm').exec(head);
    const bytes = readCommitted(`${AUTHORING_DIR}/${name}`);
    if (m === null) problems.push(`${name} SHA-256 not recorded`);
    else if (bytes === null) problems.push(`${AUTHORING_DIR}/${name} is not committed`);
    else if (sha256(bytes) !== m[1]) problems.push(`${name}: recorded ${m[1]}, the committed file is ${sha256(bytes)}`);
  }
  const sections = new Map();
  for (const block of text.split(/^## /m).slice(1)) {
    const nl = block.indexOf('\n');
    const heading = (nl < 0 ? block : block.slice(0, nl)).trim();
    const m = /^Example (\S+)$/.exec(heading);
    if (m === null) continue;
    const body = nl < 0 ? '' : block.slice(nl + 1);
    const hash = /^Version-neutral SHA-256:\s*`?([0-9a-f]{64})`?\s*$/m.exec(body);
    const verdict = /^Verdict:(.*)$/m.exec(body);
    sections.set(m[1], { hash: hash ? hash[1] : null, verdict: verdict ? verdict[1].trim() : null });
  }
  for (const p of examplePaths) {
    const s = sections.get(p);
    if (s === undefined) {
      problems.push(`${p}: no section in the judgement`);
      continue;
    }
    const bytes = readCommitted(p);
    const committed = bytes === null ? null : versionNeutralHash(bytes);
    if (s.verdict !== 'accepted') problems.push(`${p}: Verdict: ${s.verdict === null ? '(missing)' : s.verdict === '' ? '(empty)' : s.verdict}`);
    else if (s.hash === null) problems.push(`${p}: no version-neutral SHA-256 recorded`);
    else if (committed === null) problems.push(`${p}: not committed, or not JSON`);
    else if (committed !== s.hash) problems.push(`${p}: version-neutral SHA-256 recorded ${s.hash}, the committed file's is ${committed}`);
  }
  for (const p of sections.keys()) if (!examplePaths.includes(p)) problems.push(`${p}: a section for a file that is not a committed example`);
  return problems;
}
