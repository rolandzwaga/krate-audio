#!/usr/bin/env node
// ==============================================================================
// audit-report.js — the data side of the economical audit workflows (.claude/workflows/{innexus,ruinae,seraphis,vorago,gradus}-audit.js)
// ==============================================================================
// The audit's agents write small JSON files under <audit dir>/work/ and this script does everything that
// needs no judgement: it checks the files, merges and numbers the findings, prints only what one agent needs, and
// writes report.md, fix-plan.md and the task briefs. Agents wrote those documents in the Membrum audit: 2.8 MB of
// text that restated findings which already existed as data.
//
//   node tools/audit-report.js check <file>     validate one work file; prints the ids it holds
//   node tools/audit-report.js merge            hunt files -> findings.json; prints the counts and the args
//                                                       of the verify stage
//   node tools/audit-report.js show <id...>     the full text of these findings
//   node tools/audit-report.js digest [--severity low,...] [--surviving]     one line per finding
//   node tools/audit-report.js coverage         which files each hunter read or left out
//   node tools/audit-report.js render --date YYYY-MM-DD     report.md, fix-plan.md, tasks/T<phase>.<n>.md
//
// Options: --plugin <name>, required, one of PLUGINS below; --dir <audit dir>, default: the plugin's `dir`.
// To audit another plugin with this script, add it to PLUGINS.
//
// Work files:
//   work/hunt/<hunter>.json      { findings: [finding], covered: [path], not_checked: [text] }
//   work/duplicates.json         { groups: [["<hunter>#<n>", ...]] }, n counting from 1: written by whoever runs the
//                                merge, after reading the titles. The first of a group is kept. Nothing else is
//                                merged: neighbouring lines in one file are often two different defects.
//   work/hunt/followup-<k>.json  the same, written after the merge; its findings are numbered <prefix>-F<k><nn>
//   work/verdicts/<name>.json    { round: 1 | 2, verdicts: [{ id, verdict, severity, reasoning }] }
//   work/promotions.json         { promotions: [{ id, severity, reason }] }
//   work/critic.json             { gaps: [{ area, files, risk, brief }] }
//   work/plan.json               { phases: [{ n, name, goal }], tasks: [task record + fix_notes] }
//   work/summary.md              the one-page summary
// ==============================================================================
'use strict';

const fs = require('fs');
const path = require('path');

const argv = process.argv.slice(2);
const option = (name, fallback) => (argv.includes(name) ? argv[argv.indexOf(name) + 1] : fallback);
const OPTIONS_WITH_VALUE = ['--plugin', '--dir', '--severity', '--date'];
const positional = argv.filter((a, i) => !a.startsWith('--') && !OPTIONS_WITH_VALUE.includes(argv[i - 1]));
const GUARDED = (plugin) => `Left out because a permanent check guards it: allocation in \`process()\`, the state and preset paths, block size and sample rate (the rows in \`plugins/${plugin}/tests/block_rate_baseline.txt\` are known), editor windows and zoom, compiler warnings, fast-math and portability. Left out by choice: documentation drift, duplicated code and general code quality.`;
/// name: as shown; prefix: of the finding ids; dir: the audit folder; scope: what the report says was left out;
/// literature: an extra rule for tasks with the LITERATURE flag.
const PLUGINS = {
    innexus: {
        name: 'Innexus', prefix: 'INX', dir: 'specs/innexus-audit', scope: GUARDED('innexus'),
        literature: ' The mono harmonic sieve is never disabled globally and nothing may inflate per-partial bandwidth.',
    },
    ruinae: {
        name: 'Ruinae', prefix: 'RUI', dir: 'specs/ruinae-audit-2',
        scope: `This audit covers what the audit of 2026-11-16 (\`specs/ruinae-audit/\`) did not: the published literature, new measurements, code changed since commit 536d8af3, and whether that audit's critical, high and medium fixes still hold. ${GUARDED('ruinae')}`,
        literature: '',
    },
    seraphis: {
        name: 'Seraphis', prefix: 'SER', dir: 'specs/seraphis-audit', scope: GUARDED('seraphis'),
        literature: '',
    },
    vorago: {
        name: 'Vorago', prefix: 'VOR', dir: 'specs/vorago-audit',
        scope: `The parts Vorago shares with Seraphis (harmonic cloud, body, atmosphere, reverb core, life modulators) belong to the Seraphis audit (\`specs/seraphis-audit/\`). Effects ruled engine-limited in Phase 13d were not reported again. ${GUARDED('vorago')}`,
        literature: '',
    },
    gradus: {
        name: 'Gradus', prefix: 'GRA', dir: 'specs/gradus-audit',
        scope: `This audit covers what the two audits of July 2026 (\`specs/_analysis_/gradus-audit-plan.md\`, \`specs/gradus-midi-flow-audit-plan.md\`) did not: code rewritten since commit 73fd6c48, the musical behaviour of every mode and lane, the published literature, new measurements, and whether the July fixes still hold. Defects of the shared arpeggiator engine that the Ruinae audit (\`specs/ruinae-audit-2/\`) reported are not repeated. ${GUARDED('gradus')}`,
        literature: '',
    },
};
const PLUGIN = option('--plugin');
const { name: NAME, prefix: PREFIX, dir: DEFAULT_DIR, scope: SCOPE, literature: LITERATURE_RULE } = PLUGINS[PLUGIN] || {};
const DIR = option('--dir', DEFAULT_DIR);
const work = (...p) => path.join(DIR, 'work', ...p);

