// Lane CI record reader of Krate Demo Phase 4 (specs/krate-demo-phase4 tasks.md T012, plan §3.16, SC-020, FR-086).
// Node built-ins plus the gh CLI (2.89.0 here), run by the main loop after the user's pull request (T025); never by an
// agent and never from a gate. Reads the job and its annotations only: the token on this box reads no logs.
//
//   node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id>   writes records/ci.md; exit 0 = SC-020 passes
//   node specs/krate-demo-phase4/evidence/lane-ci-read.mjs --self-test  judges in-memory cases; calls no gh
//
// Endpoints (gh substitutes {owner} and {repo} from the checkout):
//   GitHub REST "List jobs for a workflow run" (fields id, name, conclusion, html_url),
//     https://docs.github.com/en/rest/actions/workflow-jobs
//   GitHub REST "List check run annotations" (fields annotation_level notice / warning / failure, title, message),
//     https://docs.github.com/en/rest/checks/runs#list-check-run-annotations
//   `gh api --paginate --slurp` wraps every page into one outer JSON array (`gh api --help`, gh 2.89.0).
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(HERE, '..', '..', '..');
const RECORD = path.join(HERE, 'records', 'ci.md');
const JOB_NAME = 'orchestrator-windows';
const USAGE = 'Usage: node specs/krate-demo-phase4/evidence/lane-ci-read.mjs <run id> | --self-test';

// FR-086: the nine notice titles, one per run: step 4 to 12 of demo-ci.yml.
export const TITLES = [
  'typecheck', 'lint', 'vitest', 'contract tests', 'presentation wire tests',
  'no-ai self-test', 'no-ai check', 'plugin-names self-test', 'plugin-names check',
];

// Pure verdict over the job object and its annotations. Returns { pass, problems, warnings }: problems name every
// reason for a fail; warnings are recorded, never judged (plan §3.16: a runner-image warning is not ours).
export function judge(job, annotations) {
  const problems = [];
  if (!job) {
    problems.push(`no job named '${JOB_NAME}'`);
  } else if (job.conclusion !== 'success') {
    problems.push(`job conclusion '${job.conclusion}', expected 'success'`);
  }
  for (const a of annotations) {
    if (a.annotation_level === 'failure') problems.push(`failure annotation ${a.title}: ${a.message}`);
  }
  const counts = new Map();
  for (const a of annotations) {
    if (a.annotation_level === 'notice') counts.set(a.title, (counts.get(a.title) ?? 0) + 1);
  }
  for (const t of TITLES) {
    const n = counts.get(t) ?? 0;
    if (n === 0) problems.push(`notice title '${t}' missing`);
    else if (n > 1) problems.push(`notice title '${t}' ${n} times, expected once`);
  }
  for (const t of [...counts.keys()].sort()) {
    if (!TITLES.includes(t)) problems.push(`notice title '${t}' is not one of the nine of FR-086`);
  }
  const warnings = annotations.filter((a) => a.annotation_level === 'warning');
  return { pass: problems.length === 0, problems, warnings };
}

