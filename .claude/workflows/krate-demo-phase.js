// EDITING THIS SCRIPT WHILE A RUN CAN STILL BE RESUMED (rule inherited from profundum-phase.js, 2026-10-13):
// Resume (resumeFromRunId) replays agent() calls by a hash CHAINED over every call in spawn
// order. Changing the TEXT of any prompt that an earlier call in the run already used — a gate's
// rules, a fixer's rules, a label, CONTEXT, APP_DIR — re-runs that call AND every call after it
// (implementers included; they rewrite code). Skipping a call breaks the chain the same way.
// So, for a phase whose build is in flight or may be resumed:
//   1. never change a prompt's text; add an ARGUMENT that defaults to the old behaviour;
//   2. after every resume, read the newest agent-*.meta.json label once; if it is not the call
//      you meant to resume from, TaskStop immediately;
//   3. a task named in args.retry_tasks needs its rewritten tasks.md section ON DISK first;
//   4. a user ruling is recorded in the spec's FR/SC ROW FIRST, then Clarifications, then tasks.
// Pure comments and new, unused arguments are safe to add at any time.
//
// Cloned from krate-manager-phase.js (2026-12-13). Differences, all because Krate Demo is a TypeScript
// orchestrator plus a C++ demo host plus plugin-side C++ (the Presentation API), and because its live
// evidence needs the user:
//   - no "roadmap" / "roadmap-encode" stages: specs/Krate-demo-roadmap.md was written and its rulings
//     encoded on 2026-12-13, and its "Open Questions" section is empty;
//   - gate lanes are chosen in code from the files a group touches: orchestrator (tsc, eslint, vitest,
//     node --test), native (capped build, tools/run-gate.js on the cases the change reaches, plugin
//     lints; C++ gate rules from profundum-phase.js BUILD_CMDS_SHARDED), tooling (tools/*.js, workflow YAML);
//   - no agent builds a plugin bundle target, runs pluginval, tools/gen-screenshots.js, a recorder or an
//     authoring trial: those lanes need the user (a bundle build installs into the system VST3 folder).
//     Tasks write them as scripts under specs/<slug>/evidence/ and list them in evidence/lanes.md;
//     compliance closes their rows as "pending-lane", and the roadmap is not marked while one is open;
//   - a fourth stage, "verify", runs compliance and the report again after the main loop ran those lanes
//     (a build-stage resume only works inside one session, and a fresh build run would re-implement);
//   - agents wait on long commands in calls of at most 270 s (user, 2026-12-08: the prompt cache lives
//     5 minutes; block-rate-fix.js has the same rule);
//   - build cap -m:2, gate --share 4, tidy -Jobs 4: the standing caps of the single-lane fix workflows
//     (the roadmap's "-m:8" is the ceiling, not the setting);
//   - the legacy replay arguments of profundum-phase.js are left out: this workflow has no earlier runs;
//   - args.build_tree {dir, configure} moves every C++ build and gate of a phase into its own build tree
//     (Phase 1, CQ8: the spike's probe option must never reach the main tree's cache);
//   - args.gate_prefix puts a command in front of every C++ gate and single-case run (Phase 11, PD18: a test
//     profile of its own, so editor cases neither contact the update server nor touch the user's preset folder).
export const meta = {
  name: 'krate-demo-phase',
  description: 'Speckit-style pipeline for one Krate Demo roadmap phase (the application that replays an LLM-written demonstration file on a real plugin and produces a video): specify (spec→challenge→clarify-scan), plan (encode grill answers→plan→challenge→tasks), build (implement→gate→comply), verify (comply again after the lanes that need the user). Adversarial agents check every artifact; the user is grilled between specify and plan. Nothing commits.',
  whenToUse: 'When building a phase of Krate Demo from specs/Krate-demo-roadmap.md (phases 1 to 27 except 21, which was removed; Windows only: apps/krate-demo, the demo host, the plugin-side Presentation API; phase 27 changes the published plugins on all three OSes). Flow per phase N: (1) run args {phase: N, stage: "specify"} — returns clarification questions; (2) the MAIN LOOP grills the user (grill-me skill) until every question is resolved; (3) run {phase: N, stage: "plan", clarifications: {...answers...}}; (4) the user reviews spec/plan/tasks; (5) run {phase: N, stage: "build"}; (6) if it returns AWAITING_MAIN_LOOP_LANES, the main loop runs the lanes in specs/krate-demo-phase<N>/evidence/lanes.md (asking the user first where a lane says so), then runs {phase: N, stage: "verify"}. Artifacts land in specs/krate-demo-phase<N>/. Nothing commits, nothing pushes.',
  phases: [
    { title: 'Specify', detail: 'spec.md with FR/SC from the roadmap phase and the source-plan sections it carries', model: 'opus' },
    { title: 'Challenge Spec', detail: 'parallel skeptics + bounded revision loop', model: 'opus' },
    { title: 'Clarify Scan', detail: 'speckit.clarify-style ambiguity questionnaire for the user grill', model: 'opus' },
    { title: 'Encode Clarifications', detail: 'integrate grill answers into spec, gate on unresolved', model: 'opus' },
    { title: 'Plan', detail: 'plan.md, tool/library/SDK choices verified against real docs and the repo', model: 'opus' },
    { title: 'Challenge Plan', detail: 'spec coverage, contract + safety, dependency reality skeptics + revision', model: 'opus' },
    { title: 'Tasks', detail: 'dependency-ordered tasks.md with parallel groups and the lanes that need the user', model: 'opus' },
    { title: 'Dispatch', detail: 'parse tasks.md into executable groups', model: 'sonnet' },
    { title: 'Implement', detail: 'one agent per task, TDD, disjoint files', model: 'opus' },
    { title: 'Build+Test', detail: 'orchestrator / native / tooling gate (sonnet reporter), bounded fix loop (opus fixer)', model: 'opus' },
    { title: 'Comply', detail: 'adversarial FR/SC/constraint verification, real output only', model: 'opus' },
    { title: 'Report', detail: 'compliance.md + honest gap list (sonnet); roadmap marked done if COMPLETE (haiku)', model: 'sonnet' },
    { title: 'Cleanup', detail: 'node tools/clean-test-output.js --apply (haiku)', model: 'haiku' },
  ],
}

// ---------------------------------------------------------------------------
// Args
// ---------------------------------------------------------------------------
// Tolerate args arriving as a JSON string (some launch paths stringify).
let A = args
if (typeof A === 'string') {
  try { A = JSON.parse(A) } catch (e) { throw new Error(`args arrived as unparseable string: ${A}`) }
}
A = A || {}
const STAGES = ['specify', 'plan', 'build', 'verify']
const stage = A.stage
if (!STAGES.includes(stage)) throw new Error(`args.stage must be one of ${STAGES.join(', ')}, got: ${JSON.stringify(stage)}. Usage: {phase: 1, stage: "specify"|"plan"|"build"|"verify", clarifications?: {...}}`)
const phaseNum = A.phase
if (!(Number.isInteger(phaseNum) && phaseNum >= 1 && phaseNum <= 27 && phaseNum !== 21)) {
  throw new Error(`args.phase must be an integer roadmap phase number from 1 to 27 other than 21 (removed: Krate Demo is Windows-only), got: ${JSON.stringify(phaseNum)}. Usage: {phase: 1, stage: "specify"|"plan"|"build"|"verify", clarifications?: {...}}`)
}
// args.unblock: task ids whose cached status "blocked" has been RULED ON by the user (the decision is recorded in
// spec/plan/tasks). On a resume those results are treated as done so the stage continues past the stop.
const unblocked = Array.isArray(A.unblock) ? A.unblock.map(String) : []
// args.retry_tasks: task ids whose tasks.md section was REWRITTEN after a user ruling. The task prompt gains a
// marker so the cached (blocked) result is bypassed and the task re-executes against the new section.
const retryTasks = Array.isArray(A.retry_tasks) ? A.retry_tasks.map(String) : []
// args.retry_epochs / args.gate_epochs: {"Group 3": 5} re-measures ONE group's gate on a resume after a main-loop
// fix (gate_epochs: the gate only; retry_epochs: also the retry_tasks implementers of that group).
const groupKey = (name) => String(name).split(/\s+[—-]\s+/)[0]
const retryEpoch = (name) => (A.retry_epochs && A.retry_epochs[groupKey(name)]) || 1
const gateEpoch = (name) => (A.gate_epochs && A.gate_epochs[groupKey(name)]) || retryEpoch(name)

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------
const ROADMAP = 'specs/Krate-demo-roadmap.md'
// The source the roadmap was written from ("plan §N", "add. §N"). Named SOURCE_PLAN so that it is never confused with
// the phase's own plan.md (PLAN below).
const SOURCE_PLAN = 'specs/ai_vst_demo_production_system_plan.md'
const PROBE_RESULTS = 'specs/krate-demo/probes/results.md'
const APP_DIR = 'apps/krate-demo'
// Top-level specs/<slug>/spec.md, the layout tools/gen-specs-index.js discovers.
const SLUG = `krate-demo-phase${phaseNum}`
const DIR = `specs/${SLUG}`
const SPEC = `${DIR}/spec.md`
const PLAN = `${DIR}/plan.md`
const TASKS = `${DIR}/tasks.md`
const COMPLIANCE = `${DIR}/compliance.md`
const EVIDENCE = `${DIR}/evidence`
const LANES_DOC = `${EVIDENCE}/lanes.md`

