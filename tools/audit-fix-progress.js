#!/usr/bin/env node
// ==============================================================================
// audit-fix-progress.js  —  which tasks of an audit fix plan are done?
// ==============================================================================
// An audit's fix plan is worked off in batches of about five tasks (.claude/workflows/gradus-fix.js): the tests of
// all five are written and built once, then the five fixes, each in its own commit, then one build runs every test.
// With that much work between two builds, an agent's word about what is finished is not enough. This script keeps the
// record (<audit dir>/progress.json) and decides. A task is done when
//   - every finding of it has at least one recorded test,
//   - this script saw each of those tests FAIL before the fix (or the test was declared to pass before it, with a
//     reason: a refuted finding, a documentation task),
//   - this script saw each of them PASS on the code of the newest commit, and
//   - the fix has a commit of its own, "fix(<plugin>): audit T1.1, ...", that no later commit reverts.
// Nobody can enter "done"; there is no command for it.
//
// Usage: node tools/audit-fix-progress.js <command> <audit dir> [options]
//   plan                        the batches that would follow from the present state (changes nothing)
//   start [--tasks T1.1,T1.2]   the open batch, or opens the next one (--tasks: with exactly these tasks; lifts a
//                               block on them). Needs a clean checkout.
//   red --cases <file>          builds the test programs, runs the named tests, records the failures. The file holds
//                               [{ "task", "findings": [], "exe", "name", "passes_before"?: "<reason>" }, ...]; a
//                               check that is no Catch2 test has "node": ["tools/x.js", "arg"] in place of exe + name.
//   green                       builds and runs every test of the open batch on the present code
//   block --task T1.1 --reason "..."   the task cannot be finished now; what needs it waits
//   status                      the open (else the newest) batch: per task done or what is missing
//   close --gate <log> [--gate <log>] [--pluginval <log> | --validator <log>] [--skip-suite "<exe>=<reason>"]
//                               closes the batch when every task is done or blocked, a green gate covers every test
//                               program the batch reaches, and pluginval passed when plugin or DSP code changed. On a
//                               machine without pluginval the SDK's validator stands in; the record says which ran
//   Options: --size N (tasks per batch, default 5), --build-dir <dir>, --out <dir> (build logs)
//   node tools/audit-fix-progress.js --self-test
// Prints one JSON object. Exit codes: 0 = as asked, 1 = not done / not as expected (see "problems"), 2 = usage.
// ==============================================================================
'use strict';

const { execFileSync, spawn, spawnSync } = require('child_process');
const crypto = require('crypto');
const fs = require('fs');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const WIN = process.platform === 'win32';
const CASE_TIMEOUT_MS = 300000;

const uniq = (xs) => [...new Set(xs)];
const reEscape = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
const caseKey = (c) => `${c.task}|${c.node ? `node ${c.node.join(' ')}` : `${c.exe}|${c.name}`}`;
// A commit that only changes these cannot change what a test program does.
const isBuildFile = (f) => !/\.md$|^specs\//.test(f);
const isProductCode = (f) => /^(dsp\/(include|src)|plugins\/[^/]+\/(src|resources))\//.test(f);

// ------------------------------------------------------------------------------
// The plan: task records (validated by audit-fix-tasks.js) and the user's rulings
// ------------------------------------------------------------------------------
function loadPlan(auditDir) {
    const r = require('./audit-fix-tasks.js').run([path.join(auditDir, 'tasks'), '--complete']);
    if (r.code !== 0) throw new Error(`the audit is not finished or its briefs do not validate:\n${r.err.join('\n')}`);
    return { tasks: JSON.parse(r.out).tasks, rulings: rulingsOf(fs.readFileSync(path.join(auditDir, 'fix-plan.md'), 'utf8')) };
}

/// The Ruling column of the table "Tasks that stop for the user's ruling": Map task id -> text (only filled cells).
function rulingsOf(planText) {
    const rows = planText.split(/\r?\n/).filter((l) => /^\|\s*T\d+\.\d+/.test(l)).map((l) => l.split(/(?<!\\)\|/).map((c) => c.trim()));
    const filled = rows.filter((c) => c.length >= 7 && c[5] && !/^(ask|-|—|none)$/i.test(c[5]));
    return new Map(filled.flatMap((c) => (c[1].match(/T\d+\.\d+/g) || []).map((id) => [id, c[5]])));
}

const needsRuling = (t, rulings) => t.ruling !== 'none' && !rulings.has(t.task_id);

// ------------------------------------------------------------------------------
// Batches
// ------------------------------------------------------------------------------
/// The next batch: the first open task of the plan, then the tasks that share the most of its files. A file counts
/// for less the more tasks touch it (54 of 55 Gradus tasks touch the CHANGELOG). Tasks of a later phase only fill up
/// a batch when the current phase has none left that could run.
function pickBatch(tasks, { done, unavailable, size }) {
    const users = tasks.flatMap((t) => uniq(t.touches.map((x) => x.file))).reduce((m, f) => m.set(f, (m.get(f) || 0) + 1), new Map());
    const filesOf = (t) => uniq(t.touches.map((x) => x.file));
    const grow = (batch) => {
        if (batch.length >= size) return batch;
        const has = new Set([...done, ...batch.map((t) => t.task_id)]);
        const ready = tasks.filter((t) => !has.has(t.task_id) && !unavailable.has(t.task_id) && t.prerequisites.every((p) => has.has(p)));
        if (!ready.length) return batch;
        const phase = Math.min(...ready.map((t) => t.phase));
        const inBatch = new Set(batch.flatMap(filesOf));
        const score = (t) => filesOf(t).filter((f) => inBatch.has(f)).reduce((s, f) => s + 1 / users.get(f), 0);
        const best = ready.filter((t) => t.phase === phase).map((t) => [score(t), t]).reduce((a, b) => (b[0] > a[0] + 1e-9 ? b : a))[1];
        return grow([...batch, best]);
    };
    const order = new Map(tasks.map((t, i) => [t.task_id, i]));
    return grow([]).sort((a, b) => order.get(a.task_id) - order.get(b.task_id));
}

