# Krate Demo Phase 25: Later MIDI Actions. Technical plan

**Spec:** `specs/krate-demo-phase25/spec.md` (FR-001 to FR-019, FR-030 to FR-059, SC-001 to SC-023, DS1 to DS14; step 0 adds FR-020, FR-021
and SC-024, section 0.1).
**Roadmap:** `specs/Krate-demo-roadmap.md:1952-1974`. **Date:** 2026-12-26. **Branch:** `feat/krate-demo`.
**Platform:** Windows only (Q3). **The application contains no AI** (S1): nothing here calls a model, a speech service or an MCP server.

## 0. Reading guide and corrections to the spec

Abbreviations: `KD/` = `apps/krate-demo/`, `EV/` = `specs/krate-demo-phase25/evidence/`, `SDK/` = `extern/vst3sdk/`. A path without a
prefix is under `apps/krate-demo/`. A `file:line` is the tree at `9dcc58d6e`, whose code equals `edd7cdaa2`, the commit the spec cites (the
one commit between them changes documents only). Tasks that move code must find the function by its name, not by the line.

What the plan corrects or completes. None relaxes a requirement; each names the requirement it serves. Four of them say something that the
spec does not say yet: C1 (FR-041, FR-043), C3 (FR-038, for one case), C9 and C10 (behaviour without a requirement of its own). Their text goes
into `spec.md` in step 0 of section 8.5, before any code, word for word as in section 0.1. So the compliance check, `FORMAT.md` and the code
read the same rule. S10 of that section is about lane W25.

| # | Point | What this plan does |
|---|---|---|
| C1 | FR-041 gives `programs` only `channels` and `count`, but FR-037 wants the new value of a program parameter that is in the catalog to be known. That needs its semantic ID | `programs[]` gets an optional `parameterId`, present only when the program parameter is a catalog parameter (as in `controllers[]`). No product plugin, not the fixture and not the invented plugin have one, so no committed snapshot shows it; a case of `timeline.test.ts` builds a snapshot that does (section 7.2, FR-037). FR-043 says without exception that entries with a `parameterId` do not count. For a program that would be wrong, because the program parameter is the exception of DS4: a `program_change` is allowed there. Texts S1 and S2 of section 0.1 |
| C2 | `timelineFindings` finds a contradiction only when the **earlier** change in the file is a ramp (`src/validator/timeline.ts:305-316`). An event of a `play_events` can come at 1000 ms, inside a ramp that a **later** action starts at 500 ms | The controller check is symmetric (section 3.12). The rule for parameters is not touched |
| C3 | FR-038: "a pedal lifted and pressed at one time counts as never lifted, in either file order". When this is the pedal's last movement and the lift is the later one in the file, the pedal ends up, so `pedal_not_released` is not given (FR-033). The note then holds to the segment's end, as FR-038 says. But the plugin does lift the pedal there, and the release that follows can be longer than the rest of the segment. Nothing would report that | The pedal still counts as never lifted, so Q5's answer and DS14 stand, and the note is held to the segment's end at least. For this one case it sounds until the later of the two times: the segment's end, or the lift plus the release. So a segment that ends too early gets `segment_not_ended` (section 3.12). FR-038 says for a pedal that never goes up "until the segment's end, and only `pedal_not_released` is reported", so this case is an exception to it, and the spec gets it: texts S3 to S5 of section 0.1. Two cases in the SC-010 row |
| C4 | FR-040 says the registry has 60 rules | Confirmed: 58 (50 errors, 6 warnings, 2 review) - 1 error + 2 errors + 1 warning = 51 errors, 7 warnings, 2 review |
| C5 | The dropped assignments are "named in the host log" (FR-001, SC-002). `host.log` notifications are closed per event (`contracts/host-protocol/host-log.schema.json:25-175`) | The line `midi_mapping` is written to the log **file** only, with `HostLog::line`, like the lines `slate` and `setProcessing(false)` today (`host/src/process_loop.cpp`, `finishStopOnUi`). No notification schema changes |
| C6 | `adapter.stop()` first sends `transport.panic` (`src/host/adapter.ts:328-335`, `#panicFirst` :460-467), so the list in its `process.stop` reply is empty after the adapter's own panic | FR-015 is met as for notes today: `stop()` returns the reply of `process.stop`; what the panic before it returned is in `#lastPanicReleased` and in the session record. SC-005 tests the host's own stop with raw requests, where the list is full |
| C7 | The version string is pinned in a host test (`host/tests/slate_drawn_test.cpp:169`, :177) | Changed to 0.4.0 in the step that raises the version |
| C8 | `expandMidi` is at `src/host/midi.ts:138`; the handled restart bits are at `host/src/component_handler.cpp:53-55` | Line numbers only |
| C9 | A dump index is not stable during a run. `plugin.listParameters` is not refused while processing, and after `kParamValuesChanged` or `kParamTitlesChanged` it publishes a new dump (`host/src/host_methods.cpp:445-457`, `host/src/component_handler.cpp:206-212`). FR-009 and FR-010 need each parameter to keep one place for the whole run | The run keeps the dump it started with, and every index that reaches its audio thread comes from that one (section 3.5, "One index table per run"). Requirement: FR-020, text S6 |
| C10 | FR-047 replays the file order in the stopped plugin, but `flushStoppedLive` sends **all** held values in one `process()` call at every `state.capture`, also those an earlier capture has sent, and a value set again keeps its old place (`host/src/process_loop.cpp:801-810`, :839-869) | Each capture sends only what was set since the last one, and the walk captures before and after a program (sections 3.5 and 3.14). Every value stays queued for the next start, as Phase 5 FR-144 says. That FR also says that a capture delivers "the values `param.set` queued since the last run", which this narrows. Requirement: FR-021, text S7 |

### 0.1 The text that step 0 puts into `spec.md`

| # | Place | Text |
|---|---|---|
| S1 | FR-041, second bullet, replaced | "`programs`: `channels` and `count`, and `parameterId` only when the program parameter is a catalog parameter." |
| S2 | FR-043, the sentence "Entries with a `parameterId` do not count (DS4)", replaced | "Controller entries with a `parameterId` do not count (DS4). A program entry counts with or without one: the program parameter is the exception of DS4 (DS7)." |
| S3 | FR-038, added to the bullet about equal times | "One case has a second time to respect: the pedal's last movements of the segment share one time, and the last of them in the file is a lift. The pedal is up after it, so `pedal_not_released` is not reported. The note sounds until the later of two times: the segment's end, or the release after the lift (after the note-off, when that comes later). `segment_not_ended` is reported when that is after the segment's end." |
| S4 | SC-010, added | "Pedal down at 0, note-off at 1000 ms, pressed and then lifted at 3000 ms in this file order, and no movement after it: no `pedal_not_released`; the note sounds until 6000 ms in a segment of 6000 ms, and until 5000 ms in one of 4000 ms, which gives `segment_not_ended`. In the other file order: `pedal_not_released` at the press, no `segment_not_ended`." |
| S5 | FR-046, added to the bullet about "Sounding" | "It also says what holds when the pedal's last movements share one time and end with a lift (FR-038)." |
| S6 | section A, new FR | "**FR-020** A run keeps the table of parameter indices it started with, also when the plugin reports another parameter list meanwhile. Every entry, live value and returned default of the run reaches the parameter whose ParamID it was resolved to. A controller or program whose parameter is new since the start is refused with `controller_not_mapped`, and the message advises to stop the run and start it again. After the next start it is accepted. [FR-004, FR-009, FR-010]" |
| S7 | section A, new FR | "**FR-021** While processing is stopped, each value that `param.set` holds for the plugin is delivered by the first `state.capture` after it was set and by no later one. So a capture between two sets gives them an order in the plugin. Every held value still goes into the first block of the next start. This narrows one clause of Phase 5 FR-144 ("the values `param.set` queued since the last run") to the values that no earlier capture has delivered; the rest of that FR stands. [FR-014, FR-047, DS12]" |
| S8 | "FR-020 to FR-029 are not used.", replaced | "FR-022 to FR-029 are not used." |
| S9 | success criteria, new SC | "**SC-024 Indices and order.** Host gate. `KrateDemoHost_RunKeepsItsParameterIndices`: after the double has reported a longer parameter list in another order in the middle of a run, every point still has the ParamID and the value that were sent, the panic returns each moved controller once with its own default, and a controller of a new parameter is refused until the next start. `KrateDemoHost_StoppedProgramKeepsOrder`: with a capture after each step, a Gain, a program and a Gain set while stopped reach the fixture in that order, and the last capture holds the last Gain. [FR-020, FR-021]" |
| S10 | SC-018, new first bullet, and the cell "What is run" of W25 | "Before the runs, the two real-host cases that open an editor window pass: `presentation-fixture.test.ts` and the case 'spec B-13' of `host-real.test.ts`. The build stage leaves them out, and this phase changes the adapter they run through." |

Rules every task follows: nothing is deleted with a wildcard; an agent deletes only what it created, by full name; no agent commits, pushes,
installs, builds a plugin bundle target, runs pluginval, opens an editor window or runs a lane of section 10; helper scripts are Node.js.

---

## 1. Summary

The host learns on the UI thread which parameter each MIDI controller moves (`IMidiMapping`) and which parameter selects a program
(`IUnitInfo::getUnitByBus`, `kIsProgramChange`). It publishes that table with the immutable parameter snapshot. `schedule.upload` gets four
entry kinds. The IPC thread resolves each to a dump index and a normalized value, so the audio thread sees nothing but one more parameter
point. A small set on the audio thread remembers which parameters controllers moved. Panic and stop send those parameters their exact defaults.

Above the host, a controller is known by its MIDI name and never by a ParamID. The snapshot stores what the plugin listens to, the checker
judges it per *target*, the engine sends it in the same list as the notes, and the catalog tells the author what works.

No product plugin changes. No new npm package, no new C++ target, no new method or notification.

Two pieces of the host that exist today are corrected on the way, because this phase depends on them: the indices of a run (C9) and the
parameter flush of a stopped plugin (C10).

### 1.1 What was checked for this plan

| Claim | Where |
|---|---|
| The host sends controllers as parameter changes through the plugin's mapping, and must read it again on `kMidiCCAssignmentChanged` | `SDK/pluginterfaces/vst/ivsteditcontroller.h:601-659`, :155 |
| `kIsProgramChange` = 1 << 15; `kAfterTouch` 128, `kPitchBend` 129, `kCountCtrlNumber` 130 | same file :97; `SDK/pluginterfaces/vst/ivstmidicontrollers.h:104-107` |
| `getUnitByBus` is a UI-thread call; `EditControllerEx1` answers `kResultFalse` | `SDK/pluginterfaces/vst/ivstunits.h:206-211`; `SDK/public.sdk/source/vst/vsteditcontroller.h:321-325` |
| `midi7BitToNormalized`, `midi14BitToNormalized` and the two inverse functions; header only | `SDK/public.sdk/source/vst/utility/midiconvert.h:118-157` |
| The two controller types are refused in `validateUpload` | `host/src/schedule.cpp:160-163` |
| A block's order: live points folded, then panic, then stop or schedule, then `process()`, then the hand-over to the mirror | `host/src/process_loop.cpp:1804-1843` |
| `FixedParamValueQueue::addPoint` appends, also at the same offset, and refuses a smaller offset or a full queue | `host/src/fixed_param_changes.h:46-58` |
| The mirror applies every entry to the edit controller, those with `uploadId` 0 too | `host/src/mirror.cpp:95-125` |
| `plugin.listParameters` reads current values again when the dump is not stale | `host/src/host_methods.cpp:445-457` |
| Every caller of `expandMidi` | `src/engine/compile.ts:285`, `src/engine/pieces.ts:178`, `src/engine/segment.ts:1616`, `src/host/adapter.ts:503`, `src/metadata/patterns.ts:121` |
| clang-tidy and scan roots already know the host and the fixture | `tools/run-clang-tidy.ps1:88`, :308-320; `tools/affected-tests.js:49`, :234-235; `tools/tidy-changed-files.js:40` |

---

## 2. Architecture

```
demo.json  midi: pitch_bend, mod_wheel, sustain_pedal, aftertouch, control_change, program_change, play_events
   │ validator: ranges, midi_control_unavailable ── snapshot.midi (controllers, channels, target, default)
   │ resolveSegment: notes + transitions + clears + CONTROLLERS (target, start, end, from, to)
   ▼
engine  compile → CompiledMidi forms ('control', 'program') beside the note forms → pieces → adapter
   ▼
adapter  expandMidi → controlChange | pitchBend | channelPressure | programChange entries (whole MIDI numbers)
   ▼  schedule.upload (JSON-RPC, protocol 1)
host IPC thread   validateUpload: published MidiMapping → dumpIndex, ParamID, normalized value, rest value
   ▼  batch
host audio thread applyEntry → FixedParamValueQueue::addPoint; ControllerTracker; panic / stop → defaults
   ▼  mirror ring                                             ▲ release ring → IPC → UI (drain, then reply)
host UI thread    setParamNormalized; reads IMidiMapping and getUnitByBus after setup and on kMidiCCAssignmentChanged
```

One rule each side keeps:

- **The ParamID stops at the adapter.** The snapshot, the catalog, the log and the engine's types have none.
- **The numbers are MIDI numbers until `validateUpload`.** Only the host normalizes, in one function (DS5).
- **Release is by parameter, not by controller.** Two controllers with one target are returned with one point.

---

## 3. Module design

### 3.1 `host/src/midi_mapping.{h,cpp}` (new; UI thread, except the pure functions)

```cpp
namespace Krate::DemoHost {
inline constexpr std::size_t kMidiChannels = 16;
inline constexpr std::size_t kMidiControllers = Steinberg::Vst::kCountCtrlNumber; // 130

struct MidiMapping {                                  // immutable once published; read by the IPC thread
    std::array<std::array<std::int32_t, kMidiControllers>, kMidiChannels> controllerIndex; // dump index, -1 = none
    std::array<std::int32_t, kMidiChannels> programIndex;                                  // dump index, -1 = none
    MidiMapping() noexcept;                           // every member -1
};

enum class ControllerKind : std::uint8_t { ControlChange, PitchBend, ChannelPressure };

// UI thread. Asks through `ui` only. Writes at most one log line per left-out ParamID.
[[nodiscard]] MidiMapping readMidiMapping(PluginUiCalls& ui, const DumpSnapshot& dump, HostLog& log);

// Pure (any thread). DS5: branches for the default number, 0 and the largest number; the SDK's function otherwise.
[[nodiscard]] std::int32_t maxNumberOf(ControllerKind kind) noexcept;                       // 127 or 16383
[[nodiscard]] std::int32_t defaultNumberOf(ControllerKind kind, double defaultNormalized) noexcept;
[[nodiscard]] double normalizedOf(ControllerKind kind, std::int32_t number, double defaultNormalized) noexcept;
[[nodiscard]] double normalizedProgram(std::int32_t program, std::int32_t stepCount) noexcept; // 0 -> 0.0, last -> 1.0
// plugin.listParameters' `midi` member, from the published snapshot.
[[nodiscard]] nlohmann::json midiToJson(const DumpSnapshot& dump);
}
```

- **Controllers.** For channel 0 to 15 and controller 0 to 129: `getMidiControllerAssignment(0, channel, controller, id)`. Kept when the
  result is `kResultTrue`, the ID is in `dump.indexOf` and its flags lack `kIsReadOnly`. Any other ID gives one line
  `midi_mapping {"id", "reason": "not_in_dump" | "read_only"}` per ID, not per channel (C5).
- **Programs.** For each channel `getUnitByBus(kEvent, kInput, 0, channel, unit)`. `kResultTrue` names a unit; its program parameter is the
  first one in dump order with `kIsProgramChange`, that unit ID, `stepCount` >= 1 and no `kIsReadOnly`. When **no** channel names a unit and
  the dump has exactly one such parameter, it serves all 16 channels; with two or more, none (FR-002).
- No `IMidiMapping`: controllers stay empty. No event input: nothing is asked, and controllers and programs are both empty, whatever the plugin
  would answer.
- **Order of the DS5 branches:** the default number first (gives the exact default), then 0 (0.0), then the largest number (1.0), then the SDK
  function. `defaultNumberOf` is `midi7BitFromNormalized` or `midi14BitFromNormalized` of the default, so 0.5 gives 8192.
- The file includes `public.sdk/source/vst/utility/midiconvert.h`. The audio thread's files do not.

`PluginUiCalls` (`host/src/plugin_ui_calls.h:33-88`) gets three virtual calls, so the rule "every controller call goes through this class"
holds:

```cpp
[[nodiscard]] virtual bool hasMidiMapping();                                             // IMidiMapping queried in rebind()
virtual bool getMidiControllerAssignment(std::int32_t bus, std::int16_t channel, std::int16_t controller, Steinberg::Vst::ParamID& id);
virtual bool getUnitByBus(std::int32_t bus, std::int32_t channel, Steinberg::Vst::UnitID& unit); // IUnitInfo; false without it
```

`host/tests/host-source-rules.test.mjs` gets `getMidiControllerAssignment` and `getUnitByBus` in `UI_CALL_NAMES` (:51-56) with a plant each
(:285-291), and `controller_tracker.h` in `AUDIO_LOOP_FILES` (:24-27).

### 3.2 The published snapshot (`plugin_session.*`, `parameter_dump.*`, `component_handler.cpp`)

`DumpSnapshot` (`host/src/plugin_session.h:38-42`) gains `std::vector<ParamID> ids`, `std::vector<double> defaults`,
`std::vector<std::int32_t> stepCounts`, `std::vector<UnitID> units` (one entry per dump index each) and `MidiMapping midi`.

```cpp
class PluginSession {
    void rebuildDump();        // UI thread: dump_.rebuild(ui_), readMidiMapping, dump_.publish(mapping)
    void rereadMidiMapping();  // UI thread: keeps the dump, reads the mapping again, publishes; no-op while the snapshot is null
};
```

- `rebuildDump()` replaces the pair `rebuild` + `publish` at its three places: the end of `setupInstance`
  (`host/src/plugin_session.cpp:388-389`), `afterLoad` (`host/src/host_methods.cpp:405-406`) and the stale branch of `listParameters`
  (:450-451). `host/tests/dump_test.cpp:237` calls the dump alone and gets the new `publish` signature.
- `restartOnUi` (`host/src/component_handler.cpp:206-236`) calls `rereadMidiMapping()` when `kMidiCCAssignmentChanged` is set, before it
  notifies. The flag joins `kHandledRestartBits` (:53-55). The dump itself is not rebuilt there. When it is rebuilt during a run, for one of
  the other flags, the rule "One index table per run" of section 3.5 keeps every index right.
- A recreated instance runs `setupInstance` again, so FR-003's last sentence needs no code of its own.

### 3.3 `schedule.{h,cpp}`, `capacity_ledger.cpp` (IPC thread)

```cpp
struct ScheduleEntry {
    enum class Kind : std::uint8_t { Param, NoteOn, NoteOff, Slate, ControlChange, PitchBend, ChannelPressure, ProgramChange };
    // existing members stay; dumpIndex, id and value are filled for the four new kinds too
    std::int16_t controller = -1;   // ControlChange only
    std::int32_t number = 0;        // the MIDI number or the program, for the log
    double restValue = 0.0;         // the parameter's default, for the tracker
};
[[nodiscard]] constexpr bool isPoint(ScheduleEntry::Kind k) noexcept;       // Param and the four new kinds
[[nodiscard]] constexpr bool isController(ScheduleEntry::Kind k) noexcept;  // the first three new kinds
```

Checks per new entry, in this order; the first failure refuses the upload with the entry's JSON pointer:

| Check | Error | Path |
|---|---|---|
| `hasEventBus` | `no_event_bus`, as for notes | `/entries/<i>/kind` |
| `channel` 0 to 15 (absent = 0), `controller` 0 to 127, `value` 0 to 127 or 0 to 16383, `program` >= 0 | `value_out_of_range` | the member |
| the mapping has the controller, or a program parameter, on the channel | `controller_not_mapped`, data `{kind, controller?, channel}` | `/entries/<i>/kind` |
| `program` < count | `value_out_of_range`, data `{min: 0, max: count - 1}` | `/entries/<i>/program` |

- `UploadContext` (`host/src/schedule.h:67-75`) gains `std::shared_ptr<const DumpSnapshot> runDump`, null when no run accepts uploads. All
  checks use `dump`, the newest one. The `dumpIndex` of every point entry, `param` included, comes from `runDump` when there is one. A
  `param` entry whose ID the run does not know gets -1, which the queues, the mirror and the fold already take as "by ID only". A controller
  or program entry whose ID the run does not know is refused with `controller_not_mapped` and the text "the parameter is new since this run
  started; stop the run and start it again": the run could deliver it but not promise its return.
- No `kCanAutomate` check (DS3); the check of `param` entries (`schedule.cpp:214`) is not touched.
- The ledger counts a point for every `isPoint` entry, on the parameter's ID, so `param` and `controlChange` entries of one parameter share the
  limit `maxPointsPerBlock` - 1 (:289-301). The message branch `kind == Param` becomes `isPoint(kind)`.
- `lastOfTransition` stays a `Param` matter (:321-324). `transition` of a controller entry is 0 and never read.
- `revalidateLocked` (`process_loop.cpp:489-513`) and `checkQueueLocked` (:564-593) treat controller entries by their resolved `id`: the ID must
  still be in the dump and writable, and `checkQueueLocked` writes their index of the starting run, as for `param` entries (:586-590). They do not look at the mapping again (FR-004: uploaded entries keep their parameter).
- `errors.{h,cpp}`: `HostErrorName::ControllerNotMapped`, code -32023, name `controller_not_mapped` (the last one today is -32022,
  `host/src/errors.h:21-45`).

### 3.4 `host/src/controller_tracker.h` (new, header only; audio thread)

```cpp
class ControllerTracker {
public:
    static constexpr std::size_t kMaxMembers = kMidiChannels * kMidiControllers;   // 2080: every controller of one mapping
    void prepare(std::span<const Steinberg::Vst::ParamID> idsOfRun);   // UI thread, before the run; the only allocation
    // The index is in range, belongs to this ID, and the parameter is a member or there is room for one more.
    [[nodiscard]] bool canTrack(std::int32_t runIndex, Steinberg::Vst::ParamID id) const noexcept;
    // Only after canTrack. value == rest: the parameter leaves the set; else it is in the set.
    void applied(std::int32_t runIndex, double value, double rest) noexcept;
    template <class F> void releaseAll(F&& f) noexcept;        // f(runIndex, id, rest) per member, then empty
    [[nodiscard]] std::size_t size() const noexcept;
private:
    std::vector<Steinberg::Vst::ParamID> id_;                  // per index of the run's dump; never written after prepare
    std::vector<double> rest_;
    std::vector<std::int32_t> position_, members_;             // position_[runIndex] = place in members_, -1 = absent
    std::size_t count_ = 0;
};
```

Every operation is O(1). It is a member of `RunResources` (`process_loop.cpp:226-276`), so each run starts with an empty set.
`members_` has room for min(dump count, `kMaxMembers`). `applyEntry` asks `canTrack` for a controller entry **before** it adds the point. When
the answer is no, nothing is delivered and the entry counts as dropped and as a mismatch, as when a queue is full. So the set can never be
written outside its range, two ParamIDs can never share a place, and nothing is moved that could not be returned. After an upload of
section 3.3 the answer is always yes; a plugin that changes its mapping again and again in one run could reach the limit.
`value == rest` compares two copies of one double, which is safe under fast floating point, because `normalizedOf` returns the stored default
itself and not a computed one. Program entries, `param` entries and live points never touch the set.

### 3.5 `process_loop.cpp` (audio, UI and IPC threads)

**One index table per run (C9).** The audio side has several tables by dump index: the queues of a block (`fixed_param_changes.h:107-126`), the
fold of the live points, the mirror's slots and now the tracker. All are sized when the run starts. An index of a later dump would address
another parameter there: `queueFor` returns the queue at an index without a look at the ID. So:

- `beginStart` keeps the `shared_ptr` of the dump it started with, in `RunResources::dump` for the UI thread and as `runDump_` beside
  `acceptingRun_` under `scheduleMutex_` for the IPC thread. Both are the same object, and it is immutable.
- Each of the three doors into the run translates by ParamID: `scheduleUpload` gives `runDump_` to `validateUpload` (section 3.3); `enqueueLive`
  and `enqueueHostLiveForReply` look the ID up in `res->dump` and use -1 when it is not there. The points held for the next start get their
  index at that start already (:770-782).
- Uploads for the next start keep the index of the newest dump until `checkQueueLocked` writes the right one.

**Values set while stopped (C10).** `LivePoint` (:192-198) gets `bool flushed = false`. `flushStoppedLive` sends the held points that are not
flushed yet and marks them; with none it returns at once. `param.set` of the same ID replaces the point, so the new value is sent by the next
capture. `dropStoppedLive` and the hand-over to the next start stay as they are: every held value still goes into the first block of the next
start (Phase 5 FR-143, FR-144). One capture between two sets therefore gives them an order, which one `process()` call cannot (DS12).

**Applying (audio thread).** `applyEntry` handles the four kinds like `Param`: `queueFor(id, dumpIndex)->addPoint(offset, value)`, one log
record, a held `AppliedParam` with `completes = -1` and the batch set. So the counters `appliedCount`, `droppedCount` and `mismatches`, the
first and last applied sample and the hand-over to the mirror after `process()` work without a second path. A controller entry then calls
`tracker.applied(...)`.

**Returning (audio thread).** New `returnControllers(r, to, blockStart, block, startNs)`, called right after `releaseNotes` in both places
(`:1824`, :1829), so after the live fold and `dropAll`:

- for each member: `addPoint(0, rest)`, one log record, one held mirror entry (`uploadId` 0, `batch` nullptr), one report entry;
- `handToMirror` skips the flag and the counter when `batch` is nullptr;
- the point fits: at most one live point is in that queue, and `kMinPoints` is 6 (`host/src/process_config.cpp:28`).
- With panic and stop in one block the panic takes all; the stop's list is empty.

**The reports.** `SpscRing<NoteTracker::Released>` between audio and IPC becomes a ring of

