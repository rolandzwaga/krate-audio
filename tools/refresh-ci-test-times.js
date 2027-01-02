#!/usr/bin/env node
// refresh-ci-test-times.js - rewrite the per_push and long_cases tables of tools/ci-test-times.json from the measured
// times of one run: a CI run fills per_push, a run of long-tests-nightly.yml fills long_cases.
//
// WHY: tools/ci-test-shard.js balances the per-push shard matrix by these times, and they were refreshed by hand from
// job logs. The table went stale for seven weeks: membrum_tests said 31 s and ran 1743 s on Windows (run 46259731904,
// 2026-11-29), so one shard took 34 min while the other seven took about 12. Each shard now posts its units' measured
// seconds as a `ci-test-times` notice annotation, which the check-runs API serves to a token that cannot download job
// logs or artifacts; this tool reads them back.
//
// A suite is updated only when every one of its slices passed and reported on that OS (a crash cuts a run short).
// Across OSes the suite takes its slowest measurement: one table balances all three matrices, and the slowest OS is
// the one the PR waits for. Suites the run did not measure keep their entry.
//
// Usage:
//   node tools/refresh-ci-test-times.js --run <run id> [--dry-run]   (needs gh, run from the repository)
//   node tools/refresh-ci-test-times.js --self-test
'use strict';
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');
const { kTimesTitle } = require('./ci-test-shard.js');

const ROOT = path.resolve(__dirname, '..');
const TIMES_FILE = path.join(__dirname, 'ci-test-times.json');

// reports: the parsed annotations, [{ os, lane, shard, count, units: [{ suite, idx, k, wall }] }].
// Returns { perOs: { os: { suite: seconds } }, incomplete: ['<os> <suite> (<seen>/<k> slices)'] }.
function suiteSeconds(reports) {
    const acc = {};
    for (const r of reports) {
        if (r.lane !== 'per-push') continue;
        for (const u of r.units) {
            const bySuite = (acc[r.os] = acc[r.os] || {});
            const s = (bySuite[u.suite] = bySuite[u.suite] || { k: u.k, seen: new Set(), wall: 0, mixed: false });
            if (s.k !== u.k) s.mixed = true;
            if (s.seen.has(u.idx)) continue;
            s.seen.add(u.idx);
            s.wall += u.wall;
        }
    }
    const perOs = {};
    const incomplete = [];
    for (const [os, suites] of Object.entries(acc)) {
        for (const [suite, s] of Object.entries(suites)) {
            if (s.mixed || s.seen.size !== s.k) {
                incomplete.push(`${os} ${suite} (${s.seen.size}/${s.k} slices)`);
                continue;
            }
            (perOs[os] = perOs[os] || {})[suite] = Math.max(1, s.wall);
        }
    }
    return { perOs, incomplete };
}

// Long lane: { suite: { case: seconds } } of the whole run, or null when the run has no long lane. It replaces the old
// table as a whole, so a renamed or deleted case leaves it; a case the run did not reach counts as unknown again.
function longCaseSeconds(reports) {
    const long = reports.filter((r) => r.lane === 'long' && r.cases);
    if (long.length === 0) return null;
    const out = {};
    for (const r of long) for (const [suite, cases] of Object.entries(r.cases)) out[suite] = { ...out[suite], ...cases };
    return out;
}

// Slowest OS per measured suite; unmeasured suites keep their old entry, new suites are appended.
function mergeTimes(old, perOs) {
    const next = { ...old };
    const measured = new Set();
    for (const suites of Object.values(perOs)) {
        for (const [suite, sec] of Object.entries(suites)) {
            next[suite] = measured.has(suite) ? Math.max(next[suite], sec) : sec;
            measured.add(suite);
        }
    }
    return next;
}

function selfTest() {
    const reports = [
        { os: 'windows', lane: 'per-push', units: [{ suite: 'a_tests', idx: 0, k: 2, wall: 100 }, { suite: 'b_tests', idx: 0, k: 1, wall: 40 }] },
        { os: 'windows', lane: 'per-push', units: [{ suite: 'a_tests', idx: 1, k: 2, wall: 120 }, { suite: 'c_tests', idx: 0, k: 3, wall: 50 }] },
        { os: 'windows', lane: 'per-push', units: [{ suite: 'a_tests', idx: 1, k: 2, wall: 120 }] },  // re-reported slice
        { os: 'linux', lane: 'per-push', units: [{ suite: 'b_tests', idx: 0, k: 1, wall: 90 }, { suite: 'new_tests', idx: 0, k: 1, wall: 0 }] },
        { os: 'linux', lane: 'long', units: [{ suite: 'a_tests', idx: 0, k: 1, wall: 9999 }], cases: { a_tests: { one: 30 } } },
        { os: 'linux', lane: 'long', units: [], cases: { a_tests: { two: 4 }, b_tests: { one: 9 } } },
    ];
    const { perOs, incomplete } = suiteSeconds(reports);
    const next = mergeTimes({ a_tests: 5, b_tests: 5, c_tests: 5, d_tests: 7 }, perOs);
    const want = { a_tests: 220, b_tests: 90, c_tests: 5, d_tests: 7, new_tests: 1 };
    const fails = [];
    for (const [k, v] of Object.entries(want)) if (next[k] !== v) fails.push(`${k}: got ${next[k]}, want ${v}`);
    if (Object.keys(next).length !== Object.keys(want).length) fails.push(`keys: ${Object.keys(next).join(',')}`);
    if (incomplete.length !== 1 || !incomplete[0].startsWith('windows c_tests (1/3')) fails.push(`incomplete: ${incomplete.join('; ')}`);
    const cases = JSON.stringify(longCaseSeconds(reports));
    if (cases !== '{"a_tests":{"one":30,"two":4},"b_tests":{"one":9}}') fails.push(`long cases: ${cases}`);
    if (longCaseSeconds(reports.slice(0, 3)) !== null) fails.push('long cases out of a per-push run');
    if (fails.length > 0) {
        console.error(`refresh-ci-test-times self-test FAILED:\n  ${fails.join('\n  ')}`);
        process.exit(1);
    }
    console.log('refresh-ci-test-times self-test passed');
}

