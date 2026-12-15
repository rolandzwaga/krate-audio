# Tasks: Krate Demo Phase 1: Host-Control Spike and Decision Record

**Spec:** `specs/krate-demo-phase1/spec.md` (clarified 2026-12-13, CQ1 to CQ8) · **Plan:** `specs/krate-demo-phase1/plan.md`
(PD1 to PD16, §1 to §13)
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 1 (`### Phase 1: Host-Control Spike and Decision Record`); Decisions
S1, Q1, Q2, Q3, Q5, Q7, Q12, Q15.
**Base:** `feat/krate-demo` at `35e99b85`. Untracked at start: `specs/krate-demo-phase1/`.
**Status:** DRAFT task list, 2026-12-13. Nothing implemented.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks in parallel: every task in it creates or edits only files
  no other task of the group touches, and none of them edits a shared or pre-existing file. Every other group is
  **sequential**: its tasks run one after another in the order listed.
- Each task section is the executor's authoritative instruction: the files, the failing test to write first (file,
  test name, assertions), the implementation, and the lane that verifies it. Where the plan already holds a table or a
  signature block, the task names the exact `plan.md` section, and that section is binding for the task. A task never
  changes an FR or an SC.
- Canonical order: **failing test → implement → zero warnings → tests pass.** "Red first" means the test was run and
  failed for the stated reason before the implementation existed; the task's notes say so. The exemption is a
  **probe** (spike C++ under `apps/krate-demo/probes/host-spike/`, and the probe programs `run-headless.mjs`,
  `ipc-probe.mjs`, `obs-probe.mjs`, `ffmpeg-probe.mjs`): its section states the question, the measurement and the
  numbered `P1-NN` entry it feeds. Probe code is still zero-warning code (plan §7: "The spike has no unit tests. Its
  behaviour is judged by the probe records against the SC bars").
- Never commit, never push, never trigger CI. Those are the user's steps.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`: [`krate_demo_host_spike`]. `test_targets`: EMPTY. `plugins_touched`: EMPTY.**
  - This phase adds no C++ test executable (plan §7, §8: "Phase 1 adds no C++ test executable ... `tools/run-gate.js`
    has nothing to shard"). It changes no plugin (FR-080).
  - The spike target `krate_demo_host_spike` exists **only** in the probe tree `build/krate-demo-probes`, configured
    with `-DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON` (FR-009, CQ8). The build stage runs with `args.build_tree` naming that
    tree and its configure command (user ruling, plan review 2026-12-13), so the workflow's native gate builds the
    spike there and never configures `build/windows-x64-release`. If a gate's build line names
    `build/windows-x64-release` for the spike, stop: SC-001 would fail.
  - Tasks T001, T002, T040, T051 and T054 still build the spike themselves, in the probe tree only; the gate is the
    independent check of the same build.
  - `tools/check-portability.js` is not run in this phase (DS3; the build stage runs with `args.portability: false`).
    The closing gate adds `tools/lint-odr.js`.
- The orchestrator gate lane skips this phase: there is no `apps/krate-demo/package.json` (FR-081), and probe scripts
  are not part of that lane (`krate-demo-phase.js:620`, `:630`). So **each task runs its own lane** (below), and the
  integration group runs the whole sweep once.
- **No scan-root extension in this phase.** The first C++ test executable under `apps/krate-demo/` comes in Phase 3 or
  5 (plan §8). `tools/affected-tests.js:46`, `tools/tidy-changed-files.js:38` and `tools/header-consumers.js` stay as
  they are, and no target is added to `tools/run-clang-tidy.ps1` / `.sh` (DS3).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence (FR-080, FR-081, SC-006).** The only paths that change:
   - root `CMakeLists.txt` (the one block of T001);
   - `apps/krate-demo/probes/**`;
   - `specs/krate-demo/**`;
   - `specs/krate-demo-phase1/evidence/**`.

   Nothing under `plugins/`, `dsp/`, `tests/`, `extern/`, `tools/` or `.github/`. No `package.json`,
   `package-lock.json`, `tsconfig.json` or `node_modules` anywhere under `apps/krate-demo/`. No `npm install`.
2. **Node built-ins only** (FR-081). Probe modules are ES modules (`.mjs`). Lane scripts are CommonJS `.js` (plan
   §3.10). Tests use `node:test` and `node:assert/strict`. Node is v24.23.0 on this box (`node --version`).
3. **Never touch the user's real setup.**
   - A plugin is loaded only by explicit path, `build/windows-x64-release/VST3/Release/Profundum.vst3`. That bundle
     exists: 5,228,544 bytes, mtime 2026-12-13 13:42, read this session.
   - Every spike start goes through `launch-env.mjs` `makeLaunchEnv`: a redirected, marker-guarded `APPDATA` (PD10).
   - Tests write only under `fs.mkdtemp(path.join(os.tmpdir(), '<prefix>-'))` and remove it in `t.after` /
     `finally`. Media goes to `F:/tmp/krate-demo-probes/`.
   - **Never** configure or build `build/windows-x64-release` (FR-009). Never build a plugin bundle target. Never run
     pluginval, `tools/gen-screenshots.js`, a recorder, clang-tidy or `tools/run-cpu-tests.js`. Never run
     `tools/clean-test-output.js` during the phase: it clears all of `F:\tmp`, media included (plan R8).
4. **No window, no person, no recorder in an agent run.** Agents run the spike headless only. `run-headless.mjs`
   refuses a step file with `"mode":"window"` or a `pause` step before it spawns anything (plan §3.4).
5. **No input injection, no AI, no non-local network** (FR-014, FR-082). The checks of T025 and T027 enforce this over
   `apps/krate-demo/probes/` and over the `.js` / `.mjs` / `.json` files of `specs/krate-demo-phase1/evidence/`.
   - A URL may appear only inside a comment. The exceptions are `127.0.0.1` and `localhost`.
   - Test fixtures that must contain forbidden text build it from fragments, so no forbidden literal sits in any
     scanned source: `'Send' + 'Input('`, `'https:' + '//example.org'`, `'open' + 'ai'`.
   - A check's own pattern table is written so it does not match itself. Use regex alternations, or names built from
     fragments.
6. **No plugin knowledge in spike C++** (FR-005, SC-007, plan §3.8):
   - no Profundum class ID text;
   - no covered ID (`0|1|100|105|420|1001|1002`) as a literal argument of `setParamNormalized`, `getParamNormalized`,
     `addParameterData`, `getParamStringByValue` or `getParameterInfo`;
   - **never initialise a `ParamID` variable with a numeric literal** (`ParamID id = 0` is a hit). Use
     `Steinberg::Vst::kNoParamId`, or the value parsed from JSON;
   - no `steps/` or `wait_for_user` text in `host-spike/src/` code.
7. **Windows guard (PD12).** Every spike `.cpp` wraps its whole body, includes included, in
   `#if defined(_WIN32)` ... `#endif`. Headers need no guard: only those `.cpp` files include them.
8. **Zero warnings.**
   - C++: `node tools/check-build-warnings.js <log>` exits 0 (usage: `tools/check-build-warnings.js:22`). A warning in
     an SDK sample TU is silenced on `krate_demo_spike_sdk_glue` only, with a one-line reason (FR-003).
   - Node: no `Warning:`, `DeprecationWarning` or `ExperimentalWarning` line in the output.
9. **ODR (FR-004).** Only the names of plan §11 are added. A task that needs any other class or struct name first runs
   `grep -rlE "(class|struct|using) <Name>\b" dsp plugins tools tests apps extern/vst3sdk/public.sdk
   extern/vst3sdk/pluginterfaces extern/vst3sdk/base extern/vst3sdk/vstgui4/vstgui/lib --include=*.h --include=*.hpp
   --include=*.cpp` and quotes the result in its notes. `ScheduleEntry` is taken (plan §11).
10. **Load.**
    - One heavy job at a time. Builds run with `-- -m:2 /nr:false`.
    - Any command that can exceed 270 s starts detached, with output to a log under `F:/tmp/krate-demo-probes/`. The
      task waits in calls of at most 270 s and reads only the log's last line between waits.
    - Headless probe jobs run at most 4 at a time (PD13).
11. **Timing figures from agent runs are "provisional, not cited"** (FR-022, FR-060). Only lane L5 supplies the figures
    of P1-02 and P1-20.
12. **Records** (DS4):
    - Text goes under `specs/krate-demo/probes/records/P1-NN/`, each file at most 1 MB.
    - Media and big logs go under `F:/tmp/krate-demo-probes/P1-NN/`. The record names each one's path, size and
      SHA-256.
    - Numbers are copied from the JSON records, never paraphrased (plan §3.9).

### Lanes (referenced by every task)

| Lane | Commands | Pass |
|---|---|---|
| **L-NODE** | `node --check <each new or changed .mjs/.js>`; then the task's own tests, `node --test "<its test files>"` (quoted paths). In a [P] group, add `--test-skip-pattern="real tree"`: a whole-tree scan is only meaningful once every file exists. `--test-skip-pattern` is listed by `node --help` on v24.23.0 (read this session). | every `node --check` exits 0; `# fail 0`; no Node warning line |
| **L-NODE-ALL** | `node --test "apps/krate-demo/probes/analysis/*.test.mjs" "apps/krate-demo/probes/checks/*.test.mjs" "apps/krate-demo/probes/driver/*.test.mjs" "apps/krate-demo/probes/capture/*.test.mjs" "apps/krate-demo/probes/ipc/*.test.mjs" "specs/krate-demo-phase1/evidence/*.test.js"`. One command with quoted globs: Node runs the files in parallel (plan §7), and Node v24 does not take a bare directory (SC-002). | `# fail 0`; no warning line |
| **L-SPIKE** | Probe tree only (plan §3.1, PD11). First configure (T001), detached: `"/c/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe" > F:/tmp/krate-demo-probes/configure-spike.log 2>&1`. Build: `"/c/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host_spike -- -m:2 /nr:false > F:/tmp/krate-demo-probes/build-spike.log 2>&1`, then `node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike.log`. | configure exit 0; build exit 0; warnings check exit 0 |
| **L-HEADLESS** | `node apps/krate-demo/probes/driver/run-headless.mjs --jobs 4 > F:/tmp/krate-demo-probes/run-headless.log 2>&1` (detached) | exit 0; one summary line per job; no failed functional bar |
| **L-MAIN** | Lanes no agent runs (the main loop runs them at close, after asking the user): L0 to L5, CI, records close. Each is a script under `specs/krate-demo-phase1/evidence/` with an entry in `evidence/lanes.md`. | its record exists; the compliance row stays `pending-lane` until then |

`-DGIT_EXECUTABLE` is added because a reconfigure on this box can fail on a stale git path (memory note
`reference_cmake_stale_git_executable.md`). It changes no build option, and SC-030's comparison passes it to both
trees alike.

---

## Dependency overview

```
G1 (seq)  T001 CMake gate + spike skeleton builds → T002 spike interface freeze builds → T003 scan lib, README → T004 record/lane skeletons
G2 [P]    T010-T016 spike modules (C++, no build) · T017-T022 analysis · T023-T024 driver · T025-T028 checks
          · T029-T030 capture helpers · T031-T032 step files · T033 lane-common · T034-T038 documentation entries
G3 (seq)  T040 compile + zero warnings + smoke runs + L-NODE-ALL (no real-tree cases)
G4 [P]    T041 run-headless · T042 ipc-probe · T043 obs-probe · T044 ffmpeg-probe · T045-T050 lane scripts L0-L5
G5 (seq)  T051 headless probe lane + records → T052 SC-030 local configure comparison → T053 results.md / hosting.md assembly
G6 (seq)  T054 SC-001 clean build evidence → T055 sweep, checks, dry runs, SC-006, repo lints → T056 lanes.md, PENDING-CI, close list
```

The largest group, G2, holds 29 independent tasks.

---

## G1 — Foundation (sequential)

### T001 — Root CMake gate, spike CMake file, compiling skeleton, probe-tree configure and first build

**Files:** `CMakeLists.txt` (root, one inserted block); `apps/krate-demo/probes/host-spike/CMakeLists.txt`; the 15
`.cpp` files under `apps/krate-demo/probes/host-spike/src/`: `spike_app.cpp`, `spike_options.cpp`,
`module_path_guard.cpp`, `thread_log.cpp`, `spike_plug_provider.cpp`, `logging_component_handler.cpp`,
`plugin_session.cpp`, `process_loop.cpp`, `wav_writer.cpp`, `ui_dispatcher.cpp`, `spike_window_controller.cpp`,
`client_capture.cpp`, `rpc_server.cpp`, `rpc_channels.cpp`, `rpc_methods.cpp`.
**FR / SC:** FR-001, FR-002, FR-003, FR-009, PD1, PD2, PD11, PD12; prepares SC-001 and SC-030.
**Probe task** (build scaffolding for the spike, which has no unit test).

1. **Root edit (FR-002).** Insert plan §3.1's block verbatim after the `endif()` that closes the
   `VSTWORK_BUILD_KRATE_RENDER` block. Read this session: the `option(...)` is at root `CMakeLists.txt:1235`, the
   `if` at :1237 and the `endif()` at :1239. The new block goes before the `# MSVC + Ninja` banner at :1241-1242. Nothing else in the root file changes. Re-read the lines before editing: they may have moved.
2. **Spike CMake file.** Write it as plan §3.1 gives it, with these additions:
   - link `bcrypt` on the executable (SHA-256 through Windows CNG; T015 and T016 need it; the plan names no
     implementation, see "Points for the user");
   - if the link reports unresolved IIDs, add the SDK's
     `public.sdk/samples/vst-hosting/editorhost/source/usediids.cpp` to the glue library, with a one-line reason;
   - remove `shcore` if the linker does not need it (plan §3.1);
   - if the link reports an entry-point error, use `/ENTRY:wWinMainCRTStartup` with a one-line comment (plan §3.1).

   There is no `add_dependencies`, no plugin / `KrateDSP` / `KratePluginsShared` target, no `POST_BUILD` and no
   `install()` (FR-001).
3. **Stubs.** Each `.cpp` is `#if defined(_WIN32)` / `#endif` with nothing inside, except `spike_app.cpp`, which
   compiles a minimal application inside the guard:
   - `namespace KrateDemo::Probe { class SpikeApp final : public Steinberg::Vst::EditorHost::IApplication { ... }; }`
     (`IApplication` is `editorhost/source/platform/iapplication.h:30-36`);
   - `init` calls `Steinberg::Vst::EditorHost::IPlatform::instance().quit()`, and `terminate` is empty;
   - `static Steinberg::Vst::EditorHost::AppInit gInit(std::make_unique<KrateDemo::Probe::SpikeApp>());`, as
     `editorhost.cpp:48` does (`AppInit`: `platform/appinit.h:29-35`).
4. **Configure and build** (L-SPIKE).
   - `mkdir -p F:/tmp/krate-demo-probes` first.
   - The first configure pays every FetchContent download (plan R11). Run it detached, and record its wall clock in
     the notes.
5. **Smoke.** Run `build/krate-demo-probes/bin/Release/krate_demo_host_spike.exe` (take the path from the build log if
   it differs). It must exit on its own within 5 s with code 0 and show no window. If `quit()` before the loop does not
   end it, post the quit from inside the loop instead, and say so in the notes.

**Lane:** L-SPIKE.
**Done when:**
- configure and build exit 0, and `check-build-warnings.js` exits 0;
- `grep -E "(Iterum|Disrumpo|Ruinae|Innexus|Gradus|Membrum|Seraphis|Vorago|Profundum)\.vcxproj|KrateDSP|KratePluginsShared" F:/tmp/krate-demo-probes/build-spike.log`
  prints nothing;
- the smoke exit code is 0;
- `grep VSTWORK_BUILD_KRATE_DEMO_PROBES build/windows-x64-release/CMakeCache.txt` prints nothing, or only `:BOOL=OFF`.

### T002 — Spike interface freeze: every header, stub bodies, build

**Files:** create `apps/krate-demo/probes/host-spike/src/{spike_app,spike_options,module_path_guard,thread_log,spike_plug_provider,logging_component_handler,plugin_session,process_loop,wav_writer,ui_dispatcher,spike_window_controller,client_capture,rpc_server,rpc_channels}.h`
and `spsc_queue.h`. Edit the 15 `.cpp` stubs of T001.
**FR / SC:** FR-004, FR-005, FR-007; prepares all spike FRs.
**Probe task.**

This task fixes every **public** declaration, so the seven parallel C++ tasks of G2 compile against one interface.
Rules:
- namespace `KrateDemo::Probe`;
- every name is from plan §11's table (FR-004);
- headers include SDK headers by their `public.sdk/...`, `pluginterfaces/...` and `base/...` paths, and never a path
  under `plugins/` or `dsp/` (SC-007);
- every function gets a stub body in its `.cpp` that compiles: it returns a default value, or throws
  `std::logic_error("not implemented: <name>")` where no default makes sense;
- after G2, a header's public part changes only by T040, and only to fix a compile error.

Binding declarations:
- `spike_options.h`: plan §3.2.2 verbatim.
- `module_path_guard.h`: plan §3.2.4 verbatim, plus `[[nodiscard]] std::vector<std::wstring> systemVst3Roots(std::vector<std::string>& skippedVars);`
  (the three roots of FR-011, each resolved; an unset variable is skipped and named).
- `spsc_queue.h`: `template <class T, std::size_t N> class SpscQueue` with `N` a power of two,
  `bool push(const T&) noexcept`, `bool pop(T&) noexcept` and `std::size_t sizeApprox() const noexcept`. Header-only,
  lock-free (atomics with acquire / release), no allocation after construction.
- `thread_log.h`:
  - `struct AudioRecord { uint32_t entryIndex; int64_t baseSample; int64_t scheduledSample; int64_t appliedSample; uint64_t block; int64_t startNs; };`
  - `struct BlockTiming { uint64_t block; int64_t scheduledNs; int64_t startNs; int64_t endNs; };`
  - `class ThreadLog` with:
    - `explicit ThreadLog(const std::filesystem::path& jsonl)`;
    - `static void nameThisThread(const char* name)`;
    - `static const char* threadName() noexcept`;
    - `static int64_t nowNs() noexcept` (raw `steady_clock` ns, FR-008);
    - `void line(std::string_view event, const nlohmann::json& fields)` (never on the audio thread);
    - `bool pushAudioRecord(const AudioRecord&) noexcept` and `bool pushBlockTiming(const BlockTiming&) noexcept`
      (audio thread);
    - `void drainAudioRings()` (writer thread);
    - `uint64_t droppedRecords() const noexcept`.
- `wav_writer.h`: `class WavWriter` with:
  - `WavWriter(const std::filesystem::path&, uint32_t sampleRate, uint16_t channels)`;
  - `void append(const float* left, const float* right, std::size_t frames)`;
  - `void finalize()`;
  - `uint64_t frames() const noexcept`.
- `ui_dispatcher.h`: `class UiDispatcher` with:
  - `UiDispatcher()`, constructed on the UI thread;
  - `void post(std::function<void()> fn)`, from any thread except audio;
  - `bool isUiThread() const noexcept`.
- `rpc_channels.h`:
  - `class Channel { public: virtual ~Channel() = default; virtual bool readLine(std::string& out) = 0; virtual void writeLine(std::string_view line) = 0; };`
  - `class StdoutGuard` with `StdoutGuard(bool on, const std::filesystem::path& strayFile)`,
    `void* protocolHandle() const noexcept` and `uint64_t divertedBytes() const`;
  - `class StdioChannel : public Channel` with `explicit StdioChannel(void* protocolHandle)`;
  - `class SocketChannel : public Channel` with `SocketChannel()` (WSAStartup, bind, listen),
    `uint16_t port() const noexcept` and `void acceptOne()`.
- `rpc_server.h`:
  - `struct RpcError { int code; std::string message; nlohmann::json data; };`
  - `class Reply` (copyable): `void result(nlohmann::json)` and `void error(const RpcError&)`, callable once, from any
    thread;
  - `class RpcServer` with:
    - `enum class On : uint8_t { Ipc, Ui }`;
    - `using Handler = std::function<void(const nlohmann::json& params, Reply reply)>`;
    - `RpcServer(Channel&, UiDispatcher&, ThreadLog&, int probeVersion)`;
    - `void addMethod(std::string name, On where, Handler)`;
    - `void notify(std::string_view method, const nlohmann::json& params)`;
    - `void runOnIpcThread()`, the read loop;
    - `void stopReading()`.
- `spike_plug_provider.h`:
  - `class LoggingConnectionProxy : public Steinberg::Vst::ConnectionProxy`, which overrides `notify`
    (`connectionproxy.h:37`) and takes `(Steinberg::Vst::IConnectionPoint* src, ThreadLog&, const char* direction)`;
  - `class SpikePlugProvider : public Steinberg::Vst::PlugProvider` (constructor `plugprovider.h:44`), with
    `bool initializeWithLogging(ThreadLog&)` (PD3: calls `initialize()` (`:47`), then `disconnectComponents()` (`:72`),
    then connects two `LoggingConnectionProxy` objects in place of `componentCP` / `controllerCP` (`:83-84`)).
- `logging_component_handler.h`: `class LoggingComponentHandler : public Steinberg::Vst::IComponentHandler` (refcounted,
  `DECLARE_FUNKNOWN_METHODS`) with:
  - `struct Call { std::string call; Steinberg::Vst::ParamID id; double value; int32_t flags; std::string thread; int64_t ns; };`
  - `using PerformEditSink = std::function<void(Steinberg::Vst::ParamID, double)>;`
  - `void setPerformEditSink(PerformEditSink)`;
  - `std::vector<Call> takeCalls()`.
- `plugin_session.h`: plan §3.2.6 verbatim. Constructor:
  `PluginSession(ThreadLog&, LoggingComponentHandler&, Steinberg::Vst::HostApplication&)`. Add
  `Steinberg::Vst::IComponent* component()`, `Steinberg::Vst::IAudioProcessor* processor()` and
  `Steinberg::Vst::IEditController* controller()`.
- `process_loop.h`: plan §3.2.5 verbatim. Add:
  - `struct Stats { uint64_t blocks; uint64_t samples; uint64_t wavFrames; bool ringOverflow; uint64_t lateBlocks; int64_t currentSample; int64_t lastLatenessNs; };`
  - `struct AppliedPoint { uint64_t block; int64_t sample; };`
  - `std::optional<AppliedPoint> waitApplied(uint64_t ticket, std::chrono::milliseconds timeout)`. `queueParam`
    returns the ticket through an out-parameter overload, so `set_parameter` can wait for its block (plan §3.3
    table).
- `spike_window_controller.h`:
  - `class SpikeWindowController : public Steinberg::Vst::EditorHost::IWindowController, public Steinberg::IPlugFrame`
    (`platform/iwindow.h:85`; `editorhost.cpp:51-89` is the model);
  - `struct ScaleCall { float value; Steinberg::tresult result; int32_t widthBefore, heightBefore, widthAfter, heightAfter; };`
  - `class EditorSession` with:
    - `nlohmann::json open(Steinberg::Vst::IEditController&, const std::string& title)`;
    - `nlohmann::json close()`;
    - `nlohmann::json info() const`;
    - `nlohmann::json contentScale(float factor)`;
    - `void* hwnd() const noexcept`;
    - `bool isOpen() const noexcept`;
    - `const std::vector<ScaleCall>& scaleCalls() const`.
- `client_capture.h`:
  - `struct CaptureResult { int width; int height; double contentScale; std::string sha256; };`
  - `CaptureResult captureClientArea(void* hwnd, const std::filesystem::path& bmpPath, double contentScale);`
    (throws `RpcError{-32016,...}`);
  - `std::string sha256Hex(std::span<const uint8_t>)`;
  - `std::string sha256File(const std::filesystem::path&)`.
- `spike_app.h`:
  - `enum class ExitCode : int { Ok = 0, Usage = 2, PathRefused = 3, ModuleNotFound = 4, Internal = 5, NotProbeAppData = 6 };`
  - `inline constexpr unsigned long kSimulatedCrashCode = 0xC0DE0001ul;`
  - `struct SpikeContext`: references or pointers to `SpikeOptions`, `ThreadLog`, `UiDispatcher`, `RpcServer`,
    `PluginSession`, `ProcessLoop` (nullable until `process_start`), `EditorSession`, `StdoutGuard`, the probe root,
    and `HostApplication`;
  - `void registerRpcMethods(RpcServer&, SpikeContext&);`, implemented in `rpc_methods.cpp`;
  - `class SpikeApp final : public Steinberg::Vst::EditorHost::IApplication`.

Keep T001's `gInit` and quit-only `init` until T016 replaces them.

**Lane:** L-SPIKE build (incremental), then the T001 smoke run again. In the notes, quote the plan §11 grep rerun for
every name, and any name added (ODR, rule 9).
**Done when:** build exit 0, warnings check exit 0, smoke exit 0, and every header above exists with the listed
declarations.

### T003 — Shared scanner library and the probes README

**Files:** `apps/krate-demo/probes/checks/lib/scan.mjs`, `apps/krate-demo/probes/checks/scan.test.mjs`,
`apps/krate-demo/probes/README.md`.
**FR / SC:** shared by FR-014, FR-072, FR-082, SC-002, SC-007 (plan §3.8 "`lib/scan.mjs`").

**Failing test first:** `checks/scan.test.mjs`, written and run red (module absent):
- `stripComments('a // x\nb', 'js') === 'a \nb'`;
- C++ `/* x */` removed, and a line count preserved (newlines kept);
- a `//` inside a string literal is kept (`"http:" + "//x"` text unchanged);
- `'#'` lines kept;
- `walk(root, { exts })` on an `fs.mkdtemp` tree returns the matching files sorted, skips `node_modules`, and throws
  `Error(/node_modules must not exist/)` when one is found under a scan root (plan §3.8: "which must not exist");
- `scanFiles({ repoRoot, roots, exts })` yields `{ relPath, text, code }`, with `code` the comment-stripped text, and
  `relPath` with forward slashes.

**Implementation:** `export function stripComments(text, lang /* 'js' | 'cpp' | 'json' | 'cmake' */)`. It walks a
small state machine over strings (`'`, `"`, `` ` ``, raw C++ strings not needed), `//` and `/* */` comments, and `#`
comments for CMake. Also export `walk` and `scanFiles` as tested. Node built-ins only.

**README.md:** what each probe is (one line per directory of plan §2), how to run the agent lanes (L-NODE-ALL,
L-HEADLESS), that window lanes are run by the user through `specs/krate-demo-phase1/evidence/lanes.md`, and the
sentence "Probe code: never shipped; Phase 5 rewrites it test-first." The README holds no URL outside a fenced comment
(not scanned, `.md`, but keep the rule).
**Lane:** L-NODE on `checks/scan.test.mjs`.

### T004 — Record, decision and lanes skeletons

**Files:** `specs/krate-demo/probes/results.md`, `specs/krate-demo/decisions/hosting.md`,
`specs/krate-demo-phase1/evidence/lanes.md`.
**FR / SC:** FR-070, FR-071, FR-074 (layout only). **No test:** these are documents. T028's parser is written against
the exact layout below, which is binding for T028, T034 to T038, T051, T053 and T056.

- **`results.md`.** Heading `# Krate Demo probe results`. Then one paragraph naming the layout and `check-records.mjs`.
  Then the 25 entries of FR-070's table in order. Each entry:
  ```
  ### P1-NN — <Subject from FR-070's table>
  - **Question:** <R-ids / ruling, from FR-070's table and the R-table>
  - **Procedure:** pending: <producer>
  - **Environment:** commit SHA: pending; module: pending; class ID: pending; plugin version: pending; Windows build: pending; tools: pending
  - **Records:** pending: <producer>
  - **Result:** pending: <producer>
  - **Answer:** pending: <producer>
  ```
  - A field value may continue on lines indented by two spaces. It ends at the next `- **<Field>:**` line or `### `
    heading.
  - `<producer>` is the task or lane that fills the entry:
    - T051: P1-01, P1-03, P1-07, P1-08, P1-10, P1-11, P1-12, P1-22;
    - T051 + L5: P1-02, P1-20;
    - T051 + L1: P1-04, P1-06, P1-21;
    - L1: P1-13, P1-23;
    - L2: P1-05, P1-14, P1-17, P1-18;
    - L3: P1-15;
    - L4: P1-19;
    - T034 (+ L2 item 2): P1-09;
    - T035: P1-16;
    - T036: P1-25;
    - T037 + T038: P1-24.
- **`hosting.md`.** Heading `# Hosting decision record — Krate Demo Phase 1`. Then:
  - `## Criteria (plan §7.1)`: a table with the header `| Criterion | Option A: dedicated host | Option B: REAPER | Option B: Carla |`
    and these rows, in this order, with every cell `pending`:
    1. VST3 support and licensing;
    2. Cross-platform support;
    3. Parameter automation / control access;
    4. MIDI injection;
    5. Plugin state / preset loading;
    6. Audio routing and capture;
    7. Window management;
    8. Headless or unattended operation;
    9. Stability and maintainability;
    10. Ease of automated testing;
    11. Addendum: invoke the Presentation API;
    12. In-process extension (FR-084).

    Rows 1 to 11 are the roadmap's comparison table (`Krate-demo-roadmap.md`, section "Phase 1 replaces this table",
    lines 393-406, read this session).
  - `## Research questions`: one `### R<n>` per R1 to R10, R14, R15, R26, R27, each body `pending`.
  - `## Rulings`: one `### Q<n>` per Q1, Q2, Q3, Q5, Q12, Q15, each with `**Verdict:** pending` and
    `**Evidence:** pending`. Q1 adds `**Mechanism:** pending`, used only for "open for the user".
  - `## Assumptions D1 to D4`: one line each, `pending`.
- **`lanes.md`.** Heading `# Krate Demo Phase 1 — lanes that need the user`. One `## <Lane>` section per lane L0, L1,
  L2, L3, L4, L5, CI, and "Records close (main loop, after the lanes)". Each has the bullet fields **SCs**, **The user
  first**, **Command**, **Record**, filled from plan §10's table and the spec's "Lanes that need the user", plus
  `**Script status:** pending (T045-T050)`. T056 completes the file.

**Lane:** none (documents). Self-check: `grep -c "^### P1-" specs/krate-demo/probes/results.md` prints 25.

---

## G2 — Parallel build-out [P] (every task creates or edits only its own files; no C++ build in this group)

The C++ tasks T010 to T016 write code against T002's headers. They do **not** build (the group runs in parallel);
T040 compiles them all and fixes what does not compile. A C++ task may add **private** members to the header of the
module it owns, but may not change a public declaration of T002. Every C++ task obeys rules 6, 7 and 9 and the thread
table of plan §3.2.1. The audio thread (inside `ProcessLoop` only) allocates nothing, locks nothing, throws nothing and
does no I/O.

### T010 [P] — Options and the module-path guard

**Files:** `host-spike/src/spike_options.{h,cpp}`, `host-spike/src/module_path_guard.{h,cpp}` (all under
`apps/krate-demo/probes/`).
**FR / SC:** FR-005, FR-010, FR-011; feeds SC-005 and P1-01. **Probe task.**
- **Question:** does the spike refuse every path under the three system VST3 roots, after resolving links, before it
  loads anything?
- **Measurement:** T051's refusal job (SC-005).

**Implementation:**
- `parseOptions` per plan §3.2.2:
  - flags `--module`, `--uid` (32 hex digits, as `editorhost.cpp:243-248`), `--mode headless|window`,
    `--transport stdio|socket`, `--log`, `--stdout-guard on|off`, `--probe-version`, `--title`;
  - `--module` and `--log` are required;
  - an unknown flag or a bad value sets `error` and returns `nullopt`.
- `resolveFinalPath` and `checkModulePath` per plan §3.2.4, with these details:
  - `GetFullPathNameW`; then `CreateFileW(... FILE_FLAG_BACKUP_SEMANTICS ...)`; then
    `GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED | VOLUME_NAME_DOS)`; then strip `\\?\`;
  - on a failure of the handle path, use the lexical form and set `resolution: lexical` (plan R4);
  - compare with `CompareStringOrdinal(..., TRUE)`;
  - a match is the root itself or `root + L'\\'` as a prefix, never a bare string prefix (`...\VST3Other` is not
    under `...\VST3`).
- `systemVst3Roots` reads `LOCALAPPDATA` (+ `\Programs\Common\VST3`), `CommonProgramFiles` (+ `\VST3`) and
  `CommonProgramFiles(x86)` (+ `\VST3`) from the environment at start (FR-011), and resolves them the same way.
- Docs cited in a comment: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfinalpathnamebyhandlew
  (plan §1.2).

**Lane:** compile and warnings in T040; behaviour in T051 (SC-005).

### T011 [P] — Lock-free queue, thread log, WAV writer

**Files:** `host-spike/src/spsc_queue.h`, `host-spike/src/thread_log.{h,cpp}`, `host-spike/src/wav_writer.{h,cpp}`.
**FR / SC:** FR-021, FR-022, FR-024; feeds P1-02, P1-03, P1-07, P1-08. **Probe task.**
- **Question:** is every block and every scheduled entry logged with its thread, and is the WAV complete and
  well-formed?
- **Measurement:** T051 (WAV frames = blocks × 256; the `applied` lines).

**Implementation:**
- **`SpscQueue`:** a ring of `N` slots with `std::atomic<size_t>` head and tail, `alignas(64)`.
- **`ThreadLog`:**
  - one JSON object per line (JSONL), mutex-guarded, flushed per line;
  - every line has `ns` (decimal string of `nowNs()`), `thread`, `tid` (`GetCurrentThreadId`) and `event`, plus the
    fields;
  - `nameThisThread` stores a `thread_local` name and calls `SetThreadDescription`;
  - two `SpscQueue` rings, `AudioRecord` (65536) and `BlockTiming` (65536). A full ring increments a dropped counter
    and never blocks;
  - `drainAudioRings` writes `applied` lines (every field of `AudioRecord`) and `block` lines (scheduled, start and
    end ns, and `latenessNs`, marked `"provisional": true`).
- **`WavWriter`** per plan §3.2.5 "WAV":
  - RIFF/WAVE, `fmt ` with format tag 3 (`WAVE_FORMAT_IEEE_FLOAT`, `mmreg.h:2110` per plan §1.2), 2 channels,
    48000 Hz, 32 bits, block align 8, a `fact` chunk (frame count) and `data`;
  - sizes are written as 0 and patched in `finalize()` (RIFF, `fact`, `data`);
  - interleaves left and right on `append`, on the writer thread only.

**Lane:** compile and warnings in T040; behaviour in T051.

### T012 [P] — UI dispatcher, JSON-RPC server, channels and the stdout guard

**Files:** `host-spike/src/ui_dispatcher.{h,cpp}`, `host-spike/src/rpc_server.{h,cpp}`,
`host-spike/src/rpc_channels.{h,cpp}`.
**FR / SC:** FR-007, FR-060, FR-061, FR-062, FR-064, PD5, PD9; feeds P1-20, P1-21. **Probe task.**
- **Question:** do stdio and a `127.0.0.1` socket carry newline-delimited JSON-RPC cleanly, with a version check at the
  spike's end, and does a UI hop use a `WM_APP` message, never an input message?
- **Measurement:** T051 (`ipc-probe.mjs` functional, stdout and version modes); L5 timings.

**Implementation:**
- **`UiDispatcher`** (PD5):
  - a message-only window (`CreateWindowExW` with parent `HWND_MESSAGE`);
  - a mutex-guarded `std::deque<std::function<void()>>`;
  - `post` pushes, then `PostMessageW(hwnd, WM_APP + 1, 0, 0)`;
  - the window procedure drains the deque on `WM_APP + 1`;
  - two producers (ipc, writer); the audio thread never calls it.
- **`RpcServer`** per plan §3.3:
  - framing: one object per line, UTF-8;
  - `"probe"` must equal the server's version, else error -32001 `probe version mismatch` (the spike keeps running);
  - the errors -32700, -32600, -32601 and -32602 are plan §3.3's;
  - an `On::Ipc` handler runs on the ipc thread, and an `On::Ui` handler is posted through `UiDispatcher`;
  - `Reply` writes under a write mutex. Every reply carries `"probe": <server version>` (so `--probe-version 2`
    stamps 2, FR-062);
  - a `ready` notification helper;
  - no C++ exception crosses a thread entry: handlers are wrapped and an exception becomes a -32603 reply with the
    message.
- **`StdoutGuard`** per plan §3.2.8:
  - duplicate `STD_OUTPUT_HANDLE` as the protocol handle;
  - with `on`, `SetStdHandle(STD_OUTPUT_HANDLE, strayFile)` and `_dup2(_open_osfhandle(..), 1)`;
  - `divertedBytes` reads the stray file's size.
- **`StdioChannel`:** `ReadFile` on `STD_INPUT_HANDLE` into a line buffer, and `WriteFile` on the protocol handle.
- **`SocketChannel`:**
  - `WSAStartup(MAKEWORD(2,2))`, checking `wVersion == 0x0202`; else log and exit with code 5 (plan §3.2.8);
  - `bind` to `127.0.0.1:0` only, `listen(1)`, `getsockname` for the port, and `accept` once;
  - `WSACleanup` in the destructor.
- Docs in comments: `SetStdHandle`, `_dup2`, `WSAStartup` (URLs of plan §3.2.8), and the message-only windows page
  (PD5).

**Lane:** compile and warnings in T040; behaviour in T040 smoke and T051.

### T013 [P] — Plug provider with logging proxies, the logging component handler, the plugin session

**Files:** `host-spike/src/spike_plug_provider.{h,cpp}`, `host-spike/src/logging_component_handler.{h,cpp}`,
`host-spike/src/plugin_session.{h,cpp}`.
**FR / SC:** FR-020, FR-021, FR-030, FR-031 (checks 1, 5, 6 support), FR-032, FR-040 to FR-043, PD3; feeds P1-01,
P1-03, P1-06, P1-10, P1-11, P1-12. **Probe task.**
- **Question:** which calls does a host need for setup, readback, state transfer, presets and reset, and on which
  thread?
- **Measurement:** T051 (P1-01, P1-03, P1-10 to P1-12).

**Implementation:**
- **`SpikePlugProvider::initializeWithLogging`:** PD3 exactly. `LoggingConnectionProxy::notify` logs the message ID,
  direction and thread, then calls `ConnectionProxy::notify`. Its off-UI-thread discard (`connectionproxy.cpp:71-77`)
  is unchanged and logged.
- **`LoggingComponentHandler`:**
  - logs every `beginEdit`, `performEdit`, `endEdit`, `restartComponent` (flags) and `setDirty` / `requestOpenEditor`
    if queried;
  - `performEdit` on the UI thread calls the sink, which T016 wires to `ProcessLoop::queueParam` with
    `toController=false` (FR-031 check 5);
  - on another thread it is logged and refused (`kResultFalse`), never queued (plan §3.2.5 "parameter queue").
- **`PluginSession`** per plan §3.2.6:
  - **`load`:** `VST3::Hosting::Module::create` (`module.h:160`), then the class pick, then
    `initializeWithLogging`, then FR-020 steps 1 to 5, each a `SetupCall` with its `tresult` and thread. It reads
    `paramCount` and every `ParameterInfo`. It finds the controller CID through the factory class info. It reads
    `moduleInfoPath` if `Contents/Resources/moduleinfo.json` exists. Errors become `RpcError` (-32012 with
    `{call, tresult}`; exit code 4 cases are left to T016).
  - **`freshReadback`:** a second controller from `factory.createInstance<IEditController>(controllerCid)`,
    `initialize(&hostApp)`, `setComponentState`, `getParamNormalized` per ID, `terminate()`. Never connected, never
    given a handler.
  - **`getState` / `setState`:** through `Steinberg::MemoryStream`. `setState(bytes, true)` also calls the controller's
    `setComponentState` and logs that transfer (FR-043).
  - **`loadPreset`:** `FileStream::open(utf8, "rb")` (`vstpresetfile.h:216`), then
    `PresetFile::loadPreset(stream, FUID::fromTUID(cid), component, controller)` (`vstpresetfile.h:186`). It records
    the return value and the calls seen.
  - **`recreate`:** plan §3.2.6, the process-loop part done by the caller.
  - **`paramInfo`:** `nullopt` for an unknown ID (edge case "Unknown parameter ID", error -32011 in T016).
  - **`terminate`:** releases the provider (FR-015 step 6).
- No covered ID literal anywhere (rule 6).

**Lane:** compile and warnings in T040; behaviour in T051.

### T014 [P] — The device-free process loop

**Files:** `host-spike/src/process_loop.{h,cpp}`.
**FR / SC:** FR-007, FR-015 (steps 1 to 4), FR-022, FR-023, FR-024, FR-030, FR-031 check 6, FR-035, FR-036, PD7, PD8,
PD15; feeds P1-02, P1-03, P1-04 (check 2), P1-07, P1-08, P1-11, SC-032. **Probe task.**
- **Question:** does a paced, device-free loop apply every scheduled point and note at exactly its scheduled sample,
  pass the stated `ProcessContext`, and write a gap-free WAV?
- **Measurement:** T051 (SC-010, SC-012, SC-032); L5 lateness.

**Implementation:** plan §3.2.5 in full. These bullets of it are binding:
- **Pacing**
  - `CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)` (PD8, docs
    URL in a comment).
  - Block `k`'s time is `t0 + k * 256 * 1'000'000'000 / 48'000`, computed in `int64_t`.
  - A late block runs at once, and nothing is skipped.
- **Buffers**
  - `HostProcessData::prepare(component, 256, kSample32)`; outputs bus 0, stereo.
  - Input `ParameterChanges` with `setMaxParameters(paramCount)`, and an output `ParameterChanges`.
  - `EventList` with `setMaxSize(512)`.
  - At most 5 points per parameter per block. `uploadSchedule` refuses more with -32015 (`parameterchanges.cpp:26`,
    `:32`).
- **`ProcessContext`** (FR-023): every field of plan §3.2.5. `projectTimeMusic` is computed from the integer sample
  count. Block 0 and the last block are logged in full (`context` lines).
- **Schedule**
  - Anchored or relative base (PD15), with error -32015 for a past entry or anchor, or one that is not a multiple of
    256.
  - Ownership hand-off through `pending_` (`std::atomic<TimedSchedule*>`) and `retired_` (`SpscQueue<TimedSchedule*, 8>`).
  - -32010 while a schedule still runs.
  - One `AudioRecord` per applied entry.
- **Writer thread:** a 1 ms high-resolution tick. It drains the audio ring (2^20 stereo frames) into `WavWriter`, and
  `ThreadLog::drainAudioRings`. It deletes retired schedules. It forwards each controller-bound applied entry to
  `UiDispatcher::post`, which runs `setParamNormalized` and logs `uiSetNs` (PD7). A ring overflow marks the run failed
  in the log.
- **Live queues:** parameters through `SpscQueue<ProbeParamPoint, 1024>` (single producer, UI) and notes through
  `SpscQueue<ProbeNoteEvent, 1024>` (single producer, ipc). They land in the next block at their `sampleOffset`.
  `queueParam`'s ticket is fulfilled when its block has run (`waitApplied`).
- **`thread_check`:** `holdAtNextBoundary`, `releaseOneBlockAndHold`, `releaseHold`, through two auto-reset events.
  The hold is logged with its duration.
- **Stop (FR-015 steps 1 to 4):** `requestNoteOffsAndStop(2)`:
  - note offs for every sounding (channel, pitch), which the audio thread tracks in a fixed 16 × 128 bit set;
  - two more blocks;
  - WAV finalised by the writer;
  - `setProcessing(false)` and `setActive(false)` on the UI thread after the audio thread has joined.

  Each step is logged with its thread.
- The audio-thread code path allocates nothing, locks nothing and does no I/O. Every container it touches is sized in
  `ProcessLoop`'s constructor or in `start`.

**Lane:** compile and warnings in T040; behaviour in T051.

### T015 [P] — Window controller, editor session, client-area capture

**Files:** `host-spike/src/spike_window_controller.{h,cpp}`, `host-spike/src/client_capture.{h,cpp}`.
**FR / SC:** FR-031 (checks 3, 4), FR-034, FR-044, FR-047, FR-050 (window string), PD6; feeds P1-04, P1-13 (L1).
**Probe task.**
- **Question:** can the host open the real editor at content scale 1.0, read its window facts without coordinates,
  and capture its client area through `PrintWindow`?
- **Measurement:** L1 (`lane-l1-window-roundtrip.js`). This task's code is never run by an agent: window mode is a
  user lane (DS2).

**Implementation:** plan §3.2.7.
- **`EditorSession::open`** follows `editorhost.cpp:204-231`: `createView(kEditor)`, `getSize`,
  `IPlatform::instance().createWindow(title, size, canResize, controller)`, `show()`.
- **`SpikeWindowController`** copies `editorhost.cpp:282-420` (its `WindowController`, declared at `:51-89`) with two
  changes:
  - `onContentScaleFactorChanged` (`:384`) records the value and **does not forward it** (FR-047);
  - `resizeView` (`:395`) is logged.
- **`info()`:** title, class (`VSTSDK WindowClass`, `win32/window.cpp:57`), executable name, client size and monitor
  scale (`GetDpiForWindow / 96`). No screen coordinates (Cross-Cutting "Semantic, never positional").
- **`contentScale`:** `IPlugViewContentScaleSupport::setContentScaleFactor` through `U::cast`, as
  `editorhost.cpp:384-391` does. It returns the size before and after, and appends a `ScaleCall`.
- **`close()`:** `closePlugView` and destroys the window. The loop keeps running.
- **`captureClientArea`** (PD6):
  - `GetClientRect`;
  - a 32-bit top-down DIB section (negative `biHeight`);
  - `PrintWindow(hwnd, memDC, PW_CLIENTONLY | PW_RENDERFULLCONTENT)`;
  - refused with -32016 if `PrintWindow` returns 0, or if every pixel is equal;
  - writes a BMP (`BITMAPFILEHEADER` + `BITMAPINFOHEADER`, 32 bpp, top-down) and returns the SHA-256.
- **SHA-256:** CNG `BCryptOpenAlgorithmProvider(BCRYPT_SHA256_ALGORITHM)`, `BCryptCreateHash`, `BCryptHashData`,
  `BCryptFinishHash` (https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptcreatehash, in a
  comment).
- Fallback if `PrintWindow` fails in L1: plan R2 (Windows Graphics Capture). That is not built now. It is a recorded
  deviation for the main loop, if it happens.

**Lane:** compile and warnings in T040; behaviour in L1 only.

### T016 [P] — Application wiring, startup, stop, and the 26 RPC methods

**Files:** `host-spike/src/spike_app.{h,cpp}`, `host-spike/src/rpc_methods.cpp`.
**FR / SC:** FR-005, FR-007, FR-012, FR-015, FR-021, FR-044, FR-046 (listing), FR-062 to FR-064, PD4, PD10, PD16;
feeds every P1 entry the spike produces. **Probe task.**
- **Question:** is the spike one control path (JSON-RPC), with the startup refusals, the six-step stop, and simulated
  hang and crash?
- **Measurement:** T040 smoke; T051.

**Implementation:**
- **`SpikeApp::init`:** plan §3.2.3 steps 1 to 6 in order:
  1. options, else exit 2;
  2. the APPDATA marker check (PD10), else stderr `refused: APPDATA is not a probe directory` and exit 6;
  3. the path guard, else stderr `refused: <resolved> is under <root> (system VST3 folder)`, one `refused` log line,
     exit 3, and no `Module::create`;
  4. `SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)`;
  5. `StdoutGuard`, `UiDispatcher`, the channel, `RpcServer`, the ipc thread (`nameThisThread("ipc")`);
  6. the `ready` notification with `pid`, `mode`, `transport`, `port` (socket, else null), `log` and thread ids.

  Also: `PluginContextFactory::instance().setPluginContext(&hostApp)` before `load` (`editorhost.cpp:272`); the UI
  thread is named `ui`; T001's quit-only stub is replaced.
- **Never `IPlatform::kill`** (PD4). Exits go through `std::exit(static_cast<int>(ExitCode::...))` after flushing the
  log.
- **`registerRpcMethods`:** exactly the 26 methods of plan §3.3's method table, each with its params, result, thread
  and error codes as that table and plan §3.3 "Error codes" give them. Specifics:
  - `load` refuses a `modulePath` other than `--module` (-32014);
  - `set_parameter` replies after its block ran (`waitApplied`);
  - `param_info` / `set_parameter` on an ID no `ParameterInfo` has: -32011, before any `process()`;
  - `editor_*` / `capture` / `window_info` / `content_scale` in headless mode: -32013;
  - `clock_sync` returns `steady_clock` ns as a decimal string;
  - `echo` on ipc, `echo_ui` on ui (FR-064);
  - `simulate_hang`: the ipc thread stops reading, forever;
  - `simulate_crash`: `TerminateProcess(GetCurrentProcess(), kSimulatedCrashCode)`.
- **`stop`:** FR-015's six steps in order, each logged with its thread:
  1. note offs;
  2. two blocks;
  3. WAV closed;
  4. `setProcessing(false)` and `setActive(false)`;
  5. editor closed if open;
  6. `PlugProvider` released.

  Then, with no plugin code running (PD16), it lists every file under `APPDATA` (relative path, size, `sha256File`),
  logs the listing, and sends the reply with `steps[6]` and `appDataListing`. Then it deletes the probe root only if
  the marker is present (PD10), and calls `IPlatform::instance().quit()` (`win32/platform.cpp:78-91`, `editorhost.cpp:345`).
- **The channel closing before `stop`:** exit 5 after the hygiene steps.
- No plugin name, file name or ID in this code (FR-005, rule 6).

**Lane:** compile and warnings in T040; smoke in T040; behaviour in T051.

### T017 [P] — `analysis/wav.mjs`

**Files:** `apps/krate-demo/probes/analysis/wav.mjs`, `apps/krate-demo/probes/analysis/wav.test.mjs`.
**FR / SC:** FR-024, FR-073, SC-003, SC-010 (WAV facts).

**Failing test first** (`wav.test.mjs`, red: module absent):
- `round trip`: `readWav(writeWavFloat([L, R], 48000))` returns `sampleRate` 48000, `channels` 2, `formatTag` 3,
  `bits` 32, `frames` = L.length, `truncated` false, and channels equal to `Float32Array.from(L)` / `R` element for
  element;
- `fact chunk tolerated`: a file with a `fact` chunk between `fmt ` and `data` reads the same;
- `truncated`: a buffer whose RIFF and `data` sizes are 0 but which holds 1000 frames returns `truncated: true` and
  `frames` 0 (a killed spike, FR-015);
- `rejects PCM`: format tag 1 throws `/IEEE float/`.

**Implementation:** plan §3.7 table row `wav.mjs`. `writeWavFloat` writes the same chunk layout as T011's `WavWriter`
(`fmt `, `fact`, `data`).
**Lane:** L-NODE.

### T018 [P] — `analysis/level.mjs` and `analysis/render-pair.mjs`

**Files:** `analysis/level.mjs`, `analysis/level.test.mjs`, `analysis/render-pair.mjs`, `analysis/render-pair.test.mjs`
(under `apps/krate-demo/probes/`).
**FR / SC:** FR-031 check 2, FR-036, FR-037, FR-042, FR-073, SC-003, SC-011, SC-012.

**Failing tests first** (red: modules absent):
- `level.test.mjs`:
  - `rms of a sine`: a 1 kHz sine at 48 kHz whose RMS is 0.1 → `rmsDb` = -20.00 within 0.01 dB;
  - `onset exact`: event 4800, silence before, sine (amplitude 0.5) from 4800 → `findOnset` returns 4800;
  - `onset on 1 ms grid`: event 0, sine from 4800 (= 100 × 48) → 4800;
  - `denormal ignored`: event 0, a lone `1e-38` at sample 2400, sine from 4800 → 4800 (the -100 dBFS floor);
  - `no onset`: silence only → `null`;
  - `null depth 70`: x = noise of RMS 0.1, y = x + independent noise of RMS 0.1 × 10^(-70/20) → `nullDepthDb(x, y, 0, n)`
    = 70 ± 1;
  - `null of identical`: → the string `">= 300"`, never `Infinity`.
- `render-pair.test.mjs`:
  - `differs after only → pass`: identical before `changeOffset`, different after → `verdict: 'pass'`, `preNullDb`
    `">= 300"`, `postNullDb` < 20;
  - `differs before → fail`;
  - `bases differ by 7 × 256` (PD15): the same pass pair, each WAV padded at the front by its own base → still
    `pass`, with `withBase` / `withoutBase` echoed;
  - `alignedNullDb` of a signal against itself shifted by a known base difference → `">= 300"`.

**Implementation:** plan §3.7 rows `level.mjs` and `render-pair.mjs`, with these definitions (binding):
- **`findOnset(x, eventSample, sr, opts)`** uses non-overlapping windows of `round(sr·windowMs/1000)` samples starting
  at `eventSample`.
  - The reference is the RMS of `[eventSample − preMs, eventSample)`, clipped at 0. An empty or zero reference is
    silence.
  - The threshold is `max(refDb, floorDb) + riseDb`.
  - It returns the start of the first window whose RMS (dB) exceeds the threshold.
- **`nullDepthDb(a, b, start, len)`** is `20·log10(rms(a)/rms(a−b))`. A zero residual gives `">= 300"`, and a zero
  `a` gives `null`.
- **`judgeRenderPair`** reads each render from `base + changeOffset`. The pre window is the 500 ms before, the post
  window the 500 ms after. Pass is `post < 20 && (pre === ">= 300" || pre >= 60)`. Channels are compared per channel,
  and the worse channel is reported.

**Lane:** L-NODE.

### T019 [P] — `analysis/image.mjs`, `analysis/image-pair.mjs`, `analysis/png.mjs`

**Files:** `analysis/{image,image-pair,png}.mjs` and `analysis/{image,image-pair,png}.test.mjs`.
**FR / SC:** FR-031 checks 3 and 4, FR-034, FR-073, SC-003, DS4 (crops ≤ 1 MB).

**Failing tests first** (red):
- `image.test.mjs`:
  - `readBmp top-down 32 bpp` and `readBmp bottom-up 32 bpp`: a 3 × 2 synthetic BMP written by the test gives the same
    `rgba` in both orientations;
  - `crop` of a rect returns the expected bytes.
- `image-pair.test.mjs`:
  - `countDiff` counts a pixel when any channel differs by more than 8 (9 counts, 8 does not);
  - `change inside rect, clean no-change → pass` (change count ≥ 20, no-change 0);
  - `change only outside rect → fail`;
  - `no-change pair differs → inconclusive`, with both counts.
- `png.test.mjs`: `encodePng(rgba, 4, 3)`:
  - starts with the PNG signature;
  - each chunk's CRC equals `zlib.crc32(type + data)`;
  - IHDR is 4 × 3, bit depth 8, colour type 6;
  - `zlib.inflateSync(IDAT)` gives the rows, each prefixed by filter byte 0, equal to the input.

**Implementation:** plan §3.7 rows `image.mjs`, `image-pair.mjs`, `png.mjs` (`zlib.deflateSync`, `zlib.crc32`, Node
v22.2.0+ per PD6).
**Lane:** L-NODE.

### T020 [P] — `analysis/frames.mjs` and `analysis/video.mjs`

**Files:** `analysis/{frames,video}.mjs`, `analysis/{frames,video}.test.mjs`.
**FR / SC:** FR-035, FR-051, FR-052, FR-056, FR-083 (Q12), FR-073, SC-003, SC-022, SC-023.

**Failing tests first** (red):
- `frames.test.mjs`. All noise comes from a seeded PRNG in the test (mulberry32 + Box-Muller), so the cases are
  deterministic.
  - `step at 137`: 300 gray 32 × 32 frames, Gaussian noise σ = 2 per pixel, a +40 step on a 8 × 8 block from frame 137.
    `calibrateThreshold` of the diffs of frames 1 to 100 = 3 × p99 (nearest-rank).
    `firstChangedFrame(diffs, 101, thr)` = 137.
  - `noise only → none`: the same without the step → `null`.
  - `repeats counted`: 50 frames, 12 of them exact copies of their predecessor and the rest each changed by +40 →
    `identicalShare(diffs, 0)` = 12/49.
  - `frameStats(3600, 60.0, 60)` → `expected` 3600, deviation 0 %.
  - `contentShares`, whole frame: 10 frames of 64 × 64 luma (3 all 0, 2 all 128, 5 textured) → `{frames:10, black:3, uniform:5}`.
  - `contentShares`, rect: 10 frames of 200 × 200, black except a textured 16 × 16 patch. Whole frame:
    `{black:10, uniform:0}`. With `rect` on the patch: `{black:0, uniform:0}`.
- `video.test.mjs` (pure builders only; no `ffmpeg` spawn):
  - `cropArgs('a.mkv', {x:1,y:2,w:3,h:4})` contains `-fps_mode passthrough`, `crop=3:4:1:2`, `-pix_fmt rgb24` and
    `pipe:1`;
  - `grayArgs` contains `-pix_fmt gray`;
  - `countFramesArgs` contains `-count_frames` and `stream=nb_read_frames,avg_frame_rate,duration`;
  - `firstPacketArgs` contains `-read_intervals` `%+#1`.

