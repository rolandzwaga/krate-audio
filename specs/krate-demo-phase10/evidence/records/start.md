# Phase 10 start record (T001)

## Phase base: fc2b66d8e0495b356982066add6099ccbc2021e2

(Main loop, 2026-12-19: moved from bc26ea02 to the T001 name-check ruling commit fc2b66d8, as Phase 9 did; nothing
but tasks.md T001 changed between them.)

Branch `feat/krate-demo`; HEAD commit `bc26ea020 docs(krate-demo): phase 10 spec, plan and tasks (execution engine)`
(`git rev-parse HEAD`).

## Starting status

`git status --porcelain=v1 --untracked-files=all` from the repository root (empty output: the tree is clean; the phase
artifacts `spec.md`, `plan.md`, `tasks.md` are committed in the phase base):

```
```

## Rulings

Sources: `specs/krate-demo-phase10/plan.md` §12 "Rulings 2026-12-19" (:1397-1401) and open questions (:1403-1408);
`specs/krate-demo-phase10/spec.md` Clarifications, Session 2026-12-19 (:1357-1383, no Q1-Q6 entry beyond the plan's).

| Question | Recorded | Source |
|---|---|---|
| Q1 (an error outside every expected set) | Ruled 2026-12-19: the alternative, a new DS6 name `engine_defect`, never retried, ends the segment, exit 4. Already folded into T012 and T040 (tasks.md precondition 1, :49-50; spec.md :303, :317). Not a stop. | plan.md:1397-1399 |
| Q2 (`version_mismatch` mid-run) | default (`host_failed(killed)`, true outcome kept in the host-session record; `refused` → `crashed`) | plan.md:1399 ("Q2 and Q5 keep their defaults") |
| Q3 (PD3 `HostSessionOptions.onEvent`) | default (the hook is added) | plan.md:1399 ("Q3: the `onEvent` hook is allowed") |
| Q4 (PD1 grid at 44.1 kHz) | default (accept the grid loss, log the margin used) | plan.md:1399-1400 |
| Q5 (`audibleWindowMs` name) | default (keep both names, comment each, never import the limit into the engine) | plan.md:1399 |
| Q6 (PD19 `uploads[]`) | default (record the summary without `uploadId` and the transition numbers; DS12's list unchanged) | plan.md:1400-1401 |

No ruling other than the defaults precondition 1 already folds in.

## Tools

| Tool | Command | Result |
|---|---|---|
| Node | `node --version` | `v24.23.0` |
| Ajv | `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` | `8.20.0` (plan §5: required 8.20.0, met) |
| FFmpeg (not required by any agent task; lane C10 only) | `where ffmpeg` | `C:\Users\scab\AppData\Local\Microsoft\WinGet\Links\ffmpeg.exe` |

## Phase tree

- `ls build`: `windows-ninja`, `windows-x64-debug`, `windows-x64-release`.
- `build/krate-demo-probes/CMakeCache.txt`: does not exist (`ls: cannot access ...`). T023 configures it.
- `apps/krate-demo/src/engine/` at the phase base: `compile.ts`, `errors.ts`, `failure.ts`, `index.ts`.

## Name check

Command, from `apps/krate-demo`:

```
grep -rnwE "RunControl|RunJournal|runEngine|readRunConfiguration|readLockState|takeLock|removeLock|recoverStale|lockHeldLine|processPidProbe|readRunRecord|parseRunEvent|newRunId|attemptIdOf|openSession|runAttempt|runSegmentWithRetries|resolveStartValues|restingValue|cutPieces|gridMs|fireClearAndPanic|cleanupAttempt|classifyCaptureCategory|classifyHostOutcome|retryClassOf|runExitCode|CAPTURE_CATEGORY_CLASS|readExecutionLog|writeExecutionLog|deterministicView|compareDeterministicViews|deterministicViewExclusions|DETERMINISTIC_VIEW_EXCLUSIONS|nodeEngineFs|executionAjv|runRunCommand|renderRunReport|progressLine|readlineLines|processSignals|compiledFrom|recordValidation|EngineFs|RunEvent|ExecutionLog|SegmentFailure|SessionHandle|RunContext|TakeHandle|EntryApplier|writeFileAtomic|validatorFor|RunRecord|audibleIntervals" src tests
```

Output:

```
src/capture/controller.ts:218:  for (const interval of content.audibleIntervals) {
src/capture/controller.ts:778:      wav: wav.ok ? { ok: true, analysis: analyseWav(wav.wav, c, range, content.audibleIntervals) }
src/capture/controller.ts:849:      audibleIntervals: measured?.content.audibleIntervals ?? [],
src/capture/types.ts:52:  readonly audibleIntervals: readonly { readonly startSample: number; readonly endSample: number }[];
src/capture/verify.ts:100:  readonly audibleIntervals: TakeContent['audibleIntervals'];
src/capture/verify.ts:467: * are the process configuration's; every sample is finite. With a non-empty `audibleIntervals`: at least one 50 ms
src/capture/verify.ts:479:  const audible = f.audibleIntervals.length > 0;
src/capture/wav.ts:173:  audibleIntervals: TakeContent['audibleIntervals'],
src/capture/wav.ts:204:    intervalWindows: audibleIntervals.map((interval) => tile(wav, interval, windowFrames, floorDbfs)),
src/cli/validate.ts:46:async function writeFileAtomic(target: string, text: string): Promise<void> {
src/cli/validate.ts:117:    await writeFileAtomic(reportFile, serializeReport(report));
src/host/adapter.ts:141:interface RunRecord {
src/host/adapter.ts:177:  readonly #runs: RunRecord[] = [];
src/project/manifest.ts:289:export async function writeFileAtomic(target: string, bytes: string | Uint8Array, fsOps: FsOps): Promise<void> {
src/project/manifest.ts:309:  await writeFileAtomic(path.join(projectDir, MANIFEST_FILE), serializeManifest(written), fsOps);
src/project/schema.ts:17:function validatorFor(name: string): ValidateFunction {
src/project/schema.ts:32:  const validate = validatorFor(name);
tests/capture-real/capture-lane-env.ts:89:  readonly audibleIntervals: readonly { readonly startMs: number; readonly endMs: number }[];
tests/capture-real/capture-lane-env.ts:205:    audibleIntervals: arr(c.audibleIntervals, `${cw}.audibleIntervals`).map((a, i) => {
tests/capture-real/capture-lane-env.ts:206:      const w = `${cw}.audibleIntervals[${String(i)}]`;
tests/capture-real/capture-lane-env.ts:366:    audibleIntervals: plugin.content.audibleIntervals.map((a) => ({ startSample: at(a.startMs), endSample: at(a.endMs) })),
tests/helpers/capture-frames.ts:332:    audibleIntervals: [],
tests/host-real/host-real.test.ts:199:async function openSession(root: string, name: string, overrides: SetupOverrides = {}): Promise<Session> {
tests/host-real/host-real.test.ts:535:    const session = await openSession(temp.path, 'sc004');
tests/host-real/host-real.test.ts:555:    const session = await openSession(temp.path, 'b13');
tests/host-real/host-real.test.ts:580:    const session = await openSession(temp.path, 'sc046');
tests/host-real/host-real.test.ts:594:    const a = await openSession(temp.path, 'sc047-a', { presetMap });
tests/host-real/host-real.test.ts:626:    const b = await openSession(temp.path, 'sc047-b');
tests/host-real/host-real.test.ts:643:    const session = await openSession(temp.path, 'sc049');
tests/host-real/host-real.test.ts:685:    const session = await openSession(temp.path, 'sc023-abort');
tests/host-real/host-real.test.ts:707:    const session = await openSession(temp.path, 'sc023-crash');
tests/host-real/host-real.test.ts:728:    const session = await openSession(temp.path, 'fr087');
tests/unit/capture-audio.test.ts:2:// FR-046, the 2026-12-18 ruling on an empty `audibleIntervals`). Synthetic float WAVs written by
tests/unit/capture-audio.test.ts:41:/** Reads `file` and builds the take's facts with `audibleIntervals`. */
tests/unit/capture-audio.test.ts:42:async function factsFor(file: string, audibleIntervals: TakeContent['audibleIntervals'],
tests/unit/capture-audio.test.ts:46:    ? { ok: true, analysis: analyseWav(read.wav, base.configuration, base.content, audibleIntervals) }
tests/unit/capture-audio.test.ts:48:  return { ...base, audibleIntervals, audio: { wav, expectedFrames: expected.frames ?? FRAMES,
tests/unit/capture-audio.test.ts:130:describe('SC-002 an empty audibleIntervals: structure only (ruling 2026-12-18)', () => {
tests/unit/capture-controller.test.ts:292:  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
tests/unit/capture-controller.test.ts:514:      contentOf(started, { audibleIntervals: [{ startSample: s - 10, endSample: s + RATE }] }),
tests/unit/capture-failure.test.ts:208:  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
tests/unit/capture-notifications.test.ts:272:  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
tests/unit/capture-paths.test.ts:273:  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
tests/unit/capture-region.test.ts:299:  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
tests/unit/capture-takes.test.ts:314:  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
tests/unit/capture-takes.test.ts:447:      audibleIntervals: [{ startSample: s + RATE, endSample: s + 3 * RATE }],
tests/unit/capture-takes.test.ts:479:      audibleIntervals: [{ startSample: start + RATE, endSample: start + 3 * RATE }],
tests/unit/host-plugin-info.test.ts:80:  async function openSession(display = { value: 0.25, valueString: '-12.0 dB' }): Promise<{ host: HostAdapter; core: FakeHostCore }> {
tests/unit/host-plugin-info.test.ts:117:    const { host } = await openSession();
tests/unit/host-plugin-info.test.ts:122:    const { host, core } = await openSession();
tests/unit/host-plugin-info.test.ts:131:    const { host, core } = await openSession();
tests/unit/metadata-display.test.ts:129:  async function openSession(script: Script = {}): Promise<{ host: HostAdapter; core: FakeHostCore }> {
tests/unit/metadata-display.test.ts:190:    const { host, core } = await openSession();
tests/unit/metadata-display.test.ts:209:    const { host, core } = await openSession({ onSet: restartOnGain });
tests/unit/metadata-display.test.ts:228:    const { host, core } = await openSession({
tests/unit/metadata-display.test.ts:248:    const { host, core } = await openSession({
tests/unit/metadata-display.test.ts:262:    const { host } = await openSession({
tests/unit/metadata-display.test.ts:282:    const { host, core } = await openSession({
tests/unit/metadata-display.test.ts:298:    const { host } = await openSession({
tests/unit/metadata-display.test.ts:315:    const { host, core } = await openSession();
tests/unit/presentation-adapter.test.ts:89:  async function openSession(extra: { readonly seeds?: readonly SeedFile[]; readonly zoomSeed?: ZoomSeedDescriptor } = {}): Promise<{
tests/unit/presentation-adapter.test.ts:124:    const { host } = await openSession();
tests/unit/presentation-adapter.test.ts:131:    const { host, core } = await openSession();
tests/unit/presentation-adapter.test.ts:141:    const { host, core } = await openSession();
tests/unit/presentation-adapter.test.ts:155:    const { host } = await openSession();
tests/unit/presentation-adapter.test.ts:161:    const { host, core } = await openSession({ seeds: [ZOOM_SEED], zoomSeed: ZOOM });
```

### Accepted hits (tasks.md T001 step 4, :299-303)

- `writeFileAtomic`: `src/project/manifest.ts:289` (exported, a different module) and `src/cli/validate.ts:46`
  (private; T041 removes it).
- `validatorFor`: `src/project/schema.ts:17` (private).
- `RunRecord`: `src/host/adapter.ts:141` (private interface).
- `audibleIntervals` as a member name in `src/capture/` and `tests/capture-real/`.

### Hits accepted by the main-loop ruling 2026-12-19 (tasks.md T001 step 4)

1. **`openSession`, four file-local (non-exported) test helper functions**, a name T040 exports from
   `src/engine/segment.ts`:
   - `tests/host-real/host-real.test.ts:199` (opt-in suite, never in the gate)
   - `tests/unit/host-plugin-info.test.ts:80` (nested in a `describe`)
   - `tests/unit/metadata-display.test.ts:129` (nested in a `describe`)
   - `tests/unit/presentation-adapter.test.ts:89` (nested in a `describe`)
   None of the four files imports from `src/engine/` (`grep -n engine ... | grep -i import`: no output), and each name is
   scoped to its own file or block, so none collides with T040's export in TypeScript; but tasks.md T001 step 4 does not
   list them, so the rule is to stop.
2. **`audibleIntervals` as a member or parameter name outside `src/capture/` and `tests/capture-real/`:**
   `tests/helpers/capture-frames.ts:332` (object member), `tests/unit/capture-audio.test.ts:2`, `:41` (comments), `:42`
   (a function parameter), `:46`, `:48` (its uses), `:130` (a `describe` title), and object members at
   `tests/unit/capture-controller.test.ts:292`, `:514`, `tests/unit/capture-failure.test.ts:208`,
   `tests/unit/capture-notifications.test.ts:272`, `tests/unit/capture-paths.test.ts:273`,
   `tests/unit/capture-region.test.ts:299`, `tests/unit/capture-takes.test.ts:314`, `:447`, `:479`. These are the same
   kind as the accepted hit (the `TakeContent.audibleIntervals` member, `src/capture/types.ts:52`), in capture test
   files, not a second top-level declaration of `audibleIntervals` (which T013 exports from `src/engine/pieces.ts`).

Verdict: clean. Main-loop ruling 2026-12-19 (commit fc2b66d8, tasks.md T001 step 4): hits 1 and 2 are accepted as
module-scoped overlaps; no file both imports the engine export and declares the local name, so nothing is renamed.

## Date

2026-12-19 (record written 2026-12-19T11:48:18Z).
