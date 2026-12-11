export const meta = {
  name: 'block-rate-fix',
  description: 'Execute one phase of the block size and sample rate audit fix plan with independent tasks running at the same time in git worktree lanes: a preflight loads the task records from the briefs (specs/block-rate-audit/tasks/), each lane has its own build tree (system installs OFF), tasks that touch different functions run together (red test, fix, capped build, sharded gate, pluginval, tidy, reference-sound compare), a Sonnet reviewer checks each diff against the brief and the shared-code design and commits it in the lane, a lane takes its next task as soon as it is free (no wave barrier), an integrator merges each finished task into the main checkout, re-tests only what it overlaps with tasks merged since its base, and leaves the result STAGED. Two reds escalate once to Fable. Nothing is committed on the working branch.',
  whenToUse: 'When executing the block-rate audit fix plan one phase at a time, after .claude/workflows/block-rate-audit.js has written specs/block-rate-audit/{report.md,shared-design.md,fix-plan.md} and one brief per task under specs/block-rate-audit/tasks/. args: { phase: N, tasks?: ["T1.3", ...] (run only these), start_at?: "T1.7", skip?: ["T1.9"], lanes?: 1-4 (default 3), notes?: {"T1.7": "context for a relaunch"}, batch_consumers?: true (phases 2 and 5: each task gates only its shared code\'s own tests; one batch verifier at the end builds and gates every consumer once, renders the fingerprints against a pre-batch render and deletes stale baseline rows; never for phase 3), run_tag?: "run9" (names the in-run ruling files: a task that stops for the user waits up to 60 min in its lane for f:/tmp/block-rate-fix/rulings/<run_tag>-<task>-r<k>.md, written by the main loop after asking, then continues; use a new tag every run) }. It runs only on a FINISHED audit (tools/audit-fix-tasks.js --complete). The main checkout must have no uncommitted tracked changes when the run starts (commit the previous phase\'s staged work first). User rulings go in the Ruling column of the plan\'s "Tasks that stop for the user\'s ruling" table: a task that needs a ruling before it starts and has none is held with everything that depends on it, while the rest of the phase runs. Accepted work ends STAGED in the main checkout; the main loop commits. A task that waits for the user to accept its result stays on a branch block-rate-fix/<task> in its lane.',
  phases: [
    { title: 'Preflight', detail: 'task records from the briefs, recorded rulings, a clean main checkout, tasks already committed', model: 'sonnet' },
    { title: 'Lanes', detail: 'one git worktree with its own build tree per lane, system installs OFF', model: 'sonnet' },
    { title: 'Implement', detail: 'up to <lanes> independent tasks at once, each in its lane, on the model its brief names' },
    { title: 'Review', detail: 'diff vs brief and shared-design.md, red-first evidence, no relaxed bar or baseline growth, flag obligations; commits the task in its lane', model: 'sonnet' },
    { title: 'Integrate', detail: 'per finished task: cherry-pick into the main checkout, regenerate artifacts, re-test only what it overlaps with tasks merged since its base (lane greens are final), seed the fingerprint cache; left staged; the CPU lane runs once after the run', model: 'opus' },
    { title: 'Escalate', detail: 'a task red twice gets one Fable attempt', model: 'fable' },
  ],
}

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
const MAIN = 'f:/projects/iterum'
const AUDIT = 'specs/block-rate-audit'
const PLAN = `${AUDIT}/fix-plan.md`
const TASKS_DIR = `${AUDIT}/tasks`
const REPORT = `${AUDIT}/report.md`
const DESIGN = `${AUDIT}/shared-design.md`
const LANE_ROOT = 'f:/wt/block-rate-fix'
const LOG_ROOT = 'f:/tmp/block-rate-fix'
const CMAKE = '"C:/Program Files/CMake/bin/cmake.exe"'
const BUILD_DIR = 'build/windows-x64-release'
const GATE_FILTER = "'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'"
const A = (args && typeof args === 'object') ? args : {}
const LANES = Math.min(4, Math.max(1, Number(A.lanes) || 3))
// Batch-consumers mode (user, 2026-12-02): a task builds and gates only its shared code's own test executables; one
// batch verifier at the end builds every consumer once, gates it once, renders the fingerprints and deletes stale
// baseline rows. For phases whose tasks are shared-header edits (2, 5); never for adoption (3), where each plugin's own
// gate is the proof.
const BATCH = A.batch_consumers === true
const TIDY_JOBS = LANES >= 4 ? 3 : 4
const lanePath = n => `${LANE_ROOT}/lane${n}`
const TARGETS = `iterum: plugin_tests + approval_tests (for any DSP / output change), bundle Iterum; disrumpo: disrumpo_tests, Disrumpo; ruinae: ruinae_tests, Ruinae; innexus: innexus_tests, Innexus; gradus: gradus_tests, Gradus; membrum: membrum_tests, Membrum; seraphis: seraphis_tests, Seraphis; vorago: vorago_tests, Vorago; profundum: profundum_tests, Profundum; dsp/include/krate/dsp/<layer>: dsp_<layer>_tests (dsp_ieee_tests too when an IEEE TU includes the header); plugins/shared: shared_tests; tests/test_helpers: every test target whose TUs include the helper`
// A Krate plugin module loaded in a running host: building its bundle target would overwrite the installed copy under
// the host (a locked install deletes Resources/: white 200 px editor, 2026-11-29). Lanes build with installs OFF; only the
// main checkout's build installs.
const HOST_CHECK = `Before building any bundle target IN THE MAIN CHECKOUT, run  tasklist /m <Name>.vst3  for each bundle you are about to build (one command each, e.g.  tasklist /m Iterum.vst3 ). If any process is listed, a host has that plugin loaded: do NOT build that bundle and do NOT run its pluginval; report it as "host has <Name> loaded: bundle build and pluginval deferred to the user" (the tests still build and run).`

// ---------------------------------------------------------------------------
// Schemas
// ---------------------------------------------------------------------------
const TASK_RECORD = {
  type: 'object',
  required: ['task_id', 'phase', 'title', 'finding_ids', 'prerequisites', 'flags', 'model', 'exclusive', 'ruling', 'ruling_question', 'estimate_min', 'touches', 'creates'],
  properties: {
    task_id: { type: 'string' },
    phase: { type: 'integer' },
    title: { type: 'string' },
    finding_ids: { type: 'array', items: { type: 'string' } },
    prerequisites: { type: 'array', items: { type: 'string' } },
    flags: { type: 'array', items: { type: 'string' } },
    model: { type: 'string', enum: ['opus', 'sonnet'] },
    exclusive: { type: 'boolean' },
    ruling: { type: 'string', enum: ['none', 'before', 'after_verification', 'after_result'] },
    ruling_question: { type: 'string' },
    estimate_min: { type: 'number' },
    touches: { type: 'array', items: { type: 'object', required: ['file', 'symbols'], properties: { file: { type: 'string' }, symbols: { type: 'array', items: { type: 'string' } } } } },
    creates: { type: 'array', items: { type: 'string' } },
  },
}

const PREFLIGHT_SCHEMA = {
  type: 'object',
  required: ['tool_ok', 'tool_output', 'tasks', 'clean', 'dirty', 'head', 'committed', 'rulings'],
  properties: {
    tool_ok: { type: 'boolean', description: 'node tools/audit-fix-tasks.js exited 0' },
    tool_output: { type: 'string', description: 'when it did not exit 0: its stderr lines verbatim; otherwise ""' },
    tasks: { type: 'array', items: TASK_RECORD, description: 'the task records the tool printed, copied field for field' },
    clean: { type: 'boolean', description: 'the main checkout has no staged or unstaged change to a tracked file' },
    dirty: { type: 'array', items: { type: 'string' } },
    head: { type: 'string', description: 'git rev-parse HEAD of the main checkout (full sha)' },
    committed: { type: 'array', items: { type: 'string' }, description: 'task ids (selected tasks and their prerequisites) that a block-rate commit on this branch already names' },
    rulings: {
      type: 'array',
      items: {
        type: 'object',
        required: ['task', 'recorded', 'ruling'],
        properties: { task: { type: 'string' }, recorded: { type: 'boolean' }, ruling: { type: 'string' } },
      },
    },
  },
}

const LANE_SCHEMA = {
  type: 'object',
  required: ['lane', 'ready', 'problem', 'summary'],
  properties: {
    lane: { type: 'integer' },
    ready: { type: 'boolean', description: 'the worktree exists, is clean, is configured with both system-install options OFF, and has a compile database' },
    problem: { type: 'string' },
    summary: { type: 'string' },
  },
}

const IMPL_SCHEMA = {
  type: 'object',
  properties: {
    status: { type: 'string', enum: ['done', 'refuted', 'blocked', 'failed'] },
    blocker_kind: { type: 'string', enum: ['none', 'needs_user', 'prerequisite', 'threshold_unmet', 'scope', 'environment', 'other'] },
    red_evidence: { type: 'string', description: 'step 1: the failing assertion line(s) of the new test, or the block-rate test red after deleting the baseline rows, on UNCHANGED production code, verbatim with the command; for refuted: the passing line' },
    gate_line: { type: 'string', description: 'the verbatim last line of the run-gate.js command (GATE GREEN ... / GATE RED ...)' },
    pluginval: { type: 'string', description: 'per plugin whose sources changed: exit code and verdict, or "not required" with the reason' },
    tidy: { type: 'string', description: 'clang-tidy targets run and their totals, or "not required"' },
    findings_outcome: { type: 'string', description: 'one line per finding id of the task (and per finding the brief says this task resolves in its plugin): fixed (file:line, test, rows now passing with numbers) or refuted (test, passing output)' },
    baseline_rows_removed: { type: 'string', description: 'the baseline rows this task deleted, per plugin, or "none"; the only row a task adds is an EXPOSED RATE ROW (R-RATE), listed in notes' },
    reference_sound: { type: 'string', description: 'REFERENCE-SOUND: the compare-block-rate-fingerprints.js output (rows beyond the tolerances, each marked "purpose" when it is the finding\'s stated purpose, or "other"); "not REFERENCE-SOUND" otherwise' },
    flag_obligations: { type: 'string', description: 'per flag on the task, what its obligations required and the verbatim result lines; "none" when the task has no flag' },
    ruling_needed: { type: 'string', description: 'empty when none. Otherwise the question the user must rule on before this task is merged, with the evidence and your recommended answer' },
    files: { type: 'array', items: { type: 'string' }, description: 'every repo file this attempt changed or created (repo-relative); never a temporary file' },
    touched_outside_record: { type: 'string', description: 'every function you edited that the task record does not name, with the reason; "none" otherwise' },
    private_code_removed: { type: 'string', description: 'for a task that adopts a shared component: the plugin-local code it replaced and deleted (file:symbol), and the grep that shows no copy is left; "n/a" otherwise' },
    tests_added: { type: 'array', items: { type: 'string' } },
    deviations: { type: 'string', description: 'everything done differently from the brief or the design, and why; "none" if none' },
    blocker: { type: 'string' },
    notes: { type: 'string', description: 'facts the main loop needs for the commit message (consumers per CROSS-PLUGIN, CPU cases left to the integrator, load-only reds)' },
    callers_checked: { type: 'string', description: 'per function whose behaviour or signature changed: "Symbol (file): N callers -> list; how each is covered". Or "Serena unavailable: Grep used". "none" only when no function changed.' },
  },
  required: ['status', 'blocker_kind', 'red_evidence', 'gate_line', 'findings_outcome', 'baseline_rows_removed', 'reference_sound', 'flag_obligations', 'ruling_needed', 'files', 'touched_outside_record', 'private_code_removed', 'deviations', 'notes', 'callers_checked'],
}