const SEVERITIES = ['critical', 'high', 'medium', 'low'];
const VERDICTS = ['confirmed', 'plausible', 'refuted'];
const FLAGS = ['CROSS-PLUGIN IMPACT', 'STATE-COMPAT', 'PRESET-IMPACT', 'LITERATURE', 'UI', 'THREADING', 'MACOS', 'VERIFY-FIRST'];
const RECORD_KEYS = ['task_id', 'phase', 'title', 'finding_ids', 'prerequisites', 'flags', 'model', 'exclusive', 'ruling',
    'ruling_question', 'estimate_min', 'touches', 'creates'];
const MEDIUM_BATCH = 5;

// ---- Reading ----------------------------------------------------------------
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const readJsonOr = (file, fallback) => (fs.existsSync(file) ? readJson(file) : fallback);
const jsonFiles = (dir) => (fs.existsSync(dir) ? fs.readdirSync(dir).filter((n) => n.endsWith('.json')).sort() : []);
const pad = (n, width) => String(n).padStart(width, '0');
const isStr = (v) => typeof v === 'string' && v.trim() !== '';
const followupNumber = (name) => (/^followup-(\d)\.json$/.exec(path.basename(name)) || [])[1];
const withFollowupIds = (name, findings) =>
    findings.map((f, i) => ({ ...f, id: `${PREFIX}-F${followupNumber(name)}${pad(i + 1, 2)}`, hunter: path.basename(name, '.json') }));

/// Every finding with its votes resolved.
function loadFindings() {
    const merged = readJsonOr(work('findings.json'), null);
    if (!merged) throw new Error(`${work('findings.json')} does not exist: run merge first`);
    const followups = jsonFiles(work('hunt')).filter(followupNumber)
        .flatMap((n) => withFollowupIds(n, readJson(work('hunt', n)).findings));
    const promotions = new Map(readJsonOr(work('promotions.json'), { promotions: [] }).promotions.map((p) => [p.id, p]));
    const votes = jsonFiles(work('verdicts'))
        .map((n) => readJson(work('verdicts', n)))
        .flatMap((v) => v.verdicts.map((x) => ({ ...x, round: v.round })))
        .sort((a, b) => a.round - b.round);
    return [...merged.findings, ...followups].map((f) => resolve(f, promotions.get(f.id), votes.filter((v) => v.id === f.id)));
}

