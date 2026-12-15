#!/usr/bin/env node
// Krate Demo Phase 2, SC-007 (plan §3.10, tasks.md T018): the isolation TU has teeth.
//
// Plants an SDK include in a COPY of the Presentation API header and proves that the isolation TU
// (plugins/shared/tests/presentation_contract_isolation.cpp) then fails to compile with nothing but its own
// directory on the include path. The real header is never touched.
//
//   node specs/krate-demo-phase2/evidence/sc007-isolation-plant.js              run the plant (needs WSL with g++)
//   node specs/krate-demo-phase2/evidence/sc007-isolation-plant.js --self-test  check the pure helpers (no WSL, no disk)
//
// Steps: refuse if the plant dir exists; copy the header to <plant>/presentation/presentation_contract.h and the TU
// to <plant>/; insert the SDK include directly after `#pragma once` in the copy; run g++ -fsyntax-only in WSL;
// require a non-zero exit and the "No such file or directory" line; delete the plant dir in `finally`; write
// records/sc007-isolation-plant.md; exit 1 if either requirement fails. WSL is only used, never shut down.
'use strict';

const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const REPO_ROOT = path.resolve(__dirname, '..', '..', '..');
const PLANT_DIR = 'F:/tmp/krate-demo-phase2/isolation-plant';
const HEADER_SRC = path.join(REPO_ROOT, 'plugins', 'shared', 'src', 'presentation', 'presentation_contract.h');
const TU_SRC = path.join(REPO_ROOT, 'plugins', 'shared', 'tests', 'presentation_contract_isolation.cpp');
const RECORD = path.join(__dirname, 'records', 'sc007-isolation-plant.md');

const PLANTED_INCLUDE = '#include "pluginterfaces/base/funknown.h"\n';
const BASH_COMMAND =
    'cd /mnt/f/tmp/krate-demo-phase2/isolation-plant && ' +
    'g++ -std=c++20 -fsyntax-only -I . presentation_contract_isolation.cpp';
const COMMAND_ARGS = ['-e', 'bash', '-c', BASH_COMMAND];
const EXPECTED_ERROR = 'fatal error: pluginterfaces/base/funknown.h: No such file or directory';

// Returns the header text with PLANTED_INCLUDE on the line directly after the first `#pragma once` line.
// Throws if the header has no `#pragma once` line (the plant would then prove nothing about the header's head).
function plantInclude(headerText) {
    const lines = headerText.split('\n');
    const idx = lines.findIndex((l) => l.replace(/\r$/, '').trim() === '#pragma once');
    if (idx < 0) throw new Error('no "#pragma once" line in the header');
    const cr = lines[idx].endsWith('\r') ? '\r' : '';   // keep the file's own line ending
    lines.splice(idx + 1, 0, PLANTED_INCLUDE.trimEnd() + cr);
    return lines.join('\n');
}

// Returns the first output line containing EXPECTED_ERROR, or null.
function findExpectedLine(output) {
    const line = output.split(/\r?\n/).find((l) => l.includes(EXPECTED_ERROR));
    return line === undefined ? null : line;
}

// The verdict: both requirements of SC-007.
function verdict(exitCode, quotedLine) {
    const nonZero = exitCode !== 0 && exitCode !== null;
    const found = quotedLine !== null;
    return { nonZero, found, pass: nonZero && found };
}

function writeRecord(r) {
    const lines = [
        '# SC-007 isolation plant record (T018 script, run by T062)',
        '',
        `- **Date:** ${new Date().toISOString()}`,
        `- **Plant dir:** \`${PLANT_DIR}/\` (deleted after the run: ${r.deleted ? 'yes' : 'NO'})`,
        `- **Planted:** \`${PLANTED_INCLUDE.trim()}\` directly after \`#pragma once\` in the copy ` +
            '`presentation/presentation_contract.h`; the real header is unchanged.',
        `- **Command:** \`wsl ${COMMAND_ARGS.slice(0, 3).join(' ')} "${BASH_COMMAND}"\``,
        `- **Exit code:** ${r.exitCode === null ? `none (${r.spawnError || 'killed by signal ' + r.signal})` : r.exitCode}` +
            ` (non-zero required: ${r.v.nonZero ? 'yes' : 'NO'})`,
        `- **Required line:** \`${EXPECTED_ERROR}\``,
        `- **Quoted line:** ${r.quotedLine === null ? 'NOT FOUND' : '`' + r.quotedLine.trim() + '`'}`,
        '',
        `## Verdict: ${r.v.pass ? 'PASS' : 'FAIL'}`,
        '',
        '## Output (stdout + stderr)',
        '',
        '```text',
        r.output.trimEnd(),
        '```',
        '',
    ];
    fs.mkdirSync(path.dirname(RECORD), { recursive: true });
    fs.writeFileSync(RECORD, lines.join('\n'));
}