// ---------------------------------------------------------------------------
// Shared context handed to every authoring / judging agent.
// ---------------------------------------------------------------------------
const CONTEXT = `
You are working on KRATE DEMO, a new application in the Krate Audio monorepo at f:/projects/iterum. It REPLAYS A
DEMONSTRATION FILE (demo.json) on a real VST3 plugin. The file says in semantic terms what to do and when: set these
parameters, play these notes, select this tab, highlight this control, say this sentence. An LLM writes the file OUTSIDE
the application, from the plugin's manual and an authoring pack the application exports. The application validates the
file, replays it on the real plugin through host automation and MIDI, records the real editor window and the plugin's
audio, adds supplied voiceover, subtitles and titles, and exports a finished video. THE APPLICATION CONTAINS NO AI: no
model call, no speech service, no MCP server. Treat any design that adds one as a defect.
The authoritative roadmap is ${ROADMAP} — READ IT FIRST (the whole file for context, then focus on Phase ${phaseNum}, spec slug "${SLUG}"). Its "## Decisions" log (the user's rulings S1 to S4 and Q1 to Q16) is BINDING and overrides the source plan wherever they differ. Phase artifacts live in ${DIR}/ (spec.md, plan.md, tasks.md, evidence/).

THE SOURCES (read what your role needs; cite them by file and section):
- ${SOURCE_PLAN}: the source plan the roadmap was written from (the roadmap cites its main part as "plan §N" and its
  addendum as "add. §N"). The roadmap's "Plan Coverage Matrix" names the plan sections each phase carries: read the
  sections in Phase ${phaseNum}'s rows IN FULL. The roadmap's wording is a carrier, the plan is the source, a ruling
  overrides both. The roadmap's "Removed or Moved by Ruling" section lists what must NOT be built (the documentation
  ingester, the planner, text-to-speech, approval records, the MCP server).
- ${PROBE_RESULTS}: the measured answers (Phases 1 and 3 and later probes write them; the file does not exist before
  Phase 1 has run). A probe result overrides any claim in the roadmap or the plan that it contradicts; a statement that
  depends on a measured number cites the entry.
- specs/krate-demo/decisions/hosting.md and specs/krate-demo/contracts/: the hosting decision record and the
  Presentation API contract, once Phases 1 to 3 have written them.

THE THREE CODE AREAS (roadmap "Repository Layout"):
- Orchestrator: TypeScript on Node in ${APP_DIR}/ (src/{cli,project,metadata,validator,authoring,engine,host,
  presentation,capture,narration,assembly}; contracts/ holds the versioned JSON Schemas; authoring/ holds FORMAT.md,
  AUTHORING.md and the examples). Pattern: apps/krate-manager (package.json scripts typecheck / lint / test).
- Demo host: a separate C++20 process in ${APP_DIR}/host (CMake target krate_demo_host, tests krate_demo_host_tests) on
  the vendored VST3 SDK hosting classes (extern/vst3sdk/public.sdk/source/vst/hosting) and the editorhost platform
  layer. The orchestrator starts it and talks JSON-RPC over stdin and stdout. A minimal fixture plugin lives in
  ${APP_DIR}/fixture-plugin; spike code lives in ${APP_DIR}/probes and is never shipped.
- Plugin side: the Presentation API in plugins/shared/src/presentation/ (a framework-independent contract, std only,
  plus its VST3 transport), its implementation in a plugin's controller and editor, and one hand-written sidecar per
  plugin, plugins/<plugin>/demo/metadata.json.

REPO FACTS (verify each against the file before relying on it; quote file:line):
- The roadmap's "Reuse Inventory" lists every existing piece Krate Demo builds on, with file and line (verified
  2026-12-13). Re-open what you cite; a line number may have moved.
- The root CLAUDE.md and the leaf CLAUDE.md files are already in your context and bind as written. They are not
  repeated here.
- tools/affected-tests.js and tools/tidy-changed-files.js scan dsp/, plugins/, tests/ and tools/membrum-fit only
  (SCAN_ROOTS), and tools/header-consumers.js keeps dsp|plugins|tests: C++ under ${APP_DIR}/ is outside their include
  reach until a phase extends them. The phase that adds the first C++ test executable under ${APP_DIR}/ extends all
  three (with their self-tests) and adds the native target to tools/run-clang-tidy.ps1 AND tools/run-clang-tidy.sh.
- The root CMakeLists.txt has no apps/ entry. A plugin bundle target copies itself into the system VST3 folder after
  every build (cmake/KratePlugin.cmake: VSTWORK_COPY_TO_VST3_FOLDER and VSTWORK_INSTALL_PRESETS, both ON by default).
- FFmpeg 9.1 (gyan.dev full build) and pandoc are on PATH (2026-12-25).
- Helper scripts and tooling in this repo are Node.js, never Python.

CROSS-CUTTING CONSTRAINTS (violations are defects at every stage; the roadmap's "Cross-Cutting Constraints" section is
the full list and binds as a whole):
- Semantic, never positional: no screen coordinate in metadata, a demo file, the catalog, the host protocol or the
  Presentation API, and no input injection anywhere.
- An unvalidated file is never replayed: only a validation result bound to the file's hash reaches the engine.
- No AI inside: no model, speech or MCP dependency, and no outbound network call other than the recorder's local
  control connection.
- The format specification and the schema move together: a change to the demo-file schema changes FORMAT.md in the
  same step, and every example still validates.
- One parameter path: sound changes go through the host's parameter mechanism; the Presentation API holds no second
  parameter state and changes no audio parameter. It adds no parameter and no state byte to any plugin, and no
  plugin's process() changes for this project.
- Threads: every GUI mutation runs on the plugin's UI thread; no presentation operation runs on, waits for or blocks
  the audio thread. The plugin is authoritative for its UI state: the host confirms by event or by query.
- No plugin-specific knowledge in the host or the orchestrator: everything plugin-specific is data.
- Every contract is a versioned schema with a version check where it is read.
- Plugin-side UI code uses VSTGUI abstractions only; a change to an editor.uidesc is applied with an XSLT transform.
- NEVER TOUCH THE USER'S REAL SETUP IN A TEST: a plugin is loaded from the build tree by explicit path, never from a
  system VST3 folder; no test writes to a system plug-in folder, ProgramData or the user's settings; the editor's
  remembered zoom and any settings location are redirected (tests/test_helpers/scoped_settings_dir.h) or restored;
  demo projects are written to a temporary directory.
- LANES THAT NEED THE USER ARE NEVER RUN BY AN AGENT: a build of a plugin bundle target (Profundum, Seraphis, ...: it
  installs into the system VST3 folder, and a plugin loaded in the user's host locks it), pluginval,
  tools/gen-screenshots.js, a real-window recording on the desktop, an authoring trial with an LLM, voice files, and
  every CI trigger. A test that needs one of them is never in a gate: a C++ case is hidden ([.] plus a tag the plan
  names), a TypeScript case is opt-in. Its lane is a script under ${EVIDENCE}/ with an entry in ${LANES_DOC}.
  The demo host, its tests and the fixture plugin never install anything, so agents build and run those.
- Zero warnings (C++ with MSVC, tsc strict, eslint --max-warnings 0); clang-tidy on the changed files; never
  a suppression without a one-line reason.
- Tests: a failing test first; build before test; C++ cases through node tools/run-gate.js, only the cases the change
  reaches; timing cases run alone, outside this workflow; never a bit-exact digest over float samples.
- Platform: Krate Demo is a Windows application (user ruling 2026-12-15). Nothing is planned, built, tested, hosted or
  captured on macOS, Linux or in WSL for it. Code compiled into the product plugins (plugins/shared, plugins/<p>) stays
  plain portable C++ because those plugins ship on three OSes and their own CI builds them; that is never a Krate Demo SC.
  EXCEPTION: Phase 27 changes the published plugins and is no part of the application. Its code, tests and lints are
  portable for Windows, macOS and Linux; agents still build and test on Windows only, and what the other two show is
  pending-ci on the roadmap pull request. Any reviewer lens below that flags a macOS or Linux requirement does not apply
  to Phase 27.
- CI runs only on the single roadmap-wide pull request into main, which the user opens. The main loop commits.
- One heavy job at a time on this machine, capped.

DISCIPLINE: every claim about existing code cites a file:line you actually read this session. Every claim about a tool
or library outside this repo (FFmpeg, an npm package, a JSON Schema validator) cites its
current docs page or source (version and URL); a claim about the VST3 SDK or VSTGUI cites the vendored file:line. Never
invent an API.

Scratch files: the session scratchpad and F:/tmp are shared with the main loop and with other agents. Make one new
folder of your own there and delete only that folder, by its full name. Never delete with a wildcard, and never delete a
file you did not create.
`

// Slim context for MECHANICAL roles (reporters, transcribers, gates): no roadmap or source-plan read.
const CONTEXT_LITE = `
You are working in the Krate Audio monorepo at f:/projects/iterum, on KRATE DEMO (a TypeScript orchestrator in ${APP_DIR}/,
a C++ demo host in ${APP_DIR}/host, and plugin-side C++ in plugins/), roadmap Phase ${phaseNum} (spec slug "${SLUG}"). Phase
artifacts: ${DIR}/ (spec.md, plan.md, tasks.md, evidence/).
Do NOT read ${ROADMAP} or ${SOURCE_PLAN} unless this prompt names them — everything you need is in this prompt and the
files it names. Never build a plugin bundle target, never run pluginval, tools/gen-screenshots.js or a recorder, never
load a plugin from a system VST3 folder, never write to a system plug-in folder, ProgramData or the user's settings.

DISCIPLINE: report only what you actually observed; quote real output verbatim, never paraphrase or invent.

Scratch files: the session scratchpad and F:/tmp are shared with the main loop and with other agents. Make one new
folder of your own there and delete only that folder, by its full name. Never delete with a wildcard, and never delete a
file you did not create.
`

// ---------------------------------------------------------------------------
// Model policy (same tiers as profundum-phase.js and krate-manager-phase.js):
// - AUTHOR (opus): authoring, judgment, implementation, fixing, verification.
// - MECH (sonnet): transcription / reporting / gate roles, whose errors are loud. Never effort:'low' on the reporter.
// - TRIVIAL (haiku): mark-roadmap and cleanup.
// ---------------------------------------------------------------------------
const AUTHOR = 'opus'
const MECH = 'sonnet'
const TRIVIAL = 'haiku'
const run = (prompt, opts) => agent(prompt, { model: AUTHOR, ...opts })

// ---------------------------------------------------------------------------
// Schemas
// ---------------------------------------------------------------------------
const DOC_STATUS = {
  type: 'object',
  additionalProperties: false,
  required: ['path', 'summary', 'open_questions'],
  properties: {
    path: { type: 'string', description: 'repo-relative path of the file written' },
    summary: { type: 'string', description: 'dense summary of the document content' },
    open_questions: { type: 'array', items: { type: 'string' }, description: 'decisions deliberately left to the user (empty if none)' },
  },
}

const QUESTIONS_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['questions'],
  properties: {
    questions: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['id', 'area', 'question', 'why_it_matters', 'options', 'recommendation'],
        properties: {
          id: { type: 'string', description: 'Q1, Q2, ... — stable ids the grill answers key on' },
          area: { type: 'string', description: 'taxonomy bucket: functional-scope | file-format | behaviour-contract | data-and-state | non-functional | integration | edge-cases | terminology | safety' },
          question: { type: 'string', description: 'one precise question; different answers must lead to materially different work' },
          why_it_matters: { type: 'string', description: 'which FR / SC is ambiguous without the answer, and what could be built wrong' },
          options: { type: 'array', items: { type: 'string' }, description: '2-4 concrete candidate answers with their consequences, one line each' },
          recommendation: { type: 'string', description: 'the option you would pick and why (one sentence)' },
        },
      },
    },
  },
}