const doneIds = (state) => new Set(state.batches.flatMap((b) => (b.closed ? b.closed.done : [])));
const openBatch = (state) => state.batches.find((b) => !b.closed) || null;
const unavailableIds = (plan, state) =>
    new Set([...Object.keys(state.blocked), ...plan.tasks.filter((t) => needsRuling(t, plan.rulings)).map((t) => t.task_id)]);

function planBatches(plan, state, size) {
    const unavailable = unavailableIds(plan, state);
    const more = (done, out) => {
        const b = pickBatch(plan.tasks, { done, unavailable, size });
        return b.length ? more(new Set([...done, ...b.map((t) => t.task_id)]), [...out, b]) : out;
    };
    const open = openBatch(state);
    return more(new Set([...doneIds(state), ...(open ? open.tasks : [])]), []);
}

// ------------------------------------------------------------------------------
// Test cases
// ------------------------------------------------------------------------------
/// What one run of one test says. `text` is Catch2's console output.
function resultOfCatch(text, exit) {
    const summary = /^test cases:\s*(\d+)\s*\|(.*)$/m.exec(text);
    if (exit === 0 && /All tests passed \(\d+ assertions? in 1 test case\)/.test(text)) return 'passed';
    if (summary && summary[1] === '1' && /\b1 failed\b(?! as expected)/.test(summary[2])) return 'failed';
    if (/No test cases matched/.test(text)) return 'no such test';
    return 'no verdict';
}

/// The first failing assertion, for the record and the reviewer.
function evidenceOf(text, result) {
    const lines = text.split(/\r?\n/);
    const at = result === 'failed' ? lines.findIndex((l) => /FAILED:/.test(l)) : -1;
    return (at >= 0 ? lines.slice(Math.max(0, at - 1), at + 10) : lines.filter((l) => l.trim()).slice(-6)).join('\n').slice(0, 1200);
}

/// A test's source text, to see whether it changed after it was seen failing. The repo's tests close a case with a
/// brace in column 0, or on the line that opens it.
function bodyOf(sources, name) {
    for (const [file, text] of sources) {
        const at = text.indexOf(`TEST_CASE("${name.replace(/["\\]/g, '\\$&')}"`);
        if (at < 0) continue;
        const rest = text.slice(at);
        const firstLine = rest.slice(0, rest.indexOf('\n'));
        const end = /\}\s*$/.test(firstLine) ? firstLine.length : rest.search(/^\}/m);
        return { file, hash: crypto.createHash('sha1').update(rest.slice(0, end).replace(/\r/g, '')).digest('hex') };
    }
    return null;
}

/// Problems in a --cases file.
function caseProblems(cases, batchTasks) {
    if (!Array.isArray(cases) || !cases.length) return ['the cases file holds no list of tests'];
    return cases.flatMap((c, i) => {
        const t = batchTasks.find((x) => x.task_id === c.task);
        const where = `case ${i + 1} (${c.name || (c.node || []).join(' ')})`;
        if (!t) return [`${where}: ${c.task} is not a task of the open batch`];
        const foreign = (c.findings || []).filter((f) => !t.finding_ids.includes(f));
        return [
            ...(Array.isArray(c.findings) && c.findings.length ? [] : [`${where}: "findings" is empty`]),
            ...(foreign.length ? [`${where}: ${foreign.join(', ')} does not belong to ${c.task}`] : []),
            ...(c.node ? (Array.isArray(c.node) && c.node.length ? [] : [`${where}: "node" must be a list`]) : c.exe && c.name ? [] : [`${where}: needs "exe" and "name", or "node"`]),
            ...(c.passes_before === undefined || String(c.passes_before).trim() ? [] : [`${where}: "passes_before" needs a reason`]),
        ];
    });
}

// ------------------------------------------------------------------------------
// The verdict
// ------------------------------------------------------------------------------
/// A task's own fix commits after the batch's base that still stand. `log` is oldest first: [{ sha, subject, body }].
function fixCommits(log, id) {
    const own = log.filter((c) => new RegExp(`^fix\\([\\w-]+\\): audit ${reEscape(id)}\\b(?!\\.\\d)`).test(c.subject));
    // Newest first, so that a revert which was itself reverted undoes nothing.
    const undone = [...log].reverse().reduce((gone, c) => {
        const target = gone.has(c.sha) ? null : /This reverts commit ([0-9a-f]{7,40})/.exec(c.body);
        const hit = target && log.find((x) => x.sha.startsWith(target[1]));
        return hit ? gone.add(hit.sha) : gone;
    }, new Set());
    return own.filter((c) => !undone.has(c.sha));
}