**Implementation:**
- `frames.mjs`: plan §3.7 row `frames.mjs`. `frameDiff` is the sum of absolute channel differences.
- `video.mjs`: plan §3.6 "`analysis/video.mjs`":
  - the builders above;
  - `decodeFrames(file, { rect?, pixFmt, w, h }, onFrame)`, which spawns `ffmpeg` (from `KRATE_DEMO_FFMPEG` or
    `PATH`) and streams fixed-size frames to `onFrame` without buffering the whole video;
  - `ffprobeJson(args)`.

  Spawning is not unit-tested: `ffmpeg` is not installed on this box (task facts). The decode is exercised in L2 and L3.

**Lane:** L-NODE.

### T021 [P] — `analysis/clock.mjs`

**Files:** `analysis/clock.mjs`, `analysis/clock.test.mjs`.
**FR / SC:** FR-008, FR-054, FR-073, SC-003.

**Failing test first** (red):
- 30 synthetic exchanges with BigInt `t0`, `s = t0 + rtt/2 + offset` and `t1 = t0 + rtt`, offset `12_345n`, round
  trips that vary, the smallest at index 17 (rtt `800n`):
  - `index` 17;
  - `minRttNs` 800n;
  - `boundNs` 400n;
  - `|offsetNs − 12_345n| ≤ 400n`.