const REVIEW_SCHEMA = {
  type: 'object',
  properties: {
    ok: { type: 'boolean' },
    problems: { type: 'array', items: { type: 'string' } },
    commit: { type: 'string', description: 'the full sha of the commit you made in the lane (only when ok), else ""' },
    files: { type: 'array', items: { type: 'string' } },
    summary: { type: 'string' },
  },
  required: ['ok', 'problems', 'commit', 'files', 'summary'],
}

// User ruling 2026-12-02 (fix-plan ruling table, "R-RATE"): a block-size fix in phases 2-4 shifts the 44.1 kHz
// reference, so a preset or scenario that already drifts across rates can tip over its bar at another rate. The
// T2.12-T2.26 batch lost all nine tasks to 47 such rows, every one on a preset already listed for rate drift.
const EXPOSED_RATE = `EXPOSED RATE ROW (user ruling R-RATE, 2026-12-02, phases 2-4; extended to phase 5 by the user, 2026-12-06): an unlisted failing row whose kind is "rate" (the key's fourth field reads "<rate> vs 44.1k") is NOT a regression and never a reason to block, reject or back out a task WHEN the same baseline file already lists at least one "rate" row for the same scenario or preset (the key's second field). Add it, never anything else: one line next to its siblings, in the file's key format, labelled "  # <the BR ids on its siblings' label, or the BR ids of the task that exposed it when the siblings say unassigned> ruled 2026-12-02" (the lint accepts a row only with that ruled label). Every other unlisted row (block-null, event-out, reconfigure, state, and a rate row on a scenario or preset with no listed rate row) stays a regression.`

const INTEGRATE_SCHEMA = {
  type: 'object',
  properties: {
    integrated: { type: 'array', items: { type: 'string' } },
    rejected: { type: 'array', items: { type: 'object', required: ['task', 'reason'], properties: { task: { type: 'string' }, reason: { type: 'string' } } } },
    snapshot: { type: 'string', description: 'the full sha that holds the main checkout\'s state after this merge (git stash create, or HEAD when nothing is staged)' },
    main_ok: { type: 'boolean', description: 'every task merged cleanly and the overlap re-test (step 6) is GREEN, or there was no overlap to re-test' },
    gate_line: { type: 'string' },
    pluginval: { type: 'string', description: 'per plugin: exit code and verdict, "deferred: host has it loaded", or "not required"' },
    cpu_lane: { type: 'string', description: 'the run-cpu-tests.js result lines for CPU-flagged tasks, or "not required"' },
    conflicts: { type: 'array', items: { type: 'string' } },
    summary: { type: 'string' },
  },
  required: ['integrated', 'rejected', 'snapshot', 'main_ok', 'gate_line', 'pluginval', 'cpu_lane', 'conflicts', 'summary'],
}

const BATCH_SCHEMA = {
  type: 'object',
  properties: {
    ok: { type: 'boolean', description: 'the consumer build is clean and the consumer gate GREEN with every task still staged, after any culprit was backed out' },
    gate_line: { type: 'string', description: 'the verbatim last line of the consumer gate (after any back-out)' },
    long_lines: { type: 'string', description: 'last lines of the [block-rate][long] runs, or "none needed"' },
    baseline_rows_removed: { type: 'array', items: { type: 'string' }, description: 'every stale baseline row deleted, "<plugin>: <row key>"' },
    baseline_rows_added: { type: 'array', items: { type: 'string' }, description: 'every EXPOSED RATE ROW added under the user ruling, "<plugin>: <row line> <- <task>"' },
    fingerprint_table: { type: 'string', description: 'the compare output per plugin, each row marked purpose/other with the task(s) whose change reaches that plugin; "no row beyond the tolerances" when clean' },
    other_rows: { type: 'array', items: { type: 'string' }, description: 'fingerprint rows that are not a stated purpose, or a purpose row beyond 2 dB: they wait for the user' },
    pluginval: { type: 'string' },
    rejected: { type: 'array', items: { type: 'object', required: ['task', 'reason'], properties: { task: { type: 'string' }, reason: { type: 'string' } } } },
    summary: { type: 'string' },
  },
  required: ['ok', 'gate_line', 'long_lines', 'baseline_rows_removed', 'fingerprint_table', 'other_rows', 'pluginval', 'rejected', 'summary'],
}

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const CONTEXT = `Repository: ${MAIN} (Krate Audio monorepo, VST3 SDK + VSTGUI, C++20). Nine plugins under plugins/ (iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum) on the shared KrateDSP library (dsp/include/krate/dsp/) and plugins/shared/.
An audit of how the plugins behave across host block sizes and sample rates (${REPORT}) produced a shared-code design (${DESIGN}), a fix plan (${PLAN}) and ONE BRIEF PER TASK under ${TASKS_DIR}/. THE BARS (user rulings 2026-12-02, final): B1 the render at any block size 1..8192 (and varying sizes) nulls against the 512-sample render to -80 dB, events at their sample offsets; B2 44.1, 48, 88.2, 96, 176.4, 192 kHz all work and do the same thing in physical units; B3 44.1 kHz is the voicing reference, other rates are brought to it and the 44.1 kHz sound stays; B4 no crash, NaN, allocation or silence at any rate x block, zero-length blocks and live re-configuration work. SHARED CODE FIRST (the user's requirement): a pattern that occurs in more than one plugin is fixed once in dsp/ or plugins/shared and adopted by every affected plugin; no plugin keeps or grows a private copy of what a shared component does.
This run executes tasks of that plan IN PARALLEL: up to ${LANES} at a time, each in its own git worktree ("lane") with its own build tree, on a base that holds every task accepted so far. A reviewer commits each finished task in its lane; an integrator then merges the lane commits into the main checkout, where they are left staged.
TOKEN ECONOMY (user, 2026-12-05: every token is paid for): spend tokens only on what the task needs. Read the parts of a file you need (offset/limit, Grep), not whole large files; never re-read a file you already read or re-run a command for its output; read logs with tail or grep, not in full; no exploratory side quests, no optional extra checks beyond the brief and these rules, no restating the brief or narrating plans; keep every report terse and factual.
WAITING IS PAID BY THE MINUTE OF CACHE (user, 2026-12-08): the prompt cache expires 5 minutes after your last call, and every expiry re-writes your whole context at ten times the price of a read (one ASan pass waited 540 s per check and paid 45 full re-writes). So NO TOOL CALL MAY TAKE LONGER THAN 270 SECONDS (Bash/PowerShell timeout at most 270000). A command that can run longer (a cold build, a gate, an ASan pass, a [long] case) starts DETACHED with stdout+stderr to a log (PowerShell  Start-Process -NoNewWindow -RedirectStandardOutput <log> -RedirectStandardError <log>.err -PassThru , keep the PID), then you wait in calls of at most 270 s each (Wait-Process -Id <pid> -Timeout 270 -ErrorAction SilentlyContinue), and between waits read ONLY the last line of the log (tail -n 1, or the run-gate heartbeat line); read the full result (tail of the log, the GATE line) once, when the process has exited. Never cat or dump a whole log while waiting.`

function laneFacts(n) {
  const L = lanePath(n)
  return `YOUR LANE: ${L} (lane ${n} of ${LANES}). It is a full checkout of the repository with its own build tree ${L}/${BUILD_DIR} and its own compile database ${L}/build/windows-ninja. EVERYTHING you do happens there:
- Files: Read / Edit / Write / Grep / Glob with paths under ${L.replace(/\//g, '\\')}\\ (Windows backslashes for those tools). NEVER edit, stage or build anything under ${MAIN}: other agents and the integrator own it.
- Shell commands: start every command with  cd "${L}" &&  (git may use  git -C "${L}"  instead). Run the repo's tools as the lane's own copies (node tools/...).
- Other lanes run other tasks right now, possibly in the same files. Stay inside the functions your task record names.`
}

const READ_FIRST = n => `READ FIRST (in your lane):
1. Your brief ${lanePath(n)}/${TASKS_DIR}/<task id>.md, whole. It is self-contained: the task record (json block at the top), the findings with their evidence, the design component it builds or adopts, the code anchors, the failing test, the fix, the acceptance check and the scope. Do not read other tasks' briefs.
2. In ${lanePath(n)}/${PLAN}: the sections "## How to execute a task", "## Flags" and "## Parallel execution" (find each with Grep for its heading and read that section only).
3. In ${lanePath(n)}/${DESIGN}: the section(s) your brief names. The design wins over a brief that contradicts it only where the brief says so; otherwise report the contradiction in deviations.
Anchors carry line numbers from the audited commit; earlier tasks moved lines. Find the quoted snippet with Grep; never edit by line number alone.`