```cpp
struct ReleaseReport {                                // panic only
    enum class Kind : std::uint8_t { Note, Controller, End };
    Kind kind = Kind::End;
    std::int16_t channel = 0, pitch = 0;              // Note
    Steinberg::Vst::ParamID id = 0; double value = 0; // Controller
};
inline constexpr std::size_t kReleaseRingCapacity = 16 * 128 + kMidiChannels * kMidiControllers + 1;
```

`NoteTracker` keeps its own type and scratch ring. **The stop keeps two lists,** because the number of sounding notes has nothing to do with the
number of parameters. Both are written by the audio thread by index, never with `push_back`, and read by `finishStopOnUi` after the join:

- the notes: `stopReleased` with `stopReleasedCount`, the fixed array of 16 x 128 entries of today (`process_loop.cpp:333-334`, filled in
  `releaseNotes` :1691-1692, read at :1089-1090). It does not change;
- the controllers: `std::vector<ReturnedParam> stopReturned` (`struct ReturnedParam { ParamID id; double value; }`) in `RunResources`, with a
  count. `beginStart` resizes it to min(dump count, `ControllerTracker::kMaxMembers`), the room of `members_` (section 3.4), so every member of
  the set has a place. `finishStopOnUi` builds `returnedControllers` from it.

**The replies wait for the edit controller (FR-010).**

1. Audio: the `End` report is pushed **after** `process()` and `handHeldParamsToMirror`, not inside `releaseNotes` as today. When `End` is
   visible, every returned value is in the mirror ring.
2. IPC, `pollOnIpc` on `End`: `rebuildLedgerLocked()` as today. When requests wait, it moves them and the two lists into one closure
   and posts it to the UI thread. When none waits, nothing is posted.
3. UI: the closure calls `drainOnUi(false)` and completes the requests. When the run has ended meanwhile, `drainOnUi(false)` returns at
   once, and the final drain of `finishStopOnUi` has already mirrored the values.
4. The fallback for a run that ended before it took the panic (`:1333-1335`) answers with two empty lists. So does a panic without a run.

`process.stop` needs no change of order: `finishStopOnUi` runs `drainOnUi(true)` before it builds the reply (:1058-1095).

**Log records.** `AudioLogKind` gets `kAudioLogApplyController = 9` (`apply_controller`) and `kAudioLogReturnController = 10`
(`return_controller`). `AudioLogRecord` stays 64 bytes (`host/src/host_log.h:58-72`): `id` = ParamID, `v` = normalized value, `a` and `b` =
scheduled and applied sample, `transition` packs kind (2 bits), controller (8), channel (4) and number (14). `recordFields` writes them by
name:

```json
{"event":"apply_controller","kind":"controlChange","controller":64,"channel":0,"number":127,"id":6,"value":1,"scheduled":48000,"applied":48000,"offset":128}
{"event":"return_controller","id":6,"value":0,"sample":96000}
```

(The surrounding members, such as run and block, are those of every audio record.)

### 3.6 `host_methods.cpp`, version

`capabilities` (:253-268) declares the six kinds and an empty `unsupported`. `listParameters` (:445-457) adds
`"midi": midiToJson(*session_.dump().snapshot())`; the member is always present on this host. `host/CMakeLists.txt:41` goes to 0.4.0.

### 3.7 `src/host/midi.ts`

```ts
export type ControllerType = 'controlChange' | 'pitchBend' | 'channelPressure';
export type MidiForm = /* the four of today, unchanged */
  | { readonly kind: 'control'; readonly atMs: number; readonly type: ControllerType; readonly controller?: number;
      readonly value: number; readonly channel?: number;
      readonly ramp?: { readonly from: number; readonly durationMs: number } }
  | { readonly kind: 'program'; readonly atMs: number; readonly program: number; readonly channel?: number };

export type WireMidiEntry = WireNoteEntry | WireControllerEntry;            // src/host/protocol.ts
export function isNoteEntry(e: WireMidiEntry): e is WireNoteEntry;
/** `blockSize` is needed by a ramp only; a ramp without it is a RangeError. */
export function expandMidi(forms: readonly MidiForm[], options: { readonly sampleRate: number; readonly blockSize?: number }): readonly WireMidiEntry[];
```

- A ramp: `rampPoints(start, from, value, length, blockSize)` (`src/host/transitions.ts:43`, unchanged), each value rounded with
  `Math.round`; a point equal to the last kept one is left out, except the end point, which is always kept (DS9).
- `play_events` steps: `controlChange` needs `controller` and `value`, `pitchBend` needs `value`; out of range is `value_out_of_range`.
  The pairing of note-ons and note-offs looks at notes only. `CAPABILITY_REASON` (:25) goes.
- The final sort stays: by sample, stable, so entries of one sample keep their form order.

`src/host/protocol.ts`:

```ts
export type WireControllerEntry =
  | { readonly sample: SampleCount; readonly kind: 'controlChange'; readonly channel: number; readonly controller: number; readonly value: number }
  | { readonly sample: SampleCount; readonly kind: 'pitchBend' | 'channelPressure'; readonly channel: number; readonly value: number }
  | { readonly sample: SampleCount; readonly kind: 'programChange'; readonly channel: number; readonly program: number };
```

### 3.8 `src/host/adapter.ts`, `index.ts`, `types.ts`, `errors.ts`

```ts
export type ReturnedController =
  | { readonly type: ControllerType; readonly controller?: number; readonly value: number }   // value: the default as a MIDI number
  | { readonly type: 'unmapped' };                                                           // the plugin changed its mapping meanwhile
export interface ReleaseSummary { readonly notes: readonly NoteRef[]; readonly controllers: readonly ReturnedController[] }
/** What the running plugin listens to, with ParamIDs. Only the adapter, the metadata command and tests read it. */
export interface PluginMidi {
  readonly controllers: readonly { readonly kind: ControllerType; readonly controller?: number; readonly channel: number; readonly id: VstParamId; readonly default: number }[];
  readonly programs: readonly { readonly channel: number; readonly id: VstParamId; readonly count: number }[];
}

interface HostAdapter {
  panic(): Promise<ReleaseSummary>;                              // was readonly NoteRef[]
  stop(): Promise<StopSummary>;                                  // StopSummary gains returnedControllers
  pluginMidi(): Promise<PluginMidi | undefined>;                 // from plugin.listParameters; undefined: the host did not say
  setProgram(channel: number, program: number): Promise<void>;   // while stopped; capture, param.set, capture; cache dropped
}
```

- `listParameters()` (:372-377) also stores the `midi` member. `pluginMidi()` returns the stored one or calls `listParameters()` once. A
  `plugin.restart` with the flag `1 << 5` drops it. When the reply has no `midi` member, the answer is `undefined` and never two empty lists:
  empty lists mean "this plugin listens to nothing", and a host that was not asked cannot say that.
- One function writes the text for a host that is too old, `HostAdapterError('unsupported_event_type')`: "the host <version> does not <what>:
  it is older than the application; build or install the host again". Three callers use it: `#upload`, `setProgram` and
  `krate-demo metadata` (section 3.13).
- `#upload` (:490-508) compares the kinds of its expanded entries with `midi.supported` of the capabilities that `host.ready` carried. A
  missing one is that error, with "send <kind>". It is thrown before `schedule.upload` is sent and also before any `param.get` of
  `expandTransitions`.
- An upload with a `programChange` entry makes every cached current value worthless (DS7). After such an upload has succeeded, `#upload` calls
  `this.#cache.dropAll()` **instead of** `#rememberTargets` (:507), so no transition of the same upload is remembered over it. The next ramp
  without `from` reads its start with `param.get`, as after `preset.load`. The engine always gives `from`; other callers need not.
- `setProgram` first compares `programChange` with `midi.supported`, so an older host gets the text above and not `controller_not_mapped`. Then
  it sends `state.capture`, `param.set` with `program / (count - 1)` (branches for 0 and the last program), and `state.capture` again, so that the
  program reaches the processor after every value set before it and before every value set after it (C10). A channel without programs is
  `controller_not_mapped`. During a run it throws `RangeError`: only the start-value pass uses it, and that pass ends with the reset, so no
  program is left for the next start.
- `panic()` and `stop()`: a reply without `returnedControllers` (an older host) gives an empty list, and no lookup is made.
- Users of `panic()`: `src/engine/cleanup.ts:82`, `src/capture/controller.ts:681` and :691 (the result is not used, no edit),
  `#panicFirst`, `tests/helpers/scripted-capture.ts:153`.

### 3.9 `src/validator/types.ts`, `schema`, `semantic-midi.ts`, `semantic-segments.ts`

- `MidiAction` gets the six forms of FR-016; `ACTION_KINDS` (:61-84) goes from 22 to 28. `TIMING_CLASS` gives `fixed` for every `midi` action
  already (:90-99).
- `checkEvents` (`semantic-midi.ts:58`) loses the type refusal (:70-73) and requires `controller` and `value` where FR-018 says so.
- `checkAction` (:119) gets the six forms. A program's upper end is the count of its channel. When no program exists there, only
  `midi_control_unavailable` is given.
- `midi_control_unavailable` in the same file, one finding per action or event, causes in this order:

| Cause | Message | `allowed` |
|---|---|---|
| the snapshot has no `midi` | the snapshot was made before krate-demo stored what the plugin listens to; run `krate-demo metadata` again | description |
| `program_change` and no programs at all | the plugin has no programs | description |
| the entry has a `parameterId` | controller 7 moves the parameter `<id>`; use `set_parameter` on it | the parameter's ID |
| no entry on this channel | the plugin does not listen to `<type>` on channel n | the entries that exist, as text: type, controller, channels |

- `actionDuration` (`semantic-segments.ts:13-29`) returns `rampDurationMs` with `LIMITS.rampDurationMsMin` and `rampDurationMsMax`.

### 3.10 `src/validator/catalog.ts`, `tables.ts`, `host-profile.ts`

```ts
export interface MidiEntry {
  readonly type: ControllerType; readonly controller?: number; readonly name: string; readonly channels: ReadonlySet<number>;
  readonly default: number; readonly target: number; readonly parameterId?: string;
}
export interface MidiIndex {
  readonly known: boolean;                                                     // false: the snapshot has no midi member
  readonly controllers: readonly MidiEntry[];
  readonly programs: readonly { readonly channels: ReadonlySet<number>; readonly count: number; readonly parameterId?: string }[];
  controllerAt(type: ControllerType, controller: number | undefined, channel: number): MidiEntry | undefined;
  programsAt(channel: number): MidiIndex['programs'][number] | undefined;
}
// CatalogIndex gains `readonly midi: MidiIndex`
```

`tables()` (`tables.ts:76-105`): `supported` of the six actions, as FR-043 lists. For the five controller actions only entries without
`parameterId` count; for `program_change` every entry of `programs` counts, because DS4 makes the program parameter its exception (FR-043 with S2). New member
`midi` with the two lists, `undefined` when the snapshot has none. All of this comes with `ACTION_KINDS` in step 6 of section 8.5, never before,
because `tables()` maps over that list. `HOST_PROFILE.midi` becomes the six kinds and an empty list.

### 3.11 One list of controller movements in the resolver (`src/validator/timeline.ts`)

```ts
export interface ResolvedController {
  readonly path: string;              // the action, or the event of a play_events
  readonly target: number; readonly type: ControllerType; readonly controller?: number; readonly channel: number;
  readonly startMs: number; readonly endMs: number;      // equal for an instant movement
  readonly from: number; readonly to: number;            // MIDI numbers of this movement's own type
  readonly defaultNumber: number; readonly name: string;
}
// ResolvedSegment gains `readonly controllers: readonly ResolvedController[]`   (time order, then file order)
// clears[].kind gains 'program_change'
```

`resolveSegment` keeps its signature. During the walk it collects movements (the four controller actions, `sustain_pedal`, and the controller
events of `play_events`). A movement whose controller has no entry, or an entry with a `parameterId`, is left out; its finding is the
rule's of section 3.9.

After the walk:

1. **Order.** Movements and clears are sorted by time, equal times by file order (action index, then event index).
2. **`from`.** The last `to` of that target before it in this order, else the default. A `load_preset` or `program_change` empties the memory
   (FR-031). When two controllers of different size share a target, `from` is converted in proportion and rounded.
3. **Pedal.** Section 3.12.
4. **`holdable`, `quietBefore`, `liveHoldPoints`:** a running controller ramp and the `settleMs` after a `program_change` count like a running
   ramp and a settling action (FR-039). A controller at rest away from its default does not.

A `program_change` in the walk: `span++`, `known.clear()`, a `clears` entry; when `programsAt(channel)?.parameterId` is set, that parameter's
known value becomes `program / (count - 1)` (FR-037, C1).

`applyHolds` (`src/engine/apply-holds.ts`) moves `controllers` like `transitions`, by the action index of the path and the movement's own time.

### 3.12 The pedal and the rules

**When a pedal is down.** A *pedal target* is a target that controller 64 reaches on at least one channel. Its *channels* are all channels on
which controller 64 reaches it. Down means `2 * number > largest number`: 64 of 127, 8192 of 16383. Its state follows every movement of the
target:

- an instant movement sets the state at its time; a ramp is down from its start when `from` or `to` is down, and has the state of `to` from its
  end;
