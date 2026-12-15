// Lane T: clang-tidy on the changed files (specs/krate-demo-phase2, task T021; plan §10 row T; SC-017).
// Agent-run since 6cba26e9 (the phase gate runs clang-tidy itself). Before running it, confirm that no build or gate is running.
//
//   node specs/krate-demo-phase2/evidence/lane-t-tidy.js
//
// Run it from a VS Developer Command Prompt (or a shell with the MSVC environment): the windows-ninja preset uses the
// Ninja generator with MSVC (CMakePresets.json, preset "windows-ninja": "Run from VS Developer Command Prompt.").
//
// Steps, stopping at the first failure:
//   1. "C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja  (refreshes compile_commands.json, so a stale
//      database cannot skip the new TUs or analyse old flags: plan §12 risk row).
//   2. Reads build/windows-ninja/compile_commands.json and fails, naming the file, if either new TU has no entry.
//   3. pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base dec15f20
//      with its output captured. Fails on: an analysed list lacking either TU, "Nothing changed", a skip /
//      "not in compile_commands.json" note for either TU, a missing or non-zero warning count, or a non-zero exit.
//      No -Full (SC-017; tools/hooks/guard-tidy-scope.js).
//   4. Writes specs/krate-demo-phase2/evidence/records/tidy.md: the three commands, the compile-database check, the
//      analysed list and the summary line. The record is written on a failure too, naming the failed step.
'use strict';

const { spawnSync, execFileSync } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');

const ROOT = path.resolve(__dirname, '..', '..', '..');
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const BUILD_DIR = 'build/windows-ninja';
const COMPILE_DB = `${BUILD_DIR}/compile_commands.json`;
const RECORD = path.join(__dirname, 'records', 'tidy.md');
const TUS = [
    'plugins/shared/tests/test_presentation_contract.cpp',
    'plugins/shared/tests/presentation_contract_isolation.cpp',
];
const LANE_CMD = 'node specs/krate-demo-phase2/evidence/lane-t-tidy.js';
const CMAKE_ARGS = ['--preset', 'windows-ninja'];
const TIDY_ARGS = ['-NoProfile', '-File', 'tools/run-clang-tidy.ps1', '-Target', 'shared', '-BuildDir', BUILD_DIR,
    '-Jobs', '4', '-Base', 'dec15f20'];

