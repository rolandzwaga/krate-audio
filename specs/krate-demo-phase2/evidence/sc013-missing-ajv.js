#!/usr/bin/env node
// SC-013 (second half), T020: the wire test fails clearly, and before loading anything, when Ajv is not installed.
//
// Procedure (plan §3.10, tasks.md T020):
//   1. Refuse if apps/krate-demo/contracts/node_modules.sc013 exists (a previous run did not restore).
//   2. Rename node_modules to node_modules.sc013.
//   3. Run `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` from the repo root.
//   4. Require a non-zero exit and the FR-061 message text in the combined output.
//   5. Rename back in `finally`, then check node_modules/ajv/package.json exists again.
//   6. Write records/sc013-missing-ajv.md.
//
// It renames the directory every other wire-test run needs: never run it beside one (T062 runs it at the close).
'use strict';

const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');

const REPO_ROOT = path.resolve(__dirname, '..', '..', '..');
const CONTRACTS_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo', 'contracts');
const NODE_MODULES = path.join(CONTRACTS_DIR, 'node_modules');
const PARKED = path.join(CONTRACTS_DIR, 'node_modules.sc013');
const AJV_PKG = path.join(NODE_MODULES, 'ajv', 'package.json');
const RECORD = path.join(__dirname, 'records', 'sc013-missing-ajv.md');
const TEST_GLOB = 'apps/krate-demo/contracts/presentation/*.test.mjs';
const EXPECTED_MESSAGE = 'Ajv 8.20.0 is not installed';

function fail(message) {
    console.error(`sc013-missing-ajv: FAIL: ${message}`);
    process.exit(1);
}

function gitHead() {
    const r = spawnSync('git', ['rev-parse', 'HEAD'], { cwd: REPO_ROOT, encoding: 'utf8' });
    return r.status === 0 ? r.stdout.trim() : '(git rev-parse failed)';
}

if (fs.existsSync(PARKED)) {
    fail(`${path.relative(REPO_ROOT, PARKED)} exists: a previous run did not restore it. Move it back to ` +
        `node_modules by hand (or delete it and run \`npm ci --prefix apps/krate-demo/contracts\`), then re-run.`);
}
if (!fs.existsSync(AJV_PKG)) {
    fail(`${path.relative(REPO_ROOT, AJV_PKG)} does not exist: install first with ` +
        '`npm ci --prefix apps/krate-demo/contracts`, so the run proves the missing-Ajv path and nothing else.');
}
const testDir = path.join(CONTRACTS_DIR, 'presentation');
const testFiles = fs.existsSync(testDir) ? fs.readdirSync(testDir).filter((f) => f.endsWith('.test.mjs')) : [];
if (testFiles.length === 0) {
    fail(`no *.test.mjs under ${path.relative(REPO_ROOT, testDir)}: nothing to run.`);
}

let result;
let restoreError = null;
fs.renameSync(NODE_MODULES, PARKED);
try {
    // No shell: node itself expands the glob (node --test accepts glob patterns since v21).
    result = spawnSync(process.execPath, ['--test', TEST_GLOB], {
        cwd: REPO_ROOT,
        encoding: 'utf8',
        timeout: 120000,
    });
} finally {
    try {
        fs.renameSync(PARKED, NODE_MODULES);
    } catch (e) {
        restoreError = e;
    }
}

if (restoreError) {
    fail(`could not rename ${path.relative(REPO_ROOT, PARKED)} back to node_modules: ${restoreError.message}. ` +
        'Move it back by hand.');
}
if (!fs.existsSync(AJV_PKG)) {
    fail(`after the restore ${path.relative(REPO_ROOT, AJV_PKG)} does not exist.`);
}

const output = `${result.stdout || ''}${result.stderr || ''}`;
const problems = [];
if (result.error) problems.push(`spawn error: ${result.error.message}`);
if (result.status === 0) problems.push('the test run exited 0 with Ajv absent (a non-zero exit is required)');
if (!output.includes(EXPECTED_MESSAGE)) problems.push(`the output lacks the FR-061 message "${EXPECTED_MESSAGE}"`);
const verdict = problems.length === 0 ? 'PASS' : 'FAIL';

// The relevant lines: every line naming the message, else the first 40 lines of output.
const lines = output.split(/\r?\n/);
const messageLines = lines.filter((l) => l.includes(EXPECTED_MESSAGE));
const quoted = (messageLines.length > 0 ? messageLines : lines.slice(0, 40)).join('\n');

const record = `# SC-013 record: the wire test without Ajv (T020)

**Date:** ${new Date().toISOString()} · **Commit:** \`${gitHead()}\` · **Node:** ${process.version}
**FR / SC:** FR-061 (module-top Ajv check, PD14), SC-013 (second half) · **Script:**
\`specs/krate-demo-phase2/evidence/sc013-missing-ajv.js\`

## Procedure

1. Refused if \`apps/krate-demo/contracts/node_modules.sc013\` existed (it did not).
2. Renamed \`apps/krate-demo/contracts/node_modules\` to \`node_modules.sc013\`.
3. Ran \`node --test "${TEST_GLOB}"\` from the repo root (test files: ${testFiles.map((f) => `\`${f}\``).join(', ')}).
4. Renamed \`node_modules.sc013\` back in \`finally\`; \`node_modules/ajv/package.json\` exists again: yes.

## Result: ${verdict}

| Check | Required | Observed |
|---|---|---|
| Exit code | non-zero | ${result.status === null ? `null (signal ${result.signal})` : result.status} |
| FR-061 message \`${EXPECTED_MESSAGE}\` in the output | present | ${output.includes(EXPECTED_MESSAGE) ? 'present' : 'absent'} |
${problems.length > 0 ? `\nProblems:\n${problems.map((p) => `- ${p}`).join('\n')}\n` : ''}
## Output (${messageLines.length > 0 ? 'the lines naming the message' : 'first 40 lines'})

\`\`\`
${quoted}
\`\`\`

## No network request

The test makes no network request by construction: \`presentation-wire.test.mjs\` imports only \`node:test\`,
\`node:assert/strict\`, \`node:fs\`, \`node:path\` and \`node:module\` (plan §3.6), and its module-top check (T016) throws
the FR-061 error when \`node_modules/ajv/package.json\` is absent or not 8.20.0, before any test is declared and before
Ajv or any schema is loaded. Schema \`$id\`s are URNs and are never fetched.
`;

fs.mkdirSync(path.dirname(RECORD), { recursive: true });
fs.writeFileSync(RECORD, record);
console.log(`sc013-missing-ajv: ${verdict} (exit ${result.status}); record: ${path.relative(REPO_ROOT, RECORD)}`);
if (verdict !== 'PASS') {
    for (const p of problems) console.error(`  ${p}`);
    process.exit(1);
}