/// One vote decides. A critical or high finding dies only on two refutals: a disagreement, or a second round that the
/// agent ceiling cut off, leaves it PLAUSIBLE.
function resolve(f, promotion, votes) {
    const standing = votes.filter((v) => v.verdict !== 'refuted');
    const reported = promotion ? promotion.severity : f.severity;
    const needed = ['critical', 'high'].includes(reported) ? 2 : 1;
    const status = votes.length === 0 ? 'UNVERIFIED'
        : standing.length === 0 && votes.length >= needed ? 'REFUTED'
            : votes.length > standing.length || standing.some((v) => v.verdict === 'plausible') ? 'PLAUSIBLE'
                : 'CONFIRMED';
    return {
        ...f,
        status,
        reported_severity: f.severity,
        severity: standing.length ? standing[standing.length - 1].severity : reported,
        promotion_reason: promotion ? promotion.reason : '',
        notes: votes.map((v) => `Round ${v.round}, ${v.verdict}: ${v.reasoning}`),
    };
}

const bySeverity = (a, b) => SEVERITIES.indexOf(a.severity) - SEVERITIES.indexOf(b.severity) || a.id.localeCompare(b.id);
const surviving = (findings) => findings.filter((f) => f.status !== 'REFUTED').sort(bySeverity);

// ---- check ------------------------------------------------------------------
const missing = (o, keys) => keys.filter((k) => !isStr(o && o[k])).map((k) => `${k} is missing or empty`);
const label = (what, i, problems) => problems.map((p) => `${what} ${i + 1}: ${p}`);

const checkFinding = (f) => [
    ...missing(f, ['title', 'file', 'line', 'problem', 'consequence', 'evidence', 'suggested_fix']),
    ...(SEVERITIES.includes(f.severity) ? [] : [`severity must be one of ${SEVERITIES.join(' / ')}`]),
    ...(isStr(f.file) && !fs.existsSync(f.file) ? [`file ${f.file} does not exist (repo-relative path, one file)`] : []),
    ...(['critical', 'high'].includes(f.severity) && !isStr(f.failing_test) ? ['a critical or high finding needs failing_test'] : []),
];
const checkVerdict = (known) => (v) => [
    ...missing(v, ['id', 'reasoning']),
    ...(known.has(v.id) ? [] : [`unknown finding ${v.id}`]),
    ...(VERDICTS.includes(v.verdict) ? [] : [`verdict must be one of ${VERDICTS.join(' / ')}`]),
    ...(SEVERITIES.includes(v.severity) ? [] : [`severity must be one of ${SEVERITIES.join(' / ')}`]),
];
const checkPromotion = (known) => (p) => [
    ...missing(p, ['id', 'reason']),
    ...(known.has(p.id) ? [] : [`unknown finding ${p.id}`]),
    ...(SEVERITIES.slice(0, 3).includes(p.severity) ? [] : ['severity must be critical / high / medium']),
];

/// The plan's own rules. tools/audit-fix-tasks.js checks the record format again on the rendered briefs.
function checkPlan(plan) {
    const wanted = new Set(surviving(loadFindings()).map((f) => f.id));
    const owners = (plan.tasks || []).flatMap((t) => (t.finding_ids || []).map((id) => [id, t.task_id]));
    const assigned = new Map(owners);
    const phases = new Set((plan.phases || []).map((p) => p.n));
    return [
        ...[...wanted].filter((id) => !assigned.has(id)).map((id) => `${id} is in no task`),
        ...owners.filter(([id]) => !wanted.has(id)).map(([id, t]) => `${t}: ${id} is refuted or unknown`),
        ...owners.filter(([id, t]) => assigned.get(id) !== t).map(([id, t]) => `${id} is in ${t} and in ${assigned.get(id)}`),
        ...(plan.tasks || []).flatMap((t) => [
            ...RECORD_KEYS.filter((k) => !(k in t)).map((k) => `${t.task_id}: ${k} is missing`),
            ...(t.flags || []).filter((f) => !FLAGS.includes(f)).map((f) => `${t.task_id}: unknown flag ${f}`),
            ...(phases.has(t.phase) ? [] : [`${t.task_id}: phase ${t.phase} is not in phases`]),
            ...(isStr(t.fix_notes) ? [] : [`${t.task_id}: fix_notes is missing`]),
        ]),
    ];
}

