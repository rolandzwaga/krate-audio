export const meta = {
  name: 'ruinae-fix-2',
  description: 'Execute the fix plan of the second Ruinae audit in batches of about five related tasks, so that the slow C++ build runs a few times per batch and not twice per task: one agent writes the failing tests of all five and builds once, one agent makes the five fixes, each in its own commit, and builds once, a Sonnet reviewer compares every commit with its brief, and a closing agent runs the tests of every plugin in reach, pluginval and clang-tidy once. tools/audit-fix-progress.js runs the tests, keeps specs/ruinae-audit-2/progress.json and decides what is done; no agent can. A batch must be closed before the next one starts.',
  whenToUse: 'When executing the fix plan of the second Ruinae audit (specs/ruinae-audit-2/fix-plan.md) on the Windows machine. The workflow ruinae-fix belongs to the finished audit of November 2026 (specs/ruinae-audit/). args: { batches?: N (default 1: stop after one batch so you can look at it), tasks?: ["T1.3", ...] (one batch of exactly these tasks; also lifts a block on them), notes?: "context for a relaunch", host?: "cloud" }. host "cloud" runs it in the Linux cloud container instead (logs?: "<folder>" for its logs): in the checkout itself, which must be on the branch ruinae-fix, with the SDK validator in place of pluginval. No args runs the next batch, or carries on with an unfinished one; while gradus-fix works on the shared arpeggiator, always name the tasks: the planner does not know which ones wait for it. All work is committed on the branch ruinae-fix in the worktree f:/wt/ruinae-fix; the main checkout is never changed and nothing is pushed or merged. The plan and this workflow must be committed in the main checkout first. To see the batches: node tools/audit-fix-progress.js plan specs/ruinae-audit-2',
  phases: [
    { title: 'Setup', detail: 'the worktree f:/wt/ruinae-fix with its own build tree, on the branch ruinae-fix', model: 'sonnet' },
    { title: 'Tests', detail: 'the failing tests of the whole batch, one build, every test seen failing by the script', model: 'opus' },
    { title: 'Fixes', detail: 'one commit per task, a quick compile check after each, one build at the end, then repairs', model: 'opus' },
    { title: 'Review', detail: 'the script says what is done; each commit against its brief', model: 'sonnet' },
    { title: 'Close', detail: 'once per batch: every test program in reach (other plugins too), pluginval, clang-tidy, the preset table', model: 'sonnet' },
    { title: 'Escalate', detail: 'a batch sent back three times gets one Fable attempt', model: 'fable' },
  ],
}

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
const A = (args && typeof args === 'object') ? args : {}
const CLOUD = A.host === 'cloud'
const MAIN = CLOUD ? '/home/user/krate-audio' : 'f:/projects/iterum'
const WT = CLOUD ? MAIN : 'f:/wt/ruinae-fix'
const BRANCH = 'ruinae-fix'
const AUDIT = 'specs/ruinae-audit-2'
const LOG_ROOT = A.logs || (CLOUD ? '/tmp/ruinae-fix-2' : 'f:/tmp/ruinae-fix-2')
const CMAKE = CLOUD ? 'cmake' : '"C:/Program Files/CMake/bin/cmake.exe"'
const BUILD_DIR = CLOUD ? 'build/linux-release' : 'build/windows-x64-release'
const BUILD_ARGS = CLOUD ? '-j4' : '-m:4 /nr:false'
const TIDY_SCOPE = "The user's rule (2027-01-02): every line of our own code in the files it analyzes is clean, lines older than the batch included. Third-party code (the VST3 SDK in extern/) does not count and the script leaves it out; the audit's probe file does not count either. Repair old findings in a commit of their own, \"test(ruinae): clang-tidy findings ...\" or \"style(ruinae): ...\", without changing an assertion or the behaviour. A finding that is wrong gets a NOLINT with its reason: readability-redundant-inline-specifier on a function that is defaulted outside its class is one, and removing that inline breaks the link. The suggested spelling must also compile with MSVC and Apple clang: never \"auto *const\" for a std::array or std::vector iterator."
const TIDY = CLOUD ? 'bash ./tools/run-clang-tidy.sh --target <target> --build-dir build/linux-tidy --base' : 'pwsh -NoProfile -File ./tools/run-clang-tidy.ps1 -Target <target> -BuildDir build/windows-ninja -Base'
const GATE_FILTER = "'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'"
const PROGRESS = `cd "${WT}" && node tools/audit-fix-progress.js`
// The rounds of fixes, review and closing one batch may take.
const ROUNDS = [
  { model: 'opus', phase: 'Fixes' },
  { model: 'opus', phase: 'Fixes' },
  { model: 'opus', phase: 'Fixes' },
  { model: 'fable', phase: 'Escalate' },
]
const ONLY = Array.isArray(A.tasks) && A.tasks.length ? A.tasks.map(String) : null
const BATCHES = ONLY ? 1 : Math.max(1, Number(A.batches) || 1)
const NOTE = A.notes ? `\n\nNOTE FROM THE MAIN LOOP: ${A.notes}` : ''