const overrides = n => {
  const L = lanePath(n)
  const batch = BATCH ? `BATCH-CONSUMERS MODE (this run; it wins over every line below that differs):
- Build and gate ONLY the shared code's own test executables: dsp_<layer>_tests (plus dsp_ieee_tests when an IEEE TU includes the header) for a dsp/include change, shared_tests for a plugins/shared change, the helper's own self-test target for a tests/test_helpers change. Never build or gate a plugin test target (plugin_tests, approval_tests, <plugin>_tests) or a bundle, and run no pluginval: the batch verifier builds every consumer once and gates it once at the end of the run. Exception: a task whose record touches a plugin's own plugins/<p>/src builds and gates that plugin (and its pluginval) as usual.
- REFERENCE-SOUND and BASELINE are the batch verifier's: render no fingerprint and delete no baseline row in the lane. Write "deferred to the batch verifier" in reference_sound and baseline_rows_removed, and list in notes the plugins and the baseline rows your brief expects your fix to move or remove (the verifier attributes rows by them). A plugin gate you do run (the own-src exception) that is red ONLY on stale rows and on EXPOSED RATE ROWS (below) counts as green: quote the gate line, list those rows in notes, add and delete nothing (the verifier does).
- Everything else stays: the red test first, zero warnings, clang-tidy, the MACOS obligations, generated artifacts.
` : ''
  return `${batch}LANE OVERRIDES OF THE PLAN (these win over the plan text and the brief):
- Step 6 "Commit" is REPLACED: do NOT commit, do NOT stage, stash, amend or push. Leave your changes uncommitted in the lane; a reviewer commits them there.
- Targets: ${TARGETS}. Find what your change reaches with  cd "${L}" && node tools/affected-tests.js  (the test TUs in reach name their targets by directory) and build those targets plus the bundle of every plugin whose src/ or resources/ you changed.
- Build, capped and without MSBuild node reuse:  cd "${L}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target <targets> -- -m:2 /nr:false  > ${LOG_ROOT}/<task>/build.log 2>&1 . The first build in a lane is cold and slow; that is expected. The lane is configured with -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF: it never writes a system folder, and must not be reconfigured otherwise. Zero warnings.
- Gate, with this run's share of the machine:  cd "${L}" && node tools/run-gate.js --share ${LANES} --filter ${GATE_FILTER} --out ${LOG_ROOT}/<task>/gate <exes>  (it runs the cases your uncommitted changes reach). Always pass --out. A [long] case your task adds or whose baseline rows it removes runs once more by its name.
- pluginval, per plugin whose sources changed:  ${MAIN}/tools/pluginval.exe --strictness-level 5 --validate "${L}/${BUILD_DIR}/VST3/Release/<Name>.vst3"  (the lane's bundle; the exit code is the verdict).
- clang-tidy:  cd "${L}" && pwsh -NoProfile -File ./tools/run-clang-tidy.ps1 -Target <plugin|dsp|shared> -BuildDir build/windows-ninja -Jobs ${TIDY_JOBS}  once per area your diff touches (it analyzes only your changes; never a whole-target sweep). Phantom warnings from a stale compile database: reconfigure the lane's ninja preset once (installs OFF), then re-run.
- Never run  tools/check-portability.js  or  tools/lint-audio-thread-allocations.js  yourself, even where a brief or the plan lists them: the reviewer's lane commit triggers the commit hooks, which run check-portability --staged (GCC syntax of exactly the changed files) and the audio-thread lint with the other cheap CI lints; a red there comes back to you as a review problem. The MACOS obligations (tools/macos-fastmath-repro.sh, tools/clangcl-fastmath-build.ps1, the finite / musical-time lints) still run in the lane.
- tools/clangcl-fastmath-build.ps1 ALWAYS with  -BuildDir ${LOG_ROOT}/lanes/lane${n}/clangfast  (this lane's tree, about 800 MB, built incrementally by every MACOS task in this lane). Never the default F:\\tmp\\clangfast (shared with other sessions) and never a folder under your task's log directory: a per-task tree is a cold build every time and leaves 800 MB behind on a nearly full drive.
- Timing cases ([performance], [perf], [benchmark]) and tools/run-cpu-tests.js need an idle machine: never run them in a lane. A CPU-flagged task says so in notes; the timing cases run once after the whole run, on an idle machine.
- REFERENCE-SOUND, first decide whether a fingerprint can show anything: it renders ONLY 44.1 kHz / 512. Render none (reference_sound = "skipped: <which reason, with the test name or the call-site grep>") when the 44.1 kHz / 512 render cannot change: (a) the change adds or edits code that no plugin's process path calls yet (grep the call sites; a component not adopted until phase 3), or (b) a test of this task asserts that the changed code's output at 44.1 kHz is unchanged (an identity / bit-exact / "unchanged at 44.1k" case) for every path a plugin uses. Otherwise render as below. Adoption tasks (phase 3) whose proof is "the render does not move" always render.
- REFERENCE-SOUND rendering: the "before" fingerprint of a plugin depends only on your base, so it is rendered ONCE per base and shared by every task on that base, never re-rendered. Cache: ${LOG_ROOT}/fingerprints/<base sha>/<plugin>-fingerprint.csv (<base sha> = the full sha you checked out in PREPARE). Before your first production edit, for each plugin you need: if that file exists, copy it to ${LOG_ROOT}/<task>/before-<plugin>.csv and render nothing; if not, build and run the plugin's reference-fingerprint case (the hidden case the guard task added; its name is in the brief or grep the plugin's block_rate_test.cpp for "fingerprint") with BLOCK_RATE_FINGERPRINT_DIR set to ${LOG_ROOT}/<task>/before-render, then publish it for the other tasks: copy the CSV to <cache file>.tmp-<task> and mv it onto <cache file> (a rename, so nobody reads half a file), and copy it to ${LOG_ROOT}/<task>/before-<plugin>.csv. After the fix, render each such plugin once more into ${LOG_ROOT}/<task>/after-<plugin>.csv (never into the cache); then  node tools/compare-block-rate-fingerprints.js ${LOG_ROOT}/<task>/before-<plugin>.csv ${LOG_ROOT}/<task>/after-<plugin>.csv  per plugin and put its output in reference_sound, each row marked "purpose" (the finding's stated purpose: a per-block step that is now smooth) or "other". An "other" row goes into ruling_needed after the task is finished. If the guard task has not landed yet (no such case), say so: that is a prerequisite blocker.
- BASELINE: delete the plugin's baseline rows (plugins/<key>/tests/block_rate_baseline.txt) that your fix makes pass, and only those; never add a row, never loosen a bar, a block size, a rate or a scenario. A row your fix should fix and does not: the task is not done. The one exception: ${EXPOSED_RATE} Outside batch mode you add such a row yourself and list it in notes as "added (R-RATE): <row>".
- Generated artifacts: before you return, run  cd "${L}" && node tools/gen-repo-map.js --check ,  node tools/gen-symbols.js --check  and  node tools/gen-specs-index.js --check ; regenerate each stale one and list it in files.
- After any run of dsp_systems_tests:  git -C "${L}" status --porcelain specs/  and restore every changed file under specs/profundum-*/evidence/ with git checkout (those cases rewrite their evidence CSVs).
- SCOPE (this is what makes parallel work safe): edit only the functions and files your task record's touches / creates name ("+" = only ADD lines there). A small, clearly necessary edit elsewhere: make it and report it in touched_outside_record. More than that: status "blocked", blocker_kind "scope", naming the functions, without leaving half a fix behind. Never reformat, reorder or tidy code you are not fixing.
- SHARED CODE: a fix in dsp/include, plugins/shared or tests/test_helpers only when the record names that file; then list every consumer (grep -rl over plugins/, dsp/ and tests/) in notes and build and gate every executable they belong to. An adoption task DELETES the plugin-local code the shared component replaces (private_code_removed, with the grep). Never add plugin-local logic that duplicates a shared component; if the shared component cannot serve this plugin as the design says, status "blocked", blocker_kind "scope", with the reason.
- A red gate case your change cannot reach: run that one case by name once. Green alone + a wall-clock assertion = load from the other lanes: record it in notes. Red alone = yours to fix, or status "failed" with the evidence. Never call a failure "pre-existing" and move on.`
}

const EXEC_RULES = `EXECUTION RULES:
- ONE heavy job at a time IN YOUR LANE: your build, gate, pluginval, clang-tidy and WSL tools never overlap each other. The caps above keep the machine usable; never widen them.
- Every command's stdout+stderr goes to a log under ${LOG_ROOT}/<task id>/, then you tail that log. Never re-run a slow command to re-read its output. A command that finishes within 270 s runs in the foreground; a longer one runs detached and is waited on in calls of at most 270 s, exactly as WAITING above says.
- NEVER use run_in_background or the Monitor tool; no sleep or polling other than the 270 s waits on a detached command of yours.
- CHECKPOINTS (so a crash or a relaunch never loses finished work): right after your new test is shown red, and again right after the fix builds with zero warnings, save the lane's work:  cd "<your lane>" && git diff HEAD > ${LOG_ROOT}/<task id>/checkpoint-<k>.patch  (k = 1, 2, ... counting up across attempts; never overwrite one) and copy every untracked file of yours ( git ls-files --others --exclude-standard ) with  cp --parents <file> ${LOG_ROOT}/<task id>/checkpoint-<k>-new/ . Name the newest checkpoint in notes. NEVER run find /c, find /, du or any disk-wide walk. Never run tools/clean-test-output.js. Never run wsl --shutdown or anything that stops or restarts WSL.
- CALLER CHECK (before editing): load Serena once with ToolSearch "select:mcp__serena__find_symbol,mcp__serena__find_referencing_symbols,mcp__serena__get_symbols_overview". Serena indexes the MAIN checkout (equal to your lane's base for existing code): look callers up there, then edit in your lane. For EVERY function whose behaviour or signature you change, run find_referencing_symbols (header and .cpp both) and account for every caller; confirm an empty answer with Grep. Report in callers_checked. Only if Serena is absent or errors, Grep and say so.
- Before you report, run  git diff --stat  and  git diff -w --stat  in your lane: a file whose count drops under -w holds whitespace-only hunks; restore every such hunk you did not need (reviewers refuse them, which costs a whole attempt).
- Before you report, run the ratchet lints the commit hook runs on your change, from your lane:  node tools/lint-float-recursive-state.js  (and, when you touched plugin src or test helpers,  node tools/lint-block-rate-probe.js  and  node tools/lint-audio-thread-allocations.js ). A STALE entry (a site you fixed that the baseline still lists) is deleted from that baseline file in your lane; deleting is always allowed. Never add an entry. Run 11: T5.6's last attempt was lost because a stale float-lint entry blocked the reviewer's commit.
- New files with the Write tool (no heredocs). Read a file before editing it. Before creating any class or struct, grep dsp/ and plugins/ for the name (ODR). Node.js for any helper script, never Python. One git operation per command, never chained. Factory presets change only through their generator; never hand-edit a .vstpreset, never copy into an install folder. Never touch a version.json.
- TEST EDITS (user ruling 2026-12-03, T3.15): where a brief says a test passes "unedited" or "with no test edited", no test ASSERTION may be weakened, removed or changed; other test edits that keep every assertion's meaning (a test double honouring the interface contract, a fixture, a workload size a prescribed design change requires) are allowed and listed in touched_outside_record with their reason. They are not a reason to stop for a ruling.
- The bars and the brief's thresholds are final. Never relax a threshold, weaken an assertion, tag a test hidden, shrink a workload or grow a baseline to get green. If a bar cannot be met, stop with status "blocked", blocker_kind "threshold_unmet", and the measured numbers. Nothing is removed (control, interaction, parameter, preset, feature) unless the brief says so and the user ruled on it. Real-time rules hold on every audio-thread path.
- VERIFY-FIRST (PLAUSIBLE findings): if the new test PASSES on unchanged code, keep the test, change no production code for that finding, record it as refuted.
- Finish every step of the plan loop (1 red test, 2 fix, 3 capped build with zero warnings, 4 sharded gate GREEN, 5 pluginval + clang-tidy, generated artifacts in sync, every flag obligation) before returning "done". Return via StructuredOutput the moment you have the results.`

// In-run rulings: the main loop asks the user and writes the answer to rulingFile(); a cheap waiter polls for it.
const RUN_TAG = String(A.run_tag || `phase${A.phase}`).replace(/[^A-Za-z0-9_-]/g, '')
const MAX_RULING_WAITS = 2
const RULING_WAIT_MIN = 60
const rulingFile = (id, k) => `${LOG_ROOT}/rulings/${RUN_TAG}-${id}-r${k}.md`
// A finished task that asks a question waits too (run 9: T5.4 and T5.25 finished "done" with a question, were parked
// on their lane branches instead of asked, and their collisions held T5.5, T5.6, T5.18 and T5.42 out of the run).
const askable = impl => ((impl.status === 'done' || impl.status === 'refuted') && !!String(impl.ruling_needed || '').trim())
  || ((impl.status === 'blocked' || impl.status === 'failed')
    && !['prerequisite', 'environment'].includes(impl.blocker_kind)
    && (impl.blocker_kind === 'needs_user' || !!String(impl.ruling_needed || '').trim()))
const WAIT_SCHEMA = {
  type: 'object',
  properties: {
    answered: { type: 'boolean' },
    ruling: { type: 'string', description: 'the answer file\'s full text, verbatim; empty when not answered' },
  },
  required: ['answered', 'ruling'],
}
const waiterPrompt = file => `You wait for the user's answer to a question, written to the file ${file} by the main loop. Do only this:
1. Run this Bash command (timeout 270000) and nothing else:  for i in $(seq 1 26); do [ -f "${file}" ] && break; sleep 10; done; [ -f "${file}" ] && echo FOUND || echo WAITING
2. If it printed WAITING, run the same command again. Stop after 13 runs in all (about ${RULING_WAIT_MIN} minutes).
3. If it printed FOUND, read the file with the Read tool (Windows path ${file.replace(/\//g, '\\')}) and return answered=true and its full text, verbatim, as ruling. After 13 runs of WAITING return answered=false, ruling "".
Never write, edit or delete any file; run no other command; no commentary.`

