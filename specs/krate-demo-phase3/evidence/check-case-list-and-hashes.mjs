// SC-002 case list and SC-022 hashes (specs/krate-demo-phase3 tasks.md T016, plan §7.4, binding).
//   node check-case-list-and-hashes.mjs --cases     lists krate_demo_fixture_tests twice (--list-tests, then
//        --list-tests "[.]"; listings only, no case runs), takes the union and requires every FR-053 case name
//   node check-case-list-and-hashes.mjs --hashes    requires the P3-01 entry of specs/krate-demo/probes/results.md to
//        list every file of records/P3-01/candidates/ with the SHA-256 of its bytes on disk, and nothing else
//   node check-case-list-and-hashes.mjs --self-test both checks on seeded inputs in a temp directory it removes
// --cases and --hashes may be given together; each appends its result lines to sc-002-022-checks.txt beside this
// script. Exit 0 only when every check holds. Reads no stdin, asks nothing.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { REPO_ROOT, sha256File } from './lane-common.mjs';

const FIXTURE_TESTS_EXE = path.join(REPO_ROOT, 'build', 'krate-demo-probes', 'bin', 'Release', 'krate_demo_fixture_tests.exe');
const RESULTS_MD = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'results.md');
const CANDIDATES_DIR = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records', 'P3-01', 'candidates');
const OUT_FILE = path.join(REPO_ROOT, 'specs', 'krate-demo-phase3', 'evidence', 'sc-002-022-checks.txt');

// The plan §7.1 table's case names, without the stage-2-only KrateDemoFixture_TransportCandidateB / _C.
export const REQUIRED_CASES = [
  'KrateDemoFixture_DiscoverAndNegotiateThroughBundle',
  'KrateDemoFixture_BundleLocatorRefusesSystemRoots',
  'KrateDemoFixture_ProfundumNotSupported',
  'KrateDemoFixture_TransportChecks',
  'KrateDemoFixture_GatedSchemaHasFiveElements',
  'KrateDemoFixture_SchemaStableWithAndWithoutEditor',
  'KrateDemoFixture_SchemaValidatesAgainstHelpers',
  'KrateDemoFixture_StateEqualsViews',
  'KrateDemoFixture_CompleteState',
  'KrateDemoFixture_SetStateAllOrNothing',
  'KrateDemoFixture_ResetToDefaults',
  'KrateDemoFixture_VisibilityAndTabSwitch',
  'KrateDemoFixture_NoOpSuccess',
  'KrateDemoFixture_EventEmission',
  'KrateDemoFixture_EventsOnUiThreadOnly',
  'KrateDemoFixture_ErrorPrecedence',
  'KrateDemoFixture_CompletedAfterApplied',
  'KrateDemoFixture_TimeoutPath',
  'KrateDemoFixture_CancelPath',
  'KrateDemoFixture_FailurePaths',
  'KrateDemoFixture_OperationRecords',
  'KrateDemoFixture_PendingLimit',
  'KrateDemoFixture_QueriesFromSnapshot',
  'KrateDemoFixture_NestedDrainDuringApply',
  'KrateDemoFixture_UiThreadDispatch',
  'KrateDemoFixture_UiThreadCheckDetectsViolation',
  'KrateDemoFixture_AudioThreadTakesNoPresentationLock',
  'KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition',
  'KrateDemoFixture_AutomationDuringPresentation', // named explicitly by SC-002
  'KrateDemoFixture_PresentationDoesNotChangeParameters',
  'KrateDemoFixture_SinkReentryRejected', // named explicitly by SC-002
  'KrateDemoFixture_EndToEndThroughTransport',
  'KrateDemoFixture_EditorUnavailable',
  'KrateDemoFixture_EditorDestructionCancels',
  'KrateDemoFixture_OperationIdsAcrossEditors',
  'KrateDemoFixture_ShutdownResolves',
  'KrateDemoFixture_StateRestorationRoundTrip',
  'KrateDemoFixture_DestroyDuringRequests',
  'KrateDemoFixture_TimerDrivenCompletionWin32',
  'KrateDemoFixture_PopupRealisations',
  'KrateDemoFixture_PresentationDoesNotDelayProcess',
];

