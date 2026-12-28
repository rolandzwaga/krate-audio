// Record check for the Phase 1 probe results and the hosting decision record (specs/krate-demo-phase1 FR-072, SC-004,
// SC-026, SC-027; plan §3.8 rules 1 to 9; task T028), against the layout of task T004; and for the Phase 3 entries
// P3-01 .. P3-15 (specs/krate-demo-phase3 FR-076 to FR-078, SC-012; plan §3.12; task T140), rules 10 to 12.
// Usage: node check-records.mjs [--self-test] [--final] [--results <file>] [--hosting <file>] [--lanes <file>]
//        [--ci <file>] [--repo <root>]
// Defaults: <repo>/specs/krate-demo/probes/results.md, <repo>/specs/krate-demo/decisions/hosting.md,
// <repo>/specs/krate-demo-phase3/evidence/lanes.md, <repo>/.github/workflows/ci.yml, and the repo root four levels
// above this directory. Prints each error as `rule N: message` and each accepted P3 pending value as
// `ACCEPTED-PENDING <id> <field> <value>`; exits 0 when there is no error, 1 when there is one, 2 on a usage or read
// error. A P1 field never accepts `pending`; a P3 field accepts `pending: lane <T|P|W>` (lane registered in lanes.md)
// and, on a CI row, `pending: CI <job>` (job of ci.yml), except under `--final`, which accepts no pending value.
// Node built-ins only. Fixture URLs are joined from fragments (tasks.md rule 5).
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const DEFAULT_REPO = path.resolve(HERE, '..', '..', '..', '..');
const RESULTS_REL = ['specs', 'krate-demo', 'probes', 'results.md'];
const HOSTING_REL = ['specs', 'krate-demo', 'decisions', 'hosting.md'];
const LANES_REL = ['specs', 'krate-demo-phase3', 'evidence', 'lanes.md'];
const CI_REL = ['.github', 'workflows', 'ci.yml'];

export const FIELDS = ['Question', 'Procedure', 'Environment', 'Records', 'Result', 'Answer'];
// FR-006: a class ID is the 32 hex digits the plugin reported, a plugin version a dotted number; a documentation-only
// entry (no plugin involved) says so. Any other text ("not recorded", "not reported") is not a value.
const DOC_ONLY = 'n/a: documentation entry';
// The module names its size and mtime; the Windows build names a build number and does not open with "not"; the tools
// never say a tool's version was not recorded.
const ENV_VALUE_FORMS = {
  'class ID': new RegExp(`^(?:[0-9A-Fa-f]{32}\\b|${DOC_ONLY})`),
  'plugin version': new RegExp(`^(?:\\d+(?:\\.\\d+)+\\b|${DOC_ONLY})`),
  module: new RegExp(`(?:\\b\\d+ bytes\\b[\\s\\S]*\\bmtime \\d{4}-\\d{2}-\\d{2}|${DOC_ONLY})`),
  'Windows build': /^(?!not\b)[\s\S]*\b\d{5}\b/,
  tools: /^(?!not\b)(?![\s\S]*\bversion not recorded\b)/,
};
export const ENV_LABELS = ['commit SHA', 'module', 'class ID', 'plugin version', 'Windows build', 'tools'];
export const REQUIRED_IDS = ['R1', 'R2', 'R3', 'R4', 'R5', 'R6', 'R7', 'R8', 'R9', 'R10', 'R14', 'R15', 'R26', 'R27',
  'Q1', 'Q2', 'Q3', 'Q5', 'Q12', 'Q15'];
const P1_IDS = Array.from({ length: 25 }, (_, i) => `P1-${String(i + 1).padStart(2, '0')}`);
// Phase 3 (plan §3.12): FR-076's eleven entries and the plan's four splits P3-12 .. P3-15. A further split id is
// registered here.
const P3_IDS = Array.from({ length: 15 }, (_, i) => `P3-${String(i + 1).padStart(2, '0')}`);
export const ENTRY_IDS = [...P1_IDS, ...P3_IDS];
// FR-078: the fields that record Windows CI evidence (SC-018), the only ones that may read `pending: CI <job>`.
export const CI_ROWS = { 'P3-12': ['Records', 'Result'] };
const LANE_PENDING_RE = /^pending: lane ([TPW])$/;
const CI_PENDING_RE = /^pending: CI ([a-z][a-z0-9-]*)$/;
const RULINGS = ['Q1', 'Q2', 'Q3', 'Q5', 'Q12', 'Q15'];
export const Q1_VERDICTS = ['held', 'overturned', 'open for the user'];
const OTHER_VERDICTS = ['held', 'overturned'];

// Option B rows whose cells need a URL (rule 4), and the in-process extension row (rule 5), by criterion prefix.
const URL_ROWS = ['parameter automation', 'midi injection', 'plugin state'];
const IN_PROCESS_ROW = 'in-process extension';