function rulingNote(t, recorded) {
  if (recorded) return `\n\nRULING RECORDED BY THE USER for ${t.task_id} (final: build this option, never ask again): ${recorded}`
  if (t.ruling === 'after_verification') {
    return `\n\nRULING AFTER VERIFICATION (question: ${t.ruling_question}): run your VERIFY-FIRST test(s) first. If the finding is refuted, finish as refuted. If it is confirmed, no ruling is recorded for ${t.task_id}: stop with status "blocked", blocker_kind "needs_user": keep the verification test in the lane, change no production code, and put the measured result, the question and your recommended answer in blocker.`
  }
  if (t.ruling === 'after_result') {
    return `\n\nRULING AFTER THE RESULT (question: ${t.ruling_question}): finish the task completely, then ALWAYS fill ruling_needed with the evidence (the reference-sound table) and the question; the task then waits on its lane branch for the user instead of being merged.`
  }
  return ''
}

function implPrompt(t, n, base, attempt, feedback, ctx) {
  const L = lanePath(n)
  const prepare = ctx.continuation
    ? `THIS IS A CONTINUATION AFTER THE USER'S RULING. Your previous run of this attempt stopped for the user; its report:\n${feedback}\nThe lane still holds that work, uncommitted: do NOT reset, stash, clean or check out anything (inspect with  git -C "${L}" status --porcelain ). Apply the ruling below. Re-run ONLY what the ruling changes: the cases it names or whose code or test you change for it (by name, or the gate scoped to those files); never repeat a build, gate, pluginval or measurement the ruling does not touch (a green result is final). Then finish every step still open (clang-tidy, MACOS obligations, generated artifacts, the report) and return as usual; reuse the earlier evidence lines that still hold. The ruling answers your earlier question: return ruling_needed empty unless the ruling itself raises a NEW question (then ask only that one).`
    : attempt === 1 && !ctx.redo
    ? `PREPARE THE LANE (first, one command at a time): (1)  git -C "${L}" status --porcelain  — if it lists anything, those are a blocked earlier task's finished work, kept for its relaunch: save them with  git -C "${L}" stash push -u -m "block-rate-fix leftover before ${t.task_id}"  (never reset --hard or clean them away), then confirm  git -C "${L}" status --porcelain  is empty (build/ is ignored and survives). (2)  git -C "${L}" checkout --detach ${base}  — your base: the main checkout with every task accepted so far. (3)  git -C "${L}" submodule update --init --recursive . (4)  mkdir -p ${LOG_ROOT}/${t.task_id} .`
    : ctx.redo
      ? `THIS TASK IS BEING REDONE ON A NEW BASE. Its earlier commit ${ctx.redo.commit} passed review but was backed out when it was merged: ${ctx.redo.reason}\nPREPARE THE LANE (one command at a time): (1)  git -C "${L}" reset --hard  then  git -C "${L}" clean -fd . (2)  git -C "${L}" checkout --detach ${base} . (3)  git -C "${L}" cherry-pick -n ${ctx.redo.commit}  (resolve conflicts keeping the other tasks' code), then  git -C "${L}" reset  so nothing is staged. (4) Re-run the whole loop on this base.`
      : `THIS IS ATTEMPT ${attempt}. A previous attempt did not pass. Its report and the reviewer's problems:\n${feedback}\nThe lane still holds that attempt's uncommitted changes. Inspect them with  git -C "${L}" status --porcelain  and  git -C "${L}" diff ; continue from them or restore single files with  git -C "${L}" checkout -- <file> . Fix every listed problem.`
  const note = A.notes && A.notes[t.task_id] ? `\n\nNOTE FROM THE MAIN LOOP (relaunch): ${A.notes[t.task_id]}` : ''
  const done = `\n\nYour base already contains these tasks: ${ctx.done.length ? ctx.done.join(', ') : '(none)'}. Your prerequisites: ${t.prerequisites.length ? t.prerequisites.join(', ') : '(none)'}.`
  return `${CONTEXT}\n\nYOUR TASK: ${t.task_id} — ${t.title} (fix-plan phase ${t.phase}).\nTASK RECORD: ${JSON.stringify(t)}${done}${note}${rulingNote(t, ctx.ruling)}\n\n${laneFacts(n)}\n\n${prepare}\n\n${READ_FIRST(n).replace('<task id>', t.task_id)}\n\n${overrides(n).replace(/<task>/g, t.task_id)}\n\n${EXEC_RULES}`
}

function reviewPrompt(t, n, base, impl, ruling) {
  const L = lanePath(n)
  const rulingBlock = String(ruling || '').trim()
    ? `\nRECORDED RULINGS for this task (the user's answers; they override the generic rules below, rule 4 included: a baseline row a ruling orders added, labelled with its ruled date, is NOT a problem):\n${String(ruling).trim()}\n`
    : ''
  return `${CONTEXT}\n\nYou are the REVIEWER for task ${t.task_id} — ${t.title}, implemented in lane ${n}: ${L}. The lane's base is ${base}; everything uncommitted there is this task's work.\nTASK RECORD: ${JSON.stringify(t)}\nThe implementer reported:\n${JSON.stringify(impl, null, 2)}\n${rulingBlock}
Read the brief ${L}/${TASKS_DIR}/${t.task_id}.md, the "## Flags" section of ${L}/${PLAN}, and the section(s) of ${L}/${DESIGN} the brief names. Then inspect the work:  git -C "${L}" status --porcelain  and  git -C "${L}" diff  plus every untracked file in the implementer's file list. Use paths under ${L}; never read or touch ${MAIN}.
Check, and list every violation as a concrete problem with file:line:
1. Scope: every changed function is named by the record's touches ("+" = added lines only) or justified in touched_outside_record as small and necessary. A reformatted, reordered or "improved" region outside the fix, a whitespace-only hunk, a temporary file, a changed specs/profundum-*/evidence/ file, a hand-edited .vstpreset, a touched version.json are problems.
2. Shared code first: the fix lives where the design puts it. Plugin-local logic that duplicates a shared component (an own smoother, event splitter, parameter-queue reader, tempo conversion, sub-block loop next to the shared one) is a problem. An adoption task that leaves the replaced private code in place is a problem (grep for it). A shared-file change the record does not name is a problem; one it names must list every consumer in notes and the gate must have run their executables.
3. Red first: the test(s) the brief names exist with the named TEST_CASE and tags, and red_evidence is a credible failing assertion on unchanged code. For a refuted finding: a passing line and NO production change for it.
4. Nothing relaxed: no bar, tolerance, block-size list, rate list or scenario loosened or dropped; no baseline row ADDED (git diff of plugins/*/tests/block_rate_baseline.txt shows only deletions, and each deleted row is one the task fixes), except an EXPOSED RATE ROW as the implementer's lane rules define it (a "rate" row, its scenario or preset already has a listed rate row in that file, labelled "# BR-nnn ruled 2026-12-02"; check both); an unlisted exposed rate row in a plugin gate is not a problem either; no weakened, deleted or changed assertion (a test edit that keeps every assertion's meaning is allowed when touched_outside_record lists it, user ruling 2026-12-03), no hidden tag, no shrunk workload; nothing removed the brief does not name.
5. Plan conformance: the fix matches the brief, the design and any recorded ruling; deviations are justified.
6. Flag obligations: flag_obligations covers every flag with result lines; REFERENCE-SOUND has a real compare output in reference_sound and every "other" row is in ruling_needed, or a "skipped:" line whose reason you verify (the call-site grep shows no plugin process path reaches the change, or the named test really asserts the 44.1 kHz output unchanged; a skip in a phase 3 adoption task is a problem); CROSS-PLUGIN consumers gated; STATE-COMPAT, THREADING, MACOS, UI, PRESET-IMPACT obligations as the plan defines them.
7. Real-time safety on audio-thread paths (no allocation, lock, exception or I/O added; capacities reserved in prepare), layer rules for dsp/ headers, macOS fast-math rules, std::llround for musical time.
8. Evidence: gate_line ends GATE GREEN; pluginval exit 0 for every plugin whose sources changed; clang-tidy 0 warnings when required; findings_outcome has a line per finding.
9. Callers (quick check, no Serena): for every function whose behaviour or signature changed, a files-only grep (grep -rlw <name>) compared with callers_checked. An unaccounted caller whose contract breaks is a problem.
${BATCH ? `BATCH-CONSUMERS MODE: the lane built and gated only the shared code's own test executables; consumer builds and gates, pluginval, reference fingerprints and baseline deletions belong to the batch verifier at the end of the run. Do not report their absence as a problem (rule 2's consumer gate, rule 6's REFERENCE-SOUND / CROSS-PLUGIN / BASELINE, rule 8's pluginval), except for a task that touches a plugin's own plugins/<p>/src, which still gates that plugin and runs its pluginval. A baseline row deleted in the lane IS a problem in this mode.\n` : ''}Do NOT edit any file and do NOT re-run builds or gates. You may run git and grep/read commands.
If and only if there are no problems, COMMIT THE TASK IN THE LANE, one command at a time: (1)  git -C "${L}" add -- <file> <file> ...  (exactly this task's files; never git add -A or git add .). (2) Write the commit message with the Write tool to ${LOG_ROOT}/${t.task_id}/commit-msg.txt : first line "fix(<plugin or shared area>): block-rate audit ${t.task_id}, <the title, shortened to fit 72 characters>", a blank line, one line per finding with what was fixed or refuted, the baseline rows removed, then a blank line and "Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>". (3)  git -C "${L}" commit -F ${LOG_ROOT}/${t.task_id}/commit-msg.txt . If a hook BLOCKS the commit, do not work around it: report ok=false with the hook's output. (4)  git -C "${L}" branch -f block-rate-fix/${t.task_id} HEAD . (5)  git -C "${L}" rev-parse HEAD  -> commit. Never amend, never push.
Report ok=true with the commit sha and its file list, or ok=false, commit "", and the problems.`
}

function feedbackOf(impl, review) {
  const parts = []
  if (impl) parts.push(`IMPLEMENTER REPORT:\n${JSON.stringify(impl, null, 2)}`)
  else parts.push('IMPLEMENTER: returned nothing (agent died or was skipped).')
  if (review) parts.push(`REVIEWER PROBLEMS:\n- ${(review.problems || []).join('\n- ') || '(none)'}`)
  return parts.join('\n\n')
}

// ---------------------------------------------------------------------------
// Preflight
// ---------------------------------------------------------------------------
const phaseNum = Number(A.phase)
const wantTasks = Array.isArray(A.tasks) && A.tasks.length ? A.tasks.map(String) : null
if (!wantTasks && !(phaseNum >= 1)) throw new Error('args.phase must be a phase number (or pass args.tasks). Example: {"phase": 1}')
const selector = wantTasks ? `--tasks ${wantTasks.join(',')}` : `--phase ${phaseNum}`

phase('Preflight')
const pf = await agent(`Read-only check in ${MAIN} (the main checkout of the Krate Audio monorepo). Run each command separately and report exactly what it shows; edit nothing.
1. TASK RECORDS:  cd "${MAIN}" && node tools/audit-fix-tasks.js ${TASKS_DIR} --complete ${selector} > ${LOG_ROOT}/preflight-tasks.json  , then  echo $?  for its exit code. It validates every brief and checks that the audit ran to its end, and writes one line of JSON, {"tasks":[...]}. The file is larger than a shell command can return (a phase's records run past 50 KB): read it with the Read tool (F:\\tmp\\block-rate-fix\\preflight-tasks.json), never with cat. Do not drop --complete and do not repair anything. Exit code 0: copy every task record into tasks, field for field, changing nothing; the list is never empty for a phase. Any other exit code: tool_ok=false, tasks=[], its stderr lines verbatim in tool_output; then skip steps 3 and 4.
2. CLEAN CHECKOUT:  git -C "${MAIN}" status --porcelain --untracked-files=no  . No output = clean. Otherwise list the lines in dirty. Also  git -C "${MAIN}" rev-parse HEAD  -> head.
3. ALREADY COMMITTED: list the implementing commits once:  git -C "${MAIN}" log --format="%h %s" -i --grep "block-rate" origin/main..HEAD  . Only a subject starting "fix(", "feat(" or "test(" with a scope other than "workflows" counts, and so does a commit of ANY type (docs included) whose message has a "Block-rate-tasks:" trailer line: a report-only task is committed by the docs commit that records its measurement, and only that trailer counts in such a commit (run 12: T5.76 was held as uncommitted because its trailer sat on a docs commit). Otherwise a docs, chore or ci commit that names a task (recording a ruling, editing a brief) never does, nor does a workflow commit that quotes task timings. Read each counting commit's whole message ( git -C "${MAIN}" log -1 --format=%B <sha> ). A task id is committed when that message names it in one of these four places, and nowhere else (a "Not in this commit:" or "held" list never counts): (1) the SUBJECT, literally (T1.3 is not T1.31) or inside a range of one phase such as "T2.3-T2.10" (every id of that phase from 3 to 10); (2) a "Block-rate-tasks:" trailer line; (3) a body line starting "- <id>:"; (4) the first body paragraph's sentence "Block-rate audit fix plan, phase N...: <ids>." (the ids after its colon, up to the first period). Check every task id in the records AND every id on their prerequisites lines; list the committed ones in committed.
4. RULINGS: in ${MAIN}/${PLAN} find the table under the line "Tasks that stop for the user's ruling" (grep for that phrase and read the table). Columns: Task | When | Question | Default this plan assumes | Ruling; a row can name several tasks. For every task record whose "ruling" is not "none", report whether a user ruling is RECORDED: the Ruling cell is non-empty and is not "ask", "-", "None" or similar. The "Default" column is NOT a ruling. Also accept a line starting "**Ruling" in the task's own brief (first 40 lines). Give the ruling text verbatim.`, {
  label: 'preflight',
  phase: 'Preflight',
  schema: PREFLIGHT_SCHEMA,
  model: 'sonnet',
  agentType: 'general-purpose',
})
const stopEarly = (reason, extra = {}) => ({ phase: A.phase ?? null, stopped_at: 'preflight', reason, nothing_changed: true, ...extra })
if (!pf) return stopEarly('the preflight agent returned nothing')
if (!pf.tool_ok) return stopEarly(`the block-rate audit is not finished or its task briefs do not validate (node tools/audit-fix-tasks.js ${TASKS_DIR} --complete lists why)`, { tool_output: pf.tool_output })
if (!pf.clean) return stopEarly('the main checkout has uncommitted changes to tracked files: commit them first', { dirty: pf.dirty })
if (!/^[0-9a-f]{40}$/.test(String(pf.head).trim())) return stopEarly(`the preflight did not return a commit sha for HEAD: ${pf.head}`)
if (!pf.tasks.length) return stopEarly('the preflight returned no task records although the loader exited 0: it did not read the records file')