/// One task: { task, done, outcome, missing, commits, cases }.
/// ctx: { cases, log, blocked, sameCode(head) (no build-relevant change since that commit), bodyNow(case) }
function judge(t, ctx) {
    const cases = ctx.cases.filter((c) => c.task === t.task_id);
    const commits = fixCommits(ctx.log, t.task_id);
    const label = (c) => (c.node ? `node ${c.node.join(' ')}` : `"${c.name}"`);
    const uncovered = t.finding_ids.filter((f) => !cases.some((c) => c.findings.includes(f)));
    const refuted = cases.length > 0 && cases.every((c) => c.passes_before);
    const missing = [
        ...uncovered.map((f) => `${f} has no recorded test`),
        ...cases.filter((c) => !c.red).map((c) => `${label(c)} was never run before the fix`),
        ...cases.filter((c) => c.red && c.red.result !== (c.passes_before ? 'passed' : 'failed')).map((c) => `${label(c)} ${c.red.result} before the fix, expected: ${c.passes_before ? 'passed' : 'failed'}`),
        ...cases.filter((c) => !c.green).map((c) => `${label(c)} was not run after the fix`),
        ...cases.filter((c) => c.green && c.green.result !== 'passed').map((c) => `${label(c)} ${c.green.result} after the fix`),
        ...cases.filter((c) => c.green && c.green.result === 'passed' && (c.green.dirty || !ctx.sameCode(c.green.head))).map((c) => `${label(c)} passed, but not on the newest committed code: run "green" again`),
        ...(commits.length || refuted ? [] : [`no commit "fix(...): audit ${t.task_id}, ..."`]),
    ];
    const blocked = ctx.blocked[t.task_id];
    return {
        task: t.task_id,
        title: t.title,
        done: !blocked && !missing.length,
        outcome: blocked ? `blocked: ${blocked}` : missing.length ? 'open' : commits.length ? 'fixed' : 'refuted or nothing to change',
        missing: blocked ? [] : missing,
        commits: commits.map((c) => `${c.sha.slice(0, 9)} ${c.subject}`),
        cases: cases.map((c) => ({
            findings: c.findings,
            test: c.node ? `node ${c.node.join(' ')}` : `${c.exe} :: ${c.name}`,
            ...(c.passes_before ? { passes_before: c.passes_before } : {}),
            before: c.red ? c.red.evidence : null,
            after: c.green ? c.green.result : null,
            test_changed_since_red: Boolean(c.red && c.red.body && (ctx.bodyNow(c) || {}).hash !== c.red.body),
        })),
    };
}

/// Why a batch cannot close yet. logs: [{ file, text, mtime }]; suites: the test programs the batch reaches.
function closeProblems({ verdicts, gates, pluginval, validator, codeChanged, suites, skipped, newestCommitMs }) {
    const lastLine = (text) => text.split(/\r?\n/).map((l) => l.trim()).filter(Boolean).pop() || '';
    const stale = (l) => (l.mtime < newestCommitMs ? [`${l.file} is older than the newest commit that changes code`] : []);
    const covered = (exe) => gates.some((g) => new RegExp(`\\b${reEscape(exe)} cases=[1-9]`).test(lastLine(g.text)));
    return [
        ...verdicts.filter((v) => !v.done && !v.outcome.startsWith('blocked')).map((v) => `${v.task} is open: ${v.missing.join('; ')}`),
        ...(gates.length ? [] : ['no gate log given']),
        ...gates.filter((g) => !lastLine(g.text).startsWith('GATE GREEN')).map((g) => `${g.file} does not end with GATE GREEN: ${lastLine(g.text).slice(0, 200)}`),
        ...gates.flatMap(stale),
        ...suites.filter((s) => !covered(s) && !skipped[s]).map((s) => `no green gate covers ${s}, which the batch reaches`),
        ...(codeChanged && !pluginval && !validator ? ['plugin or DSP code changed: a pluginval log is needed'] : []),
        ...(validator ? [...(/^Result: [1-9]\d* tests passed, 0 tests failed\s*$/m.test(validator.text) ? [] : [`${validator.file} does not report 0 failed tests`]), ...stale(validator)] : []),
        ...(pluginval ? [...(/^\s*SUCCESS\s*$/m.test(pluginval.text) && !/\*\*\* FAILED|^\s*FAILED\b/m.test(pluginval.text) ? [] : [`${pluginval.file} does not report SUCCESS`]), ...stale(pluginval)] : []),
    ];
}

// ------------------------------------------------------------------------------
// The checkout, the build, the test programs
// ------------------------------------------------------------------------------
function repoAt(root) {
    const git = (...args) => execFileSync('git', args, { cwd: root, encoding: 'utf8', maxBuffer: 256 << 20, stdio: ['ignore', 'pipe', 'pipe'] });
    const lines = (s) => s.split(/\r?\n/).filter(Boolean);
    return {
        head: () => git('rev-parse', 'HEAD').trim(),
        /// Uncommitted paths, untracked ones included.
        dirty: () => lines(git('status', '--porcelain', '--untracked-files=all')).map((l) => l.slice(3).replace(/^.* -> /, '').replace(/^"|"$/g, '')),
        changed: (from, to) => lines(git('diff', '--name-only', from, ...(to ? [to] : []))),
        log: (from) => git('log', '--reverse', '--format=%H%x1f%ct%x1f%s%x1f%b%x1e', `${from}..HEAD`).split('\x1e').map((r) => r.trim()).filter(Boolean)
            .map((r) => r.split('\x1f')).map(([sha, time, subject, body]) => ({ sha, ms: Number(time) * 1000, subject, body: body || '' })),
        testSources: () => lines(git('ls-files', '--cached', '--others', '--exclude-standard', '--', 'dsp/tests', 'plugins', 'tests'))
            .filter((f) => /(^|\/)tests\/.*\.(cpp|mm|h)$/.test(f) && fs.existsSync(path.join(root, f))).map((f) => [f, fs.readFileSync(path.join(root, f), 'utf8')]),
    };
}