- A second set where the smallest-rtt exchange is asymmetric (send leg 0, return leg 800) → the offset is off by
  exactly 400n, and still within the bound.

**Implementation:** plan §3.7 row `clock.mjs`. BigInt throughout. The offset is `s − (t0 + t1) / 2n`.
**Lane:** L-NODE.

### T022 [P] — `analysis/rect.mjs`

**Files:** `analysis/rect.mjs`, `analysis/rect.test.mjs`.
**FR / SC:** FR-034, SC-033.

**Failing test first** (red): `clientRect` gives the five rects of plan §1.1's control table exactly, at zoom 1 and
scale 1:
- VoiceMode `170, 24, 120, 24`;
- MacroWeight `648, 110, 40, 40`;
- MorphPosition slider `344, 458, 476, 24`;
- MorphPosition read-out `848, 460, 96, 20`;
- MorphEditTarget `324, 560, 120, 24`.

Each `chain` is the origins listed there. At zoom 1.5 and scale 2, MacroWeight is `1944, 330, 120, 120`. The
`arithmetic` string names every factor.

**Implementation:** the sum of the chain origins plus the control origin, times zoom times scale. `Math.round` only at
the end.
**Lane:** L-NODE.

### T023 [P] — `driver/probe-driver.mjs`

**Files:** `apps/krate-demo/probes/driver/probe-driver.mjs`, `apps/krate-demo/probes/driver/probe-driver.test.mjs`.
**FR / SC:** FR-005, FR-006, FR-007, FR-062, FR-063 (timeouts), SC-031.