// ---------------------------------------------------------------------------
// Schemas
// ---------------------------------------------------------------------------
const text = description => ({ type: 'string', description })
const texts = description => ({ type: 'array', items: { type: 'string' }, description })

const SETUP_SCHEMA = {
  type: 'object',
  required: ['ready', 'problem', 'summary'],
  properties: {
    ready: { type: 'boolean', description: 'the worktree exists on its branch, is configured with both system-install options OFF, and ruinae_tests + Ruinae are built' },
    problem: text('the failing command and its last output lines; "" when ready'),
    summary: text('what was created and what was already there, the build wall clock'),
  },
}

const TESTS_SCHEMA = {
  type: 'object',
  required: ['started', 'finished', 'batch', 'base', 'tasks', 'preset_impact', 'red_ok', 'problem', 'passes_before', 'notes'],
  properties: {
    started: { type: 'boolean', description: 'the start command answered "ok": true with an open batch' },
    finished: { type: 'boolean', description: 'the start command answered "finished": true: no task is left that could run' },
    batch: { type: 'integer', description: 'the batch number the start command printed; 0 when there is none' },
    base: text('the full base sha the start command printed; "" when there is none'),
    tasks: texts('the task ids of the batch, in the order printed'),
    preset_impact: { type: 'boolean', description: 'a task of the batch carries the flag PRESET-IMPACT' },
    red_ok: { type: 'boolean', description: 'the red command exited 0 and the tests are committed (now or by an earlier run)' },
    problem: text('why the batch did not start or the tests are not ready: the script\'s own problems, verbatim; "" when all is well'),
    passes_before: texts('each test recorded with passes_before: finding id, test name, the reason'),
    notes: text('stubs added to production code (file, function) and anything the implementer must know; "" when nothing'),
  },
}

const FIX_SCHEMA = {
  type: 'object',
  required: ['green_ok', 'gate_line', 'commits', 'blocked', 'callers_checked', 'flag_obligations', 'outside_record', 'deviations', 'problem'],
  properties: {
    green_ok: { type: 'boolean', description: 'the last green command exited 0 on a clean checkout' },
    gate_line: text('the verbatim last line of the last run-gate.js run'),
    commits: texts('"<short sha> <subject>" of every commit you made'),
    blocked: texts('each task you blocked: id, the question or the measured numbers, your recommended answer'),
    callers_checked: text('per function whose behaviour or signature changed: its callers and how each is covered; "none" when no function changed'),
    flag_obligations: text('per flag of the tasks: what it required and the verbatim result lines (PRESET-IMPACT is measured by the closing agent)'),
    outside_record: text('every function you edited that the task records do not name, with the reason; "none"'),
    deviations: text('everything done differently from a brief, and why; "none"'),
    problem: text('what stops you when green_ok is false, with the evidence; "" otherwise'),
  },
}

const REVIEW_SCHEMA = {
  type: 'object',
  required: ['all_done', 'open', 'problems', 'decisions', 'summary'],
  properties: {
    all_done: { type: 'boolean', description: 'the all_done field the status command printed' },
    open: texts('"<task>: <missing>" for every task the status command calls open, verbatim; empty when none'),
    problems: texts('"<task>: <file:line> <problem>"; empty when every commit holds up'),
    decisions: texts('"<task>: <file:line> <question>, the numbers, your recommended answer": what only the user can decide and no code change inside the task settles; empty when nothing'),
    summary: text('one line per task'),
  },
}

