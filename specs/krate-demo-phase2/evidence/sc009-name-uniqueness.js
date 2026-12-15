#!/usr/bin/env node
// sc009-name-uniqueness.js: Krate Demo Phase 2, SC-009 / FR-041 (plan §3.10, tasks.md T019).
//
// Every named function the Presentation API header declares must be unique to the header and its two test TUs, so
// no audio-path call (tools/lint-audio-thread-allocations.js follows calls by bare name) can resolve to one of them.
//   1. Extract the declared function names from the header with a declarator regex (operators and destructors
//      excluded) and require the set to equal EXPECTED.
//   2. git grep each name over dsp/, plugins/ and tests/ (*.h, *.cpp, untracked included); every hit must be in the
//      header or one of its two test TUs.
//   3. node tools/lint-audio-thread-allocations.js exits 0, and its baseline is unchanged (git diff --quiet).
//   4. Write specs/krate-demo-phase2/evidence/records/sc009-name-uniqueness.md.
//
// Usage (from anywhere; paths resolve against the repo root):
//   node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js              # the real run, writes the record
//   node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js --self-test  # extractor + hit filter on planted
//                                                                                 # in-memory inputs, no I/O
// Exit codes: 0 = pass, 1 = a requirement failed.
'use strict';

const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const REPO = path.resolve(__dirname, '..', '..', '..');
const HEADER = 'plugins/shared/src/presentation/presentation_contract.h';
const ALLOWED_FILES = new Set([
    HEADER,
    'plugins/shared/tests/test_presentation_contract.cpp',
    'plugins/shared/tests/presentation_contract_isolation.cpp',
]);
const RECORD = 'specs/krate-demo-phase2/evidence/records/sc009-name-uniqueness.md';
const LINT = 'tools/lint-audio-thread-allocations.js';
const LINT_BASELINE = 'tools/lint-audio-thread-allocations-baseline.json';

// Excluded from EXPECTED and from the search (plan §3.10, SR-7): operator<=> of ApiVersion, operator== of
// CapabilitySet, ~IPresentationEventSink and ~IPresentationProvider. The audio-thread lint follows name-based calls
// (tools/lint-audio-thread-allocations.js:9-12); an operator is invoked as an expression (a == b), never by a bare
// name, so no audio-path call can resolve to it, and grep -w operator== would match every operator== in the tree and
// prove nothing about this header. A destructor's name is its class name, whose uniqueness is plan §11's type search
// (SC-016).
const EXCLUDED = ['operator<=>', 'operator==', '~IPresentationEventSink', '~IPresentationProvider'];
const EXCLUSION_REASON =
    'the audio-thread lint follows name-based calls (tools/lint-audio-thread-allocations.js:9-12); an operator is ' +
    'invoked as an expression, never by a bare name, so no audio-path call can resolve to it, and `grep -w ' +
    'operator==` would match every operator== in the tree; a destructor\'s name is its class name, covered by the ' +
    'type search of SC-016 (plan §3.10, SR-7)';

// The 41 named functions the frozen header declares.
const EXPECTED = [
    // the 13 interface methods
    'onPresentationEvent',
    'negotiatePresentationVersion', 'getPresentationCapabilities', 'getLifecycleStatus', 'getPresentationSchema',
    'getPresentationState', 'getOperationStatus', 'performPresentationAction', 'setPresentationState',
    'cancelOperation', 'clearAllHighlights', 'resetPresentationState', 'setPresentationEventSink',
    // the eleven helpers
    'isValidElementId', 'isValidSegmentId', 'isActionAllowedForType', 'capabilityForAction', 'isValidStatusTransition',
    'isValidInitialStatus', 'errorCodeForCheckStep', 'firstFailedCheckStep', 'negotiateVersion', 'validateVersionRange',
    'defaultDisposition',
    // the nine validate* functions
    'validateElementDefinition', 'validateSchemaDocument', 'validateCapabilities', 'validateStateQuery',
    'validateActionRequest', 'validateHighlightArguments', 'validateStateChangeRequest', 'validateOperationOptions',
    'validatePresentationError',
    // name tables
    'toWireName', 'parseWireName',
    // CapabilitySet members
    'hasCapability', 'addCapability', 'capabilityCount',
    // detail
    'presentationCodePointCount', 'presentationSegmentPasses', 'presentationTokenIsDigits',
];