const ID_RE = /^T(\d+)\.(\d+)$/
const badRecords = pf.tasks.filter(t => !ID_RE.test(t.task_id) || !Array.isArray(t.touches) || !Array.isArray(t.creates) || !Array.isArray(t.prerequisites)).map(t => String(t.task_id))
if (badRecords.length) return stopEarly(`malformed task records came back from the preflight: ${badRecords.join(', ')}`)
if (wantTasks) {
  const missing = wantTasks.filter(id => !pf.tasks.some(t => t.task_id === id))
  if (missing.length) return stopEarly(`unknown task ids: ${missing.join(', ')}`)
} else if (pf.tasks.some(t => t.phase !== phaseNum)) {
  return stopEarly(`the preflight returned tasks outside phase ${phaseNum}`)
}
const idOrder = (a, b) => { const x = ID_RE.exec(a.task_id), y = ID_RE.exec(b.task_id); return x[1] - y[1] || x[2] - y[2] }
let list = [...pf.tasks].sort(idOrder)
const committed = new Set((pf.committed || []).map(String))
const alreadyDone = list.filter(t => committed.has(t.task_id)).map(t => t.task_id)
if (alreadyDone.length) log(`Already committed, skipped: ${alreadyDone.join(', ')}`)
list = list.filter(t => !committed.has(t.task_id))
if (A.start_at) {
  const i = list.findIndex(t => t.task_id === String(A.start_at))
  if (i < 0) return stopEarly(`start_at ${A.start_at} is not in the selected list`)
  if (i > 0) log(`start_at ${A.start_at}: skipping ${list.slice(0, i).map(t => t.task_id).join(', ')}`)
  list = list.slice(i)
}
const skip = Array.isArray(A.skip) ? A.skip.map(String) : []
if (skip.length) {
  log(`Skipping by request: ${skip.join(', ')}`)
  list = list.filter(t => !skip.includes(t.task_id))
}
if (!list.length) return stopEarly('nothing to do: every selected task is already committed or skipped', { already_committed: alreadyDone })
const rulingOf = new Map((pf.rulings || []).filter(r => r.recorded && String(r.ruling).trim()).map(r => [r.task, String(r.ruling).trim()]))

// ---------------------------------------------------------------------------
// Scheduling: two tasks collide when they create the same file or edit the same (file, symbol); "*" is the whole
// file, "+" never collides. Colliding tasks run in task-id order.
// ---------------------------------------------------------------------------
const collide = (a, b) => {
  if (a.creates.some(f => b.creates.includes(f))) return true
  return a.touches.some(x => b.touches.some(y => y.file === x.file && (x.symbols.includes('*') || y.symbols.includes('*') || x.symbols.some(s => s !== '+' && y.symbols.includes(s)))))
}
const state = new Map(list.map(t => [t.task_id, 'pending']))
const held = new Map()
const results = new Map()
const redo = new Map()
const redone = new Set()
const done = () => [...committed, ...list.filter(t => state.get(t.task_id) === 'accepted').map(t => t.task_id)]
const isDone = id => committed.has(id) || state.get(id) === 'accepted'
const inList = id => state.has(id)

for (const t of list) {
  if (t.ruling === 'before' && !rulingOf.has(t.task_id)) {
    state.set(t.task_id, 'blocked')
    results.set(t.task_id, { id: t.task_id, outcome: 'blocked', blocker_kind: 'needs_user', blocker: `no ruling recorded: ${t.ruling_question}`, attempts: [] })
    log(`${t.task_id}: needs a ruling before it starts and none is recorded: ${t.ruling_question}`)
  }
}

function settleHeld() {
  let changed = true
  while (changed) {
    changed = false
    for (const t of list) {
      if (state.get(t.task_id) !== 'pending') continue
      const stuck = s => s && s !== 'pending' && s !== 'accepted' && s !== 'running'
      const by = t.prerequisites.find(p => (inList(p) ? stuck(state.get(p)) : !committed.has(p)))
        || (list.slice(0, list.indexOf(t)).find(u => stuck(state.get(u.task_id)) && collide(t, u)) || {}).task_id
      if (by) {
        state.set(t.task_id, 'held')
        held.set(t.task_id, by)
        changed = true
      }
    }
  }
}

// The next task a free lane may start: prerequisites merged, no collision with a running task or with an earlier task
// still waiting, and an exclusive task only on an otherwise idle machine. A finished task counts as running until it is
// merged (its changes are not in the base yet).
// An earlier colliding task u only goes first when it can: if u needs t (directly or through its prerequisites), u
// waiting for t while t waits for u is a deadlock that left whole lanes idle and split runs in two (runs 7 and 8:
// T5.5 / T5.62 / T5.27 chains), so then t goes first.
const byId = new Map(list.map(t => [t.task_id, t]))
function needs(u, t, seen = new Set()) {
  for (const p of u.prerequisites) {
    if (p === t.task_id) return true
    const q = byId.get(p)
    if (q && !seen.has(p)) {
      seen.add(p)
      if (needs(q, t, seen)) return true
    }
  }
  return false
}
const running = new Set()
function pickNext() {
  settleHeld()
  const busy = list.filter(u => running.has(u.task_id))
  if (busy.some(u => u.exclusive)) return null
  for (const t of list) {
    if (state.get(t.task_id) !== 'pending') continue
    if (!t.prerequisites.every(isDone)) continue
    if (list.slice(0, list.indexOf(t)).some(u => state.get(u.task_id) === 'pending' && collide(t, u) && !needs(u, t))) continue
    if (t.exclusive && busy.length) continue
    if (busy.every(u => !collide(t, u))) return t
  }
  return null
}
// Lanes sleep on this until a task finishes, merges or changes state.
let wakers = []
const wake = () => { const w = wakers; wakers = []; w.forEach(f => f()) }
const changed = () => new Promise(res => wakers.push(res))

// ---------------------------------------------------------------------------
// Lanes: long-lived worktrees, each with its own build tree.
// ---------------------------------------------------------------------------
phase('Lanes')
log(`block-rate-fix: ${list.length} task(s), ${LANES} lane(s): ${list.map(t => `${t.task_id}(${t.model}${t.exclusive ? ', alone' : ''})`).join(' ')}`)
let base = String(pf.head).trim()
const laneSetup = await parallel(
  Array.from({ length: Math.min(LANES, list.length) }, (_, i) => i + 1).map(n => () =>
    agent(`You prepare lane ${n}: a git worktree of ${MAIN} at ${lanePath(n)} in which coding agents fix one task at a time, with its own build tree. Other agents prepare the other lanes at the same time. Capture every long command to a log under ${LOG_ROOT}/lanes/lane${n}/ (create it) and read the log; FOREGROUND only (Bash timeout 600000); never run_in_background, sleep or polling. One git operation per command. Never touch a file under ${MAIN} except through git worktree.
1. WORKTREE. If  git -C "${MAIN}" worktree list  does not list ${lanePath(n)}:  git -C "${MAIN}" worktree add --detach "${lanePath(n)}" ${base}  (create ${LANE_ROOT} first). If it is listed:  git -C "${lanePath(n)}" status --porcelain ; leftovers are discarded with  git -C "${lanePath(n)}" reset --hard  then  git -C "${lanePath(n)}" clean -fd  (build/ survives; this is the only place a reset is allowed), then  git -C "${lanePath(n)}" checkout --detach ${base} .
2. SUBMODULES:  git -C "${lanePath(n)}" submodule update --init --recursive .
3. CONFIGURE, only when ${lanePath(n)}/${BUILD_DIR}/CMakeCache.txt is missing or does not hold both VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF and VSTWORK_INSTALL_PRESETS:BOOL=OFF:  cd "${lanePath(n)}" && ${CMAKE} --preset windows-x64-release -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF  (if the configure fails on git, add -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"). Both must be OFF: a lane build must never write the system VST3 or preset folders.
4. COMPILE DATABASE for clang-tidy, only when ${lanePath(n)}/build/windows-ninja/compile_commands.json is missing: configure the ninja preset in the lane as .claude/skills/clang-tidy-setup/SKILL.md describes (${CMAKE} --list-presets shows the name), with the same two options OFF.
Do NOT build targets here: each task builds what it needs (the first build in a lane is cold).
Report ready=true only when all four are in place; otherwise the failing command and its last output lines in problem.`, {
      label: `lane${n}:setup`,
      phase: 'Lanes',
      schema: LANE_SCHEMA,
      model: 'sonnet',
      agentType: 'build-test-runner',
    }),
  ),
)
const lanes = laneSetup.map((r, i) => ({ n: i + 1, ready: !!(r && r.ready) })).filter(l => l.ready).map(l => l.n)
const laneProblems = laneSetup.map((r, i) => (r && r.ready ? null : `lane ${i + 1}: ${r ? r.problem : 'the setup agent returned nothing'}`)).filter(Boolean)
if (laneProblems.length) log(`Lane setup problems: ${laneProblems.join(' | ')}`)
if (!lanes.length) return stopEarly('no lane could be prepared', { lane_problems: laneProblems, nothing_changed: false })