const CLOSE_SCHEMA = {
  type: 'object',
  required: ['closed', 'problems', 'gate_line', 'pluginval', 'tidy', 'preset_table', 'done', 'total_done', 'tasks_in_plan'],
  properties: {
    closed: { type: 'boolean', description: 'the close command exited 0 and progress.json is committed' },
    problems: texts('each red result with its evidence (failing case and assertion, warning, tidy finding, the close command\'s problems), enough to repair it without re-running anything; empty when closed'),
    gate_line: text('the verbatim last line of the gate'),
    pluginval: text('per plugin: the exit code and the verdict line'),
    tidy: text('per target: Errors / Warnings'),
    preset_table: text('one line per factory preset whose numbers changed: name, before -> after for each changed column, the task that explains it; "no preset changed"; or "not measured: no PRESET-IMPACT task"'),
    done: texts('task ids the close command reports as done'),
    total_done: { type: 'integer' },
    tasks_in_plan: { type: 'integer' },
  },
}

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const CONTEXT = `Repository: the Krate Audio monorepo (VST3 SDK + VSTGUI, C++20). Plugin: Ruinae (plugins/ruinae/), a polyphonic chaos / spectral synthesizer. Its oscillators, filters, effects and modulation come from the shared library KrateDSP (dsp/include/krate/dsp/), which every other plugin uses too; its arpeggiator (ArpeggiatorCore) is shared with Gradus.
The second Ruinae audit wrote a fix plan (${AUDIT}/fix-plan.md) and one brief per task (${AUDIT}/tasks/<task>.md). The tasks are worked off in BATCHES of about five, because the C++ build is slow: first all tests of the batch and one build, then all fixes, each in its own commit, and one build, then a review, then the slow checks once. The script tools/audit-fix-progress.js runs the named tests, keeps the record ${AUDIT}/progress.json and decides which task is done. Never edit progress.json.

${CLOUD ? `WHERE: a Linux cloud container (4 cores, GCC). Everything happens in ${WT}, on the branch ${BRANCH}. Start every command with  cd "${WT}" && . The briefs and the repository's notes name Windows paths and tools: use the commands given here instead. There is no WSL (GCC is the local compiler), no PowerShell, no pluginval and no Serena here. What only Windows or macOS can show is left out and named in your report.` : `WHERE: everything happens in ${WT}, a git worktree on the branch ${BRANCH} with its own build tree. Use ${WT.replace(/\//g, '\\')}\\ paths for Read / Edit / Write / Grep / Glob. The shell does not stay there: start every command with  cd "${WT}" &&  (or use  git -C "${WT}" ). Never edit, stage or build anything under ${MAIN}.`}`

const RULES = `RULES:
- One heavy job at a time. Every long command runs in the FOREGROUND (Bash timeout 600000), output redirected to a log under ${LOG_ROOT}/, then read the end of that log. A build that hits the timeout is run again with the same command: it carries on where it stopped. Never run_in_background, never sleep or poll, never a disk-wide search. Never anything that stops or restarts WSL: the user works in it.
- New files with the Write tool, no heredocs. Helper scripts in Node.js. One git operation per command. Commit messages through a file and  git -C "${WT}" commit -F <file> . Never amend, never push, never git add -A, never reset a commit away. When a commit hook blocks, fix what it names; never work around it. Before a commit run  node tools/gen-symbols.js ,  node tools/gen-repo-map.js  and  node tools/gen-specs-index.js  when you added, renamed or removed a type or a file, and commit what changed with it.
- Thresholds in a brief are final. Never relax one, weaken an assertion, shrink a workload or hide a test to get green. Nothing is removed (control, parameter, preset, feature) unless the brief says so and the user ruled on it. A recorded ruling is final.
- HANDS OFF: another session is fixing Gradus on the branch gradus-fix. Do not edit dsp/include/krate/dsp/processors/arpeggiator_core.h or .cpp, plugins/shared/src/processor/host_transport.h or anything under plugins/gradus/, unless the note from the main loop says they are released. A task that needs one of them is blocked with that as the reason. Do not edit tools/audit-fix-progress.js, tools/affected-tests.js or .claude/workflows/gradus-fix.js either: report a problem in them.
- Zero compiler warnings. An incremental build prints a file's warnings only once: fix them the moment you see them.
- A red test your change cannot reach: run that one case by name once. Green alone and a wall-clock assertion = load, say so. Red alone = yours to fix. Never call a failure "pre-existing" and move on.`