function gh(args) {
  const r = spawnSync('gh', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  if (r.error) throw new Error(`gh could not start: ${r.error.message}`);
  if (r.status !== 0) throw new Error(`gh ${args.join(' ')} exited ${r.status}: ${r.stderr.trim()}`);
  return JSON.parse(r.stdout);
}

function oneLine(text) {
  return String(text ?? '').replace(/\r?\n/g, '\n  ');
}

function readRun(runId) {
  const jobs = gh(['api', `repos/{owner}/{repo}/actions/runs/${runId}/jobs`]).jobs ?? [];
  const job = jobs.find((j) => j.name === JOB_NAME) ?? null;
  const annotations = job
    ? gh(['api', '--paginate', '--slurp', `repos/{owner}/{repo}/check-runs/${job.id}/annotations`]).flat()
    : [];
  const verdict = judge(job, annotations);
  const runUrl = job ? String(job.html_url).replace(/\/job\/\d+$/, '') : '(no job)';
  const lines = [
    '# Lane CI record (SC-020)',
    '',
    `Written by \`specs/krate-demo-phase4/evidence/lane-ci-read.mjs ${runId}\` on ${new Date().toISOString()}.`,
    '',
    `- Run: ${runUrl}`,
    `- Job: \`${JOB_NAME}\`${job ? ` (${job.html_url})` : ' not found'}`,
    `- Job conclusion: ${job ? job.conclusion : '(none)'}`,
    `- Verdict: ${verdict.pass ? 'PASS' : 'FAIL'}`,
    '',
    `## Annotations (${annotations.length})`,
    '',
    ...annotations.map((a) => `- ${a.annotation_level} ${a.title}: ${oneLine(a.message)}`),
    '',
  ];
  if (verdict.warnings.length) {
    lines.push(`Warnings recorded, not judged: ${verdict.warnings.length}.`, '');
  }
  if (!verdict.pass) lines.push('## Problems', '', ...verdict.problems.map((p) => `- ${p}`), '');
  fs.writeFileSync(RECORD, lines.join('\n'));
  console.log(`${verdict.pass ? 'PASS' : 'FAIL'}: ${path.relative(REPO_ROOT, RECORD)}`);
  for (const p of verdict.problems) console.error(`  ${p}`);
  return verdict.pass ? 0 : 1;
}

function selfTest() {
  const notices = (titles) => titles.map((t) => ({ annotation_level: 'notice', title: t, message: `${t} passed` }));
  const job = (conclusion) => ({ id: 1, name: JOB_NAME, conclusion, html_url: 'https://example.invalid/runs/1/job/1' });
  const cases = [
    { name: 'success with exactly the nine titles passes', job: job('success'), ann: notices(TITLES), pass: true },
    {
      name: 'one title missing fails naming it', job: job('success'), ann: notices(TITLES.filter((t) => t !== 'no-ai check')),
      pass: false, mention: "'no-ai check'",
    },
    {
      name: 'a title twice fails', job: job('success'), ann: notices([...TITLES, 'vitest']),
      pass: false, mention: "'vitest'",
    },
    {
      name: 'an unknown notice title fails', job: job('success'), ann: notices([...TITLES, 'extra step']),
      pass: false, mention: "'extra step'",
    },
    {
      name: 'a failure annotation fails', job: job('success'),
      ann: [...notices(TITLES), { annotation_level: 'failure', title: 'lint', message: 'eslint failed' }],
      pass: false, mention: 'failure',
    },
    { name: 'conclusion failure fails', job: job('failure'), ann: notices(TITLES), pass: false, mention: "'failure'" },
    {
      name: 'an extra warning annotation passes and is recorded', job: job('success'),
      ann: [...notices(TITLES), { annotation_level: 'warning', title: 'runner image', message: 'windows-2022 notice' }],
      pass: true, warning: 'runner image',
    },
  ];
  const bad = [];
  for (const c of cases) {
    let r;
    try {
      r = judge(c.job, c.ann);
    } catch (e) {
      bad.push(`${c.name}: threw ${e.message}`);
      continue;
    }
    if (r.pass !== c.pass) bad.push(`${c.name}: pass ${r.pass}, expected ${c.pass} (${r.problems.join('; ')})`);
    if (c.pass && r.problems.length !== 0) bad.push(`${c.name}: problems on a pass: ${r.problems.join('; ')}`);
    if (!c.pass && r.problems.length === 0) bad.push(`${c.name}: a fail with no problem named`);
    if (c.mention && !r.problems.some((p) => p.includes(c.mention))) {
      bad.push(`${c.name}: no problem names ${c.mention} (${r.problems.join('; ')})`);
    }
    if (c.warning && !r.warnings.some((w) => w.title === c.warning)) bad.push(`${c.name}: warning '${c.warning}' not recorded`);
  }
  if (bad.length) {
    for (const b of bad) console.error(`FAIL ${b}`);
    return 1;
  }
  console.log(`${cases.length} cases OK`);
  return 0;
}

function main(argv) {
  if (argv[0] === '--self-test' && argv.length === 1) return selfTest();
  if (argv.length !== 1 || !/^\d+$/.test(argv[0])) {
    console.error(USAGE);
    return 2;
  }
  return readRun(argv[0]);
}

process.exitCode = main(process.argv.slice(2));