// Batch-consumers mode: render every plugin's "before" fingerprint once at the batch base, in lane 1 (its build tree
// then holds every plugin's tests at the base, so the batch verifier's later build there is incremental).
// A relaunch after a stopped batch run passes batch_base (the stopped run's base, fingerprints cached there) and
// batch_prior (the tasks it merged, now committed), so one batch verifier still covers the whole batch.
const batchBase = BATCH && A.batch_base ? String(A.batch_base) : base
const batchPrior = BATCH && Array.isArray(A.batch_prior) ? A.batch_prior.map(String) : []
let preBatch = null
if (BATCH && A.batch_base) {
  preBatch = { ok: true, plugins: [], problems: `fingerprints cached at ${LOG_ROOT}/fingerprints/${batchBase}/ by the stopped run` }
  log(`Batch base ${batchBase.slice(0, 9)} (cached fingerprints); committed earlier in this batch: ${batchPrior.join(', ') || 'none'}`)
} else if (BATCH) {
  const n = lanes[0]
  const L = lanePath(n)
  preBatch = await agent(`${CONTEXT}\n\nBATCH-CONSUMERS MODE, BEFORE ANY TASK STARTS. Render the reference fingerprint of every plugin at the batch base ${batchBase}, once; the batch verifier compares against these at the end of the run.\n\n${laneFacts(n)}\n\nSTEPS (one command at a time):
1. Confirm the lane is clean and at the base:  git -C "${L}" rev-parse HEAD  must print ${batchBase} and  git -C "${L}" status --porcelain  must print nothing. Otherwise return ok=false with what you saw; change nothing.
2. Cache directory ${LOG_ROOT}/fingerprints/${batchBase}/ (mkdir -p). The plugins: every directory under ${L}/plugins/ except shared. A plugin whose <plugin>-fingerprint.csv is already in the cache is done. REUSE before rendering: for each other directory <old> under ${LOG_ROOT}/fingerprints/ (newest first),  git -C "${L}" diff --name-only <old> ${batchBase}  ; when no listed path starts with dsp/, plugins/, tests/, extern/ or cmake/ and none is a CMakeLists.txt or CMakePresets.json (docs, specs, tools and .claude changes cannot change a render), copy each of its <plugin>-fingerprint.csv files that the cache lacks (to .tmp, then mv), and say "reused from <old>" in problems. Skip the build in step 3 when nothing is left to render.
3. Build the test targets of the remaining plugins in ONE capped command (${TARGETS}):  cd "${L}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target <targets> -- -m:4 /nr:false > ${LOG_ROOT}/prebatch-build.log 2>&1 , foreground, Bash timeout 600000; if it runs out of time, run the same command again (it continues). Zero errors.
4. For each remaining plugin: run its hidden reference-fingerprint case by name (grep the plugin's tests/unit/block_rate_test.cpp for "ReferenceFingerprint" to get the name; Iterum's lives in plugin_tests) with BLOCK_RATE_FINGERPRINT_DIR=${LOG_ROOT}/prebatch-render , then copy the CSV to ${LOG_ROOT}/fingerprints/${batchBase}/<plugin>-fingerprint.csv.tmp and mv it onto ${LOG_ROOT}/fingerprints/${batchBase}/<plugin>-fingerprint.csv .
Edit nothing in the lane. No timing cases, no gate.
Return ok, plugins (rendered or found cached) and problems.`, {
    label: 'prebatch:fingerprints',
    phase: 'Lanes',
    schema: { type: 'object', properties: { ok: { type: 'boolean' }, plugins: { type: 'array', items: { type: 'string' } }, problems: { type: 'string' } }, required: ['ok', 'plugins', 'problems'] },
    model: 'sonnet',
    agentType: 'general-purpose',
  })
  if (!preBatch || !preBatch.ok) log(`Pre-batch fingerprints incomplete: ${preBatch ? preBatch.problems : 'no result'}; the batch verifier compares only the plugins that have one`)
}

// ---------------------------------------------------------------------------
// One task in one lane: attempts 1 and 2 on the record's model, attempt 3 on Fable.
// ---------------------------------------------------------------------------
async function runTask(t, n, taskBase) {
  const plan = [
    { model: t.model, phaseName: 'Implement' },
    { model: t.model, phaseName: 'Implement' },
    { model: 'fable', phaseName: 'Escalate' },
  ]
  const attempts = []
  const ctx = { done: done(), ruling: rulingOf.get(t.task_id) || '', redo: redo.get(t.task_id) || null }
  let feedback = null
  let waits = 0
  for (let i = 0; i < plan.length; i++) {
    const a = i + 1
    let ruledNow = false
    let impl = await agent(implPrompt(t, n, taskBase, a, feedback, i === 0 ? ctx : { ...ctx, redo: null }), {
      label: `impl:${t.task_id}:lane${n}:a${a}:${plan[i].model}`,
      phase: plan[i].phaseName,
      schema: IMPL_SCHEMA,
      model: plan[i].model,
      agentType: 'general-purpose',
    })
    // IN-RUN RULING (user, 2026-12-08): a stop that asks the user waits in its lane for the answer instead of ending the
    // task; the continuation keeps the lane's work and re-runs only what the ruling changes. A full relaunch in the
    // next run cost a lane, a base and every finished measurement (run 8: four tasks).
    while (impl && askable(impl) && waits < MAX_RULING_WAITS) {
      waits++
      const file = rulingFile(t.task_id, waits)
      log(`${t.task_id}: NEEDS RULING in lane ${n}; waiting up to ${RULING_WAIT_MIN} min for ${file}`)
      const w = await agent(waiterPrompt(file), { label: `wait-ruling:${t.task_id}:r${waits}`, phase: 'Ruling', schema: WAIT_SCHEMA, model: 'haiku', effort: 'low', agentType: 'general-purpose' })
      if (!w || !w.answered || !String(w.ruling || '').trim()) {
        log(`${t.task_id}: no ruling within ${RULING_WAIT_MIN} min; held for the next run`)
        break
      }
      attempts.push({ attempt: a, model: plan[i].model, impl, review: null, ruling: String(w.ruling).trim() })
      // Kept in ctx: a later attempt and every review must see it (run 10: T5.51's reviewer refused the row the
      // ruling ordered, and the retry would have run without the ruling).
      ctx.ruling = [ctx.ruling, `IN-RUN RULING ${waits} (user, answered during this run): ${String(w.ruling).trim()}`].filter(Boolean).join('\n\n')
      ruledNow = true
      impl = await agent(implPrompt(t, n, taskBase, a, feedbackOf(impl, null), { ...ctx, redo: null, continuation: true }), {
        label: `impl:${t.task_id}:lane${n}:a${a}r${waits}:${plan[i].model}`,
        phase: plan[i].phaseName,
        schema: IMPL_SCHEMA,
        model: plan[i].model,
        agentType: 'general-purpose',
      })
    }
    let review = null
    if (impl && (impl.status === 'done' || impl.status === 'refuted')) {
      review = await agent(reviewPrompt(t, n, taskBase, impl, ctx.ruling), {
        label: `review:${t.task_id}:lane${n}:a${a}`,
        phase: 'Review',
        schema: REVIEW_SCHEMA,
        model: 'sonnet',
        agentType: 'general-purpose',
      })
    }
    attempts.push({ attempt: a, model: plan[i].model, impl, review })
    if (review && review.ok && /^[0-9a-f]{40}$/.test(String(review.commit).trim())) {
      const ruling = String(impl.ruling_needed || '').trim()
      log(`${t.task_id}: ${impl.status} on attempt ${a} (${plan[i].model}) in lane ${n}; commit ${String(review.commit).slice(0, 9)}${ruling ? '; WAITS FOR A RULING, not merged' : ''}`)
      return { id: t.task_id, outcome: ruling ? 'parked' : impl.status, lane: n, commit: String(review.commit).trim(), model: plan[i].model, attempts }
    }
    // A reviewed refuted lead with nothing to commit (its test went to another task by ruling) is report-only: its lane
    // is its base. Run 23: T9.20 retried twice because the reviewer had no commit to name.
    if (impl && impl.status === 'refuted' && review && review.ok && !/^[0-9a-f]{40}$/.test(String(review.commit).trim())) {
      log(`${t.task_id}: refuted on attempt ${a} (${plan[i].model}) in lane ${n}; nothing to commit, accepted as report-only`)
      return { id: t.task_id, outcome: 'refuted', lane: n, commit: taskBase, model: plan[i].model, attempts }
    }
    // A blocked stop right after an in-run ruling ends the task: the ruling decided it, a retry only repeats it.
    // Run 23: T9.17, held by ruling as "deferred_phase10", ran twice more.
    if (impl && ruledNow && impl.status === 'blocked') {
      log(`${t.task_id}: blocked after its in-run ruling on attempt ${a} (${impl.blocker_kind}): ${impl.blocker}`)
      return { id: t.task_id, outcome: 'blocked', blocker_kind: impl.blocker_kind, blocker: impl.blocker, lane: n, model: plan[i].model, attempts }
    }
    // An attempt that asks the user a question stops here, whatever its status: a retry cannot answer it (it only
    // re-measures, at full cost; T5.9 reported "failed" with a ruling question and ran twice, 2026-12-06).
    if (impl && (impl.status === 'blocked' || impl.status === 'failed') && (['needs_user', 'prerequisite', 'scope', 'environment'].includes(impl.blocker_kind) || String(impl.ruling_needed || '').trim())) {
      log(`${t.task_id}: blocked (${impl.blocker_kind}) on attempt ${a}: ${impl.blocker}`)
      return { id: t.task_id, outcome: 'blocked', blocker_kind: impl.blocker_kind, blocker: impl.blocker, lane: n, model: plan[i].model, attempts }
    }
    feedback = feedbackOf(impl, review)
    log(`${t.task_id}: attempt ${a} (${plan[i].model}) not accepted: ${impl ? impl.status : 'no result'}${review ? `, reviewer: ${(review.problems || []).length} problem(s)` : ''}`)
  }
  return { id: t.task_id, outcome: 'failed', lane: n, model: 'fable', attempts }
}