const ISSUES_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['issues'],
  properties: {
    issues: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['severity', 'section', 'problem', 'suggested_resolution'],
        properties: {
          severity: { type: 'string', enum: ['blocker', 'major', 'minor'] },
          section: { type: 'string', description: 'heading / FR id / SC id the issue is in' },
          problem: { type: 'string', description: 'what is wrong, with evidence (file:line for code claims, URL for tool/library claims)' },
          suggested_resolution: { type: 'string', description: 'concrete edit that would resolve it' },
        },
      },
    },
  },
}

const RECHECK_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['resolved', 'unresolved'],
  properties: {
    resolved: { type: 'boolean', description: 'true if every blocker and major issue is now addressed in the document' },
    unresolved: { type: 'array', items: { type: 'string' }, description: 'issues still not addressed, quoting the document' },
  },
}

const TASKGROUPS_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['native_targets', 'test_targets', 'plugins_touched', 'groups'],
  properties: {
    native_targets: { type: 'array', items: { type: 'string' }, description: 'cmake targets this phase BUILDS that are neither test executables nor plugin bundles: krate_demo_host, the fixture plugin target, a probe program. EMPTY for a phase with no C++ of its own. NEVER a plugin bundle target (Profundum, Seraphis, ...).' },
    test_targets: { type: 'array', items: { type: 'string' }, description: 'cmake TEST executables whose cases this phase adds or can change: krate_demo_host_tests, shared_tests, <plugin>_tests (Iterum: plugin_tests and approval_tests), dsp_<layer>_tests. EMPTY for a phase that touches no C++, no plugin resource and no CMake file.' },
    plugins_touched: { type: 'array', items: { type: 'string' }, description: 'directory names under plugins/ (never "shared") whose src/, resources/ or demo/ this phase changes, e.g. ["profundum"]. EMPTY if none.' },
    groups: {
      type: 'array',
      description: 'executed strictly in order; tasks within a group run in parallel only if parallel=true',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['name', 'parallel', 'tasks'],
        properties: {
          name: { type: 'string' },
          parallel: { type: 'boolean', description: 'true ONLY if all tasks touch fully disjoint NEW files (no shared package.json, tsconfig, lint config, index / barrel file, schema index, CMakeLists.txt, CI workflow, or existing plugin file)' },
          tasks: {
            type: 'array',
            items: {
              type: 'object',
              additionalProperties: false,
              required: ['id', 'title', 'instructions', 'files'],
              properties: {
                id: { type: 'string', description: 'task id from tasks.md, e.g. T003' },
                title: { type: 'string' },
                instructions: { type: 'string', description: 'ONE-to-THREE sentence orientation summary ONLY (goal + the test that proves it). Do NOT copy the task text — the executor reads its full section from tasks.md itself.' },
                files: { type: 'array', items: { type: 'string' }, description: 'every file this task creates or edits, repo-relative' },
              },
            },
          },
        },
      },
    },
  },
}

const IMPL_RESULT = {
  type: 'object',
  additionalProperties: false,
  required: ['task_id', 'status', 'files_written', 'notes'],
  properties: {
    task_id: { type: 'string' },
    status: { type: 'string', enum: ['done', 'blocked'] },
    files_written: { type: 'array', items: { type: 'string' } },
    notes: { type: 'string', description: 'deviations from the task instructions, a lane deferred to the main loop, or why blocked' },
  },
}

const BUILD_RESULT = {
  // 'failures' left OPTIONAL on purpose (profundum-phase.js 2026-08-04): requiring it made a green reporter flail.
  type: 'object',
  additionalProperties: false,
  required: ['build_ok', 'tests_ok', 'summary'],
  properties: {
    build_ok: { type: 'boolean', description: 'every build / compile / lint / type-check step of every lane is clean (zero warnings)' },
    tests_ok: { type: 'boolean' },
    summary: { type: 'string', description: 'the actual result line(s) verbatim, one per lane step (tsc / eslint outcome, vitest summary, node --test summary, the check-build-warnings line, GATE GREEN|RED, each lint\'s last line)' },
    failures: { type: 'string', description: 'errors / warnings / failing test names + assertion output, verbatim excerpts; omit or empty if green' },
  },
}

const COMPLY_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['items'],
  properties: {
    items: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['id', 'verdict', 'evidence'],
        properties: {
          id: { type: 'string', description: 'FR-xxx, SC-xxx or CC-xxx' },
          verdict: { type: 'string', enum: ['pass', 'fail', 'partial', 'pending-ci', 'pending-lane'] },
          evidence: { type: 'string', description: 'file:line for FRs; verbatim test/measurement output with real numbers for SCs. "Implemented" without specifics is INVALID. pending-ci ONLY for evidence that needs the Windows CI run on the roadmap pull request (build-windows / test-windows): name the job and the assertion, and the local evidence that exists. pending-lane ONLY when the evidence needs a lane no agent may run (plugin bundle build, pluginval, screenshots, a real-window recording, an authoring trial, voice files, the CPU lane): name the lane\'s entry in evidence/lanes.md and the record file it will write, and give the evidence of everything that IS automatable for the item.' },
        },
      },
    },
  },
}

const DOC_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['markdown'],
  properties: { markdown: { type: 'string' } },
}

// ---------------------------------------------------------------------------
// Helper: challenge → revise → recheck loop for an authored document.
// Bounded at 2 revision rounds; unresolved issues are surfaced, never hidden.
// ---------------------------------------------------------------------------
async function challengeAndRevise(docPath, docKind, skeptics, phaseTitle) {
  let round = 0
  let unresolvedTail = []
  while (round < 2) {
    round++
    const issueSets = await parallel(
      skeptics.map(s => () =>
        run(
          `${CONTEXT}\n\nYou are an adversarial reviewer of ${docPath} (${docKind}). Read it fully, plus every file it cites. YOUR LENS: ${s.lens}\n\nReport only defects you can substantiate. An empty issues list is a valid result — do not pad.`,
          { label: `challenge:${s.key}:r${round}`, phase: phaseTitle, schema: ISSUES_SCHEMA, model: s.model || AUTHOR },
        ).then(r => r.issues.map(i => ({ ...i, lens: s.key }))),
      ),
    )
    const issues = issueSets.filter(Boolean).flat()
    const serious = issues.filter(i => i.severity !== 'minor')
    log(`${docKind} challenge round ${round}: ${issues.length} issues (${serious.length} blocker/major)`)
    if (issues.length === 0) return { rounds: round, unresolved: [] }

    await run(
      `${CONTEXT}\n\nRevise ${docPath} to resolve the review issues below. Apply blockers and majors fully; apply minors where they improve the document; if you REJECT an issue, add a short "Review notes" entry at the bottom of the document stating why. Do not weaken requirements to dodge an issue — resolving by relaxing a threshold is forbidden unless the issue proves the threshold wrong against the roadmap, its Decisions log or a probe result. Edit the file in place.\n\nISSUES:\n${JSON.stringify(issues, null, 2)}`,
      { label: `revise:${docKind}:r${round}`, phase: phaseTitle },
    )

    const recheck = await run(
      `${CONTEXT}\n\nVerify that ${docPath} now addresses every blocker/major issue below (resolved in-text or explicitly rejected in "Review notes" with sound reasoning). Quote the document for each.\n\nISSUES:\n${JSON.stringify(serious, null, 2)}`,
      { label: `recheck:${docKind}:r${round}`, phase: phaseTitle, schema: RECHECK_SCHEMA, model: MECH },
    )
    if (!recheck || recheck.resolved) return { rounds: round, unresolved: [] }
    unresolvedTail = recheck.unresolved
    log(`${docKind} recheck: ${unresolvedTail.length} unresolved — ${round < 2 ? 'one more round' : 'giving up, surfacing to user'}`)
  }
  return { rounds: 2, unresolved: unresolvedTail }
}

// The lanes no agent may run, in the words every authoring stage uses.
const USER_LANES = 'a build of a plugin bundle target (it installs into the system VST3 folder; the user unloads the plugin first), pluginval at strictness 5, node tools/gen-screenshots.js, a real-window recording on the desktop, an authoring trial with an LLM (the user runs the LLM outside the application and returns the file), voice files, the CPU lane, and every CI trigger'