const setupPrompt = CLOUD ? `${CONTEXT}

You check that the container is ready. Change nothing.
1.  git branch --show-current  prints ${BRANCH};  git ls-files tools/audit-fix-progress.js ${AUDIT}/fix-plan.md  prints both. Uncommitted files are an interrupted batch's work: leave them as they are, they are no problem.
2. ${BUILD_DIR}/CMakeCache.txt and build/linux-tidy/compile_commands.json exist.
3.  mkdir -p ${LOG_ROOT}  and  ${CMAKE} --build ${BUILD_DIR} --config Release --target ruinae_tests Ruinae ruinae_preset_generator validator -- ${BUILD_ARGS}  > ${LOG_ROOT}/setup-build.log 2>&1  ends without errors.

${RULES}` : `${CONTEXT}

You prepare the worktree. Keep to the steps; change nothing else.
1. In the main checkout:  git -C "${MAIN}" ls-tree --name-only HEAD tools/audit-fix-progress.js ${AUDIT}/fix-plan.md  must print both. If not: ready=false, problem "the plan is not committed in the main checkout", stop.
2.  git -C "${MAIN}" worktree list . If ${WT} is not in it: create f:/wt, then  git -C "${MAIN}" worktree add -b ${BRANCH} "${WT}" HEAD  (when the branch ${BRANCH} exists already:  git -C "${MAIN}" worktree add "${WT}" ${BRANCH} ). If it is listed, leave its branch, its commits and its uncommitted files exactly as they are: an interrupted batch continues from them. It must be on the branch ${BRANCH}; otherwise ready=false.
3.  git -C "${WT}" submodule update --init --recursive
4. CONFIGURE, only when ${WT}/${BUILD_DIR}/CMakeCache.txt is missing or does not hold both VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF and VSTWORK_INSTALL_PRESETS:BOOL=OFF:  cd "${WT}" && ${CMAKE} --preset windows-x64-release -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF  . Both must be OFF: this build never writes a system folder.
5. BUILD, only when step 2 or 4 created something:  cd "${WT}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target ruinae_tests Ruinae -- ${BUILD_ARGS}  > ${LOG_ROOT}/setup-build.log 2>&1  . Zero errors.
6. COMPILE DATABASE for clang-tidy, only when ${WT}/build/windows-ninja/compile_commands.json is missing: configure the ninja preset as .claude/skills/clang-tidy-setup/SKILL.md describes, with the same two options OFF.

${RULES}`

const startCommand = `${PROGRESS} start ${AUDIT}${ONLY ? ` --tasks ${ONLY.join(',')}` : ''}`

const testsPrompt = feedback => `${CONTEXT}

YOU WRITE THE FAILING TESTS OF THE NEXT BATCH. You do not fix anything.

1. Run  ${startCommand}  . It opens the next batch, or returns the unfinished one ("resumed": true), and prints the task records, the user's rulings, the base commit and, per task, what is still missing. "finished": true: return finished=true and stop. "ok": false: return started=false with its problems verbatim and stop.
   Resumed: carry on where the record stops. Tests that are recorded as seen failing and committed (tests_commit is set, no finding without a recorded test) are finished: change nothing, return red_ok=true. Uncommitted files are an interrupted agent's work: read them with git status and git diff, and use what is sound.
2. Read the brief of every task of the batch, whole: ${WT}/${AUDIT}/tasks/<task>.md . Read no other briefs. In ${WT}/${AUDIT}/fix-plan.md read only the section "## Flags".
3. Write the tests of ALL tasks of the batch. The section "## 1. Failing test" of a brief names the TEST_CASE, its tags and its file; use exactly those. Where it says to write one yourself, derive it from the finding's Problem and Evidence. Every finding id needs at least one test; one test may cover two findings when it asserts both. Assert the audible or musical result (level, pitch, spectrum, timing, which notes), not internals. A defect in a shared DSP class gets its test in dsp/tests/unit/<layer>/, or in the Ruinae tests when the brief says so. Register new files in the CMakeLists.txt of the test target, in the style of its neighbours, and wrap them for the unity build (node tools/wrap-test-unity.js --write <file>).
   - A test that calls a function which does not exist yet needs an empty stub, or the build of all five tasks breaks: add the declaration with a body that changes no behaviour, nothing more, and name it in notes.
   - The tasks of a batch can build on each other. Each test must fail because of ITS defect, on the code as it is now, and must still be right when the other fixes of the batch are in.
   - A test that passes on the unchanged code is allowed in two cases only, recorded with "passes_before" and the reason: the finding turns out to be wrong (refuted: show the numbers), or there is no defect in code to show (a correction of a comment or the manual; the test then checks the statement). Try hard to make a confirmed finding fail before you call it refuted.
4. Before the build, check every new or changed test file for compile errors, which takes seconds:  cd "${WT}" && node tools/check-portability.js <file> <file> ...
5. Write ${LOG_ROOT}/cases.json : [{ "task": "T1.1", "findings": ["RUI-001"], "exe": "ruinae_tests", "name": "<exact TEST_CASE name>" }, ...]. A check that is a Node script has "node": ["tools/x.js", "--arg"] in place of exe and name. Then run  ${PROGRESS} red ${AUDIT} --cases ${LOG_ROOT}/cases.json --out ${LOG_ROOT}/build  . It builds the test programs, runs each test and records the failure.
6. Read the evidence it prints for EVERY test: the failing assertion must show the defect the brief describes. A wrong set-up, a crash in the test or a value that is wrong for another reason is not a red test: correct it and run red again (only the corrected cases need to be in the file). Repeat until the command exits 0.
7. Commit the tests, the CMake lines, the stubs and ${AUDIT}/progress.json in one commit: "test(ruinae): audit batch <N>, failing tests for <task ids>", with one body line per test.

${RULES}${NOTE}${feedback ? `\n\nAN EARLIER AGENT DID NOT FINISH THIS STEP: ${feedback}` : ''}`