function check(file) {
    const data = readJson(file);
    const name = path.basename(file);
    const folder = path.basename(path.dirname(file));
    const knownIds = () => new Set(loadFindings().map((f) => f.id));
    const list = (key) => (Array.isArray(data[key]) ? data[key] : null);
    const each = (key, what, fn) => (list(key) ? list(key).flatMap((x, i) => label(what, i, fn(x))) : [`${key} must be a list`]);
    const problems = folder === 'hunt'
        ? [...each('findings', 'finding', checkFinding), ...(list('covered') ? [] : ['covered must be a list']),
            ...(list('not_checked') ? [] : ['not_checked must be a list'])]
        : folder === 'verdicts'
            ? [...each('verdicts', 'verdict', checkVerdict(knownIds())), ...([1, 2].includes(data.round) ? [] : ['round must be 1 or 2'])]
            : name === 'promotions.json' ? each('promotions', 'promotion', checkPromotion(knownIds()))
                : name === 'critic.json' ? each('gaps', 'gap', (g) => missing(g, ['area', 'files', 'risk', 'brief']))
                    : name === 'plan.json' ? checkPlan(data)
                        : [`${file} is not a known work file`];
    if (problems.length) throw new Error(problems.join('\n'));
    const ids = followupNumber(name) ? withFollowupIds(name, data.findings).map((f) => `${f.id} ${f.severity}`) : [];
    return [`OK ${file}`, ...ids].join('\n');
}

// ---- merge ------------------------------------------------------------------
const severest = (list) => SEVERITIES.find((s) => list.some((f) => f.severity === s));
const withCopies = (f, copies) => ({
    ...f,
    severity: severest([f, ...copies]),
    also: copies.map((c) => `${c.hunter}: ${c.title}. ${c.problem} Fix proposed there: ${c.suggested_fix}`),
});

function merge() {
    if (jsonFiles(work('verdicts')).length) throw new Error('verdicts exist: a new merge would renumber the findings they name');
    const names = jsonFiles(work('hunt')).filter((n) => !followupNumber(n));
    const problems = names.flatMap((n) => {
        try { check(work('hunt', n)); return []; } catch (e) { return [`${n}: ${e.message}`]; }
    });
    if (problems.length) throw new Error(problems.join('\n'));
    const raw = names.map((n) => path.basename(n, '.json')).flatMap((hunter) =>
        readJson(work('hunt', `${hunter}.json`)).findings.map((f, i) => ({ ref: `${hunter}#${i + 1}`, ...f, hunter })));
    const byRef = new Map(raw.map((f) => [f.ref, f]));
    const { groups } = readJsonOr(work('duplicates.json'), { groups: [] });
    const grouped = groups.flat();
    const wrong = grouped.filter((r, i) => !byRef.has(r) || grouped.indexOf(r) !== i);
    if (wrong.length) throw new Error(`duplicates.json: unknown or listed twice: ${wrong.join(', ')}`);
    const copiesOf = new Map(groups.map(([first, ...rest]) => [first, rest.map((r) => byRef.get(r))]));
    const folded = new Set(groups.flatMap(([, ...rest]) => rest));
    const findings = raw.filter((f) => !folded.has(f.ref))
        .map((f) => (copiesOf.has(f.ref) ? withCopies(f, copiesOf.get(f.ref)) : f))
        .sort((a, b) => SEVERITIES.indexOf(a.severity) - SEVERITIES.indexOf(b.severity))
        .map((f, i) => ({ id: `${PREFIX}-${pad(i + 1, 3)}`, ...f }));
    fs.writeFileSync(work('findings.json'), `${JSON.stringify({ findings }, null, 1)}\n`);

    const count = (s) => findings.filter((f) => f.severity === s).length;
    const ids = (list) => list.map((f) => f.id);
    const singles = ids(findings.filter((f) => ['critical', 'high'].includes(f.severity)));
    const medium = findings.filter((f) => f.severity === 'medium').sort((a, b) => a.file.localeCompare(b.file));
    const batches = Array.from({ length: Math.ceil(medium.length / MEDIUM_BATCH) }, (_, i) =>
        ids(medium.slice(i * MEDIUM_BATCH, (i + 1) * MEDIUM_BATCH)));
    return [
        `hunters: ${names.length} (${names.map((n) => path.basename(n, '.json')).join(', ')})`,
        `findings: ${raw.length} raw, ${findings.length} after merging duplicates`,
        `critical ${count('critical')}, high ${count('high')}, medium ${count('medium')}, low ${count('low')}`,
        `verification: ${singles.length} Opus (one per critical / high finding) + ${batches.length} Sonnet (medium, batches of ${MEDIUM_BATCH}) + 1 Sonnet screen of the low findings`,
        'args of the verify stage:',
        JSON.stringify({ stage: 'verify', singles, batches, low: count('low') }),
    ].join('\n');
}