// ===========================================================================
// STAGE: SPECIFY — specify → challenge spec → clarify scan.
// Ends by handing a questionnaire back to the main loop, which grills the user and re-enters at
// stage "plan" with the answers.
// ===========================================================================
if (stage === 'specify') {
  phase('Specify')
  log(`Authoring ${SPEC} from roadmap phase ${phaseNum}...`)
  const specStatus = await run(
    `${CONTEXT}

Write the feature specification for roadmap Phase ${phaseNum} to ${SPEC} (create ${DIR}/ if needed). Before writing: read ${ROADMAP} fully (its "## Decisions" log is binding); read IN FULL the sections of ${SOURCE_PLAN} that the roadmap's "Plan Coverage Matrix" names for this phase; read ${PROBE_RESULTS} if it exists; read the specs of the phases this one depends on (the roadmap's "Dependency Graph") where they exist, for the names later work must match; read every repo file the phase changes or builds on (quote real names and lines); for every tool or library outside this repo that the roadmap names for this phase, confirm the current version and the API it offers from its docs (cite URL + version).

SPEC FORMAT (mirror the repo's speckit spec style):
- Title, one-paragraph overview, explicit scope + non-goals (the roadmap phase's "Does NOT" list, and what later phases own).
- Numbered functional requirements FR-001... — each testable, each traceable to a roadmap statement, a Decisions line or a plan section. Cover the phase's components completely; do not invent extra features, and build nothing the roadmap's "Removed or Moved by Ruling" section lists.
- Numbered success criteria SC-001... — each MEASURABLE with the metric, the threshold and how it is measured: a vitest case, a node --test case, a Catch2 case and its executable, a lane that needs the user (with what the user does and the record file it leaves), or a CI job. Every SC is about Windows (Krate Demo is Windows-only); an SC only CI can prove names its build-windows / test-windows job. For a probe phase an SC may be "the question is answered by a measurement recorded in ${PROBE_RESULTS}": name the question, the procedure and what counts as an answer.
- "Lanes that need the user" section: every SC whose evidence needs one of these: ${USER_LANES}. For each: what the user does first, what is run, which record is kept and where (under ${EVIDENCE}/ or specs/krate-demo/).
- Contracts section: each versioned schema this phase adds or changes (name, version, who writes it, who reads it and where the version is checked). A demo-file schema change names the FORMAT.md change that goes with it.
- Safety section: where plugins are loaded from, which settings locations are redirected, where files are written, how the host process and its notes are stopped, what a test must never touch.
- Edge cases, as far as the phase reaches them: an invalid or stale demo file, an unknown parameter / preset / pattern / element name, a ramp on a parameter that is not automatable, a plugin that crashes or hangs during a replay, notes left on after an abort, an editor closed during a run, a recorder that is not running, a missing or mis-sized voice file, a catalog or contract version mismatch.
- "Existing repo pieces" table: file → what this phase reuses or changes (verified, with lines).
- "New components" table: module / target / file → purpose.
- Open questions ONLY where the roadmap explicitly defers a decision to this spec.

Return the doc status.`,
    { label: 'specify', phase: 'Specify', schema: DOC_STATUS },
  )
  if (!specStatus) throw new Error('Specify agent failed — nothing to review')

  phase('Challenge Spec')
  const specReview = await challengeAndRevise(SPEC, 'spec', [
    { key: 'fidelity', lens: `ROADMAP FIDELITY + DECISION AND PLAN COVERAGE: compare every FR/SC against ${ROADMAP} Phase ${phaseNum} (components, measurable outcomes, "Does NOT"), its "## Decisions" log, and the ${SOURCE_PLAN} sections the "Plan Coverage Matrix" names for this phase. Flag roadmap outcomes and plan requirements missing from the spec, spec content the roadmap never asked for (scope creep), anything the "Removed or Moved by Ruling" section removed (a manual ingester, a planner, a model or speech call, approval records, an MCP server), and any silently weakened threshold. If the spec carries a "## Clarifications" log, every behavioural clause of every decision must be expressed by at least one FR/SC in the body — a log-only clause is a BLOCKER.` },
    { key: 'testability', lens: `TESTABILITY + SAFETY + LANES: every FR must be verifiable by a concrete test; every SC must state metric + threshold + measurement method. Flag vague criteria, untestable FRs, any macOS, Linux or WSL requirement (Krate Demo is Windows-only: flag it for deletion), and an SC written as an automated test although its evidence needs a lane no agent may run (${USER_LANES}). Flag any test sketch that would load a plugin from a system VST3 folder, write the user's settings, need the desktop, a recorder or the network inside a gate, pin float samples with a bit-exact digest, or assert a wall-clock bar without the [wallclock] tag. Flag harness-reality gaps: a fixture that fakes a state the product cannot be in.` },
    { key: 'reality', model: MECH, lens: 'CODE + DEPENDENCY REALITY: open every repo file the spec cites (the vendored VST3 SDK and VSTGUI files included) and verify the claimed lines and behaviour; open the docs of every tool or library outside the repo that it names and verify the version and API exist as described. Flag invented APIs, wrong paths, a requirement that puts a screen coordinate or a plugin-specific constant into the host, the orchestrator or a contract, a second path to a parameter beside the host parameter mechanism, and a presentation operation that could run on or block the audio thread.' },
  ], 'Challenge Spec')

  phase('Clarify Scan')
  const clar = await run(
    `${CONTEXT}\n\nYou are the CLARIFICATION scanner for ${SPEC} (speckit.clarify equivalent). Read the spec fully, the roadmap phase and its decisions, and any code the spec cites. Find where the spec is UNDERSPECIFIED or AMBIGUOUS — where two reasonable engineers would build different things. Sweep: functional scope and behaviour contracts (what the user runs and sees), the file format and the other contracts (field names, units, defaults, timeline semantics, what a validator error says), data and state (the project manifest, artifacts, hashes, what a rerun reuses), non-functional (timing tolerances, timeouts, sizes), integration (what later phases will consume: schema names, protocol methods, element identifiers, module boundaries), edge cases, safety (what is loaded from where, what a failed run leaves behind), terminology.\n\nRULES:\n- Max 8 questions, ranked by impact. Only questions whose answer CHANGES the implementation — none the roadmap, its Decisions log, the probe results or repo conventions already answer.\n- Each gets 2-4 concrete options with one-line consequences, plus your recommendation.\n- Also APPEND a "## Open Clarifications" section to ${SPEC} listing the same questions verbatim (id, question, options).\n- If the spec is genuinely unambiguous, return zero questions and do not touch the file.`,
    { label: 'clarify-scan', phase: 'Clarify Scan', schema: QUESTIONS_SCHEMA },
  )
  const questions = clar ? clar.questions : []
  log(`Clarify scan: ${questions.length} question(s) for the user grill`)

  return {
    stage: 'specify',
    phase: phaseNum,
    slug: SLUG,
    artifacts: { spec: SPEC },
    spec_summary: specStatus.summary,
    open_questions: specStatus.open_questions || [],
    unresolved_review_issues: specReview.unresolved,
    clarification_questions: questions,
    next: questions.length
      ? `MAIN LOOP: grill the user (grill-me skill) through these ${questions.length} questions, then run {phase: ${phaseNum}, stage: "plan", clarifications: {Q1: "<answer>", ...}}.`
      : `No ambiguities found. Run {phase: ${phaseNum}, stage: "plan"}.`,
  }
}

// ===========================================================================
// STAGE: PLAN — encode clarifications → plan → challenge plan → tasks
// ===========================================================================
if (stage === 'plan') {
  const clarifications = A.clarifications || null

  phase('Encode Clarifications')
  if (clarifications) {
    await run(
      `${CONTEXT_LITE}\n\nThe user was interviewed about the open clarifications in ${SPEC}. Encode their answers (speckit.clarify style):\n1. Add/extend a "## Clarifications" section with a dated session log: one line per question, the question and the user's decision.\n2. UPDATE every FR/SC/section the answer affects so the spec body itself reflects the decision.\n3. EVERY BEHAVIOURAL CLAUSE of every decision MUST be carried by at least one FR or SC — mint new FR/SC entries where none exists; downstream stages consume ONLY the FR/SC lists. End each log line with the enforcing ids in brackets, e.g. "[FR-017, SC-024]".\n4. DELETE the "## Open Clarifications" section entirely — every question below is now decided.\n5. Do not weaken any threshold unless the answer explicitly decides that.\n\nANSWERS (id → decision):\n${JSON.stringify(clarifications, null, 2)}`,
      { label: 'encode-clarifications', phase: 'Encode Clarifications', model: MECH },
    )
  }
  const gate = await run(
    `${CONTEXT_LITE}\n\nRead ${SPEC}. Three checks, resolved=true only if ALL pass:\n1. No "## Open Clarifications" section with unresolved questions remains.\n2. No FR/SC contradicts the "## Clarifications" decisions log (if present).\n3. COVERAGE: every behavioural clause of every "## Clarifications" decision is carried by at least one FR or SC in the spec BODY (verify each cited id exists AND expresses that clause; name every failure in unresolved).`,
    { label: 'clarify-gate', phase: 'Encode Clarifications', schema: RECHECK_SCHEMA, model: MECH },
  )
  if (gate && !gate.resolved) {
    return {
      stage: 'plan', phase: phaseNum, slug: SLUG,
      status: 'BLOCKED_UNRESOLVED_CLARIFICATIONS',
      unresolved: gate.unresolved,
      next: 'Spec still has open questions. Grill the user on these, then re-run stage "plan" with args.clarifications covering them.',
    }
  }

  phase('Plan')
  log(`Authoring ${PLAN}...`)
  // args.revise_plan: the user's rulings overturned part of an existing plan; revise it in place instead of
  // re-authoring it (same argument as krate-manager-phase.js).
  const planStatus = await run(A.revise_plan
    ? `${CONTEXT}\n\nREVISE the existing technical implementation plan ${PLAN} for ${SPEC} in place: the user's rulings below supersede it where they differ from its recommendations. Read the spec first (its "## Clarifications" log is binding), then the current plan, then every repo file and dependency doc the rulings touch (confirm each new tool's or library's current version and API from its docs; cite URL + version). Rewrite every section a ruling affects (module design with real signatures, contracts, dependencies, safety design, test plan with test names, build integration, the lanes that need the user, PENDING-CI rows, risks) so the plan reads as if written for the rulings; keep every other section as it is. Any NEW decision the rulings open that is the user's to make goes in a "Decisions needed" table as a new R-n row with a recommendation and alternatives, and the plan is written to that recommendation.\n\nRULINGS:\n${A.revise_plan}\n\nReturn the doc status.`
    : `${CONTEXT}

Write the technical implementation plan for ${SPEC} to ${PLAN}. Read the (now reviewed) spec first, then every repo file and dependency doc it relies on, and ${PROBE_RESULTS} if it exists.

PLAN FORMAT:
- Module-by-module design: file path, responsibility, public API sketch (real TypeScript and C++ signatures; JSON-RPC methods with their request, response and notification payloads; JSON Schema fragments), the thread each native piece runs on (the plugin's UI thread, the audio thread, the host process's main loop), the error model.
- Contracts: each versioned schema this phase adds or changes, its version, where the version is checked when read, and for a demo-file schema change the FORMAT.md edit and the examples that must still validate in the same step.
- Dependencies: every npm package, external tool and SDK class with its exact version and the docs URL (or vendored file:line) you verified it against. Prefer the Node standard library and what is vendored; justify each third-party package. None may be a model SDK, a speech SDK or an MCP library.
- Safety design: where plugins are loaded from (the build tree, by explicit path), how settings locations are redirected, where files are written, how the host process is stopped and how notes are released on abort, what never runs in a test.
- Test plan: for each FR/SC the test file, the test name, the assertion strategy, and its lane (orchestrator / native / tooling / a lane that needs the user, with its script under ${EVIDENCE}/). For C++: the executable each case goes into and its tags ([wallclock] for a wall-clock bar, [long] for a multi-minute toolchain-independent render, hidden for a case that needs a real plugin's bundle, the desktop or a recorder); a new C++ test executable has exactly one TU including the allocation overrides if it checks allocations, and calls Krate::DSP::pinSimdDispatchForTests() in main() if it links KrateDSP. Which build-windows / test-windows job proves each SC that only CI can prove.
- Build integration: package.json scripts; the CMake wiring (the option that gates ${APP_DIR}/host and ${APP_DIR}/fixture-plugin in the root CMakeLists.txt; the fixture plugin never installs into a system folder); the CI workflow changes (.github/workflows/demo-ci.yml); the clang-tidy target in BOTH run-clang-tidy scripts and the scan roots of tools/affected-tests.js, tools/tidy-changed-files.js and tools/header-consumers.js when this phase adds the first C++ under ${APP_DIR}/; which gate lanes run.
- Plugin-side changes, if any: the files per plugin, every editor.uidesc change as an XSLT transform, the lints that must stay green (editor baseline, state paths, audio-thread allocations, block-rate probe, option-menu popup), and whether the default look can change (then the screenshots lane).
- Lanes that need the user: one entry per lane, with what the user does first, the script, and the record it writes.
- Risks + mitigations.

Return the doc status.`,
    { label: 'plan', phase: 'Plan', schema: DOC_STATUS },
  )
  if (!planStatus) throw new Error('Plan agent failed')

  phase('Challenge Plan')
  const planReview = await challengeAndRevise(PLAN, 'plan', [
    { key: 'spec-coverage', lens: `SPEC COVERAGE: map every FR/SC in ${SPEC} to a design element + test in the plan. Flag anything unaddressed, any test that could not detect its FR failing, and any plan element with no FR behind it.` },
    { key: 'contract-safety', lens: `CONTRACT + SAFETY: audit the design for a screen coordinate or input injection anywhere (metadata, demo file, catalog, host protocol, Presentation API); a path that replays a file without a validation result bound to its hash; a model, speech or MCP dependency or an outbound network call other than the recorder's local control connection; a second parameter path beside the host parameter mechanism, or presentation code that holds parameter state or changes an audio parameter; a GUI mutation off the plugin's UI thread, or anything that runs on, waits for or blocks the audio thread; plugin-specific knowledge in the host or the orchestrator; a contract without a version or without a version check where it is read; a demo-file schema change without its FORMAT.md change. Also flag any test or gate step that loads a plugin from a system folder or writes the user's settings, and any step that has an agent run a lane that needs the user (${USER_LANES}).` },
    { key: 'dep-reality', model: MECH, lens: 'DEPENDENCY + WINDOWS REALITY: open the docs (or the vendored source) of every package, tool and SDK class the plan names and verify each API it uses exists in that version and works on Windows as used. Flag any macOS, Linux or WSL requirement, task or lane (Krate Demo is Windows-only, user ruling 2026-12-15), plugin-side C++ (compiled into the product plugins) that is not plain portable C++ or breaks the fast-math rules of the root CLAUDE.md, and Windows code paths with no test.' },
  ], 'Challenge Plan')

  phase('Tasks')
  log(`Authoring ${TASKS}...`)
  const tasksStatus = await run(
    `${CONTEXT}

Write the dependency-ordered task list for ${PLAN} to ${TASKS}. Read spec and plan first.

TASK FORMAT:
- Tasks T001... grouped into ordered GROUPS. Within a group, tasks marked [P] are parallel-safe: they touch fully disjoint NEW files only. Any task editing a SHARED file (package.json, a tsconfig, the lint config, an index / barrel file, a schema index, a CMakeLists.txt or a test's source list in one, a CI workflow, an existing plugin file such as a controller, an entry file or an editor.uidesc) goes in its own sequential group.
- MAXIMISE PARALLELISM (wall clock is the cost): when several tasks would each add one line to a shared file (an export in a barrel file, a source in a CMake list, a script in package.json, a list item), ONE preceding sequential task writes ALL those lines up front (with a compiling placeholder file per module), so the following tasks touch only their own files and are [P]. A task list whose largest group is a chain of independent tasks is a defect.
- Each task is fully self-contained (the executor has no other context): the exact files to create or edit, the failing test to write FIRST (file, test name, exact assertions), then the implementation intent, then the gate lane that verifies it: the orchestrator lane (type check, lint, vitest, node --test contract fixtures, the "no AI inside" check), the native lane (capped build, node tools/run-gate.js on the cases the change reaches, zero warnings, the plugin lints when a plugin changed), the tooling lane (node --check, the tool's tests or --self-test, YAML parse, the workflow-text lints), or a lane that needs the user.
- Follow the canonical order: failing test → implement → zero warnings → tests pass. The one exemption is a PROBE (spike code under ${APP_DIR}/probes/, a measurement the roadmap calls a probe): its task states the question, the measurement procedure and the numbered entry it writes to ${PROBE_RESULTS}; it is still zero-warning code.
- Every test uses the fixture plugin or a plugin from the build tree by explicit path, temp dirs and redirected settings. A task whose test would load a plugin from a system folder, write the user's settings, or need the desktop, a recorder or the network inside a gate is a defect in the task. A C++ case that needs a real plugin's bundle, the desktop or a recorder is hidden ([.] plus the plan's tag); a TypeScript case of that kind is opt-in and off by default.
- A task that changes the demo-file schema changes FORMAT.md and the examples in the same task. A task that adds a class or struct searches dsp/ and plugins/ for the name first (ODR). An editor.uidesc change is an XSLT transform.
- If this phase adds the first C++ test executable under ${APP_DIR}/: one task extends the scan roots of tools/affected-tests.js, tools/tidy-changed-files.js and tools/header-consumers.js (each with its self-test) and adds the native target to tools/run-clang-tidy.ps1 and tools/run-clang-tidy.sh.
- LANES NO AGENT RUNS ARE MAIN-LOOP TASKS: ${USER_LANES}. A task whose work is one of them writes the lane script under ${EVIDENCE}/ and returns done with notes "deferred to the main loop at close: run <script>". The same holds for any measurement longer than ~5 minutes.
- Last group: integration — the CI workflow additions for this phase's SCs (written, NOT pushed); the repo lints (node tools/lint-serial-test-runs.js, node tools/lint-test-scope.js, node tools/lint-tidy-scope.js, plus node tools/lint-odr.js where C++ changed, and node tools/lint-plugin-editor-baseline.js, node tools/lint-plugin-state-paths.js, node tools/lint-audio-thread-allocations.js where a plugin changed); a "PENDING-CI" list naming each SC only the Windows CI run on the roadmap pull request proves, and its job; and ${LANES_DOC}, one entry per lane no agent runs: the SC ids it proves, what the user does first (unload the plugin, start the recorder, supply the voice files, run the LLM), the exact command or script, and the record file it writes under ${EVIDENCE}/ or specs/krate-demo/.
- Pushing, triggering CI, and commits are NEVER tasks — the user does those outside this workflow.

Return the doc status.`,
    { label: 'tasks', phase: 'Tasks', schema: DOC_STATUS },
  )

  return {
    stage: 'plan', phase: phaseNum, slug: SLUG,
    artifacts: { spec: SPEC, plan: PLAN, tasks: TASKS },
    clarifications_encoded: clarifications ? Object.keys(clarifications).length : 0,
    plan_summary: planStatus.summary,
    tasks_summary: tasksStatus ? tasksStatus.summary : 'TASKS AGENT FAILED — rerun needed',
    open_questions: [...(planStatus.open_questions || []), ...((tasksStatus && tasksStatus.open_questions) || [])],
    unresolved_review_issues: { plan: planReview.unresolved },
    next: `Review ${DIR}/ (spec now includes the clarification decisions), then run {phase: ${phaseNum}, stage: "build"}`,
  }
}