**Failing test first** (`probe-driver.test.mjs`, red: module absent). Fake transport: a pair of `PassThrough` streams
with a scripted fake spike that answers each request line with `{"jsonrpc":"2.0","probe":1,"id":...,"result":...}`
and records the calls.
- `three untimed + two timed`: a step file with `load`, `process_start`, `get_parameter` and one `schedule` of two
  entries (offsets 0 and 4800, `startDelaySamples` 25600) → the fake records `load`, `process_start`, `get_parameter`
  in order, then exactly one `upload_schedule` whose `entries` carry offsets 0 and 4800 (SC-031 case 1).
- `pause waits for prompt`: a `pause` step with `allowPause: true`. The driver makes no further call until the injected
  `prompt` stub's promise resolves, then continues (SC-031 case 2).
- `unknown method refused`: `validateSteps` throws `/unknown method/` before any call; the fake records 0 calls (case
  3).
- `headless refuses pause and window`: with `allowPause: false`, a file with a `pause` step and a file with
  `"mode":"window"` each throw before any call; 0 calls.
- `startDelaySamples 48000 refused` (not a multiple of 256); `anchorSample 96001 refused`.
- `probe version`: a reply with `"probe": 2` rejects the pending call with `ProbeVersionError`.
- `timeout`: an unanswered call with `timeoutMs: 50` rejects with `/timeout/`.
- `notes generator`: `compileSchedule({ anchorSample: 96000, notes: { pitches:[36,43,48], velocity: 100/127, channel:0, durationSamples:48000, gapSamples:{ref:'tail.tailSamples', plus:24000} } }, { tail:{ tailSamples: 120000 } })`
  → six entries: note_on 0, note_off 48000, note_on 192000, ... (gap = 144000), with velocity 100/127.