// ---- show, digest, coverage --------------------------------------------------
const findingText = (f) => [
    `${f.id} | ${f.severity} | ${f.status} | ${f.title}`,
    `At: ${f.file}:${f.line} (hunter ${f.hunter})`,
    `Problem: ${f.problem}`,
    `Consequence: ${f.consequence}`,
    `Evidence: ${f.evidence}`,
    `Suggested fix: ${f.suggested_fix}`,
    ...(isStr(f.failing_test) ? [`Failing test: ${f.failing_test}`] : []),
    ...((f.sources || []).length ? [`Sources: ${f.sources.join('; ')}`] : []),
    ...((f.also || []).length ? [`Also reported as: ${f.also.join('; ')}`] : []),
].join('\n');

function show(ids) {
    const byId = new Map(loadFindings().map((f) => [f.id, f]));
    return ids.map((id) => {
        if (!byId.has(id)) throw new Error(`unknown finding ${id}`);
        return findingText(byId.get(id));
    }).join('\n\n');
}

function digest() {
    const only = option('--severity', SEVERITIES.join(',')).split(',');
    const all = loadFindings().sort(bySeverity);
    return (argv.includes('--surviving') ? surviving(all) : all)
        .filter((f) => only.includes(f.severity))
        .map((f) => `${f.id} | ${f.severity} | ${f.status} | ${f.file}:${f.line} | ${f.title}`)
        .join('\n');
}

const coverage = () => jsonFiles(work('hunt')).map((n) => {
    const h = readJson(work('hunt', n));
    return `${path.basename(n, '.json')}\n  read: ${h.covered.join(', ')}\n  not checked: ${h.not_checked.join('; ') || 'nothing'}`;
}).join('\n');

// ---- render -----------------------------------------------------------------
const cell = (s) => String(s).replace(/\|/g, '\\|').replace(/\s*\n\s*/g, ' ');
const table = (head, rows) => [`| ${head.join(' | ')} |`, `|${head.map(() => '---').join('|')}|`,
    ...rows.map((r) => `| ${r.map(cell).join(' | ')} |`)].join('\n');