// ===========================================================================
// STAGE: BUILD — dispatch → implement → gate → comply → report
// STAGE: VERIFY — dispatch → comply → report (after the main loop ran the lanes in evidence/lanes.md)
// ===========================================================================
phase('Dispatch')
const dispatch = await run(
  `${CONTEXT_LITE}\n\nRead ${TASKS} (skim ${SPEC}/${PLAN} only if the task list is ambiguous). Convert tasks.md into executable task groups, preserving its group order and [P] parallel markers. For each task emit ONLY: id, title, the file list, and a 1-3 sentence orientation summary — do NOT copy the task body. Mark a group parallel=true ONLY if every task in it touches disjoint new files. Also fill native_targets, test_targets and plugins_touched as the schema describes, from the plan's build-integration section and the tasks' file lists (each EMPTY when the phase has none; never a plugin bundle target).`,
  { label: 'dispatch', phase: 'Dispatch', schema: TASKGROUPS_SCHEMA, model: MECH },
)
if (!dispatch || !dispatch.groups || dispatch.groups.length === 0) throw new Error(`Dispatcher produced no task groups — check ${TASKS} exists (run stages "specify" then "plan" first)`)
const nativeTargets = dispatch.native_targets || []
const testTargets = dispatch.test_targets || []
const pluginsTouched = dispatch.plugins_touched || []
log(`${dispatch.groups.length} groups, ${dispatch.groups.reduce((n, g) => n + g.tasks.length, 0)} tasks; native targets: ${nativeTargets.join(', ') || 'none'}; test targets: ${testTargets.join(', ') || 'none'}; plugins touched: ${pluginsTouched.join(', ') || 'none'}`)

// The C++ suites' timing exclusions (CI's own string) plus hidden cases: the gate never runs a timing case, a [long]
// render, or a hidden case that needs a real plugin's bundle, the desktop or a recorder.
const PERF_FILTER = "'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'"
const CMAKE = '"C:/Program Files/CMake/bin/cmake.exe"'
// args.build_tree: {dir: "build/<tree>", configure: "<the full cmake configure command for that tree>"}. Default: the
// main tree and its preset. A phase whose targets must never be configured into the main tree (Phase 1: the probe
// option, CQ8) names its own tree here; builds, gates and single-case runs then all use it.
const BT = (A.build_tree && typeof A.build_tree === 'object') ? A.build_tree : null
if (BT && !(typeof BT.dir === 'string' && BT.dir && typeof BT.configure === 'string' && BT.configure)) throw new Error('args.build_tree needs {dir, configure}, both non-empty strings')
const BUILD_DIR = BT ? BT.dir : 'build/windows-x64-release'
const CONFIGURE_CMD = BT
  ? `${BT.configure}   (this tree only; NEVER configure build/windows-x64-release in this phase)`
  : `${CMAKE} --preset windows-x64-release -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe", plus the
     option ${PLAN} names for ${APP_DIR}/host`
const GATE_BIN = BT ? ` --bin ${BUILD_DIR}/bin/Release` : ''
// args.gate_prefix: "node <script>" that runs the command after it (Phase 11: evidence/test-profile.mjs). Default: none,
// and then every prompt is what it was without this argument.
if (A.gate_prefix !== undefined && !(typeof A.gate_prefix === 'string' && A.gate_prefix.trim())) throw new Error('args.gate_prefix must be a non-empty string')
const GATE_PREFIX = A.gate_prefix ? `${A.gate_prefix.trim()} ` : ''
const gateOut = (name, attempt) => `F:/tmp/gate/${SLUG}-${groupKey(name).replace(/[^A-Za-z0-9]+/g, '_')}-a${attempt}`