- `changes generator`: `{"id":105,"values":[0,1,0],"everySamples":96000,"toController":true}` → three param entries
  at 0, 96000 and 192000.
- `variant filter`: a file with `"variants":["with","without"]` and an entry tagged `"variant":"with"` compiles to N
  entries for `with` and N−1 for `without`. Running a file that declares variants without one throws `/variant/`.
- `stray bytes`: a non-JSON line on the fake stdout calls `onStray` with its bytes.

**Implementation:** plan §3.4 "Step file format", "Headless runs take no user input" and the `probe-driver.mjs`
signature block (binding), with these additions:
- **`variants`** (top-level list) and **`variant`** (on a step or a schedule entry, a string or a list). An element
  whose `variant` does not include the run's variant is dropped before compilation. `--variant <name>` on the CLI.
  This lets one step file carry the with / without render pair (FR-031 check 2) and the fresh references of FR-042
  (see "Points for the user").
- Step kinds: `call`, `pause`, `schedule`, `waitSamples` (polls `process_stats.currentSample`), `snapshot` (runs
  `launch-env.mjs` `snapshotAppData` in Node; nothing is sent), and `saveAs` on `call` for `{ref}` variables.
- `KNOWN_METHODS` is the 26 names of plan §3.3.
- `launchSpike` imports `./launch-env.mjs` **dynamically** inside the function, so this module and its test load
  before T024's file exists.
  - It spawns `child_process.spawn(exe, args, { stdio: 'pipe', windowsHide: true, env })`.
  - It waits for `ready`. For the socket transport it connects with `net.connect({ host: '127.0.0.1', port })`.
  - It returns `{ client, child, launch, ready }`.
- The CLI is `node probe-driver.mjs --steps <file> --record <P1-NN> [--variant <v>] [--mode window --allow-pause] [--out <dir>]`.
  It records its own command line verbatim in `<out>/command.txt` (FR-006). `--allow-pause` is accepted only together
  with `--mode window` (lane scripts).
- `launchSpike` is not unit-tested here (it needs the exe). T040's smoke runs it.

**Lane:** L-NODE.

### T024 [P] — `driver/launch-env.mjs`

**Files:** `apps/krate-demo/probes/driver/launch-env.mjs`, `apps/krate-demo/probes/driver/launch-env.test.mjs`.
**FR / SC:** FR-012, FR-013, FR-044, FR-046, PD10, PD16, SC-017, SC-031, SC-034.

**Failing test first** (red). Every case passes a fake `baseEnv` whose `TEMP` / `TMP` point into an `fs.mkdtemp` dir.
None touches the real `APPDATA`.
- `fresh empty APPDATA`:
  - `makeLaunchEnv({ plugin:'Profundum', seed:false })` gives `appData` that exists with 0 entries;
  - the `probeRoot` holds exactly two entries, `.krate-demo-probe-appdata` and `appdata`;
  - its name starts with `krate-demo-appdata-`;
  - `env.APPDATA === appData`.
- `seed`: with `seed:true` and `now = () => 1_700_000_000_500`:
  - the file is at `<appData>/Krate Audio/Profundum/update_state.json`;
  - its text is exactly `{"last_check_epoch":1700000000}`;
  - `seedSha256` equals the SHA-256 of that text;
  - N is within 2 s of the mocked now (SC-031 case 4).
- `unseeded writes nothing`: after `makeLaunchEnv` with `seed:false`, `appData` is still empty.
- `snapshot`: after seeding, `snapshotAppData(appData,'Profundum').updateState.sha256 === seedSha256` and
  `uiState === 'absent'`. After the test writes a `ui_state.json`, `uiState` gives its size and SHA-256.
- `checkRemoved`: false while the root exists, true after the test deletes it.
- `protectedRoots(fakeEnv)` gives the six FR-013 roots, built from the fake env's `LOCALAPPDATA`,
  `CommonProgramFiles`, `CommonProgramFiles(x86)`, `ProgramData`, `APPDATA` and `USERPROFILE`.
- `listRoots` on two temp roots lists each file with `path`, `size`, `mtimeMs` and `sha256`. A missing root gives
  `files: []` and `absent: true`.
- `compareListings`:
  - identical → `'identical'`;
  - a changed file under `<APPDATA>/Krate Audio/Profundum`, with a process list naming `Profundum.vst3` →
    `'inconclusive'`;
  - the same change with an empty process list → `'changed'`.
- `parseTasklistCsv` parses two CSV rows into `{ image, pid }`.

**Implementation:** plan §3.4 `launch-env.mjs` block (binding).
- `kratePluginProcesses()` runs `tasklist /m <Plugin>.vst3 /fo csv /nh` for every directory under `plugins/` except
  `shared`. The docs URL is in a comment (plan §1.2).
- `os.tmpdir()` is read from `baseEnv`'s `TEMP` when given, so tests stay in their temp dir.

**Lane:** L-NODE.

### T025 [P] — `checks/no-input-injection.mjs`

**Files:** `apps/krate-demo/probes/checks/no-input-injection.mjs`,
`apps/krate-demo/probes/checks/no-input-injection.test.mjs`.
**FR / SC:** FR-014, SC-002, SC-011 (first bullet).

**Failing test first** (red). Every fixture text is built from fragments (rule 5). Fixtures are written into an
`fs.mkdtemp` repo layout with both roots, `apps/krate-demo/probes/` and `specs/krate-demo-phase1/evidence/`.
- one **caught** case per pattern of plan §3.8 "`no-input-injection.mjs`":
  - each of the four Win32 calls;
  - `PostMessage` / `SendMessage` / `SendNotifyMessage` (A/W forms) with each message family: `BUTTON`, `MOUSE`, `KEY`,
    `CHAR`, `SYSKEY`;
  - `.onMouseDown(` and `->onKeyUp(` forms;
  - `platformOnMouseDown(`;
  - each Node package import and require, and a `user32` FFI;
- **clean** cases:
  - `PostMessage(hwnd, WM_APP + 1, 0, 0)`;
  - the same forbidden call inside a `//` comment and inside a `/* */` comment;
- `second root`: a forbidden import in `specs/krate-demo-phase1/evidence/lane-x.js` is caught;
- `real tree scans clean`: `scan({ repoRoot })` over the real repo returns 0 hits. It is skipped in G2 (L-NODE skip
  pattern) and run in T040 and T055;
- `--self-test` exits 0, running the same pattern table.

**Implementation:** plan §3.8. The CLI is `node no-input-injection.mjs [--self-test] [--repo <root>]`. It prints each
hit as `relPath:line: pattern`, and exits 1 on any hit. It imports `./lib/scan.mjs`.
**Lane:** L-NODE.

### T026 [P] — `checks/spike-isolation.mjs`

**Files:** `apps/krate-demo/probes/checks/spike-isolation.mjs`, `apps/krate-demo/probes/checks/spike-isolation.test.mjs`.
**FR / SC:** FR-001, FR-005, FR-007, FR-030, SC-007.

**Failing test first** (red). One positive and one negative case per pattern of plan §3.8 "`spike-isolation.mjs`", in
an `fs.mkdtemp` layout that also holds a fake `plugins/<x>/CMakeLists.txt`:
- `#include "../../../../plugins/x/y.h"` caught; `#include "pluginterfaces/base/ftypes.h"` clean;
- `target_link_libraries(krate_demo_host_spike PRIVATE KrateDSP)` caught; the same for a plugin target read from the
  fake `plugins/<x>` dir and for an `<x>_core` from its `add_library` line; `nlohmann_json::nlohmann_json` clean;
- the processor class ID as hex text with and without dashes, in any case, caught;
- `getParamNormalized(105)` caught; `getParamNormalized(id)` clean;
- `ParamID pid = 1001;` caught; `ParamID pid = kNoParamId;` clean;
- `"steps/x.json"` caught, `wait_for_user` caught, `std::ifstream f("a.json")` caught, `ReadFile(h, ...)` on a
  non-`.json` handle clean;
- the same texts inside comments: clean;
- `real tree scans clean` (skipped in G2);
- `--self-test` exits 0.

**Implementation:** plan §3.8. Plugin target names come from `plugins/*/` directory names (except `shared`) and their
`add_library(` names, read at run time.
**Lane:** L-NODE.

### T027 [P] — `checks/no-ai-no-network.mjs`

**Files:** `apps/krate-demo/probes/checks/no-ai-no-network.mjs`, `apps/krate-demo/probes/checks/no-ai-no-network.test.mjs`.
**FR / SC:** FR-082, SC-007.

**Failing test first** (red). Fixtures are built from fragments (rule 5). The check's own name list is built from
fragments too, so it does not match itself.
- one caught case per name of plan §3.8 "`no-ai-no-network.mjs`" (word match, any case);
- a non-local `https:` / `wss:` URL in code: caught;
- a doc URL inside a comment: clean;
- `ws://127.0.0.1:4455` and `http://localhost:1`: clean;
- `INADDR_ANY`, `0.0.0.0`, `in6addr_any`, `server.listen(8080)` without a host, `host: '10.0.0.1'`: caught;
  `net.connect({ host: '127.0.0.1', port })`: clean;
- `second root`: a non-local URL in `specs/krate-demo-phase1/evidence/lane-x.js` is caught, and one in a `.md` there
  is ignored (not a scanned extension);
- `real tree scans clean` (skipped in G2);
- `--self-test` exits 0.

**Implementation:** plan §3.8. Extensions: `.mjs`, `.js`, `.cpp`, `.h`, `.json`, `CMakeLists.txt`. Roots:
`apps/krate-demo/probes/` and the `.js` / `.mjs` / `.json` files of `specs/krate-demo-phase1/evidence/`.
**Lane:** L-NODE.

### T028 [P] — `checks/check-records.mjs`

**Files:** `apps/krate-demo/probes/checks/check-records.mjs`, `apps/krate-demo/probes/checks/check-records.test.mjs`.
**FR / SC:** FR-006, FR-070, FR-071, FR-072, FR-083, FR-084, SC-004, SC-026, SC-027.

**Failing test first** (red):
- one **passing** fixture pair (`results.md` + `hosting.md`) meeting all nine rules of plan §3.8 "`check-records.mjs`";
- the failing fixtures **(a) to (y)** of plan §7's FR-072 row, each failing for its own rule only. The test asserts
  each fixture's error list has exactly one entry, naming the rule number;
- (g): an Option A cell citing an existing repo file, `extern/vst3sdk/public.sdk/source/vst/hosting/plugprovider.h:47`,
  passes;
- (f): `plugins/nope/missing.cpp:12` fails.

Fixtures use the T004 layout exactly. URLs are built from fragments (rule 5). Fixtures live in `fs.mkdtemp` dirs, and
the checker takes `--results <file> --hosting <file> --repo <root>`.

**Implementation:** plan §3.8 rules 1 to 9, against T004's layout.
- Rule 3's `path:line` resolves from `--repo` (default: the repo root, two levels above `checks/`).
- Rule 2 checks the six labels and a non-empty value after each.
- With no args, the defaults are `specs/krate-demo/probes/results.md` and `specs/krate-demo/decisions/hosting.md`.
- `--self-test` runs the fixtures.
- Until the lanes have run, the real records fail. That is expected: T053 and T056 record it, and "records close"
  (main loop) makes it pass.

**Lane:** L-NODE (fixtures only).

### T029 [P] — `capture/obs-client.mjs`

**Files:** `apps/krate-demo/probes/capture/obs-client.mjs`, `apps/krate-demo/probes/capture/obs-client.test.mjs`.
**FR / SC:** FR-050, DS8; supports SC-022.

**Failing test first** (red). The client takes an injected `WebSocketImpl` (default: the global `WebSocket`, Node
v24). The test injects a fake with `send` / `close` / `addEventListener`.
- `authString`: for password `pw`, salt `s` and challenge `c`, the test computes the expected value step by step with
  `node:crypto`:
  1. `base64(sha256('pw' + 's'))`;
  2. then `base64(sha256(that + 'c'))`.

  It also pins the literal result, computed once and quoted in a comment.
- `encodeWindowField("a#b:c") === "a#22b#3Ac"` (`#` first, then `:`; plan §1.2).
- `identify`: on Hello `{op:0, d:{rpcVersion:1, authentication:{challenge, salt}}}` the client sends
  `{op:1, d:{rpcVersion:1, authentication:<authString>, eventSubscriptions:64}}` and resolves on Identified (op 2).
- `request ok`: `request('GetVersion')` resolves `responseData` from op 7 with `requestStatus.result: true`.
- `request error`: `requestStatus {result:false, code:600, comment:'x'}` rejects `ObsRequestError` with `code` 600.
- `event`: `on('RecordStateChanged', fn)` receives an op 5 event.
- `no Hello in 5 s`: with `mock.timers`, `connect` rejects with `/timeout/`.
- The password never appears in any thrown message.

**Implementation:** plan §3.6 `ObsClient` block. Opcodes and auth per plan §1.2, with the protocol doc URL in a comment.
The password is read only from `process.env.KRATE_DEMO_OBS_PASSWORD`, never logged.
**Lane:** L-NODE.

### T030 [P] — `capture/ffmpeg-progress.mjs`

**Files:** `apps/krate-demo/probes/capture/ffmpeg-progress.mjs`, `apps/krate-demo/probes/capture/ffmpeg-progress.test.mjs`.
**FR / SC:** FR-052, SC-023.

**Failing test first** (red). A literal sample of two `-progress` blocks: `frame=`, `fps=`, `dup_frames=`,
`drop_frames=`, `out_time_us=`, `speed=`, ending `progress=continue`, then `progress=end`.
- `parseProgress` returns two records with numbers parsed (`frame` 120, `dup_frames` 3, ...) and `progress` values in
  order;
- a block split across two chunks (streaming) gives the same result;
- an unknown key is kept as a string.

**Implementation:** a streaming parser (`createProgressParser(onRecord)`, with `push(chunk)` and `end()`). The keys
are those of plan §1.2, with the FFmpeg docs URL in a comment.
**Lane:** L-NODE.

### T031 [P] — Headless step files and the rect data

**Files:** under `apps/krate-demo/probes/host-spike/steps/`: `p1-01-load.json`, `p1-02-pacing.json`,
`p1-03-param-path.json`, `p1-04-render-pair-macro.json`, `p1-04-render-pair-voice.json`,
`p1-04-render-pair-morph.json`, `p1-07-midi.json`, `p1-10-presets.json`, `p1-11-reset.json`, `p1-12-q15.json`,
`p1-32-schedule.json`, `rects-profundum.json`.
**FR / SC:** FR-005, FR-010, FR-030 to FR-033, FR-036, FR-037, FR-040 to FR-043, SC-010, SC-012, SC-014, SC-032.
**No test of its own.** T040 runs `validateSteps(file, { allowPause: false })` on every file. Every file has
`"probe": 1`, `"module": "build/windows-x64-release/VST3/Release/Profundum.vst3"`,
`"uid": "94C64960F7E844BEB439A0F395AF84C9"` (`plugins/profundum/src/plugin_ids.h:107`, plan §1.1),
`"plugin": "Profundum"`, `"mode": "headless"` and no `pause`. Every load uses 48000 / 256. No URL.