// Comments become a space, string and character literal contents are dropped (quotes kept); newlines are kept.
function stripCommentsAndLiterals(src) {
    let out = '';
    let i = 0;
    while (i < src.length) {
        const c = src[i];
        const n = src[i + 1];
        if (c === '/' && n === '/') {
            while (i < src.length && src[i] !== '\n') i++;
            out += ' ';
        } else if (c === '/' && n === '*') {
            const end = src.indexOf('*/', i + 2);
            const stop = end < 0 ? src.length : end + 2;
            out += src.slice(i, stop).replace(/[^\n]/g, '') || ' ';
            i = stop;
        } else if (c === '"' || c === '\'') {
            out += c;
            i++;
            while (i < src.length && src[i] !== c && src[i] !== '\n') i += src[i] === '\\' ? 2 : 1;
            out += c;
            i++;
        } else {
            out += c;
            i++;
        }
    }
    return out;
}

// Replace every function body "(...) [const|noexcept|override|final]* { ... }" by ";", outermost first, so only
// declaration-scope text remains (no call or local variable inside a body can look like a declaration).
function stripFunctionBodies(code) {
    const bodyStart = /\)\s*(?:(?:const|noexcept|override|final)\s*)*\{/g;
    let out = '';
    let from = 0;
    for (;;) {
        bodyStart.lastIndex = from;
        const m = bodyStart.exec(code);
        if (!m) break;
        const open = m.index + m[0].length - 1;
        let depth = 0;
        let j = open;
        for (; j < code.length; j++) {
            if (code[j] === '{') depth++;
            else if (code[j] === '}' && --depth === 0) break;
        }
        out += code.slice(from, open) + ';';
        from = j + 1;
    }
    return out + code.slice(from);
}

const NOT_A_FUNCTION = new Set([
    'if', 'for', 'while', 'switch', 'return', 'sizeof', 'alignof', 'alignas', 'decltype', 'noexcept', 'static_assert',
    'requires', 'operator',
]);