function gh(args) {
    return execFileSync('gh', args, { cwd: ROOT, encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
}

function fetchReports(runId) {
    const jobIds = gh(['api', `repos/{owner}/{repo}/actions/runs/${runId}/jobs`, '--paginate',
        '--jq', '.jobs[] | select(.conclusion != "skipped" and (.name | contains("tests (shard"))) | .id']).split(/\r?\n/).filter(Boolean);
    const reports = [];
    for (const id of jobIds) {
        const messages = gh(['api', `repos/{owner}/{repo}/check-runs/${id}/annotations`, '--paginate',
            '--jq', `.[] | select(.title == "${kTimesTitle}") | .message`]).split(/\r?\n/).filter(Boolean);
        for (const m of messages) {
            try { reports.push(JSON.parse(m)); } catch { console.warn(`job ${id}: unreadable ${kTimesTitle} annotation`); }
        }
    }
    return { jobs: jobIds.length, reports };
}

function main() {
    const args = process.argv.slice(2);
    if (args.includes('--self-test')) return selfTest();
    const i = args.indexOf('--run');
    const runId = i >= 0 ? args[i + 1] : '';
    if (!/^\d+$/.test(runId || '')) {
        console.error('usage: node tools/refresh-ci-test-times.js --run <run id> [--dry-run] | --self-test');
        process.exit(2);
    }
    const { jobs, reports } = fetchReports(runId);
    const longCases = longCaseSeconds(reports);
    if (longCases !== null) {
        const count = Object.values(longCases).reduce((n, c) => n + Object.keys(c).length, 0);
        const sum = Object.values(longCases).flatMap((c) => Object.values(c)).reduce((a, b) => a + b, 0);
        console.log(`long lane: ${reports.length} of ${jobs} shard(s) reported, ${count} cases, ${(sum / 3600).toFixed(1)} h`);
        if (reports.length !== jobs) { console.error('a shard is missing: nothing written'); process.exit(1); }
        if (args.includes('--dry-run')) return;
        const times = JSON.parse(fs.readFileSync(TIMES_FILE, 'utf8'));
        times.long_cases = longCases;
        times.long_cases_source = `run ${runId} (${new Date().toISOString().slice(0, 10)})`;
        fs.writeFileSync(TIMES_FILE, JSON.stringify(times, null, 2) + '\n');
        console.log(`wrote long_cases to ${path.relative(ROOT, TIMES_FILE)}`);
        return;
    }
    const { perOs, incomplete } = suiteSeconds(reports);
    if (Object.keys(perOs).length === 0) {
        console.error(`run ${runId}: ${jobs} shard job(s), no per-push ${kTimesTitle} annotations - nothing to refresh`);
        process.exit(1);
    }
    const times = JSON.parse(fs.readFileSync(TIMES_FILE, 'utf8'));
    const old = times.per_push || {};
    const next = mergeTimes(old, perOs);
    const oses = Object.keys(perOs).sort();
    console.log(`suite                    old ${oses.map((o) => o.padStart(8)).join('')}      new`);
    for (const suite of Object.keys(next)) {
        const cols = oses.map((o) => String(perOs[o][suite] !== undefined ? perOs[o][suite] : '-').padStart(8)).join('');
        console.log(`${suite.padEnd(22)} ${String(old[suite] !== undefined ? old[suite] : '-').padStart(5)} ${cols} ${String(next[suite]).padStart(8)}`);
    }
    for (const s of incomplete) console.log(`kept old entry (slices missing or failed): ${s}`);
    if (args.includes('--dry-run')) return;
    times.per_push = next;
    times.per_push_source = `run ${runId} (${new Date().toISOString().slice(0, 10)}), slowest of ${oses.join(', ')}`;
    fs.writeFileSync(TIMES_FILE, JSON.stringify(times, null, 2) + '\n');
    console.log(`wrote ${path.relative(ROOT, TIMES_FILE)}`);
}

main();