const gateCommand = (t, dir) => `cd "${WT}" && node tools/run-gate.js ${CLOUD ? `--bin ${BUILD_DIR}/bin/Release --workers 4 --wallclock-workers 1 ` : ""}--base ${t.base} --filter ${GATE_FILTER} --out ${LOG_ROOT}/batch${t.batch}/${dir} <test programs>`

const fixPrompt = (t, round, feedback) => `${CONTEXT}

YOU MAKE THE FIXES OF BATCH ${t.batch}: ${t.tasks.join(', ')}. Its tests are written, committed and seen failing.${t.notes ? ` Their author says: ${t.notes}` : ''}

1. Run  ${PROGRESS} start ${AUDIT}  : it prints the open batch with the task records, the user's rulings and, per task, what is missing and which commits exist.${round ? '' : ' A task that has its fix commit already is finished by an earlier run: leave it.'}
${round ? `2. THIS IS ROUND ${round + 1}. The batch came back with these problems:\n${feedback}\n   A task without a fix commit is still to do: its whole brief, the fix, its own commit, as in steps 3 and 4. Uncommitted changes are the last agent's: read them with git diff and finish or discard them file by file. Repair each one at its cause, in a commit "fix(ruinae): audit <task>, follow-up: <what>" that names the task it belongs to. Read the brief of each task you touch. Then steps 5 to 7.` : `2. Work through the tasks in the order printed. For each one read its brief whole (${WT}/${AUDIT}/tasks/<task>.md), then the code around its anchors (search for the quoted code; line numbers have moved, also by your own earlier fixes). Read "## Flags" in ${WT}/${AUDIT}/fix-plan.md once.`}
3. ${round ? 'For every repair' : 'Per task'}: make the fix the brief describes and the ruling allows, inside the functions its record names ("+" = you only add lines there). A small edit elsewhere that the fix clearly needs is allowed: report it in outside_record. Check the callers of every function whose behaviour or signature changes (Serena find_referencing_symbols when it is there, otherwise Grep; the header and the .cpp are queried separately). KrateDSP and plugins/shared/ are shared: the behaviour of every other plugin stays as it is unless the brief or a ruling says otherwise, and every other consumer of a changed header is listed in callers_checked, with the plugins it belongs to. Audio-thread code allocates nothing and locks nothing. Add the CHANGELOG line (plugins/ruinae/CHANGELOG.md; that of every other plugin whose behaviour changes too).
4. NO BUILD BETWEEN TWO FIXES. Check for compile errors instead, in seconds:  cd "${WT}" && node tools/check-portability.js <changed .cpp> <one .cpp that includes each changed header> . Then commit this task alone: "fix(ruinae): audit <task>, <title, shortened to fit 72 characters>", with one body line per finding id. One commit holds one task, and only its files. The separate commits are what makes a failure traceable.
   Exceptions: a task that changes tools/ruinae_preset_generator.cpp builds and runs the generator ( ${CMAKE} --build ${BUILD_DIR} --config Release --target generate_ruinae_presets -- ${BUILD_ARGS} ) so that its presets are in its commit; never edit a .vstpreset by hand. If a fix cannot be judged without running it, build and say why in deviations.
   A test is changed only when it is wrong, never to fit the code, in a commit of its own "test(ruinae): <why>"; the reviewer sees every test that changed after it was red.
5. After the last fix:  ${PROGRESS} green ${AUDIT} --out ${LOG_ROOT}/build  . It builds the test programs and runs every test of the batch. Then the other Ruinae and DSP tests:  ${gateCommand(t, 'gate')}  with the test programs ruinae_tests and every dsp_..._tests that  ${PROGRESS} status ${AUDIT}  lists under "suites" (build those first). Leave the tests of other plugins and pluginval to the closing agent. Then clang-tidy, now and not at the end, because a repair after the slow tests makes them run again: per target the batch touches (ruinae, dsp, shared, generators)  cd "${WT}" && ${TIDY} ${t.base}  .${CLOUD ? ' Run  cmake build/linux-tidy  first when the batch added files.' : ''} ${TIDY_SCOPE}
6. FAILURES: read the failing assertion against the commits of this batch and repair. If the cause is unclear, take out one fix at a time, newest first, without committing:  git -C "${WT}" revert --no-commit <sha> , build, run the failing case by name, then put everything back with  git -C "${WT}" restore --source=HEAD --staged --worktree -- . ":(exclude)${AUDIT}/progress.json"  (your checkout is clean before you start this). Repairs are commits "fix(ruinae): audit <task>, follow-up: <what>". Collect several repairs before you build again.
7. Finish with green on a clean checkout, exit 0: only a run on committed code counts.
A TASK THAT CANNOT BE FINISHED (a threshold that cannot be met, a question only the user can answer): git revert its commit, tag its test cases [.][parked] in a commit "test(ruinae): park <task>", then  ${PROGRESS} block ${AUDIT} --task <task> --reason "<the question or the measured numbers, and your recommended answer>"  ; do the same for tasks of this batch the command says need it. This is the only case in which a test may be hidden. The rest of the batch goes on.

