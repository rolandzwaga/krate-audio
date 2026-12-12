# Block size and sample rate: shared-code design — 2026-12-02

This document is the base of the fix plan for the block-size and sample-rate audit (`specs/block-rate-audit/`).
It says which shared components carry the fixes, what each plugin changes to adopt them, in which order, and
which decisions wait for the user. The bars B1 to B4 are the user's rulings of 2026-12-02 and are not restated.

Words used throughout:

| Word | Meaning |
|---|---|
| host block | the samples of one `process()` call |
| slice | a run of samples inside a host block that the plugin renders in one piece |
| tick | a sample position where a clock's phase is 0 |
| absolute | counted from activation, across host blocks; never from the start of a host block |
| reference cell | a clock of 512 samples at 44.1 kHz, the same length in time at every rate (557 samples at 48 kHz, 2229 at 192 kHz) |
| policy | how the values of one parameter ID reach the plugin (table in 2.3) |
| curve | the value a parameter's automation points define at every sample (2.3, ruling R21) |
| delivered | handed to the plugin's code at a position; until then a value is pending |
| cap | the longest slice a plugin renders: a constant of the plugin, cut on absolute multiples of it |

## 1. Decision

The base is the "Reference-clock timeline" proposal. Everything between `ProcessData` and a plugin's renderer
becomes shared code in `plugins/shared/src/processor/`: an event cursor and a parameter-automation reader lifted
unchanged from Profundum, a slice loop that cuts a host block only at positions that are functions of absolute
sample time (event offsets, parameter steps, ticks of absolute clocks, an absolute size cap), one transport
adapter and one bus guard. A thin `HostBlockSlicer` composes them, so each plugin's `process()` makes one call.
Control-rate work runs on `Krate::DSP::ControlClock`, a Layer-0 counter whose phase survives every call. Work
that today runs once per host block moves to the reference cell: the voiced 44.1 kHz / 512 render keeps its
cadence and its CPU cost, and every other block size and rate gets the same cadence in time. Every quantity fixed
in samples or per sample is re-derived in `prepare()` through one core header, `rate_reference.h`, which returns
today's value at 44.1 kHz by a branch. Each shared DSP block is tested alone for partition invariance and for
reset-equals-fresh, and each plugin through the promoted probe with a baseline that only shrinks.

Why this one:

- It starts from code that passes. Profundum's slice loop is the one structure the probe shows working: its 48
  failing block-null rows are all in the two scenarios that automate parameters (`automation` 24, `mass` 24,
  `probes/rows-profundum.csv`). The first shared task is an extraction, proven by Profundum's own tests and
  then by Vorago's, whose loop is the same code (`plugins/vorago/src/processor/processor.cpp:51, 393-466, 710, 1006`).
- It leaves the 44.1 kHz / 512 render and the CPU budgets where they are for everything that can be kept, and
  names every case that cannot (section 5; 5.2 is the index).
- Its pieces are small headers with their own unit tests; a defect in one is found before a plugin adopts it.

### Judges' scores

| Proposal | Judge 1 | Judge 2 | Judge 3 | Mean | Picked by |
|---|---|---|---|---|---|
| ProcessTimeline: one host-block normaliser that owns `process()` | 8.5 | 4.5 | 5.5 | 6.2 | Judge 1 |
| Granularity-free DSP blocks (no plugin layer) | 7.5 | 6 | 7 | 6.8 | none |
| Reference-clock timeline (lift Profundum's loop, reference cell, 44.1 kHz anchor) | 8 | 8 | 8 | 8.0 | Judges 2, 3 |

### Grafts

| Idea | From | Marked by | How it is taken |
|---|---|---|---|
| Lift Profundum's `buildEventOrder`, overflow queue, `lastPointOf`, `collectPedalPoints` byte-equal, first | Reference-clock | all three | 2.2, 2.3; first task of section 4 |
| `dsp_partition_check.h`: every shared DSP block passes partition and reset-equals-fresh checks alone | DSP blocks | all three | 2.21; a precondition in section 4 |
| Staged landing: byte-identical first, then control work, then cuts | ProcessTimeline | Judges 2, 3 | section 4, for every plugin, not only Innexus |
| New processor clocks are defined in time now; the engines' compile-time grids move only as measured follow-ups | ProcessTimeline | Judge 2 | 2.8, ruling R2 |
| One call per plugin; transport, bus, zero-length rule and activation snap in one place | ProcessTimeline | Judge 1 | `HostBlockSlicer` in 2.4 |
| The 512-sample reference cell | Reference-clock | Judges 2, 3 | 2.9 |

### Where the judges disagreed

| Question | Positions | Decision | Why |
|---|---|---|---|
| One class that owns `process()`, or small pieces | Judge 1 wants one layer so no plumbing stays per plugin. Judges 2 and 3 call the single class the largest blast radius and a serial blocker. | Small headers (cursor, automation, slice loop, transport, bus), each tested alone, plus `HostBlockSlicer`, a composition with no logic of its own. The plugin keeps its `process()` and calls `run()` once. | Both wishes hold: nothing is hand-wired per plugin, and a fault is confined to a header with its own test. |
| `ControlClock` for all 25 headers that declare `kControlChunkSamples` / `kControlInterval` | Judge 1 wants one clock everywhere. Judges 2 and 3 want the compile-time grids left alone. | `ControlClock` replaces every hand-rolled phase counter and every per-call chunk loop. The 25 constants, their `std::array` scratch and their `static_assert`s stay in this plan. | No finding is caused by the duplicated constant: the defects are phases that restart per call and per-tick increments that ignore the rate. A changed systems header also pulls every consumer's suite into every gate. |
| Disrumpo's modulation cell | 64 samples (ProcessTimeline; top CPU risk per Judges 2, 3) or 512 (the other two); interpolated across the cell (DSP blocks; Judge 2: contradicts bit-identity) or held | 512-sample reference cell, values held | Same call count as today at 512, lower at small host blocks. Ruling R4 keeps the finer cell available. |
| A zero-length call | Judge 2: the base proposal both carries the points and applies them at once | Settled in 2.3 and 2.4: a zero-length call is exactly "these points and events at offset 0 of the next call" | That is what the probe's flush row and its `varying+zero` plan compare (`probes/block_rate_probe.h.txt:21-22, 1749-1771`). |
| Coarse automation on the cell | Judges 2, 3: passes B1 but may be reopened | The clock that delivers continuous values is one constant per plugin (ruling R1) | A finer answer is a one-line change plus that plugin's CPU lane, not a redesign. |

### Seven points the proposals got wrong or left open, settled from the code

1. **Not everything can stay bit-identical at 44.1 kHz / 512.** The 512 render applies values computed from the
   whole block before rendering it. Free-running work (LFOs, chaos, smoother advances, frame clocks) can be
   advanced through a cell at its start, so it stays identical. Work that read its own block's input cannot:
   Disrumpo's audio-driven modulation sources read `modInputL/R` of the block they then shape
   (`plugins/disrumpo/src/processor/processor.cpp:365-398`), and Innexus loads the sidechain frame of the block it is
   about to render. A causal render has only the previous cell's input. These react up to one cell later
   (rulings R4, R5). The Disrumpo preset generator names Env Follower 51 times, Transient 26 and Pitch Follower 11
   among 286 source references (`tools/disrumpo_preset_generator.cpp`), roughly three routes in ten.
2. **Continuous values reach the DSP only at ticks, never at host points, and a value that waits for its tick
   must not be lost and must not overwrite a state loaded after it.** Delivering a single step at its own offset looks better but is not
   block-invariant: whether a point is a step or a knot of a ramp depends on which other points share its
   block. Tick-only delivery is a pure function of the curve and of absolute time. Its price is response time:
   every Continuous change, live or automated, is heard up to one cell after the block that carries it wherever
   the block start is not a tick (ruling R1, and 5.1 for the tests that assert otherwise). No proposal said
   where a value lives between its point and the next tick. 2.3 keeps it pending, shows it to `getState`
   without running a handler off the audio thread, and drops it when a state is loaded after it, so a stale
   host point never overwrites a preset.
3. **Random and Sample & Hold keep their trigger at the start of the call.** BR-016 asks for
   `processBlock(n) == n x process()`. Once the sources are only ever called with whole absolute cells, the
   block dependence is gone without that change, and the 44.1 kHz / 512 render of every Random and S&H route
   stays as it is.
4. **Which curve the points of a queue define is the host's convention.** The first draft held a value until
   the first point of a call. The SDK's own helper ramps from the value at the start of the block to the first
   point (`extern/vst3sdk/public.sdk/source/vst/utility/sampleaccurate.h:262-279`). The probe hides the difference,
   because its host puts a knot on both edges of every block (`probes/block_rate_probe.h.txt:14-20`). A host that
   sends one knot per block does not: under the first draft its ramp became a staircase cut by the host block.
   2.3 takes the SDK's reading for automation and treats controller points as the steps their MIDI messages
   are; ruling R21 puts the choice to the user, with both host models measured.
5. **The slice cap is a constant of the plugin, never the host's maximum.** B1 includes "a setupProcessing
   maximum larger than the blocks actually passed". A cap read from `ProcessSetup` moves the cuts with that
   maximum: Iterum and Ruinae store it as `maxBlockSize_`, and Membrum derives `couplingBlockSize_` from it
   (`plugins/membrum/src/processor/processor.cpp:1572, 1581`). Every cap in this design is a `constexpr` multiple of
   512, so the 512 reference render is never cut by it, and buffers are prepared to it.
6. **Controller data must not cut the render.** Ruinae's R-006 rule keeps the engine call count following the
   notes and the block length, not the density of bend, expression and pressure data
   (`plugins/ruinae/src/processor/processor_midi.cpp:144-172`; pinned by `tests/integration/mpe_test.cpp:588-598`:
   500 expression events, one engine call). A loop that cuts at every event loses that. The handler says which
   events cut (2.4).
7. **"Unchanged at 44.1 kHz" holds for code that runs at the host rate, and a fresh instance's first block is
   part of the reference.** Disrumpo clocks its shapers at 2x to 8x, so a 44.1 kHz host runs FractalDistortion
   at 352.8 kHz in an 8x lane, above its 192 kHz clamp (`fractal_distortion.h:266`,
   `plugins/disrumpo/src/dsp/distortion_types.h:167-182`, `distortion_adapter.cpp:286`). Innexus plays a file
   analysed at 48 kHz at a 44.1 kHz host. An unprepared `ModalResonatorBank` has its smoothing and followers
   at 0 at every rate (`modal_resonator_bank.h:1080-1098`). And a fresh Ruinae glides its delay smoothers from
   construction values where a re-prepared one snaps (`ruinae_effects_chain.h:176-185`). Section 5.2 lists
   every change of this kind; none is waved through as "by construction".

## 2. Shared components

New names were checked on 2026-12-02 with a grep over `dsp/`, `plugins/`, `tests/` and `tools/`: no match for
`ControlClock`, `BlockEventCursor`, `nextCutOffset`, `BlockAutomation`, `AutomationPolicy`, `CurveConvention`,
`deliverPendingBefore`, `dropPending`, `renderSliced`, `renderAtItems`, `HostBlockSlicer`, `SliceClock`,
`SliceClocks`, `SliceOptions`, `onCallStart`, `cutsRender`, `requestStateLoaded`, `requestParamPush`,
`HostTransport`, `StereoOut`, `resolveMainOut`, `tailSamplesFromSeconds`, `dispatchMidiEvent`,
`arpAutomationPolicy`, `MusicalStepClock`, `samplesToNextBoundary`, `PreciseLinearRamp`, `GridDeliveredValue`,
`ReferenceLatencyPad`, `setLookaheadMs`, `processCells`, `cellClock`, `kVoicingReferenceRateHz`,
`rateScaledPow2`, `onePolePoleAtRate`, `hzAtReferenceNyquist`, `lowpassSectionD`, `highpassSectionD`,
`biquad_section_d`, `setDampingReferenceRate`, `setDynamicsEnabled`, `PartitionPlan`,
`checkPartitionInvariant`, `checkResetEqualsFresh`,
`checkBlockRateInvariance`, `BlockRateCase`, `ProbeHostModel`, `samplesToNextReferenceCell`. Two pieces of
existing code are promoted, never copied: `detail::BiquadSectionD` with `allpassSectionD`
(`dsp/include/krate/dsp/processors/crossover_filter.h:66-110`; 2.13) and MonoHandler's double, sample-counted
glide (`dsp/include/krate/dsp/processors/mono_handler.h:541-616`; it becomes `PreciseLinearRamp` in 2.12).
`ArpKeyEvent`, `TimedEvent` and `SingleEventView` exist only inside Ruinae's processor and are deleted there.

All process-side headers are header-only, hold fixed `std::array` storage, allocate nothing, take no lock and
throw nothing; `tools/lint-audio-thread-allocations.js` runs over them like any audio-path code.

### 2.1 dispatchMidiEvent

- **Location:** `plugins/shared/src/midi/midi_event_dispatcher.h` (namespace `Krate::Plugins`).
- **Status:** extend-existing.
- **API:**
  ```cpp
  template <class Handler>
  void dispatchMidiEvent(const Steinberg::Vst::Event& event, Handler& handler);  // the switch body at :105-167
  // dispatchMidiEvents(list, handler) stays as a loop over it, for callers with no time axis.
  ```
- **Contract:** one event, no offset: the cursor and the slice loop decide when it fires. Velocity 0 note-on is a
  note-off; the note-id overloads, note expression and legacy pitch bend work as today. No state. The
  "block-quantized by design" comment (:79-85) is replaced by a pointer to `block_slicer.h`.
- **Unit tests:** `plugins/shared/tests/test_midi_event_dispatcher.cpp`: the existing case, plus each event type
  through the single-event entry equals the list form.
- **Resolves:** event-offset-ignored, duplication. BR-055.
- **Adopters:** innexus, ruinae, gradus.
- **Replaces:** `plugins/ruinae/src/processor/processor_midi.cpp:32-74` (`SingleEventView` and the per-event wrap);
  `plugins/innexus/src/processor/processor_midi.cpp:25` (the whole list at block start);
  `plugins/gradus/src/processor/processor.cpp:181-218` (its own list walk; the include at :16 becomes a use).

### 2.2 BlockEventCursor

- **Location:** `plugins/shared/src/processor/block_event_cursor.h` (new folder `processor/`, listed in
  `plugins/shared/CMakeLists.txt`).
- **Status:** new.
- **API:**
  ```cpp
  template <std::size_t kMaxSorted = 1024>
  class BlockEventCursor {
  public:
      template <class CutsOf>                                   // bool(const Event&); asked once per event while the order is built
      void begin(Steinberg::Vst::IEventList* events, std::size_t total, CutsOf&& cutsOf) noexcept;
      [[nodiscard]] bool hasPending() noexcept;                 // sorted queue first, then the overflow queue
      [[nodiscard]] std::size_t nextOffset() const noexcept;    // the next event of any kind; valid while hasPending()
      [[nodiscard]] std::size_t nextCutOffset() const noexcept; // the next event that cuts the render; total when none
      template <class F> void popDue(std::size_t cursor, F&& onEvent) noexcept;   // every event with offset <= cursor
      template <class F> void applyAllNow(F&& onEvent) noexcept;                  // list order, no render (zero-length call)
  };
  ```
- **Contract:** Profundum's `clampOffset` (`plugins/profundum/src/processor/processor.cpp:71-77`), `buildEventOrder`
  (:917-943) and pending / overflow reader (:405-445), moved unchanged. The first `kMaxSorted` events are placed by
  a stable insertion sort on the offset clamped into `[0, total - 1]` (equal offsets keep list order; O(n) for a
  conformant list). Events past `kMaxSorted` are read in list order at `max(clamped offset, previous offset)`.
  None is dropped, none moves to the block start, nothing is allocated. Each sorted entry carries one bit: does
  the event cut the render (2.4). `nextCutOffset` walks a second index over the cutting entries, so a dense
  controller stream costs O(events) per call, never per slice. With the default `cutsOf` (always true) the
  cursor is Profundum's, bit for bit. An overflow event always cuts.
- **Unit tests:** `plugins/shared/tests/test_block_event_cursor.cpp`: sorted, unsorted and equal offsets; negative
  and past-the-end offsets; 1025 and more events; null and empty lists; `applyAllNow` order; 2000 expression
  events among four notes give the four notes' offsets from `nextCutOffset`. The lift is byte-equal when
  `Profundum_MidiEventTranslation` and Vorago's `midi_event_test.cpp` pass unchanged.
- **Resolves:** event-offset-ignored, duplication, zero-length-block, fixed-buffer-capacity. BR-037, BR-055,
  BR-070, BR-126.
- **Adopters:** profundum, vorago, seraphis, membrum, ruinae, innexus, gradus.
- **Replaces:** `profundum processor.cpp:71-77, 405-445, 917-943`; `vorago processor.cpp:51, 393-447, 1006-1030`;
  `seraphis processor.cpp:105-111, 1582-1599`; `membrum processor.cpp:568-594` (an out-of-order event is clamped to
  the current position, not sorted); `ruinae processor_midi.cpp:57-131, 205-230` (`TimedEvent` and `ArpKeyEvent`
  queues, which flush to the buffer start on overflow).

### 2.3 BlockAutomation

- **Location:** `plugins/shared/src/processor/block_automation.h`.
- **Status:** new.
- **API:**
  ```cpp
  enum class AutomationPolicy : std::uint8_t {
      Continuous,   // the host's automation curve; delivered at reference-cell ticks
      Controller,   // every point a step, as its MIDI message was; delivered at the fine control tick (pitch bend, mod wheel, pressure)
      Discrete,     // every point is a step at its sample offset (stepCount > 0: lists, toggles, modes, seeds)
      Trigger,      // every point visited in order at its offset; the plugin fires on value >= 0.5
      Pedal,        // transitions only, at their offsets, after the notes at the same offset
      BlockStart    // migration only: the last point, delivered before the first slice (today's behaviour)
  };
  enum class CurveConvention : std::uint8_t { LinearFromPreviousCall, HoldUntilFirstPoint };
  inline constexpr CurveConvention kCurveConvention = CurveConvention::LinearFromPreviousCall;   // ruling R21

  [[nodiscard]] bool lastPointOf(Steinberg::Vst::IParamValueQueue*, Steinberg::Vst::ParamValue&) noexcept;

  template <std::size_t kMaxQueues, std::size_t kMaxPoints = 4096>
  class BlockAutomation {
  public:
      template <class PolicyOf>
      void begin(Steinberg::Vst::IParameterChanges*, std::size_t total, PolicyOf&& policyOf) noexcept;
      [[nodiscard]] std::size_t nextStepOffset(std::size_t from) const noexcept;       // Discrete / Trigger / Pedal
      template <class F> void popDueSteps(std::size_t cursor, bool pedalPass, F&& onValue) noexcept;
      [[nodiscard]] bool curvePending(AutomationPolicy clockClass) const noexcept;      // a curve value not delivered yet
      template <class F> void deliverCurves(AutomationPolicy clockClass, std::size_t tickOffset, F&& onValue) noexcept;
      template <class F> void deliverPendingBefore(std::size_t offset, F&& onValue) noexcept;   // every pending value, as it stood one sample before offset
      template <class F> void deliverAllNow(F&& onValue) noexcept;                      // BlockStart ids; flushPending()
      void end() noexcept;                                                              // keeps undelivered curve values
      void reset() noexcept;
      void dropPending() noexcept;                                                      // audio thread: a state was loaded after these points
      template <class F> void readPending(F&& onValue) const noexcept;                  // any thread: (id, normalized) of each pending value
  };
  ```
- **Contract:**
  - *Reading.* Every point of every queue is read, checked with `Krate::DSP::detail::isFinite`, clamped to
    `[0, 1]`, its offset clamped into the call: the hygiene of Profundum's `lastPointOf` (:92-110) and
    `collectPedalPoints` (:987-1014), which move here.
  - *Continuous curve.* Linear between consecutive points of a call. Before the first point of a call it runs
    from the value the curve had at the end of the previous call to that point (`LinearFromPreviousCall`, the
    reading of the SDK's helper, `sampleaccurate.h:262-279`); a point at offset 0 is a jump. After the last point
    it holds. The plugin receives the curve's value only at the ticks of the cell clock. Ruling R21 puts the
    other reading (`HoldUntilFirstPoint`) to the user; the choice is the one constant above.
  - *What the curve is exact for.* A host that puts a knot on both edges of every block a ramp covers (the
    probe's model, `probes/block_rate_probe.h.txt:14-20`) and a host that sends one knot per covered block: every
    cut rebuilds the same curve, so the same values reach the same absolute ticks. A step sent as one lone point
    at an offset above 0 is, by the same reading, a ramp from the start of its call. The harness therefore sends
    a step as two points (the held value one sample earlier, then the new value; section 7); a host that sends
    the lone point gets the ramp its own model defines. Under `HoldUntilFirstPoint` the lone step is exact and
    the one-knot host gets a staircase cut by its block.
  - *Controller.* Each point is a step. The value at a controller tick is the last point at or before it: a
    pure function of the points in absolute time, exact under any host model, and what Ruinae does today for
    bend, aftertouch and mod wheel (`plugins/ruinae/src/processor/processor_params.cpp:250-266`). The probe refuses
    a ramp on a Controller ID.
  - *Pending.* A value that has not reached a tick when the call ends stays pending and is delivered at the first
    tick at or after the next call's start.
  - *A pending value never outlives a step.* Before a Discrete or Trigger point is delivered at an offset,
    every pending curve value is delivered as it stood one sample earlier (`deliverPendingBefore`). A value that
    was waiting for its tick is then never applied after a step that changes what it means: in Profundum an
    E-parameter edit goes to the endpoint Edit Target selected when the edit was made
    (`plugins/profundum/src/processor/processor.cpp:787-805`).
  - *Steps.* Discrete, Trigger and Pedal points are delivered at their own offsets. Pedal keeps transitions only,
    so more than 128 pedal points in a block lose nothing (BR-111).
  - *Zero-length call.* Steps are delivered at once; curve values become pending. That is the same as the points
    arriving at offset 0 of the next call.
  - *A state load.* `Processor::setState` runs on the message thread and never touches this object. It raises the
    slicer's atomic request (`requestStateLoaded`, 2.4), the pattern of `clearLatchPending_`
    (`profundum processor.cpp:385, 593`) and `latchReleasePending_` / `forcePushPending_`
    (`vorago processor.cpp:368, 378`). The audio thread reads the request at the top of the next call and before
    every curve delivery, and calls `dropPending()`. A host point that was waiting for its tick never overwrites
    a state loaded after it. Today that point was applied in its own call, before the load; the outcome is the
    same: the load wins.
  - *One parameter store, and `getState`.* A plugin's atomics are written when a value is delivered. Each pending
    value is mirrored in one 64-bit atomic (the ID and the value as a float), so any thread reads a whole pair.
    `Processor::getState` builds its state image from the atomics as today, then calls `readPending` and lays
    each pair onto that local image with the parameter's own taper (a pure function in the plugin's state code).
    It never calls a parameter handler: in Profundum an E-parameter handler writes an endpoint slot and its
    dirty flag, which `applyEndpoints` reads on the audio thread (`processor.cpp:826, 863`). A host that flushes a
    parameter while no audio runs still saves it.
  - *Capacity.* `kMaxQueues` is at least the plugin's registered parameter count (one queue per ID at most), so
    queues never overflow. When the point pool is full, further points of a queue overwrite that queue's last
    slot: the last value of every queue always survives.
  - *Limit.* A host ramp on a Discrete ID is applied knot by knot, because a plugin cannot know where a stepped
    parameter crosses between knots. The probe refuses such a scenario (section 7).
- **Cost:** O(points) per call; one multiply-add per moving ID per tick; one `getParameterCount()` when nothing moves.
- **Unit tests:** `plugins/shared/tests/test_block_automation.cpp`: the same step-and-ramp script cut ten ways
  (blocks of 1, 7, 64, 512, 2048, 8192, varying, varying with zero-length calls, a maximum above the blocks)
  delivers the same values at the same absolute ticks, under both host models; the R21 measurement (both
  conventions against three host models: knots on both block edges, one knot per block at its last sample, one
  point per block at offset 0; the largest deviation from the 512 cut and from the ideal ramp at blocks of 64,
  512, 2048 and 8192, printed for the report); steps at exact offsets; a Controller stream of lone points gives
  the same tick values in every cut; the pulse `{1.0 @ 10, 0.0 @ 20}` is seen; pedal transitions past 128;
  non-finite and out-of-range points; a full pool keeps last values; a value pending before a step is delivered
  before it; a pending value survives calls, is read from a second thread while the audio thread delivers
  (TSan lane), and is not delivered after a state-load request; `lastPointOf` equals Profundum's.
  `tests/test_helpers/preset_state_paths_probe.h` (`checkPresetStatePaths`) gains two moves for every plugin: a
  parameter flushed in a zero-length call with no audio is in the next `getState`; a point, then `setState`,
  then audio leaves the loaded value standing.
- **Resolves:** param-block-quantised, param-smoothing-per-block, duplication, zero-length-block,
  fixed-buffer-capacity. BR-002, BR-003, BR-018, BR-031, BR-056, BR-074, BR-080, BR-089, BR-101, BR-108, BR-109,
  BR-111, BR-125, BR-144, BR-185, BR-198, BR-211.
- **Adopters:** iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum.
- **Replaces:** the nine last-point readers: `iterum processor.cpp:436-447`; `disrumpo processor_params.cpp:55-90`;
  `ruinae processor_params.cpp:135-166, 250-267`; `innexus processor_params.cpp:20-59`; `gradus processor.cpp:622-640`;
  `membrum processor.cpp:206-214`; `seraphis processor.cpp:1883-1941`; `vorago processor.cpp:668-735`;
  `profundum processor.cpp:92-110, 771-807, 987-1014`. The per-ID routing (`handleParamChange`, the pack
  dispatch, `routeParamChange`) stays in each plugin and is called per delivered value.

### 2.4 renderSliced and HostBlockSlicer

- **Location:** `plugins/shared/src/processor/block_slicer.h`.
- **Status:** new.
- **API:**
  ```cpp
  struct SliceClock { Krate::DSP::ControlClock* clock = nullptr; bool slicerAdvances = true; };
  struct SliceClocks {
      SliceClock cell;           // reference cell: Continuous delivery and onCell
      SliceClock controller;     // fine tick: Controller delivery and onControlTick (an engine's own grid: slicerAdvances = false)
      std::size_t maxSlice = 0;  // cap in samples, cut on the absolute position (0: none); a constexpr of the plugin, a multiple of 512
  };
  struct SliceOptions { bool needsAudioOut = true; bool eventsAtCallStart = false; /* migration only */ };

  // Handler (optional members are concept-detected, as the dispatcher's HasPitchBend is):
  //   AutomationPolicy policyOf(ParamID) const;
  //   void onParam(ParamID, double normalized, AutomationPolicy);   // a value delivered at this position
  //   void onParamsDelivered(std::size_t offset);                   // once per position with deliveries, and once after a request: the change-only pushes
  //   void onEvent(const Steinberg::Vst::Event&);
  //   void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctxAtOffset);
  //   optional: void onCell(std::size_t offset);  bool wantsCell() const;
  //   optional: void onControlTick(std::size_t offset);  bool wantsControlTick() const;   // true while stored controller data waits for the tick
  //   optional: bool cutsRender(const Steinberg::Vst::Event&) const;   // default true; false: controller data, handed over without a cut
  //   optional: std::size_t nextCut(std::size_t from) const;  void onCut(std::size_t offset);   // a plugin's own cut source
  //   optional: void snapToParameters();                            // first slice after reset(); opt-in, see the contract
  //   migration only: void onCallStart(std::size_t total, const Krate::DSP::BlockContext& ctxAtStart);

  template <class Cursor, class Automation, class H>
  void renderSliced(std::size_t total, Cursor&, Automation&, const SliceClocks&, const HostTransport&, H&) noexcept;

  template <class Item, class Apply, class Render>   // Item has .sampleOffset; sub-slices one slice at generated items (arp output)
  void renderAtItems(std::span<const Item> sortedByOffset, std::size_t n, Apply&& apply, Render&& render) noexcept;

  template <std::size_t kMaxQueues, std::size_t kMaxPoints = 4096, std::size_t kMaxSortedEvents = 1024>
  class HostBlockSlicer {
  public:
      void prepare(double sampleRate, const SliceClocks&) noexcept;        // setupProcessing
      void reset() noexcept;       // setActive(true): rewinds the clocks it advances, clears pending, arms the activation snap
      template <class H> Steinberg::tresult run(Steinberg::Vst::ProcessData&, H&, SliceOptions = {}) noexcept;
      template <class H> void flushPending(H&) noexcept;                   // setActive(false), setProcessing(false): no process() is running
      template <class F> void readPending(F&& onValue) const noexcept;     // Processor::getState (any thread)
      void requestStateLoaded() noexcept;   // any thread (setState): pending curve values are dropped, then one push
      void requestParamPush() noexcept;     // any thread (a message changed the parameter store): one push, pending values kept
      [[nodiscard]] HostTransport& transport() noexcept;
  };
  ```
- **Contract:** the loop is Profundum's (`processor.cpp:460-507`) generalised.

  *At the top of a call* the two requests are taken (an atomic exchange each); the state-load request is read
  again before every curve delivery (2.3). A plugin's thread hand-offs (a pending state, a pending copy, a
  latch release) stay in its `process()` before `run()`.

  *At the start `p` of each slice*, in this order:
  1. if a Discrete or Trigger point is due at `p`: every pending curve value, as it stood one sample before `p`
     (2.3);
  2. Discrete and Trigger points with offset `<= p`, in queue order;
  3. at a cell tick: the Continuous curve values at `p`, then `onCell(p)`; at a controller tick: the Controller
     values, then `onControlTick(p)`;
  4. `onParamsDelivered(p)` if 1 to 3 delivered anything, and once at the first slice of a call that took a
     request; on the first slice after `reset()`, `snapToParameters()` if the handler has it;
  5. events with offset `<= p`, in list order;
  6. Pedal points with offset `<= p` (after the notes, as Profundum and Vorago do today);
  7. `onCut(p)` if the plugin's own cut source is due;
  8. the slice ends at the nearest of: the next event that cuts, the next step point, the next tick of a clock
     that has a pending curve value or a handler that wants the tick, the next absolute multiple of `maxSlice`,
     `nextCut`, the end of the call. `render(p, n, transport.at(p, n))`. Clocks the slicer advances move by `n`.

  *Events that do not cut.* The handler's `cutsRender` answers false for controller data (Ruinae: poly
  pressure and note expression; the R-006 rule, `processor_midi.cpp:144-172`). Such an event is handed to
  `onEvent` at the first slice start at or after its offset, or after the last slice of the call. The handler
  only stores it (the latest value per note and type) and applies what it stored in `onControlTick`; while it
  holds something to apply, `wantsControlTick()` is true and the next controller tick is a cut. Controller data
  therefore costs at most one extra cut per controller tick, whatever its density, none at all when the plugin
  ignores the event type, and the tick where a value takes effect is a function of absolute time. Nothing is
  flushed at a block end (BR-034).

  *A call with no samples*, or with no usable output when the plugin needs one, runs steps 1, 2, 4, 5 and 6
  for every point and event, renders nothing, advances no clock and leaves the curve values of that call
  pending.

  *What a cut is.* Every cut position is a function of absolute time; the end of a host block is a cut only
  because rendering must stop there, and no step of the list above is triggered by it. A push never happens at
  a bare block start: it happens where a value was delivered, or once after a request from another thread
  (a state load, a controller message), which has no position in sample time.

  *The cap.* `maxSlice` is a `constexpr` of the plugin and a multiple of 512, never a value from
  `ProcessSetup`: the same cuts whatever maximum the host declared, and none in the 512 reference render. No
  slice is longer than it, so buffers prepared to that constant hold whatever the host passes. A buffer that
  holds a whole host block does not survive adoption.

  *`snapToParameters` is opt-in.* A handler without it gets no snap. It carries (i) a snap the plugin already
  does on its first audio block (Disrumpo's `firstAudioBlock`, `processor.cpp:341, 635-638`; Profundum's armed
  gain snap, `processor.cpp:398-401`), which keeps today's render, and (ii) the snap of a smoother this plan
  adds (ruling R3), which keeps a static preset's render. A new snap of a smoother that glides from its
  construction value in a fresh instance today is ruling R20 and is not adopted before it is answered.

  *Migration only.* `AutomationPolicy::BlockStart` values are delivered before the first slice.
  `onCallStart(total, ctx)` then runs in every call, with or without samples, after that delivery and before
  any event: it holds the work a plugin does once per call between its parameter read and its first event
  (section 4, step 1). `eventsAtCallStart` hands every event over before the first slice. All three are deleted
  in phase 5.