const quote = (a) => (/\s/.test(a) ? `"${a}"` : a);
const cmdLine = (exe, args) => [exe, ...args].map(quote).join(' ');
const norm = (p) => p.replace(/\\/g, '/').toLowerCase();
const stripAnsi = (s) => s.replace(/\x1b\[[0-9;]*m/g, '');   // eslint-disable-line no-control-regex -- ANSI colour codes

const rec = {
    cmakeCmd: cmdLine(CMAKE, CMAKE_ARGS),
    tidyCmd: cmdLine('pwsh', TIDY_ARGS),
    dbCheck: [],
    analysed: [],
    summary: [],
    failure: null,
};

function head() {
    try {
        return execFileSync('git', ['rev-parse', 'HEAD'], { cwd: ROOT, encoding: 'utf8' }).trim();
    } catch {
        return '(git rev-parse HEAD failed)';
    }
}

function writeRecord() {
    const lines = [
        '# Lane T record: clang-tidy on the changed files (T021; plan §10 row T; SC-017)',
        '',
        `- **Date:** ${new Date().toISOString()}`,
        `- **Commit:** \`${head()}\``,
        `- **Verdict:** ${rec.failure ? `FAIL: ${rec.failure}` : 'PASS: both TUs analysed, 0 warnings'}`,
        '',
        '## Commands',
        '',
        `1. \`${LANE_CMD}\` (this lane, from the repo root)`,
        `2. \`${rec.cmakeCmd}\``,
        `3. \`${rec.tidyCmd}\` (no \`-Full\`)`,
        '',
        `## Compile-database check (\`${COMPILE_DB}\`)`,
        '',
        ...(rec.dbCheck.length ? rec.dbCheck.map((l) => `- ${l}`) : ['- not reached']),
        '',
        '## Analysed files (run-clang-tidy.ps1 progress lines)',
        '',
        ...(rec.analysed.length ? rec.analysed.map((f) => `- \`${f}\``) : ['- none']),
        '',
        '## Summary lines',
        '',
        ...(rec.summary.length ? ['```', ...rec.summary, '```'] : ['- not reached']),
        '',
    ];
    fs.mkdirSync(path.dirname(RECORD), { recursive: true });
    fs.writeFileSync(RECORD, lines.join('\n'));
    console.log(`record: ${path.relative(ROOT, RECORD).replace(/\\/g, '/')}`);
}

function fail(msg) {
    rec.failure = msg;
    console.error(`LANE T FAIL: ${msg}`);
    writeRecord();
    process.exit(1);
}

// Step 1: configure.
console.log(`[1/3] ${rec.cmakeCmd}`);
const cmake = spawnSync(CMAKE, CMAKE_ARGS, { cwd: ROOT, stdio: 'inherit' });
if (cmake.error) fail(`step 1: cannot start cmake: ${cmake.error.message}`);
if (cmake.status !== 0) fail(`step 1: cmake --preset windows-ninja exited ${cmake.status}`);

// Step 2: both TUs in the compile database (normalised forward-slash suffix match).
console.log(`[2/3] checking ${COMPILE_DB}`);
const dbPath = path.join(ROOT, COMPILE_DB);
if (!fs.existsSync(dbPath)) fail(`step 2: ${COMPILE_DB} does not exist`);
let entries;
try {
    entries = JSON.parse(fs.readFileSync(dbPath, 'utf8'));
} catch (e) {
    fail(`step 2: ${COMPILE_DB} is not valid JSON: ${e.message}`);
}
const dbFiles = entries.map((e) => norm(path.isAbsolute(e.file) ? e.file : path.join(e.directory || '', e.file)));
const missing = [];
for (const tu of TUS) {
    const suffix = `/${norm(tu)}`;
    const hit = dbFiles.find((f) => f.endsWith(suffix));
    rec.dbCheck.push(hit ? `\`${tu}\`: entry present (\`${hit}\`)` : `\`${tu}\`: NO ENTRY`);
    if (!hit) missing.push(tu);
}
rec.dbCheck.push(`${entries.length} entries in the database`);
if (missing.length) fail(`step 2: ${COMPILE_DB} has no entry for ${missing.join(' and ')}`);

// Step 3: clang-tidy on the changed files of target shared since dec15f20.
console.log(`[3/3] ${rec.tidyCmd}`);
const tidy = spawnSync('pwsh', TIDY_ARGS, { cwd: ROOT, encoding: 'utf8', maxBuffer: 256 * 1024 * 1024 });
if (tidy.error) fail(`step 3: cannot start pwsh: ${tidy.error.message}`);
const out = stripAnsi(`${tidy.stdout || ''}\n${tidy.stderr || ''}`);
process.stdout.write(out);
const lines = out.split(/\r\n|\r|\n/);

// The progress lines are "\r[n/N] <relative/path>" (run-clang-tidy.ps1, Write-Host ... -NoNewline).
for (const l of lines) {
    const m = /\[(\d+)\/(\d+)\]\s+(\S+)/.exec(l);
    if (m && !rec.analysed.includes(m[3])) rec.analysed.push(m[3]);
}
rec.summary = lines.map((l) => l.trim())
    .filter((l) => /Nothing changed|Files analyzed:|Errors:|Warnings:/.test(l));

if (lines.some((l) => /Nothing changed/.test(l))) fail('step 3: run-clang-tidy.ps1 printed "Nothing changed"');
for (const tu of TUS) {
    const base = norm(tu);
    const noted = lines.find((l) => norm(l).includes(base) && /skip|not in compile_commands\.json/i.test(l));
    if (noted) fail(`step 3: skip note for ${tu}: ${noted.trim()}`);
}
const analysedNorm = rec.analysed.map(norm);
const notAnalysed = TUS.filter((tu) => !analysedNorm.includes(norm(tu)));
if (notAnalysed.length) fail(`step 3: the analysed list lacks ${notAnalysed.join(' and ')}`);
const warnLines = lines.filter((l) => /Warnings:\s*\d+/.test(l));
if (!warnLines.length) fail('step 3: no "Warnings: N" summary line in the output');
const warnings = Number(/Warnings:\s*(\d+)/.exec(warnLines[warnLines.length - 1])[1]);
if (warnings !== 0) fail(`step 3: ${warnings} clang-tidy warning(s)`);
if (tidy.status !== 0) fail(`step 3: run-clang-tidy.ps1 exited ${tidy.status}`);

// Step 4: the record.
writeRecord();
console.log('LANE T PASS: both TUs analysed, 0 warnings');