IDs (read this session in `plugins/profundum/src/plugin_ids.h`):
- VoiceMode 1 (`:134`), MacroWeight 100 (`:143`), MorphPosition 105 (`:148`), Amp Attack 420 (`:185`),
  MorphEditTarget 1001 (`:237`);
- the velocity is 100/127.

Contents:
- **`p1-01-load`:** `load`, `param_info` for 1, 100, 105, 420 and 1001, `get_tail_samples`, `stop`.
- **`p1-02-pacing`:** `load`, `process_start` (`wavPath` `F:/tmp/krate-demo-probes/P1-02/run.wav`),
  `waitSamples` 2,880,000 (60 s), `process_stats`, `stop`.
- **`p1-03-param-path`:** `load`, `process_start`, then for each of 100 → 0.75, 1 → 1.0 and 105 → 0.6:
  - `set_parameter` `processor_first`, `get_parameter`, `readback`, `param_string`;
  - then back to the default with `controller_first`, `readback`;
  - then `thread_check` with the first value.

  Then `stop`.
- **`p1-04-render-pair-{macro,voice,morph}`:** `"variants":["with","without"]`; `load`; Amp Attack 420 → 0;
  `process_start` (`wavPath` with `${variant}`); then one anchored schedule at `anchorSample` 96000:
  - macro: note 36 on at 0 (held 2 s); MacroWeight 0.5 at 0; the change to 1.0 at 48000 is tagged
    `"variant":"with"`;
  - voice: VoiceMode 0 at 0; note 36 on at 0; VoiceMode 1 at 48000 tagged `"variant":"with"`; note 43 on at 50400
    (50 ms later), both held to 96000;
  - morph: a `load_preset` of `plugins/profundum/resources/presets/Harmonic/Morph Span.vstpreset` before
    `process_start` (PD14); MorphPosition 0 at 0; note 36 on at 0; MorphPosition 1.0 at 48000 tagged
    `"variant":"with"`.

  Then `waitSamples` to the end + 48000, then `stop`. The `changeOffset` (48000) is recorded in the file as
  `"judge": {"changeOffset": 48000}` for run-headless.
- **`p1-07-midi`:** `load`; Amp Attack 420 → 0 (both paths); `get_tail_samples` `saveAs: "tail"`; `process_start`;
  the `notes` schedule of plan §3.4's example (anchor 96000, pitches 36/43/48, `durationSamples` 48000,
  `gapSamples {ref:'tail.tailSamples', plus:24000}`, velocity 100/127, channel 0); `waitSamples` to end + tail; `stop`.
  T051 runs it twice (P1-08).
- **`p1-10-presets`:** `load`, `process_start`, then three `load_preset` calls with `readback` after each: Bedrock
  (`.../Sub/Bedrock.vstpreset`), Morph Span (`.../Harmonic/Morph Span.vstpreset`), and the Membrum preset
  `plugins/membrum/resources/presets/Kit Presets/Acoustic/Acoustic Studio Kit.vstpreset`, expected `ok: false`
  (edge case). Then `stop`.
- **`p1-11-reset`:** `"variants":["routes","fresh-default","fresh-preset"]`.
  - `routes`: `load`; `get_state` `saveAs: "initial"`; `process_start`; reset `set_state` (bytes `{ref:'initial.bytesBase64'}`),
    then a relative 2 s render; reset `preset` (Bedrock), then the same render; reset `recreate`, then the render
    anchored at 96000 (PD15).
  - `fresh-default`: `load`, `process_start`, the render anchored at 96000.
  - `fresh-preset`: `load`, `load_preset` Bedrock, `process_start`, the render anchored at 96000.

  The render is note 36 on at 0, off at 48000, then 48000 more samples.
- **`p1-12-q15`:** `load`, `process_start`; 1001 → 1.0 (`both`, `processor_first`); `get_parameter`, `readback`; 1001
  → 0.0; `get_parameter`, `readback`; `stop`.
- **`p1-32-schedule`:** `load`, Amp Attack → 0, `get_tail_samples`, `process_start`, then one schedule:
  - the three notes of p1-07;
  - a `changes` generator, `{"id":105, "values":[0,1,0,1,...] (20 values), "everySamples":96000, "toController":true}`
    (FR-035's series, 2 s apart, headless).

  Then `waitSamples` to the end, then `stop`.
- **`rects-profundum.json`:** plan §1.1's control table as data: control, ID, uidesc line, chain of origins, size.
  Evidence only (FR-034).

**Lane:** `node -e` JSON parse of each file (`node -e "JSON.parse(require('fs').readFileSync(process.argv[1],'utf8'))" <file>`);
`validateSteps` in T040.

### T032 [P] — Window step files

**Files:** under `apps/krate-demo/probes/host-spike/steps/`: `l1-window-roundtrip.json`, `l1-dedicated-opening.json`,
`l1-window-stdio.json`, `l2-l3-change-series.json`.
**FR / SC:** FR-031 (L1 order), FR-034, FR-035, FR-040, FR-041, FR-044, FR-045, FR-046, FR-047, FR-055, FR-061,
SC-020, SC-021, SC-033, SC-034.
**No test of its own.** T040 runs `validateSteps(file, { allowPause: true })` on each, and
`validateSteps(file, { allowPause: false })` must throw on each.

Common to all four files: `"mode": "window"`, `"seedUpdateCheck": true` except the dedicated opening, the same
module / uid / plugin as T031, and a `snapshot` step right before `stop` (PD16).

- **`l1-window-roundtrip`** (Session A), in the FR-031 L1 order:
  - `load`; `process_start`; `editor_open`; `window_info`;
  - `pause` "Keep the pointer off the editor. Press Enter to start.";
  - for each of VoiceMode (1 → 1.0), MacroWeight (100 → 0.8), MorphPosition slider (105 → 0.6, which also serves the
    read-out): `capture` `nc1`, `capture` `nc2`, `set_parameter` (`both`, `processor_first`), `waitSamples` 14400
    (300 ms for the editor timers), `capture` `after`, and `param_string` for 105;
  - 1001 → 1.0, `waitSamples` 14400, `capture`, back (FR-040 UI);
  - `load_preset` Bedrock, `capture`, `load_preset` Morph Span, `capture` (FR-041 UI);
  - `pause` "Drag the MacroWeight knob once, then press Enter." (check 5);
  - `content_scale` 1.0, then 2.0 (FR-044, last, FR-047);
  - `pause` "Close the editor window now, then press Enter." (the edge case), then `get_parameter` and `readback`
    after it;
  - `snapshot`; `stop`.

  Each `capture` path goes under `F:/tmp/krate-demo-probes/P1-04/` and carries a `label`. No note sounds during
  capture pairs.
- **`l1-dedicated-opening`** (Session B, `"seedUpdateCheck": false`): `load`, `process_start`, `editor_open`,
  `waitSamples` 480000 (10 s), `capture`, `snapshot`, `stop`.
- **`l1-window-stdio`** (Session C, for `ipc-probe.mjs --mode stdout --window`): `load`, `process_start`, `editor_open`,
  `waitSamples` 2,880,000, `load_preset` Bedrock, `snapshot`, `stop`.
- **`l2-l3-change-series`**: `load`, `process_start`, `editor_open`, `window_info`, `pause` "Recorder ready? Press
  Enter.", then one schedule:
  - note 36 on at 0, held to 3,168,000 (66 s);
  - MorphPosition changes from 192,000 (4 s, which leaves a ≥ 2 s no-change interval, FR-035), 20 values alternating
    0 / 1, every 96000, `toController: true`.

  Then `pause` "Open one option menu and hover one control now, then press Enter." (FR-055), `waitSamples` to the
  end, `snapshot`, `stop`.

**Lane:** JSON parse as in T031; `validateSteps` in T040.

### T033 [P] — `evidence/lane-common.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-common.js`, `specs/krate-demo-phase1/evidence/lane-common.test.js`.
**FR / SC:** FR-012, FR-013, FR-046, FR-074, plan §3.10.

**Failing test first** (`lane-common.test.js`, `node:test`, red):
- `parseLaneArgs(['--dry-run'])` → `{ dryRun: true }`;
- `writeRecord` writes under a given records root and refuses a path outside `specs/krate-demo-phase1/evidence/records/`
  or `specs/krate-demo/probes/records/` (throws `/outside records/`). The test passes a temp repo root;
- `confirmOrExit` with an injected answer `'n'` calls the injected `exit(1)`; `'yes'` resolves;
- `spikeExe({ env: { KRATE_DEMO_SPIKE_EXE: 'X' } })` → `'X'`. Default:
  `build/krate-demo-probes/bin/Release/krate_demo_host_spike.exe`.

**Implementation:** CommonJS. Exports:
- `ask`, on `readline` with injectable streams;
- `confirmOrExit`;
- `listingsBefore()` / `listingsAfter(before)`, on `launch-env.mjs` `protectedRoots`, `listRoots`,
  `kratePluginProcesses` and `compareListings`, imported with `await import(pathToFileURL(...).href)`;
- `withLaunchEnv({ plugin, seed }, fn)`: `makeLaunchEnv`; reading 1 (`snapshotAppData`); `fn(launch)`; then
  `checkRemoved`. If the root is still there and the marker is present, it deletes it and records that;
- `writeRecord`, `spikeExe`, `parseLaneArgs`, `repoRoot`.

It holds no URL and no print of a password.
**Lane:** L-NODE on `lane-common.test.js`.

### T034 [P] — P1-09 documentation entry: the other audio routes (FR-025)

**Files:** `specs/krate-demo/probes/records/P1-09/entry.md`.
**FR / SC:** FR-025, SC-027, R15. **Probe task** (a documentation measurement: research with WebFetch).
- **Question:** what would each of host audio output to a device, a virtual audio device and OBS audio capture need:
  API or driver, an install on the user's machine, sample-rate control, latency knowledge, and alignment with video?
- **Procedure:** read the current docs and quote each fact with its URL and version: the WASAPI docs on
  learn.microsoft.com, one virtual-device product's docs (VB-CABLE or similar), and the OBS audio-capture docs. Record
  a line "measured in L2 item 2" where OBS's assessment comes from L2.

**Output:** the entry in T004's six-field layout. Rule 7 of check-records: **every** line that ends a sentence carries
an `https://` URL or a `P1-NN`. Environment: the six labels, with "n/a: documentation entry" for module, class ID and
plugin version. No claim from memory. A page that cannot be fetched is named as such, and no claim is made.
**Lane:** T055 runs check-records' rule 7 over the assembled entry (after T053).

### T035 [P] — P1-16 documentation entry: direct capture from the host (FR-053)

**Files:** `specs/krate-demo/probes/records/P1-16/entry.md`.
**FR / SC:** FR-053, SC-027. **Probe task** (documentation). Not built.
- **Question:** which Windows API would direct capture use, and what would it need?
- **Procedure:** cite, with URL and version:
  - Windows Graphics Capture `IGraphicsCaptureItemInterop::CreateForWindow` (plan PD6 URL);
  - `PrintWindow` (plan PD6 URL), and P1-04's capture evidence once L1 has run (cite `P1-04`);
  - the Desktop Duplication API (monitor-level), for contrast;
  - what each needs: OS version, a frame pacing source, an encoder.

Layout and rule 7 as T034.
**Lane:** as T034.

### T036 [P] — P1-25 documentation entry: libraries and frameworks (R3)

**Files:** `specs/krate-demo/probes/records/P1-25/entry.md`.
**FR / SC:** SC-028, R3. **Probe task** (documentation).

**Content:**
- The VST3 SDK, version 3.8.1, MIT. Cite `extern/vst3sdk/pluginterfaces/vst/vsttypes.h:26` and
  `extern/vst3sdk/LICENSE.txt:1` (SC-028; re-open both and quote the lines).
- At least two other hosting candidates, each with URL, version and licence, read from their current pages: the JUCE
  `juce_audio_processors` hosting and Carla's backend library. Add any other the docs show as maintained.
- One line per candidate on maintenance (last release date from its page) and fit with the repo's licensing and
  platforms.

Layout as T034.
**Lane:** as T034.

### T037 [P] — P1-24, REAPER column

**Files:** `specs/krate-demo/probes/records/P1-24/reaper.md`.
**FR / SC:** FR-071, FR-084, SC-026, SC-028. **Probe task** (documentation: ReaScript, OSC and web remote docs, with
version).

**Output:** one line per hosting.md row 1 to 12 (T004), as `<row label>: <cell text>`. Every cell has an `https://`
URL with the version, or `not verified: <reason of at least 3 words>`. Rows 3, 4, 5 and 12 must carry a URL (plan
§3.8 rule 4).
- Row 12 reads `has` or `has not`, with the URL: does REAPER have an in-process extension mechanism (e.g. its
  extension SDK / ReaScript API running in the host process) that could reach a plugin's `IEditController`?
- If `has`: one paragraph naming the mechanism and what it would need (FR-084: Q1 then becomes "open for the user").

**Lane:** as T034.

### T038 [P] — P1-24, Carla column

**Files:** `specs/krate-demo/probes/records/P1-24/carla.md`.
**FR / SC:** FR-071, FR-084, SC-026, SC-028. **Probe task** (Carla documentation, plus source URLs at a tag or commit).

**Output:** as T037, for Carla. The in-process extension row reads `has` / `has not` with a doc or source URL.
**Lane:** as T034.

---

## G3 — Spike compile, zero warnings, smoke (sequential)

### T040 — Compile the spike, fix every error and warning, smoke-run it, run the Node sweep

**Files:** any file under `apps/krate-demo/probes/host-spike/src/` (fixes only; a public declaration changes only to
fix a compile error, named in the notes); `specs/krate-demo/probes/records/smoke/T040.md`.
**FR / SC:** FR-001, FR-003, FR-007, FR-062 (spike end), PD10, PD12; SC-002, SC-003, SC-007 and SC-031 (Node half).

Steps, one heavy job at a time:
1. **L-SPIKE build** (incremental). Fix until build exit 0 and `check-build-warnings.js` exit 0. Silence a warning
   only in an SDK TU, on `krate_demo_spike_sdk_glue`, with a one-line reason (FR-003). Never in spike code.
2. **Smoke runs**, with no plugin loaded and no window (headless). Each through a Node script under
   `F:/tmp/krate-demo-probes/smoke/` that imports `probe-driver.mjs` `launchSpike` and `launch-env.mjs`:
   - a bad option → exit 2;
   - started with a real-looking `APPDATA` (a temp dir **without** the marker parent) → exit 6, with the refusal
     message, and the temp dir still exists (PD10: no deletion without the marker);
   - a proper launch env, stdio:
     - `ready` arrives with `"probe": 1`;
     - `echo` and `echo_ui` return their payload;
     - the log names `ipc` and `ui` as the answering threads;
     - 50 × `clock_sync`, with `clock.mjs` `calibrate` giving a bound;
     - a request with `"probe": 2` → error -32001, and the spike keeps answering;
     - `param_info` before `load` → -32010;
     - `stop` → exit 0, `appDataListing` present, and `checkRemoved` true;
   - the same over `--transport socket`, connected to `127.0.0.1` only.
3. **Step files:** `validateSteps` on every T031 file with `allowPause:false` (all pass), and on every T032 file with
   `allowPause:true` (pass) and `allowPause:false` (each throws).
4. **L-NODE-ALL** with `--test-skip-pattern="real tree"`, then the four checks' real-tree cases on their own:
   `node --test --test-name-pattern="real tree" "apps/krate-demo/probes/checks/*.test.mjs"`. All the files now exist.

**Record:** `records/smoke/T040.md`, with each smoke command and its observed exit code and reply.
**Done when:** every step passes. The final build log is quoted (last 5 lines) in the notes.

---

## G4 — Probe programs and lane scripts [P]

All lane scripts (T045 to T050) are CommonJS, use `lane-common.js`, follow plan §3.10's six steps, and accept
`--dry-run`. A dry run:
- imports every module the lane uses;
- validates its step files (`allowPause: true`);
- checks that the spike exe and the Profundum bundle paths exist;
- prints the plan of what it would do;
- exits 0.

It spawns nothing and touches no recorder. Lane scripts print no URL (rule 5) and never print the OBS password. **No
agent runs a lane script without `--dry-run`.** Their real runs are main-loop lanes (L-MAIN), so each of these tasks
returns with notes "deferred to the main loop at close: run `node specs/krate-demo-phase1/evidence/<script>`".

### T041 [P] — `driver/run-headless.mjs`

**Files:** `apps/krate-demo/probes/driver/run-headless.mjs`.
**FR / SC:** FR-006, FR-011, FR-013, FR-022, FR-031 check 2, FR-036, FR-037, FR-041, FR-042, FR-060 to FR-064, PD13,
PD15; SC-005, SC-010, SC-012, SC-014, SC-015 (counts), SC-016, SC-017, SC-032. **Probe program.**
- **Question:** the agent-runnable half of Milestone 1.
- **Measurement:** the jobs below, each a child process with one command line (FR-006). Records go to
  `specs/krate-demo/probes/records/P1-NN/`, media to `F:/tmp/krate-demo-probes/P1-NN/`.

**Behaviour** (plan §3.4 "`driver/run-headless.mjs`", binding):
- Before any spawn:
  - `validateSteps(..., { allowPause:false })` on every step file used;
  - print the job list and the estimated wall clock (audio seconds / jobs). **Refuse to start if the estimate exceeds
    300 s**, printing it. The caller then defers the run (rule: a measurement longer than about 5 minutes is a main-loop
    lane).
- CLI: `node run-headless.mjs [--jobs N] [--only <job name>] [--dry-run]`. `--only` runs one job alone (T051 uses it to
  re-run a failed job before calling it a defect, plan R6).
- Jobs, at most `--jobs` at a time (default 4, PD13):
  1. SC-005 refusals: seven cases (three roots, upper case, forward slashes, `..`, a junction made with
     `fs.symlinkSync(target, path, 'junction')`) in a temp stub layout, with `LOCALAPPDATA`, `CommonProgramFiles` and
     `CommonProgramFiles(x86)` redirected (plan §6). Each must exit 3 with the FR-011 message and no `Module::create`
     log line.
  2. `p1-01-load`.
  3. `p1-02-pacing`.
  4. `p1-03-param-path`.
  5. The six render-pair runs (three files × `--variant with|without`).
  6. `p1-07-midi` twice (runs 1 and 2).
  7. `p1-10-presets`.
  8. `p1-11-reset` × variants `routes`, `fresh-default`, `fresh-preset`.
  9. `p1-12-q15`.
  10. `p1-32-schedule`.
  11. `ipc-probe.mjs` with each of `--mode functional`, `--mode stdout`, `--mode containment`, `--mode version` (T042's
      CLI).
- Per job:
  - FR-013 listings before and after (`launch-env.mjs`), the comparison outcome and the Krate module processes;
  - `env.json` with the FR-006 sub-fields: `git rev-parse HEAD`; module path, size and mtime; class ID; plugin version
    from `load`'s `classInfo.version`; Windows build (`os.release()` and `ver`); tool versions (node, spike exe
    mtime);
  - `command.txt`;
  - `result.json`;
  - the redirected `APPDATA` path and `checkRemoved`.