- movements at one time are one group, and the group is down when any of them is down, in whatever file order (FR-038, DS14). This holds for the
  last group of the segment too.

This gives closed-open intervals `[down, up)`, or `[down, end of the segment]` for a pedal that never goes up.

**`soundsUntilMs`.** For a note-off at `t` on channel c: take every pedal target with c in its channels that is down at `t`. None:
`t + release`. Else the latest of these times, one per target:

| The pedal of this target | Time |
|---|---|
| goes up at `up` | `up + release` |
| never goes up, and its last movement in file order is down | the segment's `durationMs`; only `pedal_not_released` is reported |
| counts as never lifted only because its last group, at time T, has a press and then, later in the file, a lift (C3) | the later of `durationMs` and `max(T, t) + release` |

The third row gives `segment_not_ended` when the release is longer than the rest of the segment, and never `pedal_not_released`. All five
readers of FR-038 use `soundsUntilMs` already (`timeline.ts:81-87`, :263-267, :363-382, `quality.ts`).

**Rules in `timelineFindings`.** Messages of findings without a controller stay as they are, word for word. Findings with a controller pass
their own `fixHint` to `finding()`; the registry changes only the `trigger` texts.

| Rule | Condition | Path |
|---|---|---|
| `pedal_not_released` | the last value of a pedal target is down | the movement that took it from up to down |
| `controller_not_returned` | the last value of a target is not its default and it has no `pedal_not_released` | the last movement |
| `contradictory_parameter` | two ramps of a target overlap; or an instant movement lies strictly inside a ramp, or at its start and after it in the file. Checked for both file orders (C2) | the later of the two in the file |
| `transition_past_segment_end` | `endMs` > the segment's end | the movement |
| `transition_crosses_state_change` | (a) a controller ramp runs at any clear, ties as :320-329; (b) a parameter ramp or sweep runs at a `program_change`: comes from the new `clears` kind; (c) at a `load_preset` or `program_change` a target is not at its default, where a movement at the same time counts when it stands before the clear in the file | the clearing action |
| `settle_too_short` | after a `program_change`: the first later action with class `fixed` or `must_complete`, and the first later movement, closer than 300 ms. Before it: the last instant set, the last end of a ramp or sweep and the last movement end closer than 300 ms, equal times by file order | the later of the two |

`too_many_simultaneous_changes` (`quality.ts:37-51`): the loop runs over transitions and movements in file order, keyed by parameter ID or
`controller target <n>`. With no movement in the window the message is the one of today. `change_not_heard` and `feature_not_demonstrated` keep
their loops over `transitions` only.

`rules.ts`: `midi_type_not_supported` goes; `pedal_not_released` (error, constraint 7), `midi_control_unavailable` (error, check 9) and
`controller_not_returned` (warning) come; the head comment gets the new counts.

### 3.13 Metadata, catalog, pack

- `src/metadata/midi.ts` (new, pure): `snapshotMidi(midi: PluginMidi, titleOf: ReadonlyMap<number, string>, semanticIdOf: ReadonlyMap<number, string>): SnapshotMidi`.
  Groups by type, controller and ParamID; order: `pitchBend`, `controlChange` by number, `channelPressure`, then the first channel. Targets are
  numbered from 1 in that order, one number per ParamID. An empty title becomes the type's name.
- `generate.ts`: `dumpSession` (:170-190) also returns `await session.pluginMidi()`. When that is `undefined` it throws the error of section 3.8
  with "report what the plugin listens to". It is thrown before anything is joined or written, so `krate-demo metadata` on an older host
  prints the reason and writes no snapshot. A new snapshot therefore always has a member that the host really answered (FR-041).
- `formatReport` (:269-290) adds after "hidden, left out" the
  lines `controllers: pitchBend "Pitch Bend" (channels 0-14, rests at 8192), controlChange 1 "Mod Wheel" (...)` and
  `programs: 8 (channels 0-14)`, or `none`. `buildSnapshot` (`snapshot.ts:26-52`) passes `midi` on.
- `src/authoring/catalog.ts`: `midiControllers?` and `midiPrograms?` from `tables.midi`; and

```ts
/** The kinds of the host profile that are also types of the demo file's `midiEvent` schema (FR-044). */
export function playEventTypes(profile: HostProfile): { readonly supported: readonly string[]; readonly unsupported: readonly string[] };
```

  It reads the enum from the compiled demo-file schema (`src/validator/schemas.ts`). `midiDifferences` (`complete.ts:106`) uses the same
  function. The two new lists are compared in both directions too: `midiControllers` keyed by type, controller and channels, `midiPrograms` by
  channels. Two entries never share a key, because one controller on one channel moves one parameter. Entries with the same key are then
  compared member by member with `differs(...)`, as for parameters and elements: `name`, `default` and `target` of a controller, `count` and
  `parameterId` of a program. A list that only one side has is a difference as well: an absent list says that the snapshot is too old, an
  empty one that the plugin listens to nothing. `CatalogDifference` gets the two list names and the new member names.
- `examples.ts`: `fittingExamples` (:101-104) also leaves out a file that uses one of the six actions when the catalog has no `midiControllers`
  member. The two filters are independent: today's early return for a catalog with elements (:102) must not skip the new one. `nameProblems` (:112-141) already asks for one file per supported kind and refuses a file of an unsupported one.
- **Example files.** The rule "one file per supported kind" binds three trees, because `buildPack` runs `nameProblems` on each of them:

  | Tree | New files | Catalog that asks for them |
  |---|---|---|
  | `authoring/examples/profundum/` | five: `action-midi-{pitch_bend,mod_wheel,sustain_pedal,aftertouch,control_change}.json` | `profundum/plugin-metadata-presentation.json` |
  | `tests/fixtures/authoring/examples/example_synth/` | six: the five and `action-midi-program_change.json` | `example/plugin-metadata.json` (its member: section 4.4) |
  | `tests/fixtures/authoring/examples/fixture/` | the same six names, for the fixture plugin (`pluginId` `fixture`, version 0.1.0) | `fixture-reference/plugin-metadata.json` |

  Each file holds a note, the movement, its return and a segment long enough; `control_change` uses controller 1; `program_change` keeps
  `settleMs` on both sides. Each validates with 0 errors, 0 warnings and 0 review items against the snapshot of its row. The fixture tree is the
  only place where a `program_change` example of a real plugin passes through a pack. The files come in the same step as `ACTION_KINDS`
  (section 8.5, step 6).

### 3.14 Engine

- `compile.ts` `midiOf` (:116-133): the six actions become `control` and `program` forms. `ramp.from` comes from the resolved movement with the same
  path. `play_events` stays one `sequence` form. `CompiledSegment.dry` (:54) gains `controllers: readonly WireControllerEntry[]`; `dry.notes`
  stays notes only, so `checkNotesEnd` is unchanged.
- `pieces.ts` `rebasedMidi` (:80-93) gets the two forms. `audibleIntervals` (:173-189) leaves out `control` and `program` forms and then keeps note
  entries only, so its signature stays. A form belongs to the piece of its action, as today.
- `start-values.ts`: `WalkStep` (:44-46) gains `{ j, kind: 'program', channel, program }`, from the `program` forms of `seg.midi`. Steps before a
  span's opening transition run in file order: `load_preset`, program, resting values. A program step calls `host.setProgram`, which captures
  before and after the program (section 3.8). The capture after the last step (:113) stays. So for the file [set Gain, `program_change`, set
  Gain] the requests are `param.set`, `state.capture`, `param.set` (program), `state.capture`, `param.set`, `state.capture`, and with C10 the
  processor gets the three changes in that order, each in a `process()` call of its own. In the take the 300 ms of DS12 do the same work.
- `segment.ts:1614-1618`: the log's `midi` list maps note entries as today and the others to the second shape of section 4.5.
- `cleanup.ts:80-84`: detail `released ${notes} notes and ${controllers} controllers`. Steps, order and failures stay.

### 3.15 The fixture plugin

| Param | ID | Title | Flags | Default |
|---|---|---|---|---|
| `kPitchBendId` | 2 | Pitch Bend | `kIsHidden`, `kCanAutomate` | 0.5 |
| `kModWheelId` | 3 | Mod Wheel | `kIsHidden` | 0 |
| `kSustainId` | 4 | Sustain | `kIsHidden`, `kCanAutomate` | 0 |
| `kChannelPressureId` | 5 | Channel Pressure | `kIsHidden` | 0 |
| `kProgramId` | 6 | Program | `kIsHidden`, `kIsProgramChange`; `stepCount` 7; unit `kProgramUnitId` = 1 | 0 |

- `FixtureController` adds `IMidiMapping` to its `DEFINE_INTERFACES` (`fixture_controller.h:47-81`): bus 0, channels 0 to 14; CC 1, 64, 128, 129 to
  the four, CC 7 to `kGainId`; anything else, and channel 15, `kResultFalse`.
- `getUnitByBus`: `kEvent`, `kInput`, bus 0, channels 0 to 14 give unit 1; else `kResultFalse`. The unit is added with `addUnit`.
- `constexpr std::array<double, 8> kProgramGains{1.0, 0.875, 0.75, 0.625, 0.5, 0.375, 0.25, 0.125}` in `fixture_ids.h`. The processor sets its gain
  from it when a program point arrives; the controller's `setParamNormalized` override (`vsteditcontroller.h:58`) sets Gain beside the program.
- `getState`, `setState`, `setComponentState`: unchanged bytes. `kFixtureSchemaRevision`: unchanged, because the presentation schema is.
- SDK note: `kIsHidden` "implies that kCanAutomate is NOT set and kIsReadOnly is set" (`ivsteditcontroller.h:89-92`). Profundum's four are
  hidden and writable (`plugins/profundum/src/parameters/performance_params.h:66-81`), and the fixture copies that on purpose.

### 3.16 The test double (`host/tests/test_double_plugin.*`)

```cpp
struct TestDoubleAssignment { std::int16_t channel; std::int16_t controller; Steinberg::Vst::ParamID id; };
struct TestDoubleUnit { std::int32_t channel; Steinberg::Vst::UnitID unit; };
struct TestDoubleMidiCall { std::string name; sync::ThreadRole role; };
// TestDoubleOptions (:47-57)
std::optional<std::vector<TestDoubleAssignment>> midiMapping;  // absent: no IMidiMapping is answered
std::optional<std::vector<TestDoubleUnit>> unitByBus;          // absent: no IUnitInfo is answered
// TestDoubleHandle (:119-166)
void setMidiMapping(std::vector<TestDoubleAssignment> table);  // under the handle's lock
void setParams(std::vector<TestDoubleParam> params);           // the list the controller answers from now on (C9); under the lock
[[nodiscard]] std::vector<TestDoubleMidiCall> midiCalls() const;
// TestDoubleParam (:28-34) gains `Steinberg::Vst::UnitID unitId = Steinberg::Vst::kRootUnitId;`
```

The optional interfaces are answered by the controller's `queryInterface` override (`test_double_plugin.cpp:767-776`), as its other optional one.

`HostTestAccess` (`host/tests/host_test_support.h:45-74`) gains two readers of atomics, for SC-005: `livePointsWaiting(HostApp&)` (the live ring's
`sizeApprox()`, `host/src/spsc_ring.h:48-54`) and `stopRequested(HostApp&)`.

### 3.17 Threads

| Piece | Thread |
|---|---|
| `readMidiMapping`, `rebuildDump`, `rereadMidiMapping`, mirror drain, panic and stop replies | the plugin's UI thread |
| `validateUpload`, ledger, `pollOnIpc` | IPC thread; reads the published snapshot, never calls the plugin |
| `applyEntry`, `ControllerTracker`, `returnControllers` | audio thread; no allocation, no lock, no exception, no I/O |
| log file | the log's writer thread, as today |

`PluginMidi`, the snapshot member and everything in `src/` run on Node's one thread.

### 3.18 Error model

| Layer | New | Effect |
|---|---|---|
| Host | `controller_not_mapped` (-32023) | the whole upload is refused; nothing of it is applied |
| Adapter | `unsupported_event_type` with the "older than the application" text, from an upload or `setProgram`; `controller_not_mapped` passed on | the attempt fails with that reason, cleanup runs |
| `krate-demo metadata` | the same error when the host does not report the `midi` member | the command ends with the reason and writes no file |
| Validator | 3 new rules, 5 extended | errors block the run; the warning does not |
| Host log | `midi_mapping` lines | information; loading goes on |
| Engine | none | a refused upload is the `failed` path of Phase 10 |

---

## 4. Contracts

All stay at version 1 (DS11). Additions only, except `midi_type_not_supported`, which is a rule and in no schema: `ruleId` is a pattern
(`contracts/validation-report/validation-report.schema.json:135`).

| Schema | Version checked where |
|---|---|
| demo file | `src/validator/gate.ts` through the schema's `schemaVersion` const |
| host protocol | `src/host/client.ts` at `host.ready`; `protocol` const in every message |
| plugin metadata | `src/metadata/snapshot.ts:76-85` |
| catalog | `validateCatalogShape` (`src/authoring/catalog-schema.ts:41`), called by `src/authoring/build-pack.ts:80` before the completeness check: a `schemaVersion` other than 1 is refused |
| execution log | `readExecutionLog` (`src/engine/execution-log.ts:219-233`): the version first, then the schema. Its readers are `src/engine/run.ts:552`, `src/narration/fit.ts:149` and `src/cli/assembly-inputs.ts:242` |