// Declarator: a type token ending in a word character, '>', '&', '*' or ']' (an attribute), whitespace, then the
// name and '('. "operator<=>(" and "~Name(" never match (no word name directly before '(' / a '~' before the name);
// they are collected separately so the exclusion list stays honest.
function extractDeclaredNames(headerText) {
    const code = stripFunctionBodies(stripCommentsAndLiterals(headerText));
    const names = new Set();
    for (const m of code.matchAll(/[\w>&*\]]\s+([A-Za-z_]\w*)\s*\(/g)) {
        if (!NOT_A_FUNCTION.has(m[1])) names.add(m[1]);
    }
    const excluded = new Set();
    for (const m of code.matchAll(/\boperator\s*([^\s\w(]+)\s*\(/g)) excluded.add(`operator${m[1]}`);
    for (const m of code.matchAll(/~\s*([A-Za-z_]\w*)\s*\(/g)) excluded.add(`~${m[1]}`);
    return { names, excluded };
}

function setDiff(a, b) {
    return [...a].filter((x) => !b.has(x));
}

// git grep -n output lines "<file>:<line>:<text>" -> the hits outside ALLOWED_FILES.
function foreignHits(lines) {
    return lines.filter((l) => !ALLOWED_FILES.has(l.slice(0, l.indexOf(':'))));
}

function run(cmd, args) {
    const r = spawnSync(cmd, args, { cwd: REPO, encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
    if (r.error) throw r.error;
    return r;
}

function selfTest() {
    const planted = [
        '#pragma once',
        '// a comment naming major() must not count',
        'struct A { int x = 0; friend constexpr auto operator<=>(const A&, const A&) = default; };',
        'struct S { [[nodiscard]] constexpr bool has(int c) const noexcept { int local(c); return helper(local); }',
        '    friend constexpr bool operator==(const S&, const S&) = default; };',
        'class I { public: virtual void onThing(const A& a) noexcept = 0; protected: ~I() = default; };',
        'template <typename E> [[nodiscard]] constexpr std::optional<std::vector<E>> parse(std::string_view n) noexcept {',
        '    if (n.empty()) { return std::nullopt; } return toWire(n); }',
        'const char* s = "fake(";',
        '[[nodiscard]] inline std::optional<V> validateX(const X& x) noexcept { return V{"a", "b"}; }',
    ].join('\n');
    const { names, excluded } = extractDeclaredNames(planted);
    const wantNames = new Set(['has', 'onThing', 'parse', 'validateX']);
    const wantExcluded = new Set(['operator<=>', 'operator==', '~I']);
    const failures = [];
    if (setDiff(names, wantNames).length || setDiff(wantNames, names).length) {
        failures.push(`names: got [${[...names].join(', ')}], want [${[...wantNames].join(', ')}]`);
    }
    if (setDiff(excluded, wantExcluded).length || setDiff(wantExcluded, excluded).length) {
        failures.push(`excluded: got [${[...excluded].join(', ')}], want [${[...wantExcluded].join(', ')}]`);
    }
    const plantedHits = [
        `${HEADER}:10:    bool hasCapability(Capability c)`,
        'plugins/shared/tests/test_presentation_contract.cpp:5:    s.hasCapability(c);',
        'plugins/membrum/src/processor/processor.cpp:99:    caps.hasCapability(x);',
    ];
    const foreign = foreignHits(plantedHits);
    if (foreign.length !== 1 || !foreign[0].startsWith('plugins/membrum/')) {
        failures.push(`hit filter: got [${foreign.join(' | ')}], want only the planted plugins/membrum hit`);
    }
    if (EXPECTED.length !== 41 || new Set(EXPECTED).size !== 41) {
        failures.push(`EXPECTED holds ${EXPECTED.length} entries (${new Set(EXPECTED).size} unique), want 41`);
    }
    for (const f of failures) console.error(`SELF-TEST FAIL: ${f}`);
    console.log(failures.length ? 'SELF-TEST RED' : 'SELF-TEST GREEN (extractor, exclusions, hit filter, EXPECTED)');
    return failures.length ? 1 : 0;
}

function main() {
    const failures = [];
    const headerText = fs.readFileSync(path.join(REPO, HEADER), 'utf8');
    const { names, excluded } = extractDeclaredNames(headerText);
    const expected = new Set(EXPECTED);
    const missing = setDiff(expected, names);
    const extra = setDiff(names, expected);
    if (missing.length) failures.push(`in EXPECTED, not extracted from the header: ${missing.join(', ')}`);
    if (extra.length) failures.push(`extracted from the header, not in EXPECTED: ${extra.join(', ')}`);
    const excludedWant = new Set(EXCLUDED);
    const excludedMissing = setDiff(excludedWant, excluded);
    const excludedExtra = setDiff(excluded, excludedWant);
    if (excludedMissing.length || excludedExtra.length) {
        failures.push(`excluded declarations differ from the comment: missing [${excludedMissing.join(', ')}], ` +
            `extra [${excludedExtra.join(', ')}]`);
    }

    const rows = [];
    for (const name of EXPECTED) {
        const r = run('git', ['grep', '-nw', '--untracked', name, '--',
            'dsp/*.h', 'dsp/*.cpp', 'plugins/*.h', 'plugins/*.cpp', 'tests/*.h', 'tests/*.cpp']);
        if (r.status !== 0 && r.status !== 1) {
            failures.push(`git grep ${name} exited ${r.status}: ${r.stderr.trim()}`);
            continue;
        }
        const lines = r.stdout.split('\n').filter(Boolean);
        const files = [...new Set(lines.map((l) => l.slice(0, l.indexOf(':'))))];
        const foreign = foreignHits(lines);
        if (lines.length === 0) failures.push(`${name}: 0 hits (the header itself should hit)`);
        if (foreign.length) failures.push(`${name}: ${foreign.length} hit(s) outside the three files: ${foreign.join(' | ')}`);
        rows.push({ name, count: lines.length, files, foreign });
    }

    const lint = run(process.execPath, [LINT]);
    const lintOut = `${lint.stdout}${lint.stderr}`.split('\n').map((l) => l.trimEnd()).filter(Boolean);
    const lintLast = lintOut.length ? lintOut[lintOut.length - 1] : '(no output)';
    if (lint.status !== 0) failures.push(`${LINT} exited ${lint.status}: ${lintLast}`);
    const diff = run('git', ['diff', '--quiet', '--', LINT_BASELINE]);
    if (diff.status !== 0) failures.push(`git diff --quiet -- ${LINT_BASELINE} exited ${diff.status}: baseline changed`);

    const head = run('git', ['rev-parse', 'HEAD']).stdout.trim();
    const verdict = failures.length ? 'RED' : 'GREEN';
    const md = [
        '# SC-009 / FR-041: header function names are unique (T019, rewritten by T062)',
        '',
        `- **Date:** ${new Date().toISOString().slice(0, 10)}`,
        `- **Commit:** \`${head}\` (working tree, untracked files included)`,
        `- **Script:** \`node specs/krate-demo-phase2/evidence/sc009-name-uniqueness.js\``,
        `- **Header:** \`${HEADER}\``,
        `- **Extraction:** ${names.size} names extracted by the declarator regex, ${EXPECTED.length} expected; ` +
            `missing [${missing.join(', ')}], extra [${extra.join(', ')}]`,
        `- **Search:** \`git grep -nw --untracked <name> -- 'dsp/*.h' 'dsp/*.cpp' 'plugins/*.h' 'plugins/*.cpp' ` +
            `'tests/*.h' 'tests/*.cpp'\`; allowed files: ${[...ALLOWED_FILES].map((f) => `\`${f}\``).join(', ')}`,
        `- **Excluded:** ${EXCLUDED.map((e) => `\`${e}\``).join(', ')} (found in the header: ` +
            `${[...excluded].map((e) => `\`${e}\``).join(', ') || 'none'}). Reason: ${EXCLUSION_REASON}.`,
        `- **Lint:** \`node ${LINT}\` exit ${lint.status}; last line: \`${lintLast}\``,
        `- **Baseline:** \`git diff --quiet -- ${LINT_BASELINE}\` exit ${diff.status}`,
        `- **Verdict:** ${verdict}`,
        '',
    ];
    if (failures.length) {
        md.push('## Failures', '', ...failures.map((f) => `- ${f}`), '');
    }
    md.push('## Per-name results', '', '| Name | Hits | Files |', '|---|---|---|');
    for (const r of rows) {
        md.push(`| \`${r.name}\` | ${r.count} | ${r.files.map((f) => `\`${f}\``).join(', ')} |`);
    }
    md.push('');
    fs.mkdirSync(path.dirname(path.join(REPO, RECORD)), { recursive: true });
    fs.writeFileSync(path.join(REPO, RECORD), md.join('\n'));

    for (const f of failures) console.error(`FAIL: ${f}`);
    console.log(`SC-009 ${verdict}: ${rows.length} names, lint exit ${lint.status}, baseline diff exit ${diff.status}; ` +
        `record ${RECORD}`);
    return failures.length ? 1 : 0;
}

process.exitCode = process.argv.includes('--self-test') ? selfTest() : main();