- **Cost:** with no automation and no events, one slice per host block, as today. Each extra slice is one render call.
- **Unit tests:** `plugins/shared/tests/test_block_slicer.cpp` with a recording handler: one absolute script cut ten
  ways gives the same list of (absolute position, action) and render spans that tile the same samples; the order
  at equal offsets; the cap cuts at the same absolute samples for declared maxima of 512 and 8192; 2000
  expression events in one block add no render call when the handler ignores them and at most one per
  controller tick when it stores them; a value pending before a step is delivered before it; one activation
  snap, and none without the handler member; zero-length calls; clocks advance by exactly the samples rendered;
  `requestStateLoaded` drops a pending value and pushes once; `requestParamPush` pushes once and keeps it;
  `onCallStart` runs after the BlockStart delivery and before the events of offset 0, also with no samples;
  `renderAtItems`; `flushPending` and `readPending`.
- **Resolves:** event-offset-ignored, param-block-quantised, control-rate-tied-to-block, zero-length-block,
  fixed-buffer-capacity, duplication. BR-008, BR-034, BR-058, BR-073, BR-135, BR-195, and the slicing half of
  BR-055, BR-080, BR-089, BR-101, BR-126, BR-211.
- **Adopters:** iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum.
- **Replaces:** the hand-written loops: `profundum processor.cpp:460-507`; `vorago processor.cpp:439-466` (its cap is
  `cursor + kMaxBlockSamples`, measured from the block start, :454); `seraphis processor.cpp:1575-1662`;
  `membrum processor.cpp:568-594`; `ruinae processor_midi.cpp:135-197, 232-267`. It supplies the loop missing in
  `innexus processor.cpp:1318`, `gradus processor.cpp:181-221, 396-447`, `iterum processor.cpp:164-315` and
  `disrumpo processor.cpp:674-791` (`chunkStart = 0` per call). The zero-length early returns of
  `profundum processor.cpp:353-368`, `vorago :334-349` and `seraphis :1237-1253` go with them. The per-plugin
  "a state was loaded" flags that only force a re-push (`vorago processor.cpp:378`) become `requestStateLoaded`.

### 2.5 HostTransport

- **Location:** `plugins/shared/src/processor/host_transport.h`.
- **Status:** new.
- **API:**
  ```cpp
  class HostTransport {
  public:
      void begin(const Steinberg::Vst::ProcessContext*, double sampleRate, std::size_t numSamples) noexcept;
      [[nodiscard]] Krate::DSP::BlockContext at(std::size_t offset, std::size_t length) const noexcept;
      [[nodiscard]] bool looped() const noexcept;   // ppq below the previous call's end
      void reset() noexcept;                         // the last valid tempo back to 120
  };
  ```
- **Contract:** one validity rule. Tempo counts only when `kTempoValid` is set and the value is finite and above
  0; otherwise the last valid tempo, 120 before any. The time signature counts only when `kTimeSigValid` is set
  and both parts are positive. `projectTimeMusic` and `transportPositionSamples` are valid only when
  `kProjectTimeMusicValid` is set and the transport plays, so a stopped transport gives no bar line.
  `at(offset, n)` advances the position by `offset` samples and the ppq by `offset / fs x bpm / 60`. One tempo
  per host block is the host's input; the adapter does not interpolate it (ruling R15).
- **Unit tests:** `plugins/shared/tests/test_host_transport.cpp`: each flag missing; tempo 0, negative and
  non-finite (volatile bit pattern); stopped with a stationary ppq; `at()` equals Ruinae's rule
  (`processor_midi.cpp:182-187`); loop detection.
- **Resolves:** tempo-per-block, host-contract, duplication. BR-110, BR-139, BR-141, BR-142.
- **Adopters:** iterum, disrumpo, ruinae, innexus, gradus, seraphis, profundum.
- **Replaces:** `iterum processor.cpp:216-242`; `disrumpo processor.cpp:387-397` (no `kTempoValid` check) and
  `:500-508`; `ruinae processor.cpp:311-348` and `processor_midi.cpp:180-188, 245-253`;
  `innexus processor.cpp:382-386`; `gradus processor.cpp:230-307`; `seraphis processor.cpp:3479-3527`;
  `profundum processor.cpp:392-396`.

### 2.6 Process bus view and tail helper

- **Location:** `plugins/shared/src/processor/process_bus.h`.
- **Status:** new.
- **API:**
  ```cpp
  struct StereoOut { float* left = nullptr; float* right = nullptr; bool valid = false; };
  [[nodiscard]] StereoOut resolveMainOut(Steinberg::Vst::ProcessData&) noexcept;
  [[nodiscard]] const float* resolveInputOrSilence(const Steinberg::Vst::ProcessData&, int bus, int channel,
                                                   const float* silence) noexcept;
  void writeSilenceFlags(Steinberg::Vst::AudioBusBuffers&, const float* left, const float* right, std::size_t n) noexcept;
  [[nodiscard]] Steinberg::uint32 tailSamplesFromSeconds(double seconds, double sampleRate, bool infinite) noexcept;
  ```
- **Contract:** the guard order Profundum, Vorago and Seraphis copy by hand (`profundum processor.cpp:353-375`):
  outputs present, `channelBuffers32` present, at least two channels, both pointers non-null. A missing or
  inactive input resolves to a zeroed scratch prepared in `setupProcessing` (one `maxSlice` long), so tails keep
  running. The tail is `ceil(seconds x fs)`, exact under fast-math (Profundum's `ceilMsToSamples`, :58-67, moves
  here), or `kInfiniteTail`.
- **Unit tests:** `plugins/shared/tests/test_process_bus.cpp`: each guard; silent input; flags; tail at six rates.
- **Resolves:** host-contract, latency-tail-reporting, fixed-buffer-capacity, duplication. BR-134, BR-136, BR-137.
- **Adopters:** iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum.
- **Replaces:** `seraphis processor.cpp:1237-1259`; `vorago processor.cpp:334-356`; `profundum processor.cpp:58-67,
  353-375`; the unguarded writes in `gradus processor.cpp:396-405` and `membrum processor.cpp:505-517, 549, 691-734`;
  the early returns with no silence flags in `iterum processor.cpp:197-213` and `disrumpo processor.cpp:324-340`;
  the tail arithmetic in `ruinae processor.cpp:743-775` and `vorago processor.cpp:640-662`. Seraphis, Innexus and
  Gradus gain a `getTailSamples`.

### 2.7 Shared arp trigger rule

- **Location:** `plugins/shared/src/parameters/arp_params_common.h`.
- **Status:** extend-existing.
- **API:**
  ```cpp
  [[nodiscard]] Krate::Plugins::AutomationPolicy arpAutomationPolicy(Steinberg::Vst::ParamID) noexcept;
  // Dice and every trigger-type arp ID: Trigger; lane steps, modes, toggles: Discrete; rate, gate, swing, spice: Continuous.
  ```
- **Contract:** both plugins' `policyOf` call it for the shared arp IDs. A Trigger ID reaches
  `handleArpParamChangeShared` (:164-167) once per point, in order, so "any point at or above 0.5 fires" holds in
  both plugins.
- **Unit tests:** `tests/test_helpers/arp_shared_handle_golden.h` gains the pulse `{1.0 @ 10, 0.0 @ 20}` in one
  block; both plugins' golden tests run it.