// ---- checks (pure: inputs in, { ok, lines } out) ----

// Catch2's console listing prints each name on its own line, indented by two spaces
// (catch_reporter_helpers.cpp:258, defaultListTests); every trimmed line is a candidate name.
export function checkCaseNames(listings, required = REQUIRED_CASES) {
  const listed = new Set();
  for (const text of listings) for (const line of text.split(/\r?\n/)) listed.add(line.trim());
  const missing = required.filter((n) => !listed.has(n));
  const lines = [`${required.length - missing.length} of ${required.length} FR-053 case names listed`];
  for (const n of missing) lines.push(`MISSING ${n}`);
  return { ok: missing.length === 0, lines };
}

// The P3-01 entry's Records field: every `candidates/<file>` it names, with the first SHA-256 that follows it on the
// same line before another candidates/ path. Returns { error } or { files: [{ name, sha256 | null }] }.
export function parseCandidateHashes(resultsText) {
  const lines = resultsText.split(/\r?\n/);
  const start = lines.findIndex((l) => /^###\s+P3-01\s*[—–-]/.test(l));
  if (start < 0) return { error: 'results.md has no ### P3-01 entry' };
  let end = lines.findIndex((l, i) => i > start && /^###\s/.test(l));
  if (end < 0) end = lines.length;
  const entry = lines.slice(start + 1, end);
  // A field runs from its `- **<Field>:**` line to the next field line (results.md:3-11).
  const recStart = entry.findIndex((l) => l.startsWith('- **Records:**'));
  if (recStart < 0) return { error: 'P3-01 has no Records field' };
  let recEnd = entry.findIndex((l, i) => i > recStart && /^- \*\*[^*]+:\*\*/.test(l));
  if (recEnd < 0) recEnd = entry.length;
  const files = [];
  const re = /candidates[\\/]([A-Za-z0-9_.-]+)((?:(?!candidates[\\/]).)*)/g;
  for (const line of entry.slice(recStart, recEnd)) {
    for (const m of line.matchAll(re)) {
      const hash = /\b([0-9a-fA-F]{64})\b/.exec(m[2]);
      files.push({ name: m[1], sha256: hash ? hash[1].toLowerCase() : null });
    }
  }
  return { files };
}

export function checkCandidateHashes(resultsFile, candidatesDir) {
  const parsed = parseCandidateHashes(fs.readFileSync(resultsFile, 'utf8'));
  if (parsed.error) return { ok: false, lines: [parsed.error] };
  if (parsed.files.length === 0) return { ok: false, lines: ['P3-01 Records lists no candidates/ file'] };
  const lines = [];
  let ok = true;
  const listed = new Map();
  for (const f of parsed.files) {
    if (listed.has(f.name) && listed.get(f.name) !== f.sha256) {
      ok = false;
      lines.push(`CONFLICT ${f.name} is listed with two different hashes`);
    }
    listed.set(f.name, f.sha256);
  }
  for (const [name, wanted] of listed) {
    const file = path.join(candidatesDir, name);
    if (wanted === null) {
      ok = false;
      lines.push(`NO-HASH ${name} is listed without a SHA-256`);
    } else if (!fs.existsSync(file)) {
      ok = false;
      lines.push(`MISSING ${name} is listed but not in ${candidatesDir}`);
    } else {
      const actual = sha256File(file);
      if (actual === wanted) lines.push(`EQUAL ${name} ${actual}`);
      else {
        ok = false;
        lines.push(`DIFFERS ${name} listed ${wanted}, on disk ${actual}`);
      }
    }
  }
  const onDisk = fs.existsSync(candidatesDir) ? fs.readdirSync(candidatesDir, { withFileTypes: true }) : [];
  for (const d of onDisk) {
    if (!listed.has(d.name)) {
      ok = false;
      lines.push(`UNLISTED ${d.name}${d.isDirectory() ? '/' : ''} is in ${candidatesDir} but not in P3-01`);
    }
  }
  return { ok, lines };
}

// ---- running ----

function listCases(exe) {
  if (!fs.existsSync(exe)) return { error: `${exe} not built` };
  const listings = [];
  for (const extra of [[], ['[.]']]) {
    const r = spawnSync(exe, ['--list-tests', ...extra], { encoding: 'utf8', windowsHide: true, timeout: 120000, maxBuffer: 64 << 20 });
    if (r.error || r.status === null) return { error: `${path.basename(exe)} --list-tests ${extra.join(' ')} did not finish` };
    listings.push(r.stdout);
  }
  return { listings };
}

function appendResult(outFile, mode, result) {
  const stamp = new Date().toISOString();
  const body = [`[${stamp}] ${mode}: ${result.ok ? 'PASS' : 'FAIL'}`, ...result.lines.map((l) => `  ${l}`)].join('\n');
  fs.mkdirSync(path.dirname(outFile), { recursive: true });
  fs.appendFileSync(outFile, `${body}\n`);
  process.stdout.write(`${body}\n`);
}

function runCases(exe, outFile) {
  const listed = listCases(exe);
  const result = listed.error ? { ok: false, lines: [listed.error] } : checkCaseNames(listed.listings);
  appendResult(outFile, '--cases (SC-002)', result);
  return result.ok;
}

function runHashes(resultsFile, candidatesDir, outFile) {
  const result = checkCandidateHashes(resultsFile, candidatesDir);
  appendResult(outFile, '--hashes (SC-022)', result);
  return result.ok;
}

// ---- self-test ----

function catchListing(names, filtered) {
  const head = filtered ? 'Matching test cases:' : 'All available test cases:';
  const body = names.map((n) => `  ${n}\n      [krate-demo][fixture]`).join('\n');
  return `${head}\n${body}\n${names.length} test cases\n\n`;
}

function selfTest() {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p3-caselist-'));
  const failures = [];
  const expect = (label, actual, wanted) => {
    if (actual !== wanted) failures.push(`${label}: expected ${wanted ? 'pass' : 'fail'}, got ${actual ? 'pass' : 'fail'}`);
  };
  try {
    // Cases: the hidden lane cases appear only in the "[.]" listing; the union must hold every name.
    const hidden = ['KrateDemoFixture_ProfundumNotSupported', 'KrateDemoFixture_PresentationDoesNotDelayProcess'];
    const visible = REQUIRED_CASES.filter((n) => !hidden.includes(n));
    expect('cases: complete union', checkCaseNames([catchListing(visible, false), catchListing(hidden, true)]).ok, true);
    const missing = visible.filter((n) => n !== 'KrateDemoFixture_SinkReentryRejected');
    expect('cases: one name missing', checkCaseNames([catchListing(missing, false), catchListing(hidden, true)]).ok, false);
    expect('cases: hidden listing absent', checkCaseNames([catchListing(visible, false), catchListing([], true)]).ok, false);
    expect('cases: empty listings', checkCaseNames(['', '']).ok, false);

    // Hashes: three candidate files (one with CRLF line endings, hashed as is) and a P3-01 entry that lists them.
    const cand = path.join(tmp, 'candidates');
    fs.mkdirSync(cand);
    fs.writeFileSync(path.join(cand, 'fixture_candidate_message.h'), '#pragma once\r\nstruct A {};\r\n');
    fs.writeFileSync(path.join(cand, 'fixture_candidate_message.cpp'), '#include "fixture_candidate_message.h"\n');
    fs.writeFileSync(path.join(cand, 'fixture_candidate_b_test.cpp'), '// b\n');
    const h = (f) => sha256File(path.join(cand, f));
    const entry = (records) => [
      '# Krate Demo probe results', '', '### P1-01 — Load', '- **Records:** `candidates/other.h` (SHA-256 ' + 'e'.repeat(64) + ')',
      '', '### P3-01 — VST3 transport choice and rejections (FR-013 to FR-019)',
      '- **Question:** FR-013', '- **Procedure:** x', '- **Environment:** x', `- **Records:** ${records}`,
      '- **Result:** the rows', '- **Answer:** (a)', '',
    ].join('\n');
    const goodRecords = '`specs/krate-demo/probes/records/P3-01/rows.jsonl`; copies:\n' +
      `  \`records/P3-01/candidates/fixture_candidate_message.h\` (SHA-256 ${h('fixture_candidate_message.h')}), ` +
      `\`records/P3-01/candidates/fixture_candidate_message.cpp\` (SHA-256 ${h('fixture_candidate_message.cpp')})\n` +
      `  \`records/P3-01/candidates/fixture_candidate_b_test.cpp\` (SHA-256 ${h('fixture_candidate_b_test.cpp')})`;
    const results = path.join(tmp, 'results.md');
    fs.writeFileSync(results, entry(goodRecords));
    expect('hashes: all listed and equal', checkCandidateHashes(results, cand).ok, true);

    fs.writeFileSync(path.join(cand, 'fixture_candidate_b_test.cpp'), '// c\n');   // one byte changed
    expect('hashes: a changed candidate byte', checkCandidateHashes(results, cand).ok, false);
    fs.writeFileSync(path.join(cand, 'fixture_candidate_b_test.cpp'), '// b\n');
    expect('hashes: restored', checkCandidateHashes(results, cand).ok, true);

    fs.writeFileSync(path.join(cand, 'fixture_candidate_b_test.cpp'), '// b\r\n');  // LF -> CRLF: bytes differ
    expect('hashes: line endings changed', checkCandidateHashes(results, cand).ok, false);
    fs.writeFileSync(path.join(cand, 'fixture_candidate_b_test.cpp'), '// b\n');

    fs.writeFileSync(path.join(cand, 'fixture_candidate_view.h'), '// unlisted\n');
    expect('hashes: an unlisted file', checkCandidateHashes(results, cand).ok, false);
    fs.rmSync(path.join(cand, 'fixture_candidate_view.h'));

    fs.rmSync(path.join(cand, 'fixture_candidate_message.cpp'));
    expect('hashes: a listed file missing', checkCandidateHashes(results, cand).ok, false);
    fs.writeFileSync(path.join(cand, 'fixture_candidate_message.cpp'), '#include "fixture_candidate_message.h"\n');

    fs.writeFileSync(results, entry(goodRecords.replace(/ \(SHA-256 [0-9a-f]{64}\)\n {2}`records\/P3-01\/candidates\/fixture_candidate_b/, '\n  `records/P3-01/candidates/fixture_candidate_b')));
    expect('hashes: a listed file without its hash', checkCandidateHashes(results, cand).ok, false);

    fs.writeFileSync(results, '# Krate Demo probe results\n\n### P1-01 — Load\n- **Records:** none\n');
    expect('hashes: no P3-01 entry', checkCandidateHashes(results, cand).ok, false);

    fs.writeFileSync(results, entry('`rows.jsonl` only'));
    expect('hashes: P3-01 lists no candidate', checkCandidateHashes(results, cand).ok, false);
  } catch (e) {
    failures.push(`threw: ${e.message}`);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
  if (failures.length > 0) {
    for (const f of failures) process.stderr.write(`self-test FAIL ${f}\n`);
    return false;
  }
  process.stdout.write('self-test PASS (cases: 4, hashes: 9)\n');
  return true;
}

// ---- CLI ----

const args = process.argv.slice(2);
const known = new Set(['--cases', '--hashes', '--self-test']);
if (args.length === 0 || args.some((a) => !known.has(a)) || (args.includes('--self-test') && args.length > 1)) {
  process.stderr.write('usage: check-case-list-and-hashes.mjs --cases | --hashes | --cases --hashes | --self-test\n');
  process.exit(2);
}
let ok = true;
if (args.includes('--self-test')) ok = selfTest();
if (args.includes('--cases')) ok = runCases(FIXTURE_TESTS_EXE, OUT_FILE) && ok;
if (args.includes('--hashes')) ok = runHashes(RESULTS_MD, CANDIDATES_DIR, OUT_FILE) && ok;
process.exitCode = ok ? 0 : 1;