/// Finding text comes from agents: a heading, a quote or an unclosed code fence would change the document's structure.
const body = (s) => {
    const text = String(s).replace(/^(\s*)(#{1,6} |>)/gm, '$1\\$2');
    const fences = (text.match(/^\s*```/gm) || []).length;
    return fences % 2 ? text.replace(/^(\s*)```/gm, '$1\\```') : text;
};
const field = (name, s) => `**${name}.**${/^\s*```/.test(s) ? '\n\n' : ' '}${body(s)}`;

const findingSection = (level) => (f) => [
    `${'#'.repeat(level)} ${f.id} — ${cell(f.title)}`,
    `**Severity:** ${f.severity}${f.severity === f.reported_severity ? '' : ` (reported as ${f.reported_severity})`} | **Verdict:** ${f.status} | **Hunter:** ${f.hunter} | **At:** \`${f.file}:${f.line}\``,
    field('Problem', f.problem),
    field('Consequence', f.consequence),
    field('Evidence', f.evidence),
    field('Suggested fix', f.suggested_fix),
    ...(isStr(f.failing_test) ? [field('Failing test', f.failing_test)] : []),
    ...((f.sources || []).length ? [`**Sources.** ${f.sources.map(body).join('; ')}`] : []),
    ...((f.also || []).length ? [`**Also reported as.** ${f.also.map(body).join('; ')}`] : []),
    ...(f.promotion_reason ? [`**Raised from low.** ${body(f.promotion_reason)}`] : []),
    ...(f.notes.length ? [`**Verification.** ${f.notes.map(body).join('\n\n')}`] : ['**Verification.** None: nobody checked this finding. Write its failing test first.']),
].join('\n\n');

function renderReport(findings, critic, date) {
    const alive = surviving(findings);
    const refuted = findings.filter((f) => f.status === 'REFUTED');
    const statuses = ['CONFIRMED', 'PLAUSIBLE', 'UNVERIFIED'];
    const n = (list, s, v) => list.filter((f) => f.severity === s && f.status === v).length;
    const probes = fs.existsSync(path.join(DIR, 'probes')) ? fs.readdirSync(path.join(DIR, 'probes')).sort() : [];
    return [
        `# ${NAME} audit — ${date}`,
        `Plugin version ${readJsonOr(`plugins/${PLUGIN}/version.json`, {}).version || 'unknown'}. Fix plan: [fix-plan.md](fix-plan.md).`,
        '## 1. Summary', fs.readFileSync(work('summary.md'), 'utf8').trim(),
        '## 2. Statistics',
        table(['Severity', ...statuses, 'Total'], SEVERITIES.map((s) => [s, ...statuses.map((v) => n(alive, s, v)), alive.filter((f) => f.severity === s).length])),
        `Refuted: ${refuted.length}. CONFIRMED = the verifier agreed; PLAUSIBLE = the verifiers disagreed or could not settle it; UNVERIFIED = nobody checked it (the low findings, by design, and anything the agent ceiling cut off).`,
        '## 3. Scope',
        SCOPE,
        '```text', coverage(), '```',
        '## 4. Measurements',
        probes.length ? probes.map((p) => `- [${p}](probes/${p})`).join('\n') : 'No probe results.',
        '## 5. Findings',
        ...SEVERITIES.flatMap((s) => {
            const group = alive.filter((f) => f.severity === s);
            return group.length ? [`### ${s[0].toUpperCase()}${s.slice(1)}`, ...group.map(findingSection(4))] : [];
        }),
        '## Appendix A — Refuted findings',
        refuted.length ? table(['ID', 'Title', 'File', 'Why'], refuted.map((f) => [f.id, f.title, `${f.file}:${f.line}`, f.notes[f.notes.length - 1]])) : 'None.',
        '## Appendix B — Gaps the critic named',
        critic.gaps.length ? critic.gaps.map((g) => `- **${g.area}** (${g.files}): ${cell(g.risk)}`).join('\n') : 'None.',
    ].join('\n\n') + '\n';
}

const HOW_TO = `1. Write the failing test the brief names and see it fail. A defect in a shared DSP header gets its test in dsp/tests/unit/<layer>/.
2. Implement the fix.
3. Build: \`"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target ${PLUGIN}_tests -- -m:2\`. Add ${NAME} when plugin sources changed and dsp_<layer>_tests when a dsp/ file changed. Zero warnings.
4. Gate: \`node tools/run-gate.js --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' ${PLUGIN}_tests\`. When a dsp/include or plugins/shared file was modified, add the executables that \`node tools/header-consumers.js --tag '[${PLUGIN}]'\` names.
5. pluginval when plugin sources changed (\`tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/${NAME}.vst3"\`), then clang-tidy (\`./tools/run-clang-tidy.ps1 -Target ${PLUGIN} -BuildDir build/windows-ninja -Jobs 4\`).
6. Commit. Never amend, never push.

The briefs are generated from the audit's findings. They name the place, the evidence, the intended fix and the test; read the code around each anchor before you edit it. Line numbers are those of the audited commit and move: search for the quoted code.`;

const FLAG_TEXT = `- **CROSS-PLUGIN IMPACT**: touches dsp/include/krate/dsp/ or plugins/shared/. List every consumer (grep -rl the header), fix the root cause there, build and gate every consumer.
- **STATE-COMPAT**: changes the saved state. One writer and one apply path; append fields at the end or bump the version and gate the read on it; released states must keep loading, with a test that loads bytes in that layout. Never renumber an ID or swap a parameter type.
- **PRESET-IMPACT**: changes how a factory preset sounds or what it holds. Change presets only through tools/${PLUGIN}_preset_generator.cpp; re-run the audibility probe and list the numbers before and after per affected preset. A change the user would hear as a different preset needs the user's ruling.
- **LITERATURE**: new formulas or constants carry their source in a code comment and in a test against the published value or a signal with known content.${LITERATURE_RULE}
- **UI**: never remove an interaction to fix a bug; bulk editor.uidesc changes go through an XSLT stylesheet; rerun \`node tools/gen-screenshots.js ${PLUGIN}\`.
- **THREADING**: a deterministic interleaving test, plus a ThreadSanitizer run where the repo supports it. Hand state to the audio thread through a transfer object or an atomic, never a lock, and never free on the audio thread.
- **MACOS**: run tools/macos-fastmath-repro.sh, tools/lint-apple-globals.js, tools/lint-ieee-flag-sets.js and tools/check-portability.js.
- **VERIFY-FIRST**: at least one finding of the task is not confirmed. Its failing test doubles as the check: if the test passes on unchanged code, keep the test, change nothing for that finding and record it as refuted.`;

const PARALLEL_TEXT = `Each brief opens with its task record. \`touches\` lists the existing files and functions the task edits ("*" = the whole file, "+" = it only adds lines), \`creates\` the new files. Two tasks may run together when they share no (file, symbol) pair other than "+", create no common file, neither is \`exclusive\` and neither is a prerequisite of the other. \`Processor::render\` is split into regions named \`render:<stage>\`. \`node tools/audit-fix-tasks.js ${DIR}/tasks\` prints and validates the task list.`;

/// VERIFY-FIRST follows from the verdicts, so the planner cannot forget it.
const completeFlags = (byId) => (t) => {
    const unsure = t.finding_ids.some((id) => byId.get(id).status !== 'CONFIRMED');
    return { ...t, flags: [...new Set([...t.flags.filter((f) => f !== 'VERIFY-FIRST'), ...(unsure ? ['VERIFY-FIRST'] : [])])] };
};
const touchText = (t) => [...t.touches.map((x) => `\`${x.file}\`: ${x.symbols.join(', ')}`), ...t.creates.map((c) => `new file \`${c}\``)];

function renderPlan(plan, byId, date) {
    const rulings = plan.tasks.filter((t) => t.ruling !== 'none');
    const ofPhase = (p) => plan.tasks.filter((t) => t.phase === p.n);
    return [
        `# ${NAME} audit fix plan — ${date}`,
        `Companion report: [report.md](report.md). One brief per task under [tasks/](tasks/); an implementer reads the brief. Generated by tools/audit-report.js.`,
        '## How to execute a task', HOW_TO,
        '## Flags', FLAG_TEXT,
        '## Parallel execution', PARALLEL_TEXT,
        '## Phases',
        table(['Phase', 'Name', 'Goal', 'Tasks', 'Estimate (min)'], plan.phases.map((p) => [p.n, p.name, p.goal, ofPhase(p).length, ofPhase(p).reduce((sum, t) => sum + t.estimate_min, 0)])),
        'Tasks that stop for the user\'s ruling',
        table(['Task', 'When', 'Question', 'Default this plan assumes', 'Ruling'], rulings.map((t) => [t.task_id, t.ruling, t.ruling_question, t.ruling_default || '', ''])),
        ...plan.phases.flatMap((p) => [`## Phase ${p.n} — ${p.name}`, p.goal, ...ofPhase(p).map((t) => [
            `### ${t.task_id} — ${t.title}`, '',
            `- Findings: ${t.finding_ids.map((id) => `${id} (${byId.get(id).severity}, ${byId.get(id).status})`).join(', ')}`,
            `- Flags: ${t.flags.join(', ') || 'none'}. Model: ${t.model}. Runs alone: ${t.exclusive ? 'yes' : 'no'}. Ruling: ${t.ruling}. Estimate: ${t.estimate_min} min.`,
            `- Prerequisites: ${t.prerequisites.join(', ') || 'none'}`,
            `- Touches: ${touchText(t).join('; ')}`,
            `- Brief: [tasks/${t.task_id}.md](tasks/${t.task_id}.md)`].join('\n'))]),
    ].join('\n\n') + '\n';
}

const renderBrief = (byId) => (t) => {
    const findings = t.finding_ids.map((id) => byId.get(id));
    const record = Object.fromEntries(RECORD_KEYS.map((k) => [k, t[k]]));
    return [
        `# ${t.task_id} — ${t.title}`,
        `\`\`\`json\n${JSON.stringify(record, null, 2)}\n\`\`\``,
        '## Findings', ...findings.map(findingSection(3)),
        '## Code anchors', findings.map((f) => `- ${f.id}: \`${f.file}:${f.line}\` (search for the code quoted in its evidence; line numbers move)`).join('\n'),
        '## 1. Failing test', findings.map((f) => `- ${f.id}: ${isStr(f.failing_test) ? body(f.failing_test) : 'write one that fails for the reason given under Problem'}`).join('\n'),
        '## 2. Fix', body(t.fix_notes), findings.map((f) => `- ${f.id}: ${body(f.suggested_fix)}`).join('\n'),
        '## 3. Build and gate', `The standard steps of fix-plan.md${t.flags.length ? `, plus the obligations of ${t.flags.join(', ')} ("## Flags")` : ''}.`,
        '## 4. Acceptance', 'Every test above passes, no threshold is relaxed, and each consequence listed under Findings no longer occurs.',
        '## Scope', `${touchText(t).map((x) => `- ${x}`).join('\n')}\n\nLeave every other function alone: another task may own it.`,
    ].join('\n\n') + '\n';
};

function render(date) {
    if (!/^\d{4}-\d{2}-\d{2}$/.test(date || '')) throw new Error('render needs --date YYYY-MM-DD');
    check(work('plan.json'));
    const findings = loadFindings();
    const byId = new Map(findings.map((f) => [f.id, f]));
    const planned = readJson(work('plan.json'));
    const plan = { ...planned, tasks: planned.tasks.map(completeFlags(byId)) };
    const tasksDir = path.join(DIR, 'tasks');
    fs.mkdirSync(tasksDir, { recursive: true });
    fs.readdirSync(tasksDir).filter((n) => /^T\d+\.\d+\.md$/.test(n)).forEach((n) => fs.rmSync(path.join(tasksDir, n)));
    fs.writeFileSync(path.join(DIR, 'report.md'), renderReport(findings, readJsonOr(work('critic.json'), { gaps: [] }), date));
    fs.writeFileSync(path.join(DIR, 'fix-plan.md'), renderPlan(plan, byId, date));
    plan.tasks.forEach((t) => fs.writeFileSync(path.join(tasksDir, `${t.task_id}.md`), renderBrief(byId)(t)));
    return `wrote report.md, fix-plan.md and ${plan.tasks.length} briefs in ${DIR}; now run: node tools/audit-fix-tasks.js ${tasksDir} --complete`;
}

// ---- main -------------------------------------------------------------------
const [command, ...rest] = positional;
const commands = {
    check: () => check(rest[0]),
    merge,
    show: () => show(rest),
    digest,
    coverage,
    render: () => render(option('--date')),
};
if (!NAME || !commands[command] || (['check', 'show'].includes(command) && !rest.length)) {
    console.error('usage: node tools/audit-report.js check <file> | merge | show <id...> | digest [--severity s,...] [--surviving] | coverage | render --date YYYY-MM-DD   --plugin ' + Object.keys(PLUGINS).join('|') + ' [--dir <audit dir>]');
    process.exitCode = 2;
} else {
    try {
        console.log(commands[command]());
    } catch (e) {
        console.error(e.message);
        process.exitCode = 1;
    }
}