${RULES}${NOTE}`

const reviewPrompt = (t, fixes, known) => `${CONTEXT}

You REVIEW batch ${t.batch} (${t.tasks.join(', ')}; base ${t.base}). You change no file and build nothing.

1. Run  ${PROGRESS} status ${AUDIT}  (exit code 1 only means that something is open). Copy all_done, and every task it calls open with its "missing" lines.
2. ${known ? `An earlier review already read this batch. It and the later checks reported:\n${known}\n   Check that each of these is repaired, and read only the commits that came after them (git -C "${WT}" log --oneline ${t.base}..HEAD), against the briefs they name.` : `For every task: read its brief ${WT}/${AUDIT}/tasks/<task>.md and its commits (git -C "${WT}" show <sha>). Read "## Flags" in ${WT}/${AUDIT}/fix-plan.md once.`}
   Report as a problem, with file:line:
   a. a fix that does not do what the brief and the recorded ruling (the Ruling column in fix-plan.md) ask, or repairs the symptom the test sees and not the defect; a finding of the task that no commit addresses;
   b. a red test that failed for another reason than the finding's: compare "before" in the status output with the brief's Problem. For "passes_before": the reason must hold, and no production code may have changed for a refuted finding;
   c. a test that is looser than the brief, and every test with "test_changed_since_red": true whose change (git -C "${WT}" diff <tests_commit> HEAD -- <test file>) makes it accept more than before;
   d. a commit that mixes two tasks, changes code its record does not name without a reason, reformats code, or leaves a stub, a probe or a debug line behind; a hand-edited .vstpreset;
   e. a changed shared function whose callers are not covered (quick check: grep -rlw <name> over dsp/ and plugins/); behaviour of another plugin that changes without a ruling;
   f. an allocation, lock, exception or I/O on the audio thread; a macOS fast-math trap (std::isnan, infinity constants, a truncating cast of musical time); a saved state that older versions or older presets cannot load;
   g. an obligation of a flag that was not met (PRESET-IMPACT is measured later, by the closing agent); a missing CHANGELOG line.
   Report what is wrong, not what you would have written differently. What is right as far as the code goes but needs the user's word (a test that had to change because of a ruling, a side effect of a ruled fix, a block already recorded) goes into decisions, with its numbers, and not into problems: problems go back to the implementer for repair, decisions go to the user and do not hold up the batch. A defect, a loosened test without a compelling reason or an unmet brief is always a problem.

The implementer reported, round by round:
${JSON.stringify(fixes, null, 1)}${NOTE}`

const closePrompt = (t, fixes) => `${CONTEXT}

You CLOSE batch ${t.batch} (${t.tasks.join(', ')}; base ${t.base}): the slow checks, once. You repair nothing: a red result goes back to the implementer with enough evidence to repair it without running anything again. Run ALL steps even when one is red, so that everything comes back at once.

1.  ${PROGRESS} status ${AUDIT}  prints "suites": the test programs this batch can reach.
${t.preset_impact ? `2. PRESET PROBE, prepared before the build so that one build serves both: copy ${AUDIT}/probes/audit2_audibility.cpp.txt to plugins/ruinae/tests/audit/audit2_audibility.cpp and add it to the ruinae_tests sources in plugins/ruinae/tests/CMakeLists.txt. Its cases are hidden and it is never committed. In the copy, put  secs.clear();  before the line  for (const auto& s : secs) {  of presetPart: the renders per section are not compared here and take most of the time. A call in it that this batch's fixes changed is adapted in the copy.` : '2. (No preset probe: no task of this batch changes a preset.)'}
3. BUILD:  cd "${WT}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target <suites> Ruinae <other plugins> -- ${BUILD_ARGS}  > ${LOG_ROOT}/batch${t.batch}/close-build.log 2>&1  . <other plugins>: the plugins whose sound or editor uses a shared function this batch changed; none when neither dsp/ nor plugins/shared/ changed since the base. The implementer listed the callers: ${JSON.stringify(fixes.map(f => f.callers_checked))}
   Then  node tools/check-build-warnings.js <that log>  : zero warnings.