// ---------------------------------------------------------------------------
// Main loop: every lane takes its next task as soon as it is free (no wave barrier); each finished task is merged on
// its own, one merge at a time. Measured on phase 2 (2026-12-02): with waves, a lane idled ~20 min per wave waiting
// for its partner.
// ---------------------------------------------------------------------------
const last = r => r.attempts[r.attempts.length - 1] || {}
const merges = []
let stopped = null
let mergeLock = Promise.resolve()
const serially = fn => { const p = mergeLock.then(fn); mergeLock = p.then(() => {}, () => {}); return p }

async function mergeTask(t, res, startedAfter) {
  if (stopped) {
    state.set(t.task_id, 'unmerged')
    log(`${t.task_id}: finished after the run stopped; left unmerged on its lane branch`)
    return
  }
  const since = merges.slice(startedAfter).filter(m => m.integrated)
  const before = base
  // A report-only task (attribution, measurement) is accepted with nothing to merge: its reviewed lane commit IS its
  // base. Run 11: T5.76 went to the integrator, came back "integrated: []" and was queued again, then failed, which
  // blocked every task waiting on it.
  if (String(res.commit || '').trim() && String(res.commit).trim() === String(res.base || '').trim()) {
    merges.push({ task: t.task_id, commit: res.commit, lane: res.lane, task_base: res.base, base_before: before, merged_since_base: [], integrated: false, report_only: true })
    state.set(t.task_id, 'accepted')
    redo.delete(t.task_id)
    log(`${t.task_id}: accepted as report-only (its lane commit is its base, nothing to merge)`)
    return
  }
  const cpu = t.flags.includes('CPU')
  const M = `${LOG_ROOT}/merge-${t.task_id}`
  const sinceText = since.length
    ? `Since that base, these tasks were merged into the main checkout (they are NOT in this task's lane result):\n${since.map(m => `- ${m.task}: lane commit ${m.commit}`).join('\n')}`
    : `Nothing was merged since that base: the main checkout's staged state IS that base, so the overlap is empty by construction.`
  const integ = await agent(`${CONTEXT}\n\nYou are the INTEGRATOR for task ${t.task_id}. You work in the MAIN checkout ${MAIN} and nowhere else. It holds, STAGED, every task accepted so far; you add this one task and leave everything staged. Other lanes keep working while you merge: if you build, use -m:2, and gate with --share 3. Never commit, push or amend; never touch a lane's files. One git operation per command; long commands in the FOREGROUND (Bash timeout 600000; a long build may need the same command again) with output under ${M}/ (create it), then read the log.

THE TASK: ${t.task_id} — ${t.title}
  commit ${res.commit} (lane ${res.lane}), reviewed, committed and gated GREEN in its lane on base ${res.base}; touches: ${JSON.stringify(t.touches)}; creates: ${JSON.stringify(t.creates)}; edited outside the record: ${last(res).impl ? last(res).impl.touched_outside_record : 'unknown'}; flags: ${t.flags.join(', ') || 'none'}; brief: ${TASKS_DIR}/${t.task_id}.md
${sinceText}

PROCEDURE:
1. Restore point: ${before} (the main checkout's state before this task).
2. Apply the task without committing:  git -C "${MAIN}" cherry-pick -n ${res.commit} .
3. CONFLICTS. specs/_architecture_/symbols.json, repo-map.json and specs/INDEX.md: take either side and git add (regenerated in step 5). Baseline files (plugins/*/tests/block_rate_baseline.txt): keep every deletion of both sides. Lines ADDED by both sides at one place: keep both. A real overlap inside a function: read both briefs' "2. Fix" and "Scope" sections and both diffs and merge so BOTH fixes hold; if you cannot be certain, back this task out (step 7) and reject it with the exact file:line. Stage every resolved file.
4. Nothing unmerged ( git status --porcelain  has no "UU" / "AA") and everything staged.
5. Regenerate and stage:  cd "${MAIN}" && node tools/gen-repo-map.js ,  node tools/gen-symbols.js ,  node tools/gen-specs-index.js , then git add the files that changed.
6. RE-TEST ONLY THE OVERLAP, NEVER WHAT THE LANE ALREADY PROVED. The lane result (base ${res.base} plus this commit, same build flags) is final, and so is every task already merged. The OVERLAP is: (a) a file this task changed that a task merged since its base also changed, (b) a file a conflict resolution in step 3 changed, (c) a shared header (dsp/include, plugins/shared/src, tests/test_helpers) that this task or one of those tasks changed and that a file changed by the other side #includes ( git -C "${MAIN}" show --name-only --format= <commit>  per task; node tools/header-consumers.js for (c)). EMPTY overlap: no build, no gate, no pluginval; write "skipped: no overlap, lane GREEN on ${res.base}" in gate_line and pluginval, and main_ok=true. NON-EMPTY overlap: ${HOST_CHECK} if ${MAIN}/${BUILD_DIR}/CMakeCache.txt is missing (build trees are wiped when the drive is full), configure it first:  cd "${MAIN}" && ${CMAKE} --preset windows-x64-release  (add -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe" if it fails on git). Then build only the test targets (${TARGETS}) whose TUs reach the overlap files, plus a bundle only when an overlap file is plugin source:  cd "${MAIN}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target <targets> -- -m:2 /nr:false  — zero errors and zero warnings (a failed post-build copy into a system folder is not an error). Then  cd "${MAIN}" && node tools/run-gate.js --share 3 --base ${before} --filter ${GATE_FILTER} --out ${M}/gate <those test executables>  (--base ${before}: this task's changes only, never HEAD) and quote its last line in gate_line. pluginval only for a plugin whose overlap files are its sources (unless deferred by the host check):  ${MAIN}/tools/pluginval.exe --strictness-level 5 --validate "${MAIN}/${BUILD_DIR}/VST3/Release/<Name>.vst3"  (exit code is the verdict).
6b. CPU LANE: never run timing cases here. ${cpu ? `${t.task_id} is CPU-flagged: it is timed ONCE after the whole run, on an idle machine the user picks (the run returns the command in cpu_lane_pending): timing on a busy machine measures load. Write "deferred to the end of the run" in cpu_lane.` : 'Not CPU-flagged: write "not required" in cpu_lane.'}
7. A RED MERGED RESULT (build error, red case, pluginval): read the red case's assertion against this diff and the diffs merged since its base. A wall-clock assertion green when run alone is load: say so. A small, certain interaction repair (both fixes right, a shared expected value or a merge slip): repair it in the main checkout, stage it, describe it in conflicts. Otherwise BACK THIS TASK OUT:  git -C "${MAIN}" read-tree -u --reset ${before} , and report it in rejected with the failing case and file:line. ${BATCH ? `BATCH-CONSUMERS MODE: a block-rate case red ONLY on stale baseline rows and on EXPOSED RATE ROWS is GREEN for this merge (the batch verifier deletes and adds those rows at the end of the run): quote the rows in conflicts, change no baseline file. ${EXPOSED_RATE} ` : ''}Never weaken a test, relax a bar, add a baseline row or delete a fix to get green; never leave the main checkout red: if it stays red with this task backed out, report main_ok=false and stop.
8. Finally:  git -C "${MAIN}" status --porcelain  shows only staged changes (and untracked files that were there before). Then  git -C "${MAIN}" stash create  -> snapshot (if it prints nothing, git rev-parse HEAD), and keep it reachable:  git -C "${MAIN}" update-ref refs/block-rate-fix/base <snapshot> .
9. SEED THE FINGERPRINT CACHE (the snapshot is the next task's base). For each ${LOG_ROOT}/${t.task_id}/after-<plugin>.csv this task wrote: that file is exactly the snapshot's render of <plugin> when NO task merged since its base and no conflict repair changed a file that reaches <plugin> (reaches = a file under plugins/<plugin>/ outside tests/, or a file under dsp/include or plugins/shared/src that <plugin> includes: node tools/header-consumers.js). Test-only, tools/ and specs/ files reach nothing. When that holds:  mkdir -p ${LOG_ROOT}/fingerprints/<snapshot>  then copy the file to ${LOG_ROOT}/fingerprints/<snapshot>/<plugin>-fingerprint.csv.tmp and mv it onto ${LOG_ROOT}/fingerprints/<snapshot>/<plugin>-fingerprint.csv . When it does not hold, seed nothing for that plugin (the next task renders it). List what you seeded in conflicts as "seeded: <plugin>".
Report integrated (["${t.task_id}"] or []), rejected, snapshot, main_ok, the gate line, pluginval, cpu_lane and every conflict.`, {
    label: `integrate:${t.task_id}`,
    phase: 'Integrate',
    schema: INTEGRATE_SCHEMA,
    // Nothing merged since the task's base: a clean cherry-pick plus regeneration, mechanical work.
    model: since.length ? 'opus' : 'sonnet',
    agentType: 'general-purpose',
  })
  const rec = { task: t.task_id, commit: res.commit, lane: res.lane, task_base: res.base, base_before: before, merged_since_base: since.map(m => m.task), integrated: false }
  merges.push(rec)
  const okSha = integ && /^[0-9a-f]{40}$/.test(String(integ.snapshot).trim())
  if (!integ || !integ.main_ok || !okSha) {
    stopped = { task: t.task_id, reason: !integ ? 'the integrator returned nothing: inspect the main checkout before relaunching' : !integ.main_ok ? `the main checkout is not green after merging: ${integ.summary}` : `the integrator returned no usable snapshot sha: ${integ.snapshot}`, integrator: integ || null }
    state.set(t.task_id, 'failed')
    log(`STOPPED merging ${t.task_id}: ${stopped.reason}`)
    return
  }
  base = String(integ.snapshot).trim()
  rec.integration = { integrated: integ.integrated, rejected: integ.rejected, gate_line: integ.gate_line, pluginval: integ.pluginval, cpu_lane: integ.cpu_lane, conflicts: integ.conflicts, snapshot: base }
  const rej = (integ.rejected || []).find(x => x.task === t.task_id)
  if (!rej && (integ.integrated || []).includes(t.task_id)) {
    state.set(t.task_id, 'accepted')
    redo.delete(t.task_id)
    rec.integrated = true
  } else if (!redone.has(t.task_id)) {
    redone.add(t.task_id)
    redo.set(t.task_id, { commit: res.commit, reason: rej ? rej.reason : 'the integrator did not report this task as integrated' })
    state.set(t.task_id, 'pending')
    log(`${t.task_id}: backed out at merge, queued again on the new base: ${rej ? rej.reason : 'not reported as integrated'}`)
  } else {
    state.set(t.task_id, 'failed')
    results.set(t.task_id, { ...res, outcome: 'failed', merge_rejection: rej ? rej.reason : 'not integrated' })
    log(`${t.task_id}: backed out at merge a second time: failed`)
  }
}

async function laneLoop(n) {
  while (!stopped) {
    const t = pickNext()
    if (!t) {
      if (!running.size) return
      await changed()
      continue
    }
    state.set(t.task_id, 'running')
    running.add(t.task_id)
    const taskBase = base
    const startedAfter = merges.length
    log(`${t.task_id} -> lane ${n} (base ${taskBase.slice(0, 9)})`)
    try {
      const r = await runTask(t, n, taskBase)
      const res = r ? { ...r, base: taskBase } : { id: t.task_id, outcome: 'failed', lane: n, attempts: [], base: taskBase }
      results.set(t.task_id, res)
      if (res.outcome === 'done' || res.outcome === 'refuted') await serially(() => mergeTask(t, res, startedAfter))
      else state.set(t.task_id, res.outcome === 'parked' ? 'parked' : res.outcome === 'blocked' ? 'blocked' : 'failed')
    } catch (e) {
      state.set(t.task_id, 'failed')
      log(`${t.task_id}: lane ${n} threw: ${e && e.message ? e.message : e}`)
    } finally {
      running.delete(t.task_id)
      wake()
    }
  }
}