const URL_RE = /https:\/\/[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+[^\s|<>()`'"]*/g;
const P1_RE = /\bP1-\d{2}\b/g;
// A repo `path:line`: optional directories, a file with a letter-led extension, a colon, a line number.
const PATH_LINE_RE = /(?<![\w/.-])((?:[\w.-]+\/)*[\w.-]+\.[A-Za-z][A-Za-z0-9]*):(\d+)/g;
const NOT_VERIFIED_RE = /not verified/i;
const SENTENCE_END_RE = /[.!?]["')\]*_`]*\s*$/;
const L5_RECORD_RE = /(?<![\w/.-])(?:specs\/krate-demo\/probes\/)?records\/L5\/[\w./-]+/;

const hasUrl = (s) => new RegExp(URL_RE.source).test(s);
const isPending = (s) => /^pending\b/i.test(s.trim());
const err = (rule, message) => ({ rule, message });

// ---------------------------------------------------------------------------------------------------------------------
// Parsers

/**
 * results.md → { entries: Map<'P1-NN' | 'P3-NN', { id, title, fields: Map<label, value>, lines: string[] }>,
 * duplicates }, the map in file order.
 * An entry is a `### P1-NN — <title>` or `### P3-NN — <title>` heading and the lines up to the next heading. A field
 * is a `- **<Label>:**` line; it continues on lines indented by two spaces (joined with one space) and ends at the next
 * field line or heading. `lines` holds the entry's field and continuation lines as written. Duplicate fields are listed.
 */
export function parseResults(text) {
  const entries = new Map();
  const duplicates = [];
  let entry = null;
  let field = null;
  for (const raw of text.split(/\r?\n/)) {
    const heading = /^#{1,6}\s/.test(raw);
    if (heading) {
      field = null;
      entry = null;
      const m = /^###\s+(P[13]-\d{2})\s*[—–-]\s*(.*?)\s*$/.exec(raw);
      if (m) {
        if (entries.has(m[1])) duplicates.push(`entry ${m[1]}`);
        entry = { id: m[1], title: m[2], fields: new Map(), lines: [] };
        entries.set(m[1], entry);
      }
      continue;
    }
    if (!entry) continue;
    const f = /^- \*\*([A-Za-z ]+):\*\*\s*(.*?)\s*$/.exec(raw);
    if (f) {
      field = FIELDS.includes(f[1]) ? f[1] : null;
      if (field) {
        if (entry.fields.has(field)) duplicates.push(`${entry.id} field ${field}`);
        entry.fields.set(field, f[2]);
      }
      entry.lines.push(raw);
    } else if (/^ {2}\S/.test(raw)) {
      if (field) entry.fields.set(field, `${entry.fields.get(field)} ${raw.trim()}`.trim());
      entry.lines.push(raw);
    } else if (raw.trim() !== '') {
      field = null;
      entry.lines.push(raw);
    }
  }
  return { entries, duplicates };
}

const splitRow = (line) => line.trim().replace(/^\|/, '').replace(/\|$/, '').split(/(?<!\\)\|/).map((c) => c.trim());

/**
 * hosting.md → { table: { header, rows } | null, sections: Map<id, { body, fields: Map<label, value> }> }.
 * The table is the first markdown table whose header's first cell is `Criterion`. A section is a `### <id>` heading
 * (id = its first word) and its lines up to the next heading of level 1 to 3; its fields are `**<Label>:** value`
 * lines, continued by the following non-blank lines up to the next such line.
 */
export function parseHosting(text) {
  const lines = text.split(/\r?\n/);
  let table = null;
  for (let i = 0; i < lines.length && !table; i++) {
    if (!lines[i].trim().startsWith('|')) continue;
    const header = splitRow(lines[i]);
    if (header[0] !== 'Criterion') continue;
    const rows = [];
    for (let j = i + 1; j < lines.length && lines[j].trim().startsWith('|'); j++) {
      const cells = splitRow(lines[j]);
      if (cells.every((c) => /^:?-+:?$/.test(c))) continue;
      rows.push(cells);
    }
    table = { header, rows };
  }

  const sections = new Map();
  let current = null;
  let label = null;
  for (const raw of lines) {
    if (/^#{1,3}\s/.test(raw)) {
      label = null;
      const m = /^###\s+(\S+)/.exec(raw);
      current = m ? { body: '', fields: new Map() } : null;
      if (m && !sections.has(m[1])) sections.set(m[1], current);
      continue;
    }
    if (!current) continue;
    current.body += `${raw}\n`;
    const f = /^\*\*([A-Za-z ]+):\*\*\s*(.*?)\s*$/.exec(raw);
    if (f) {
      label = f[1];
      current.fields.set(label, f[2]);
    } else if (label && raw.trim() !== '') {
      current.fields.set(label, `${current.fields.get(label)} ${raw.trim()}`.trim());
    }
  }
  return { table, sections };
}

/** lanes.md → the Set of lane names <L> of its `## Lane <L>:` headings (plan §3.13, T133's register). */
export function parseLanes(text) {
  return new Set([...text.matchAll(/^## Lane (\S+?):/gm)].map((m) => m[1]));
}

/**
 * ci.yml → the Set of its top-level jobs: the `^  <job>:` keys of the column-0 `jobs:` block, which ends at the next
 * column-0 key (a column-0 comment does not end it). Keys under `on:` or `env:` are not jobs.
 */
export function parseCiJobs(text) {
  const jobs = new Set();
  let inJobs = false;
  for (const raw of text.split(/\r?\n/)) {
    if (/^jobs:\s*(?:#.*)?$/.test(raw)) inJobs = true;
    else if (/^[^\s#]/.test(raw)) inJobs = false;
    else if (inJobs) {
      const m = /^ {2}([A-Za-z0-9_-]+):/.exec(raw);
      if (m) jobs.add(m[1]);
    }
  }
  return jobs;
}

// ---------------------------------------------------------------------------------------------------------------------
// Rules

function envValues(env) {
  const found = [];
  for (const label of ENV_LABELS) {
    const re = new RegExp(`(?:^|[;\\s])(${label.replace(/ /g, '\\s+')}):`);
    const m = re.exec(env);
    if (m) found.push({ label, start: m.index + m[0].indexOf(m[1]), valueStart: m.index + m[0].length });
  }
  const sorted = [...found].sort((a, b) => a.start - b.start);
  const values = new Map();
  sorted.forEach((f, i) => {
    const end = i + 1 < sorted.length ? sorted[i + 1].start : env.length;
    values.set(f.label, env.slice(f.valueStart, end).trim().replace(/[;.\s]+$/, ''));
  });
  return values;
}

// Rule 2's check of one Environment value (FR-006 sub-fields), also applied to P3 entries as rule 11.
function envErrors(rule, id, env) {
  const errors = [];
  const values = envValues(env);
  for (const label of ENV_LABELS) {
    if (!values.has(label)) errors.push(err(rule, `${id}: Environment lacks \`${label}:\``));
    else if (values.get(label) === '') errors.push(err(rule, `${id}: Environment \`${label}:\` has no value`));
    else if (isPending(values.get(label))) errors.push(err(rule, `${id}: Environment \`${label}:\` is pending`));
    else if (ENV_VALUE_FORMS[label] && !ENV_VALUE_FORMS[label].test(values.get(label))) {
      const shown = values.get(label).slice(0, 80);
      errors.push(err(rule, `${id}: Environment \`${label}:\` is not a recorded value: "${shown}"`));
    }
  }
  return errors;
}

function checkResults(results) {
  const errors = [];
  const { entries, duplicates } = results;
  // Rule 1: P1-01 to P1-25 exist, each with the six fields, filled (not `pending`).
  for (const d of duplicates) errors.push(err(1, `results.md: duplicate ${d}`));
  for (const id of P1_IDS) {
    const e = entries.get(id);
    if (!e) {
      errors.push(err(1, `results.md: entry ${id} is missing`));
      continue;
    }
    for (const field of FIELDS) {
      if (!e.fields.has(field)) errors.push(err(1, `${id}: no **${field}:** field`));
      else if (e.fields.get(field).trim() === '') errors.push(err(1, `${id}: **${field}:** is empty`));
      else if (isPending(e.fields.get(field))) errors.push(err(1, `${id}: **${field}:** is pending`));
    }
  }
  // Rule 2: each Environment names the six FR-006 sub-fields, each with a value.
  for (const id of P1_IDS) {
    const env = entries.get(id)?.fields.get('Environment');
    if (env !== undefined) errors.push(...envErrors(2, id, env));
  }
  // Rule 7 (SC-027): every line of P1-09 and P1-16 that ends a sentence carries a URL or a P1-NN.
  for (const id of ['P1-09', 'P1-16']) {
    for (const line of entries.get(id)?.lines ?? []) {
      if (SENTENCE_END_RE.test(line) && !hasUrl(line) && !new RegExp(P1_RE.source).test(line)) {
        errors.push(err(7, `${id}: uncited sentence: "${line.trim()}"`));
      }
    }
  }
  // Rule 8: P1-02 and P1-20 hold no "provisional", and their Records field names a path under records/L5/.
  for (const id of ['P1-02', 'P1-20']) {
    const e = entries.get(id);
    if (!e) continue;
    if (e.lines.some((l) => /provisional/i.test(l))) errors.push(err(8, `${id}: cites a figure marked "provisional"`));
    const records = e.fields.get('Records');
    if (records !== undefined && !isPending(records) && !L5_RECORD_RE.test(records)) {
      errors.push(err(8, `${id}: Records names no path under records/L5/`));
    }
  }
  return errors;
}

/** Why a pending P3 value is not accepted, or null when it is (FR-077, FR-078). */
function pendingError(id, field, value, { lanes, jobs, final }) {
  const at = `${id}: **${field}:** "${value}"`;
  if (final) return `${id}: **${field}:** is pending (--final accepts no pending value): "${value}"`;
  const lane = LANE_PENDING_RE.exec(value);
  if (lane) {
    return lanes.has(lane[1]) ? null : `${at} names lane ${lane[1]}, which has no \`## Lane ${lane[1]}:\` in lanes.md`;
  }
  const ci = CI_PENDING_RE.exec(value);
  if (ci) {
    if (!jobs.has(ci[1])) return `${at} names CI job ${ci[1]}, which is not a job of ci.yml`;
    if ((CI_ROWS[id] ?? []).includes(field)) return null;
    const rows = Object.entries(CI_ROWS).map(([e, f]) => `${e} ${f.join(', ')}`).join('; ');
    return `${at} is a CI pending on a non-CI row (CI rows: ${rows})`;
  }
  return `${at} is pending but is neither \`pending: lane <T|P|W>\` nor \`pending: CI <job>\``;
}

function checkP3(results, ctx, accepted) {
  const errors = [];
  const { entries } = results;
  // Rule 10 (FR-076, FR-078): P3-01 .. P3-15 exist, each with the six fields, filled or an accepted pending value;
  // no unregistered P1 / P3 id.
  for (const id of entries.keys()) {
    if (!ENTRY_IDS.includes(id)) errors.push(err(10, `results.md: entry ${id} is not a registered id (ENTRY_IDS)`));
  }
  for (const id of P3_IDS) {
    const e = entries.get(id);
    if (!e) {
      errors.push(err(10, `results.md: entry ${id} is missing`));
      continue;
    }
    for (const field of FIELDS) {
      const value = e.fields.get(field);
      if (value === undefined) errors.push(err(10, `${id}: no **${field}:** field`));
      else if (value.trim() === '') errors.push(err(10, `${id}: **${field}:** is empty`));
      else if (isPending(value)) {
        const why = pendingError(id, field, value.trim(), ctx);
        if (why) errors.push(err(10, why));
        else accepted.push({ id, field, value: value.trim() });
      }
    }
    // Rule 11: rule 2's Environment sub-fields, for an Environment that is not pending.
    const env = e.fields.get('Environment');
    if (env !== undefined && env.trim() !== '' && !isPending(env)) errors.push(...envErrors(11, id, env));
  }
  // Rule 12: the P3 entries appear in id order, after every P1 entry.
  let last = null;
  for (const id of entries.keys()) {
    const idx = ENTRY_IDS.indexOf(id);
    if (idx < 0) continue;
    if (last && idx < ENTRY_IDS.indexOf(last) && (id.startsWith('P3-') || last.startsWith('P3-'))) {
      errors.push(err(12, `results.md: entry ${id} appears after ${last} (P3 entries follow P1-25, in id order)`));
      continue;
    }
    last = id;
  }
  return errors;
}

function optionACellError(cell, repoRoot, entryIds) {
  if (NOT_VERIFIED_RE.test(cell)) return 'reads "not verified"';
  const urls = cell.match(URL_RE) ?? [];
  const rest = cell.replace(URL_RE, ' ');
  const paths = [...rest.matchAll(PATH_LINE_RE)];
  const missing = paths.find((m) => !fs.existsSync(path.resolve(repoRoot, m[1])));
  if (missing) return `cites ${missing[0]}, whose file does not exist`;
  const ids = rest.match(P1_RE) ?? [];
  const dead = ids.find((id) => !entryIds.has(id));
  if (dead) return `cites ${dead}, which is not an entry of results.md`;
  if (urls.length === 0 && paths.length === 0 && ids.length === 0) return 'cites no P1-NN, repo path:line or https URL';
  return null;
}

function optionBCellError(cell, needsUrl) {
  if (needsUrl) {
    if (NOT_VERIFIED_RE.test(cell)) return 'reads "not verified" where a doc URL is required';
    return hasUrl(cell) ? null : 'has no https URL (required in this row)';
  }
  if (NOT_VERIFIED_RE.test(cell)) {
    const m = /not verified:\s*(.*)$/i.exec(cell);
    const words = m ? m[1].replace(URL_RE, ' ').split(/\s+/).filter((w) => /\w/.test(w)) : [];
    return words.length >= 3 ? null : 'reads "not verified" without a reason of at least 3 words';
  }
  return hasUrl(cell) ? null : 'has no https URL and no "not verified: <reason>"';
}

const inProcessClaim = (cell) => {
  const m = /^[*_`\s]*has(\s+not)?\b/i.exec(cell);
  if (!m) return null;
  return m[1] ? 'has not' : 'has';
};

function checkHosting(hosting, results, repoRoot) {
  const errors = [];
  const entryIds = new Set(results.entries.keys());
  const { table, sections } = hosting;
  let anyHostHas = false;
  if (!table) {
    errors.push(err(3, 'hosting.md: no criteria table (header `| Criterion | ...`)'));
    errors.push(err(4, 'hosting.md: no criteria table, so no Option B columns'));
    errors.push(err(5, 'hosting.md: no criteria table, so no in-process extension row'));
  } else {
    const { header, rows } = table;
    const cellOf = (row, col) => (row[col] ?? '').trim();
    const labelOf = (row) => cellOf(row, 0);
    const rowIs = (row, prefix) => labelOf(row).toLowerCase().startsWith(prefix);

    // Rule 3: every Option A cell cites an existing P1-NN, an existing repo path:line or an https:// URL.
    const colA = header.findIndex((h) => /^Option A\b/i.test(h));
    if (colA < 0) errors.push(err(3, 'hosting.md: no Option A column'));
    else {
      for (const row of rows) {
        const why = optionACellError(cellOf(row, colA), repoRoot, entryIds);
        if (why) errors.push(err(3, `Option A cell of "${labelOf(row)}" ${why}`));
      }
    }

    // Rule 4: REAPER and Carla columns; each Option B cell has a URL or `not verified: <reason>`, and the parameter
    // automation, MIDI injection and plugin state rows have a URL. The in-process extension row is rule 5's.
    for (const host of ['REAPER', 'Carla']) {
      if (!header.some((h) => h.toLowerCase() === `option b: ${host.toLowerCase()}`)) {
        errors.push(err(4, `hosting.md: no \`Option B: ${host}\` column`));
      }
    }
    for (const prefix of URL_ROWS) {
      if (!rows.some((row) => rowIs(row, prefix))) errors.push(err(4, `hosting.md: no "${prefix}" row`));
    }
    const colsB = header.map((h, i) => ({ h, i })).filter(({ h }) => /^Option B\b/i.test(h));
    for (const row of rows) {
      if (rowIs(row, IN_PROCESS_ROW)) continue;
      const needsUrl = URL_ROWS.some((p) => rowIs(row, p));
      for (const { h, i } of colsB) {
        const why = optionBCellError(cellOf(row, i), needsUrl);
        if (why) errors.push(err(4, `${h} cell of "${labelOf(row)}" ${why}`));
      }
    }

    // Rule 5 (FR-084): the in-process extension cells of the Option B hosts read `has` or `has not` with a URL.
    const inProcess = rows.find((row) => rowIs(row, IN_PROCESS_ROW));
    if (!inProcess) errors.push(err(5, 'hosting.md: no "In-process extension" row'));
    else {
      for (const { h, i } of colsB) {
        const cell = cellOf(inProcess, i);
        const claim = inProcessClaim(cell);
        if (NOT_VERIFIED_RE.test(cell)) errors.push(err(5, `${h} in-process extension cell reads "not verified"`));
        else if (!claim) errors.push(err(5, `${h} in-process extension cell reads neither "has" nor "has not"`));
        else if (!hasUrl(cell)) errors.push(err(5, `${h} in-process extension cell has no https URL`));
        if (claim === 'has') anyHostHas = true;
      }
    }
  }

  // Rule 6: the Q1 verdict is exactly held / overturned / open for the user, and the last names a mechanism with a
  // URL. FR-071 and FR-084 also bind here: the other five rulings read held or overturned, and Q1 cannot be held or
  // overturned while an examined host has an in-process extension mechanism.
  for (const q of RULINGS) {
    const section = sections.get(q);
    if (!section) continue;
    const verdict = section.fields.get('Verdict');
    const allowed = q === 'Q1' ? Q1_VERDICTS : OTHER_VERDICTS;
    if (verdict === undefined) {
      errors.push(err(6, `${q}: no **Verdict:**`));
      continue;
    }
    if (!allowed.includes(verdict)) {
      errors.push(err(6, `${q}: verdict "${verdict}" is not exactly one of ${allowed.map((v) => `"${v}"`).join(', ')}`));
      continue;
    }
    if (q !== 'Q1') continue;
    if (verdict === 'open for the user') {
      const mechanism = section.fields.get('Mechanism') ?? '';
      if (mechanism.trim() === '' || isPending(mechanism)) errors.push(err(6, 'Q1: "open for the user" names no mechanism'));
      else if (!hasUrl(mechanism)) errors.push(err(6, 'Q1: the mechanism of "open for the user" has no https URL'));
    } else if (anyHostHas) {
      errors.push(err(6, `Q1: verdict "${verdict}" while an Option B host has an in-process extension (FR-084)`));
    }
  }

  // Rule 9: each required R-id and ruling has its own section citing a P1-NN entry that exists.
  for (const id of REQUIRED_IDS) {
    const section = sections.get(id);
    if (!section) {
      errors.push(err(9, `hosting.md: ${id} is absent`));
      continue;
    }
    const cited = (section.body.match(P1_RE) ?? []).filter((p) => entryIds.has(p));
    if (cited.length === 0) errors.push(err(9, `hosting.md: ${id} cites no P1-NN entry`));
  }
  return errors;
}

/**
 * All errors of the records, as [{ rule, message }] ordered by rule. Each accepted P3 pending value is pushed to
 * `accepted` as { id, field, value }; with `final` no pending value is accepted.
 */
export function checkRecords({
  resultsText, hostingText, lanesText = '', ciText = '', repoRoot = DEFAULT_REPO, final = false, accepted = [],
}) {
  const results = parseResults(resultsText);
  const hosting = parseHosting(hostingText);
  const ctx = { lanes: parseLanes(lanesText), jobs: parseCiJobs(ciText), final };
  const errors = [
    ...checkResults(results), ...checkHosting(hosting, results, repoRoot), ...checkP3(results, ctx, accepted),
  ];
  return errors.sort((a, b) => a.rule - b.rule);
}

export function checkRecordFiles({
  resultsPath, hostingPath, lanesPath, ciPath, repoRoot = DEFAULT_REPO, final = false, accepted = [],
}) {
  return checkRecords({
    resultsText: fs.readFileSync(resultsPath, 'utf8'),
    hostingText: fs.readFileSync(hostingPath, 'utf8'),
    lanesText: fs.readFileSync(lanesPath ?? path.join(repoRoot, ...LANES_REL), 'utf8'),
    ciText: fs.readFileSync(ciPath ?? path.join(repoRoot, ...CI_REL), 'utf8'),
    repoRoot,
    final,
    accepted,
  });
}

// ---------------------------------------------------------------------------------------------------------------------
// Fixtures: one passing pair, then plan §7's failing fixtures (a) to (y) (g passes), then extra cases. Each failing
// fixture differs from the passing pair in one place and fails one rule once. URLs are joined from fragments.

const j = (...parts) => parts.join('');
const url = (rest) => j('https:', '//', 'docs.example.org/', rest);
const SDK_CITATION = 'extern/vst3sdk/public.sdk/source/vst/hosting/plugprovider.h:47';

const ENV = j('commit SHA: 0123abcd4567; module: build/windows-x64-release/VST3/Release/Fixture.vst3, 5228544 bytes, ',
  'mtime 2026-12-13 13:42; class ID: 00112233445566778899AABBCCDDEEFF; plugin version: 0.1.0; ',
  'Windows build: 10.0.26200; tools: node v24.23.0');

function baseEntry(id) {
  const nn = id.slice(3);
  const fields = {
    Question: 'R1 (FR-010)',
    Procedure: `node apps/krate-demo/probes/driver/run-headless.mjs --only p1-${nn}`,
    Environment: ENV,
    Records: `specs/krate-demo/probes/records/${id}/result.json`,
    Result: '3 of 3 checks met',
    Answer: `Met by the run recorded in ${id}.`,
  };
  if (id === 'P1-02' || id === 'P1-20') {
    fields.Records = `specs/krate-demo/probes/records/L5/p1-${nn}-timing.json`;
    fields.Result = 'median 0.41 ms, p99 0.93 ms, max 1.20 ms';
  }
  if (id === 'P1-09' || id === 'P1-16') {
    fields.Answer = `Measured in ${id}.\n  The route is documented at ${url(`route-${nn}`)} (version 1.2).`;
  }
  return fields;
}

function baseP3Entry(id) {
  return {
    Question: 'FR-019 (specs/krate-demo-phase3/spec.md)',
    Procedure: `build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe "KrateDemoFixture_Case${id.slice(3)}"`,
    Environment: ENV,
    Records: `specs/krate-demo/probes/records/${id}/result.json`,
    Result: '2 of 2 rows met',
    Answer: `Met by the run recorded in ${id}.`,
  };
}

function renderResults(edit = {}, order = ENTRY_IDS) {
  const out = ['# Krate Demo probe results', '', 'Fixture of the T004 layout.', ''];
  for (const id of order) {
    let fields = id.startsWith('P3-') ? baseP3Entry(id) : baseEntry(id);
    if (edit[id] !== undefined) fields = edit[id] === null ? null : edit[id](fields);
    if (fields === null) continue;
    out.push(`### ${id} — Subject ${id.slice(3)}`);
    for (const label of FIELDS) if (fields[label] !== undefined) out.push(`- **${label}:** ${fields[label]}`);
    out.push('');
  }
  return out.join('\n');
}

// The lane register's headings (T133) and ci.yml's shape, with the Windows jobs FR-077 names.
const BASE_LANES = ['# Phase 3 lanes', '', '## Lane W: window', '', '## Lane T: timing', '', '## Lane P: Profundum', '',
  '## Lane CI: Windows CI', '', '## Order and stop rule', ''].join('\n');
const BASE_CI = ['name: CI', 'on:', '  push:', '    branches: [main]', 'jobs:', '  build-windows:',
  '    runs-on: windows-2022', '  test-windows:', '    runs-on: windows-2022', '  presentation-windows:',
  '    runs-on: windows-2022', ''].join('\n');

const RESEARCH_IDS = ['R1','R2', 'R3', 'R4', 'R5', 'R6', 'R7', 'R8', 'R9', 'R10', 'R14', 'R15', 'R26', 'R27'];

function baseHosting() {
  const docB = (host, topic) => url(`${host}/${topic}`);
  const row = (label, a, reaper, carla) => [label, a, reaper, carla];
  return {
    header: ['Criterion', 'Option A: dedicated host', 'Option B: REAPER', 'Option B: Carla'],
    rows: [
      row('VST3 support and licensing', 'P1-01', `${docB('reaper', 'vst3')} (REAPER 7.28)`, `${docB('carla', 'vst3')} (Carla 2.5.9)`),
      row('Platform support (Windows only)', `${SDK_CITATION}`,
        'not verified: the documentation is silent', `${docB('carla', 'platforms')} (Carla 2.5.9)`),
      row('Parameter automation / control access', 'P1-03', `${docB('reaper', 'reascript')} (REAPER 7.28)`,
        `${docB('carla', 'osc')} (Carla 2.5.9)`),
      row('MIDI injection', 'P1-07', `${docB('reaper', 'midi')} (REAPER 7.28)`, `${docB('carla', 'midi')} (Carla 2.5.9)`),
      row('Plugin state / preset loading', 'P1-10, P1-11', `${docB('reaper', 'state')} (REAPER 7.28)`,
        `${docB('carla', 'state')} (Carla 2.5.9)`),
      row('Audio routing and capture', 'P1-08', `${docB('reaper', 'render')} (REAPER 7.28)`,
        'not verified: the documentation is closed here'),
      row('Window management', 'P1-13', `${docB('reaper', 'windows')} (REAPER 7.28)`, `${docB('carla', 'ui')} (Carla 2.5.9)`),
      row('Headless or unattended operation', 'P1-19', `${docB('reaper', 'batch')} (REAPER 7.28)`,
        `${docB('carla', 'headless')} (Carla 2.5.9)`),
      row('Stability and maintainability', 'P1-22', `${docB('reaper', 'about')} (REAPER 7.28)`,
        `${docB('carla', 'about')} (Carla 2.5.9)`),
      row('Ease of automated testing', `P1-21; ${url('vst3/hosting')} (VST3 SDK 3.7.12)`,
        `${docB('reaper', 'cli')} (REAPER 7.28)`, `${docB('carla', 'cli')} (Carla 2.5.9)`),
      row('Addendum: invoke the Presentation API', 'P1-04', `${docB('reaper', 'ext')} (REAPER 7.28)`,
        `${docB('carla', 'ext')} (Carla 2.5.9)`),
      row('In-process extension (FR-084)', 'P1-24', `has not, ${docB('reaper', 'extensions')} (REAPER 7.28)`,
        `has not, ${docB('carla', 'source-at-v2.5.9')}`),
    ],
    research: Object.fromEntries(RESEARCH_IDS.map((r) => [r, `Answered by P1-01 and P1-03.`])),
    rulings: {
      Q1: { Verdict: 'held', Evidence: 'P1-04, P1-24', Mechanism: 'not used: the verdict is held' },
      Q2: { Verdict: 'held', Evidence: 'P1-03' },
      Q3: { Verdict: 'held', Evidence: 'P1-01' },
      Q5: { Verdict: 'held', Evidence: 'P1-22' },
      Q12: { Verdict: 'overturned', Evidence: 'P1-14, P1-15' },
      Q15: { Verdict: 'held', Evidence: 'P1-12' },
    },
  };
}

function renderHosting(h) {
  const out = ['# Hosting decision record — Krate Demo Phase 1', '', '## Criteria (plan §7.1)', ''];
  out.push(`| ${h.header.join(' | ')} |`, `|${h.header.map(() => '---').join('|')}|`);
  for (const row of h.rows) out.push(`| ${row.join(' | ')} |`);
  out.push('', '## Research questions', '');
  for (const [id, body] of Object.entries(h.research)) out.push(`### ${id}`, '', body, '');
  out.push('## Rulings', '');
  for (const [id, fields] of Object.entries(h.rulings)) {
    out.push(`### ${id}`, '');
    for (const [label, value] of Object.entries(fields)) out.push(`**${label}:** ${value}`, '');
  }
  out.push('## Assumptions D1 to D4', '');
  for (const d of ['D1', 'D2', 'D3', 'D4']) out.push(`- **${d}:** held (P1-08)`);
  return `${out.join('\n')}\n`;
}

const rowIndex = (h, prefix) => h.rows.findIndex((r) => r[0].toLowerCase().startsWith(prefix.toLowerCase()));
const setCell = (h, prefix, column, value) => {
  h.rows[rowIndex(h, prefix)][h.header.indexOf(column)] = value;
  return h;
};
const dropColumn = (h, column) => {
  const i = h.header.indexOf(column);
  h.header.splice(i, 1);
  for (const row of h.rows) row.splice(i, 1);
  return h;
};
const OA = 'Option A: dedicated host';
const REAPER = 'Option B: REAPER';
const CARLA = 'Option B: Carla';
const withField = (label, value) => (fields) => ({ ...fields, [label]: value });

export const FIXTURES = [
  { id: 'pass', rule: null, why: 'the passing pair meets all nine rules' },
  // rule 1
  { id: 'a', rule: 1, mentions: 'P1-17', why: 'P1-17 missing', results: { 'P1-17': null } },
  {
    id: 'b', rule: 1, mentions: '**Environment:**', why: 'an entry without **Environment:**',
    results: { 'P1-05': (f) => { const { Environment: _, ...rest } = f; return rest; } },
  },
  // rule 2
  {
    id: 'c', rule: 2, mentions: 'class ID', why: 'an Environment without `class ID:`',
    results: { 'P1-06': withField('Environment', ENV.replace(/class ID: [0-9A-F]+; /, '')) },
  },
  {
    id: 'c2', rule: 2, mentions: 'class ID', why: 'a class ID that is not 32 hex digits ("not recorded" is no value, FR-006)',
    results: { 'P1-20': withField('Environment', ENV.replace(/class ID: [0-9A-F]+; /, 'class ID: not recorded by ipc-probe.mjs (env.json null); ')) },
  },
  {
    id: 'c3', rule: 2, mentions: 'plugin version', why: 'a plugin version that is not a dotted version number (FR-006)',
    results: { 'P1-21': withField('Environment', ENV.replace(/plugin version: [0-9.]+; /, 'plugin version: not reported by ipc-probe.mjs; ')) },
  },
  {
    id: 'c4', rule: null, why: 'a documentation entry may read "n/a: documentation entry" for class ID and plugin version',
    results: { 'P1-09': withField('Environment', ENV.replace(/class ID: [0-9A-F]+; plugin version: [0-9.]+; /,
      'class ID: n/a: documentation entry; plugin version: n/a: documentation entry; ')) },
  },
  {
    id: 'c5', rule: 2, mentions: 'Windows build', why: 'a Windows build that is not a build number ("not recorded" is no value, FR-006)',
    results: { 'P1-13': withField('Environment', ENV.replace('Windows build: 10.0.26200', 'Windows build: not recorded by lane L1')) },
  },
  {
    id: 'c6', rule: 2, mentions: 'module', why: 'a module without its size and mtime (FR-006: path, size and mtime)',
    results: { 'P1-23': withField('Environment', ENV.replace(/, 5228544 bytes, mtime 2026-12-13 13:42/,
      ' (binary size, mtime and SHA-256 not recorded by lane L1)')) },
  },
  {
    id: 'c7', rule: 2, mentions: 'tools', why: 'tools without the node version (FR-006: every external tool used)',
    results: { 'P1-13': withField('Environment', ENV.replace('tools: node v24.23.0', 'tools: spike.exe, node version not recorded by lane L1')) },
  },
  // rule 3
  { id: 'd', rule: 3, mentions: 'MIDI injection', why: 'an uncited Option A cell', hosting: (h) => setCell(h, 'MIDI', OA, 'yes, it works') },
  {
    id: 'e', rule: 3, mentions: 'not verified', why: 'an Option A cell reading "not verified"',
    hosting: (h) => setCell(h, 'Window', OA, 'not verified: no window lane has run yet'),
  },
  {
    id: 'f', rule: 3, mentions: 'plugins/nope/missing.cpp:12', why: 'an Option A cell citing a file that does not exist',
    hosting: (h) => setCell(h, 'Stability', OA, 'plugins/nope/missing.cpp:12'),
  },
  {
    id: 'g', rule: null, why: 'an Option A cell citing only an existing repo file:line passes',
    hosting: (h) => setCell(h, 'Stability', OA, SDK_CITATION),
  },
  // rule 4
  { id: 'h', rule: 4, mentions: 'Option B: REAPER', why: 'no `Option B: REAPER` column', hosting: (h) => dropColumn(h, REAPER) },
  { id: 'i', rule: 4, mentions: 'Option B: Carla', why: 'no `Option B: Carla` column', hosting: (h) => dropColumn(h, CARLA) },
  {
    id: 'j', rule: 4, mentions: 'Platform support', why: 'an Option B "not verified" with no reason',
    hosting: (h) => setCell(h, 'Platform support', REAPER, 'not verified'),
  },
  {
    id: 'k', rule: 4, mentions: 'Audio routing', why: 'an Option B "not verified: too short" (under 3 words)',
    hosting: (h) => setCell(h, 'Audio routing', CARLA, 'not verified: too short'),
  },
  {
    id: 'l', rule: 4, mentions: 'Parameter automation', why: 'a REAPER Parameter automation cell with no URL',
    hosting: (h) => setCell(h, 'Parameter automation', REAPER, 'ReaScript sets FX parameters (REAPER 7.28)'),
  },
  // rule 5
  {
    id: 'm', rule: 5, mentions: 'no https URL', why: 'an in-process extension cell with no URL',
    hosting: (h) => setCell(h, 'In-process', REAPER, 'has not (REAPER 7.28)'),
  },
  {
    id: 'n', rule: 5, mentions: 'not verified', why: 'an in-process extension cell reading "not verified"',
    hosting: (h) => setCell(h, 'In-process', CARLA, `not verified: the source is unclear, ${url('carla/src')}`),
  },
  // rule 6
  {
    id: 'o', rule: 6, mentions: 'probably held', why: 'a Q1 verdict "probably held"',
    hosting: (h) => { h.rulings.Q1.Verdict = 'probably held'; return h; },
  },
  {
    id: 'p', rule: 6, mentions: 'names no mechanism', why: '"open for the user" with no mechanism',
    hosting: (h) => { h.rulings.Q1 = { Verdict: 'open for the user', Evidence: 'P1-24', Mechanism: 'pending' }; return h; },
  },
  {
    id: 'q', rule: 6, mentions: 'no https URL', why: '"open for the user" with a mechanism and no URL',
    hosting: (h) => {
      h.rulings.Q1 = { Verdict: 'open for the user', Evidence: 'P1-24', Mechanism: 'a native extension in the host process' };
      return h;
    },
  },
  // rule 7
  {
    id: 'r', rule: 7, mentions: 'P1-09', why: 'an uncited sentence-ending line in P1-09',
    results: { 'P1-09': (f) => ({ ...f, Answer: `${f.Answer}\n  The loopback route needs no driver.` }) },
  },
  {
    id: 's', rule: 7, mentions: 'P1-16', why: 'an uncited sentence-ending line in P1-16',
    results: { 'P1-16': (f) => ({ ...f, Result: 'Direct capture keeps every frame.' }) },
  },
  // rule 8
  {
    id: 't', rule: 8, mentions: 'P1-02', why: 'a P1-02 figure marked "provisional"',
    results: { 'P1-02': (f) => ({ ...f, Result: 'median 0.41 ms (provisional), p99 0.93 ms' }) },
  },
  {
    id: 'u', rule: 8, mentions: 'P1-20', why: 'a P1-20 figure marked "provisional"',
    results: { 'P1-20': (f) => ({ ...f, Result: 'echo median 85 us, provisional' }) },
  },
  {
    id: 'v', rule: 8, mentions: 'records/L5/', why: 'a P1-20 Records field naming a path outside records/L5/',
    results: { 'P1-20': withField('Records', 'specs/krate-demo/probes/records/P1-20/ipc.json') },
  },
  // rule 9
  { id: 'w', rule: 9, mentions: 'R14', why: 'R14 absent from hosting.md', hosting: (h) => { delete h.research.R14; return h; } },
  {
    id: 'x', rule: 9, mentions: 'R3', why: 'R3 present with no P1-NN',
    hosting: (h) => { h.research.R3 = 'Answered by the SDK documentation.'; return h; },
  },
  {
    id: 'y', rule: 9, mentions: 'Q12', why: 'the Q12 ruling present with no P1-NN',
    hosting: (h) => { h.rulings.Q12.Evidence = 'the capture lanes'; return h; },
  },
  // Extra cases beyond plan §7's list.
  {
    id: 'pending-field', rule: 1, mentions: 'pending', why: 'a field still reading `pending: <producer>`',
    results: { 'P1-05': withField('Answer', 'pending: L2') },
  },
  {
    id: 'pending-env', rule: 2, mentions: 'Windows build', why: 'an Environment sub-field still reading `pending`',
    results: { 'P1-03': withField('Environment', ENV.replace('Windows build: 10.0.26200', 'Windows build: pending')) },
  },
  {
    id: 'dead-entry', rule: 3, mentions: 'P1-99', why: 'an Option A cell citing an entry that does not exist',
    hosting: (h) => setCell(h, 'Window', OA, 'P1-99'),
  },
  {
    id: 'q2-verdict', rule: 6, mentions: 'Q2', why: 'a Q2 verdict that is neither held nor overturned',
    hosting: (h) => { h.rulings.Q2.Verdict = 'pending'; return h; },
  },
  {
    id: 'q1-open-ok', rule: null, why: '"open for the user" naming a mechanism with its URL, a host that has one, passes',
    hosting: (h) => {
      setCell(h, 'In-process', REAPER, `has: native extensions load into the host process, ${url('reaper/extensions')}`);
      h.rulings.Q1 = {
        Verdict: 'open for the user', Evidence: 'P1-24',
        Mechanism: `REAPER native extension (${url('reaper/extensions')}); it would need the plugin's controller`,
      };
      return h;
    },
  },
  {
    id: 'q1-held-but-has', rule: 6, mentions: 'in-process extension', why: 'Q1 held while an Option B host has an in-process extension',
    hosting: (h) => setCell(h, 'In-process', CARLA, `has, ${url('carla/plugin-api')} (Carla 2.5.9)`),
  },
  // Phase 3, FR-078's eight self-test cases (plan §3.12, task T140): rules 10 to 12. `accepts` lists the accepted
  // pending values a passing fixture prints; `final` runs the check as `--final`.
  {
    id: 'p3-valid', rule: null, why: 'a valid P3 entry (a Result continued on indented lines)',
    results: { 'P3-04': withField('Result', 'checkedDelta 3, violationDelta 0\n  over 12 DS7 cases, all in mode default') },
  },
  {
    id: 'p3-missing-field', rule: 10, mentions: '**Records:**', why: 'a P3 entry without **Records:**',
    results: { 'P3-05': (f) => { const { Records: _, ...rest } = f; return rest; } },
  },
  {
    id: 'p3-out-of-order', rule: 12, mentions: 'P3-02', why: 'P3-02 written after P3-03',
    order: ENTRY_IDS.map((id) => (id === 'P3-02' ? 'P3-03' : id === 'P3-03' ? 'P3-02' : id)),
  },
  {
    id: 'p3-lane-pending', rule: null, why: 'a `pending: lane T` value with lane T registered in lanes.md is accepted',
    results: { 'P3-06': withField('Result', 'pending: lane T') }, accepts: ['P3-06 Result pending: lane T'],
  },
  {
    id: 'p3-unknown-lane', rule: 10, mentions: 'lane W', why: 'a `pending: lane W` value with no lane W in lanes.md',
    results: { 'P3-08': withField('Answer', 'pending: lane W') },
    lanes: (text) => text.replace('## Lane W: window\n', ''),
  },
  {
    id: 'p3-ci-non-ci-row', rule: 10, mentions: 'non-CI row', why: 'a `pending: CI <job>` value on a field that is no CI row',
    results: { 'P3-05': withField('Result', 'pending: CI build-windows') },
  },
  {
    id: 'p3-ci-unknown-job', rule: 10, mentions: 'imaginary-legs', why: 'a `pending: CI <job>` naming a job not in ci.yml',
    results: { 'P3-12': withField('Records', 'pending: CI imaginary-legs') },
  },
  {
    id: 'p3-final-rejects-pending', rule: 10, mentions: '--final', final: true,
    why: '`--final` rejects the `pending: lane T` value the default mode accepts',
    results: { 'P3-06': withField('Result', 'pending: lane T') },
  },
  // Extra P3 cases.
  {
    id: 'p3-ci-pending', rule: null, why: 'P3-12 Records and Result pending on ci.yml jobs (the CI rows) are accepted',
    results: { 'P3-12': (f) => ({ ...f, Records: 'pending: CI presentation-windows', Result: 'pending: CI build-windows' }) },
    accepts: ['P3-12 Records pending: CI presentation-windows', 'P3-12 Result pending: CI build-windows'],
  },
  {
    id: 'p3-ci-on-key', rule: 10, mentions: 'push', why: 'a `pending: CI push` names a key under `on:`, not a job',
    results: { 'P3-12': withField('Result', 'pending: CI push') },
  },
  {
    id: 'p3-lane-not-tpw', rule: 10, mentions: 'neither', why: 'a `pending: lane CI` value (lanes T, P, W only)',
    results: { 'P3-07': withField('Result', 'pending: lane CI') },
  },
  {
    id: 'p3-free-pending', rule: 10, mentions: 'neither', why: 'a `pending: T141` value names no lane and no CI job',
    results: { 'P3-02': withField('Answer', 'pending: T141') },
  },
  {
    id: 'p3-missing-entry', rule: 10, mentions: 'P3-09', why: 'P3-09 missing', results: { 'P3-09': null },
  },
  {
    id: 'p3-unregistered', rule: 10, mentions: 'P3-16', why: 'an entry P3-16 not registered in ENTRY_IDS',
    order: [...ENTRY_IDS, 'P3-16'],
  },
  {
    id: 'p3-before-p1', rule: 12, mentions: 'P1-25', why: 'P3-01 written before P1-25',
    order: ENTRY_IDS.map((id) => (id === 'P1-25' ? 'P3-01' : id === 'P3-01' ? 'P1-25' : id)),
  },
  {
    id: 'p3-env', rule: 11, mentions: 'class ID', why: 'a filled P3 Environment without `class ID:`',
    results: { 'P3-10': withField('Environment', ENV.replace(/class ID: [0-9A-F]+; /, '')) },
  },
  {
    id: 'p3-env-pending', rule: null, why: 'a P3 Environment reading `pending: lane W` skips the sub-field rule',
    results: { 'P3-11': withField('Environment', 'pending: lane W') }, accepts: ['P3-11 Environment pending: lane W'],
  },
];

/** The { resultsText, hostingText, lanesText, ciText } of a fixture. */
export function fixtureTexts(fixture) {
  const h = baseHosting();
  return {
    resultsText: renderResults(fixture.results ?? {}, fixture.order),
    hostingText: renderHosting(fixture.hosting ? fixture.hosting(h) : h),
    lanesText: fixture.lanes ? fixture.lanes(BASE_LANES) : BASE_LANES,
    ciText: BASE_CI,
  };
}

/** Runs FIXTURES; returns the failures as strings (empty = pass). */
export function selfTest({ repoRoot = DEFAULT_REPO } = {}) {
  const failures = [];
  for (const fixture of FIXTURES) {
    const accepted = [];
    const errors = checkRecords({ ...fixtureTexts(fixture), repoRoot, final: Boolean(fixture.final), accepted });
    const shown = accepted.map((a) => `${a.id} ${a.field} ${a.value}`);
    const ok = fixture.rule === null
      ? errors.length === 0 && JSON.stringify(shown) === JSON.stringify(fixture.accepts ?? [])
      : errors.length === 1 && errors[0].rule === fixture.rule && errors[0].message.includes(fixture.mentions);
    if (!ok) failures.push(`fixture ${fixture.id} (${fixture.why}): got ${JSON.stringify({ errors, accepted: shown })}`);
  }
  return failures;
}

// ---------------------------------------------------------------------------------------------------------------------
// CLI

export function parseArgs(argv) {
  let repoRoot = DEFAULT_REPO;
  let resultsPath = null;
  let hostingPath = null;
  let lanesPath = null;
  let ciPath = null;
  let runSelfTest = false;
  let final = false;
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--self-test') runSelfTest = true;
    else if (a === '--final') final = true;
    else if (['--results', '--hosting', '--lanes', '--ci', '--repo'].includes(a) && i + 1 < argv.length) {
      const value = path.resolve(argv[++i]);
      if (a === '--results') resultsPath = value;
      else if (a === '--hosting') hostingPath = value;
      else if (a === '--lanes') lanesPath = value;
      else if (a === '--ci') ciPath = value;
      else repoRoot = value;
    } else return { error: `unknown or incomplete argument: ${a}` };
  }
  return {
    repoRoot,
    resultsPath: resultsPath ?? path.join(repoRoot, ...RESULTS_REL),
    hostingPath: hostingPath ?? path.join(repoRoot, ...HOSTING_REL),
    lanesPath: lanesPath ?? path.join(repoRoot, ...LANES_REL),
    ciPath: ciPath ?? path.join(repoRoot, ...CI_REL),
    selfTest: runSelfTest,
    final,
  };
}

const USAGE = 'usage: node check-records.mjs [--self-test] [--final] [--results <file>] [--hosting <file>] '
  + '[--lanes <file>] [--ci <file>] [--repo <root>]';

function main(argv) {
  const args = parseArgs(argv);
  if (args.error) {
    console.error(`${USAGE} (${args.error})`);
    return 2;
  }
  if (args.selfTest) {
    const failures = selfTest({ repoRoot: args.repoRoot });
    for (const f of failures) console.log(`self-test FAIL ${f}`);
    console.log(`check-records self-test: ${FIXTURES.length - failures.length}/${FIXTURES.length} ok`);
    return failures.length === 0 ? 0 : 1;
  }
  let errors;
  const accepted = [];
  try {
    errors = checkRecordFiles({ ...args, accepted });
  } catch (e) {
    console.error(`check-records: cannot read the records: ${e.message}`);
    return 2;
  }
  for (const a of accepted) console.log(`ACCEPTED-PENDING ${a.id} ${a.field} ${a.value}`);
  for (const e of errors) console.log(`rule ${e.rule}: ${e.message}`);
  console.log(`check-records: ${errors.length} error(s), ${accepted.length} accepted pending`);
  return errors.length === 0 ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = main(process.argv.slice(2));
}