4. GATE, in one run with every suite:  ${gateCommand(t, 'close')}  > ${LOG_ROOT}/batch${t.batch}/gate.log 2>&1 . When dsp_systems_tests ran:  git -C "${WT}" checkout -- <changed files under specs/profundum-*/evidence/> .
${CLOUD ? `5. VALIDATOR (pluginval does not exist here):  ${BUILD_DIR}/bin/Release/validator ${BUILD_DIR}/VST3/Release/Ruinae.vst3  > ${LOG_ROOT}/batch${t.batch}/validator.log 2>&1 ; the same for every other plugin built in step 3, into validator-<plugin>.log. The result line must say 0 tests failed. Report it in the field pluginval, as the validator's.` : `5. PLUGINVAL:  ${MAIN}/tools/pluginval.exe --strictness-level 5 --validate "${WT}/${BUILD_DIR}/VST3/Release/Ruinae.vst3"  > ${LOG_ROOT}/batch${t.batch}/pluginval.log 2>&1 ; the same for every other plugin built in step 3, into pluginval-<plugin>.log. The exit code is the verdict.`}
6. CLANG-TIDY, per target the batch touches (ruinae, dsp, shared, generators, another plugin whose files changed):  cd "${WT}" && ${TIDY} ${t.base}  . It analyzes what the batch changed. ${CLOUD ? 'When new files are missing from its database:  cmake build/linux-tidy  once.' : 'Reconfigure the ninja preset once when new files are missing from its database.'} Zero errors, zero warnings. ${TIDY_SCOPE}
7. GENERATED FILES:  node tools/gen-repo-map.js --check ,  node tools/gen-symbols.js --check ,  node tools/gen-specs-index.js --check  (run them after the probe file is gone).
${t.preset_impact ? `8. PRESET TABLE. Create ${LOG_ROOT}/presets/batch${t.batch}/ and run with the environment variable AUDIT2_OUT set to it, each in its own process, four at a time:  ${BUILD_DIR}/bin/Release/ruinae_tests${CLOUD ? '' : '.exe'} "audit2 presets 0"  to  "audit2 presets 11" . Each writes presets_feat_<n>.csv, without a header line; together they hold the 168 factory presets. BEFORE = the newest earlier folder ${LOG_ROOT}/presets/batch<M>/ ; when there is none, the audit's own ${AUDIT}/probes/audit2_audibility-preset_features.csv, whose first line names the columns. Compare per preset, with a small Node script in ${LOG_ROOT}/ : rmsDb, centroid, modDepth, modRate, onsetsPerS, tail, corr, pitch, events, eventHash and the 24 bands. List every preset whose level moved by 0.1 dB, whose centroid moved by 1 %, one of whose bands above -80 dB moved by 0.5 dB, or whose tail, corr, pitch or events changed, before -> after, and the task of this batch that explains it (the generator and the preset's state show which features it uses); give the number of presets with smaller changes. A change no task explains is a problem. Then remove plugins/ruinae/tests/audit/ and restore the file with  git -C "${WT}" checkout -- plugins/ruinae/tests/CMakeLists.txt .` : '8. preset_table: "not measured: no PRESET-IMPACT task".'}
9. When everything is green and  git -C "${WT}" status --porcelain  shows nothing but ${AUDIT}/progress.json:  ${PROGRESS} close ${AUDIT} --gate ${LOG_ROOT}/batch${t.batch}/gate.log ${CLOUD ? '--validator' : '--pluginval'} ${LOG_ROOT}/batch${t.batch}/${CLOUD ? 'validator' : 'pluginval'}.log  . It checks the logs itself and refuses when a task is open or a suite is not covered: then return closed=false with its problems. Only for a suite that does not exist on this machine, add  --skip-suite "<suite>=<reason>"  and report it. After it exits 0, commit ${AUDIT}/progress.json : "chore(ruinae): audit batch ${t.batch} closed".