// Lane selection from the files a group touches (decided in code, not by the reporter).
const norm = (f) => String(f).replace(/\\/g, '/')
const groupFiles = (group) => group.tasks.flatMap(t => (t.files || []).map(norm))
const isCMake = (p) => /(^|\/)CMakeLists\.txt$/.test(p) || /\.cmake$/i.test(p) || p === 'CMakePresets.json'
const isCpp = (p) => /\.(cpp|cc|cxx|h|hpp|hh|inl)$/i.test(p)
// Native: any C++ or CMake file, and anything under plugins/, dsp/ or tests/ (a changed resource or sidecar reaches
// the tests that read it: tools/affected-tests.js seeds them).
const touchesNative = (files) => files.some(p => isCpp(p) || isCMake(p) || p.startsWith('plugins/') || p.startsWith('dsp/') || p.startsWith('tests/'))
const touchesOrchestrator = (files) => files.some(p => (p.startsWith(`${APP_DIR}/`) && !isCpp(p) && !isCMake(p)) || /^plugins\/[^/]+\/demo\//.test(p))
const touchesTooling = (files) => files.some(p => (p.startsWith('tools/') && /\.(js|mjs|json)$/i.test(p)) || p.startsWith('.github/'))
const touchesPlugin = (files) => files.some(p => p.startsWith('plugins/'))
// Gate-target narrowing (profundum-phase.js, 2026-08-04): a group gates on the test executables its files map to; a
// group that touches shared surface, and the last group, gate on every test target of the phase.
const testTargetsFor = (files) => {
  const wide = files.some(p => p.startsWith('plugins/shared/') || p.startsWith('tests/') || p.startsWith('dsp/') || p.startsWith('cmake/') || p === 'CMakeLists.txt' || p === 'CMakePresets.json')
  if (wide) return testTargets
  const want = new Set()
  for (const p of files) {
    if (p.startsWith(`${APP_DIR}/`) && (isCpp(p) || isCMake(p))) for (const t of testTargets) if (/krate_demo/.test(t)) want.add(t)
    const m = /^plugins\/([^/]+)\//.exec(p)
    if (m) for (const t of (m[1] === 'iterum' ? ['plugin_tests', 'approval_tests'] : [`${m[1]}_tests`])) if (testTargets.includes(t)) want.add(t)
  }
  return want.size ? [...want] : testTargets
}

const ORCH_LANE = `
ORCHESTRATOR LANE (only if ${APP_DIR}/package.json exists. If a LATER group creates it, report "not yet created (later group)" and skip; if no group of this phase creates it, report "no orchestrator scaffold in this phase" and skip):
  cd ${APP_DIR}
  dependency install exactly as the scaffold documents it (npm ci when package-lock.json exists)
  the type check package.json defines (npm run typecheck; npx tsc --noEmit while there is no script yet)
  the lint command package.json defines (eslint with --max-warnings 0; skip only if the scaffold has none yet)
  npx vitest run
  the contract-fixture tests (node --test, through the script package.json defines for them, once it exists)
  the "no AI inside" check and the plugin-name check, through the scripts Phase 4 defines for them, once they exist
Each command's output to a log file under F:/tmp/gate/, tail it. ANY warning is a red. Never pass --no-file-parallelism
or a single-worker flag. Opt-in cases (a real plugin's bundle, the desktop, a recorder, the network) stay off.
Probe scripts under ${APP_DIR}/probes/ are not part of this lane.`

const NATIVE_LANE = (gateTargets, out, o) => {
  const buildList = [...nativeTargets, ...gateTargets]
  return `
NATIVE LANE (C++: the demo host, the fixture plugin, probes, plugin-side and shared code). Steps in this order, ONE at a time:
  1. Consumers of modified shared files:
       node tools/header-consumers.js --tag '[krate-demo-gate]'
     No test carries that tag, so it lists EVERY test TU that includes a MODIFIED tracked file under dsp/include, dsp/src,
     plugins/shared or tests/test_helpers. Last line "CONSUMERS OUTSIDE [krate-demo-gate]: none": nothing to add.
     Otherwise it names test executables: add them to the build of step 2 and to the gate of step 3, and quote the line.
  2. Build, capped, in ONE command:
       ${CMAKE} --build ${BUILD_DIR} --config Release --target ${buildList.length ? buildList.join(' ') : '<the executables step 1 named>'} -- -m:2 /nr:false > <build log under F:/tmp/gate/> 2>&1
     then:  node tools/check-build-warnings.js <that build log>     (exit 0 = no warning)
     A compile or link error, or ANY warning, is a red.${buildList.length ? '' : '\n     This phase lists no C++ target: if step 1 names none either, report "no C++ target in reach" and skip steps 2 and 3.'}
     A target CMake does not know because a LATER group of ${TASKS} adds it: "not yet created (later group)"; leave it off
     the line and build the rest. A target a group that has ALREADY run added, which the build tree does not know yet:
     configure once (${CONFIGURE_CMD}), then build again.${BT ? `\n     A tree that does not exist yet (no ${BUILD_DIR}/CMakeCache.txt) is configured the same way, once, before the build.` : ''}
     NEVER put a plugin bundle target on that line (Profundum, Seraphis, Iterum, ...: any target that is not a test
     executable, krate_demo_host, the fixture plugin or a probe). It installs into the system VST3 folder.
  3. Gate, ONE command over every test executable of step 2:
       ${GATE_PREFIX}node tools/run-gate.js --share 4${GATE_BIN} --filter ${PERF_FILTER} --out ${out} <test executables> > <gate log under F:/tmp/gate/> 2>&1
     If step 2 built no test executable (only targets such as a probe program), skip this step and report "no test
     executable in this phase".
     Its last line is GATE GREEN ... or GATE RED .... It runs only the cases the uncommitted change reaches (the default
     scope). An executable it reports as having no affected case is skipped: not a failure. If it stops with a usage
     error because nothing the change touches reaches any case, quote that line: the lane reads "no C++ case in reach",
     not red. Never pass a scope option, never run a test executable as one serial process, never two run-gate commands
     at once, never a [long] or hidden case. Per-shard logs are in the --out directory: read a failing shard's log there;
     never re-run to re-read output.
     TIMING-SENSITIVE CASES ARE EXCLUDED ON PURPOSE (run-gate refuses a filter that keeps them): a CPU / perf case is
     never a gate failure and never something to "fix"; never relax a budget or lower a workload. A wall-clock bar of a
     case this phase did not touch that goes red under the gate's load is recorded as load, not re-run.${o.pluginLints ? `
  4. Plugin lints, each from the repo root, each quoted by its last line (exit 0 = green):
       node tools/lint-plugin-editor-baseline.js
       node tools/lint-plugin-state-paths.js
       node tools/lint-audio-thread-allocations.js
       node tools/lint-process-allocation-probe.js
       node tools/lint-block-rate-probe.js
       node tools/lint-option-menu-popup.js` : ''}${o.closing ? `
  5. Closing checks, each quoted by its last line:
       node tools/lint-odr.js
     pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target <the run-clang-tidy target of each area whose C++ changed, e.g. shared> -BuildDir build/windows-ninja -Jobs 4
                                           (changed files since HEAD only, never a whole-target sweep; first "cmake --preset windows-ninja" if build/windows-ninja has no compile_commands.json; quote the "Warnings:" line; skip with "no C++ changed" when none did; every warning is red and is fixed in this gate)` : ''}`
}

const TOOLING_LANE = `
TOOLING LANE (this group touches tools/*.js or workflow YAML):
  for every changed or new tools/*.js: node --check <file>, then its tests (node --test <its test file>, or --self-test if it has one)
  for every changed or new .github/workflows/*.yml: npx --yes yaml@2.6.1 valid < <file>
  node tools/lint-serial-test-runs.js
  node tools/lint-test-scope.js
  node tools/lint-tidy-scope.js`

const EXEC_RULES = `EXECUTION RULES (violating them fails the gate):
- ONE heavy job at a time: never a build and a gate together, never two builds, never two gates.
- NO TOOL CALL MAY TAKE LONGER THAN 270 SECONDS (the prompt cache expires 5 minutes after your last call, and every expiry re-writes your whole context). A command that can run longer (a cold build, the run-gate command, a dependency install) starts DETACHED with stdout+stderr to a log under F:/tmp/gate/ (PowerShell  Start-Process -NoNewWindow -RedirectStandardOutput <log> -RedirectStandardError <log>.err -PassThru , keep the PID), then you wait in calls of at most 270 s each (Wait-Process -Id <pid> -Timeout 270 -ErrorAction SilentlyContinue) and between waits read ONLY the last line of the log. Read the result (the tail of the log, the GATE line) once, when the process has exited. A short command runs in the foreground with its output to a log, then tail that log.
- DISK GUARD: NEVER run find /c, find /, du or any disk-wide walk; only ever tail a log, never cat it whole.
- NEVER use run_in_background. NEVER use the Monitor tool.
- A command a hook blocks ("BLOCKED by tools/hooks/...") is a ruling, not an obstacle: never rephrase the command to get past the hook; quote the message in summary. A build or test blocked because the change set holds nothing a compiler sees is "not applicable", not a red.
- NEVER write outside the repo and F:/tmp. NEVER build a plugin bundle target, NEVER run pluginval, tools/gen-screenshots.js, a recorder, tools/run-cpu-tests.js or anything that installs into a system folder: those lanes belong to the main loop and are listed in ${LANES_DOC}.
${GATE_PREFIX ? `- EVERY run of a C++ test executable, run-gate and a single case alike, starts with "${GATE_PREFIX.trim()}" in front of the command (see ${TASKS}). Never run a test executable without it.
` : ''}- The moment every lane's last result line is in hand, call StructuredOutput.`

const phaseFiles = dispatch.groups.flatMap(groupFiles)
const phaseHasNative = touchesNative(phaseFiles) || nativeTargets.length > 0 || testTargets.length > 0
// Every lane the phase touched, as the remediation round runs them.
const ALL_LANES = (out) => `${touchesOrchestrator(phaseFiles) ? ORCH_LANE : ''}${phaseHasNative ? NATIVE_LANE(testTargets, out, { pluginLints: touchesPlugin(phaseFiles) || pluginsTouched.length > 0, closing: true }) : ''}${touchesTooling(phaseFiles) ? TOOLING_LANE : ''}` || '\n(none: this phase touches no gated lane)'

const implResults = []
let buildLog = null

if (stage === 'build') for (const group of dispatch.groups) {
  phase('Implement')
  log(`Group "${group.name}": ${group.tasks.length} task(s), ${group.parallel ? 'parallel' : 'sequential'}`)

  const compileNote = group.parallel
    ? 'Other tasks of your group run beside you: do NOT build C++ and do NOT install dependencies; you MAY type-check your own TypeScript file (npx tsc --noEmit).'
    : `You MAY run one quick check of your own work: npx tsc --noEmit for TypeScript, or ONE capped build of your own test target (${CMAKE} --build ${BUILD_DIR} --config Release --target <your test target> -- -m:2 /nr:false, output to a log under F:/tmp/gate/, never a plugin bundle target).`
  const runTask = (t) => () =>
    run(
      `${CONTEXT}\n\nExecute this implementation task EXACTLY. FIRST open ${TASKS} and read the full section for task ${t.id} — that section is your AUTHORITATIVE instruction (the summary below is orientation only). Artifacts for reference: ${SPEC}, ${PLAN}. Write the failing test FIRST, then implement (a probe task follows its own section instead). Do NOT run the gate (a dedicated build agent does that after your group). ${compileNote} Do not touch any file outside your task's file list. Never commit, never push, never touch the user's real setup, never run a lane that needs the user (see the constraints): a task whose work is such a lane writes its script and its entry in ${LANES_DOC} and returns done with notes "deferred to the main loop at close: run <script>". If the task section says STOP AND SURFACE (or its outcome is a decision only the user can take), return status "blocked" with the decision needed in notes.\n\nTASK ${t.id}: ${t.title}\nFILES: ${t.files.join(', ')}\n\nORIENTATION: ${t.instructions}${retryTasks.includes(t.id) ? `\n\nRETRY (epoch ${retryEpoch(group.name)}): this task's section in ${TASKS} was REWRITTEN after a user ruling (see the spec's Clarifications). Its own file list SUPERSEDES the FILES line above; the title and orientation above may be stale.` : ''}`,
      { label: `impl:${t.id}`, phase: 'Implement', schema: IMPL_RESULT },
    )

  if (group.parallel) {
    const rs = await parallel(group.tasks.map(runTask))
    implResults.push(...rs.filter(Boolean))
  } else {
    for (const t of group.tasks) {
      const r = await runTask(t)()
      if (r) implResults.push(r)
    }
  }

  // Honour an implementer's stop-and-surface.
  const blockedHere = implResults.filter(r => r && r.status === 'blocked' && group.tasks.some(t => t.id === r.task_id) && !unblocked.includes(r.task_id))
  for (const r of implResults) if (r && r.status === 'blocked' && unblocked.includes(r.task_id) && group.tasks.some(t => t.id === r.task_id)) log(`Group "${group.name}": ${r.task_id} is blocked in the cache but listed in args.unblock — continuing (ruling recorded)`)
  if (blockedHere.length) {
    log(`Group "${group.name}": ${blockedHere.map(r => r.task_id).join(', ')} reported BLOCKED — stopping the stage`)
    return {
      stage: 'build', phase: phaseNum, slug: SLUG, status: 'BLOCKED',
      blocked_group: group.name, blocked_tasks: blockedHere, impl_results: implResults,
      next: 'A task reported status "blocked". Read its notes, take the decision it asks for (ask the user at once if it is theirs), then re-run stage "build" with resumeFromRunId and args.unblock: ["<task_id>"].',
    }
  }

  // Gate after every group so errors localize to the group that caused them.
  phase('Build+Test')
  const isLastGroup = group === dispatch.groups[dispatch.groups.length - 1]
  const files = groupFiles(group)
  // Earlier groups run only the lanes their files touch. The last group runs every lane the PHASE touched, once, on
  // the finished tree: the one closing gate (it is where a wrong narrowing or an incomplete file list shows). A
  // group whose files reach no lane (docs, specs) runs no gate: an untouched test cannot change its verdict.
  const runNative = isLastGroup ? phaseHasNative : touchesNative(files)
  const runTooling = isLastGroup ? touchesTooling(phaseFiles) : touchesTooling(files)
  const runOrch = isLastGroup ? touchesOrchestrator(phaseFiles) : touchesOrchestrator(files)
  const gateTargets = isLastGroup ? testTargets : testTargetsFor(files)
  const pluginLints = isLastGroup ? (touchesPlugin(phaseFiles) || pluginsTouched.length > 0) : touchesPlugin(files)
  if (!runOrch && !runNative && !runTooling) {
    log(`No gate for "${group.name}": its files reach no lane`)
    continue
  }
  log(`Gate for "${group.name}": ${[runOrch && 'orchestrator', runNative && `native (${gateTargets.join(', ') || 'consumers only'})`, runTooling && 'tooling'].filter(Boolean).join(' + ')}`)

  let attempt = 0
  while (attempt < 4) {
    attempt++
    const lanes = `${runOrch ? ORCH_LANE : ''}${runNative ? NATIVE_LANE(gateTargets, gateOut(group.name, attempt), { pluginLints, closing: isLastGroup }) : ''}${runTooling ? TOOLING_LANE : ''}`
    buildLog = await run(
      `${CONTEXT_LITE}\n\nBuild and test the current tree. Run these lanes, in order:${lanes}\n\nReport verbatim results. Fix NOTHING — you are a reporter.\n\n${EXEC_RULES}\n\nGATE SEMANTICS — this gate follows group "${group.name}"; later groups are NOT implemented yet:\n- A target, package, script or directory that a LATER group of ${TASKS} creates is NOT a failure. Skip it, name it in summary as "not yet created (later group)".\n- TDD expected-reds: before reporting tests_ok=false, open ${TASKS} and read the sections of the tasks implemented so far (up to and including group "${group.name}"). A failing test a task section EXPLICITLY documents as expected-red until a later task lands is NOT a failure: count it green and cite the tasks.md line in summary. Any other failing test is a real red.\n- Expected compile-reds: a test-first group may leave a NEW test that does not compile because the item it exercises lands in a LATER task. If EVERY compile error sits in a file whose tasks.md section says so, set build_ok=true and tests_ok=true and name each such file and the tasks.md line. One undocumented error makes it a real red.\n\nREPORTING CONTRACT:\n- Wait for every command to finish; an unfinished or timed-out run is NOT a result — run it to completion.\n- NEVER return placeholder text. summary carries the real last result line of each lane step; tests_ok=false REQUIRES the failing test names + assertion output in failures.\n(retry-epoch ${gateEpoch(group.name)}: the tree may have been repaired outside the workflow since the last attempt — measure fresh.)`,
      { label: `build:${group.name}:a${attempt}`, phase: 'Build+Test', schema: BUILD_RESULT, model: MECH },
    )
    if (!buildLog) throw new Error('Build agent died — aborting to avoid blind fixes')
    if (buildLog.failures == null) buildLog.failures = ''
    if (buildLog.build_ok && buildLog.tests_ok) { log(`Group "${group.name}" green: ${buildLog.summary}`); break }
    if (attempt >= 4) break
    log(`Group "${group.name}" red (attempt ${attempt}) — dispatching fixer`)
    const fixNote = await run(
      `${CONTEXT}\n\nThe gate is red after implementing group "${group.name}" of ${TASKS}. FIRST read the "Defects found" section at the bottom of ${TASKS}, if there is one, and the spec's Clarifications: a red already triaged there for a LATER group, or already ruled by the user, is NOT yours — note it in one line and leave it. Then diagnose and fix the ROOT CAUSE of what remains. Rules: never weaken or delete a failing test to make it pass unless it demonstrably contradicts ${SPEC} (then say so loudly in your notes); never silence a warning without a one-line reason; never raise a wall-clock bar or lower a workload; fix all failures, not just the first. A root cause in shared code (dsp/, plugins/shared) is fixed there, for every plugin. NOT failures: items a LATER group creates, tests documented as expected-red until a later task, new tests documented as not compiling until a later task. If the red cannot be fixed in code (a tool that is not installed, a contradiction in the spec, a decision that is the user's), say "NOT A CODE DEFECT" and what is needed. You MAY run the lanes yourself while iterating.\n\nLANES:${lanes}\n\n${EXEC_RULES}\n\nFAILURES:\n${buildLog.failures}\n\nTASK NOTES SO FAR:\n${JSON.stringify(implResults, null, 2)}`,
      { label: `fix:${group.name}:a${attempt}`, phase: 'Build+Test' },
    )
    // A fixer that concludes the red needs a user ruling stops the stage instead of being re-dispatched.
    const fixText = typeof fixNote === 'string' ? fixNote : JSON.stringify(fixNote || '')
    const fixId = `fix:${groupKey(group.name)}`
    if (/STOP AND SURFACE|user ruling|not fixable in code|NOT A CODE DEFECT/i.test(fixText) && !unblocked.includes(fixId)) {
      log(`Group "${group.name}": fixer reports the red needs a ruling — stopping the stage`)
      return {
        stage: 'build', phase: phaseNum, slug: SLUG, status: 'BLOCKED',
        blocked_group: group.name,
        blocked_tasks: [{ task_id: fixId, status: 'blocked', files_written: [], notes: fixText }],
        last_build: buildLog, impl_results: implResults,
        next: `The fixer reports a red it cannot fix in code. Read its notes, ask the user at once if the decision is theirs, amend spec/plan/tasks and the test, then re-run stage "build" with resumeFromRunId, args.unblock including "${fixId}" and args.gate_epochs {"${groupKey(group.name)}": 2}.`,
      }
    }
  }
  if (!buildLog.build_ok || !buildLog.tests_ok) {
    return {
      stage: 'build', phase: phaseNum, slug: SLUG, status: 'FAILED_RED_TREE',
      failed_group: group.name, last_build: buildLog, impl_results: implResults,
      next: 'Tree is red after 4 fix attempts. Inspect failures, fix in the main loop, then re-run stage "build" with resumeFromRunId and args.gate_epochs for this group.',
    }
  }
}