- **Resolves:** param-block-quantised, duplication. BR-127.
- **Adopters:** gradus, ruinae.
- **Replaces:** `plugins/ruinae/src/processor/processor_params.cpp:151-162` (Ruinae's private Dice scan).

### 2.8 ControlClock

- **Location:** `dsp/include/krate/dsp/core/control_clock.h` (Layer 0).
- **Status:** new.
- **API:**
  ```cpp
  class ControlClock {
  public:
      [[nodiscard]] static constexpr std::size_t fixedSamples(std::size_t n) noexcept;
      [[nodiscard]] static std::size_t referenceTime(std::size_t samplesAtRef, double fs,
                                                     double refFs = kVoicingReferenceRateHz) noexcept;
      void prepare(std::size_t intervalSamples) noexcept;            // phase 0, position 0
      void reset() noexcept;
      [[nodiscard]] std::size_t interval() const noexcept;
      [[nodiscard]] std::size_t phase() const noexcept;
      [[nodiscard]] bool atTick() const noexcept;
      [[nodiscard]] std::size_t samplesToNextTick() const noexcept;  // 0 at a tick
      [[nodiscard]] std::int64_t position() const noexcept;
      [[nodiscard]] double secondsPerTick(double fs) const noexcept;
      void advance(std::size_t n) noexcept;
      template <class F> void forEachPiece(std::size_t n, F&& f) noexcept;   // f(offsetInCall, length, startsOnTick); advances
  };
  ```
- **Contract:** the phase is a member and survives every call; only `prepare()` and `reset()` rewind it. A
  consumer does control-rate work only in a piece that starts on a tick and advances time-based state by whole
  intervals. Nothing depends on the length of a call. `referenceTime` is `llround(n x fs / refFs)`, exactly `n`
  at the reference rate by a branch, never 0 (64 gives 64, 70, 128, 139, 256, 279 at the six rates; 512 gives
  512, 557, 1024, 1115, 2048, 2229). Per-tick increments (slew ceilings, random-walk steps, attractor `dt`) are
  derived from `secondsPerTick`, never fixed per tick. A per-call loop that becomes a clock takes the interval
  that reproduces the cadence its consumers have at 44.1 kHz / 512 today: PitchShiftProcessor keeps its 64,
  the plate reverb its 16, CharacterProcessor's tape grid `referenceTime(512)`; HarmonizerEngine takes the
  length of the calls Ruinae's effects chain makes at 512, measured in its task.
- **Rate policy in this plan (ruling R2):** the engine grids stay fixed in samples (Ruinae 64, Seraphis 64,
  Vorago 64, Profundum 32) with their scratch and `static_assert`s. Clocks that processors and effects own are
  defined in time: the reference cell, CharacterProcessor's tape grid (`referenceTime(512)`), Membrum's voice grid
  (`referenceTime(32, fs, 48000)`, today's values).
- **Cost:** one add and one compare per piece.
- **Unit tests:** `dsp/tests/unit/core/control_clock_test.cpp`: `forEachPiece` over ten partitions visits the same
  tick positions; the `referenceTime` table; exactness at the reference; `advance(0)`; `reset`.
- **Resolves:** chunk-phase-resets, control-rate-tied-to-block, param-smoothing-per-block,
  control-rate-tied-to-rate, reconfigure-stale, duplication. BR-005, BR-006, BR-033, BR-035, BR-036, BR-122,
  BR-123, BR-131, BR-145, BR-155, BR-156, BR-176; BR-049 only if ruling R2 scales Ruinae's cell.
- **Adopters:** ruinae, seraphis, vorago, profundum, membrum, iterum, disrumpo, innexus, gradus.
- **Replaces:** the engine counters `plugins/ruinae/src/engine/ruinae_engine.h:844-891` (`modGridPhase_`),
  `seraphis_engine.h:604` and `vorago_engine.h:1400` (`sampleCounter_ % kControlChunkSamples`),
  `profundum_engine.h:443-451` (`gridPhase_`), `plugins/membrum/src/dsp/drum_voice.h:334-338, 459-462`; Seraphis's
  second counter `controlPhase_` (`processor.cpp:844, 1627, 1660`), which leaves the engine's after
  `setActive(false)` and is deleted (the processor reads the engine's clock); the per-call sub-block loops in
  `pitch_shift_processor.h:1264-1315` (64), `reverb.h:534-599` (16), `character_processor.h:545-592`,
  `multimode_filter.h:176-199` and `harmonizer_engine.h:310-342, 452-459`. Ruinae's voice takes the cell phase
  for its block-rate modulations (`ruinae_voice.h:414-640`).

### 2.9 Reference cell

- **Location:** a `ControlClock` prepared with `ControlClock::referenceTime(512, fs)`, owned by each processor
  and handed to its `HostBlockSlicer` as `SliceClocks::cell` (in Disrumpo it is the mod engine's `cellClock()`,
  2.14); MultiTapDelay holds one of its own.
- **Status:** new (a rule and a clock setting, no new type).
- **API:**
  ```cpp
  cell_.prepare(Krate::DSP::ControlClock::referenceTime(512, sampleRate));   // setupProcessing
  // handler: void onCell(std::size_t offset);   // the work that ran once per process() call
  ```
- **Contract:** work that runs once per `process()` call today runs once per cell tick. At 44.1 kHz a 512-sample
  host block is one cell. Free-running work is advanced through the cell at its start, as it was through the
  block, and stays sample-identical at 44.1 kHz / 512. Work that read the input of its own block reacts one cell
  later (point 1 in section 1). `onCell` never reads the cell's audio input: at a tick only the samples before
  it exist, whatever the host block is. Work that needs input takes it slice by slice in `render()` (Disrumpo's
  mod input through `processCells`, Innexus's sidechain). A value is held for the cell, not interpolated. A
  hand-off that happened at the end of a slice (Seraphis's bloom events) happens at cell ticks and at event
  cuts, never at a bare block end.
- **Cost:** the same work per second as a 512-sample host block at 44.1 kHz, at every block size and rate.
- **Unit tests:** with each adopter: `ModulationEngine::processCells` (2.14), MultiTapDelay under
  `checkPartitionInvariant`, and each plugin's probe rows.
- **Resolves:** control-rate-tied-to-block, param-smoothing-per-block, param-block-quantised, rng-tied-to-block.
  BR-007, BR-014, BR-017, BR-019, BR-050, BR-051, BR-052, BR-054, BR-091, BR-092, BR-212, BR-216, and the
  once-per-call pushes of BR-089, BR-101, BR-211.
- **Adopters:** iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum.
- **Replaces:** `disrumpo processor.cpp:386-398, 429-619` (mod engine once per host block; block-end offsets, sweep
  intensity and morph link pushed per block) and the chunk phase at `:674-791`;
  `innexus processor.cpp:491-502, 993-1153` (frame load, `advanceSamples(numSamples)`, the spectral decay keyed to
  `maxSamplesPerBlock` at :355) and `:472-483, 1964-1998` (feedback = the previous block);
  `multi_tap_delay.h:683-686, 1135-1163`; `seraphis processor.cpp:1352-1380` (effects composition and bypass machine
  once per call) and `:2329-2340, 2448-2470` (bloom at slice end); `vorago processor.cpp:378-389` and
  `profundum processor.cpp:389-397` (pushes once per call).

### 2.10 rate_reference.h

- **Location:** `dsp/include/krate/dsp/core/rate_reference.h` (Layer 0); adopted in the same task by
  `dsp/include/krate/dsp/processors/noise_generator.h` and `dsp/include/krate/dsp/primitives/pink_noise_filter.h`.
- **Status:** new header. Two of its laws are shipped code that moves here, not second copies:
  `whiteNoiseDensityGain` is NoiseGenerator's `densityCompensation_ = sqrt(fs / 44100)`
  (`noise_generator.h:141`, reference constant at :709), and `onePolePoleAtRate` is PinkNoiseFilter's pole mapping
  with its separate sign (`pink_noise_filter.h:110-121`). Both headers call the helper and lose their local
  expression. The names avoid the three existing `kReferenceSampleRate` constants (`reverb.h:66` 29761,
  `fdn_reverb.h:85` 48000, `aether_reverb.h:1517` 48000), which are delay-table references and stay.
- **API:**
  ```cpp
  inline constexpr double kVoicingReferenceRateHz = 44100.0;
  inline constexpr double kVoicingReferenceNyquistHz = 22050.0;
  [[nodiscard]] std::size_t rateScaledPow2(std::size_t sizeAt44k1, double fs) noexcept;         // x 2^round(log2(fs / 44100)): 1x at 44.1 / 48, 2x at 88.2 / 96, 4x at 176.4 / 192
  [[nodiscard]] std::int64_t referenceScaledSamples(double samplesAt44k1, double fs) noexcept;   // llround(n x fs / 44100)
  [[nodiscard]] double onePolePoleAtRate(double poleAt44k1, double fs) noexcept;                 // sign(p) x |p|^(44100 / fs): the same time constant
  [[nodiscard]] double onePoleCoeffAtRate(double coeffAt44k1, double fs) noexcept;               // 1 - onePolePoleAtRate(1 - a, fs)
  [[nodiscard]] double whiteNoiseDensityGain(double fs, double refFs = kVoicingReferenceRateHz) noexcept;   // sqrt(fs / refFs): the same level per Hz
  [[nodiscard]] double hzAtReferenceNyquist(double fractionOfNyquist) noexcept;                  // fraction x 22050 Hz
  [[nodiscard]] double jotDampingCoeff(double t60Dc, double t60AtRefNyquist, double loopSeconds, double fs) noexcept;
  ```
- **Contract:** each function returns its 44.1 kHz value at 44.1 kHz through a branch, not through arithmetic
  that happens to cancel (the fast-math rule). No state, no infinity or NaN constant. Domains, each enforced by
  a clamp before the `pow`, `sqrt` or `log` (a negative base is NaN under fast-math):
  - `onePolePoleAtRate`: a pole in `[-1, 1]`. The magnitude is clamped to `[0, 1]` and raised to the power; the
    sign is restored afterwards and is never fed to `pow` (PinkNoiseFilter's stage 5 has a negative pole).
  - `onePoleCoeffAtRate`: a coefficient `a` in `(0, 1]`, the form `y += a (x - y)`; `a <= 0` returns 0 and
    `a >= 1` returns 1.
  - `whiteNoiseDensityGain`, `rateScaledPow2`, `referenceScaledSamples`: `fs` and `refFs` floored at 1 Hz.
  - `jotDampingCoeff`: both decay times and the loop time floored above 0; the result clamped to `[0, 1)`.

  `whiteNoiseDensityGain` raises the full-band peak by the same factor, so a consumer with a ceiling re-checks
  its cap. At rates other than 44.1 kHz NoiseGenerator's gain moves by at most one float ulp (the helper
  computes in double); PinkNoiseFilter's poles do not move (the same expression).
- **Unit tests:** `dsp/tests/unit/core/rate_reference_test.cpp`: identity at 44.1 kHz; the power-of-two table at six
  rates; the coefficient mapping against its time constant; `onePolePoleAtRate` equals PinkNoiseFilter's six
  stages at six rates, the negative one included; out-of-domain arguments return finite values;
  `jotDampingCoeff` equals `fdn_reverb.h`'s formula at 44.1 kHz. NoiseGenerator's and PinkNoiseFilter's own tests
  pass unchanged.
- **Resolves:** rate-constant-hardcoded, time-in-samples, nyquist-edge, control-rate-tied-to-rate. It carries the
  laws of 2.14 and 2.16 to 2.18; no finding closes on this header alone.
- **Adopters:** iterum, disrumpo, ruinae, innexus, membrum, seraphis, vorago, profundum (NoiseGenerator and
  PinkNoiseFilter first).
- **Replaces:** `noise_generator.h:141` (the local density law); `pink_noise_filter.h:110-121` (the local pole
  mapping); the literal 44100 and Nyquist-relative anchors the findings list one by one; and the existing
  instance `pattern_freeze_mode.h:163` (`spliceStep_ = llround(sr / 44100.0)`).

### 2.11 Musical boundary helpers and MusicalStepClock

- **Location:** `dsp/include/krate/dsp/core/transport_sync.h` and `block_context.h`; new
  `dsp/include/krate/dsp/core/musical_step_clock.h` (Layer 0).
- **Status:** extend-existing (one new class, `MusicalStepClock`).
- **API:**
  ```cpp
  // transport_sync.h, beside ppqToSamples (:86)
  [[nodiscard]] std::int64_t samplesToNextBoundary(double ppq, double quartersPerUnit, double tempoBpm, double fs) noexcept;
  // block_context.h, beside the truncating samplesPerBar() (:140)
  [[nodiscard]] double samplesPerBarExact() const noexcept;
  // musical_step_clock.h
  class MusicalStepClock {
  public:
      void prepare(double fs) noexcept;
      void reset() noexcept;
      void setStepSamples(double exactSamples) noexcept;                               // fractional
      void syncToPpq(double ppq, double quartersPerStep, double tempoBpm) noexcept;    // moves only on a jump or a drift above 2 samples
      [[nodiscard]] std::size_t samplesToNextStep() const noexcept;
      void advance(std::size_t n) noexcept;
      [[nodiscard]] std::uint64_t stepIndex() const noexcept;
  };
  ```
- **Contract:** position and step length are doubles; a step edge is `llround` of the exact boundary, the same
  sample whatever the calls were. A sync of a locked clock is a no-op and never snaps a smoother. A bar is
  `numerator x 4 / denominator` quarters. `llround` everywhere, never truncation
  (`tools/lint-musical-time-truncation.js`).
- **Unit tests:** `dsp/tests/unit/core/`: boundaries at 128 and 140 BPM at six rates equal `llround` of the exact
  value; ten partitions give the same step edges; a sync of a locked clock changes nothing; a jump; a swing pair.
- **Resolves:** tempo-per-block, time-in-samples. BR-038, BR-075, BR-077, BR-138, BR-140, BR-158, BR-172, BR-173.
- **Adopters:** gradus, ruinae, iterum.
- **Replaces:** `block_context.h:134-149` as the source of bar lines; `arpeggiator_core.h:1069-1119, 1168-1176,
  1203-1277` (the per-call integer re-anchor, the swing pair, the modulo bar detection);
  `trance_gate.h:354-377, 470-481`; `pattern_freeze_mode.h:616-627, 709-720`.

### 2.12 Smoother completion, PreciseLinearRamp, GridDeliveredValue

**Amended (user ruling at T5.27 run 4, 2026-12-07).** OnePoleSmoother does not use the ulp / (1 - coeff) completion term: it made completion rate-dependent (a 2000 ms morph ended 163 ms early at 176.4 kHz). It keeps its value and coefficient in double and completes at kCompletionThreshold at every rate (fix-plan row "T5.27 (run 4)").

- **Location:** `dsp/include/krate/dsp/primitives/smoother.h` (`OnePoleSmoother`; `PreciseLinearRamp` beside
  `LinearRamp`); `dsp/include/krate/dsp/processors/mono_handler.h`;
  `dsp/include/krate/dsp/processors/self_oscillating_filter.h`; new
  `dsp/include/krate/dsp/primitives/grid_delivered_value.h` (Layer 1).
- **Status:** extend-existing. `PreciseLinearRamp` is a new name for existing code: MonoHandler's double,
  sample-counted glide (`gpStart_`, `gpTarget_`, `gpRate_`, `gpN_`, `gpActive_` with
  `currentPreciseSemitones`, `processPreciseGlide`, `preciseRetarget`, `preciseRetime`;
  `mono_handler.h:541-616, 727-734`) moves into `smoother.h`, and MonoHandler holds one in the same task. There
  is never a second copy of that machinery.
- **API:**
  ```cpp
  // OnePoleSmoother: no signature change. process() and advanceSamples(n) snap to the target when a step makes no
  // progress or |target - current| <= max(kCompletionThreshold, ulp(target) / (1 - coeff)).
  class PreciseLinearRamp {        // double state, counted in samples: start + rate x n, clamped at the target
  public:
      void snapTo(double value) noexcept;
      void retarget(double target) noexcept;                    // from current(); the count restarts
      void setRatePerSample(double unitsPerSample) noexcept;    // a fixed slope (MonoHandler ConstantRate)
      void setDurationSamples(double samples) noexcept;         // slope = |target - start| / samples for each glide (ConstantTime)
      [[nodiscard]] double current() const noexcept;
      [[nodiscard]] double start() const noexcept;
      [[nodiscard]] double target() const noexcept;
      [[nodiscard]] std::uint64_t elapsed() const noexcept;
      [[nodiscard]] bool isActive() const noexcept;
      void advance() noexcept;                                  // one sample
      void advanceSamples(std::size_t n) noexcept;
  };
  class GridDeliveredValue {       // a one-pole read on an absolute grid: the value in cell k depends only on k
  public:
      void configure(float smoothTimeMs, float sampleRate, std::size_t cellSamples) noexcept;
      void setTarget(float target) noexcept;
      void onTick() noexcept;                                           // advances one whole cell
      [[nodiscard]] float cellStart() const noexcept;
      [[nodiscard]] float cellEnd() const noexcept;
      [[nodiscard]] float at(std::size_t phaseInCell) const noexcept;   // linear inside the cell
      void snapTo(float value) noexcept;
  };
  ```
- **Contract:** `advanceSamples(n)` equals `n` calls of `process()` within a tested tolerance, and a smoother
  completes at every rate. `PreciseLinearRamp` reaches its target after exactly `llround(T x fs)` samples in
  duration mode. MonoHandler runs all three glide modes on it: ConstantRate with a fixed slope, Quantized on its
  start, target and elapsed count, and ConstantTime in duration mode; the float `portamentoRamp_`
  (`mono_handler.h:719`) and the ConstantTime branches at :305-311 and :496-507 go. SelfOscillatingFilter's
  glide holds one, still linear in Hz, so only its length changes. A gain-like parameter with no smoother gets
  an existing `OnePoleSmoother`, configured in ms from the rate in `setupProcessing`, stepped per sample and
  snapped on the first slice and on state load (times: ruling R3).
- **Cost:** per sample, one multiply-add; the double ramp only while a glide runs.
- **Unit tests:** `dsp/tests/unit/primitives/smoother_test.cpp`: `advanceSamples(N)` against `N x process()`;
  completion at 44.1 to 192 kHz for 1 to 5000 ms; `PreciseLinearRamp` length at six rates for a 1-semitone,
  5-second glide; `GridDeliveredValue` under `checkPartitionInvariant`. MonoHandler's existing ConstantRate and
  Quantized cases (`dsp_processors_tests`, `dsp_ieee_tests`) pass unchanged: they prove the move changed nothing.
- **Resolves:** param-smoothing-per-block, param-block-quantised, other. BR-032, BR-090, BR-186, BR-197, BR-247,
  BR-248, BR-250, and the smoother half of BR-002, BR-018, BR-056.
- **Adopters:** ruinae, profundum, seraphis, innexus, iterum, gradus, disrumpo, vorago, membrum.
- **Replaces:** `mono_handler.h:305-311, 496-507, 541-616, 719` (the float ConstantTime ramp and the private
  double glide, now the shared one); `self_oscillating_filter.h:415-420`;
  `seraphis processor.cpp:1625-1640, 3895-3908` (`advanceParamSmoothers(n)` per slice);
  `innexus processor.cpp:993-1005, 1038-1042`; the unsmoothed gains at `iterum processor.cpp:309-312`,
  `ruinae_engine.h:731-734, 2185-2195`, `innexus processor.cpp:855, 1911-1913`, `gradus processor.cpp:408-442`.

### 2.13 Envelope, biquad and accumulator precision

- **Location:** `dsp/include/krate/dsp/primitives/envelope_utils.h` (with `adsr_envelope.h`,
  `processors/multi_stage_envelope.h`); new `dsp/include/krate/dsp/primitives/biquad_section_d.h`;
  `primitives/lowpass_biquad_d.h`; `processors/crossover_filter.h`; `processors/orbit_modulator.h`;
  `systems/mass_dynamics.h`.
- **Status:** extend-existing. A double-precision second-order section already exists:
  `detail::BiquadSectionD` (double coefficients and TDF2 state) with `allpassSectionD`
  (`crossover_filter.h:66-110`). It is promoted to a primitive; nothing is added to a class named Lowpass.
- **API:**
  ```cpp
  // primitives/biquad_section_d.h: the struct moves unchanged out of crossover_filter.h, which includes it and
  // keeps its detail:: spelling through a using-declaration. One definition.
  struct BiquadSectionD;                                                                     // b0..a2, z1, z2, setCoefficients, process, reset
  [[nodiscard]] BiquadSectionD lowpassSectionD(double hz, double q, double fs) noexcept;     // the design LowpassBiquadD::configure computes today
  [[nodiscard]] BiquadSectionD highpassSectionD(double hz, double q, double fs) noexcept;    // the RBJ high-pass
  [[nodiscard]] BiquadSectionD allpassSectionD(double hz, double q, double fs) noexcept;     // moved with the struct
  // LowpassBiquadD keeps its float interface and becomes one BiquadSectionD set by lowpassSectionD.
  // MassDynamics' sidechain high-pass pair is two BiquadSectionD set by highpassSectionD.
  // calcEnvCoefficients returns double coefficient and base; one-pole stage state and stage phase are double;
  // process() still returns float. OrbitModulator: radius_ is double. MassDynamics::prepare picks its sidechain
  // factor from the base rate (4x up to 48 kHz, 2x up to 96 kHz, 1x above): 176.4 to 192 kHz at every rate.
  ```
- **Contract:** long stages and very low corners keep their time and response at 176.4 and 192 kHz. One
  section type serves the crossovers, LowpassBiquadD (HarmonicFold, ProfundumCore) and MassDynamics. At
  44.1 kHz the output moves only in the last bits, except glides and long envelopes that were already off
  their displayed time (ruling R10).
- **Unit tests:** a 120-second envelope stage at 176.4 and 192 kHz ends within 2 %; a 20 Hz high-pass at 768 kHz
  within 0.3 dB of the analytic response; `LowpassBiquadD` output within the render-fingerprint tolerance of
  today's; the crossover tests unchanged; OrbitModulator decay time equal at six rates within 2 %.
- **Resolves:** other. BR-119, BR-241, BR-249, BR-251.
- **Extended rule (2026-12-07, phase-5 regroup, root-cause map C3):** the same drift showed in a smoother's
  completion (T5.27), a lazily wrapped float phase (T5.38: wrap only above 1000 cycles, so above 4096 rad each
  step rounds to whole ulps), a float RBJ allpass limit cycle (T5.44) and float envelope coefficients (T5.25).
  Rule for dsp/: a phase accumulator wraps every cycle; a one-pole or section whose pole is within 1e-3 of 1
  at 192 kHz, or an RBJ section with fc/fs < 1e-3, runs in double (BiquadSectionD); a coefficient from
  exp / log of a small argument is computed in double. T5.61 sweeps dsp/ for every remaining site.
- **Adopters:** vorago, ruinae, innexus, profundum, seraphis, membrum, disrumpo (through the crossovers).
- **Replaces:** `envelope_utils.h:91-108` (float coefficients); the workaround in `vorago_voice.h:2089-2103`;
  `crossover_filter.h:66-110` (the private section, now the primitive); `lowpass_biquad_d.h:35-78` (its own
  coefficients and state); `mass_dynamics.h:548-556, 660-674` (float RBJ high-pass at 4 x fs);
  `orbit_modulator.h:302-305`.

### 2.14 ModulationEngine cell driver and block-equivalent sources

- **Location:** `dsp/include/krate/dsp/systems/modulation_engine.h`;
  `dsp/include/krate/dsp/processors/{random_source,sample_hold_source,pitch_follower_source,chaos_mod_source,rungler}.h`;
  `dsp/include/krate/dsp/primitives/{pitch_detector,pitch_tracker}.h`;
  `dsp/include/krate/dsp/systems/harmonizer_engine.h` (the PitchTracker window at :142).
- **Status:** extend-existing.
- **API:**
  ```cpp
  void prepareCells(std::size_t cellSamples) noexcept;   // Ruinae: 64; Disrumpo: ControlClock::referenceTime(512, fs). Sizes the analysis ring (prepare only)
  [[nodiscard]] ControlClock& cellClock() noexcept;      // an owner's slicer takes it as SliceClocks::cell with slicerAdvances = false
  template <class OnCell>
  void processCells(const BlockContext& ctxAtStart, const float* analysisL, const float* analysisR,
                    std::size_t n, OnCell&& onCell) noexcept;
  [[nodiscard]] std::size_t samplesToNextCell() const noexcept;
  // process(ctx, l, r, n) loops in pieces of at most monoBuffer_.size(): no truncation at 4096.
  ```
- **Contract:** the owner calls `processCells` from its render path for every slice, with that slice's `n`
  samples of analysis signal, before it renders the slice's audio. The engine never needs a whole cell of
  input up front. Where a cell starts inside the call (at its first sample when the owner's slicer cuts at
  cell ticks), it advances the free-running sources through the whole cell, feeds the audio-driven sources the
  analysis signal of the previous cell from its ring (Ruinae's rule, `ruinae_engine.h:827-833, 869-873`),
  evaluates the routings once and calls `onCell(offsetInCall)`: the owner's per-cell pushes run there, before
  the slice's audio. Then the `n` samples go into the ring for the next cell. A host block of 64 with a
  512-sample cell is eight calls of 64 samples and one `onCell`. The offsets hold for the cell; amount
  smoothers advance by whole cells; nothing depends on `n`. Random, S&H and Pitch Follower keep their block
  path (the trigger at the start of the call) and are only ever called with whole cells. Rate terms:
  ChaosModSource scales `dt` and its coupling by `44100 / fs` with Euler sub-steps and iterates Henon on a time
  accumulator; the Rungler's CV cutoff is anchored to 22050 Hz; PitchDetector's default window is the next
  power of two at or above `256 x fs / 44100` with the lag capped, so it tracks 173 to 1000 Hz at every rate.
- **Cost:** Disrumpo at 44.1 kHz / 512: one evaluation per 512 samples, as today; fewer than today at small host blocks.
- **Unit tests:** `dsp_systems_tests`: `processCells` under ten partitions gives the same offsets at the same
  absolute samples, with the analysis signal handed over slice by slice; `process(8192)` equals two
  `process(4096)` calls; chaos zero-crossing rate at six rates within 2 %; a 200 Hz sine is tracked at 44.1, 96
  and 192 kHz.
- **Resolves:** control-rate-tied-to-block, rng-tied-to-block, fixed-buffer-capacity, control-rate-tied-to-rate,
  time-in-samples, nyquist-edge, duplication. BR-014, BR-015, BR-016, BR-025, BR-026, BR-047, BR-118, BR-121,
  BR-143.
- **Adopters:** disrumpo, ruinae.
- **Replaces:** `ruinae_engine.h:844-877, 2100-2124` (the private cell loop and analysis delay);
  `disrumpo processor.cpp:386-398`; `modulation_engine.h:222-289` (`safeSamples` truncation) and `:796-861`;
  `chaos_mod_source.h:243-257`; `rungler.h:433-443`; `pitch_follower_source.h:53-56`; `pitch_detector.h:58-64, 91-103`.

### 2.15 ArpeggiatorCore and MidiNoteDelay

- **Location:** `dsp/include/krate/dsp/processors/arpeggiator_core.h` and `.cpp`, `midi_note_delay.h`;
  `dsp/include/krate/dsp/primitives/held_note_buffer.h`.
- **Status:** extend-existing.
- **API:**
  ```cpp
  std::size_t processBlock(const BlockContext& ctx, std::span<ArpEvent> out, std::size_t& consumedSamples) noexcept;
  // out full: returns with consumedSamples < ctx.blockSize; the caller calls again with a fresh span. Time is never discarded.
  void resetRetainingPanicNoteOff() noexcept;     // the retain-and-restore body of prepareRetainingPanicNoteOff (:275-290)
  void NoteSelector::reseed(std::uint32_t seed) noexcept;   // prepare() reseeds every PRNG to its construction seed
  ```
- **Contract:** the step clock is a `MusicalStepClock` (2.11). Host keys reach the core at slice starts, because
  the slice loop cuts at their offsets; emitted offsets are relative to the call and the caller adds the slice
  start. A strummed or humanized NoteOn that falls past the call end waits in a pending-NoteOn queue (capacity
  `kMaxPendingNoteOffs`, 64) and is emitted at its true sample; a negative humanize offset is clamped at the step
  (ruling R11). MidiNoteDelay processes input and due echoes in time order, frees an echo at its own note-off
  offset and sends an emergency note-off at the steal offset.
- **Unit tests:** `dsp_processors_tests`: the event stream at absolute positions is identical under ten
  partitions with ratchet x4, an 8-note chord, strum 100 ms and humanize; a block of 8192 with more than 128
  events loses none; `prepare` then run equals a fresh object (`checkResetEqualsFresh`); MidiNoteDelay under
  partitions.
- **Resolves:** event-offset-ignored, fixed-buffer-capacity, tempo-per-block, reconfigure-stale,
  control-rate-tied-to-block, other. BR-030, BR-070, BR-071, BR-072, BR-078, BR-128, BR-196, BR-199.
- **Adopters:** gradus, ruinae.
- **Replaces:** `arpeggiator_core.cpp:26-28, 156-157, 340-342` (the walk stops at the event cap) and `:1018-1025, 1122`;
  `arpeggiator_core.h:1583-1588` (`clampOffsetToBlock`); `midi_note_delay.h:155-177, 286-310, 388-431`;
  `ruinae processor_midi.cpp:205-267` (`queueArpKey`, `runArpSegments`); `gradus processor.cpp:181-218`.

### 2.16 Rate-scaled spectral stages

- **Location:** `dsp/include/krate/dsp/effects/{spectral_delay,aether_reverb,cavern_verb}.h`;
  `processors/{spectral_distortion,spectral_smear,pitch_shift_processor}.h`;
  `systems/{atmosphere_engine,harmonizer_engine,oscillator_adapters}.h`.
- **Status:** extend-existing.
- **API:**
  ```cpp
  // prepare(fs, ...): active FFT size = rateScaledPow2(configured size, fs); every buffer allocated there.
  // Caps raised: SpectralDelay kMaxFFTSize 16384, SpectralSmear kMaxFftSize 8192, the atmosphere blur and freeze
  // clamps, Disrumpo's kSpectralMaxFftSize / kMaxLatencySamples for 4x.
  void SpectralDistortion::setSampleRate(double sampleRate) noexcept;   // recomputes bins, no reallocation
  ```
- **Contract:** frame length, hop and bin width keep their 44.1 kHz values in ms and Hz to within the 48 / 44.1
  ratio. Sizes are unchanged at 44.1 and 48 kHz. Per-frame increments (SpectralDelay's drift and phase walk) are
  derived from `hop / fs`. Frequency maps laid over Nyquist (SpectralDelay's tilt, SpectralDistortion's tilt
  pivot) are computed in Hz through `hzAtReferenceNyquist`. Reported latency goes through 2.17. One change
  reaches a 44.1 kHz host: `SpectralDistortion::setSampleRate` re-rates Disrumpo's Spectral type when its band
  runs an oversampled lane (BR-027), which moves the presets that morph Spectral with an oversampled type
  (ruling R26).
- **Cost:** nothing at 44.1 and 48 kHz, where the CPU budgets are measured. At 88.2 to 192 kHz the per-sample FFT
  cost grows by about 1.1 to 1.2 and these stages hold 2 to 4 times the memory.
- **Unit tests:** per stage in its `dsp_<layer>_tests`: the band spectrum of a partial comb below 16 kHz at 44.1,
  96 and 192 kHz within 1.5 dB; first-echo time and drift rate within 2 %; latency equal in ms.
- **Resolves:** time-in-samples, rate-constant-hardcoded, control-rate-tied-to-rate, nyquist-edge,
  coeff-not-recomputed, latency-tail-reporting. BR-010, BR-012, BR-021, BR-027, BR-028, BR-042, BR-045, BR-046,
  BR-048, BR-097, BR-098, BR-099, BR-103, BR-165, BR-214, BR-215, BR-222.
- **Adopters:** iterum, ruinae, seraphis, vorago, disrumpo.
- **Replaces:** `spectral_delay.h:129, 196-202, 482-490, 653-659, 700-761, 1070-1081, 1126-1192`;
  `plugins/iterum/src/processor/processor.h:226` (the four engines stay, each rate-scaled);
  `ruinae_voice.h:151-156, 646-703, 1732-1734`; `spectral_smear.h:86-87, 201-206`; `aether_reverb.h:1765-1768, 2883-2885`;
  `atmosphere_engine.h:2616-2619`; `vorago_engine.h:122-143`; `pitch_shift_processor.h:841-842, 948-951`;
  `oscillator_adapters.h:457-507`; `spectral_distortion.h:145-160, 915-942`;
  `plugins/seraphis/src/processor/processor.h:171-172` (the send chunk and its FIFOs follow the scaled FFT).

### 2.17 ReferenceLatencyPad and limiter look-ahead in ms

- **Location:** new `dsp/include/krate/dsp/primitives/reference_latency_pad.h` (Layer 1, wraps the existing
  `DelayLine` of `primitives/delay_line.h`); `dsp/include/krate/dsp/processors/true_peak_limiter.h`.
- **Status:** new.
- **API:**
  ```cpp
  class ReferenceLatencyPad {
  public:
      void prepare(double fs, std::size_t stageLatencySamples, std::size_t latencyAt44k1Samples) noexcept;   // allocates here only
      void process(float* left, float* right, std::size_t n) noexcept;
      [[nodiscard]] std::size_t padSamples() const noexcept;           // referenceScaledSamples(latencyAt44k1, fs) - stage latency; 0 at 44.1 kHz
      [[nodiscard]] std::size_t totalLatencySamples() const noexcept;
      void reset() noexcept;
  };
  void TruePeakLimiter::setLookaheadMs(double ms) noexcept;   // beside setLookaheadSamples (:146); llround(ms x fs / 1000) in prepare(), at most 1024
  ```
- **Contract:** with a rate-scaled FFT the pad makes a stage's reported latency the same number of milliseconds
  at every rate. It adds nothing at 44.1 kHz. A look-ahead of 64 / 44.1 ms gives 64, 70, 128, 139, 256, 279 samples.
- **Unit tests:** `dsp_primitives_tests`: pad lengths at six rates for 1024, 2048 and 3072 samples;
  `checkPartitionInvariant`; the look-ahead table.
- **Resolves:** latency-tail-reporting, time-in-samples. BR-114, and the latency half of BR-048, BR-098, BR-214,
  BR-215, BR-222.
- **Adopters:** seraphis, vorago, iterum, ruinae, profundum, membrum, disrumpo.
- **Replaces:** `seraphis processor.cpp:1693-1698` (1024 samples at every rate); `vorago processor.cpp:585-593` (3072
  samples); `profundum_engine.h:110` (`kLimiterLookaheadSamples`, after ruling R9);
  `membrum processor.cpp:1611-1612` (a hand-written `lround(1 ms x fs)`, same values).

### 2.18 Rate-derived constants and capacities in existing DSP components

- **Location:** `dsp/include/krate/dsp/primitives/{noise_oscillator,sample_rate_reducer,crossfading_delay_line,dc_blocker,hilbert_transform}.h`;
  `processors/{noise_generator,aliasing_effect,fractal_distortion,granular_distortion,allpass_saturator,stochastic_filter,bow_exciter,modal_resonator_bank,waveguide_string,oversampled_residual_path,harmonic_fold,spectral_shape_recipe,residual_types,residual_analyzer,residual_synthesizer}.h`;
  `systems/{resonance_drift_network,oscillator_adapters,profundum_core,character_processor}.h`;
  `effects/{fdn_reverb,aether_reverb,bbd_delay,tape_delay}.h`.
- **Status:** extend-existing.
- **API:**
  ```cpp
  // Public signatures stay. Opt-ins where a consumer is voiced at another reference (default: today's behaviour):
  void NoiseOscillator::setReferenceRate(double refFs) noexcept;      // white density, pink prepare, brown leak, differentiators (BR-043, BR-180)
  void SampleRateReducer::setReferenceRate(double refFs) noexcept;    // factor and smoothing against the reference (BR-011, BR-117, BR-163)
  void BowExciter::setRateReferencedNoise(bool on, double refFs) noexcept;               // default 48000 keeps Membrum (BR-068)
  void ModalResonatorBank::setRateInvariantExcitation(bool on, double refFs) noexcept;   // default 48000 keeps Membrum (BR-189)
  void ModalResonatorBank::setDynamicsEnabled(bool on) noexcept;      // default true; false keeps smoothing and followers at their unprepared values (R22 (b), Innexus only)
  void AllpassSaturator::setDampingReferenceRate(double refFs) noexcept;                 // damping and Karplus cutoff map against refFs (BR-024)
  void ResidualSynthesizer::prepare(double fs, double hopSeconds) noexcept;              // hop follows the frame clock (BR-065, BR-188)
  ```
- **Contract:** every constant defined per sample or per step is re-derived in `prepare()` through
  `rate_reference.h`: it has its 44.1 kHz value when the component runs at 44.1 kHz and means the same in
  seconds or Hz at any other rate. Rate-correct by default: NoiseGenerator's velvet impulse area, crackle
  decay and rumble corner (BR-104); CrossfadingDelayLine's threshold `referenceScaledSamples(100, fs)`
  (BR-116); DCBlocker's pole in double with a stability bound in place of the 0.9999 clamp (BR-232);
  HilbertTransform's all-pass pairs warped to the clocked rate (BR-235); FractalDistortion without its 192 kHz
  clamp (BR-022); GranularDistortion's history sized from the rate, Position in seconds (BR-023);
  StochasticFilter's walk step proportional to `sqrt(dt)`, anchored to `32 / 44100` s (BR-238);
  ResonanceDriftNetwork's slew ceilings in octaves per second (BR-105); FDN and Aether damping through
  `jotDampingCoeff` (BR-044); additive normalisation over the partials below 22050 Hz (BR-041); the residual
  band grid, envelope and tilt in Hz (BR-064, BR-187); SpectralShapeRecipe's taper keyed to the 44.1 kHz cap
  (BR-113); one residual-notch helper with centres at `ratio x 44100` Hz above 44.1 kHz and the base-band
  alignment held in time (BR-239, BR-240); the BBD compander through `onePoleCoeffAtRate` (BR-164); the tape
  splice click from a density-compensated source with an `llround` length (BR-166); WaveguideString's burst
  scratch reserved in `prepare()` for the longest loop (BR-087). ModalResonatorBank gains a debug guard against
  use before `prepare()`.

  **What reaches a 44.1 kHz host.** "Its 44.1 kHz value at 44.1 kHz" is a statement about the rate a
  component runs at, not about the host. Three groups move a 44.1 kHz render, and each is in section 5:
  - *Shapers Disrumpo clocks above the host rate.* A 44.1 kHz host runs a band at 88.2, 176.4 or 352.8 kHz.
    Where the owner passes the reference, the 44.1 kHz host render does not move and other hosts match it:
    the reducer's reference is 44100 times the band's clock factor (CharacterProcessor passes 44100), and
    GranularDistortion's history span follows the same product. AllpassSaturator's reference is 44100 times
    `min(clock factor, 4)`, the factor the type was voiced at (`distortion_adapter.cpp:49-51, 1612-1622`): the
    44.1 kHz render stays at every Oversample Max, where the finding's "remap above and below" would have moved
    every state with Oversample Max under 4x. Where the correction is to a quantity defined in Hz, the render
    moves: FractalDistortion in an 8x lane runs at 352.8 kHz, above its clamp (`fractal_distortion.h:266`), and
    HilbertTransform is warped when Aliasing runs above 1x (ruling R26). DCBlocker's clamp never binds for a
    44.1 kHz host: a 10 Hz corner reaches 0.9999 only above 628 kHz, and the highest clocked rate is 352.8 kHz.
  - *The Innexus residual with a file analysed at another rate than the host* (BR-064, BR-065, BR-187, BR-188):
    a 44.1 kHz host playing a 48 kHz analysis is corrected too (ruling R27).
  - *Innexus's modal bank.* The debug guard changes nothing; preparing the bank does (ruling R22). Until that
    is answered Innexus calls `setDynamicsEnabled(false)` after `prepare()`: the tuning follows the rate and
    nothing else moves.

  Membrum's reference is 48 kHz (ruling R12), so its plugin-local wire calibration (section 6, BR-086) leaves
  48 kHz as it is and lowers the 44.1 kHz buzz by about 0.4 dB (`sqrt(44100 / 48000)`), inside the level bar.
- **Cost:** computed in `prepare()`; per sample, at most one extra multiply.
- **Unit tests:** one rate case per component in its `dsp_<layer>_tests` (level per Hz, corner in Hz or time
  constant in ms at six rates), and the output at a 44.1 kHz component rate within the render-fingerprint
  tolerance of today's. AllpassSaturator: the cutoff at a 44.1 kHz host equals today's at 1x, 2x, 4x and 8x.
- **Resolves:** rate-constant-hardcoded, nyquist-edge, time-in-samples, control-rate-tied-to-rate,
  coeff-not-recomputed, state-rate-dependent, fixed-buffer-capacity, other. BR-011, BR-022, BR-023, BR-024,
  BR-041, BR-043, BR-044, BR-064, BR-065, BR-068, BR-087, BR-104, BR-105, BR-113, BR-116, BR-117, BR-163, BR-164,
  BR-166, BR-180, BR-187, BR-188, BR-189, BR-232, BR-235, BR-238, BR-239, BR-240.
- **Adopters:** iterum, disrumpo, ruinae, innexus, membrum, seraphis, vorago, profundum.
- **Replaces:** the per-sample constants each finding cites, and
  `plugins/disrumpo/src/dsp/distortion_adapter.cpp:1606-1623` (the adapter-local AllpassResonant remap).

### 2.19 Partition-invariant block paths

- **Location:** `dsp/include/krate/dsp/systems/feedback_network.h`;
  `effects/{bbd_delay,ping_pong_delay,digital_delay}.h`; `processors/{reverse_feedback_processor,body_resonance}.h`.
- **Status:** extend-existing.
- **API:**
  ```cpp
  void FeedbackNetwork::processSample(float& left, float& right, float delaySamples, float feedback,
                                      const BlockContext& ctx) noexcept;   // the per-sample entry BBD and Digital drive
  // PingPongDelay: the synced time goes through timeSmoother_ in both modes (as digital_delay.h:640-646).
  // ReverseFeedbackProcessor::setPlaybackMode: a no-op when the mode is unchanged.
  // BodyResonance::process(): advances the size and material smoothers and re-interpolates the modes on a ControlClock tick.
  ```
- **Contract:** the output does not depend on how a buffer is split into calls, and `process()` agrees with
  `processBlock()`. Every change here alters a 44.1 kHz / 512 render and waits for its ruling: BBD and
  Ping-Pong (R6), Reverse (R7), and BodyResonance, where Body Size and Body Material start to reach the
  resonator in Innexus (R23).
- **Cost:** BBD through the per-sample entry costs about what DigitalDelay pays today.
- **Unit tests:** one `checkPartitionInvariant` case per class in `dsp_effects_tests` / `dsp_processors_tests`.
- **Resolves:** control-rate-tied-to-block, param-block-quantised, other. BR-001, BR-004, BR-059, BR-157.
- **Adopters:** iterum, ruinae, innexus.
- **Replaces:** `bbd_delay.h:430-476` (the network gets the block's last delay only); `digital_delay.h:664-687` (the
  one-sample-call loop); `ping_pong_delay.h:412-421`; `reverse_feedback_processor.h:170-179`;
  `body_resonance.h:141-177, 228-236`.

### 2.20 Construction-state reset rule

- **Location:** `dsp/include/krate/dsp/systems/{harmonic_cloud,continuous_body,granular_engine}.h`;
  `processors/{grain_scheduler,noise_generator,arpeggiator_core}.h`; `effects/digital_delay.h`;
  `plugins/ruinae/src/engine/ruinae_effects_chain.h`; the rule is written into `dsp/CLAUDE.md`.
- **Status:** extend-existing.
- **API:**
  ```cpp
  // No new function. prepare() and reset() leave an object as a never-used one is:
  // HarmonicCloud::reset restores fundamentalHz_ = 220; ContinuousBody::reset restores noteHz_ = kDefaultNoteHz;
  // GranularEngine::startIncrementalReset reseeds rng_ and its scheduler; ArpeggiatorCore::prepare reseeds;
  // DigitalDelay::reset returns the wavefold model state to construction; NoiseGenerator::reset restores a fixed
  // state (the configured seed, else the construction seed scrambled once) in place of a scramble of the
  // current state; RuinaeEffectsChain::prepare returns the members its setters write to construction values.
  ```
- **Contract:** a re-prepared or re-activated object renders what a fresh one renders. The live object is
  brought to the fresh one, never the other way round, so the fresh render is the reference:
  - *Run state* (generator state, the last note's pitch, a model crossfade) is restored in `reset()` /
    `prepare()` as listed.
  - *Members a setter writes* (smoother targets, enable flags, slot fades, a selected model). An owner that
    snaps in `prepare()` first returns them to their construction values; the processor's first block then
    applies the full parameter set, as it does on a fresh instance. Ruinae's effects chain snaps its mix and
    delay smoothers to whatever its members hold (`ruinae_effects_chain.h:176-185`): the state's values on a live
    instance, the construction values on a fresh one, which then glides. After this rule both glide alike
    (BR-179). Starting both on the state's values instead changes the fresh render's first block: ruling R20.
  - *One exception to "the fresh render does not change".* `NoiseGenerator::reset()` seeds from its current
    state (`noise_generator.h:219-229`), and `prepare()` ends in `reset()`. A fresh instance that resets twice
    before its first block (prepare, then activation) today starts two scrambles in; with a fixed reset state
    it starts one in. Its noise keeps its level and spectrum and has other sample values. Approvals that pin
    noise samples are re-approved within the fingerprint tolerance in the same task (section 5.2).
- **Unit tests:** `checkResetEqualsFresh` per class in its `dsp_<layer>_tests`; Ruinae's live-versus-fresh rows.
- **Resolves:** reconfigure-stale. BR-159, BR-160, BR-161, BR-179, BR-199, BR-213, BR-243.
- **Adopters:** seraphis, vorago, iterum, ruinae, gradus, membrum.
- **Replaces:** the workaround in `vorago_voice.h:1949-1951`, removed once ContinuousBody resets.

### 2.21 dsp_partition_check.h

- **Location:** `tests/test_helpers/dsp_partition_check.h`.
- **Status:** new. Sixteen dsp test files hand-write a partition loop today; there is no shared helper.
- **API:**
  ```cpp
  namespace Krate::TestSupport {
  struct PartitionPlan { std::string name; std::vector<std::size_t> sizes; };   // repeated to the end of the input
  [[nodiscard]] std::vector<PartitionPlan> standardPartitions();   // 1, 7, 64, 513, 4097, 8192, varying
  template <class Factory, class Render>             // Factory: () -> prepared object; Render: (object, in, out, offset, n)
  void checkPartitionInvariant(Factory&&, Render&&, std::span<const float> input, double barRelativeToPeak = 1e-4);
  template <class Factory, class UseThenReset, class Render>
  void checkResetEqualsFresh(Factory&&, UseThenReset&&, Render&&, std::span<const float> input,
                             double barRelativeToPeak = 1e-4);
  }
  ```
- **Contract:** the reference is one call per 512 samples; each plan must stay within the bar and the first
  sample over it is reported. Every DSP header changed under 2.8 and 2.12 to 2.20 gets a case in its
  `dsp_<layer>_tests` before a plugin adopts the change.
- **Unit tests:** a self-test with a deliberately block-dependent toy object, which must fail the check.
- **Resolves:** test-gap. BR-153, and the component half of BR-124.
- **Adopters:** the dsp test executables (`dsp_core_tests` to `dsp_effects_tests`).
- **Replaces:** the hand-written partition loops, file by file as each is touched.

### 2.22 Permanent block-rate probe, baseline and lint

- **Location:** `tests/test_helpers/block_rate_probe.h` (promoted from `probes/block_rate_probe.h.txt`);
  `plugins/<plugin>/tests/unit/block_rate_test.cpp` (from `probes/block_rate_probe_<plugin>.cpp.txt`);
  `plugins/<plugin>/tests/block_rate_baseline.txt`; `tools/lint-block-rate-probe.js` and its ratchet file.
- **Status:** new.
- **API:**
  ```cpp
  enum class BlockRateCheck { BlockNull, EventOut, Contract, Rate, ReconfigureState };
  struct BlockRateCase { BlockRateCheck check; std::vector<ProbeScenario> scenarios; std::string name; ProbeSlice slice; };
  template <class Controller, class Processor>
  void checkBlockRateInvariance(const BlockRateHooks<Controller, Processor>& hooks, const BlockRateCase& c);
  ```
- **Contract:** section 7.
- **Unit tests:** `plugins/shared/tests/test_block_rate_probe.cpp` (from `probes/block_rate_probe_selftest.cpp.txt`):
  the harness against a toy processor with known defects.
- **Resolves:** test-gap, other. BR-009, BR-013, BR-020, BR-040, BR-061, BR-069, BR-076, BR-079, BR-085, BR-088,
  BR-096, BR-100, BR-102, BR-107, BR-112, BR-115, BR-124, BR-133, BR-147, BR-148, BR-149, BR-150, BR-151, BR-152;
  the harness and hook findings BR-170, BR-171, BR-184, BR-194, BR-202, BR-203, BR-204, BR-210, BR-217, BR-218,
  BR-219, BR-225, BR-226, BR-227, BR-229, BR-231, BR-233.
- **Adopters:** iterum, disrumpo, ruinae, innexus, gradus, membrum, seraphis, vorago, profundum.
- **Replaces:** the spec-local probe files; `plugins/ruinae/tests/integration/block_size_invariance_test.cpp` (its
  sections become scenarios, the -60 dB exceptions go); the partition legs of Vorago SC-007, Profundum
  `PartitionInvariance` and `plugins/seraphis/tests/unit/midi_event_test.cpp:128-136` are extended with automation,
  not duplicated.

### 2.23 Re-prepare memory safety (added 2026-12-07, phase-5 regroup)

- **Why:** rate-scaled sizes (2.16-2.18) made buffers change size on every re-prepare at a new rate or block size.
  Two committed or landed changes exposed writers that outlive a resize: T5.7 (PhaseVocoderPitchShifter;
  Iterum and Ruinae Reconfigure crashes) and T5.21 (Seraphis_ProcessorLifecycle heap corruption, detected in
  SpectralDelay::prepare). The intermittent Iterum Reconfigure "Unknown exception" in setActive is the same
  signature. Root-cause map: `phase5-root-causes.md` C1.
- **Rule:** after `prepare()` / `setupProcessing()` / `setActive()`, every reader and writer derives its bounds
  from the current allocation: no cached size, span, raw pointer or index from before a resize; a member sized
  from the rate or block size is resized (or reserved to the declared maximum) before any code path can index
  it; a component that holds another's buffer re-fetches it after the owner re-prepares.
- **Test:** each shared class whose size follows the rate gets a re-prepare sequence case (44.1k/512 ->
  96k/64 -> 192k/8192 -> 44.1k/512 -> 48k/1, processing between) that an ASan build runs clean; each plugin's
  Reconfigure and lifecycle cases run under ASan once in T5.52.
- **Task:** T5.52 (absorbs T5.58).

### 2.24 Matching the 44.1 kHz response at higher rates (added 2026-12-07, phase-5 regroup)

- **Why:** B3 makes 44.1 kHz the voicing reference. A per-sample filter or read whose discrete-time response
  depends on the rate (impulse-invariant one-pole, RBJ section near Nyquist, linear fractional read) sounds
  different at every rate, and five tasks each built their own correction (T5.11 noise colours, T5.23 fourth
  notch, T5.45 phaser feedback delay, T5.51 loop filter, T5.59 waveguide read). Root-cause map C2.
- **Policy, in order of preference:**
  1. Define the stage in physical units (2.10, 2.18), when that alone reproduces the 44.1 kHz response.
  2. A linear stage whose 44.1 kHz response matters below 22.05 kHz: above 44.1 kHz, add or refit one section
     so the magnitude matches the 44.1 kHz response up to a corner (default 16 kHz, at most 22.05 kHz), with
     the fitter below; coefficients in `prepare()` or on parameter change, never per sample; bypassed at
     44.1 kHz by a branch (bit-identical).
  3. A stage whose 44.1 kHz sound depends on aliasing or fold-back (a pitch shifter in a feedback loop): run it
     at 44.1 kHz through `StreamingResampler` above 44.1 kHz.
- **API:**
  ```cpp
  // core/rate_reference.h (Layer 0), control thread only:
  struct ReferenceSectionFit { double b0, b1, b2, a1, a2; double maxErrorDb; };
  // Fit one second-order (or first-order: order = 1) section so |H_fs(f) * H_fit(f)| matches target(f) on
  // [fLowHz, fHighHz]; target is the 44.1 kHz response the caller evaluates. Deterministic, no allocation.
  template <class TargetFn, class CurrentFn>
  [[nodiscard]] ReferenceSectionFit fitSectionToReference(TargetFn target, CurrentFn currentAtFs, double fs,
                                                          double fLowHz, double fHighHz, int order = 2) noexcept;
  // primitives/streaming_resampler.h (Layer 1): arbitrary-ratio, streaming, allocation-free after prepare.
  class StreamingResampler;   // prepare(fsIn, fsOut, maxBlock), process(in, n, out, maxOut) -> produced, latencySamples(), reset()
  ```
- **Test:** the fitter against known cases (a one-pole low-pass, the Profundum notch set, the linear-read
  damping) at 48 / 96 / 192 kHz within 0.05 dB up to the corner; StreamingResampler: ratio accuracy, image
  rejection, latency reported, partition invariance (`checkPartitionInvariant`), allocation-free process.
- **Task:** T5.60; consumers T5.23, T5.51, T5.59 (and T5.56 if its cause is a filter).

## 3. Per plugin

Each plugin's `policyOf` is checked by its block-rate test against the controller's parameter list: a parameter
with `stepCount > 0` is Discrete, Trigger or Pedal; one with `stepCount == 0` is Continuous or Controller; and
the registered parameter count fits `kMaxQueues`. Each slice cap is a `constexpr` multiple of 512; no plugin
reads `ProcessSetup::maxSamplesPerBlock` for it or for a buffer a slice is rendered into.

### Iterum

- **Process path, in order:** (1) `resolveMainOut` and `resolveInputOrSilence`: a missing input renders from
  silence so tails continue, and silence flags are written. (2) `slicer_.run()` with the reference cell and
  `maxSlice = 2048`. The engines, the crossfade buffers and the spectral-fade buffers are prepared to that
  constant instead of `maxSamplesPerBlock` (`processor.cpp:66, 79-90`), which closes the unguarded `copy_n` writes
  (`:271-272, 568-569`). (3) Policies: mode, FFT size, pattern, tap count and toggles are Discrete, so the 50 ms
  mode crossfade starts at the point's offset; gain, times, feedback and mix are Continuous.
  (4) `onParamsDelivered`: the engine setters that ran at block start. (5) `render`: `processMode` per slice
  (twice during a crossfade) with the slice's `BlockContext`; output gain through a per-sample smoother.
  (6) `setActive(true)` re-syncs the crossfade state with the lines `setupProcessing` runs (BR-132).
  (7) Engines adopt 2.8, 2.9, 2.11 and 2.16 to 2.20.
- **Stays:** the ten engines, the four spectral engines, the crossfade, parameters and state, `kInfiniteTail`.
- **Risk:** every engine now sees cuts where automation or a pending cell tick falls, so each must pass
  `checkPartitionInvariant` before the processor change (known hazards: FlexibleFeedbackNetwork chunking by
  delay length, the spectral FIFO). Engines that chunk by their prepared size (Shimmer, MultiTap, Freeze) are
  checked prepared to 512 and to 2048: the render must not depend on it. `approval_tests` goldens move only
  with rulings R3, R6 and R7 and with the noise reseed of 2.20, and are re-approved within tolerance in the
  same task. CPU: one extra `processMode` call per cell while a parameter ramps.
- **44.1 kHz / 512 render:** static presets unchanged, except: BBD presets with modulation and Ping-Pong Synced
  (R6) and Reverse Alternating / Random (R7) once ruled; tape hiss and BBD clock noise keep their level and
  spectrum and get other sample values (2.20). Under automation, continuous values follow R1 and R21 and the
  output gain no longer steps.

### Disrumpo

- **Process path, in order:** (1) bus guard with a silent input. `consumePendingState` stays before `run()` and
  raises `requestStateLoaded`. (2) `slicer_.run()` with the mod engine's `cellClock()` as the cell (the engine
  advances it) and `maxSlice = 2048` on the absolute position; bands are prepared with 2048 instead of the
  default 512 (`processor.cpp:156`). The handler wants every cell tick, so no slice spans one.
  (3) `render(p, n)`, for every slice: the mod input for these `n` samples (the mod delay read of `:365-379`,
  slice by slice; the whole-block `modInL_/R_` buffers go), then
  `modulationEngine_.processCells(transport.at(p, n), modL, modR, n, onModCell)`. The ring takes the slice's
  samples. When the slice starts a cell, the engine evaluates that cell from the previous cell's ring and calls
  `onModCell`, where the pushes that ran once per block run (`:429-619`): band drive, tone and morph targets,
  sweep intensities, the sweep-to-morph link, and the oversampling lane requests. Then the band loop renders
  the slice. Nothing needs a whole cell of input before it exists. The analysis signal is the mod delay read
  `max(appliedLatency_ - cell, 0)` samples late instead of `appliedLatency_`, so the audio-driven sources lag by
  the cell minus the latency the plugin already has, and not at all for the spectral types. (4) Policies:
  drive, tone and the like are Continuous, through short smoothers where none exists; band count, Oversample
  Max and type are Discrete. (5) The end of a band-count dip is the plugin's `nextCut`. (6) Transport through
  HostTransport.
- **Stays:** bands, lanes, the latency report through `kLatencyOutputId`, the morph engine, state v14.
- **Risk:** the oversampling factor can switch inside `process()`: lane crossfades now start at cell
  boundaries. The first-block cases must behave exactly as today: the band-count and latency change that
  applies at once while no audio has run since activation (`processor.cpp:309-317`) follows the parameters, in
  `onParamsDelivered`, and the first-block smoother snap (`:341, 635-638`) moves into `snapToParameters`. CPU
  is the tightest of the nine: unchanged at 44.1 kHz / 512 by construction,
  measured alone with `run-cpu-tests.js` before and after. The 4x spectral FFT raises `kMaxLatencySamples` at
  176.4 and 192 kHz.
- **44.1 kHz / 512 render:** routes from LFO 1, LFO 2, Chaos, Random, S&H, Rungler and the macros are unchanged.
  Routes from Env Follower, Transient and Pitch Follower, the sweep envelope, and Chaos where its input coupling
  is on, react up to one cell (11.6 ms) later, less the plugin's latency (R4). Two factory presets move
  because a shaper clocked above the host rate gets its Hz right (R26): Experimental / All Types Morph (Fractal
  in a band that reaches 8x, `tools/disrumpo_preset_generator.cpp:3021-3023`, and Spectral in a band that
  reaches 4x, `:3005-3007`) and Morph / Spectral Morph (Spectral with Granular in a 2x lane, `:1640`). No
  factory preset morphs Aliasing with an oversampled type, and none lowers Oversample Max (the generator never
  sets it; the default is 8, `band_processor.h:55`); AllpassResonant keeps its 44.1 kHz cutoff at every factor
  (2.18).

### Ruinae

- **Process path, in order:** (1) `slicer_.run()` with the reference cell, the engine's mod-cell clock as the
  controller clock (the engine advances it) and `maxSlice = 2048`, the constant the engine, the voices and the
  effects chain are prepared to instead of `maxBlockSize_` (`processor.cpp:159`, `processor_midi.cpp:175`).
  (2) `onEvent`: `dispatchMidiEvent`; keys go to the arp when it is on. `cutsRender` is false for poly pressure
  and note expression: they are stored (the latest per note and type) and applied in `onControlTick`, across
  calls; a type the engine does not apply stores nothing and adds no cut. (3) Policies: bend, aftertouch and
  mod wheel are Controller (the R-006 rule, as today); Dice is Trigger; lists, toggles and lane steps are
  Discrete; the rest Continuous. (4) `onParamsDelivered`: `applyParamsToEngine`. (5) `render`: with the arp on,
  `arpCore_.processBlock` for the slice, then `renderAtItems` over its events: engine notes, MIDI out at the
  slice start plus the event offset, and the External0 arp pitch at its NoteOn. The engine's cell loop is
  `ModulationEngine::processCells` on its 64-sample cell. (6) `onControlTick`: the stored controller data, then
  the arp destination offsets of that cell. (7) Engine and voice: smoothers (R3), voice block-rate modulations
  on the cell phase, voice retirement (R8), precise glides (R10), spectral stages, the harmonizer and plate
  grids; the effects chain returns its setter-written members to construction values in `prepare()` (2.20).
- **Stays:** voices, effects order, controllers at the next cell, the one-cell analysis delay, arp IDs 3000 to
  3387 and the shared handler.
- **Risk:** Ruinae already passes most of B1 and must not regress. The render-call cases that pin R-006 stay
  green unchanged (`tests/integration/mpe_test.cpp:588-598`: 500 expression events, one engine call;
  `midi_events_test.cpp:744`; `tests/unit/processor_host_contract_test.cpp:194`), and an MPE-density case
  (expression on every sample for 16 voices) joins the CPU lane. The arp MIDI goldens
  (`tests/fixtures/ruinae_factory_*_golden_midi.txt`) may move by at most one sample and are compared through
  `midi_golden_compare.h`. CPU: the 16-voice budget with double envelope state; CPU lane alone.
- **44.1 kHz / 512 render:** static presets unchanged, except: a voice retires at a cell tick (R8), ConstantTime
  and self-oscillation glides reach their displayed time (R10), arp step edges move by at most one sample, and
  late strum or humanize offsets cross a block end. Kept as today under R20: the harmonizer's first enable
  glides from unison (BR-176's order half), and a fresh instance glides its delay and mix smoothers from
  construction values. Under automation, master gain, width, spread, oscillator levels and mix position ramp
  (R3).

### Innexus

- **Process path, in three landings:** (0) at once, on its own: `setActive` prepares each voice through
  `InnexusVoice::prepare` (BR-062), with the bank's smoothing, followers and the voice's choke as ruling R22
  says. (1) The slicer with whole-block slices: every ID `BlockStart`, events at call start, and everything
  `process()` does between its parameter read and its events (`processor.cpp:383-555`: tempo cache, analysis
  hand-off, responsiveness, source-switch detection, sidechain downmix, feedback mix, `pushSamples` and the
  frame consume, the ADSR setters) in `onCallStart`; the rest is `render(0, total)`. The render is the one of
  today and the existing suite holds it. (2) The per-call work that reads no audio input moves to `onCell`:
  frame loads in freeze and decay, the smoother advances (as `GridDeliveredValue`), the spectral decay with a
  coefficient computed for the cell, the modulator sync rates, the ADSR setters; master gain gets a per-sample
  smoother. Nothing in `onCell` reads the sidechain: the downmix, the feedback mix and `pushSamples` stay in
  `onCallStart` through this landing. (3) Cuts: events at their offsets through the cursor and
  `dispatchMidiEvent`; real policies; the plugin's `nextCut` at the live-analysis hop. The sidechain path moves
  into `render()`: downmix, feedback and `pushSamples` per slice, a frame loaded at the sample it is emitted,
  the feedback through a ring one cell long on a `DelayLine` (it needs the per-slice path: a block longer than
  the ring cannot read its own output before rendering it). `maxSlice = 8192`, the size of the sidechain
  arrays (`processor.h:682, 696`). `onCallStart` is then empty.
- **Stays:** the analysis pipeline, the harmonic model, voices, state.
- **Risk:** the highest of the nine: `processor.cpp` is 2226 lines, `process()` starts at line 367 and its
  per-sample loop runs from 1318 to 1962. The three landings are three tasks, each ending on its own baseline.
  Landing 2 is identical at 44.1 kHz / 512 only for a host that declared a maximum of 512, because the
  spectral decay was keyed to `maxSamplesPerBlock` (`processor.cpp:355`); other hosts get the block-independent
  fade. Above 48 kHz the analysis runs on a decimated sidechain (BR-063), which changes the 96 and 192 kHz
  analysis results toward the 44.1 kHz ones.
- **44.1 kHz / 512 render:** with an injected analysis and notes on block boundaries, unchanged through landing
  2, physical-model presets included under R22's assumption. Landing 3: notes at other offsets start at their
  sample; live sidechain frames load one hop later (R5); the feedback delay is one cell, which is the previous
  block at 512. The Bow envelope runs at its displayed speed (R19). Modulators and evolution stop and resume on
  cell ticks through silence (R24) and the gate decides per analysis hop (R25): both as today at 512. Held, so
  unchanged until ruled: the first note after activation (BR-130) and the crossfades (BR-191), both R19; Body
  Size and Body Material (R23). A file analysed at another rate than the host plays its residual at the file's
  frequencies (R27); no factory preset carries an analysis.

### Gradus

- **Process path, in order:** (1) `slicer_.run()` with `needsAudioOut = false` and no cap: the arp, the echoes
  and the event output run with no audio bus; only the audition render is skipped. (2) `onEvent`: keys reach
  `arpCore_` at the slice start. (3) Policies through `arpAutomationPolicy`; audition volume is Continuous into a
  smoother. (4) `render`: `arpCore_.processBlock` (looping on `consumedSamples`), `midiDelay_.process`, output
  events at the slice start plus their offset, then `renderAtItems` for the audition voices with the polyphony
  scale and volume on a per-sample smoother. (5) `setActive(true)` calls `resetRetainingPanicNoteOff`. (6) A
  tail of the audition release plus the last echo.
- **Stays:** lanes, parameter IDs, state, the fixed event buffers (128 and 512). The capacity stays; the clock
  no longer stops when it fills.
- **Risk:** the product is the event stream at exact positions, so an off-by-one shows at once. GMF-015 and
  GMF-016 pin the old behaviour and are rewritten (R18). ArpeggiatorCore is shared with Ruinae; both suites gate
  every change to it.
- **44.1 kHz / 512 render:** input keys act at their offsets, not at the block start; step edges move by at most
  one sample; late strum and humanize offsets cross a block end; audition notes sound at their offsets with a
  smoothed gain.

### Membrum

- **Process path, in order:** (1) bus guard. (2) `slicer_.run()` with the reference cell and
  `maxSlice = kVoicePoolMaxBlock` (8192, the pool's own constant, `voice_pool.h:75`); `couplingBlockSize_` becomes
  that constant and no longer follows the host's maximum (`processor.cpp:1581`). The cursor sorts, where today an
  out-of-order event is clamped. (3) Policies: pad fields latched at strike and selectors are Discrete; Level,
  live pad fields, the master gain target and coupling amounts are Continuous. A parameter point at a note-on's
  offset applies before the note. (4) `render`: `voicePool_.processBlock` and then the post-voice stage
  (coupling, limiter, master ramp, silence check, meters) for the slice. (5) The limiter look-ahead through
  `setLookaheadMs(1.0)`; the voice grid as a `ControlClock` per voice.
- **Stays:** the 48 kHz level and grid reference (R12), kits, the pad model, the voice pool, hit seeds, the
  editor audition path at call start (it is UI-triggered).
- **Risk:** the post-voice stage ran once per host block and is now cut at points and ticks: it must pass the
  null test on its own first. CPU: a voice-pool call per slice only while points arrive.
- **44.1 kHz / 512 render:** factory kits unchanged without automation, with two exceptions. The plugin-local
  fixes (section 6) change the Quietest steal choice and the wire-noise sample sequence, not its statistics.
  The wire calibration lowers the snare buzz by about 0.4 dB at 44.1 kHz and leaves 48 kHz, Membrum's
  reference, as it is (R12).

### Seraphis

- **Process path, in order:** (1) `slicer_.run()` with the reference cell, the engine's 64-sample clock as the
  controller clock and `maxSlice = 2048` (`SeraphisEngine::kMaxBlockSamples`) on the absolute position.
  (2) `controlPhase_` is deleted; class-(b) smoothers are `GridDeliveredValue`s advanced in `onControlTick`.
  (3) `onParamsDelivered`: `pushGlobalParams`, `pushAetherParamsIfDirty`, `pushEffectsParams` and the smoother
  targets, only where a value was delivered; `setState`'s force-push request becomes `requestStateLoaded`.
  (4) `onCell`: the effects composition and the bypass machine, per cell instead of per call; bloom events are
  handed to the reverb here and at event cuts. (5) Notes of a zero-length call are applied. (6) AetherReverb,
  the spectral send and the atmosphere are rate-scaled and padded; HarmonicCloud and ContinuousBody reset to
  construction state.
- **Stays:** the 64-sample engine grid and its scratch, the macro matrix, seeds, state.
- **Risk:** FR-044 / FR-059 and the SC-005 / SC-008 tests pin the per-slice push order; the order is re-derived
  on ticks. `Seraphis_GrowthNoteInParameterBlockSounds` stays green without an edit: its parameters arrive in
  block 0, the activation tick, its mode ID is a list, and the slicer delivers parameters before the notes of
  the same sample (`tests/integration/processor_audio_test.cpp:1190-1235`). The suite runs at 48 kHz with
  512-sample blocks, where most block starts are off a tick: its cadence cases are rewritten as 5.1 says.
  Memory for the FFTs is 4x at 176.4 and 192 kHz. CPU unchanged at 512.
- **44.1 kHz / 512 render:** unchanged without automation; the documented one-block lag of the macro-composed
  effects targets becomes a one-cell lag, the same thing at 512 (R13).

### Vorago

- **Process path, in order:** (0) first, in the engine: `setSmearAmount` writes only its base, so a repeated
  `macros_.apply()` between control steps changes nothing (BR-221). (1) `slicer_.run()` with the reference cell,
  the engine's 64-sample clock as the controller clock and `maxSlice = 2048` (`kMaxBlockSamples`) on the
  absolute position (today the cap is measured from the block start, `processor.cpp:454`). (2) Policies: sustain
  is Pedal, channel pressure Controller, the rest Continuous or Discrete. (3) `onParamsDelivered`: the P-10
  block (`pushGlobalParams`, `pushEngParams`, `pushCavernParams`, `pushVoiceParams`, `pushMacroBases`,
  `macros_.apply`, `processor.cpp:378-389`), only where a value was delivered; `forcePushPending_` becomes
  `requestStateLoaded`, and the latch release (`:368`) stays before `run()`. (4) Notes of a zero-length call go
  through the latch. (5) Smear, cavern and atmosphere FFTs rate-scaled and padded to 69.66 ms; noise
  references, StochasticFilter and ResonanceDrift in time; double envelope state.
- **Stays:** the 64-sample grid and its `std::array` scratch, the slow evolution, seeds, state v3.
- **Risk:** the null test needs identical samples from seeded processes that evolve over minutes, so every push
  must land on an absolute position. `Vorago_MacroPushOncePerProcess` asserts exactly one macro push per call
  (`tests/integration/param_surface_test.cpp:564-588`) and is rewritten with P-10 (R13, 5.1). CPU: a ramping
  macro fans out once per cell, 86 times a second, as a 512-sample host does today; the 30 % ceiling at
  polyphony 4 is not approached. Memory at 176.4 and 192 kHz.
- **44.1 kHz / 512 render:** unchanged without automation. The P-10 text in `plugins/vorago/CLAUDE.md` is
  rewritten (R13).

### Profundum

- **Process path, in order:** (1) the cursor and reader move to the shared headers unchanged. (2)
  `slicer_.run()` with the reference cell and the engine's 32-sample clock as the controller clock; no
  `maxSlice`, the engine splits on its own grid. (3) Policies: Pitch Bend 4, Mod Wheel 6 and Channel Pressure 7
  are Controller; Sustain 5 is Pedal; Edit Target and the lists are Discrete; the rest Continuous. An
  E-parameter value that waits for its tick is delivered before an Edit Target step (2.3), so it reaches the
  endpoint it was made for. (4) `onParamsDelivered`: `applyEndpoints` and `pushParamsToEngine`, which today run
  on every rendered block (`processor.cpp:389-390`). They also read what no host point carries: the compare mode
  and the endpoint copies arrive by message, a state by `setState`. Those paths raise `requestParamPush` or
  `requestStateLoaded`, so the push still follows them in the next call. (5) The restore hand-off is consumed
  before the block's parameter points (BR-244). (6) The spectrum sub-slicing reads the engine's clock.
  (7) Limiter look-ahead in ms after R9; the MassDynamics factor and double high-pass; residual notches,
  alignment and the cap taper.
- **Stays:** the engine, its grid and `static_assert`s, state v3, latency decision 1 until R9.
- **Risk:** low for B1, where the loop already passes, and real for two things. The push no longer runs on
  every block, so each path that changes the store without a host point must raise a request; a missed one
  shows as a control that does nothing until the next automation point (`Profundum_CopyEndpoint`,
  `Profundum_CompareDoesNotWriteState` and `Profundum_ProcessorControllerSync` guard them). And the suite runs
  at 48 kHz with 512-sample blocks, off the cell: `Profundum_EveryParamReachesEngine` and
  `Profundum_ParamFlowReachesEngine` are handled as 5.1 says. The equal-offset order (notes before pedal
  points) must survive the lift. The CPU budget is tight: `run-cpu-tests.js profundum_tests`, alone, after
  adoption.
- **44.1 kHz / 512 render:** unchanged without automation; the `automation` and `mass` rows close.

## 4. Order of work

Every plugin lands in three steps, each a task of its own that ends on a green gate and a baseline that did not
grow:

1. **Wiring, identical render.** `process()` is cut at four seams and nothing else moves. Thread hand-offs stay
   before `run()`. What the plugin does once per call between its parameter read and its first event goes into
   `onCallStart`, which the slicer runs in every call after the `BlockStart` delivery and before any event (2.4).
   The rendering goes into the handler. Per-call publishing (DataExchange frames, output parameters) stays
   after `run()`. Every ID is `AutomationPolicy::BlockStart`; a plugin that reads its event list at the call
   start sets `SliceOptions::eventsAtCallStart`. The existing suite and the unchanged baseline prove nothing
   moved.
2. **Control work onto clocks.** The content of `onCallStart` moves to `onCell`, `onControlTick` and
   `onParamsDelivered`; still identical at 44.1 kHz / 512.
3. **Cuts.** Real policies and events at offsets; the baseline shrinks; `onCallStart` is empty and goes.

Where today's per-call work goes in step 1:

| Plugin | Before `run()` | `onCallStart` | Events | Rendering |
|---|---|---|---|---|
| Iterum | - | tempo and BlockContext (`processor.cpp:216-242`), mode-change detection (`:249-262`) | none | `processMode`, crossfade and gain as `render(0, total)` |
| Disrumpo | `consumePendingState` (`processor.cpp:287`) | latency, tail and the first-block band-count case (`:297-317`), then, when the call has samples, spectrum mixdown, mod-input delay and `modulationEngine_.process` (`:347-398`), the offset, sweep and morph pushes (`:429-659`) | none | the chunk loop (`:664-798`) as `render(0, total)` |
| Ruinae | arp ledger flush (`processor.cpp:299-302`) | tempo cache, `applyParamsToEngine`, BlockContext, the arp operating-mode change (`:311-378`) | at call start, into its own timed queues (`:381-383`) | the arp block and `renderEngineSegments` as `render(0, total)` |
| Innexus | - | `processor.cpp:383-555`: tempo cache, analysis hand-off, responsiveness, source switch, sidechain downmix, feedback mix, `pushSamples` and frame consume, ADSR setters | at call start (`:558`) | `:560` to the end as `render(0, total)` |
| Gradus | - | `applyParamsToEngine` (`processor.cpp:221`), the transport and its sync (`:230-307`) | at call start (`:181-218`) | arp, echoes, event output and audition as `render(0, total)` |
| Membrum | the editor audition queue (`processor.cpp:380-415`) | the coupling matrix when dirty (`:369`) | at their offsets | the pool per slice; the post-voice stage once after `run()`, as today |
| Seraphis | the edit hand-offs | the pre-slice block: pushes, composed effects, bypass machine, tempo (`processor.cpp:1283-1299, 1352-1380, 1498-1537, 3479-3527`) | at their offsets | `renderSlice` |
| Vorago | the latch release (`processor.cpp:368`) | the P-10 block (`:378-389`) | at their offsets | `renderSlice` |
| Profundum | `applyPendingCopy` (`processor.cpp:349`), the latch clear (`:385`) | `applyEndpoints`, `pushParamsToEngine`, `applyPendingRestore`, tempo, gain target (`:389-401`) | at their offsets | the engine slice and the gain |

The five plugins that slice already (Profundum, Vorago, Seraphis, Membrum, Ruinae) take step 1 too: it replaces
their own loop with the shared one. A closing task deletes `BlockStart`, `eventsAtCallStart` and `onCallStart`
from the shared headers.

| Phase | Work | Runs in parallel |
|---|---|---|
| 0 | The guard: promoted probe with its harness fixes and both host models, nine hook files, baselines recorded, lint, CI, CLAUDE.md rule (section 7). `dsp_partition_check.h` (2.21). Innexus voice prepare (BR-062, under R22's assumption), which depends on nothing. | all three |
| 1 | Foundations: (a) `rate_reference.h` with NoiseGenerator and PinkNoiseFilter adopting it + `control_clock.h`; (b) cursor + automation lifted, with the R21 measurement, adopted by Profundum in the same task, then by Vorago; (c) `host_transport.h`, `process_bus.h`, `dispatchMidiEvent`; (d) `block_slicer.h`; (e) smoother, the MonoHandler glide move and the double section (2.12, 2.13); (f) `transport_sync.h` + `MusicalStepClock`. | a, b, c, e, f; d after a, b, c |
| 2 | Shared DSP: ModulationEngine cells (2.14); ArpeggiatorCore and MidiNoteDelay (2.15, after f); partition paths (2.19); reset rule (2.20). Step 1 for all nine plugins. Steps 2 and 3 for the plugins that slice already: Profundum, Vorago (after BR-221), Seraphis, Membrum, then Ruinae (after 2.14 and 2.15). | the four DSP lanes where their touch sets are disjoint; the nine step-1 tasks; Seraphis with Membrum |
| 3 | Whole-block plugins, steps 2 and 3: Gradus (after 2.15), Iterum (after its engines pass 2.21), Disrumpo (after 2.14, with a CPU-lane number before and after), Innexus. | the four plugins |
| 4 | Rate dimension: spectral stages and pad (2.16, 2.17); constants and capacities (2.18). Then each plugin's not-localised findings (section 6) are re-measured. | by header family, and beside phases 2 and 3 only where the touch sets are disjoint |
| 5 | Close: delete the migration switches; every baseline holds only rows that wait for a ruling. | - |

What must not start before what:

- No plugin adopts a shared header before that header's unit tests are green.
- No plugin takes step 3 before every DSP block it renders through passes `checkPartitionInvariant`.
- Vorago's adoption waits for BR-221. Disrumpo's waits for 2.14. Gradus's and Ruinae's arp work wait for 2.11 and
  2.15, and both suites gate every change to `arpeggiator_core`.
- 2.16 waits for `rate_reference.h` and 2.17.
- **Touch sets.** Every task record's `touches` list (the field `tools/audit-fix-tasks.js` validates: file and
  functions) is filled from the Location and Replaces entries of the components the task implements, never
  from memory. Two tasks run at the same time only when they touch different functions; where they would
  touch the same ones the plan gives them an order. The files below are named by two or more of 2.8 to 2.20.
  The list was generated from the Location and Replaces entries of this document, so it is complete for them:

  | File | Named by |
  |---|---|
  | `aether_reverb.h` | 2.16, 2.18 |
  | `arpeggiator_core.h` | 2.11, 2.15, 2.20 |
  | `bbd_delay.h` | 2.18, 2.19 |
  | `character_processor.h` | 2.8, 2.18 |
  | `digital_delay.h` | 2.19, 2.20 |
  | `harmonizer_engine.h` | 2.8, 2.14, 2.16 |
  | `noise_generator.h` | 2.10, 2.18, 2.20 |
  | `oscillator_adapters.h` | 2.16, 2.18 |
  | `pattern_freeze_mode.h` | 2.10, 2.11 |
  | `pitch_shift_processor.h` | 2.8, 2.16 |
  | `plugins/disrumpo/.../processor.cpp` | 2.9, 2.14 |
  | `plugins/gradus/.../processor.cpp` | 2.12, 2.15 |
  | `plugins/innexus/.../processor.cpp` | 2.9, 2.12 |
  | `plugins/seraphis/.../processor.cpp` | 2.9, 2.12, 2.17 |
  | `plugins/vorago/.../processor.cpp` | 2.9, 2.17 |
  | `profundum_engine.h` | 2.8, 2.17 |
  | `ruinae_engine.h` | 2.8, 2.12, 2.14 |
  | `ruinae_voice.h` | 2.8, 2.16 |
  | `vorago_engine.h` | 2.8, 2.16 |
  | `vorago_voice.h` | 2.13, 2.20 |

  `modal_resonator_bank.h` is named by 2.18 alone, yet two tasks touch it: the Innexus voice prepare of phase 0
  (`setDynamicsEnabled`) and the reference-rate opt-in of 2.18. They are ordered, phase 0 first.
- **Reference sound.** Every task that touches a render path compares the 44.1 kHz / 512 render of every
  factory preset of every plugin that consumes its touch set, before and after. A preset that moves beyond the
  render-fingerprint tolerance and is not named in 5.2 stops the task for the user. A preset that is named
  there and moves by more than 2 dB in level or in 24-band distance stops it too. The task record lists what
  moved and by how much, for audition.
- A task held by a ruling (section 5) does not start; its rows stay in the baseline.
- Baseline files are one row per line, sorted, so lanes that close different rows merge without conflict.

## 5. Rulings for the user

"Proceeds" means the plan goes ahead on the stated assumption because the choice is one constant, is already
decided by a bar, or changes no render. "Held" means the named tasks wait and everything else continues.

| # | Question | Options | Recommendation | Until the user answers |
|---|---|---|---|---|
| R1 | On which clock do continuous parameter values reach the DSP? It sets the response of every Continuous change, live or automated: a knob move, an automation point or a MIDI-mapped CC on a Continuous ID is heard at the next tick, up to one cell (11.6 ms) after the block that carries it, wherever that block does not start on a tick. At 44.1 kHz with 512-sample blocks every block starts on a tick and nothing moves; at 48 kHz with 512-sample blocks the cell is 557 samples and almost every block starts off a tick. | (a) The 512-sample reference cell: today's cadence at 44.1 kHz / 512, block-invariant; a ramp is sampled every 11.6 ms. (b) Each plugin's fine grid (32 or 64 samples): at most 1.5 ms late and close to the curve; one push per fine tick while a value moves, so Vorago, Disrumpo, Seraphis, Iterum and Membrum need CPU work first. (c) Per-sample ramps into every setter: most faithful, highest cost. | (a), with pitch bend, mod wheel and pressure on the fine grid as Ruinae has them today. | Proceeds with (a). The clock is one constant per plugin. Existing tests that assert an effect in the call that carries the change: 5.1. |
| R2 | Do the engine grids scale with the sample rate (Ruinae 64, Seraphis 64, Vorago 64, Profundum 32)? | (a) Keep them fixed in samples; convert the per-tick constants the findings name to time. BR-049 (Ruinae's cell-held Morph Position at 689 Hz or 3 kHz) stays open. (b) Scale Ruinae's cell only (a plugin-local engine, two 64-sample arrays and the portamento chunk). (c) Scale all four: 25 headers, `std::array` scratch up to 279, their `static_assert`s. | (a) now; (b) as a measured follow-up. | Proceeds with (a). |
| R3 | Parameters applied raw once per block get a smoother: Iterum output gain; Ruinae master gain, width, spread, oscillator levels, mix position; Innexus master gain; Disrumpo drive and tone; Gradus audition volume and polyphony scale. Which time? Static presets do not change: the smoother is snapped on the first slice and on state load. | (a) 5 ms. (b) 10 ms. (c) 20 ms, the output-gain time of Profundum (`kOutputGainSmoothMs`) and Seraphis (`kParamSmoothMs`). | (c) for output and master gains; (a) for levels and timbre, as Innexus's and Membrum's level smoothers have. | Proceeds; each time is a named constant. |
| R4 | Disrumpo's modulation moves from once per host block to an absolute cell. Audio-driven sources (Env Follower, Transient, Pitch Follower, the sweep envelope) cannot keep today's timing at any cell size, because today they read the block they shape. | (a) 512-sample cell: other routes unchanged at 44.1 kHz / 512; audio-driven routes react up to 11.6 ms later, less the plugin's latency. (b) 64-sample cell: every modulated preset changes, lag at most 1.5 ms, about 8 times the band calls. (c) Free-running sources on 512, audio-driven on 64: least change in sound; presets with audio-driven routes pay the 64-sample call count. | (a). | Proceeds with (a). A finer cell is one constant plus the CPU lane. |
| R5 | Innexus live sidechain: a frame can only load at the sample it is emitted, one hop (11.6 ms) later than the 512 render loads it today. | (a) Load at the emitting sample; no latency. (b) Report one analysis hop of latency and delay the output, keeping today's alignment. | (a). | Proceeds with (a). |
| R6 | Iterum BBD (delay-time LFO, feedback, bandwidth and saturation reach the network once per block: an 86 Hz zipper at 512) and Ping-Pong Synced (bypasses its time smoother). | (a) Per sample: the presets sound as designed; BBD presets with modulation and Ping-Pong Synced under tempo or ratio changes change at 44.1 kHz / 512. (b) Emulate the per-block step on the reference cell with a one-cell control look-ahead: the sound stays, zipper included. | (a); list the affected factory presets for audition. | Held: BR-001, BR-004, BR-005, BR-155. |
| R7 | Iterum Reverse: `setPlaybackMode` runs every block and resets the chunk direction, so Alternating and Random follow the host block. | (a) Make the setter idempotent: the modes alternate as designed; presets using them change. (b) Emulate the reset on the reference cell: today's sound, with the mode still not alternating. | (a). | Held: BR-157. |
| R8 | Ruinae: a finished voice keeps the oscillator phase and envelope levels it had where its last render call ended, so the call cut sets the next note's start. | (a) Reset the voice when it is reused, as a fresh or stolen voice starts: every note on a reused voice starts alike; changes those notes. (b) Retire a voice only at a mod-cell tick: block-invariant, and the 512 render is as today except when an event falls in the retiring cell. | (b), the smaller change; (a) if every note should start alike. | Proceeds with (b). |
| R9 | Profundum's limiter look-ahead is 64 samples at every rate (leaf decision 1): 1.45 ms at 44.1 kHz, 0.33 ms at 192 kHz, and so is the reported latency. | (a) Define it in time, 1.4512 ms: 64, 70, 128, 139, 256, 279 samples; 44.1 kHz unchanged; decision 1 is amended. (b) Keep 64 samples and record the rate dependence as deliberate. | (a): B2 asks for latency equal in ms. | Held: BR-114; the latency row stays in Profundum's baseline. |
| R10 | ConstantTime portamento (Ruinae, Profundum) and Ruinae's self-oscillating filter glide miss their displayed time, by up to 49 % and 20 % between rates and by up to 7 % at 44.1 kHz. | (a) Follow the displayed time at every rate. (b) Reproduce the 44.1 kHz error at the other rates. | (a): B3 judges a quantity in ms against its display. | Proceeds with (a): long glides at 44.1 kHz move by up to 7 %. |
| R11 | Arp humanize with a negative offset (a note earlier than its step) cannot be honoured without look-ahead; today it works only as far as the step sits inside its block. | (a) Clamp at the step; late offsets stay exact. (b) Report latency equal to the maximum humanize (20 ms). (c) Shift the window positive, 0 to twice the maximum: the spread stays, every note is later on average. | (a): no latency. | Proceeds with (a). |
| R12 | Membrum documents 48 kHz as its level, grid and excitation reference; B3 names 44.1 kHz where nothing defines one. | (a) Keep 48 kHz for Membrum; the shared opt-ins take the reference as an argument and Innexus, Ruinae and Vorago pass 44.1 kHz. The snare-wire calibration (BR-086) then leaves 48 kHz as it is and lowers the 44.1 kHz buzz by about 0.4 dB. (b) Move Membrum to 44.1 kHz: its 48 kHz kit voicing and `test_kit_rate_invariance` anchors change. | (a): a documented reference exists. | Proceeds with (a). |
| R13 | Two documented rules tie behaviour to the host block: Vorago's P-10 (pushes once per `process()`) and Seraphis's one-block lag of the macro-composed effects targets. | (a) Rewrite both on the reference cell: pushes where a value is delivered; the lag is one cell, including the first after activation. Identical at 44.1 kHz / 512. (b) As (a), and remove Seraphis's lag: the send and the wander engage at once; the first 11.6 ms and automated macro timing change. | (a). | Proceeds with (a). |
| R14 | Stages with an FFT fixed in samples (Iterum Spectral; the spectral delay in Ruinae and Seraphis; Aether, Cavern, smear, atmosphere; Ruinae's voice FFTs; the phase-vocoder harmonizer; Disrumpo Spectral). Two parts. Size: scale with the rate and pad the latency to equal ms, or leave. Echo: the spectral delay's first echo is one FFT late (11.6 to 93 ms at 44.1 kHz) against its displayed time. | Size: (a) scale and pad: 44.1 kHz unchanged; latency in samples rises from 48 kHz up. (b) Leave and document. Echo: (c) keep the 44.1 kHz lateness, in ms, at every rate. (d) Subtract the stage's latency from the delay: the echo lands on the displayed time; every spectral-delay preset changes at 44.1 kHz. (e) Report the latency and delay the dry path: on time against the dry signal, with host latency. | (a) and (c). B3 read strictly asks for (d); it is the user's call because the presets were voiced with the lateness. | Proceeds with (a) and (c). |
| R15 | A tempo ramp inside a host block (BR-110): VST3 carries one tempo per block. | (a) Nothing more: the block's tempo applies from its first sample, and ppq-locked clocks stay exact. (b) Interpolate between block-start tempos. | (a): the input itself differs between block sizes, and the probe cuts blocks at tempo changes. | Proceeds with (a). |
| R16 | Order when parameter points, a note and a pedal point share one sample. | (a) Stepped parameters and triggers, then continuous values, then notes in list order, then the pedal. (b) Notes, then all parameters. | (a): it is today's order for points at offset 0 (Profundum reads Edit Target before the values it addresses, `processor.cpp:777-788`), and a note starts with the patch change that arrives with it. | Proceeds with (a). |
| R17 | Does `ArpeggiatorCore::prepare()` clear the Dice overlays? A fresh instance has none; a live one keeps them today. | (a) Clear: a re-setup equals a fresh instance in every case. (b) Keep: a Dice roll survives a buffer-size change; the reconfigure scenarios roll no dice. | (b): a roll is a performance gesture, and no control or interaction is removed. | Proceeds with (b). |
| R18 | Gradus test GMF-015 pins "a key pressed and released inside one block is dropped" as a documented tradeoff. | (a) Invert it: a key pressed at offset 10 and released at 300 arps when a step falls between. (b) Delete it and rely on the probe. | (a): B1 already decides the behaviour; a named test stays. | Proceeds with (a). |
| R19 | Three Innexus defects whose fix changes 44.1 kHz renders. BR-060: with the Bow exciter and ADSR Amount above 0 the envelope runs at double speed. BR-130: the first note after every activation plays default levels, not the loaded ones. BR-191: the freeze, source and anti-click crossfades fade from one captured sample, a DC level. | (a) Fix all three. (b) Keep. | (a). B3 decides BR-060 (an envelope time is judged against its display); BR-130 and BR-191 are defects no bar forces. | BR-060 proceeds. Held: BR-130, BR-191. |
| R20 | A fresh instance's first block is part of the reference, and in Ruinae it glides: the delay and mix smoothers start from construction values (`ruinae_effects_chain.h:176-185`), and the harmonizer's first enable glides from unison because the enable is applied before the intervals (BR-176, `processor_params.cpp:787-806`). A re-prepared instance does neither (BR-179). | (a) Keep the fresh render: a re-prepared instance returns to construction values and glides as a fresh one does (2.20). No render changes. (b) Start both on the state's values: no glide after a load or a re-prepare; the first 20 to 50 ms of every fresh render of an affected preset change. | (a) for this plan: B4 is met and nothing changes. (b) is the better instrument and is one task per plugin when the user wants it. | Proceeds with (a). `snapToParameters` carries only snaps that exist today or belong to a new smoother. |
| R21 | Which curve do the points of a Continuous automation queue define across two calls? | (a) Hold until the first point of a call, linear between the points of one call: exact for a lone step and for a host that puts a knot on both edges of every block; a host that sends one knot per block gets a staircase cut by its block. (b) Linear from the previous call's last value to the first point, the reading of the SDK's own helper (`sampleaccurate.h:262-279`): exact for both kinds of host; a step sent as one lone point after offset 0 is a ramp from the start of its call, as the SDK defines it. | (b). Controller points (bend, wheel, pressure) are steps under either answer. | Proceeds with (b). The convention is one constant; `test_block_automation.cpp` and the probe measure both conventions against both host models (section 7), and the numbers go into the report. |
| R22 | Innexus never prepares its voices' ModalResonatorBank (BR-062). Preparing it fixes the tuning at every rate other than 44.1 kHz (+1347 cents at 96 kHz today). It also switches on, at 44.1 kHz, behaviour the factory presets were voiced without: 2 ms coefficient smoothing, the transient and energy followers and the 10 ms mallet choke (`modal_resonator_bank.h:277-281, 1080-1098`; `innexus_voice.h:69, 154-157`). | (a) Prepare fully: the designed behaviour at every rate; physical-model presets change at 44.1 kHz. (b) Prepare for the rate only and keep those coefficients at their unprepared values: 44.1 kHz unchanged, the choke stays off. | (a), after an audition of the physical-model presets: an unprepared object is a defect, not a voicing. | Proceeds with (b), which fixes the tuning now and changes no 44.1 kHz render; (a) is then one switch. |
| R23 | Innexus Body Size and Body Material never reach the body resonator (BR-059): `process()` is called per sample and only `processBlock()` advances their smoothers. | (a) Fix: the stored values start to act; a preset whose Size or Material is not the default changes. (b) Fix, and load older states with both at their defaults, the sound they had; factory presets are regenerated the same way. The knobs then work from the default. (c) Leave them inert. | (b): the controls work and no existing preset or project changes its sound. | Held: BR-059. |
| R24 | Innexus skips its modulators, evolution engine and smoothers while no voice sounds (BR-057), so their phase at the next note depends on the block cut. | (a) Let them run through silence: the phase at a note follows absolute time; every preset with a modulator or evolution renders another phase after a silence. (b) Stop them at the first cell tick after the last voice ends and resume at the note: today's behaviour made block-invariant, identical at 44.1 kHz / 512. | (b). | Proceeds with (b). |
| R25 | Innexus's live-analysis noise gate decides on the RMS of each host block (BR-053). | (a) A follower with attack and release in ms: a new gate response at every block size. (b) The RMS of each analysis hop, decided on the hop clock: identical at 44.1 kHz / 512, where the block is the hop. | (b). | Proceeds with (b). |
| R26 | Three Disrumpo shapers get a quantity defined in Hz wrong when their band is clocked above the host rate, also at a 44.1 kHz host: Fractal above its 192 kHz clamp in an 8x lane (BR-022), Spectral's bin map in any oversampled lane (BR-027), the frequency shifter's 90-degree band (BR-235). | (a) Correct them: Experimental / All Types Morph and Morph / Spectral Morph change at 44.1 kHz; no factory preset clocks Aliasing above 1x. (b) Hold the three findings. | (a): B3 judges a quantity in Hz against its definition. | Proceeds with (a); the two presets are listed for audition. |
| R27 | Innexus plays a residual analysed at another rate than the host transposed by the rate ratio and gated at the frame rate (BR-064, BR-065, BR-187, BR-188), also a 48 kHz file at a 44.1 kHz host. | (a) Correct it at every pair of rates: such projects change at 44.1 kHz; no factory preset carries an analysis. (b) Correct it only where the host is above 44.1 kHz. | (a): the analysed file defines the spectrum in Hz (B3). | Proceeds with (a). |

### 5.1 Existing tests that assert an effect in the call that carries the change (R1)

With tick-only delivery a Continuous value sent in a block that starts off a cell tick reaches the DSP at the
next tick, in that call or the next. Suites that run at 44.1 kHz with 512-sample blocks from activation never
see it. The others do: the Seraphis, Vorago and Profundum suites run at 48 kHz with 512-sample blocks (cell 557),
many of Disrumpo's cases run at 48 kHz, and Membrum's run at 44.1 and 48 kHz with blocks of 256, 128 and 64.

A text scan of each plugin's tests for cases that send a parameter after audio has started (the fixtures'
`setParam*`, `addPoint`, `addParameterData` calls after a render call) gives the size of the class. It
over-counts cases that only check a long-run effect and misses fixtures with other helper names, so it is a
starting list, not the list. The list for a plugin is the set of existing cases that turn red when its step 3
switches the policies on; the task record names them before one is edited.

| Plugin | Usual rate / block of its suite | Cases that send a parameter after audio started (scan) | Named cases |
|---|---|---|---|
| Iterum | 44.1 and 48 kHz / 64 to 512 | not matched by the scan (other helper names) | found by its step 3 |
| Disrumpo | 44.1 and 48 kHz / 512 | 49 | "Parameter steps during playback keep the jump ratio at most 1.3" (`tests/integration/processor_automation_test.cpp:96`); "Same-type morph applies a new mod offset within the block it arrives" (`oversampling_performance_tests.cpp`) |
| Ruinae | 44.1 kHz / 512 | 26 | none expected: blocks start on ticks |
| Innexus | 44.1 kHz / 512 | 54 | "M4 Responsiveness: change takes effect within one process block (FR-031)" (`tests/integration/musical_control_tests.cpp:1205`) |
| Gradus | 44.1 kHz / 512 | not matched by the scan | found by its step 3 |
| Membrum | 48 and 44.1 kHz / 256, 128, 64 | 7 | found by its step 3 |
| Seraphis | 48 kHz / 512 | 26 | `Seraphis_ParameterPush_IsOnChangeOnly`, "Effects push cadence" (`tests/integration/param_cadence_test.cpp:477, 1376`) |
| Vorago | 48 kHz / 512 | 5 | `Vorago_MacroPushOncePerProcess` (`tests/integration/param_surface_test.cpp:564-588`: exactly one macro push per call), `Vorago_EveryRouteReachesTheChain` (`:1352`) |
| Profundum | 48 kHz / 512 | 8 | `Profundum_EveryParamReachesEngine` (`tests/integration/param_wiring_test.cpp:439`), `Profundum_ParamFlowReachesEngine` (`tests/integration/param_flow_test.cpp:155`) |

The ruling for each kind of case:

| Kind of case | Ruling |
|---|---|
| Sets a Continuous value and reads a getter or the audio of the same call | Rewritten: it renders on to the delivery tick and then asserts. `tests/test_helpers/block_rate_probe.h` gains `samplesToNextReferenceCell(sampleRate, samplesSinceActivation)` so no test hard-codes the cell. What the test protects (the value reaches the DSP, with the right taper) stays asserted. |
| Sets an ID with `stepCount > 0` (list, toggle, mode, trigger, pedal) | Not rewritten. Discrete, Trigger and Pedal are delivered at their offset; a red case is a defect in the adoption. |
| Sends pitch bend, mod wheel or pressure | Controller: the effect is due at the next fine tick. A case that already allows one engine cell (Ruinae) is unchanged; one that asserted the block start (Profundum `midi_mapping_test.cpp`, Vorago channel pressure) allows one fine tick. |
| Pins "once per `process()`" (a push counter, a cadence) | Rewritten to the new rule with R13: once per position with a delivery, never at a bare block start. |
| A timing case that sends one point per block (`*_perf_test.cpp`, `processor_cpu_test.cpp`) | Not rewritten and the budget is not relaxed: the plugin now pushes per cell (86 a second) where the 48 kHz host pushed per block (94 a second). Measured alone in the CPU lane. |
| Any case | No ID is moved to Discrete or Controller to keep a test green. The class follows `stepCount` and the MIDI mapping, and the block-rate test checks it. |

`Seraphis_GrowthNoteInParameterBlockSounds` needs no edit (section 3).

### 5.2 Everything that changes a 44.1 kHz / 512 render

| Change | Findings | Where it is heard | Ruling | State |
|---|---|---|---|---|
| Continuous values sampled on the cell; a live change up to one cell later off a tick | BR-002, BR-003, BR-018, BR-031, BR-080, BR-089, BR-101, BR-108, BR-185, BR-211 | every plugin, under automation and live edits; static presets unchanged | R1, R21 | proceeds |
| Raw per-block gains and levels get a smoother | BR-002, BR-032, BR-056, BR-197 | Iterum, Ruinae, Innexus, Disrumpo, Gradus, under automation | R3 | proceeds |
| Audio-driven modulation reacts up to one cell later | BR-014, BR-017, BR-121 | Disrumpo presets with Env Follower, Transient or Pitch Follower routes or the sweep envelope | R4 | proceeds |
| A live sidechain frame loads one hop later | BR-050, BR-051 | Innexus with a sidechain | R5 | proceeds |
| BBD and Ping-Pong Synced per sample | BR-001, BR-004, BR-005, BR-155 | Iterum BBD presets with modulation; Ping-Pong Synced | R6 | held |
| Reverse Alternating and Random alternate | BR-157 | Iterum Reverse presets in those modes | R7 | held |
| A voice retires at a cell tick | BR-246 | Ruinae, when an event falls in the retiring cell | R8 | proceeds |
| Glides reach their displayed time | BR-247, BR-248 | Ruinae and Profundum long glides, up to 7 % | R10 | proceeds |
| Arp keys at their offsets; step edges within one sample; late strum and humanize cross a block end | BR-070, BR-071, BR-078, BR-172 | Gradus; Ruinae's arp | B1; R11, R18 | proceeds |
| Bow envelope at its displayed speed | BR-060 | Innexus, Bow exciter with ADSR Amount above 0 | R19 | proceeds |
| First note after activation; two-signal crossfades | BR-130, BR-191 | Innexus | R19 | held |
| A fresh instance's first block | BR-176 (order), BR-179 | Ruinae delay, mix and harmonizer | R20 | kept as today under (a) |
| Modal bank smoothing, followers and choke | BR-062 | Innexus physical-model presets | R22 | kept as today under (b) |
| Body Size and Body Material act | BR-059 | Innexus presets whose Size or Material is not the default | R23 | held |
| Modulators and evolution through silence | BR-057 | Innexus | R24 | as today at 512 under (b) |
| The noise gate per analysis hop | BR-053 | Innexus with a sidechain | R25 | as today at 512 under (b) |
| Shapers clocked above the host rate get their Hz right | BR-022, BR-027, BR-235 | Disrumpo: Experimental / All Types Morph, Morph / Spectral Morph | R26 | proceeds |
| AllpassResonant damping | BR-024 | nothing at 44.1 kHz: the reference follows the clock factor (2.18) | none | proceeds |
| Residual of a file analysed at another rate | BR-064, BR-065, BR-187, BR-188 | Innexus projects with such a file; no factory preset | R27 | proceeds |
| Snare-wire level, about 0.4 dB lower | BR-086 | Membrum kits with Snare Buzz | R12 | proceeds |
| Noise keeps level and spectrum, other sample values | BR-159 | Iterum tape hiss and BBD clock noise; Ruinae's tape and digital delay; Membrum's noise burst | none: inside every bar | proceeds |
| Quietest steal choice; wire-noise sample sequence | BR-081, BR-082, BR-205 | Membrum | none: section 6 | proceeds |
| Macro-composed effects lag one cell | BR-092, BR-212 | Seraphis; the same as today at 512 | R13 | proceeds |
| Spectral delay's first echo | BR-010, BR-048, BR-098, BR-215 | nothing at 44.1 kHz under (c) | R14 | proceeds |

A change that is not in this table is not accepted by a task: the reference-sound rule of section 4 stops it.

## 6. Stays plugin-local

"Not localised" means the probe measured the deviation and no stage is named yet; the task is the measurement,
and the fix goes where the cause is found.

| Finding | Plugin | Why no shared component fits |
|---|---|---|
| BR-029 | ruinae | The arp pitch as a modulation source (External0) exists only in Ruinae; it is applied at the NoteOn's offset inside Ruinae's arp sub-slice. |
| BR-039 | ruinae | Pre-warm end and line-clear points belong to RuinaeEffectsChain; `processChunk` splits at the exact sample. |
| BR-053 | innexus | The noise gate exists only in Innexus's analysis pipeline; it decides on the RMS of each analysis hop, on the hop clock (R25). |
| BR-057 | innexus | The silent early return is Innexus's; its modulators, evolution engine and smoothers stop at the first cell tick after the last voice ends and resume at the note, through a closed-form `advance(n)` (R24). |
| BR-060 | innexus | One loop advances the ADSR twice in the Bow branch (R19). |
| BR-062 | innexus | `setActive` prepares voice members one by one and never calls `ModalResonatorBank::prepare`; only Innexus owns `InnexusVoice`. First task of the plan; what it switches on at 44.1 kHz is R22. |
| BR-063 | innexus | Fixed-sample analysis windows in an Innexus-only pipeline; the existing halfband decimator goes in front, by 1, 2 or 4. |
| BR-066 | innexus | Frame-counted dynamics in `harmonic_physics.h` and the live pipeline; closed by BR-063's decimation and a `prepare(sampleRate, hop)` that derives its coefficients. |
| BR-067 | innexus | `RandomWalk` exists only in `plugins/innexus/src/dsp/evolution_engine.h`; its step scales with `sqrt(fs / 44100)`. |
| BR-081 | membrum | The per-call peak behind Quietest stealing exists only in Membrum's VoicePool; a per-sample follower in voice time replaces it. |
| BR-082 | membrum | Receiver RNG, coupling limiter and idle-hold skip are Membrum's; their state is keyed to absolute time. |
| BR-083 | membrum | DrumVoice's safety-net retirement; cut in voice time as `autoReleaseChunk` already is. |
| BR-084 | membrum | The kit-fade and limiter-reset counters live in Membrum's processor; they count per sample. |
| BR-086 | membrum | The snare-wire level uses Membrum's own `LevelCalibration::rateGain`, whose reference is 48 kHz: 48 kHz stays and 44.1 kHz moves by about 0.4 dB (R12). |
| BR-093 | seraphis | The send's bypass / drain machine and its 512-sample accumulator exist only in Seraphis; evaluated on the cell tick, with the chunk grid anchored to absolute multiples. |
| BR-094 | seraphis | The wander's two advance paths are in Seraphis's processor; both move onto the engine clock's ticks. |
| BR-106 | vorago | The noise-bus decorrelator all-pass pair exists only in VoragoVoice; it is re-derived in `prepare()` from its 44.1 kHz break frequencies. |
| BR-129 | innexus | `setState` re-prepares DSP on the message thread; a pending-state hand-off consumed at the top of `process()`, as Disrumpo's `consumePendingState`. |
| BR-132 | iterum | The mode-crossfade state exists only in Iterum's processor; `setActive(true)` re-syncs it with the lines `setupProcessing` runs (`processor.cpp:81-83, 129-132`). |
| BR-162 | iterum | Not localised (Shimmer, Ping-Pong, Reverse after a re-configuration); `checkResetEqualsFresh` per engine names the cause. |
| BR-167 | iterum | Not localised (shimmer pitch 3.5 to 5.8 cents, tail 240 ms); PitchShiftProcessor is measured alone first. |
| BR-174 | ruinae | The same cause and fix as BR-029. |
| BR-175 | ruinae | The modulation-to-arp destinations exist only in Ruinae; read per engine cell in `onControlTick`. |
| BR-177 | ruinae | Not localised; the verifier names BR-246 as the cause; re-measured after it. |
| BR-178 | ruinae | Not localised; expected to close with BR-246 and the MusicalStepClock; re-measured. |
| BR-181 | ruinae | Not localised (12.5 to 16 kHz roll-off at 44.1 and 48 kHz); per-stage measurement, then a ruling if the 44.1 kHz response would change. |
| BR-182 | ruinae | Not localised (Xenoform +22 dB at 192 kHz, Glass_Automaton -5 dB at 48 kHz); the two presets are bisected by section. |
| BR-183 | ruinae | Not localised (granular, wavefolder, comb, phaser drift); re-measured after 2.18, then per type. |
| BR-190 | innexus | Not localised (physical-model pitch at 48 kHz, envelope times); re-measured after BR-062, BR-189 and the event offsets. |
| BR-191 | innexus | The freeze, source and anti-click crossfades fade from one captured sample; two-signal crossfades in Innexus's process code (R19, held). |
| BR-192 | innexus | Engine members a fresh instance does not have (evolution phase, rebuild counter, live frames, allocator, tempo); reset in `setActive(true)`. |
| BR-200 | gradus | Not localised (audition level and spectrum by rate); re-measured after the event and audition fixes. |
| BR-205 | membrum | The snare-wire noise start point is in Membrum's `pad_receivers.h`. |
| BR-206 | membrum | Not localised; VoicePool retirement and the allocator hand-off are Membrum's. |
| BR-207 | membrum | Not localised (-50 to -73 dB residuals); it becomes part of 2.19 only if ModalResonatorBank's per-call coefficient smoothing proves to be the cause. |
| BR-209 | membrum | Not localised; the Friction and Clap exciters are Membrum's. |
| BR-221 | vorago | `VoragoEngine::setSmearAmount` overwrites the fog fold its control step owns; VoragoEngine is Vorago's. Prerequisite of Vorago's adoption. |
| BR-223 | vorago | Not localised (level and spectrum at every other rate); per-stage probe after 2.16 and 2.18. |
| BR-224 | vorago | Not localised (live re-configuration after automation, -62 to -78 dB); the processor and engine trackers are compared. |
| BR-228 | profundum | Not localised (preset spectrum at 96 and 192 kHz; `oversampled_residual_path.h` is the suspect); a stage-seam probe first. |
| BR-230 | profundum | Not localised (the drop's second onset 1.5 ms late at 176.4 and 192 kHz). |
| BR-234 | disrumpo | No defect of its own: a mapping of rate rows to BR-021, BR-022, BR-023, BR-024 and BR-117; closed by re-running Disrumpo's type rows. |
| BR-236 | disrumpo | Not localised (Tape_Warmth residual by rate); bands are soloed, then AllpassSaturator if confirmed. |
| BR-237 | disrumpo | Not localised (Ring Saturation, Feedback release by rate). |
| BR-242 | profundum | An attribution task inside Profundum's engine (a stage-by-stage rate table); no shared stage is implicated until it names one. |
| BR-244 | profundum | The restore hand-off order exists only in Profundum; it is consumed before the block's parameter points. |
| BR-246 | ruinae | An idle RuinaeVoice's frozen state depends on where the call ended; RuinaeVoice is Ruinae's (R8). |
| BR-130 | innexus | Only Innexus snaps parameter smoothers to literal defaults in `setActive(true)` (`processor.cpp:192-200`); the snap takes the stored parameters instead (R19, held). |
| BR-176 (order) | ruinae | `setHarmonizerEnabled` runs before the intervals are set, in Ruinae's `processor_params.cpp:787-806`, so the first enable glides from unison; kept under R20 (a). The per-call smoother half of BR-176 is 2.8. |

## 7. The permanent guard

**The header.** `specs/block-rate-audit/probes/block_rate_probe.h.txt` becomes
`tests/test_helpers/block_rate_probe.h`. Its five measuring functions (`runBlockNullChecks`, `runEventOutChecks`,
`runContractChecks`, `runRateChecks`, `runReconfigureStateChecks`) stay as they are and still write their CSV
rows. One entry function is added on top, the only one a plugin's tests call:

```cpp
Krate::TestSupport::checkBlockRateInvariance(hooks, {.check = BlockRateCheck::BlockNull,
                                                     .scenarios = {scenario("automation")},
                                                     .name = "null-automation-0", .slice = {0, 2}});
```

It runs the group, then compares the rows with the plugin's baseline:

| Row | Result |
|---|---|
| `bad` or `error`, not in the baseline | the test fails and prints the row |
| in the baseline, now `ok` (inside half its bar, the probe's own `ok` band) | the test fails: a stale entry, remove the line |
| in the baseline, but no row of this case has that key | the test fails: stale |
| in the baseline, still `bad` or `suspicious` | allowed, counted in the test's output |
| `suspicious`, not in the baseline | allowed: it is inside the bar |

**Harness changes that ride with the promotion.** The findings' fixes: three more reconfigure moves (an
activate-only cycle, `setState` between setup and activation, keys held across a deactivation; BR-133); the fresh
reference loads the state the live instance loads (BR-229); onsets relative to the event and a mask for
volatile state bytes (BR-194); an envelope window of at least two periods (BR-217); the echo search starts from
the scenario's delay (BR-170, BR-218); a strength floor for modulation rates and stochastic flags (BR-204,
BR-219, BR-226, BR-210); full-length comparison at blocks of 1 and 2 (BR-227); a tail marked n/a past the
render (BR-225); pitch windows per type (BR-231, BR-233); and the hook corrections BR-171, BR-184, BR-202,
BR-203. Four rules from this design:

- *Two host models for a ramp on a Continuous ID* (`ProbeHostModel`): `BlockEdgeKnots`, today's (a knot at the
  start and at the last sample of every block the ramp covers), and `OneKnotPerBlock` (one knot per covered
  block at its last sample, plus the ramp's two ends). Every automation scenario runs under both; the rows of
  the second carry `@one-knot` in their config. Under ruling R21 (b) both must null. If the user rules (a), the
  `@one-knot` rows are reported and never gated.
- *A step on a Continuous ID* at an offset above 0 is sent as two points, the held value one sample earlier and
  then the new value, so it is the same curve in every plan and under either convention.
- *A MIDI controller* is one lone point per message. The harness refuses a ramp on a Controller ID and on a
  parameter with `stepCount > 0`, and checks each plugin's `policyOf` against its controller.
- *The declared maximum.* The block-null group renders the 512 plan with declared maxima of 512 and of 8192
  and requires the two to null. That is what catches a cap or a buffer taken from `ProcessSetup`.

`samplesToNextReferenceCell(sampleRate, samplesSinceActivation)` is exported for the plugin suites (5.1).

**The baseline.** `plugins/<plugin>/tests/block_rate_baseline.txt`: one row key per line,
`<case>|<scenario>|<check>|<config>|<metric>`, sorted, comments with `#`. A line may end in ` @windows`,
` @linux` or ` @macos` when the row fails on that system only. It is recorded once, after the harness changes,
from the rows that fail then; `BLOCK_RATE_BASELINE=shrink` rewrites a file by removing stale lines and never
adds one. Today's unpromoted rows give the order of size (bad and error rows; block-null bad rows in brackets):
iterum 894 (296), disrumpo 2078 (583), ruinae 2040 (256), innexus 1722 (621), gradus 1163 (423), membrum 351
(86), seraphis 702 (128), vorago 1016 (218), profundum 518 (48). The harness findings above will remove part
of them before the first recording.

**The test cases.** Each plugin's `tests/unit/block_rate_test.cpp` keeps its hook file's scenarios and split.
Cases are named `<Plugin>_BlockRate_<group>_<k>` and tagged `[block-rate]` with the plugin's own tag. Per push:
block-null, event-out (Gradus, Ruinae's arp), contract (B4, never `[long]`), reconfigure and state for the
scenario matrix, and the rate check at 48 and 192 kHz. Tagged `[long]`, nightly: the factory-preset sweeps
(block-null and rate) and the remaining rates. Cases are split with `ProbeSlice` until each fits a gate shard;
none carries a wall-clock bar. Runs go through `tools/run-gate.js` like every other suite.

**The lint.** `tools/lint-block-rate-probe.js`, shaped like `tools/lint-process-allocation-probe.js` (the same
`codeOnly`, `codeOnlyCmake`, `pluginsOf` and temp-directory `--self-test`). For every directory under `plugins/`
except `shared` it requires:

1. a `.cpp` under the plugin's `tests/` that calls `checkBlockRateInvariance(` in code, registered in a
   `CMakeLists.txt` of the plugin;
2. `tests/block_rate_baseline.txt`, sorted, without duplicates, whose line count equals the plugin's entry in
   `tools/lint-block-rate-probe-baseline.json`. The entry only goes down: more lines than recorded is a new
   failing row, fewer is a ratchet that was not lowered in the same change;
3. no read of a host block outside the shared layer: `getPoint(`, `getEvent(`, `getEventCount(` and
   `processContext` in `plugins/<plugin>/src` must be listed in the same ratchet file, which starts with today's
   sites (the nine readers, five splitters and seven transport blocks) and loses each as its plugin adopts;
4. no `AutomationPolicy::BlockStart`, `eventsAtCallStart` or `onCallStart` in a plugin whose baseline has no
   block-null row left;
5. `maxSlice` is set from a `constexpr` of the plugin: an initialiser that names `maxSamplesPerBlock`, or a
   member assigned from it, fails.

**CI and the commit gate.** In `.github/workflows/ci.yml`, after the "Audio-thread allocation lints" step
(lines 246-251):

```yaml
      - name: Block-size and sample-rate probe lint (probe present, baselines only shrink)
        run: |
          node tools/lint-block-rate-probe.js --self-test
          node tools/lint-block-rate-probe.js
```

In `tools/hooks/guard-ci-gates.js`, after the allocation-lint entries (lines 61-64):

```js
    { script: 'lint-block-rate-probe.js', args: ['--self-test'], what: 'block-rate probe lint self-test' },
    { script: 'lint-block-rate-probe.js', what: 'plugin whose tests do not run the block-size / sample-rate probe, a grown or stale block-rate baseline, or a host-block read outside plugins/shared/src/processor' },
```

**The rule in the root `CLAUDE.md`**, under "Critical Rules", after the allocation rule:

> ### Every Plugin Renders the Same at Every Block Size and Sample Rate
>
> **`process()` output does not depend on how the host cuts its blocks, and a plugin does the same thing in
> physical units from 44.1 to 192 kHz** (user rulings B1 to B4, 2026-12-02; `specs/block-rate-audit/`).
>
> - Host blocks go through `Krate::Plugins::HostBlockSlicer` (`plugins/shared/src/processor/block_slicer.h`).
>   A plugin never reads `IParamValueQueue`, `IEventList` or `ProcessContext` itself, and never does work "once
>   per `process()`". Its slice cap is a `constexpr`, never the host's `maxSamplesPerBlock`.
> - Control-rate work runs on a `Krate::DSP::ControlClock` (`core/control_clock.h`) whose phase survives the call.
> - A constant voiced in samples or per sample is derived in `prepare()` through `core/rate_reference.h`; 44.1 kHz
>   is the reference and keeps its value by a branch.
> - Shared DSP blocks pass `checkPartitionInvariant` and `checkResetEqualsFresh`
>   (`tests/test_helpers/dsp_partition_check.h`) in their own layer's tests.
> - Each plugin's tests call `Krate::TestSupport::checkBlockRateInvariance`
>   (`tests/test_helpers/block_rate_probe.h`); `tests/block_rate_baseline.txt` lists the rows that still fail and
>   only shrinks: an unlisted failing row fails, and so does a listed row that now passes.
> - Gated in CI and the commit gate by `tools/lint-block-rate-probe.js` (with `--self-test`), which walks every
>   `plugins/` directory, so a new plugin is checked from its first push.

Each plugin's leaf `CLAUDE.md` names its block-rate test beside its allocation test, and the scaffold of a new
plugin starts with an empty baseline.