- Analysis (records only; no thresholds invented):
  - P1-02: blocks, WAV frames = blocks × 256, context dumps of block 0 and the last block; lateness written as
    `"provisional": true`;
  - P1-03: readback within 1e-6, VoiceMode exactly 0 / 1, handler calls, output parameter changes, `thread_check`
    before / after;
  - P1-04 check 2: `judgeRenderPair` per parameter, on schedule-relative samples (PD15);
  - P1-07 / P1-08: `findOnset` per note against its scheduled sample (bar 480 samples); rise ≥ 40 dB; release RMS;
    onset equality across runs; `alignedNullDb` between the runs; the six stop-step log lines quoted;
  - P1-10 / P1-11 / P1-12: return values, readbacks, state-byte equality, reset times, the 2 s null depth of each
    route against its fresh reference (`routes` vs `fresh-default` for `set_state` and `recreate`, vs `fresh-preset`
    for `preset`), with both bases;
  - SC-032: every `applied` line has `scheduledSample === appliedSample`, and no live `set_parameter` or `note` was
    logged between the first and the last entry.
- It prints one summary line per job, and exits non-zero if any functional bar of SC-010, SC-012, SC-014 to SC-017 or
  SC-032 fails (plan §3.4).

**Lane:** `node --check`; `node run-headless.mjs --dry-run` (validate, print the plan, spawn nothing) exits 0. The real
run is T051.

### T042 [P] — `ipc/ipc-probe.mjs`

**Files:** `apps/krate-demo/probes/ipc/ipc-probe.mjs`.
**FR / SC:** FR-060 to FR-064, FR-083 (Q2); SC-015, SC-016, SC-021 (window count), SC-029 (times). **Probe program.**
- **Question:** R5, R26, R27, Q2.
- **Measurement:** plan §3.5, every mode.

**Behaviour:** plan §3.5 (binding). The CLI is
`node ipc-probe.mjs --mode functional|timing|stdout|containment|version [--window] [--record <P1-NN dir>]`.
- `functional`: 8 series × 10,000 round trips of a 200-byte payload, each request carrying a unique sequence number.
  Lost, duplicated and malformed messages are counted. The answering thread is read from the log. Times are printed
  with `"provisional": true`.
- `timing`: refuses unless `KRATE_DEMO_L5=1`. Median, p99, max and jitter, and `echo_ui` minus `echo` medians.
- `stdout`: `--stdout-guard off`; load, 60 s processing, a preset load, stop. Every byte that is not a valid probe
  message is counted. `--window` (L1 only) uses `l1-window-stdio.json`, and refuses unless `--allow-window` is passed
  by the lane script.
- `containment`:
  - hang: a 2 s timeout, then `child.kill()`, with the exit code;
  - crash: `(code >>> 0) === 0xC0DE0001` (plan R13), with the raw value;
  - the client stays alive, and the log survives;
  - dump folders listed before and after: `f:/tmp/crashdumps` (`tools/test-crash-dumps.js:23`, plan §1.1) and
    `%LOCALAPPDATA%\CrashDumps`.
- `version`: both FR-062 cases.

Every run goes through `launchSpike` with a redirected `APPDATA`.
**Lane:** `node --check`; `node ipc-probe.mjs --mode timing` without `KRATE_DEMO_L5` exits non-zero with its refusal
message, spawning nothing. The real runs are T051 (agent modes) and L1 / L5.

### T043 [P] — `capture/obs-probe.mjs`

**Files:** `apps/krate-demo/probes/capture/obs-probe.mjs`.
**FR / SC:** FR-050, FR-051, FR-054, FR-055, DS8; SC-022. **Probe program** (L2 and L4 only).
- **Question:** R14, Q12. Can OBS be driven, isolated and restored, and what are its numbers?

**Behaviour:** plan §3.6 "`capture/obs-probe.mjs`", steps 1 to 10, and "Setting requests only inside the probe profile"
(binding). The only setting path is an `inProbeProfile(fn)` helper. Exports:
- `obsNotRunningCase({ url })`: connect fails within 5 s, and the error is recorded.
- `obsCapture({ window: {title, className, exe}, recordDir, minSeconds: 60, during: async (ctx) => {}, log, prompt })`
  runs steps 1 to 8. It then awaits `during(ctx)`, which the lane uses to upload the change series and prompt for
  FR-055. Then steps 9 and 10. It returns the record: versions, isolation snapshots before and after, the transform,
  `GetStats` at start and stop, `t_send` / `t_active` on `process.hrtime.bigint()`, `outputPath`, the leftover
  collection named, and every request error with `code` / `comment`.

No module-level side effect. The password comes only from the environment (`obs-client.mjs`).
**Lane:** `node --check`; `node -e "import('./apps/krate-demo/probes/capture/obs-probe.mjs').then(m=>console.log(Object.keys(m)))"`
lists both exports. Never connects in an agent run.

### T044 [P] — `capture/ffmpeg-probe.mjs`

**Files:** `apps/krate-demo/probes/capture/ffmpeg-probe.mjs`.
**FR / SC:** FR-052, SC-023. **Probe program** (L3 only).

**Behaviour:** plan §3.6 "`capture/ffmpeg-probe.mjs`" (binding). Export
`ffmpegCapture({ title, outPath, minSeconds: 60, during, ffmpegExe })`:
- spawns `ffmpeg -hide_banner -f gdigrab -framerate 60 -draw_mouse 0 -i title=<title> -c:v libx264 -preset ultrafast -crf 0 -progress pipe:1 -y <outPath>`;
- parses progress with `ffmpeg-progress.mjs`;
- start delay = spawn → first `frame>0` report, on `process.hrtime.bigint()`;
- ends with `q` on stdin after `minSeconds` and `during`;
- returns the progress records, dropped and duplicated frames, and the exit code.

`ffmpeg` is found in `KRATE_DEMO_FFMPEG` or on `PATH`. If it is missing, it fails with a message naming both.
**Lane:** `node --check`; import lists the export. Never spawns `ffmpeg` in an agent run.

### T045 [P] — `lane-l0-profundum-bundle.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-l0-profundum-bundle.js`.
**FR / SC:** SC-025. **L-MAIN lane script.**

**Behaviour:**
- If `build/windows-x64-release/VST3/Release/Profundum.vst3` exists, it writes `evidence/records/l0-profundum-bundle.md`
  with "not needed", the bundle's size and mtime, and exits.
- Otherwise:
  1. it asks the user to unload Profundum from every host and confirm;
  2. it runs `"C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target Profundum -- -m:2 /nr:false`
     with its log at `F:/tmp/krate-demo-probes/l0-build.log`;
  3. it runs `node tools/check-build-warnings.js` on that log;
  4. it records the confirmation, the exit codes and the warning count.

**Lane:** `node --check`; `--dry-run` exits 0. Deferred to the main loop at close.

### T046 [P] — `lane-l1-window-roundtrip.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-l1-window-roundtrip.js`.
**FR / SC:** FR-031 (checks 1, 3 to 6), FR-034, FR-040, FR-041, FR-044, FR-045, FR-046, FR-047, FR-061 (window);
SC-011, SC-020, SC-021, SC-033, SC-034. **L-MAIN lane script.**

**Behaviour:** plan §10 row L1 (binding).
- **Session A:** `l1-window-roundtrip.json` through `withLaunchEnv({ seed: true })` and `runSteps` with a readline
  `prompt`.
  - Before the first capture pair, one capture is shown to the user: "Does this image show the editor?" (plan R2). A
    "no" stops the lane and records the R2 fallback as needed.
  - Then `image-pair.mjs` on each control's rect (`rect.mjs`, `rects-profundum.json`): PNG crops (`png.mjs`) of each
    no-change pair and change pair, under `records/P1-04/`.
  - For check 4, the `param_string` text, and the user's answer to "Does the crop show '<text>'?".
  - Check 5's gesture calls, from the log.
  - The scale calls (SC-033).
  - The three `APPDATA` readings (§3.4).
- **Session B:** `l1-dedicated-opening.json`, unseeded, a fresh `APPDATA`. Then: did a check start (log or
  `update_state.json` in readings 2 and 3), and the user's answer to "Is an update banner visible in this capture?".
- **Session C:** `node apps/krate-demo/probes/ipc/ipc-probe.mjs --mode stdout --window --allow-window --record ...`, and
  the user's answer to "Did a console window appear?".
- Listings before and after (FR-013). Writes the P1-04, P1-06, P1-10 / P1-12 / P1-13 UI parts, P1-21 (window count)
  and P1-23 records, and `evidence/records/l1.md`.
- It prints first: never open the preset browser (plan §6).

**Lane:** `node --check`; `--dry-run` exits 0. Deferred to the main loop at close.

### T047 [P] — `lane-l2-obs-capture.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-l2-obs-capture.js`.
**FR / SC:** FR-035, FR-050, FR-051, FR-054, FR-055, FR-008; SC-022, SC-033, SC-034. **L-MAIN lane script.**

**Behaviour:** plan §10 row L2 and plan §3.6 (binding):
- `obsNotRunningCase` first, with the user asked to keep OBS closed; then the user starts OBS;
- the spike in window mode, seeded, with `l2-l3-change-series.json`;
- `clock_sync` × 50, then `calibrate`;
- `obsCapture` with `during` = upload the change series, then the FR-055 prompt;
- then the analysis:
  - `ffprobe` count, duration and rate;
  - the first-packet timestamp;
  - `video.mjs` crop of the mapped rect (through `GetSceneItemTransform`), then `frames.mjs` threshold and delays
    (median, max, count);
  - the uncertainty budget terms (FR-054);
  - `identicalShare` over the moving interval;
  - `contentShares`;
  - six PNG frames, with the user's "editor / black / lock screen / other" answer each.
- Records P1-05, P1-14, P1-17, P1-18 and `evidence/records/l2.md`. It tells the user the `krate-demo-probe` scene
  collection was left behind, unless OBS ran portable (DS8).

**Lane:** `node --check`; `--dry-run` exits 0 (`ffmpeg` / OBS presence not required in a dry run). Deferred to the
main loop at close.

### T048 [P] — `lane-l3-ffmpeg-capture.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-l3-ffmpeg-capture.js`.
**FR / SC:** FR-008, FR-052, FR-083 (Q12 share); SC-023, SC-034. **L-MAIN lane script.**

**Behaviour:** plan §10 row L3:
- the spike in window mode, seeded;
- `clock_sync` × 50;
- the same change series;
- `ffmpegCapture`;
- the analysis: `contentShares`, the identical share, frame count and duration, and the six-frame answer.

Records P1-15 and `evidence/records/l3.md`.
**Lane:** `node --check`; `--dry-run` exits 0. Deferred to the main loop at close.

### T049 [P] — `lane-l4-unattended.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-l4-unattended.js`.
**FR / SC:** FR-056; SC-024, SC-034. **L-MAIN lane script.**

**Behaviour:** plan §10 row L4:
- the L2 setup twice, each with its own `clock_sync` × 50;
- no prompt while a run is in progress;
- before run 2 it prints "Lock the workstation (Win+L) now" and waits 15 s;
- each run records completion, WAV completeness (`wav.mjs` not truncated, frames = blocks × 256), the OBS frame
  count against the length, and `contentShares`;
- after both, the six-frame question per run.

Records P1-19 and `evidence/records/l4.md`.
**Lane:** `node --check`; `--dry-run` exits 0. Deferred to the main loop at close.