function run() {
    if (fs.existsSync(PLANT_DIR)) {
        console.error(`sc007: ${PLANT_DIR} exists; refusing to run (remove it or find who left it).`);
        return 1;
    }
    let result = null;
    let deleted = false;
    try {
        fs.mkdirSync(path.join(PLANT_DIR, 'presentation'), { recursive: true });
        const planted = plantInclude(fs.readFileSync(HEADER_SRC, 'utf8'));
        fs.writeFileSync(path.join(PLANT_DIR, 'presentation', 'presentation_contract.h'), planted);
        fs.copyFileSync(TU_SRC, path.join(PLANT_DIR, 'presentation_contract_isolation.cpp'));
        result = spawnSync('wsl', COMMAND_ARGS, { encoding: 'utf8', windowsHide: true });
    } finally {
        fs.rmSync(PLANT_DIR, { recursive: true, force: true });
        deleted = !fs.existsSync(PLANT_DIR);
    }
    const output = `${result.stdout || ''}${result.stderr || ''}`;
    const quotedLine = findExpectedLine(output);
    const exitCode = result.status;
    const v = verdict(exitCode, quotedLine);
    writeRecord({
        exitCode, signal: result.signal, spawnError: result.error ? result.error.message : null,
        quotedLine, output, deleted, v,
    });
    console.log(`sc007: exit ${exitCode}; line ${quotedLine === null ? 'NOT FOUND' : 'found'}; ` +
        `${v.pass ? 'PASS' : 'FAIL'}; record ${path.relative(REPO_ROOT, RECORD).replace(/\\/g, '/')}`);
    return v.pass ? 0 : 1;
}

function selfTest() {
    const assert = require('assert');
    // The include lands directly after `#pragma once`, LF and CRLF alike, and nothing else changes.
    assert.strictEqual(plantInclude('#pragma once\n// c\nint x;\n'),
        '#pragma once\n#include "pluginterfaces/base/funknown.h"\n// c\nint x;\n');
    assert.strictEqual(plantInclude('#pragma once\r\n// c\r\n'),
        '#pragma once\r\n#include "pluginterfaces/base/funknown.h"\r\n// c\r\n');
    assert.strictEqual(plantInclude('// head\n#pragma once\nint x;'),
        '// head\n#pragma once\n#include "pluginterfaces/base/funknown.h"\nint x;');
    assert.throws(() => plantInclude('// no guard\nint x;\n'), /no "#pragma once"/);
    // The required line is found in g++ output and not in a different error.
    const gccOut = 'In file included from presentation_contract_isolation.cpp:9:\n' +
        `./presentation/presentation_contract.h:2:10: ${EXPECTED_ERROR}\r\n` +
        '    2 | #include "pluginterfaces/base/funknown.h"\ncompilation terminated.\n';
    assert.strictEqual(findExpectedLine(gccOut), `./presentation/presentation_contract.h:2:10: ${EXPECTED_ERROR}`);
    assert.strictEqual(findExpectedLine('x.cpp:1:1: error: expected unqualified-id\n'), null);
    assert.strictEqual(findExpectedLine(''), null);
    // Both requirements must hold; a spawn failure (status null) never passes.
    assert.deepStrictEqual(verdict(1, 'l'), { nonZero: true, found: true, pass: true });
    assert.strictEqual(verdict(0, 'l').pass, false);
    assert.strictEqual(verdict(1, null).pass, false);
    assert.strictEqual(verdict(null, 'l').pass, false);
    // The real inputs exist and the real header takes the plant.
    assert.ok(fs.existsSync(TU_SRC), `missing ${TU_SRC}`);
    const planted = plantInclude(fs.readFileSync(HEADER_SRC, 'utf8'));
    assert.ok(planted.includes(`#pragma once\n${PLANTED_INCLUDE}`) ||
        planted.includes(`#pragma once\r\n${PLANTED_INCLUDE.replace('\n', '\r\n')}`));
    console.log('sc007 self-test: OK');
    return 0;
}

if (require.main === module) {
    process.exitCode = process.argv.includes('--self-test') ? selfTest() : run();
}

module.exports = { plantInclude, findExpectedLine, verdict };