// ---------------------------------------------------------------------------
// Comply — adversarial verification of every FR/SC against the real tree.
// args.verify_epoch: a second "verify" run in one session with resumeFromRunId replays the cached verdicts unless
// this number changes (it is part of every verifier's prompt).
// ---------------------------------------------------------------------------
phase('Comply')
const verifyEpoch = Number.isInteger(A.verify_epoch) ? A.verify_epoch : 1
const oneCase = `one case by name: npx vitest run -t "<test name>" in ${APP_DIR}; node --test --test-name-pattern "<name>" <file>; or ${GATE_PREFIX}${BUILD_DIR}/bin/Release/<test executable>.exe "<TestName>"`
const complyLenses = [
  { key: 'fr', what: `every FR-xxx in ${SPEC}: open the implementation, read the code, confirm the requirement is met. Evidence = file:line + a one-sentence proof from the code you quote.` },
  { key: 'sc', what: `every SC-xxx in ${SPEC}: RUN the specific test or measurement yourself (${oneCase}) and paste the ACTUAL output and numbers vs the threshold. Never paraphrase output. Never run a whole C++ executable, and never one of the lanes no agent runs (${USER_LANES}): take those readings from the record files under ${EVIDENCE}/ and specs/krate-demo/ (quote file and line). An SC whose lane is listed in ${LANES_DOC} and has no record yet is "pending-lane": name the entry and the record it will write, and give the evidence of the automatable part. A probe SC passes only on its numbered entry in ${PROBE_RESULTS}. An SC only the Windows CI run can prove is "pending-ci" with its build-windows / test-windows job and assertion named, plus the local evidence that exists.` },
  { key: 'constraints', what: `the cross-cutting constraints, each as its own item, each judged on what THIS phase added or changed: CC-coordinates (search the phase's schemas, metadata, protocol messages, host and orchestrator code for a screen coordinate or an input-injection call; quote what you find), CC-no-ai (the dependencies in ${APP_DIR}/package.json and its lockfile and in the CMake files: no model SDK, speech SDK or MCP library; no outbound network call other than the recorder's local control connection; run the "no AI inside" check if it exists and quote it), CC-validate (every path into the engine takes a validation result bound to the file's hash; quote the call order), CC-param-path (sound changes only through the host parameter mechanism; presentation code holds no parameter state and changes no audio parameter; quote), CC-threads (GUI mutations on the plugin's UI thread; nothing of the Presentation API reachable from process(): node tools/lint-audio-thread-allocations.js verbatim if a plugin changed), CC-generic (no plugin name or plugin-specific constant in host or orchestrator code: the plugin-name check if it exists, a search otherwise), CC-contracts (every schema the phase touched has a version and a version check where it is read; if the demo-file schema changed, FORMAT.md changed with it and every example validates: run that test by name), CC-state (if a plugin changed: no new parameter, no state byte, no parameter type change at an existing ID: node tools/lint-plugin-state-paths.js and node tools/lint-plugin-editor-baseline.js verbatim), CC-real-setup (search the phase's tests for a system VST3 folder, ProgramData, the user's settings directory, or a plugin loaded from anywhere but the build tree by explicit path; quote), CC-warnings (in ${APP_DIR}: the type check and the lint command, quoted; for C++: node tools/check-build-warnings.js on this phase's build logs under F:/tmp/gate/, quoted; an incremental rebuild proves nothing), CC-lints (node tools/lint-serial-test-runs.js, node tools/lint-test-scope.js, node tools/lint-tidy-scope.js, node tools/lint-float-bit-goldens.js, plus node tools/lint-odr.js where C++ changed; quote verbatim), CC-tidy (clang-tidy on the changed files: its record under ${EVIDENCE}/, or "pending-lane"; not applicable if no C++ changed), CC-lanes (${LANES_DOC} lists every lane no agent runs that the spec needs, each with its script, what the user does first, and its record file; a lane the spec needs that has no entry is a fail).` },
]
const complyResults = await parallel(
  complyLenses.map(l => () =>
    run(
      `${CONTEXT}\n\nYou are the COMPLIANCE verifier (verify-epoch ${verifyEpoch}). Default verdict is FAIL until you personally verify otherwise — assume the implementers cut corners. Verify ${l.what}\n\nAn item without concrete evidence (real file:line, real measured output) must be verdict "fail" with evidence explaining what is missing. One heavy job at a time: you run single cases and cheap lints only, never a build of more than your one test target, never a gate.`,
      { label: `comply:${l.key}`, phase: 'Comply', schema: COMPLY_SCHEMA },
    ).then(r => r.items.map(i => ({ ...i, lens: l.key }))),
  ),
)
const complyItems = complyResults.filter(Boolean).flat()
const isOpen = (i) => i.verdict === 'fail' || i.verdict === 'partial'
const failures = complyItems.filter(isOpen)
log(`Compliance: ${complyItems.filter(i => i.verdict === 'pass').length} pass, ${complyItems.filter(i => i.verdict === 'pending-ci').length} pending-ci, ${complyItems.filter(i => i.verdict === 'pending-lane').length} pending-lane, ${failures.length} fail/partial`)