phase('Implement')
await parallel(lanes.map(n => () => laneLoop(n)))
settleHeld()

// ---------------------------------------------------------------------------
// Batch verifier (batch-consumers mode): every consumer built once, gated once, fingerprints and baselines once.
// ---------------------------------------------------------------------------
let batchVerify = null
const acceptedIds = () => list.filter(t => state.get(t.task_id) === 'accepted').map(t => t.task_id)
if (BATCH && !stopped && (acceptedIds().length || batchPrior.length)) {
  phase('Integrate')
  const n = lanes[0]
  const L = lanePath(n)
  const taskLines = acceptedIds().map(id => {
    const t = list.find(x => x.task_id === id)
    const r = results.get(id) || {}
    if (merges.some(m => m.task === id && m.report_only)) {
      return `- ${id} — ${t.title}\n  REPORT-ONLY: it changed no file and merged nothing; never back it out or show its commit. brief: ${TASKS_DIR}/${id}.md`
    }
    return `- ${id} — ${t.title}\n  lane commit ${r.commit}; touches: ${JSON.stringify(t.touches.map(x => x.file))}; flags: ${t.flags.join(', ')}; brief: ${TASKS_DIR}/${id}.md; its implementer's notes (plugins and baseline rows it expects to move): ${String((last(r).impl || {}).notes || '').slice(0, 1500)}`
  }).concat(batchPrior.map(id => {
    const t = (pf.tasks || []).find(x => x.task_id === id) || { title: '' }
    return `- ${id} — ${t.title}\n  COMMITTED EARLIER IN THIS BATCH (between ${batchBase.slice(0, 9)} and HEAD): gate and fingerprint it with the rest; it cannot be backed out here, so a red it alone causes goes in rejected with the evidence and ok=false; brief: ${TASKS_DIR}/${id}.md`
  })).join('\n')
  batchVerify = await agent(`${CONTEXT}\n\nYou are the BATCH VERIFIER of this run (batch-consumers mode). Every task below built and gated only its shared code's own tests in its lane; the integrator merged them, STAGED, into the main checkout ${MAIN}. You build every consumer ONCE, gate it ONCE, render the reference fingerprints and delete the stale baseline rows, for the whole batch. All lanes are idle: the machine is yours.\n\nTHE BATCH (base ${batchBase}, final merged state ${base}):\n${taskLines}\n\nWORKING PLACES: lane ${n} at ${L} is where you build and test (its build tree is warm: it holds every plugin's tests at the base). The main checkout ${MAIN} holds the staged truth: every change you make to the result (a deleted baseline row, a backed-out task) you make in BOTH, in the lane (uncommitted) to rebuild and re-test, and in the main checkout (edit + git -C "${MAIN}" add, or git -C "${MAIN}" apply --index) so it stays staged. Never commit, push or amend; one git operation per command; long commands in the FOREGROUND (Bash timeout 600000; repeat a build that runs out of time) with logs under ${LOG_ROOT}/batch/ (create it).

STEPS:
1. Lane:  git -C "${L}" reset --hard ,  git -C "${L}" clean -fd ,  git -C "${L}" checkout --detach ${base} ,  git -C "${L}" submodule update --init --recursive .
2. Reach:  cd "${L}" && node tools/affected-tests.js --base ${batchBase}  names the test TUs the batch reaches; their targets (${TARGETS}) plus the bundle of every plugin whose own plugins/<p>/src the batch changed. Build them in ONE command:  cd "${L}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target <targets> -- -m:4 /nr:false > ${LOG_ROOT}/batch/build.log 2>&1 . Zero errors and zero warnings.
3. Gate, once, full machine:  cd "${L}" && node tools/run-gate.js --base ${batchBase} --filter ${GATE_FILTER} --out ${LOG_ROOT}/batch/gate <every executable from step 2>  ; quote its last line.
4. Reds. (a) A block-rate case red ONLY with stale baseline rows (rows that now pass, "stale" in its message): delete exactly those rows from plugins/<p>/tests/block_rate_baseline.txt (lane and main, staged), re-run that case by name, list each in baseline_rows_removed. (c) ${EXPOSED_RATE} Attribute each such row to the batch task that reaches its plugin (by the tasks' notes, or by backing one candidate out once, as in (b), if two reach it), add it (lane and main, staged), list it in baseline_rows_added, and re-run the case by name. (b) Anything else red (an unlisted failing row that is not an exposed rate row, a failing assertion, a crash): a regression. Candidates are the batch tasks whose touched files reach that test (node tools/header-consumers.js). For one candidate at a time: save its diff  git -C "${MAIN}" show <lane commit> > ${LOG_ROOT}/batch/<task>.patch , back it out in the lane  git -C "${L}" apply -R ${LOG_ROOT}/batch/<task>.patch , rebuild that target and re-run the red case by name. Green = the culprit: back it out in the main checkout too ( git -C "${MAIN}" apply -R --index ${LOG_ROOT}/batch/<task>.patch ) and report it in rejected with the failing case; red = re-apply it in the lane ( git -C "${L}" apply ${LOG_ROOT}/batch/<task>.patch ) and try the next. After any back-out re-run step 3's gate on the executables involved. Never weaken a test, relax a bar or add a baseline row other than a 4(c) row.
5. [long]: for each plugin whose baseline rows changed in this batch or in step 4:  cd "${L}" && node tools/run-gate.js --base ${batchBase} --filter '[block-rate][long]~[performance]~[perf]~[benchmark]~[!benchmark]' --out ${LOG_ROOT}/batch/gate-long <its executable> . A stale row there: as 4(a); an exposed rate row: as 4(c); any other unlisted row: as 4(b). Quote the last lines in long_lines.
6. Fingerprints: for each plugin with a file in ${LOG_ROOT}/fingerprints/${batchBase}/ and whose tests the batch reached: run its reference-fingerprint case with BLOCK_RATE_FINGERPRINT_DIR=${LOG_ROOT}/batch/after , then  node tools/compare-block-rate-fingerprints.js ${LOG_ROOT}/fingerprints/${batchBase}/<plugin>-fingerprint.csv ${LOG_ROOT}/batch/after/<plugin>-fingerprint.csv . Mark each row "purpose" (a change a reaching task's brief names as its finding's purpose) or "other", naming the task(s). Every "other" row and every purpose row beyond 2 dB goes into other_rows (it waits for the user; it does not fail the batch).
7. pluginval only for a plugin whose own src the batch changed:  ${MAIN}/tools/pluginval.exe --strictness-level 5 --validate "${L}/${BUILD_DIR}/VST3/Release/<Name>.vst3"  (exit code is the verdict).
8. If step 4 changed anything in the main checkout:  cd "${MAIN}" && node tools/gen-repo-map.js ,  node tools/gen-symbols.js ,  node tools/gen-specs-index.js , then git add what changed. Finally  git -C "${MAIN}" status --porcelain  shows only staged changes.
ok = step 2's build clean and the gate GREEN after any back-out. Report ok, gate_line, long_lines, baseline_rows_removed, baseline_rows_added, fingerprint_table, other_rows, pluginval, rejected, summary.`, {
    label: 'batch:verify',
    phase: 'Integrate',
    schema: BATCH_SCHEMA,
    model: 'opus',
    agentType: 'general-purpose',
  })
  if (!batchVerify) {
    stopped = { wave: 'batch', reason: 'the batch verifier returned nothing: inspect the main checkout and the lane before committing' }
  } else {
    for (const r of batchVerify.rejected || []) {
      if (state.get(r.task) !== 'accepted') continue
      state.set(r.task, 'failed')
      results.set(r.task, { ...(results.get(r.task) || { attempts: [] }), outcome: 'failed', merge_rejection: `batch verifier: ${r.reason}` })
      log(`${r.task}: backed out by the batch verifier: ${r.reason}`)
    }
    if (!batchVerify.ok) stopped = { wave: 'batch', reason: `the batch verifier is not green: ${batchVerify.summary}` }
  }
}

// ---------------------------------------------------------------------------
// Report
// ---------------------------------------------------------------------------
const idsIn = s => list.filter(t => state.get(t.task_id) === s).map(t => t.task_id)
const detail = id => {
  const r = results.get(id) || { attempts: [] }
  const f = last(r)
  return {
    id,
    state: state.get(id),
    outcome: r.outcome || null,
    lane: r.lane || null,
    commit: r.commit || null,
    accepted_on: r.commit ? `attempt ${f.attempt} (${f.model})` : null,
    escalated_to_fable: r.attempts.some(a => a.model === 'fable'),
    redone_after_merge: redone.has(id),
    blocker_kind: r.blocker_kind || null,
    blocker: r.blocker || r.merge_rejection || null,
    ruling_needed: f.impl ? (f.impl.ruling_needed || '') : '',
    held_by: held.get(id) || null,
    final: f.impl || null,
    review: f.review || null,
    earlier_attempts: r.attempts.slice(0, -1).map(a => ({ attempt: a.attempt, model: a.model, status: a.impl ? a.impl.status : null, problems: a.review ? a.review.problems : null })),
  }
}
return {
  phase: A.phase ?? null,
  lanes: lanes.length,
  lane_problems: laneProblems,
  stopped: stopped,
  staged_in_main: idsIn('accepted'),
  waiting_for_ruling: idsIn('parked').map(id => ({ id, branch: `block-rate-fix/${id}`, lane: (results.get(id) || {}).lane, question: detail(id).ruling_needed })),
  blocked: idsIn('blocked').map(id => ({ id, kind: detail(id).blocker_kind, blocker: detail(id).blocker })),
  failed: idsIn('failed'),
  held: idsIn('held').map(id => ({ id, waits_for: held.get(id) })),
  not_started: idsIn('pending'),
  already_committed: alreadyDone,
  merges: merges,
  unmerged: idsIn('unmerged').map(id => ({ id, branch: `block-rate-fix/${id}`, commit: (results.get(id) || {}).commit || null })),
  batch_consumers: BATCH ? { pre_batch_fingerprints: preBatch, verify: batchVerify } : null,
  cpu_lane_pending: (() => {
    const cpu = list.filter(t => t.flags.includes('CPU') && ['accepted', 'parked'].includes(state.get(t.task_id))).map(t => t.task_id)
    return cpu.length ? {
      tasks: cpu,
      when: 'once, after this run is committed, with nothing else running (no build, no other gate, no other session); it picks the timing suites the run reached',
      command: `cd "${MAIN}" && node tools/run-cpu-tests.js --base ${String(pf.head).trim()} --no-long > ${LOG_ROOT}/cpu-lane-phase${A.phase ?? 'x'}.log 2>&1`,
      on_red: 'run that suite alone once more after the machine has idled; red twice = bisect over the listed tasks\' commits (git log --grep "<task id>") and send the culprit back; never relax a budget',
    } : null
  })(),
  reference_sound_tables: list
    .filter(t => ['accepted', 'parked'].includes(state.get(t.task_id)))
    .map(t => ({ id: t.task_id, table: (last(results.get(t.task_id) || { attempts: [] }).impl || {}).reference_sound || '' }))
    .filter(x => x.table && !/^not REFERENCE-SOUND/i.test(x.table)),
  details: list.map(t => detail(t.task_id)),
}
