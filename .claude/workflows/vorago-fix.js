export const meta = {
  name: 'vorago-fix',
  description: 'Execute the Vorago audit fix plan in batches of about five related tasks, so that the slow C++ build runs a few times per batch and not twice per task: one agent writes the failing tests of all five and builds once, one agent makes the five fixes, each in its own commit, and builds once, a Sonnet reviewer compares every commit with its brief, and a closing agent runs the tests of the other plugins in reach (Seraphis above all), pluginval and clang-tidy once. tools/audit-fix-progress.js runs the tests, keeps specs/vorago-audit/progress.json and decides what is done; no agent can. A batch must be closed before the next one starts.',
  whenToUse: 'When executing the Vorago audit fix plan (specs/vorago-audit/fix-plan.md) on the Windows machine. args: { batches?: N (default 1: stop after one batch so you can look at it), tasks?: ["T1.3", ...] (one batch of exactly these tasks; also lifts a block on them), notes?: "context for a relaunch", announced?: ["dsp/.../x.h", ...] (the shared files of the batch the main loop told the other fix sessions about), off_limits?: ["dsp/.../y.h", ...] (files another session is editing now), host?: "cloud" }. host "cloud" runs it in the Linux cloud container instead (logs?: "<folder>" for its logs): in the checkout itself, which must be on the branch vorago-fix, with the SDK validator in place of pluginval. No args runs the next batch, or carries on with an unfinished one. All work is committed on the branch vorago-fix in the worktree f:/wt/vorago-fix; the main checkout is never changed and nothing is pushed or merged. The plan and this workflow must be committed in the main checkout first. To see the batches: node tools/audit-fix-progress.js plan specs/vorago-audit',
  phases: [
    { title: 'Setup', detail: 'the worktree f:/wt/vorago-fix with its own build tree, on the branch vorago-fix', model: 'sonnet' },
    { title: 'Tests', detail: 'the failing tests of the whole batch, one build, every test seen failing by the script', model: 'opus' },
    { title: 'Fixes', detail: 'one commit per task, a quick compile check after each, one build at the end, then repairs', model: 'opus' },
    { title: 'Review', detail: 'the script says what is done; each commit against its brief', model: 'sonnet' },
    { title: 'Close', detail: 'once per batch: every test program in reach (Seraphis too), pluginval, clang-tidy, the preset table', model: 'sonnet' },
    { title: 'Escalate', detail: 'a batch sent back three times gets one Fable attempt', model: 'fable' },
  ],
}

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
const A = (args && typeof args === 'object') ? args : {}
const CLOUD = A.host === 'cloud'
const MAIN = CLOUD ? '/home/user/krate-audio' : 'f:/projects/iterum'
const WT = CLOUD ? MAIN : 'f:/wt/vorago-fix'
const BRANCH = 'vorago-fix'
const AUDIT = 'specs/vorago-audit'
const LOG_ROOT = A.logs || (CLOUD ? '/tmp/vorago-fix' : 'f:/tmp/vorago-fix')
const CMAKE = CLOUD ? 'cmake' : '"C:/Program Files/CMake/bin/cmake.exe"'
const BUILD_DIR = CLOUD ? 'build/linux-release' : 'build/windows-x64-release'
const BUILD_ARGS = CLOUD ? '-j4' : '-m:4 /nr:false'
const TIDY_SCOPE = "The user's rule: every line of our own code in the files it analyzes is clean, lines older than the batch included. Third-party code (the VST3 SDK in extern/) does not count and the script leaves it out. Repair old findings in a commit of their own, \"test(vorago): clang-tidy findings ...\" or \"style(vorago): ...\", without changing an assertion or the behaviour. A finding that is wrong gets a NOLINT with its reason: readability-redundant-inline-specifier on a function that is defaulted outside its class is one, and removing that inline breaks the link."
const TIDY = CLOUD ? 'bash tools/run-clang-tidy.sh --target <target> --build-dir build/linux-tidy --base' : 'pwsh -NoProfile -File ./tools/run-clang-tidy.ps1 -Target <target> -BuildDir build/windows-ninja -Base'
// Test cases that wait for the user's ruling (fix-plan.md, "Open until the user rules"): left out of the gate, run by
// name by the closing agent, which reports their numbers. Nothing is added to a baseline for them.
const KNOWN_RED = Array.isArray(A.known_red) ? A.known_red.map(String) : []
const GATE_FILTER = `'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]${KNOWN_RED.map(n => `~"${n}"`).join('')}'`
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
// Shared files: the Ruinae and Seraphis fix sessions work at the same time. The main loop tells them which shared files a
// batch edits (args.announced) and which ones they are editing themselves (args.off_limits).
const ANNOUNCED = Array.isArray(A.announced) ? A.announced.map(String) : []
const OFF_LIMITS = Array.isArray(A.off_limits) ? A.off_limits.map(String) : []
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
    ready: { type: 'boolean', description: 'the worktree exists on its branch, is configured with both system-install options OFF, and vorago_tests + Vorago are built' },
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
  required: ['green_ok', 'gate_line', 'commits', 'blocked', 'rate_rows', 'callers_checked', 'flag_obligations', 'outside_record', 'deviations', 'problem'],
  properties: {
    green_ok: { type: 'boolean', description: 'the last green command exited 0 on a clean checkout' },
    gate_line: text('the verbatim last line of the last run-gate.js run'),
    commits: texts('"<short sha> <subject>" of every commit you made'),
    blocked: texts('each task you blocked: id, the question or the measured numbers, your recommended answer'),
    rate_rows: texts('each block-rate row against 44.1 kHz that fails and is not listed in the baseline: the full row, its numbers, the task that exposes it (a preset gate that turned red the same way, too); empty when there is none'),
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
    decisions: texts('"<task>: <file:line> <question>, recommended: <answer>"; empty when there is none'),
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
const CONTEXT = `Repository: the Krate Audio monorepo (VST3 SDK + VSTGUI, C++20). Plugin: Vorago (plugins/vorago/), a dark-ambient drone instrument. Its DSP lies under dsp/include/krate/dsp/ (VoragoEngine, VoragoVoice, VoragoMacroMatrix, BloomEngine, NoiseOrganism, ResonanceDriftNetwork, FeedbackEcology, SubharmonicEngine, CavernVerb) and is shared: Seraphis uses many of the same components (HarmonicCloud, ContinuousBody, AtmosphereEngine, AetherReverb, MultiStageEnvelope), some are also in Iterum, Ruinae and Innexus.
The Vorago audit wrote a fix plan (${AUDIT}/fix-plan.md) and one brief per task (${AUDIT}/tasks/<task>.md). The tasks are worked off in BATCHES of about five, because the C++ build is slow: first all tests of the batch and one build, then all fixes, each in its own commit, and one build, then a review, then the slow checks once. The script tools/audit-fix-progress.js runs the named tests, keeps the record ${AUDIT}/progress.json and decides which task is done. Never edit progress.json.

${CLOUD ? `WHERE: a Linux cloud container (4 cores, GCC). Everything happens in ${WT}, on the branch ${BRANCH}. Start every command with  cd "${WT}" && . The briefs and the repository's notes name Windows paths and tools: use the commands given here instead. There is no WSL (GCC is the local compiler), no PowerShell, no pluginval and no Serena here. What only Windows or macOS can show is left out and named in your report.` : `WHERE: everything happens in ${WT}, a git worktree on the branch ${BRANCH} with its own build tree. Use ${WT.replace(/\//g, '\\')}\\ paths for Read / Edit / Write / Grep / Glob. The shell does not stay there: start every command with  cd "${WT}" &&  (or use  git -C "${WT}" ). Never edit, stage or build anything under ${MAIN}.`}`

const RULES = `RULES:
- One heavy job at a time. Every long command runs in the FOREGROUND (Bash timeout 600000), output redirected to a log under ${LOG_ROOT}/, then read the end of that log. A build that hits the timeout is run again with the same command: it carries on where it stopped. Never run_in_background, never sleep or poll, never a disk-wide search. When the tool itself moves a command to the background at its time limit, wait for it with  timeout 590 tail --pid=<its pid> -f /dev/null  and never start it a second time. Never anything that stops or restarts WSL: the user works in it.
- New files with the Write tool, no heredocs. Helper scripts in Node.js. One git operation per command. Commit messages through a file and  git -C "${WT}" commit -F <file> . Never amend, never push, never git add -A, never reset a commit away. When a commit hook blocks, fix what it names; never work around it. Before a commit run  node tools/gen-symbols.js ,  node tools/gen-repo-map.js  and  node tools/gen-specs-index.js  when you added, renamed or removed a type or a file, and commit what changed with it.
- Thresholds in a brief are final. Never relax one, weaken an assertion, shrink a workload or hide a test to get green. Nothing is removed (control, parameter, preset, feature) unless the brief says so and the user ruled on it. A recorded ruling is final.
- Zero compiler warnings. An incremental build prints a file's warnings only once: fix them the moment you see them.
- A red test your change cannot reach: run that one case by name once. Green alone and a wall-clock assertion = load, say so. Red alone = yours to fix. Never call a failure "pre-existing" and move on.
- OPEN QUESTIONS. Every ruling the plan asks for is recorded in fix-plan.md and in the start command's output. A question they leave open: take the recommended answer when it stays within the recorded rulings, and name it in deviations. Would the sound or a control differ from a ruling, or something be removed: block the task with the question and your recommended answer, and go on with the others.
- BLOCK-RATE ROWS: plugins/vorago/tests/block_rate_baseline.txt only shrinks: NEVER add a row, change a bar, a rate, a block size or a scenario. A listed row that now passes is removed in the commit of its task. A row about block sizes, reconfiguration or state that a fix turns red is a defect of the fix. A row against 44.1 kHz ("rate") that a fix turns red: first make sure that the fix does the same thing in physical units at every rate (times, frequencies, random draws per second, smoothing), and repair it when it does not. When the fix is right and the row only shows an older difference between the rates that was hidden before, leave it red and unlisted, name it in rate_rows with its numbers, and leave that one test case out of your gate run with a further ~"<case name>" in the filter, reported as such: whether the row may be listed is the user's decision, and it has not been made for Vorago.
- FACTORY PRESETS: a fix that changes the sound of the presets does not correct them one by one unless its brief says so; T4.7 (presets too close to each other) and T4.8 (loudness) do that near the end. A preset gate that a fix turns red (distinctness, level) is reported with its numbers and is a problem of this batch only when the brief asks for it; otherwise treat it like a rate row.
- TEST CASES THAT WAIT FOR THE USER, left out of the gate filter: ${KNOWN_RED.length ? KNOWN_RED.join(', ') : 'none'}. Never edit, hide or retag these cases. Any other red test is yours to fix.
- SHARED FILES: a shared file is every file outside plugins/vorago/ and ${AUDIT}/. Two other sessions fix Ruinae and Seraphis at the same time on branches of their own, and their work is merged between batches. They know that this batch edits: ${ANNOUNCED.length ? ANNOUNCED.join(', ') : 'nothing shared'}. Another shared file may be edited when a fix clearly needs it, with the smallest possible change; name it with the function in outside_record. OFF LIMITS, because another session is editing them now: ${OFF_LIMITS.length ? OFF_LIMITS.join(', ') : 'nothing'}, and always plugins/gradus/, plugins/ruinae/, plugins/seraphis/src/, tools/audit-fix-progress.js and the other fix workflows; a task that cannot do without one of them is blocked with that reason. Never message another session: the main loop does that.`

const setupPrompt = CLOUD ? `${CONTEXT}

You check that the container is ready. Change nothing.
1.  git branch --show-current  prints ${BRANCH};  git ls-files tools/audit-fix-progress.js ${AUDIT}/fix-plan.md  prints both. Uncommitted files are an interrupted batch's work: leave them as they are, they are no problem.
2. ${BUILD_DIR}/CMakeCache.txt and build/linux-tidy/compile_commands.json exist.
3.  mkdir -p ${LOG_ROOT}  and  ${CMAKE} --build ${BUILD_DIR} --config Release --target vorago_tests Vorago vorago_preset_generator validator -- ${BUILD_ARGS}  > ${LOG_ROOT}/setup-build.log 2>&1  ends without errors.

${RULES}` : `${CONTEXT}

You prepare the worktree. Keep to the steps; change nothing else.
1. In the main checkout:  git -C "${MAIN}" ls-tree --name-only HEAD tools/audit-fix-progress.js ${AUDIT}/fix-plan.md  must print both. If not: ready=false, problem "the plan is not committed in the main checkout", stop.
2.  git -C "${MAIN}" worktree list . If ${WT} is not in it: create f:/wt, then  git -C "${MAIN}" worktree add -b ${BRANCH} "${WT}" HEAD  (when the branch ${BRANCH} exists already:  git -C "${MAIN}" worktree add "${WT}" ${BRANCH} ). If it is listed, leave its branch, its commits and its uncommitted files exactly as they are: an interrupted batch continues from them. It must be on the branch ${BRANCH}; otherwise ready=false.
3.  git -C "${WT}" submodule update --init --recursive
4. CONFIGURE, only when ${WT}/${BUILD_DIR}/CMakeCache.txt is missing or does not hold both VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF and VSTWORK_INSTALL_PRESETS:BOOL=OFF:  cd "${WT}" && ${CMAKE} --preset windows-x64-release -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF  . Both must be OFF: this build never writes a system folder.
5. BUILD, only when step 2 or 4 created something:  cd "${WT}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target vorago_tests Vorago -- ${BUILD_ARGS}  > ${LOG_ROOT}/setup-build.log 2>&1  . Zero errors.
6. COMPILE DATABASE for clang-tidy, only when ${WT}/build/windows-ninja/compile_commands.json is missing: configure the ninja preset as .claude/skills/clang-tidy-setup/SKILL.md describes, with the same two options OFF.

${RULES}`

const startCommand = `${PROGRESS} start ${AUDIT}${ONLY ? ` --tasks ${ONLY.join(',')}` : ''}`

const testsPrompt = feedback => `${CONTEXT}

YOU WRITE THE FAILING TESTS OF THE NEXT BATCH. You do not fix anything.

1. Run  ${startCommand}  . It opens the next batch, or returns the unfinished one ("resumed": true), and prints the task records, the user's rulings, the base commit and, per task, what is still missing. "finished": true: return finished=true and stop. "ok": false: return started=false with its problems verbatim and stop.
   Resumed: carry on where the record stops. Tests that are recorded as seen failing and committed (tests_commit is set, no finding without a recorded test) are finished: change nothing, return red_ok=true. Uncommitted files are an interrupted agent's work: read them with git status and git diff, and use what is sound.
2. Read the brief of every task of the batch, whole: ${WT}/${AUDIT}/tasks/<task>.md . Read no other briefs. In ${WT}/${AUDIT}/fix-plan.md read only the section "## Flags".
3. Write the tests of ALL tasks of the batch. The section "## 1. Failing test" of a brief names the TEST_CASE, its tags and its file; use exactly those. Where it says to write one yourself, derive it from the finding's Problem and Evidence. Every finding id needs at least one test; one test may cover two findings when it asserts both. Assert the audible result (pitch, level, time, steps in the signal) where the brief does not name a value to read, not internals. A defect in a shared DSP header gets its test in dsp/tests/unit/<layer>/, or in the Vorago tests when the brief says so. Register new files in the CMakeLists.txt of the test target, in the style of its neighbours, and wrap them for the unity build (node tools/wrap-test-unity.js --write <file>).
   - A test that calls a function which does not exist yet needs an empty stub, or the build of all five tasks breaks: add the declaration with a body that changes no behaviour, nothing more, and name it in notes.
   - The tasks of a batch can build on each other. Each test must fail because of ITS defect, on the code as it is now, and must still be right when the other fixes of the batch are in.
   - A test that passes on the unchanged code is allowed in two cases only, recorded with "passes_before" and the reason: the finding turns out to be wrong (refuted: show the numbers), or there is no defect in code to show (a correction of a comment or the manual; the test then checks the statement). Try hard to make a confirmed finding fail before you call it refuted.
4. Before the build, check every new or changed test file for compile errors, which takes seconds:  cd "${WT}" && node tools/check-portability.js <file> <file> ...
5. Write ${LOG_ROOT}/cases.json : [{ "task": "T1.1", "findings": ["VOR-001"], "exe": "vorago_tests", "name": "<exact TEST_CASE name>" }, ...]. A check that is a Node script has "node": ["tools/x.js", "--arg"] in place of exe and name. Then run  ${PROGRESS} red ${AUDIT} --cases ${LOG_ROOT}/cases.json --out ${LOG_ROOT}/build  . It builds the test programs, runs each test and records the failure.
6. Read the evidence it prints for EVERY test: the failing assertion must show the defect the brief describes. A wrong set-up, a crash in the test or a value that is wrong for another reason is not a red test: correct it and run red again (only the corrected cases need to be in the file). Repeat until the command exits 0.
7. Commit the tests, the CMake lines, the stubs and ${AUDIT}/progress.json in one commit: "test(vorago): audit batch <N>, failing tests for <task ids>", with one body line per test.

${RULES}${NOTE}${feedback ? `\n\nAN EARLIER AGENT DID NOT FINISH THIS STEP: ${feedback}` : ''}`

// The gate of a batch, both for the implementer and for the closing agent.
const gateCommand = (t, dir) => `cd "${WT}" && node tools/run-gate.js ${CLOUD ? `--bin ${BUILD_DIR}/bin/Release --workers 4 --wallclock-workers 1 ` : ""}--base ${t.base} --filter ${GATE_FILTER} --out ${LOG_ROOT}/batch${t.batch}/${dir} <test programs>`

const fixPrompt = (t, round, feedback) => `${CONTEXT}

YOU MAKE THE FIXES OF BATCH ${t.batch}: ${t.tasks.join(', ')}. Its tests are written, committed and seen failing.${t.notes ? ` Their author says: ${t.notes}` : ''}

1. Run  ${PROGRESS} start ${AUDIT}  : it prints the open batch with the task records, the user's rulings and, per task, what is missing and which commits exist.${round ? '' : ' A task that has its fix commit already is finished by an earlier run: leave it.'}
${round ? `2. THIS IS ROUND ${round + 1}. The batch came back with these problems:\n${feedback}\n   A task without a fix commit is still to do: its whole brief, the fix, its own commit, as in steps 3 and 4. Uncommitted changes are the last agent's: read them with git diff and finish or discard them file by file. Repair each one at its cause, in a commit "fix(vorago): audit <task>, follow-up: <what>" that names the task it belongs to. Read the brief of each task you touch. Then steps 5 to 7.` : `2. Work through the tasks in the order printed. For each one read its brief whole (${WT}/${AUDIT}/tasks/<task>.md), then the code around its anchors (search for the quoted code; line numbers have moved, also by your own earlier fixes). Read "## Flags" in ${WT}/${AUDIT}/fix-plan.md once.`}
3. ${round ? 'For every repair' : 'Per task'}: make the fix the brief describes and the ruling allows, inside the functions its record names ("+" = you only add lines there). A small edit elsewhere that the fix clearly needs is allowed: report it in outside_record. Check the callers of every function whose behaviour or signature changes (Serena find_referencing_symbols when it is there, otherwise Grep; the header and the .cpp are queried separately). The DSP is shared: the sound of Seraphis and of every other plugin stays as it is unless the brief or a ruling says otherwise (a switch that is off by default is the usual way), every consumer of a changed header is listed, and a change of its sound is reported with numbers. Audio-thread code allocates nothing and locks nothing. Add the CHANGELOG line (plugins/vorago/CHANGELOG.md; the other plugin's too when its behaviour changes).
4. NO BUILD BETWEEN TWO FIXES. Check for compile errors instead, in seconds:  cd "${WT}" && node tools/check-portability.js <changed .cpp> <one .cpp that includes each changed header> . Then commit this task alone: "fix(vorago): audit <task>, <title, shortened to fit 72 characters>", with one body line per finding id. One commit holds one task, and only its files. The separate commits are what makes a failure traceable.
   Exceptions: a task that changes tools/vorago_preset_generator.cpp or tools/vorago_preset_defs.h builds and runs the generator ( ${CMAKE} --build ${BUILD_DIR} --config Release --target generate_vorago_presets -- ${BUILD_ARGS} ) so that its presets are in its commit; never edit a .vstpreset by hand. The generator built with GCC can change floats of every preset in the last bit: restore each preset that has no other change ( git -C "${WT}" checkout -- <file> ). If a fix cannot be judged without running it, build and say why in deviations.
   A test is changed only when it is wrong, never to fit the code, in a commit of its own "test(vorago): <why>"; the reviewer sees every test that changed after it was red.
5. After the last fix:  ${PROGRESS} green ${AUDIT} --out ${LOG_ROOT}/build  . It builds the test programs and runs every test of the batch. Then the other Vorago and DSP tests:  ${gateCommand(t, 'gate')}  with the test programs vorago_tests and every dsp_..._tests that  ${PROGRESS} status ${AUDIT}  lists under "suites" (build those first). Leave the test programs of other plugins and pluginval to the closing agent. Then clang-tidy, now and not at the end, because a repair after the slow tests makes them run again: per target the batch touches (vorago, dsp, shared, generators, and another plugin whose files it changed)  cd "${WT}" && ${TIDY} ${t.base}  .${CLOUD ? ' Run  cmake build/linux-tidy  first when the batch added files.' : ''}  Its suggested spelling must also compile with MSVC and Apple clang: a std::array or std::vector iterator is a pointer in none or only some of them, so never "auto *const" for one. ${TIDY_SCOPE}
6. FAILURES: read the failing assertion against the commits of this batch and repair. If the cause is unclear, take out one fix at a time, newest first, without committing:  git -C "${WT}" revert --no-commit <sha> , build, run the failing case by name, then put everything back with  git -C "${WT}" restore --source=HEAD --staged --worktree -- . ":(exclude)${AUDIT}/progress.json"  (your checkout is clean before you start this). Repairs are commits "fix(vorago): audit <task>, follow-up: <what>". Collect several repairs before you build again.
7. Finish with green on a clean checkout, exit 0: only a run on committed code counts.
A TASK THAT CANNOT BE FINISHED (a threshold that cannot be met, a question only the user can answer): git revert its commit, tag its test cases [.][parked] in a commit "test(vorago): park <task>", then  ${PROGRESS} block ${AUDIT} --task <task> --reason "<the question or the measured numbers, and your recommended answer>"  ; do the same for tasks of this batch the command says need it. This is the only case in which a test may be hidden. The rest of the batch goes on.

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
   e. a changed shared function whose callers are not covered (quick check: grep -rlw <name> over dsp/ and plugins/); a sound of Seraphis or another plugin that changes without a ruling;
   f. an allocation, lock, exception or I/O on the audio thread; a macOS fast-math trap (std::isnan, infinity constants, a truncating cast of musical time); a saved state that older versions or older presets cannot load;
   g. an obligation of a flag that was not met (PRESET-IMPACT is measured later, by the closing agent); a missing CHANGELOG line;
   h. a commit for old clang-tidy findings that changes an assertion or the behaviour, and a NOLINT without a reason that holds.
   Report what is wrong, not what you would have written differently. What the briefs leave outside this batch and only the user can decide is no problem of the batch: it goes into decisions, never into problems, because every problem costs a repair round.

The implementer reported, round by round:
${JSON.stringify(fixes, null, 1)}`

const closePrompt = (t, rateRows) => `${CONTEXT}

You CLOSE batch ${t.batch} (${t.tasks.join(', ')}; base ${t.base}): the slow checks, once. You repair nothing: a red result goes back to the implementer with enough evidence to repair it without running anything again. Run ALL steps even when one is red, so that everything comes back at once.

1.  ${PROGRESS} status ${AUDIT}  prints "suites": the test programs this batch can reach.
${t.preset_impact ? `2. PRESET PROBE, prepared before the build so that one build serves both: copy ${AUDIT}/probes/audit_audibility.cpp.txt to plugins/vorago/tests/audit/audit_audibility.cpp, and add it as the LAST of the vorago_tests sources in plugins/vorago/tests/CMakeLists.txt. Its cases are hidden and it is never committed. A call in it that this batch's fixes changed is adapted in the copy.` : '2. (No preset probe: no task of this batch changes a preset.)'}
3. BUILD:  cd "${WT}" && ${CMAKE} --build ${BUILD_DIR} --config Release --target <suites> Vorago <bundles> -- ${BUILD_ARGS}  > ${LOG_ROOT}/batch${t.batch}/close-build.log 2>&1  (<bundles>: the plugin of every other plugin test program in "suites", e.g. Seraphis for seraphis_tests, Ruinae for ruinae_tests; none when there is no such program). Then  node tools/check-build-warnings.js <that log>  : zero warnings.
4. GATE, in one run with every suite. A GREEN RESULT IS FINAL: when this folder already holds a green gate log of this batch, run again only the suites that a commit after that log can reach ( node tools/affected-tests.js --base <newest commit that log tested>  shows them; a change in tools/*.sh, tools/*.js or .claude/ reaches no suite), and give every other suite to step 9 as  --skip-suite "<suite>=green at <commit> in <log>; later commits change only <files>" . Never do that for a suite that was not green or that a later commit reaches. The command:  ${gateCommand(t, 'close')}  > ${LOG_ROOT}/batch${t.batch}/gate.log 2>&1 .${rateRows.length ? ` The implementer reports block-rate rows that wait for the user: ${rateRows.join('; ')} . Leave exactly the test cases of these rows out of the gate with a further ~"<case name>" each, run each of them once by name, and give in preset_table or problems what fails in them: a failing row that is not in this list is a problem.` : ''} When dsp_systems_tests ran:  git -C "${WT}" checkout -- <changed files under specs/profundum-*/evidence/> .${KNOWN_RED.length ? ` Then run each known red case once by name (${KNOWN_RED.join(', ')}) and report its result with the numbers it prints; another failing assertion than the recorded ones is a problem.` : ''}
${CLOUD ? `5. VALIDATOR (pluginval does not exist here):  ${BUILD_DIR}/bin/Release/validator ${BUILD_DIR}/VST3/Release/Vorago.vst3  > ${LOG_ROOT}/batch${t.batch}/validator.log 2>&1 ; the same for every other bundle you built, into validator-<plugin>.log. The result line must say 0 tests failed. Report it in the field pluginval, as the validator's.` : `5. PLUGINVAL:  ${MAIN}/tools/pluginval.exe --strictness-level 5 --validate "${WT}/${BUILD_DIR}/VST3/Release/Vorago.vst3"  > ${LOG_ROOT}/batch${t.batch}/pluginval.log 2>&1 ; the same for every other bundle you built, into pluginval-<plugin>.log. The exit code is the verdict.`}
6. CLANG-TIDY, per target the batch touches (vorago, dsp, shared, generators, and another plugin whose files it changed):  cd "${WT}" && ${TIDY} ${t.base}  . It analyzes what the batch changed. ${CLOUD ? 'When new files are missing from its database:  cmake build/linux-tidy  once.' : 'Reconfigure the ninja preset once when new files are missing from its database.'} Zero errors, zero warnings (findings in the probe file do not count). ${TIDY_SCOPE}
7. GENERATED FILES:  node tools/gen-repo-map.js --check ,  node tools/gen-symbols.js --check ,  node tools/gen-specs-index.js --check  (run them after the probe file is gone).
${t.preset_impact ? `8. PRESET TABLE. D = ${LOG_ROOT}/presets/batch${t.batch} (new and empty). Run  VORAGO_AUDIT_OUT=D VORAGO_AUDIT_PART=A VORAGO_AUDIT_THREADS=4 ${BUILD_DIR}/bin/Release/vorago_tests${CLOUD ? '' : '.exe'} "AuditAudibility run"  alone, nothing beside it; then copy ${AUDIT}/probes/audit_audibility.js.txt to D/analyze.js and run  node D/analyze.js D , which writes D/audit_audibility-A-presets.csv . BEFORE = that file in the newest earlier folder ${LOG_ROOT}/presets/batch<M>/ ; when there is none, the newest ${AUDIT}/probes/after-batch<M>-presets.csv ; when there is none of these either, the audit's own ${AUDIT}/probes/audit_audibility-A-presets.csv . Compare per preset and note set (low, fifth), with a small Node script in ${LOG_ROOT}/ . List every preset in which a column moved by more than the probe's own audible step, before -> after, and the task of this batch that explains it: klate_db 1 dB, peak_db 1.5 dB, t10_s 1, t40_s 1, tail_s 1, corr 0.1, lev_move_db 0.5, cent_move_st 0.5, centroid_hz 6 %, mono_loss_db 1, hot_share 0.05, above150_rel_db 3 dB. Give the number of presets that moved by less. A change no task explains is a problem. The probe does not show pitch or noise character: name the presets whose pitch or noise a task moves from the task's own tests. Copy the csv to ${AUDIT}/probes/after-batch${t.batch}-presets.csv and commit it with progress.json in step 9 (the container is temporary, and the next batch compares with it). Then remove plugins/vorago/tests/audit/ and restore the file with  git -C "${WT}" checkout -- plugins/vorago/tests/CMakeLists.txt . After the probe file is gone, build vorago_tests once more and check that log for warnings too: a probe file can change how test files are grouped for the compiler, so a -Warray-bounds warning seen only in the build with the probe does not count, and one in this build does.` : '8. preset_table: "not measured: no PRESET-IMPACT task".'}
9. When everything is green and  git -C "${WT}" status --porcelain  shows nothing but ${AUDIT}/progress.json${t.preset_impact ? ' and the copied preset table' : ''}:  ${PROGRESS} close ${AUDIT} --gate ${LOG_ROOT}/batch${t.batch}/gate.log ${CLOUD ? '--validator' : '--pluginval'} ${LOG_ROOT}/batch${t.batch}/${CLOUD ? 'validator' : 'pluginval'}.log  . It checks the logs itself and refuses when a task is open or a suite is not covered: then return closed=false with its problems. For a suite that does not exist on this machine, too, add  --skip-suite "<suite>=<reason>"  and report it. After it exits 0, commit ${AUDIT}/progress.json : "chore(vorago): audit batch ${t.batch} closed".

${RULES}`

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
    decisions = [...new Set([...decisions, ...(review.decisions || [])])]
    problems = [...review.open, ...review.problems]
    if (!problems.length && !review.all_done) problems = ['the status command does not call every task done']
    if (problems.length) continue
    const close = await ask(closePrompt(t, fixes.flatMap(f => f.rate_rows)), `close:${tag}`, 'Close', 'sonnet', CLOSE_SCHEMA)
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
    blocked: r.fixes.flatMap(f => f.blocked),
    passes_before: t.passes_before,
    commits: r.fixes.flatMap(f => f.commits),
    rounds: r.rounds,
    decisions: r.decisions,
    rate_rows: r.fixes.flatMap(f => f.rate_rows),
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
