#!/usr/bin/env node
//
// lint-actions-cache-budget.js
// =============================================================================
// Every step that SAVES to the GitHub Actions cache states what it costs.
//
// Why a lint: a repository has ONE 10 GB cache pool, shared by every workflow, and once it is full GitHub evicts
// the least recently used entries, whoever saved them. The plugins' Windows ccache (set up 2026-11-29, ~1 GB, saved
// by main only) was evicted within 12 hours by the Krate Manager's Swatinem/rust-cache steps, which saved 1.2-1.9 GB
// of Rust target dirs per OS on every Cargo.lock change: three Dependabot merges filled the pool (2026-11-30).
// Nobody had added up what the cache steps across the workflows cost.
//
// Rules, for every workflow under .github/workflows:
//   1. A step using actions/cache, actions/cache/save, Swatinem/rust-cache or hendrikmuhs/ccache-action has a
//      `# cache-budget: <size, who saves>` comment in the comment lines directly above it.
//      (actions/cache/restore saves nothing and is exempt.)
//   2. Swatinem/rust-cache sets `cache-targets: false`: the target dirs are what blew the pool.
//
// Usage:
//   node tools/lint-actions-cache-budget.js              # report, exit 1 on violations
//   node tools/lint-actions-cache-budget.js --self-test  # check the rules on fixtures
//
// Exit codes: 0 = clean, 1 = violations found, 2 = internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const path = require('path');

const WORKFLOWS = path.resolve(__dirname, '..', '.github', 'workflows');
const SAVING = /^\s*(?:-\s+)?uses:\s*(actions\/cache(?:\/save)?|Swatinem\/rust-cache|hendrikmuhs\/ccache-action)@/;

/// Violations in one workflow's text: [{line, message}].
function lint(text) {
    const lines = text.split(/\r?\n/);
    const out = [];
    lines.forEach((l, i) => {
        const m = SAVING.exec(l);
        if (!m) return;
        // The step starts at this line (`- uses:`) or at the `- name:` / `- id:` line above it.
        let start = i;
        if (!/^\s*-\s/.test(l)) while (start > 0 && !/^\s*-\s/.test(lines[start])) --start;
        const indent = lines[start].search(/\S/);
        let budget = false;
        for (let j = start - 1; j >= 0 && /^\s*#/.test(lines[j]); --j) if (/#\s*cache-budget:/.test(lines[j])) budget = true;
        if (!budget) out.push({ line: i + 1, message: `${m[1]} step without a "# cache-budget:" comment above it` });
        if (m[1] === 'Swatinem/rust-cache') {
            let targetsOff = false;
            for (let j = start + 1; j < lines.length; ++j) {
                const t = lines[j];
                if (t.trim() && !/^\s*#/.test(t) && t.search(/\S/) <= indent) break;
                if (/^\s*cache-targets:\s*false\s*$/.test(t)) targetsOff = true;
            }
            if (!targetsOff) out.push({ line: i + 1, message: 'Swatinem/rust-cache without "cache-targets: false" (target dirs are 1.2-1.9 GB per OS)' });
        }
    });
    return out;
}

function selfTest() {
    const cases = [
        ['budgeted actions/cache', '      # cache-budget: ~0.6 GB\n      - name: Cache\n        uses: actions/cache@abc # v6\n', 0],
        ['budget above a multi-line comment', '      # cache-budget: ~0.6 GB\n      # why\n      - name: Cache\n        uses: actions/cache@abc\n', 0],
        ['no budget', '      # Cache FetchContent\n      - name: Cache\n        uses: actions/cache@abc\n', 1],
        ['budget not adjacent', '      # cache-budget: x\n\n      - name: Cache\n        uses: actions/cache@abc\n', 1],
        ['save needs one', '      - name: Save\n        uses: actions/cache/save@abc\n', 1],
        ['restore is exempt', '      - name: Restore\n        uses: actions/cache/restore@abc\n', 0],
        ['ccache-action needs one', '      - name: Setup ccache\n        uses: hendrikmuhs/ccache-action@abc\n', 1],
        ['rust-cache budgeted, targets off',
            '      # cache-budget: registry only\n      - uses: Swatinem/rust-cache@abc\n        with:\n          workspaces: a -> target\n          cache-targets: false\n', 0],
        ['rust-cache caching targets',
            '      # cache-budget: registry only\n      - uses: Swatinem/rust-cache@abc\n        with:\n          workspaces: a -> target\n      - name: next\n        cache-targets: false\n', 1],
        ['unrelated action', '      - uses: actions/checkout@abc\n', 0],
    ];
    let failed = 0;
    for (const [name, text, want] of cases) {
        const got = lint(text).length;
        if (got !== want) {
            ++failed;
            console.log(`self-test FAIL: ${name}: want ${want} violation(s), got ${got}`);
        }
    }
    console.log(failed ? `lint-actions-cache-budget self-test: ${failed} FAILED` : `lint-actions-cache-budget self-test: ${cases.length} cases OK`);
    return failed ? 1 : 0;
}

function main() {
    if (process.argv.includes('--self-test')) return selfTest();
    let total = 0;
    for (const f of fs.readdirSync(WORKFLOWS).filter((n) => /\.ya?ml$/.test(n)).sort()) {
        for (const v of lint(fs.readFileSync(path.join(WORKFLOWS, f), 'utf8'))) {
            ++total;
            console.log(`.github/workflows/${f}:${v.line}: ${v.message}`);
        }
    }
    if (total) {
        console.log(`lint-actions-cache-budget: ${total} violation(s). The repo's whole Actions cache is one 10 GB pool; ` +
            'state what each saving step costs, and keep Rust target dirs out of it.');
        return 1;
    }
    console.log('lint-actions-cache-budget: OK');
    return 0;
}

try {
    process.exitCode = main();
} catch (err) {
    console.error(`lint-actions-cache-budget: internal error: ${err.stack || err}`);
    process.exitCode = 2;
}