### 4.1 Demo file and FORMAT.md, in one step

`contracts/demo-file/demo-file.schema.json`, `$defs.midi.oneOf` gets six closed branches; the discriminator stays `action`. One of them:

```json
"controlChange": {
  "type": "object", "additionalProperties": false, "required": ["type", "action", "controller", "value"],
  "properties": {
    "type": { "const": "midi" }, "action": { "const": "control_change" },
    "controller": { "type": "integer" }, "value": { "type": "integer" },
    "rampDurationMs": { "type": "integer" }, "channel": { "type": "integer" }
  }
}
```

The ranges are the checker's, as for `playNote`. `midiEvent` is not touched. **The same task** (part 6a of section 8.5) changes the rules and
everything in `authoring/FORMAT.md` that mirrors schema and rules: the field table with the `play_events` rows, the six worked examples, the
timing table, the rules table and "MIDI scheduling". The prose sections of FR-046 follow in part 6d of the same step, and no commit holds one
without the other. The step runs: all committed demo files (SC-008), the document's worked examples (`format-doc.test.ts`), the pack examples
(`authoring-examples*.test.ts`) and the lane files of Phase 12 (`lane-projects-phase12.test.ts`). All of them must still validate.

### 4.2 Host protocol

| File | Change |
|---|---|
| `schedule-upload.schema.json` | `entries` gets four closed branches: `controlChange {sample, kind, channel?, controller 0-127, value 0-127}`, `pitchBend {…, value 0-16383}`, `channelPressure {…, value 0-127}`, `programChange {…, program 0-…}` |
| `transport-panic.schema.json`, `process-stop.schema.json` | optional `returnedControllers`: array of closed `{id, value}` (`paramId`, `normalizedValue`) |
| `plugin-listParameters.schema.json` | optional `midi`: `{controllers: [{kind, controller?, channel, id, default}], programs: [{channel, id, count}]}`, closed; `controller` required exactly for `controlChange` |
| `host-capabilities.schema.json:51-55` | `midi` is `oneOf`: the document of today, or `supported` = the six kinds in the order of FR-008 and `unsupported` = `[]` |
| `host-ready.schema.json:32` | `supported` may hold the six kinds; `unsupported` as today, may be empty |
| `common.schema.json` | `error_controller_not_mapped`: code -32023, `data {name, path, kind, controller?, channel}`; added to the error list (:203-204) |
| `host-protocol.lock.json` | **unchanged**: 34 methods, 11 notifications |

Two invalid fixtures of today become valid documents: `invalid/schedule-upload/control-change.json` and `pitch-bend.json`. Section 7.4 says what
happens to them.

Example, upload and panic:

```json
{"jsonrpc":"2.0","protocol":1,"id":7,"method":"schedule.upload","params":{"baseSample":0,"entries":[
  {"sample":4800,"kind":"pitchBend","channel":0,"value":12288},{"sample":9600,"kind":"controlChange","channel":0,"controller":64,"value":127}]}}
{"jsonrpc":"2.0","protocol":1,"id":8,"result":{"released":[{"channel":0,"note":60}],"returnedControllers":[{"id":2,"value":0.5},{"id":4,"value":0}]}}
```

### 4.3 Why the old capability document stays valid

An application of this phase can meet an older host. `oneOf` accepts its document, so the refusal of FR-013 comes with a reason and not as a
schema failure. `host-profile.test.ts`, which reads the `const` today, reads the second branch.

### 4.4 Metadata snapshot, catalog

```json
"midi": {
  "type": "object", "additionalProperties": false, "required": ["controllers", "programs"],
  "properties": {
    "controllers": { "type": "array", "maxItems": 2080, "items": {
      "type": "object", "additionalProperties": false, "required": ["type", "name", "channels", "default", "target"],
      "properties": {
        "type": { "enum": ["controlChange", "pitchBend", "channelPressure"] },
        "controller": { "type": "integer", "minimum": 0, "maximum": 127 },
        "name": { "type": "string", "minLength": 1, "maxLength": 128 },
        "channels": { "type": "array", "minItems": 1, "maxItems": 16, "uniqueItems": true, "items": { "type": "integer", "minimum": 0, "maximum": 15 } },
        "default": { "type": "integer", "minimum": 0, "maximum": 16383 },
        "target": { "type": "integer", "minimum": 1 },
        "parameterId": { "$ref": "the file's semantic ID definition" } } } },
    "programs": { "type": "array", "maxItems": 16, "items": {
      "type": "object", "additionalProperties": false, "required": ["channels", "count"],
      "properties": { "channels": "as above", "count": { "type": "integer", "minimum": 2 }, "parameterId": "as above" } } }
  }
}
```

The hand-written member of `example/plugin-metadata.json`, for all 16 channels: pitch bend, CC 1, CC 64 and channel pressure with four
targets, CC 74 with `parameterId` `filter.cutoff` (for DS4), and 8 programs without `parameterId`. So `FORMAT.md` can show all six actions for
the invented plugin with 0 findings (FR-046, SC-012), and its catalog supports all six.

The catalog's `midiControllers` has the same items without `parameterId`; `midiPrograms` the same items as `programs`. `midiEventTypes`
(`contracts/catalog/catalog.schema.json:99-103`) is not touched.

### 4.5 Execution log

`actions[].midi.items` (`contracts/execution/execution-log.schema.json:440-454`) becomes `anyOf` of today's shape and, closed:

```json
{ "type": "pitchBend", "value": 12288, "channel": 0, "sample": 4800, "absoluteSample": 52800 }
{ "type": "controlChange", "controller": 64, "value": 127, "channel": 0, "sample": 9600, "absoluteSample": null }
{ "type": "programChange", "program": 5, "channel": 0, "sample": 96000, "absoluteSample": 144000 }
```

`controller` is required for `controlChange` only, `program` for `programChange` only, `value` for the other three. The two item shapes share no
`type`, so an entry fits exactly one.

---

## 5. Dependencies

| What | Version | Source it was checked against |
|---|---|---|
| New npm packages | **none**; `apps/krate-demo/package.json` does not change | |
| Ajv (existing) | 8.20.0 | `apps/krate-demo/package.json` |
| Node.js | `^24.12.0` (engines) | https://nodejs.org/docs/latest-v24.x/api/test.html, https://nodejs.org/docs/latest-v24.x/api/child_process.html |
| VST3 SDK classes | vendored | the lines of section 1.1 |
| Catch2, nlohmann/json | as the root `CMakeLists.txt` fetches them today | |
| FFmpeg with `ddagrab`, lane W25 only | the one lane C12 uses | https://ffmpeg.org/ffmpeg-filters.html, `specs/krate-demo-phase12/evidence/lane-c12.mjs` |

No model SDK, speech SDK or MCP library. `npm run check:no-ai` stays in the gate.

---

## 6. Safety design