// One bounded remediation round for compliance failures, then re-verify just those.
let finalItems = complyItems
if (failures.length > 0) {
  log('Dispatching remediation for failing compliance items...')
  await run(
    `${CONTEXT}\n\nFix these compliance failures against ${SPEC}. Rules: failing test first where a behaviour is wrong, no threshold relaxing, no test deletion, zero warnings, the gate must stay green.\n\nTRIAGE FIRST: sort every item into one of four classes before touching anything.\n- WORDING: the FR/SC row still says what a recorded Clarifications ruling superseded. Fix = amend the row to the ruling in ${SPEC}; never change code to meet superseded wording.\n- EVIDENCE: the behaviour is met but the verifier lacked output. Fix = gather it (run the one test by name, or quote the record under ${EVIDENCE}/).\n- LANE: the evidence needs a lane no agent runs (${USER_LANES}). Fix = make sure its script exists under ${EVIDENCE}/ and its entry in ${LANES_DOC} is complete; leave the item pending-lane. Never run the lane.\n- BEHAVIOUR: a real gap. Fix in code with a failing test first.\nA macOS, Linux or WSL item has no place in Krate Demo (Windows-only): report it for deletion from the spec, never implement it. Never start a measurement longer than ~20 minutes: report it as "needs the main loop".\n\nLANES (run them when done, only if you changed code):${ALL_LANES(`F:/tmp/gate/${SLUG}-remediate-e${verifyEpoch}`)}\n\n${EXEC_RULES}\n\nFAILING ITEMS:\n${JSON.stringify(failures, null, 2)}`,
    { label: 'remediate', phase: 'Comply' },
  )
  const reverify = await run(
    `${CONTEXT}\n\nRe-verify ONLY these previously-failing compliance items with the same evidence standard (real file:line, real test output run by you, ${oneCase}; a lane no agent runs is read from its record under ${EVIDENCE}/ or stays "pending-lane"). (verify-epoch ${verifyEpoch})\n\nITEMS:\n${JSON.stringify(failures, null, 2)}`,
    { label: 'reverify', phase: 'Comply', schema: COMPLY_SCHEMA },
  )
  if (reverify) {
    const reMap = new Map(reverify.items.map(i => [i.id, i]))
    finalItems = complyItems.map(i => reMap.has(i.id) ? { ...reMap.get(i.id), lens: i.lens } : i)
  }
}
const finalFailures = finalItems.filter(isOpen)
const pendingCi = finalItems.filter(i => i.verdict === 'pending-ci')
const pendingLane = finalItems.filter(i => i.verdict === 'pending-lane')
const status = finalFailures.length ? 'INCOMPLETE'
  : pendingLane.length ? 'AWAITING_MAIN_LOOP_LANES'
  : pendingCi.length ? 'COMPLETE_PENDING_CI'
  : 'COMPLETE'

// ---------------------------------------------------------------------------
// Report
// ---------------------------------------------------------------------------
phase('Report')
const report = await run(
  `${CONTEXT_LITE}\n\nWrite the compliance report to ${COMPLIANCE} (replace an earlier report) and return the same markdown. Content:\n- Header: phase ${phaseNum} (${SLUG}), overall status "${status}": COMPLETE only with zero fail/partial and zero pending-lane items; COMPLETE (PENDING-CI) if the only open items are pending-ci; AWAITING MAIN-LOOP LANES if no item fails but at least one is pending-lane; otherwise INCOMPLETE with the honest gap list first.\n- Compliance table: one row per item below, with its verbatim evidence. Do not soften any fail.\n- Lanes for the main loop: each pending-lane item with its entry in ${LANES_DOC}, what the user does first, and the record it will write. After those lanes ran, the main loop runs {phase: ${phaseNum}, stage: "verify"}.\n- PENDING-CI list: each pending-ci item with the CI job and assertion that will prove it (proved only by the one pull request into main that the user opens for the whole Krate Demo roadmap; a feature-branch push runs no CI; nothing here pushed).\n- Implementation notes: deviations reported by task agents.\n- Remaining steps for the human loop: review, the lanes above, commit. CI runs only on the single roadmap-wide pull request into main, never per phase.\n\nITEMS:\n${JSON.stringify(finalItems, null, 2)}\n\nTASK NOTES${stage === 'verify' ? ' (verify stage: the task notes are in the build run)' : ''}:\n${JSON.stringify(implResults, null, 2)}`,
  { label: 'report', phase: 'Report', schema: DOC_SCHEMA, model: MECH },
)

// Mark the roadmap phase — ONLY with zero fail/partial AND zero pending-lane items. Pending-CI is recorded as such,
// never as plain complete.
const roadmapUpdated = status === 'COMPLETE' || status === 'COMPLETE_PENDING_CI'
if (roadmapUpdated) {
  const mark = pendingCi.length ? `✅ COMPLETE (PENDING-CI: ${pendingCi.length} item(s))` : '✅ COMPLETE'
  await run(
    `You are in the Krate Audio monorepo at f:/projects/iterum. Krate Demo roadmap Phase ${phaseNum} is verified. Update ${ROADMAP}:\n1. Directly under the "### Phase ${phaseNum}: ..." heading, insert the status line: "**Status: ${mark} (<today's date, YYYY-MM-DD — get it by running the date command>)** — see ${COMPLIANCE}". If a "**Status:" line already sits directly under that heading, REPLACE that line instead, so the phase has exactly one status line.\n2. Touch NOTHING else: not the Dependency Graph, not another phase, not the Decisions log.`,
    { label: 'mark-roadmap', phase: 'Report', model: TRIVIAL },
  )
  log(`Roadmap phase ${phaseNum} marked ${mark}`)
} else {
  log(`Phase ${status} — roadmap NOT updated (${finalFailures.length} failing, ${pendingLane.length} pending-lane item(s))`)
}

// Standing rule (user, 2026-10-20): every phase close cleans up its own test output. Not while lanes are still
// owed: the remediation and gate logs under F:/tmp/gate/ are evidence until the phase closes.
let cleanupLine = 'skipped (the phase is not closed)'
if (roadmapUpdated) {
  phase('Cleanup')
  const cleanup = await run(
    `You are in the Krate Audio monorepo at f:/projects/iterum. Run exactly this command from the repo root and return its last line verbatim: node tools/clean-test-output.js --apply\nDo nothing else: no other deletions, no edits.`,
    { label: 'cleanup', phase: 'Cleanup', model: TRIVIAL },
  )
  cleanupLine = typeof cleanup === 'string' ? cleanup.trim().split('\n').pop() : JSON.stringify(cleanup)
}
log(`Cleanup: ${cleanupLine}`)

return {
  stage, phase: phaseNum, slug: SLUG,
  status,
  roadmap_updated: roadmapUpdated,
  compliance: {
    pass: finalItems.filter(i => i.verdict === 'pass').length,
    pending_ci: pendingCi.length,
    pending_lane: pendingLane.length,
    fail_or_partial: finalFailures.length,
    failures: finalFailures,
    pending: pendingCi,
    lanes: pendingLane,
  },
  last_build: buildLog,
  report_path: COMPLIANCE,
  report_markdown: report ? report.markdown : null,
  next: status === 'INCOMPLETE'
    ? `INCOMPLETE — read the failures above; fix in the main loop, then run {phase: ${phaseNum}, stage: "verify"}.`
    : status === 'AWAITING_MAIN_LOOP_LANES'
      ? `MAIN LOOP: run the lanes in ${LANES_DOC}, one heavy job at a time. Ask the user FIRST where an entry says so (unload the plugin before a bundle build, start the recorder, supply voice files, run the LLM for an authoring trial). Write each lane's record where its entry says, then run {phase: ${phaseNum}, stage: "verify"} (inside one session with resumeFromRunId: add verify_epoch: 2).`
      : 'Review the diff and compliance.md, then commit; pending-ci items stay pending until the single roadmap-wide pull request into main that the user opens.',
}