### T050 [P] — `lane-l5-timing.js`

**Files:** `specs/krate-demo-phase1/evidence/lane-l5-timing.js`.
**FR / SC:** FR-022, FR-060, FR-064; SC-029. **L-MAIN lane script.**

**Behaviour:** plan §10 row L5:
1. the user confirms that nothing else runs;
2. `tasklist` is recorded;
3. a 20 s settle;
4. `node apps/krate-demo/probes/driver/probe-driver.mjs --steps .../p1-02-pacing.json --record L5/P1-02`;
5. `KRATE_DEMO_L5=1 node apps/krate-demo/probes/ipc/ipc-probe.mjs --mode timing --record .../records/L5/P1-20`.

Figures are written without the word "provisional" under `specs/krate-demo/probes/records/L5/`. Also writes
`evidence/records/l5.md`.
**Lane:** `node --check`; `--dry-run` exits 0. Deferred to the main loop at close.

---

## G5 — Agent-run probes and records (sequential)

### T051 — Run the headless probe lane, fix what it finds, write the records

**Files:** `specs/krate-demo/probes/records/{P1-01,P1-02,P1-03,P1-04,P1-06,P1-07,P1-08,P1-10,P1-11,P1-12,P1-20,P1-21,P1-22}/**`
(the headless parts); fixes to any file under `apps/krate-demo/probes/` named in the notes (a spike fix rebuilds with
L-SPIKE).
**FR / SC:** SC-005, SC-010, SC-012, SC-014, SC-015 (counts and version cases), SC-016, SC-017, SC-032. **Probe run.**

Steps:
1. Confirm the bundle exists (`Profundum.vst3`, size and mtime). If it is absent, stop: L0 is needed. Return
   "deferred to the main loop at close: run `node specs/krate-demo-phase1/evidence/lane-l0-profundum-bundle.js`, then
   re-run T051".
2. L-HEADLESS, detached, waits ≤ 270 s. If `run-headless.mjs` refuses because its estimate exceeds 300 s, return
   "deferred to the main loop at close: run `node apps/krate-demo/probes/driver/run-headless.mjs --jobs 4`".
3. A failed job:
   - re-run it alone (`--jobs 1 --only <job>`) before calling it a defect (plan R6);
   - a real spike or driver defect is fixed, the spike rebuilt (L-SPIKE incremental, warnings check), and the job
     re-run;
   - a failed **bar** is a result, never "fixed" by changing the bar, the schedule or the plugin (FR-080).
4. Check every record directory has `command.txt`, `env.json`, `result.json`, the listings and `checkRemoved: true`
   (SC-017).

**Done when:** `run-headless.mjs` exits 0, or every non-zero job is a recorded measured outcome, with the reason
quoted in the notes. Every timing figure is marked provisional. No WAV or media file is under `specs/`.

### T052 — SC-030 local configure comparison

**Files:** `specs/krate-demo/probes/records/SC-030/local.md`.
**FR / SC:** FR-002, SC-030 (local half).

Steps (plan §7's SC-030 row), one configure at a time, each detached with ≤ 270 s waits:
1. `git worktree add F:/tmp/krate-demo-probes/wt-base 35e99b85` (outside the repo dir).
2. Configure `F:/tmp/krate-demo-probes/cfg-base` from the worktree with the preset's generator and defaults:
   `-G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`
   (`CMakePresets.json:9-17`, `:34-48` per plan §1.1). Configure only.
3. Configure `F:/tmp/krate-demo-probes/cfg-head` from the repo with the same arguments.
4. Assert, quoting each output:
   - `find F:/tmp/krate-demo-probes/cfg-head -name krate_demo_host_spike.vcxproj` prints nothing;
   - `grep VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=OFF cfg-head/CMakeCache.txt` matches;
   - the sorted cache-variable **names** of the two trees (`sed -n 's/^\([^#/][^:=]*\):.*/\1/p' CMakeCache.txt | sort`)
     differ by that one name only (`diff` output quoted).
5. Delete both trees and the worktree (`git worktree remove --force`).

Record the wall clock of each configure in the notes.
**Done when:** the three assertions hold and the scratch trees are gone.

### T053 — Assemble `results.md` and the `hosting.md` draft

**Files:** `specs/krate-demo/probes/results.md`, `specs/krate-demo/decisions/hosting.md`.
**FR / SC:** FR-006, FR-070, FR-071, FR-083, FR-084; prepares SC-004, SC-026, SC-027, SC-028.

**`results.md`:**
- Fill every entry T051, T034 to T038 can fill, from their JSON records and entry files. Copy numbers; never
  paraphrase (plan §3.9). The Procedure field is the verbatim `command.txt`.
- **P1-02 and P1-20:** write only the functional results (blocks, WAV frames, context dumps; message counts, answering
  threads). Never write a provisional figure, and never the word "provisional" (check-records rule 8). Their timing
  parts stay `pending: L5`.
- Entries and parts that need a lane stay `pending: L<n>`.
- P1-24 is built from `records/P1-24/reaper.md` and `carla.md`.

**`hosting.md`:**
- Fill the Option B columns from T037 and T038.
- Fill the Option A cells that T051's entries or repo files already support, each with a `P1-NN`, a repo `file:line`
  (re-opened this task) or a URL. The cells that need a lane stay `pending: L<n>`.
- Fill the R-answers the headless entries support.
- The rulings stay `pending` until the lanes. Exception: if T037 or T038 found an in-process extension mechanism, Q1's
  verdict is already "open for the user", with `**Mechanism:**` and the URL (FR-083, FR-084).

**Lane:** `node apps/krate-demo/probes/checks/check-records.mjs`. Expected: non-zero, listing only failures caused by
`pending: L<n>` cells and entries. Any other failure is fixed here. Quote the remaining list in the notes; it is the
input of "records close".

---

## G6 — Integration (sequential)

### T054 — SC-001 evidence: clean rebuild and the build-tree checks

**Files:** `specs/krate-demo/probes/records/SC-001/build.md`.
**FR / SC:** FR-001, FR-003, FR-009, SC-001.

Steps (plan §3.1 "SC-001 evidence build"):
1. `"/c/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host_spike --clean-first -- -m:2 /nr:false > F:/tmp/krate-demo-probes/build-spike-clean.log 2>&1`,
   detached.
2. `node tools/check-build-warnings.js F:/tmp/krate-demo-probes/build-spike-clean.log` exits 0.
3. `grep -E "(Iterum|Disrumpo|Ruinae|Innexus|Gradus|Membrum|Seraphis|Vorago|Profundum)\.vcxproj|KrateDSP|KratePluginsShared" F:/tmp/krate-demo-probes/build-spike-clean.log`
   prints nothing.
4. `grep "VSTWORK_BUILD_KRATE_DEMO_PROBES:BOOL=ON" build/windows-x64-release/CMakeCache.txt` prints nothing.

The record quotes each command, its exit code and the log's last 5 lines. If a later main-loop lane changes a spike
source (plan R2), this task's commands are re-run at "records close" (T056).

### T055 — Agent sweep: Node tests, checks, dry runs, SC-006, repo lints

**Files:** `specs/krate-demo/probes/records/SC-sweep/T055.md`.
**FR / SC:** SC-002, SC-003, SC-006, SC-007, SC-031; FR-014, FR-080 to FR-082.

Run, each quoted by its last lines:
1. **L-NODE-ALL**, without a skip pattern (the real-tree cases included). `# fail 0`.
2. `node apps/krate-demo/probes/checks/no-input-injection.mjs` and its `--self-test`; `spike-isolation.mjs` and
   `--self-test`; `no-ai-no-network.mjs` and `--self-test`; `check-records.mjs --self-test`. Exit 0 each.
   `check-records.mjs` on the real records is expected to fail only on `pending: L<n>` (as T053).
3. Each lane script with `--dry-run` (T045 to T050). Exit 0 each.
4. (Removed: T-PORT. `tools/check-portability.js` is not run in this phase: DS3, user ruling of 2026-12-13.)
5. **SC-006:**
   - `git diff --name-only 35e99b85 -- plugins dsp tests extern` prints nothing;
   - `git status --porcelain --untracked-files=all | grep -E "^.. (plugins|dsp|tests|extern)/"` prints nothing;
   - `git status --porcelain --untracked-files=all | grep -E "apps/krate-demo/.*(package\.json|package-lock\.json|tsconfig\.json|node_modules)"`
     prints nothing;
   - `git diff --name-only 35e99b85 -- tools .github` prints nothing (scope fence, rule 1).
6. **Repo lints**, each exit 0:
   - `node tools/lint-serial-test-runs.js`;
   - `node tools/lint-test-scope.js`;
   - `node tools/lint-tidy-scope.js`;
   - `node tools/lint-odr.js` (it does not reach `apps/`, `tools/lint-odr.js:31-37`; it is run because C++ changed);
   - `node tools/lint-float-bit-goldens.js` (the compliance stage's CC-lints list names it).

   Plugin lints (`lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`)
   are **not needed**: no plugin changed (SC-006 above). The record says so with that evidence.

**Done when:** every item passes. A red is fixed in the owning file (named in the notes), and the item is re-run.

### T056 — `lanes.md` final, the PENDING-CI list, the CI statement, the close list

**Files:** `specs/krate-demo-phase1/evidence/lanes.md`.
**FR / SC:** FR-074; SC-030 (CI half), plus every `pending-lane` SC.

Complete `lanes.md` (T004's skeleton). One section per lane no agent runs, each with: the SC ids it proves, what the
user does first, the exact command, the record file, and the expected duration (plan §10).

| Lane | SCs | The user first | Command | Record |
|---|---|---|---|---|
| L0 | SC-025 (only if the bundle is absent; T051 recorded it present) | Unloads Profundum from every host and confirms | `node specs/krate-demo-phase1/evidence/lane-l0-profundum-bundle.js` | `specs/krate-demo-phase1/evidence/records/l0-profundum-bundle.md` |
| L1 | SC-011 (with SC-002, SC-007, SC-010), SC-020, SC-021, SC-033 (L1), SC-034 | Keeps the machine free about 5 min, pointer off the editor; never opens the preset browser; answers each crop question; drags MacroWeight once; closes the editor once when asked | `node specs/krate-demo-phase1/evidence/lane-l1-window-roundtrip.js` | P1-04, P1-06, P1-10 / P1-12 / P1-13 UI, P1-21 window, P1-23; `evidence/records/l1.md` |
| L2 | SC-022, SC-033 (L2), SC-034 | Installs FFmpeg, then OBS (33.0.3+) or a portable OBS; enables the websocket on 4455; sets `KRATE_DEMO_OBS_PASSWORD` in the lane's shell; starts OBS when told; opens one option menu and hovers one control when asked | `node specs/krate-demo-phase1/evidence/lane-l2-obs-capture.js` | P1-05, P1-14, P1-17, P1-18; `evidence/records/l2.md` |
| L3 | SC-023, SC-034 | FFmpeg (`n9.1`+) on `PATH` or `KRATE_DEMO_FFMPEG` | `node specs/krate-demo-phase1/evidence/lane-l3-ffmpeg-capture.js` | P1-15; `evidence/records/l3.md` |
| L4 | SC-024, SC-034 | Starts the script and leaves; locks the workstation for run 2 when told; answers the six-frame questions on return | `node specs/krate-demo-phase1/evidence/lane-l4-unattended.js` | P1-19; `evidence/records/l4.md` |
| L5 | SC-029 (and SC-015's times) | Confirms no build, gate, agent lane or heavy program runs; leaves the machine idle | `node specs/krate-demo-phase1/evidence/lane-l5-timing.js` | P1-02 lateness and P1-20 times under `specs/krate-demo/probes/records/L5/`; `evidence/records/l5.md` |
| CI | SC-030 (CI half) | Pushes a pull request to `main` | CI runs `ci.yml` | the job logs, quoted in compliance |
| Records close (main loop) | SC-004, SC-026, SC-027, SC-028 | — | After the lanes: fill every `pending: L<n>` in `results.md` and `hosting.md` from the lane records (T053's rules); give each ruling its FR-083 verdict; then `node apps/krate-demo/probes/checks/check-records.mjs` exits 0. If any lane changed a spike source, re-run T054's commands. | `results.md`, `hosting.md`, `records/SC-001/build.md` |

Also:
- **Not needed in this phase**, with reasons (spec "Lanes that need the user"):
  - pluginval and `tools/gen-screenshots.js`: no plugin change;
  - an authoring trial and voice files: no format yet;
  - the CPU lane: no timing test case;
  - clang-tidy: DS3;
  - a WSL build: Windows-only spike.
- **CI workflow additions:** none.
  - `ci.yml` already triggers on `CMakeLists.txt` (`.github/workflows/ci.yml:3-21`, read this session).
  - The spike is OFF by default, so no CI leg builds it (FR-002).
  - `demo-ci.yml` is Phase 4's (plan §8).
  - Nothing is written under `.github/`.
- **PENDING-CI list** (below), copied into `lanes.md`.

---

## PENDING-CI (macOS and Linux evidence; only the user can trigger it)

| SC | CI job (`.github/workflows/ci.yml`) | Assertion that proves it |
|---|---|---|
| SC-030 | `build-windows` (`:468`, "Windows (MSVC)") | concludes green; "Configure CMake" (`:545`) and "Build All Targets" (`:553`) logs contain no line with `krate_demo_host_spike`; "Compiler warning check" (`:618`) passes |
| SC-030 | `build-macos` (`:813`, "macOS (Clang)") | as above for steps `:858`, `:867`, `:926` |
| SC-030 | `build-linux` (`:1340`, "Linux (GCC)") | as above for steps `:1394`, `:1405`, `:1456` |

No other SC makes a macOS or Linux claim: the spike is Windows-only by Q3 and DS1 (plan §7 "macOS / Linux").

---

## Points for the user (decisions this task list takes or leaves open)

1. **Workflow gate vs FR-009.** Decided (plan review, 2026-12-13): the build stage runs with `args.build_tree`, so
   the gate builds the spike in `build/krate-demo-probes` (see the dispatch instructions).
2. **T-PORT (plan PD12, §13).** Decided: dropped. DS3 holds; PD12's guards stay.
3. **`bcrypt` link (T001, T015).** The plan requires SHA-256 in the spike (capture, stop listing) but names no
   implementation, and plan §3.1's link line has no `bcrypt`. This list uses Windows CNG. Decided: accepted.
4. **Additions to plan §3.4's driver:**
   - the `variants` / `variant` mechanism (T023), so one step file carries a with / without render pair or FR-042's
     fresh references;
   - the lane scripts' `--dry-run` (G4), so agents can verify the lane scripts without running a lane;
   - `checks/scan.test.mjs` (T003), a test of the shared scanner.

   None changes an FR or an SC. Decided: all kept.
5. **`findOnset` window grid (T018).** Non-overlapping 1 ms windows from the event sample, so an onset is quantised to
   1 ms (bar: 10 ms; repeatability compares the same grid in both runs). Decided: accepted.
6. **Documentation entries (T034 to T038)** need the agent to fetch the current docs pages. A page that cannot be
   fetched is recorded as such, never filled from memory.
7. **Plan §13's points** were decided by the user on 2026-12-13 (plan §13; the spec's Clarifications, session "plan
   review"): PD13 4 concurrent headless jobs, the R2 fallback, FR-051, FR-052 / FR-056, FR-013 (never open the
   preset browser) and the PD15 anchors, all as planned.