function toolsAt(root, { buildDir, out }) {
    const cmakeExe = 'C:/Program Files/CMake/bin/cmake.exe';
    const cmake = WIN && fs.existsSync(cmakeExe) ? cmakeExe : 'cmake';
    return {
        /// Builds the test programs; returns problems (errors, warnings).
        build: (exes, label) => {
            if (!exes.length) return [];
            fs.mkdirSync(out, { recursive: true });
            const log = path.join(out, `build-${label}.log`);
            const fd = fs.openSync(log, 'w');
            const args = ['--build', buildDir, '--config', 'Release', '--target', ...exes, '--', ...(WIN ? ['-m:4', '/nr:false'] : ['-j4'])];
            const r = spawnSync(cmake, args, { cwd: root, stdio: ['ignore', fd, fd] });
            fs.closeSync(fd);
            if (r.status !== 0) return [`the build failed (exit ${r.status}): ${log}`];
            const w = spawnSync(process.execPath, [path.join(__dirname, 'check-build-warnings.js'), log], { encoding: 'utf8' });
            return w.status === 0 ? [] : [`the build printed warnings (fix them now, the next build will not repeat them): ${w.stdout.trim().slice(0, 1500)}`];
        },
        run: (c) => new Promise((resolve) => {
            const exe = path.resolve(root, buildDir, 'bin', 'Release', `${c.exe}${WIN ? '.exe' : ''}`);
            // Catch2 reads , [ ] " \ in a test name as syntax unless they are escaped.
            const [cmd, args] = c.node ? [process.execPath, c.node] : [exe, [c.name.replace(/[\\,[\]"]/g, '\\$&')]];
            const p = spawn(cmd, args, { cwd: root, stdio: ['ignore', 'pipe', 'pipe'] });
            const chunks = [];
            const timer = setTimeout(() => p.kill(), CASE_TIMEOUT_MS);
            const finish = (exit, extra = '') => {
                clearTimeout(timer);
                const text = Buffer.concat(chunks).toString('utf8') + extra;
                const result = c.node ? (exit === 0 ? 'passed' : exit === 1 ? 'failed' : 'no verdict') : resultOfCatch(text, exit);
                resolve({ result, evidence: evidenceOf(text, result) });
            };
            p.stdout.on('data', (d) => chunks.push(d));
            p.stderr.on('data', (d) => chunks.push(d));
            p.on('error', (e) => finish(-1, `\n${e.message}`));
            p.on('close', (code) => finish(code));
        }),
        /// The test programs whose cases the change since `base` can reach. CMake files that configure the whole
        /// build are left out: they would name every suite of the repository.
        suites: (base) => {
            const affected = require('./affected-tests.js');
            const files = affected.changedFiles(base).filter((f) => !/^(CMakeLists\.txt|CMakePresets\.json)$|^cmake\//.test(f));
            const reached = [...affected.reach(base, files).reached].filter((f) => /(^|\/)tests\/.*\.(cpp|cc|cxx)$/i.test(f));
            return uniq(reached.map(affected.suiteOf).filter(Boolean).map((s) => s.replace(/ .*$/, ''))).sort();
        },
        readLog: (file) => ({ file, text: fs.readFileSync(path.resolve(root, file), 'utf8'), mtime: fs.statSync(path.resolve(root, file)).mtimeMs }),
    };
}

// ------------------------------------------------------------------------------
// Commands. Each returns { code, out }.
// ------------------------------------------------------------------------------
async function command(name, opts, { plan, repo, tools, stateFile, progressPath }) {
    const state = fs.existsSync(stateFile) ? JSON.parse(fs.readFileSync(stateFile, 'utf8')) : { version: 1, blocked: {}, batches: [] };
    const save = () => fs.writeFileSync(stateFile, `${JSON.stringify(state, null, 1)}\n`);
    const byId = new Map(plan.tasks.map((t) => [t.task_id, t]));
    const bad = (...problems) => ({ code: 1, out: { ok: false, problems } });
    const size = Number(opts.size) || 5;
    const dirtyFiles = () => repo.dirty().filter((f) => f !== progressPath);

    const statusOf = (b) => {
        const log = repo.log(b.base);
        const sources = repo.testSources();
        const unchanged = new Map();
        const sameCode = (head) => {
            if (!unchanged.has(head)) unchanged.set(head, !repo.changed(head, 'HEAD').some(isBuildFile));
            return unchanged.get(head);
        };
        const ctx = { cases: b.cases, log, blocked: state.blocked, sameCode, bodyNow: (c) => bodyOf(sources, c.name || '') };
        const verdicts = b.tasks.map((id) => judge(byId.get(id), ctx));
        const testsCommit = log.find((c) => new RegExp(`^test\\([\\w-]+\\): audit batch ${b.n}\\b`).test(c.subject));
        const closedDone = doneIds(state);
        return {
            batch: b.n, base: b.base, head: repo.head(), closed: Boolean(b.closed),
            tests_commit: testsCommit ? testsCommit.sha : null,
            all_done: verdicts.every((v) => v.done || v.outcome.startsWith('blocked')),
            tasks: verdicts,
            uncommitted: dirtyFiles(),
            plan: { tasks: plan.tasks.length, done: closedDone.size, blocked: Object.keys(state.blocked), waiting_for_ruling: plan.tasks.filter((t) => needsRuling(t, plan.rulings) && !closedDone.has(t.task_id)).map((t) => t.task_id) },
        };
    };
    const runAll = (cases) => Promise.all(cases.map((c) => tools.run(c)));
    const exesOf = (cases) => uniq(cases.filter((c) => c.exe).map((c) => c.exe)).sort();

    if (name === 'plan') {
        const open = openBatch(state);
        const describe = (ts) => ts.map((t) => `${t.task_id} (${t.estimate_min} min) ${t.title}`);
        return { code: 0, out: { ok: true, done: [...doneIds(state)], open: open ? { batch: open.n, tasks: open.tasks } : null, blocked: state.blocked, next: planBatches(plan, state, size).map(describe) } };
    }

    if (name === 'start') {
        const open = openBatch(state);
        const wanted = opts.tasks ? String(opts.tasks).split(',').map((s) => s.trim()).filter(Boolean) : null;
        if (open) {
            if (wanted && (wanted.length !== open.tasks.length || wanted.some((id) => !open.tasks.includes(id)))) return bad(`batch ${open.n} (${open.tasks.join(', ')}) is still open: finish it first`);
            return { code: 0, out: { ok: true, resumed: true, ...statusOf(open), records: open.tasks.map((id) => byId.get(id)), rulings: Object.fromEntries(open.tasks.filter((id) => plan.rulings.has(id)).map((id) => [id, plan.rulings.get(id)])) } };
        }
        if (dirtyFiles().length) return bad(`the checkout has uncommitted changes: ${dirtyFiles().slice(0, 10).join(', ')}`);
        const done = doneIds(state);
        if (wanted) {
            const has = new Set([...done, ...wanted]);
            const problems = wanted.flatMap((id) => {
                const t = byId.get(id);
                if (!t) return [`${id} is not in the plan`];
                return [
                    ...(done.has(id) ? [`${id} is already done`] : []),
                    ...(needsRuling(t, plan.rulings) ? [`${id} waits for the user's ruling: ${t.ruling_question}`] : []),
                    ...t.prerequisites.filter((p) => !has.has(p)).map((p) => `${id} needs ${p} first`),
                ];
            });
            if (problems.length) return bad(...problems);
            wanted.forEach((id) => { delete state.blocked[id]; });
        }
        const batch = wanted ? plan.tasks.filter((t) => wanted.includes(t.task_id)) : pickBatch(plan.tasks, { done, unavailable: unavailableIds(plan, state), size });
        if (!batch.length) return { code: 0, out: { ok: true, finished: true, done: done.size, tasks_in_plan: plan.tasks.length, blocked: state.blocked, held: plan.tasks.filter((t) => !done.has(t.task_id) && !state.blocked[t.task_id]).map((t) => t.task_id) } };
        const b = { n: state.batches.length + 1, tasks: batch.map((t) => t.task_id), base: repo.head(), cases: [], closed: null };
        state.batches.push(b);
        save();
        return { code: 0, out: { ok: true, resumed: false, ...statusOf(b), records: batch, rulings: Object.fromEntries(b.tasks.filter((id) => plan.rulings.has(id)).map((id) => [id, plan.rulings.get(id)])) } };
    }

    if (name === 'status') {
        const b = openBatch(state) || state.batches[state.batches.length - 1];
        if (!b) return bad('no batch was started yet');
        const s = statusOf(b);
        return { code: s.all_done ? 0 : 1, out: { ok: s.all_done, ...s, suites: tools.suites(b.base) } };
    }

    const b = openBatch(state);
    if (!b) return bad('no batch is open');

    if (name === 'red') {
        const given = JSON.parse(fs.readFileSync(opts.cases, 'utf8'));
        const problems = caseProblems(given, b.tasks.map((id) => byId.get(id)));
        const log = repo.log(b.base);
        const late = uniq(given.map((c) => c.task)).filter((id) => fixCommits(log, id).length).map((id) => `${id} already has its fix commit: a test run now cannot show the defect`);
        if (problems.length || late.length) return bad(...problems, ...late);
        const built = tools.build(exesOf(given), `batch${b.n}-red`);
        if (built.some((p) => /build failed/.test(p))) return bad(...built);
        const results = await runAll(given);
        const sources = repo.testSources();
        const recorded = given.map(({ task, findings, exe, name: test, node, passes_before }, i) => ({
            task, findings, ...(node ? { node } : { exe, name: test }), ...(passes_before ? { passes_before } : {}),
            red: { ...results[i], head: repo.head(), ...(node ? {} : { body: (bodyOf(sources, test) || {}).hash || null }) },
        }));
        const keys = new Set(recorded.map(caseKey));
        b.cases = [...b.cases.filter((c) => !keys.has(caseKey(c))), ...recorded];
        save();
        const uncovered = b.tasks.filter((id) => !state.blocked[id]).flatMap((id) => byId.get(id).finding_ids.filter((f) => !b.cases.some((c) => c.task === id && c.findings.includes(f))).map((f) => `${f} (${id}) has no recorded test yet`));
        const unexpected = recorded.filter((c) => c.red.result !== (c.passes_before ? 'passed' : 'failed')).map((c) => `${c.task} ${c.name || c.node.join(' ')}: ${c.red.result}, expected ${c.passes_before ? 'passed' : 'failed'}`);
        const unseen = recorded.filter((c) => c.exe && !c.red.body).map((c) => `${c.task} ${c.name}: no TEST_CASE("${c.name}" in the test sources, so a later change of it would not show`);
        const all = [...built, ...unexpected, ...unseen, ...uncovered];
        return { code: all.length ? 1 : 0, out: { ok: !all.length, problems: all, tests: recorded.map((c) => ({ task: c.task, test: c.name || c.node.join(' '), result: c.red.result, evidence: c.red.evidence })) } };
    }

    if (name === 'green') {
        const cases = b.cases.filter((c) => !state.blocked[c.task]);
        if (!cases.length) return bad('the open batch has no recorded test');
        const built = tools.build(exesOf(cases), `batch${b.n}-green`);
        if (built.some((p) => /build failed/.test(p))) return bad(...built);
        const results = await runAll(cases);
        const [head, dirty] = [repo.head(), dirtyFiles().some(isBuildFile)];
        cases.forEach((c, i) => { c.green = { ...results[i], head, dirty }; });
        save();
        const red = cases.filter((c) => c.green.result !== 'passed').map((c) => ({ task: c.task, test: c.name || c.node.join(' '), result: c.green.result, evidence: c.green.evidence }));
        const problems = [...built, ...red.map((r) => `${r.task} ${r.test}: ${r.result}`)];
        return { code: problems.length ? 1 : 0, out: { ok: !problems.length, problems, passed: cases.length - red.length, failing: red, ...(dirty ? { note: 'uncommitted changes: this run does not count for "done", run green again after the commit' } : {}) } };
    }

    if (name === 'block') {
        if (!b.tasks.includes(opts.task)) return bad(`${opts.task} is not a task of the open batch`);
        if (!opts.reason || !String(opts.reason).trim()) return bad('a block needs a --reason');
        if (fixCommits(repo.log(b.base), opts.task).length) return bad(`${opts.task} has a fix commit: revert it first (git revert), then block`);
        state.blocked[opts.task] = String(opts.reason).trim();
        // What needs it and is in the same batch cannot be finished either.
        const waiting = b.tasks.filter((id) => id !== opts.task && !state.blocked[id] && byId.get(id).prerequisites.includes(opts.task));
        save();
        return { code: 0, out: { ok: true, blocked: state.blocked, needs_it_in_this_batch: waiting } };
    }

    if (name === 'close') {
        const skipped = Object.fromEntries([].concat(opts['skip-suite'] || []).map((s) => [s.slice(0, s.indexOf('=')), s.slice(s.indexOf('=') + 1).trim()]).filter(([k, v]) => k && v));
        const s = statusOf(b);
        const files = repo.changed(b.base, 'HEAD');
        const buildCommits = repo.log(b.base).filter((c) => repo.changed(`${c.sha}^`, c.sha).some(isBuildFile));
        const problems = [
            ...(dirtyFiles().length ? [`uncommitted changes: ${dirtyFiles().slice(0, 10).join(', ')}`] : []),
            ...closeProblems({
                verdicts: s.tasks, gates: [].concat(opts.gate || []).map(tools.readLog), pluginval: opts.pluginval ? tools.readLog(opts.pluginval) : null,
                validator: opts.validator ? tools.readLog(opts.validator) : null,
                codeChanged: files.some(isProductCode), suites: files.some(isBuildFile) ? tools.suites(b.base) : [], skipped,
                newestCommitMs: Math.max(0, ...buildCommits.map((c) => c.ms)),
            }),
        ];
        if (problems.length) return bad(...problems);
        b.closed = { head: repo.head(), done: s.tasks.filter((t) => t.done).map((t) => t.task), checked_with: opts.pluginval ? 'pluginval' : opts.validator ? 'validator' : 'none', ...(Object.keys(skipped).length ? { skipped_suites: skipped } : {}) };
        save();
        return { code: 0, out: { ok: true, batch: b.n, done: b.closed.done, blocked: b.tasks.filter((id) => state.blocked[id]), total_done: doneIds(state).size, tasks_in_plan: plan.tasks.length } };
    }
    return { code: 2, out: { ok: false, problems: [`unknown command ${name}`] } };
}

// ------------------------------------------------------------------------------
// Self-test: a real git repository in a temp folder, a fake build and fake test programs
// ------------------------------------------------------------------------------
async function selfTest() {
    const assert = require('assert');
    const task = (id, extra = {}) => ({
        task_id: id, phase: Number(id[1]), title: `title ${id}`, finding_ids: [`F-${id}`], prerequisites: [], ruling: 'none', ruling_question: '',
        estimate_min: 30, touches: [{ file: 'CHANGELOG.md', symbols: ['+'] }], creates: [], ...extra,
    });
    const on = (file) => ({ touches: [{ file: 'CHANGELOG.md', symbols: ['+'] }, { file, symbols: ['f'] }] });

    // Catch2's own words.
    assert.strictEqual(resultOfCatch('All tests passed (3 assertions in 1 test case)\n', 0), 'passed');
    assert.strictEqual(resultOfCatch('test cases: 1 | 1 failed\nassertions: 4 | 3 passed | 1 failed\n', 42), 'failed');
    assert.strictEqual(resultOfCatch('test cases: 1 | 1 failed as expected\n', 0), 'no verdict');
    assert.strictEqual(resultOfCatch('All tests passed (9 assertions in 2 test cases)\n', 0), 'no verdict');
    assert.strictEqual(resultOfCatch('test cases: 2 | 1 passed | 1 failed\n', 1), 'no verdict');
    assert.strictEqual(resultOfCatch("No test cases matched '\"x\"'\nNo tests ran\n", 2), 'no such test');
    assert.match(evidenceOf('a\nx.cpp:3: FAILED:\n  CHECK( 1 == 2 )\n', 'failed'), /CHECK\( 1 == 2 \)/);

    // Rulings: only a filled Ruling cell counts.
    const table = '| Task | When | Question | Default this plan assumes | Ruling |\n|---|---|---|---|---|\n| T1.3 | before | (a) or (b)? | (a) | Default accepted |\n| T1.4 | before | q | d |  |\n| T1.5, T1.6 | before | q | d | (b) |\n| T1.7 | before | q | d | ask |\n';
    assert.deepStrictEqual([...rulingsOf(table).keys()], ['T1.3', 'T1.5', 'T1.6']);

    // Batches: related files first, prerequisites before what needs them, a later phase only to fill up.
    const ids = (ts) => ts.map((t) => t.task_id);
    const many = [task('T1.1', on('a.cpp')), task('T1.2', on('b.cpp')), task('T1.3', on('a.cpp')), task('T1.4', { ...on('a.cpp'), prerequisites: ['T1.2'] }), task('T2.1', on('a.cpp'))];
    const none = { done: new Set(), unavailable: new Set() };
    assert.deepStrictEqual(ids(pickBatch(many, { ...none, size: 2 })), ['T1.1', 'T1.3']);
    assert.deepStrictEqual(ids(pickBatch(many, { ...none, size: 4 })), ['T1.1', 'T1.2', 'T1.3', 'T1.4']);
    assert.deepStrictEqual(ids(pickBatch(many, { ...none, size: 5 })), ['T1.1', 'T1.2', 'T1.3', 'T1.4', 'T2.1']);
    assert.deepStrictEqual(ids(pickBatch(many, { done: new Set(), unavailable: new Set(['T1.2']), size: 5 })), ['T1.1', 'T1.3', 'T2.1']);

    // Fix commits: the whole id, and not a reverted one.
    const log = [
        { sha: 'a'.repeat(40), subject: 'fix(gradus): audit T1.1, slides', body: '' },
        { sha: 'b'.repeat(40), subject: 'fix(gradus): audit T1.10, presets', body: '' },
        { sha: 'c'.repeat(40), subject: 'Revert "fix(gradus): audit T1.1, slides"', body: `This reverts commit ${'a'.repeat(40)}.` },
    ];
    assert.strictEqual(fixCommits(log.slice(0, 2), 'T1.1').length, 1);
    assert.strictEqual(fixCommits(log, 'T1.1').length, 0);
    assert.strictEqual(fixCommits(log, 'T1.10').length, 1);
    const again = { sha: 'd'.repeat(40), subject: 'Reapply "fix(gradus): audit T1.1, slides"', body: `This reverts commit ${'c'.repeat(40)}.` };
    assert.strictEqual(fixCommits([...log, again], 'T1.1').length, 1);

    // Closing: the gate must be green, newer than the code and name every suite.
    const good = { verdicts: [{ task: 'T1.1', done: true, outcome: 'fixed', missing: [] }], gates: [{ file: 'g', text: 'x\nGATE GREEN gradus_tests cases=3 assertions=9 wall=1s\n', mtime: 10 }], pluginval: { file: 'p', text: 'Completed\nSUCCESS\n', mtime: 10 }, codeChanged: true, suites: ['gradus_tests'], skipped: {}, newestCommitMs: 5 };
    assert.deepStrictEqual(closeProblems(good), []);
    assert.match(closeProblems({ ...good, suites: ['gradus_tests', 'ruinae_tests'] }).join(), /no green gate covers ruinae_tests/);
    assert.deepStrictEqual(closeProblems({ ...good, suites: ['gradus_tests', 'ruinae_tests'], skipped: { ruinae_tests: 'why' } }), []);
    assert.match(closeProblems({ ...good, newestCommitMs: 11 }).join(), /older than the newest commit/);
    assert.match(closeProblems({ ...good, gates: [{ ...good.gates[0], text: 'GATE RED 1 problem' }] }).join(), /does not end with GATE GREEN/);
    assert.match(closeProblems({ ...good, pluginval: null }).join(), /pluginval log is needed/);
    assert.match(closeProblems({ ...good, pluginval: { ...good.pluginval, text: '*** FAILED\n' } }).join(), /does not report SUCCESS/);
    const validated = (text) => closeProblems({ ...good, pluginval: null, validator: { file: 'v', text, mtime: 10 } }).join();
    assert.strictEqual(validated('Result: 47 tests passed, 0 tests failed\n'), '');
    assert.match(validated('Result: 46 tests passed, 1 tests failed\n'), /does not report 0 failed/);

    // The whole path, on a repository.
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'audit-fix-progress-'));
    try {
        const git = (...a) => execFileSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@example.invalid', '-c', 'commit.gpgsign=false', '-c', 'core.hooksPath=/dev/null', ...a], { cwd: root, stdio: 'pipe' });
        const put = (f, text) => { fs.mkdirSync(path.dirname(path.join(root, f)), { recursive: true }); fs.writeFileSync(path.join(root, f), text); };
        const commit = (msg, ...files) => { git('add', '--', ...files); git('commit', '-q', '-m', msg); };
        const test = 'plugins/p/tests/a_test.cpp';
        const body = (n) => `TEST_CASE("one, two", "[p]") {\n    CHECK(f() == ${n});\n}\nTEST_CASE("three", "[p]") { CHECK(true); }\n`;
        git('init', '-q');
        put('plugins/p/src/a.cpp', 'int f() { return 0; }\n');
        commit('start', 'plugins/p/src/a.cpp');

        const results = new Map();   // what the fake test programs answer
        const builds = [];
        const tools = {
            build: (exes) => { builds.push(exes); return []; },
            run: async (c) => ({ result: results.get(c.name), evidence: `evidence of ${c.name}` }),
            suites: () => ['p_tests'],
            readLog: (f) => ({ file: f, text: f === 'gate' ? 'GATE GREEN p_tests cases=2' : 'SUCCESS', mtime: Date.now() + 5000 }),
        };
        const plan = {
            tasks: [task('T1.1', { finding_ids: ['F-1', 'F-2'] }), task('T1.2', { prerequisites: ['T1.1'] }), task('T1.3', { ruling: 'before', ruling_question: 'which?' }), task('T1.4', { prerequisites: ['T1.2'] })],
            rulings: new Map(),
        };
        const progressPath = 'specs/x/progress.json';
        const stateFile = path.join(root, progressPath);
        put('specs/x/README.md', 'x\n');
        commit('specs', 'specs/x/README.md');
        const repo = repoAt(root);
        const run = (name, opts = {}) => command(name, opts, { plan, repo, tools, stateFile, progressPath });
        const casesFile = path.join(root, '.git', 'cases.json');
        const cases = (list) => { fs.writeFileSync(casesFile, JSON.stringify(list)); return { cases: casesFile }; };
        const problems = (r) => (r.out.problems || []).join('\n');
        const c1 = { task: 'T1.1', findings: ['F-1', 'F-2'], exe: 'p_tests', name: 'one, two' };
        const c2 = { task: 'T1.2', findings: ['F-T1.2'], exe: 'p_tests', name: 'three' };

        assert.match(problems(await run('status')), /no batch/);
        put('plugins/p/src/a.cpp', 'changed\n');
        assert.match(problems(await run('start')), /uncommitted changes/);
        git('checkout', '--', 'plugins/p/src/a.cpp');
        assert.match(problems(await run('start', { tasks: 'T1.2' })), /T1\.2 needs T1\.1 first/);
        assert.match(problems(await run('start', { tasks: 'T1.3' })), /waits for the user's ruling: which\?/);
        let r = await run('start', { size: 2 });
        assert.deepStrictEqual(r.out.tasks.map((t) => t.task), ['T1.1', 'T1.2']);
        assert.deepStrictEqual(r.out.plan.waiting_for_ruling, ['T1.3']);
        assert.strictEqual((await run('start')).out.resumed, true);

        // Red: wrong owner, a test that passes already, an uncovered finding, then right.
        assert.match(problems(await run('red', cases([{ ...c1, findings: ['F-T1.2'] }]))), /does not belong to T1\.1/);
        put(test, body(1));
        results.set('one, two', 'passed').set('three', 'failed');
        assert.match(problems(await run('red', cases([c1]))), /one, two: passed, expected failed[\s\S]*F-T1\.2 \(T1\.2\) has no recorded test/);
        results.set('one, two', 'failed');
        r = await run('red', cases([c1, c2]));
        assert.strictEqual(r.code, 0, problems(r));
        assert.deepStrictEqual(builds[builds.length - 1], ['p_tests']);
        commit('test(p): audit batch 1, failing tests', test);

        // The fix of T1.1; T1.2 stays open.
        put('plugins/p/src/a.cpp', 'int f() { return 1; }\n');
        results.set('one, two', 'passed');
        r = await run('green');
        assert.match(problems(r), /T1\.2 three: failed/);
        assert.match(r.out.note, /does not count/);
        commit('fix(p): audit T1.1, one', 'plugins/p/src/a.cpp');
        r = await run('status');
        assert.match(r.out.tasks[0].missing.join(), /not on the newest committed code/);
        await run('green');
        r = await run('status');
        assert.strictEqual(r.code, 1);
        assert.strictEqual(r.out.tasks[0].done, true);
        assert.strictEqual(r.out.tasks[0].cases[0].test_changed_since_red, false);
        assert.match(r.out.tests_commit, /^[0-9a-f]{40}$/);
        assert.match(r.out.tasks[1].missing.join(), /"three" failed after the fix.*no commit "fix\(\.\.\.\): audit T1\.2/);
        assert.match(problems(await run('red', cases([c1]))), /already has its fix commit/);
        assert.match(problems(await run('close', { gate: 'gate', pluginval: 'pv' })), /T1\.2 is open/);

        // A documentation commit does not make the run stale; a changed test shows.
        put('README.md', 'x\n');
        commit('docs: x', 'README.md');
        assert.strictEqual((await run('status')).out.tasks[0].done, true);
        put(test, body(2));
        commit('test(p): loosen', test);
        r = await run('status');
        assert.strictEqual(r.out.tasks[0].done, false);
        assert.strictEqual(r.out.tasks[0].cases[0].test_changed_since_red, true);
        git('revert', '--no-edit', 'HEAD');
        await run('green');

        // T1.2 cannot be finished: blocked, and the batch closes without it.
        assert.match(problems(await run('block', { task: 'T1.1', reason: 'x' })), /has a fix commit/);
        assert.match(problems(await run('block', { task: 'T1.2' })), /needs a --reason/);
        assert.strictEqual((await run('block', { task: 'T1.2', reason: 'threshold not reachable' })).code, 0);
        r = await run('close', { gate: 'gate', pluginval: 'pv' });
        assert.strictEqual(r.code, 0, problems(r));
        assert.deepStrictEqual(r.out.done, ['T1.1']);

        // What needs the blocked task waits; naming the task lifts the block.
        commit('chore: progress', progressPath);
        r = await run('start');
        assert.strictEqual(r.out.finished, true);
        assert.deepStrictEqual(r.out.held, ['T1.3', 'T1.4']);
        r = await run('start', { tasks: 'T1.2' });
        assert.deepStrictEqual([r.out.batch, r.out.tasks[0].task, r.out.plan.blocked], [2, 'T1.2', []]);

        // A refuted finding: its test passes on the old code, with a reason, and no fix commit is needed.
        results.set('three', 'passed');
        assert.match(problems(await run('red', cases([{ ...c2, passes_before: ' ' }]))), /needs a reason/);
        assert.strictEqual((await run('red', cases([{ ...c2, passes_before: 'refuted: the queue never fills' }]))).code, 0);
        await run('green');
        r = await run('status');
        assert.strictEqual(r.code, 0);
        assert.match(r.out.tasks[0].outcome, /refuted/);
    } finally {
        fs.rmSync(root, { recursive: true, force: true });
    }
    console.log('audit-fix-progress: self-test passed');
}

// ------------------------------------------------------------------------------
async function main(argv) {
    if (argv.includes('--self-test')) { await selfTest(); return 0; }
    const [name, dir, ...rest] = argv;
    const usage = (msg) => { process.stderr.write(`audit-fix-progress: ${msg}\n`); return 2; };
    if (!['plan', 'start', 'red', 'green', 'block', 'status', 'close'].includes(name)) return usage('usage: node tools/audit-fix-progress.js <plan|start|red|green|block|status|close> <audit dir> [options]');
    if (!dir || dir.startsWith('--')) return usage('name the audit folder, e.g. specs/gradus-audit');
    const known = ['size', 'tasks', 'cases', 'task', 'reason', 'gate', 'pluginval', 'validator', 'skip-suite', 'build-dir', 'out'];
    const opts = {};
    for (let i = 0; i < rest.length; i += 2) {
        const key = rest[i].replace(/^--/, '');
        if (!rest[i].startsWith('--') || !known.includes(key) || rest[i + 1] === undefined) return usage(`unknown option or missing value: ${rest[i]}`);
        opts[key] = opts[key] === undefined ? rest[i + 1] : [].concat(opts[key], rest[i + 1]);
    }
    if (name === 'red' && !opts.cases) return usage('red needs --cases <file>');
    const auditDir = path.resolve(ROOT, dir);
    const stateFile = path.join(auditDir, 'progress.json');
    const plan = loadPlan(auditDir);
    const r = await command(name, opts, {
        plan, repo: repoAt(ROOT), stateFile, progressPath: path.relative(ROOT, stateFile).replace(/\\/g, '/'),
        tools: toolsAt(ROOT, { buildDir: opts['build-dir'] || (WIN ? 'build/windows-x64-release' : 'build/linux-release'), out: path.resolve(opts.out || path.join(os.tmpdir(), 'audit-fix-progress')) }),
    });
    process.stdout.write(`${JSON.stringify(r.out, null, 1)}\n`);
    return r.code;
}

if (require.main === module) {
    main(process.argv.slice(2)).then((code) => { process.exitCode = code; }, (e) => {
        process.stderr.write(`audit-fix-progress: ${e.message}\n`);
        process.exitCode = 2;
    });
}