${RULES}${NOTE}`

// ---------------------------------------------------------------------------
// The run
// ---------------------------------------------------------------------------
const ask = (prompt, label, phaseName, model, schema) => agent(prompt, { label, phase: phaseName, model, schema, agentType: 'general-purpose' })
const closed = []
const report = (stopped, extra = {}) => ({
  branch: BRANCH,
  worktree: WT,
  stopped,
  batches_closed: closed,
  tasks_done_in_plan: closed.length ? `${closed[closed.length - 1].total_done} of ${closed[closed.length - 1].tasks_in_plan}` : null,
  ...extra,
})

phase('Setup')
const setup = await ask(setupPrompt, 'setup', 'Setup', 'sonnet', SETUP_SCHEMA)
if (!setup || !setup.ready) return report(`the worktree is not ready: ${setup ? setup.problem : 'the setup agent returned nothing'}`)

/// The tests of one batch. A second agent carries on when the first one dies or leaves the script unsatisfied.
async function writeTests(feedback = '', attempt = 1) {
  const t = await ask(testsPrompt(feedback), `tests:a${attempt}`, 'Tests', 'opus', TESTS_SCHEMA)
  const settled = t && (t.finished || !t.started || t.red_ok)
  if (settled || attempt === 2) return t
  return writeTests(t ? t.problem : 'it returned nothing', attempt + 1)
}

/// Fixes, review and closing of one batch. What is found goes back to the implementer; everything found since the
/// last complete review stays on the list, so that a failed build in between loses none of it.
async function finishBatch(t) {
  const fixes = []
  let problems = []
  let reviewed = false
  let decisions = []
  const listed = () => (problems.length ? `- ${problems.join('\n- ')}` : '')
  for (const [round, { model, phase: phaseName }] of ROUNDS.entries()) {
    const tag = `b${t.batch}:r${round + 1}`
    if (round) log(`Batch ${t.batch}, round ${round + 1}: ${problems.length} problem(s) to repair`)
    const fix = await ask(fixPrompt(t, round, listed()), `fix:${tag}:${model}`, phaseName, model, FIX_SCHEMA)
    if (!fix || !fix.green_ok) {
      if (fix) fixes.push(fix)
      problems = [...problems, fix ? fix.problem || 'the tests of the batch are not green' : 'the last implementer returned nothing: see what it committed and what it left uncommitted']
      continue
    }
    fixes.push(fix)
    const review = await ask(reviewPrompt(t, fixes, reviewed ? listed() : ''), `review:${tag}`, 'Review', 'sonnet', REVIEW_SCHEMA)
    if (!review) {
      problems = [...problems, 'the reviewer returned nothing: compare every commit with its brief yourself']
      continue
    }
    reviewed = true
    decisions = [...new Set([...decisions, ...review.decisions])]
    problems = [...review.open, ...review.problems]
    if (!problems.length && !review.all_done) problems = ['the status command does not call every task done']
    if (problems.length) continue
    const close = await ask(closePrompt(t, fixes), `close:${tag}`, 'Close', 'sonnet', CLOSE_SCHEMA)
    if (close && close.closed) return { closed: true, rounds: round + 1, fixes, close, decisions }
    problems = close && close.problems.length ? close.problems : ['the closing agent did not close the batch: see what it left uncommitted']
  }
  return { closed: false, problems, fixes, decisions }
}

for (let i = 0; i < BATCHES; i++) {
  phase('Tests')
  const t = await writeTests()
  if (t && t.finished) return report(null, { finished: 'no task is left that could run; the plan command lists what is blocked or waits for a ruling' })
  if (!t || !t.started || !t.red_ok) return report(`the tests of the batch are not ready: ${t ? t.problem : 'the agent returned nothing'}`)
  // The script hands out an open batch again: a batch seen twice was never really closed.
  if (closed.some(c => c.batch === t.batch)) return report(`batch ${t.batch} was reported as closed, but the script still calls it open`)
  log(`Batch ${t.batch}: ${t.tasks.join(', ')}`)
  const r = await finishBatch(t)
  if (!r.closed) return report(`batch ${t.batch} (${t.tasks.join(', ')}) is not finished after ${ROUNDS.length} rounds`, { open_batch: t.batch, problems: r.problems, decisions: r.decisions, blocked: r.fixes.flatMap(f => f.blocked) })
  closed.push({
    batch: t.batch,
    tasks: t.tasks,
    done: r.close.done,
    decisions: r.decisions,
    blocked: r.fixes.flatMap(f => f.blocked),
    passes_before: t.passes_before,
    commits: r.fixes.flatMap(f => f.commits),
    rounds: r.rounds,
    deviations: r.fixes.map(f => f.deviations),
    outside_record: r.fixes.map(f => f.outside_record),
    gate_line: r.close.gate_line,
    pluginval: r.close.pluginval,
    tidy: r.close.tidy,
    preset_table: r.close.preset_table,
    total_done: r.close.total_done,
    tasks_in_plan: r.close.tasks_in_plan,
  })
  log(`Batch ${t.batch} closed after ${r.rounds} round(s): ${r.close.total_done} of ${r.close.tasks_in_plan} tasks done`)
}
return report(null)