1. **Loading.** Tests and lanes name the bundle by its path under `build/krate-demo-probes/VST3/Release/`. The fixture has no install step, and its
   isolation test stays. The phase tree keeps `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF; B25 checks both first.
2. **Settings.** C++ cases redirect with `tests/test_helpers/scoped_settings_dir.h`; the Profundum case uses `ProfundumSettingsScope`
   (`host/tests/profundum_test.cpp:118-150`), which also proves that the seed did not change. Adapter sessions have their own profile
   directory. Snapshot generation goes through `test-profile.mjs` (`runWithProfile`), as in Phase 12.
3. **Files.** Test projects: `os.tmpdir()` through `tests/helpers/temp-dir.ts`. Lane projects: `F:/tmp/krate-demo-phase25/`, one new folder per
   run, deleted by its full name. Records: `EV/records/`.
4. **Stopping the host.** As since Phase 5: request, timeout, kill by the client; every HOST-REAL case ends by checking that no host process of
   its session is left.
5. **Release on abort.** `schedule.clear`, `transport.panic` (notes and controllers), capture end, `process.stop` (returns what is left, which is
   nothing), presentation reset, editor closed, state reset. A host that is gone took its instance with it.
6. **Plugin data.** A controller's name comes from the plugin: at most 128 characters, stored as JSON data, printed in quotes, never used as a
   path, a key or a command.
7. **What never runs in a test:** a build of a plugin bundle target, pluginval, a screenshot generator, a recording, an authoring trial, a voice
   file, a CI trigger, a system VST3 folder, `C:\ProgramData`, a MIDI device.

---

## 7. Test plan

Lanes: **O** = vitest and contract tests (orchestrator), **N** = host gate, **R** = HOST-REAL in the build stage and in CI, **T** = tooling and
static checks, **B25**, **W25**, **CI** = section 10. Every multi-case C++ run goes through `tools/run-gate.js --share 4`.

### 7.1 Success criteria

| SC | File, test | How it is asserted | Lane |
|---|---|---|---|
| 001 | `host/tests/midi_controller_test.cpp`, `KrateDemoHost_DeliversControllers` | Loops over 4 block sizes and 3 rates; unpaced runs. The fixture's received record gives sample, ID and value of each point: exactly one per entry, sample difference 0. Exact comparison for 0, default and largest number; `margin(1e-9)` to the SDK function else. 20-value streams on IDs 3 and 5. One log line per entry; all fields for one entry of each kind. Section "one sample, one target": pitch bend on channels 0 and 1 at the same sample, one value 12288 and one 8192, in both upload orders. The two points arrive at one offset in upload order; the panic after them returns the parameter only when 12288 came last | N |
| 002 | same, `KrateDemoHost_ReadsMidiMapping` | Sections for the fixture and five doubles, four of them those of the spec; the `midi` member compared as JSON. The fifth has `eventInput = false` (`host/tests/test_double_plugin.h:48`) with a scripted mapping, a unit table and a program parameter: it loads normally, both lists are empty and `midiCalls()` is empty (FR-001); log lines counted by ID; every `midiCalls()` role is `Ui` and both names occur | N |
| 003 | same, `KrateDemoHost_MappingChangeRepublished` | Upload A, `setMidiMapping`, `restart(kMidiCCAssignmentChanged)`, wait for `plugin.restart`, upload B; the double's points; `unhandled` | N |
| 024 (FR-020) | same, `KrateDemoHost_RunKeepsItsParameterIndices` | Double with CC 1, CC 64 and one plain parameter. In a run: move both controllers away; `setParams` with a longer list in another order and a new last parameter that CC 2 now moves; `restart(kParamTitlesChanged \| kMidiCCAssignmentChanged)`; `plugin.listParameters` answers the new list. Then one more CC 1 entry, a `param` entry and a `param.set`: every received point has the ParamID and the value that was sent. CC 2 is refused with `controller_not_mapped`. The panic lists both controllers once, each with its own default, and the double gets one point for each. After a stop and a start CC 2 is accepted. A second section calls `canTrack` with index -1, index = count and an index of another ID: false each time | N |
| 024 (FR-021) | same, `KrateDemoHost_StoppedProgramKeepsOrder`, on the fixture | Gain 0.9, capture; program 5, capture: its component state holds the Gain of the program, 0.375; Gain 0.6, capture: it holds 0.6. Red on the flush of today, which sends the program again after the last Gain | N |
| 004 | same, `KrateDemoHost_RefusesUnmappedControllers` | Table of entry, error name, path; the 31 / 32 pair; after each refusal the received record is empty | N |
| 005 | same, `KrateDemoHost_ReturnsControllersOnEveryEnd` | Three ends as sections. The `tailBlocks` 0 case fixes the order instead of hoping for it, because `param.set` runs on the UI thread and `process.stop` on the IPC thread: (1) park the audio thread in the `onAudioBlock` seam; (2) send `param.set` as a raw line and wait until `livePointsWaiting` is 1; (3) only then send `process.stop` and wait until `stopRequested`; (4) let go. The case then requires exactly two points of that ParamID in the block of the note-offs, set value first and default last, so it cannot pass without the coincidence. Every wait has the file's guard time and a `REQUIRE`. `param.get` right after the reply. **The log (FR-007):** after each end the host log has exactly one `return_controller` line per moved parameter, with its ParamID, its exact default value and, as `sample`, the start of the block that held the note-offs. There is no such line for a controller that the schedule had returned, and the stop after a panic adds none | N |
| 006 | `host/tests/alloc_test.cpp`, `KrateDemoHost_AudioThreadAllocatesNothing` (extended) | Two runs, the counter of today 0 after each. Run 1: the schedule of the spec and the panic; the points the double received. Run 2, for the stop's own lists: its schedule moves every mapped controller away again and holds 64 notes on 4 channels, and a `REQUIRE` states that this is more than the double has parameters. No panic comes; `process.stop` ends it. `releasedNotes` has all 64, and `returnedControllers` has every moved parameter once with its exact default | N |
| 007 | `tests/unit/host-midi.test.ts` "SC-007 …" | Ramps of 10, 333, 60000 ms at four block sizes against `rampPoints`; the fake client has recorded no request after the refusal | O |
| 008 | new `tests/unit/reports-before.test.ts`, two cases | Section 7.3 | O |
| 009 | `validator-rules.test.ts`, `validator-midi.test.ts`, `validator-quality-rules.test.ts`, `validator-timeline-rules.test.ts` | Fixture folders by `loadRuleFixture` (`tests/helpers/demo-files.ts:161`); tables for the cases the spec lists | O |
| 010 | `tests/unit/timeline.test.ts` "SC-010 …" | Resolved values compared exactly in ms; snapshots with one and with two pedal targets built in the test. Two more cases for the last group of a segment (C3), pedal down at 0, note-off at 1000 ms, release 2000 ms. (press, lift) at 3000 ms in this file order: no `pedal_not_released`; with the segment's end at 6000 ms the note sounds until 6000 ms and no marker after the note-on is `holdable`; with the end at 4000 ms it sounds until 5000 ms and gives `segment_not_ended`. (lift, press) at 3000 ms: `pedal_not_released` at the press, the note sounds until the segment's end, no `segment_not_ended` | O |
| 011 | `tests/host-real/metadata-fixture.test.ts`; `metadata-generate.test.ts`, `catalog-complete.test.ts`, `validator-tables.test.ts` | The generated file equals the committed member; the two report lines as text; one planted difference per case, among them a wrong `default` and a wrong `target` of a controller and a wrong `count` of a program under an unchanged key, and a list that is missing on one side; a text search for `vstId` in member and catalog. `metadata-command.test.ts`: a fake host whose reply has no `midi` member, exit code not 0, the "older than the application" text, no snapshot file. `authoring-presentation.test.ts`: the pack of the fixture's snapshot holds `examples/action-midi-program_change.json`. `validator-tables.test.ts`: a snapshot built in the test whose only `programs` entry has a `parameterId` gives `program_change` supported; one whose only entry of controller 64 has a `parameterId` gives `sustain_pedal` and `control_change` not supported (FR-043 with S2) | R, O |
| 012 | `format-doc.test.ts`, `authoring-doc.test.ts` | Tables parsed and compared with `ACTION_KINDS`, `TIMING_CLASS`, `RULES`. A new case "SC-012 the six MIDI actions each have a worked example with 0 findings", in the form of the case for the screen actions (`format-doc.test.ts:537-545`): for each of the six, `workedExample` (:331) finds exactly one example under the heading of that action, the example contains the action, and `[...findings, ...reviewItems]` is empty. So a warning fails it too, for example `controller_not_returned` for a wheel left up. The two older cases (:521-535) stay | O |
| 013 | `authoring-examples-profundum.test.ts`, `authoring-pack-profundum.test.ts` | The file list difference is exactly five; both snapshots; a planted `program_change` file is refused. The other two trees: `authoring-fixtures.test.ts` and `authoring-presentation.test.ts` validate each of their files with 0 / 0 / 0 | O |
| 014 | `compile.test.ts`, `engine-pieces.test.ts`, `engine-segment-holds.test.ts`, `engine-start-values.test.ts`, `engine-log-view.test.ts`, `engine-cleanup.test.ts` | Entries against resolver times; two pieces; one hold; schema check of the new log; the four-row table as `it.each` with the fake host's request list. Start values: the calls for [set Gain, program, set Gain] in file order, and through the real adapter on the fake client the six requests of section 3.14. **The committed logs of older runs:** a new case in `engine-log-view.test.ts`, "SC-014 every committed execution log still validates". It walks `specs/krate-demo-phase{10,12,14}/evidence/records/` for files whose name ends in `execution-log.json` and gives each to `readExecutionLog`. It requires at least 24, 6 and 8 files, the committed numbers, and in each phase at least one note entry under `actions[].midi`, so that the old item shape is really read. All 38 validate with today's reader and hold 236 entries (checked 2026-12-26) | O |
| 015 | new `tests/host-real/host-midi.test.ts`, the three titles of the spec | Compiler, start values and pieces with the real adapter; host log parsed; `listParameters()` for hidden values, read before any stop. The first case also runs the start-value pass over [set Gain, program, set Gain] and reads the last Gain from the captured component state | R |
| 016 | `contracts/**/**-contract.test.mjs` with new fixtures under `fixtures/valid` and `fixtures/invalid` | Every valid one passes, every invalid one fails at its `$rejectedAt`; the old capability document; the lock file. The two fixtures that become valid: section 7.4 | O |
| 017 | `host/tests/profundum_test.cpp`, `KrateDemoHostProfundum_Controllers`, tags `[.][krate-demo-host-profundum]` | Mapping JSON; delivery log samples; `param.get` equals 0.5, 0, 0, 0; RMS windows with `profundumRms` | B25 |
| 018 | `EV/lane-w25.mjs`; `tests/unit/lane-projects-phase25.test.ts` checks both files beforehand | Section 10 | W25, O |
| 019 | `EV/lane-b25-build.mjs`; `EV/records/static-checks.log` | Warning count 0; listings equal; last lines of the static checks | B25, T |
| 020 | `host/tests/pacing_test.cpp`, `KrateDemoHost_RealtimePacingBound` (unchanged) and `KrateDemoHost_RealtimePacingWithControllers` `[krate-demo][host][performance]` | `pacingRun` (:183-265) gets an optional hook that uploads 11250 `pitchBend` entries, one per block, before the start. Same bars (:51-54). It also checks 11250 applied and 0 dropped | B25 |
| 021 | `demo-ci.yml` | The step "host controller cases" (section 8.3) prints one line `host gate case: <name>` for each of the six cases of SC-001 to SC-006 and the two of SC-024, and is red when one is missing; "Run native tests" has run them. The step "host midi" prints the three titles of SC-015 | CI |
| 022 | the roadmap line | read and quoted in the compliance table | T |
| 023 | `format-doc.test.ts` "SC-023 …", `authoring-doc.test.ts` | One table of (heading or paragraph, phrase) covers every statement FR-046 lists. "Same time": no order between a controller movement and a note event, the `wait`, `settleMs`, and how the pedal is then judged: a note-off at the moment the pedal goes down counts as held, and a pedal lifted and pressed at one time counts as never lifted. "Controllers": what a target is, every segment starts with all controllers at their defaults, a preset may reset the controllers, and therefore all at default and the pedal up at a `load_preset` and a `program_change`, the host returns them at the end of a run. "Sounding": the pedal, and the last movements at one time that end with a lift (S5). "Known start values": `program_change`. "Waits and settling": `settleMs` before and after a `program_change`. "Ramp overlap": controllers count. "MIDI scheduling": `controlChange` and `pitchBend` are sent. Second check, for both documents: every backticked name in snake case is a rule ID of `RULES`, an action, type or timing class, or in a short list in the test (such as `action_failed`), so `midi_type_not_supported` cannot stay in the prose (today `FORMAT.md:1299`) | O |

### 7.2 Functional requirements

| FR | Proof |
|---|---|
| 001, 002, 003 | SC-002, SC-017 |
| 004 | SC-003, SC-024 |
| 005, 006 | SC-001 (the upload order at one sample too), SC-004; `host-midi.test.ts`: two controller forms of one target at one time keep their form order through the sort |
| 007 | SC-001 (a line per entry, the counters), SC-005 (a line per returned parameter) |
| 008 | `host-profile.test.ts`, SC-016, `slate_drawn_test.cpp` (version 0.4.0) |
| 009 | SC-005, SC-006 (both lists of the stop too), SC-020, SC-024; host source rules |
| 010 | SC-005, SC-006, SC-015, SC-017 |
| 011 | SC-002, SC-016 |
| 012, 013 | SC-007; `host-adapter.test.ts` "an older host": `pluginMidi()` is `undefined`, `setProgram` names the older host and sends nothing, `panic()` returns an empty list; "a program in an upload drops the cached values": a `program` form and a ramp in one upload, then a ramp without `from`, which sends one `param.get` |
| 014 | `host-adapter.test.ts` "sets a program while stopped and drops the cached values" (requests: `state.capture`, `param.set`, `state.capture`); SC-015 case 1; SC-024 |
| 015 | `host-adapter.test.ts` "panic and stop return the controllers without a ParamID"; SC-014 |
| 016, 018, 019 | SC-009, SC-012, SC-016; `validator-schemas.test.ts` |
| 017 | SC-009 (three spellings of the pedal) |
| 020, 021 | SC-024 |
| 030 | `validator-midi.test.ts`, one table of numbers one step outside |
| 031, 032 | SC-009, SC-010 |
| 033 to 036, 040, 053, 058, 059 | SC-009 |
| 037 | SC-009; `timeline.test.ts` "FR-037 a program parameter in the catalog is known after a program_change", with a snapshot built in the test whose program has a `parameterId` and count 8: after program 5, a ramp of that parameter has `from` 5/7 and `fromAtRunTime` false, a ramp of another parameter has `fromAtRunTime` true |
| 038, 039 | SC-010; `narration-hold-points.test.ts` |
| 041 to 044 | SC-011 (FR-041 also: no snapshot from an older host; FR-043 also: a program with a `parameterId`) |
| 052 | SC-011; `EV/records/snapshots.md` with the full list of differences (section 8.5, step 5) |
| 045 | SC-013, SC-011 (the fixture's pack) |
| 046 | SC-012, SC-023 |
| 047, 048, 049 | SC-014, SC-015, SC-018 |
| 050 | SC-014 (no interval); the capture tests stay unchanged and green |
| 051 | `fixture-plugin/tests` case `KrateDemoFixture_MapsControllersAndPrograms`; SC-002 |
| 054 | SC-019's static part |
| 055 | SC-002, SC-003, SC-006 |
| 056 | SC-021 |
| 057 | SC-022 |

### 7.3 Reports before and after (SC-008)

`EV/store-reports-before.mjs` runs **once, before the first code change**, from a clean tree. It imports the validator from `src/` and writes:

- `EV/records/reports-before/snapshots/<name>.json`: byte copies of the snapshots of FR-052's list;
- `EV/records/reports-before/reports/<path>.json`: the serialized report of every demo file under `tests/fixtures/demo-files/` and
  `authoring/examples/`, without `rules/midi_type_not_supported/`;
- `index.json`: per file its path, SHA-256, the snapshot it belongs to and which context it needs (plugin build, presentation documents,
  narration voice), so that the test builds the same context.

It refuses to write when the folder exists. `reports-before.test.ts` walks `index.json`, not the folders, so files added in this phase are not
compared. It also checks the SHA-256 of each demo file: a file that was changed is a failure. Case 1 validates against the stored snapshots and
compares the bytes. Case 2 validates against the committed ones and compares after removing `snapshot.sha256` and `pluginBuild.bundleSha256`.

### 7.4 Existing tests that change first (red)

| Test | Change |
|---|---|
| `host/tests/schedule_test.cpp`, `midi_test.cpp` | the refusal of the two types becomes the refusals of section 3.3 |
| `contracts/host-protocol/fixtures/invalid/schedule-upload/control-change.json`, `pitch-bend.json` (step 1) | both match the new branches, so "every invalid fixture is rejected" would go red. They move to `fixtures/valid/schedule-upload/`, without `$rejectedAt`, beside new valid ones for `channelPressure` and `programChange`. New invalid ones take their place, each with its own `$rejectedAt`: `control-change-controller-128.json` (`/params/entries/0/controller`), `control-change-without-controller.json` (`/params/entries/0`), `pitch-bend-16384.json` (`/params/entries/0/value`), `unknown-kind.json` with `polyPressure` (`/params/entries/0/kind`) |
| `contracts/host-protocol/host-protocol-contract.test.mjs:66` | `REQUIRED_INVALID` names the four new files instead of `schedule-upload/control-change.json` |
| `contracts/host-protocol/fixtures/invalid/host-capabilities/control-change-supported.json` | no change. Its mixed list fits neither document of the new `oneOf`, and with `allErrors` Ajv still reports the `const` error of both branches at `/result/midi/supported` (tried with Ajv 8.20.0, 2026-12-26). The new valid capability document has 34 methods and rung 2, so the case about old and new hosts keeps its two shapes |
| `host/tests/dump_test.cpp:99-136` | the fixture has 7 parameters, not 2 (:104); still every field of every one |
| `host/tests/load_test.cpp:69`, :110, `host/tests/param_test.cpp:437` | `parameterCount` 7, not 2; the rest of the three cases stays |
| `host/tests/slate_drawn_test.cpp:169`, :177 | 0.4.0 |
| `tests/unit/host-midi.test.ts`, `validator-midi.test.ts` | the two types are accepted |
| `tests/unit/validator-registry.test.ts`, `rules-table.test.ts`, `format-doc.test.ts:391` | 60 rules, not 58; the new list |
| `tests/unit/host-profile.test.ts` | the second branch of `midi` |
| `tests/unit/engine-cleanup.test.ts` | the detail text and the new table |
| `tests/helpers/{fake-host-core,fake-engine-host,scripted-capture}.ts` | the six kinds, a scripted mapping, `ReleaseSummary` |
| `tests/unit/{catalog-complete,metadata-patterns,validator-profundum}.test.ts`, `metadata-presentation.test.ts:151` | names and counts; the pattern schema still refuses controllers |
| `tests/unit/authoring-fixtures.test.ts` | `NAMES` (:20-31) and "exactly the ten names": sixteen; the fixture tree's list follows, because it is built from `NAMES` (:96-105) |
| `tests/unit/authoring-presentation.test.ts` | 22 supported kinds become 28 (:160); 10 files without a schema become 16 (:179) |
| `tests/unit/authoring-examples-profundum.test.ts` | a third list of five MIDI names beside `PLAIN_NAMES` and `PRESENTATION_NAMES`, validated against the presentation snapshot; the old snapshot keeps its 9 supported kinds (:155) |
| `tests/unit/authoring-pack-profundum.test.ts` | 21 files become 26 (:168, :208); the 10 of the old snapshot stay (:110) |
| `tests/unit/{authoring-catalog,validator-tables}.test.ts` | 22 kinds become 28, 9 supported become 15 in the invented plugin's catalog, 58 rules become 60; `midiEventTypes` is compared with the list of FR-044 and no longer with `HOST_PROFILE.midi` (`authoring-catalog.test.ts:120`) |
| `tests/unit/authoring-examples.test.ts` | its own `NAMES` (:30) gets the six files; `fittingExamples` with and without `midiControllers` |
| `tests/unit/authoring-pack.test.ts` | its own `EXAMPLE_NAMES` (:29, used at :76 and :127) gets the six files |
| `tests/unit/export-pack-cli.test.ts`, `tests/helpers/workflow-chain.ts:224` | no name list; they build packs from the two test trees and are green only with the new files |
| `tests/fixtures/demo-files/profundum/README.md` | the SHA-256 it states for `plugin-metadata-presentation.json` (read by `reference-files.test.ts:295-298`) |
| pinned report texts | written again by `npm run pin:reports`, in the step that changes the snapshots and again in the step that changes the rules; the diff of an existing text may show only the snapshot's hash. The three new rules get texts, `midi_type_not_supported` loses its own |

`tests/host-real/metadata-fixture.test.ts:183` keeps its count of 2, because the new parameters are hidden.

### 7.5 C++ rules

No new test executable. `midi_controller_test.cpp` joins the enumerated list of `host/tests/CMakeLists.txt`, `midi_mapping.{h,cpp}` and
`controller_tracker.h` that of `host/CMakeLists.txt`; `fixture_midi_test.cpp` that of `fixture-plugin/tests/CMakeLists.txt`. Tags: `[krate-demo][host]`,
hidden `[.][krate-demo-host-profundum]`, timing `[performance]`. No case has a wall-clock bar in the gate, so none carries `[wallclock]`, and none
is `[long]`: SC-001's twelve runs are unpaced and short.

---

## 8. Build integration

### 8.1 `package.json` and configuration

No script and no dependency changes. `npm test`, `test:contracts`, `test:host`, `pin:reports`, `check:no-ai` and `check:plugin-names` cover the
phase; `vitest.host.config.ts` includes `tests/host-real/**` already.

### 8.2 CMake, clang-tidy, scan roots

- `KRATE_PRESENTATION_API` (root `CMakeLists.txt:145`, used :687-689) gates host and fixture as before. The host links the same SDK libraries;
  `midiconvert.h` is header only.
- The fixture never installs; its CMake file has no install rule and gets none.
- clang-tidy: target `krate-demo` exists in `tools/run-clang-tidy.ps1` (:88, :308-320) and is part of `all`. The `.sh` has none, because Krate Demo
  is Windows only (:309). The scripts need no change. Run: `./tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4`.
- **The compile database first.** The script leaves out every file that has no entry in `compile_commands.json` and only prints a line about it
  (`tools/run-clang-tidy.ps1:395-412`). `build/windows-ninja` is not the tree the gate builds, so the three new `.cpp` files are not in it. After
  the last of them is in its `CMakeLists.txt`, and before clang-tidy runs, that tree is configured again once:

  ```
  "C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
  node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json
  ```

  Then a search finds `midi_mapping.cpp`, `midi_controller_test.cpp` and `fixture_midi_test.cpp` in the database. The tidy log may have no line
  "Skipping (not in compile_commands.json" for a file under `apps/krate-demo/`; one such line makes the gate red.
- `tools/affected-tests.js` and `tools/tidy-changed-files.js` have the `apps/krate-demo` roots already. Nothing to add.

### 8.3 CI and the commit gate

`demo-ci.yml`, job `native-windows`, after "host real" (:392-404), the same form as its neighbours:

```yaml
      - name: host midi
        working-directory: apps/krate-demo
        shell: bash
        env:
          KRATE_DEMO_HOST_EXE: ${{ github.workspace }}/build/bin/krate_demo_host.exe
          KRATE_DEMO_FIXTURE_VST3: ${{ github.workspace }}/build/VST3/Release/KrateDemoFixture.vst3
        run: |
          if npm run test:host -- tests/host-real/host-midi.test.ts; then
            echo "::notice title=host midi::the controller cases passed on the real host"
          else
            echo "::error title=host midi::tests/host-real/host-midi.test.ts failed"; exit 1
          fi
```

"Run native tests" runs `tools/ci-test-shard.js`, and Catch2 prints no name of a case that passes. So a second step comes right after it (:316-326)
and names the cases, for SC-021:

```yaml
      # The step before prints no names of green cases. Same executable, same filter, one unsharded unit: a case that
      # this list holds has run there. A case that was never compiled in is red here.
      - name: host controller cases
        shell: bash
        run: |
          fail() { echo "::error title=host controller cases::$1"; exit 1; }
          build/bin/krate_demo_host_tests.exe '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' --list-tests --verbosity quiet | tr -d '\r' > host-cases.txt || fail "the case list failed"
          for name in KrateDemoHost_DeliversControllers KrateDemoHost_ReadsMidiMapping KrateDemoHost_MappingChangeRepublished \
                      KrateDemoHost_RefusesUnmappedControllers KrateDemoHost_ReturnsControllersOnEveryEnd KrateDemoHost_AudioThreadAllocatesNothing \
                      KrateDemoHost_RunKeepsItsParameterIndices KrateDemoHost_StoppedProgramKeepsOrder; do
            grep -qx "$name" host-cases.txt || fail "$name is not among the cases of the per-push filter"
            echo "host gate case: $name"
          done
          echo "::notice title=host controller cases::the eight controller cases are in the suite that passed"
```

The filter is the per-push one of `tools/ci-test-shard.js:129-131`, and that file splits only the three suites of :123, so the host suite runs as a
whole. `tools/ci-test-shard.js` itself does not change: `ci.yml` uses it too. The command and the exact-line match were tried on the
executable of `build/krate-demo-probes` (2026-12-26).

`native-windows` proves SC-001 to SC-006 and SC-024 ("Run native
tests" with "host controller cases"), SC-011's real part ("metadata fixture") and SC-015; "host gate messages" validates each message the new cases log against the changed
schemas. `orchestrator-windows` proves the vitest and contract rows. After the edit every generated-artifacts check of the lint job runs
locally.

The commit gate needs no change: `tools/hooks/guard-ci-gates.js:74-77` and :124-137 run the no-AI and plugin-name checks, the contract tests, the
host source rules and the fixture isolation.

### 8.4 Gates per task

| Task touches | Runs once, when its code is final |
|---|---|
| `host/**`, `fixture-plugin/**` | (with a new `.cpp`: `build/windows-ninja` configured again, section 8.2) `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests -- -m:2 /nr:false`; then `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests krate_demo_fixture_tests`; host source rules; clang-tidy on the changed files, with no skipped file of this project in its log |
| `src/**`, `authoring/**`, `tests/**` | `npm run typecheck`, `npm run lint`, `npm test`, `npm run check:no-ai`, `npm run check:plugin-names` |
| `contracts/**` | `npm run test:contracts` and the row above |
| step 5 of section 8.5 | `metadata-fixture.test.ts` as below, alone |
| the last build task | the opt-in host files, below; log to `EV/records/host-real.log` |

**The opt-in host files.** This phase changes the adapter, the protocol types and the reply order of panic and stop, and the existing real-host
files run through all of them. So the last build task runs every one that needs only the host and the fixture, not only the two of the
spec. `<msg>` is a new, empty folder under the OS temp directory; the host gate of the last C++ task ran with it in the same variable, and it is
removed afterwards by its full name. From `apps/krate-demo`, in Git Bash, as in Phase 12 (`specs/krate-demo-phase12/plan.md:1126-1138`):

```bash
KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe \
KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 \
KRATE_DEMO_HOST_MESSAGE_DIR=<msg> \
node node_modules/vitest/vitest.mjs run --config vitest.host.config.ts \
  host-midi.test.ts metadata-fixture.test.ts host-real.test.ts host-gate-messages.test.ts -t '^(?!.*spec B-13)'
```

`-t` leaves out the one case that opens an editor window (`host-real.test.ts:552`); vitest must report exactly 1 skipped case.
`presentation-fixture.test.ts` opens one too (:92). Both run in lane W25, and CI runs the whole of `host-real.test.ts`.

`KrateDemoFixture` is a bundle target, but it is this phase's test fixture and installs nothing, so the build stage builds it, as in Phase 12. No
product bundle is a target of any task. One heavy job at a time.

### 8.5 Order of work

| Step | Content | Why here |
|---|---|---|
| 0 | `spec.md` gets the ten texts of section 0.1 (S1 to S10), word for word. Start record: HEAD; Phase 16's lanes closed; `store-reports-before.mjs` | the requirement before the code; FR-052, SC-008: before the first code change |
| 1 | Host protocol schemas and fixtures; the two invalid fixtures that become valid, and `REQUIRED_INVALID` (section 7.4) | the capability `oneOf` lets old and new hosts pass. `HOST_PROFILE` keeps the old lists until step 6, because `midi_type_not_supported` reads it; `host-profile.test.ts` reads the first branch until then |
| 2 | Fixture plugin and its tests; test double | the host's tests need both |
| 3 | Host: one index table per run and the flush of stopped values (SC-024 for `param` entries, C9 and C10); mapping, snapshot, `listParameters`, restart (SC-002, SC-003); then upload and delivery (SC-001, SC-004, `StoppedProgramKeepsOrder`); then tracker, return and replies (SC-005, SC-006, the controller part of `RunKeepsItsParameterIndices`); version. `build/windows-ninja` configured again, then clang-tidy | each red first; the tracker needs the stable index |
| 4 | `midi.ts`, `protocol.ts`, adapter (SC-007, FR-013 to FR-015); `cleanup.ts` and the test helpers with the new return type of `panic()` | `tsc` needs them together |
| 5 | Metadata schema, `snapshotMidi`, report lines, the refusal of an older host; the three snapshots of FR-052 with their record (below), the README hash, `npm run pin:reports`; `MidiIndex` in the catalog index; `reports-before.test.ts` (SC-008, first part of SC-011) | the rules need `snapshot.midi`. The texts print the snapshot's hash, so they are pinned with it. `tables()` and `ACTION_KINDS` do **not** change yet, so no catalog has a new kind and no pack asks for a new example |
| 6 | The actions, everywhere at once (list below) | from the moment the checker accepts a file, the engine must be able to send it, the catalog must list it, a pack needs its example, and the document must describe it |
| 7 | `host-midi.test.ts` (SC-015), the two CI steps, the opt-in host files of section 8.4 | |
| 8 | Pacing and Profundum cases written, not run; lane scripts with their own `node --test` files; W25 demo files; `lanes.md`; roadmap line (SC-022); static checks log | |

**The record of the snapshots.** Step 5 writes `EV/records/snapshots.md` in the form of `specs/krate-demo-phase12/evidence/records/snapshots.md`: the
commands with the redirected profile (`runWithProfile`, seed unchanged), the SHA-256 of the bundle before and after, the hashes of old and new
file, and **every JSON path that differs** between the copy in `EV/records/reports-before/snapshots/` and the new file. The list is the output of
`EV/snapshot-diff.mjs <old> <new>`, not of a reader's eye. The script exits 1 when a path lies outside `/midi` and `/build`. For the Profundum
snapshot it must exit 0; otherwise the task stops (R8). For the fixture's snapshot the list is recorded in the same way and each path outside
the two is explained by section 3.15. This record is the proof of FR-052.

**Step 6 is one unit.** Its parts are written in this order, by one task after the other in one working tree. The parts run their own test
files; the gates of section 8.4 run once, at the end of 6d, because the code is not final before. The main loop commits the step as a whole and
never a part of it. The schema and the parts of `FORMAT.md` that mirror it change in one task (6a, as section 4.1 says). The step is not complete,
handed over or committed without 6d: until then the SC-023 cases of `format-doc.test.ts` and `authoring-doc.test.ts` are red.

| Part | Content | Tests |
|---|---|---|
| 6a | Demo-file schema, `MidiAction`, `ACTION_KINDS`, `HOST_PROFILE`, rules, `semantic-midi.ts`, `semantic-segments.ts`, resolver; the cases that `tsc` then asks for in `midiOf` (`src/engine/compile.ts:116-133`, an exhaustive switch without a default) and `rebasedMidi` (`pieces.ts:80-93`), real ones and no stubs. The rule fixtures and `npm run pin:reports`. In `FORMAT.md` the field table with the `play_events` rows, the six worked examples, the timing table, the rules table and "MIDI scheduling" | SC-009, SC-010, the cases of SC-012 in `format-doc.test.ts`; `npm run typecheck` green. The SC-023 cases are written here and stay red until 6d |
| 6b | Rest of the engine: `dry.controllers`, `audibleIntervals`, holds, start values, execution log and its schema, cleanup table | SC-014 |
| 6c | `tables()` with the six actions and its `midi` member, `playEventTypes`, the catalog's two members and its schema, completeness, `fittingExamples`, the 17 example files of section 3.13, the name pins of section 7.4 | rest of SC-011, SC-013 |
| 6d | The prose of `FORMAT.md` ("Same time", "Sounding", "Known start values", "Ramp overlap", "Waits and settling", the new "Controllers"), `AUTHORING.md` | SC-008, the rest of SC-012, SC-023; then all gates of `src/**` and `contracts/**` |

`compile` takes only a file that the checker has accepted (`src/engine/compile.ts:2`), so its tests cannot come before 6a, and the engine cannot be a
step of its own before the checker.

**No committed state accepts what it cannot send.** After steps 0 to 5 a demo file with a controller is refused, by the schema (new actions) or
by `midi_type_not_supported` (events). Step 6 opens the checker and the engine together. Steps 7 and 8 change no source under `src/` or
`host/src/`; a defect found there is fixed with a test of its own and the gate of the files it touches.

---

## 9. Plugin-side changes

None in any product plugin: no parameter, no state byte, no `process()` change, no editor change. So no XSLT sheet, no pluginval, no
`gen-screenshots.js`, no plugin lint baseline and no `version.json` change. The fixture plugin (section 3.15) is not a product and keeps its state
bytes. `plugins/profundum/` is read only.

---

## 10. Lanes that need the user or the main loop

No agent runs them. Each script takes no argument, reads no stdin, exits 0, 1 or 2, and refuses before it starts anything when a precondition is
missing. Both reuse the helpers of Phases 11, 12 and 16 by import (`requireCommittedSources`, `cappedBuild`, `warningCheck`, `hashBinaries`, `listing`,
`compareListings`, `busyMachine`, `checkInstallsOff`, `runApp`, `hostProcesses`). `EV/lanes.md` has one table per lane in the form of
`specs/krate-demo-phase16/evidence/lanes.md`.

### 10.1 Lane B25: build, Profundum, timing

- **Script:** `node specs/krate-demo-phase25/evidence/lane-b25-build.mjs`, after `lane-b12-build.mjs`.
- **First:** the main loop commits the code and starts nothing else. The user does nothing.
- **Steps:** (1) preconditions: clean sources, both install switches OFF, no build or test running, the Profundum bundle present, its SHA-256;
  (2) listing of the system VST3 folders and `ProgramData\Krate Audio`; (3) the object directories of the four targets deleted, each by its full
  name; capped build; warning check; (4) `krate_demo_host_tests.exe
  "KrateDemoHostProfundum_Controllers"` with `KRATE_DEMO_PROFUNDUM_VST3=<repo>/build/krate-demo-probes/VST3/Release/Profundum.vst3` in its
  environment, as `specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs:202` does. Without it `loadProfundum()` fails
  (`host/tests/host_test_support.cpp:746-748`), and `lane-b12-build.mjs` does not set it; (5) listing again, compared; (6)
  after 20 s without load, alone and one after the other, the two pacing cases of SC-020.
- **Checked beforehand:** the `node --test` file of the script compares its commands with this list, the variable of step (4) and its path included.
- **Record:** `EV/records/lane-b25/`: `build.log`, `profundum.log`, `pacing.log`, `result.json` (HEAD, hashes, every check, the `P5-01-RESULT` lines). The two
  listing files stay local.
- **Pass:** last line `lane-b25-build: PASS <n>/<n> checks`. **Proves** SC-017, SC-019 (build part), SC-020.
- **If red:** a pacing bar on an otherwise idle machine is a defect of this phase. It is never answered by a wider bar.

### 10.2 Lane W25: two recorded runs

- **Script:** `node specs/krate-demo-phase25/evidence/lane-w25.mjs`, after `lane-c12.mjs`.
- **First, the user:** unlocks the desktop, turns notifications off, leaves mouse and keyboard alone until the last line. FFmpeg is found
  as the capture controller finds it.
- **Steps:** B25 must have passed for this HEAD with the same binaries; the two window cases that the build stage leaves out (`presentation-fixture.test.ts` with
  `KRATE_DEMO_PRESENTATION_EDITOR=1`, and "spec B-13" of `host-real.test.ts`), as lane C12 ran them; two projects under a new folder below `F:/tmp/krate-demo-phase25/`, each
  with the run configuration of the Phase 12 Profundum projects (seeds, 48 kHz, 256); run 1 to its end; run 2 aborted by the control file on the
  `action_started` event of its action at 2000 ms; host processes listed.
- **The files,** `EV/w25-five-actions.json` and `EV/w25-abort.json`, are written and checked in the build stage by
  `tests/unit/lane-projects-phase25.test.ts`: 0 errors and 0 warnings; the first uses each of the five supported actions and returns all; the
  second has the pedal and the wheel at 1000 ms, a note-off at 1500 ms, a `set_parameter` at 2000 ms (the abort signal; the held pedal keeps the
  note sounding, so it is heard) and both returns at 6000 ms.
- **Checks:** both window cases passed. Run 1 completed, 0 failed actions, log entries of all five kinds, no `return_controller` line in the host log. Run 2 aborted, every
  cleanup step `ok`, detail `released 0 notes and 2 controllers`, two `return_controller` lines. No host process left.
- **Record:** `EV/records/lane-w25/`: run records, execution logs, `result.json`. **Proves** SC-018.

### 10.3 Lane CI

The user opens the one roadmap pull request into `main`. The main loop copies the job lines of SC-021 into `compliance.md`.

Order: build stage, B25, W25, CI. The build stage starts after Phase 16's lanes are closed (lane B16 is valid only until
`apps/krate-demo/host/` changes, `specs/krate-demo-phase16/evidence/lanes.md:60`) and does not overlap Phase 17's.

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | The panic reply takes one trip more (IPC to UI). A blocked UI thread delays it | The UI thread also serves every other reply that reads the controller. The client's timeout (`abortPanicMs`) covers it and kills the host as today. SC-005 and SC-015 run it |
| R2 | A panic without a waiting request (repeated panic) would post for nothing | Nothing is posted then; the ledger is rebuilt as before |
| R3 | The new ring element is larger and the ring twice as long | Allocated once with `ProcessLoop`, before processing; SC-006 counts allocations |
| R4 | Fast floating point changes a normalized value in its last bit | The three exact values are branches that return stored constants; the others are compared with 1e-9 |
| R5 | A plugin answers 2080 mapping calls slowly | They run once per instance on the UI thread, inside `plugin.load`, which has the long timeout. B25 shows the load with Profundum |
| R6 | A plugin changes its mapping during a run (Disrumpo's MIDI learn) | Uploaded entries keep their parameter; the next upload uses the new table; the adapter drops its copy and reports an unknown ParamID as `unmapped`, never by number. When it also reports other parameters, the run keeps its own index table (C9), tested by `KrateDemoHost_RunKeepsItsParameterIndices` |
| R7 | The resolver changes a report of an old file | SC-008 compares whole reports for every committed file, stored before the first change |
| R8 | The regenerated Profundum snapshot differs in more than `midi` and `build` | `EV/snapshot-diff.mjs` exits 1. The task stops and records the difference; it does not edit the file by hand |
| R9 | The bundle in `build/krate-demo-probes` was replaced since Phase 16 | Its SHA-256 is recorded at the start, at snapshot generation and by B25 |
| R10 | The host is newer than the committed sidecar tests expect, because the fixture has 7 parameters | The five are hidden, so drift and join leave them out and only name them in the report line (`generate.ts:269-290`) |
| R11 | Phase 17 has a finished plan that changes the same fixture files | One phase at a time (spec, Lanes). Whoever comes second writes the fixture snapshot again |
| R12 | A second program point and a Gain set in one block have no promised order | In the take: `settle_too_short` on both sides (DS12); the longest block is 93 ms. In the start-value pass: a capture before and after each program, and a flush that sends each value once (C10) |
| R13 | An application with a newer schema meets an older host | FR-013, tested without a host (SC-007). The host's silence is `undefined` and never two empty lists, so `krate-demo metadata` cannot store "listens to nothing" for a plugin that was not asked |
| R14 | Step 6 is large, and its gates run only at its end | Its four parts have their own test cases, and each part ends with the cases of its row green; only the SC-023 cases stay red until 6d. Smaller steps would leave a state in which a pack test is red or a valid file cannot be sent |
| R15 | The one flush per value (C10) changes what a second `state.capture` sends | The processor has the earlier values already, and everything that replaces the plugin's state drops them (`dropStoppedLive`). The host gate runs the existing cases of `state_test.cpp`, `preset_test.cpp` and `cycles_test.cpp` unchanged |

---

## 12. Plan decisions

| PD | Decision | Reason |
|---|---|---|
| PD1 | The host resolves a controller on the IPC thread, at upload | The audio thread gets a plain parameter point and needs no table |
| PD2 | The mapping is a member of `DumpSnapshot`, not a second published object | An upload never sees a dump and a mapping of different instances |
| PD3 | The tracker is indexed by the index table of the run (PD15) and checks index and ParamID before the point is delivered | Fixed size, O(1), two controllers of one target are one member, and nothing is moved that cannot be returned |
| PD4 | The return goes through the held-entry path to the mirror | One way to the edit controller, the same order guarantee as applied entries |
| PD5 | Panic replies are completed on the UI thread after a drain | FR-010's last bullet, without a wait on any thread |
| PD6 | `expandMidi` returns a union; `blockSize` is optional and needed by a ramp only | The two callers that want notes only keep their signatures |
| PD7 | A ramp's start value is put into the form by the compiler, from the resolver | One calculation of `from`; the adapter keeps no controller state |
| PD8 | `panic()` returns `ReleaseSummary` instead of a second method | One request, one reply |
| PD9 | The ParamID to controller lookup is in the adapter, from `plugin.listParameters` | No ParamID above it (FR-041, FR-048) |
| PD10 | Down is `2 * number > largest number` | One rule for 7 and 14 bits; 64 is down, 63 is up, as FR-017 |
| PD11 | `programs[].parameterId` is optional in snapshot and catalog (C1) | FR-037 cannot be met without it. `program_change` is supported with or without it (S2) |
| PD12 | Controller findings bring their own `fixHint`; the registry's texts stay | FR-036: old findings stay word for word |
| PD13 | `reports-before` has an index with hashes and contexts | The test compares the same inputs, and a changed file cannot slip through |
| PD14 | The pacing case uses pitch bend in every block, alternating between two values away from the centre | Every block has an entry and a tracker update; nothing is left out as an equal point, because uploads are not thinned |
| PD15 | A run keeps the parameter dump it started with; the three doors into it translate by ParamID (C9) | One rule at three places on the IPC and UI threads corrects every table by index; the other way is a guard in every table of the audio side |
| PD16 | The parameter flush sends each held value once (C10) | The only way to give two stopped changes an order; clearing the values instead would break Phase 5 FR-143 |
| PD17 | `pluginMidi()` is `undefined` when the host did not answer | An empty list is a statement about the plugin, and an older host makes none |
| PD18 | Checker, engine, catalog, examples and documents of the six actions are one step | Section 8.5: no gate can be green in between, and no accepted file is without an engine path |
| PD19 | A last pedal group that ends with a lift holds to the later of segment end and lift plus release (C3) | FR-038 with S3. The pedal still counts as never lifted (Q5, DS14); without the second time, a release that is cut off would get no finding |
| PD20 | The stop has a list of its own for the controllers; the fixed array of the notes stays | Up to 2048 notes can sound, whatever the number of parameters. One list sized by the dump would allocate on the audio thread or lose notes |

---

## 13. Open questions

None. The five clarifications of the spec are answered. Two of its readings can still be overruled by the user, and both have one place in the
code: the reading of Q15 (FR-057, FR-058) is the missing `kCanAutomate` check of section 3.3 and the missing rule; DS8's error and warning are
the two severities in `rules.ts`.

---

## Review notes

Points of the review of 2026-12-26 that were taken over in another form than proposed:

- **C3, "amend FR-038, DS14 and Q5 of the spec with a last-group exception".** Done in part. DS14 and the answer to Q5 do not change: a pedal
  lifted and pressed at one time was never lifted, in the last group too, and holds the note to the segment's end at least. FR-038 itself does
  get a sentence (S3), as the second review asked, because the later of the two times and its `segment_not_ended` are more than the FR says. The proposed test expected the hold to end at the lift plus the release. The two new cases of the SC-010
  row expect the segment's end when that is later.
- **Start values, "flush with `captureState()` before and after each program step".** Taken over, but it is not enough alone. The host keeps the
  values it has flushed and sends all of them again with the next capture (`host/src/process_loop.cpp:839-869`), so the program would still come
  after the last Gain. C10 corrects the flush, and `KrateDemoHost_StoppedProgramKeepsOrder` is red without it.
- **Real-host files of the last build task.** `host-real.test.ts` and `host-gate-messages.test.ts` are added. `presentation-fixture.test.ts` and the
  case "spec B-13" are not, because each opens a real editor window, which no agent does. They run in lane W25.
