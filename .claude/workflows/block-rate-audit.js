export const meta = {
  name: 'block-rate-audit',
  description: 'Audit of every plugin across host block sizes and sample rates: a shared measurement probe (block-size null test at 1..8192 samples and varying sizes, six sample rates 44.1..192 kHz against the 44.1 kHz reference, live re-configuration, state across rates, zero-length blocks) driven through each plugin by its own hook file, a pluginval rate x block matrix, per-plugin and cross-cutting static finders, 3-lens adversarial verification, a completeness critic round, a judged shared-code design, then a report + a shared-code-first fix plan (one brief per task) under specs/block-rate-audit/',
  whenToUse: 'When you want to know whether every plugin works correctly at every host buffer size and sample rate, and want the fixes planned on shared code. Ends in specs/block-rate-audit/report.md (every finding with verdict and evidence, the rate x block tables per plugin), shared-design.md (the shared components every plugin adopts and the refactor each plugin needs), fix-plan.md and tasks/T<phase>.<n>.md (one brief per task; .claude/workflows/block-rate-fix.js executes them). Bars (user rulings 2026-12-02): block-size null test at -80 dB against the 512-sample render; rates 44.1, 48, 88.2, 96, 176.4, 192 kHz; 44.1 kHz is the voicing reference; the plan ends with a permanent shared probe and a CI lint. args: { date: "YYYY-MM-DD" (required for the report header), plugins?: ["iterum", ...] (default: all nine), skip?: { build?, probes?, pluginval? }, extra_focus?: "free text the finders must also hunt" }. BEFORE LAUNCHING: the lane builds the plugin bundle targets, which install into the system VST3 folder, so ask the user to unload every Krate plugin from any running host (or pass skip.pluginval). Nothing commits; the probe files are temporary and the tree is left clean (a killed run: delete tests/test_helpers/block_rate_probe.h and plugins/*/tests/audit/, restore plugins/*/tests/CMakeLists.txt).',
  phases: [
    { title: 'Measure', detail: 'ONE serial lane, capped: the shared probe header proven on a pilot plugin, one hook file per plugin (written in parallel, no builds), one build -m:2, one sharded probe run --share 4, the pluginval rate x block matrix, cleanup', model: 'opus' },
    { title: 'Understand', detail: 'one reader per plugin + four shared-code readers answer the same eleven concerns, so the plugins line up side by side', model: 'sonnet' },
    { title: 'Find', detail: 'a block-size finder and a sample-rate finder per plugin, nine cross-cutting finders, one measurement interpreter per plugin', model: 'opus' },
    { title: 'Verify', detail: 'three independent skeptics per finding: correctness, context, impact', model: 'opus' },
    { title: 'Critique', detail: 'completeness critic: uncovered areas, weak refutations, follow-up finders', model: 'fable' },
    { title: 'Design', detail: 'three shared-code architectures from different angles, three judges, one synthesis, one adversarial challenge: shared-design.md', model: 'fable' },
    { title: 'Synthesize', detail: 'report.md + fix-plan.md written as parallel part files, one brief per fix task with its touches, joined, id-checked and validated with tools/audit-fix-tasks.js', model: 'fable' },
  ],
}

// ---------------------------------------------------------------------------
// Args
// ---------------------------------------------------------------------------
const A = (args && typeof args === 'object') ? args : {}
const DATE = A.date || 'undated'
const SKIP = A.skip || {}
const EXTRA_FOCUS = A.extra_focus || ''
const OUT_DIR = 'specs/block-rate-audit'
const LOG_DIR = 'f:/tmp/block-rate-audit'
const CMAKE = '"/c/Program Files/CMake/bin/cmake.exe"'
const BUILD_DIR = 'build/windows-x64-release'
const PROBE_HEADER = 'tests/test_helpers/block_rate_probe.h'
const PROBE_FILTER = "'[block-rate-probe]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]'"
const BLOCKS = [1, 2, 16, 32, 64, 128, 256, 1024, 2048, 4096, 8192, 100, 127, 441, 480, 1000, 1021]
const RATES = [44100, 48000, 88200, 96000, 176400, 192000]
let laneDone = false // set when the measurement lane finishes; verification runs throttled until then

// The plugin roster. plugins/ on disk is the truth: a reader checks this table against it and reports a plugin it lacks.
const ROSTER = [
  { key: 'iterum', name: 'Iterum', kind: 'effect', exe: 'plugin_tests', also: 'approval_tests (golden-output approvals)', facts: 'delay effect, stereo in and out, ten delay modes; about 101 factory presets' },
  { key: 'disrumpo', name: 'Disrumpo', kind: 'effect', exe: 'disrumpo_tests', also: '', facts: 'multi-band morphing distortion effect; its oversampling factor can switch inside process(); about 120 factory presets' },
  { key: 'ruinae', name: 'Ruinae', kind: 'instrument', exe: 'ruinae_tests', also: '', facts: 'chaos / spectral hybrid synthesizer with an arpeggiator (the engine Gradus shares), a mod matrix and effects; it has the ONLY existing block-size test, plugins/ruinae/tests/integration/block_size_invariance_test.cpp ("Render is block-size invariant"); about 168 factory presets' },
  { key: 'innexus', name: 'Innexus', kind: 'instrument', exe: 'innexus_tests', also: '', facts: 'harmonic analysis / resynthesis instrument: MIDI in, stereo out, a stereo aux "Sidechain" input analysed on the audio thread, a sample-analysis thread; a factory preset (about 54) is a parameter set that makes no sound until a sample analysis or a sidechain signal is supplied (the tests inject an analysis: plugins/innexus/tests/integration/innexus_processor_tests.cpp); fixed 8192-sample sidechain and feedback buffers' },
  { key: 'gradus', name: 'Gradus', kind: 'midi', exe: 'gradus_tests', also: '', facts: 'step arpeggiator: MIDI in -> ArpeggiatorCore -> MidiNoteDelay echoes -> MIDI event OUT, plus an audition voice; its product is the EVENT stream; arp parameter IDs 3000-3372 shared with Ruinae; fixed event-buffer caps; about 60 factory presets' },
  { key: 'membrum', name: 'Membrum', kind: 'instrument', exe: 'membrum_tests', also: '', facts: 'physically-modelled drum synthesizer: pads, a voice pool, kits (about 20 factory kit presets); no parameters/ directory' },
  { key: 'seraphis', name: 'Seraphis', kind: 'instrument', exe: 'seraphis_tests', also: '', facts: 'spectral-organism synthesizer: slowly evolving, seeded random processes; about 42 factory presets' },
  { key: 'vorago', name: 'Vorago', kind: 'instrument', exe: 'vorago_tests', also: '', facts: 'dark-ambient drone instrument: very slow evolution by design (minutes), seeded random processes; about 43 factory presets' },
  { key: 'profundum', name: 'Profundum', kind: 'instrument', exe: 'profundum_tests', also: '', facts: 'mass bass instrument; every test case carries [profundum]; grep finds no use of maxSamplesPerBlock under plugins/profundum/src (confirm what its buffers are sized from); about 73 factory presets' },
]
const WANT = Array.isArray(A.plugins) && A.plugins.length ? A.plugins.map(s => String(s).toLowerCase()) : null
const unknownPlugins = WANT ? WANT.filter(k => !ROSTER.some(p => p.key === k)) : []
if (unknownPlugins.length) throw new Error(`args.plugins names unknown plugins: ${unknownPlugins.join(', ')} (known: ${ROSTER.map(p => p.key).join(', ')})`)
const PLUGINS = WANT ? ROSTER.filter(p => WANT.includes(p.key)) : ROSTER
const PILOT = PLUGINS.find(p => p.key === 'profundum') || PLUGINS[0]
const OTHERS = PLUGINS.filter(p => p !== PILOT)
if (WANT) log(`Scope narrowed by args.plugins to: ${PLUGINS.map(p => p.name).join(', ')} (the others are NOT audited in this run)`)

// ---------------------------------------------------------------------------
// The bars (user rulings, 2026-12-02) and the shared context of every agent.
// ---------------------------------------------------------------------------
const BARS = `THE BARS (the user's rulings of 2026-12-02; they are final, never relax them):
B1 BLOCK SIZE, a null test. At one sample rate, with the same state, input signal, events, parameter automation and transport, all placed in absolute sample time, the output rendered with host blocks of N samples must equal the output rendered with blocks of 512: the largest sample difference at or below -80 dB relative to the 512 render's peak (|a - b| <= 1e-4 x peak). This holds for N from 1 to 8192, for block sizes that change from call to call, and for a setupProcessing maximum larger than the blocks actually passed. A parameter or LFO that steps once per host block, and an event applied at the start of its block instead of at its sample offset, are BUGS under this bar. Event output (Gradus, any event output bus): the same events at the same absolute sample positions, exactly.
B2 SAMPLE RATE. 44.1, 48, 88.2, 96, 176.4 and 192 kHz must all work, and the plugin must do the same thing in physical units at each: pitch within 3 cents, onsets within 1 ms, envelope / delay / modulation / tempo-synced times within 2 % (or 1 ms if that is larger), level within 0.5 dB, spectrum below 16 kHz within 1.5 dB (RMS over 24 log-spaced bands, 40 Hz to 16 kHz), tail length within 10 %, reported latency equal in milliseconds.
B3 REFERENCE. A quantity defined in Hz, ms, dB, cents or musical time is judged against that definition (the value the parameter displays, the manual, the spec). Where behaviour differs between rates and nothing defines which is right, 44.1 kHz is the reference: the presets were voiced there. A fix makes the other rates match it and leaves the 44.1 kHz sound as it is.
B4 ROBUSTNESS at every rate x block size: no crash, no NaN or Inf, process() returns kResultOk, no allocation, no silence where the reference sounds, a zero-length block (numSamples = 0, a parameter flush) is accepted and applies its parameter changes, and running setupProcessing again with another rate or block size on a live instance gives what a fresh instance gives.`

const CONTEXT = `
You are part of an audit of how the Krate Audio plugins behave across HOST BLOCK SIZES and SAMPLE RATES, in the monorepo at f:/projects/iterum (VST3 SDK + VSTGUI, C++20, no JUCE). Unless your task says otherwise this is READ-ONLY: do not edit files. Read source and tests, reason about correctness, cite file:line.

${BARS}

PLUGINS IN THIS AUDIT (plugins/<key>/; processor in src/processor/, tests in tests/, test executable as named; read plugins/<key>/CLAUDE.md for the skeleton):
${PLUGINS.map(p => `- ${p.name} (plugins/${p.key}/, ${p.kind}, test executable ${p.exe}${p.also ? `, also ${p.also}` : ''}, bundle target ${p.name}): ${p.facts}.`).join('\n')}
SHARED CODE every plugin builds on: the KrateDSP library dsp/include/krate/dsp/{core,primitives,processors,systems,effects}/ (namespace Krate::DSP, five layers, each may include only lower ones; tests dsp/tests/unit/<layer>/ in dsp_<layer>_tests) and plugins/shared/src/{midi,parameters,preset,display,platform,ui,update}/ (tests: shared_tests). plugins/shared/src/midi/midi_event_dispatcher.h dispatches events for several plugins.

EXISTING GUARDS (know them, do not re-report what they already prove):
- tests/test_helpers/process_allocation_probe.h (Krate::TestSupport::checkProcessAllocatesNothing): every plugin's real Processor driven at 44.1 and 96 kHz through blocks of 1, 64, 512 and a varying sequence, with events, every parameter and every factory preset. It counts allocations ONLY; it never compares audio. Each plugin calls it in plugins/<key>/tests/unit/process_allocation_test.cpp. It is the model for driving a real Processor the way a host does.
- tools/lint-audio-thread-allocations.js (static), tools/lint-musical-time-truncation.js (ppq to samples with llround).
- pluginval at strictness 5 runs a few rates and block sizes and checks for crashes and non-finite output; it compares nothing between configurations.
- No shared test compares renders across block sizes or sample rates. Ruinae has one block-size test of its own; other plugins and DSP headers have scattered single-component rate tests.

RULES OF THIS REPO THAT A FIX MUST KEEP (a suggested fix that breaks one is wrong): nothing on the audio thread allocates, locks, throws or does I/O; parameters at the VST boundary are normalized; processor and controller never include each other; one state writer (Processor::getState) and one apply path; the macOS leg builds with -ffast-math (finiteness only through Krate::DSP::detail::isFinite / isNaN / isInf, no infinity / NaN constants, exact values by a branch or clamp); musical time converts to samples with std::llround; never swap a parameter type at an existing ID; never remove a control or interaction to fix a bug; renders are never pinned with bit-exact float digests (tolerances only); before any new class or struct, grep dsp/ and plugins/ for the name (ODR).

SHARED CODE FIRST (the user's requirement for the fixes): a defect pattern that occurs in more than one plugin is fixed ONCE, in dsp/ or plugins/shared/, and every affected plugin adopts that code; a plugin is refactored when that is what adoption takes. A plugin-local fix is right only for a cause that exists in one plugin. So every finding names its root-cause PATTERN and every plugin it occurs in, and a suggested fix says which shared component would carry it (an existing one, named with its path, before a new one).

NOT FINDINGS: a fixed, correctly reported latency; content above 16 kHz that differs between rates (aliasing, band limit); a difference inside the bars; a documented, deliberate rate dependence (quote the document); a display or meter that updates once per block and feeds nothing back into the audio; free-running random processes compared sample by sample across SAMPLE RATES (compare their statistics there). Across BLOCK SIZES at one rate a random process must still give the same samples.

HAZARD CLASSES.
BLOCK SIZE: a parameter value taken once per block (last point only) and applied at block start; a smoothing step or coefficient per process() call; an LFO, envelope, mod matrix or chaos source advanced once per host block, or per fixed chunk whose phase restarts at every host block; random numbers drawn per block; events quantised to block start (sampleOffset ignored), a note-on and note-off in one block collapsed; tempo or ppq read once per block with a period derived from numSamples; buffers sized to a constant, or to maxSamplesPerBlock while an internal stage needs more (oversampled lengths); a numSamples == 0 early return that skips the parameter changes; an early return on silent input that skips state (tails, LFO phase), so later audio depends on how the silence was cut; crossfades, gates or voice stealing counted in blocks; "first block" initialisation; FFT hop logic tied to block boundaries.
SAMPLE RATE: literal 44100 / 48000; time constants as sample counts or per-sample coefficients not derived from the rate; coefficients computed in a constructor or at the first prepare and not on a rate change; cutoffs clamped to a fixed Hz that is above Nyquist at 44.1 kHz or needlessly low at 192 kHz; delay lines, lookahead, windows and hops fixed in samples; a control-rate decimation fixed in samples (its rate in Hz changes); oversampling chosen without regard to the base rate; noise, dither or impulse levels calibrated per sample; buffers for a maximum time sized for 44.1 kHz (overrun at 192 kHz); float32 precision of low-cutoff coefficients at 192 kHz; partials at or above Nyquist at 44.1 kHz; feedback or saturation loops whose gain or stability changes with the rate; state stored in samples; latency or tail reported without rescaling.
RE-CONFIGURATION: setupProcessing again on a live instance with another rate or block size: buffers not resized, coefficients stale, phase or smoothers wrongly reset or not reset, state lost; setActive(false / true) cycles.

Report format discipline: every finding must cite a file and line(s) you actually read (or a measurement that was actually run). If you cannot point at concrete code or a number, do not report it.
${EXTRA_FOCUS ? `\nEXTRA FOCUS REQUESTED BY THE USER: ${EXTRA_FOCUS}\n` : ''}`

// ---------------------------------------------------------------------------
// Schemas
// ---------------------------------------------------------------------------
const CONCERNS = ['prepare', 'block-structure', 'events', 'parameters', 'control-rate', 'rate-constants', 'tempo', 'buffers', 'latency-tail', 'state', 'tests']
const PATTERNS = ['param-block-quantised', 'param-smoothing-per-block', 'event-offset-ignored', 'control-rate-tied-to-block', 'rng-tied-to-block', 'tempo-per-block', 'chunk-phase-resets', 'fixed-buffer-capacity', 'zero-length-block', 'silence-skips-state', 'rate-constant-hardcoded', 'coeff-not-recomputed', 'time-in-samples', 'control-rate-tied-to-rate', 'nyquist-edge', 'reconfigure-stale', 'state-rate-dependent', 'latency-tail-reporting', 'host-contract', 'duplication', 'test-gap', 'other']

const MAP_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['summary', 'key_files', 'concerns', 'oddities'],
  properties: {
    summary: { type: 'string', description: 'dense prose: how audio, events and parameters flow from process() to the output, and what is prepared from the sample rate and the maximum block size' },
    key_files: { type: 'array', items: { type: 'string' }, description: 'repo-relative paths with a 3-8 word role each, "path — role"' },
    concerns: {
      type: 'array',
      description: 'one entry per concern you were given (several when the area handles it in more than one way)',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['concern', 'approach', 'where', 'block_dependent', 'rate_dependent'],
        properties: {
          concern: { type: 'string', enum: CONCERNS },
          approach: { type: 'string', description: 'what the code does, in one or two sentences, with the numbers (chunk size, time constant, buffer capacity)' },
          where: { type: 'string', description: 'file:line of the code that decides it' },
          block_dependent: { type: 'string', enum: ['yes', 'no', 'unsure', 'n/a'], description: 'can the audible result depend on how the host cuts the blocks?' },
          rate_dependent: { type: 'string', enum: ['yes', 'no', 'unsure', 'n/a'], description: 'can the result in physical units depend on the sample rate?' },
        },
      },
    },
    oddities: { type: 'array', items: { type: 'string' }, description: 'suspicious things not fully investigated: leads for the finders, each with file:line' },
  },
}

const FINDING_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['findings'],
  properties: {
    findings: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['title', 'severity', 'category', 'pattern', 'plugins', 'file', 'line', 'problem', 'why_wrong', 'consequence', 'suggested_fix', 'shared_fix', 'evidence'],
        properties: {
          title: { type: 'string', description: 'one-line summary' },
          severity: { type: 'string', enum: ['critical', 'high', 'medium', 'low'] },
          category: { type: 'string', description: 'block-size | sample-rate | reconfigure | host-contract | state | tempo | duplication | test-gap, or measured-<kind> for a measurement' },
          pattern: { type: 'string', enum: PATTERNS, description: 'the root-cause pattern; findings with one pattern across plugins are fixed once, in shared code' },
          plugins: { type: 'array', items: { type: 'string' }, description: 'plugin keys where this defect occurs (grep the others before you answer); ["shared"] alone when the defect is in dsp/ or plugins/shared itself, then name its consumers in consequence' },
          file: { type: 'string', description: 'repo-relative path of the primary site' },
          line: { type: 'string', description: 'line or range' },
          problem: { type: 'string', description: 'what the code does' },
          why_wrong: { type: 'string', description: 'which bar (B1..B4) it breaks and why' },
          consequence: { type: 'string', description: 'what a user hears or sees, at which block sizes or rates, with an estimated size (dB, ms, cents)' },
          suggested_fix: { type: 'string' },
          shared_fix: { type: 'string', description: 'the shared component that should carry the fix: an existing one (path) first, else what a new one in dsp/ or plugins/shared would be; "plugin-local" with the reason when the cause exists in one plugin only' },
          evidence: { type: 'string', description: 'the code lines or the measured numbers, verbatim' },
        },
      },
    },
  },
}

const VERDICT_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['refuted', 'reasoning', 'severity_adjustment'],
  properties: {
    refuted: { type: 'boolean' },
    reasoning: { type: 'string', description: 'the decisive facts with file:line' },
    severity_adjustment: { type: 'string', enum: ['none', 'upgrade', 'downgrade'] },
  },
}

const CRITIQUE_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['gaps', 'followup_finders', 'rejudge_ids'],
  properties: {
    gaps: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['kind', 'detail'], properties: { kind: { type: 'string' }, detail: { type: 'string' } } } },
    followup_finders: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['key', 'prompt'], properties: { key: { type: 'string' }, prompt: { type: 'string', description: 'names concrete files and one hazard class' } } } },
    rejudge_ids: { type: 'array', items: { type: 'string' } },
  },
}

const DOC_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['written_path', 'summary'],
  properties: { written_path: { type: 'string' }, summary: { type: 'string' } },
}

const INSTRUMENT_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['ready', 'problem', 'api_summary', 'self_test', 'pilot_summary', 'log_path'],
  properties: {
    ready: { type: 'boolean', description: 'the header exists, its self-test proved it can see a planted block-size and a planted sample-rate defect and passes a clean toy, and the pilot plugin built and ran' },
    problem: { type: 'string', description: 'what stopped you, with the failing command and its last output lines; "" when ready' },
    api_summary: { type: 'string', description: 'for the authors of the other plugins\' hook files: the hook struct, every field and callback with its meaning, the entry function(s), how scenarios, events, automation, transport and input signals are declared, where rows are written, and the pilot TU as the example to copy' },
    self_test: { type: 'string', description: 'the self-test result lines verbatim: planted block defect seen, planted rate defect seen, clean toy passes' },
    pilot_summary: { type: 'string', description: 'pilot plugin: scenarios, rows written, wall clock of build and run' },
    log_path: { type: 'string' },
  },
}

const HOOK_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['plugin', 'written', 'tu_path', 'cmake_file', 'scenarios', 'not_covered', 'notes'],
  properties: {
    plugin: { type: 'string' },
    written: { type: 'boolean' },
    tu_path: { type: 'string' },
    cmake_file: { type: 'string', description: 'the CMakeLists.txt you appended the TU to' },
    scenarios: { type: 'array', items: { type: 'string' }, description: '"name — what it exercises", one per scenario' },
    not_covered: { type: 'array', items: { type: 'string' }, description: 'a feature of the plugin no scenario reaches, and why' },
    notes: { type: 'string', description: 'what the header could not express for this plugin, sources of non-determinism you saw in the code' },
  },
}

const BUILD_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['targets', 'summary', 'log_path'],
  properties: {
    targets: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['plugin', 'target', 'ok', 'errors'],
        properties: {
          plugin: { type: 'string' },
          target: { type: 'string' },
          ok: { type: 'boolean', description: 'the executable linked with zero errors' },
          errors: { type: 'string', description: 'the first 40 error / warning lines of this target verbatim, "" when ok' },
        },
      },
    },
    summary: { type: 'string', description: 'wall clock, what built, what did not' },
    log_path: { type: 'string' },
  },
}

const FIX_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['plugin', 'changed', 'summary'],
  properties: { plugin: { type: 'string' }, changed: { type: 'boolean' }, summary: { type: 'string' } },
}

const LANE_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['ran', 'ok', 'summary', 'items', 'log_path'],
  properties: {
    ran: { type: 'boolean', description: 'false if the step could not run at all' },
    ok: { type: 'boolean', description: 'true if the step found nothing wrong' },
    summary: { type: 'string', description: 'one paragraph: what ran, wall clock, headline result (quote the verdict line verbatim)' },
    items: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['kind', 'plugin', 'config', 'text'],
        properties: {
          kind: { type: 'string', description: 'probe-crash | probe-not-run | pluginval | build-error | leftover' },
          plugin: { type: 'string' },
          config: { type: 'string', description: 'sample rate and block size, or "-"' },
          text: { type: 'string', description: 'the message verbatim, trimmed' },
        },
      },
    },
    log_path: { type: 'string' },
  },
}

const PROBE_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['plugin', 'ran', 'summary', 'matrix', 'measurements', 'artifacts'],
  properties: {
    plugin: { type: 'string' },
    ran: { type: 'boolean' },
    summary: { type: 'string', description: 'rows read, ok / suspicious / bad / error counts per check, scenarios that never ran' },
    matrix: { type: 'array', items: { type: 'string' }, description: 'two markdown tables as strings: (1) block size -> worst null residual in dB over all scenarios, with the scenario that set it; (2) sample rate -> the worst deviation of each feature against 44.1 kHz, with the scenario that set it' },
    measurements: {
      type: 'array',
      description: 'every NON-ok row, clustered: rows with the same check and failure signature become one entry',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['name', 'check', 'scenarios', 'configs', 'metric', 'value', 'threshold', 'verdict', 'signature'],
        properties: {
          name: { type: 'string', description: 'short id, e.g. "block-null:presets:residual-at-automation"' },
          check: { type: 'string', description: 'determinism | block-null | event-out | contract | rate | reconfigure | state' },
          scenarios: { type: 'string', description: 'which scenarios (count, and up to five names)' },
          configs: { type: 'string', description: 'which block sizes / rates' },
          metric: { type: 'string' },
          value: { type: 'string', description: 'worst and typical value as printed' },
          threshold: { type: 'string' },
          verdict: { type: 'string', enum: ['suspicious', 'bad', 'error'] },
          signature: { type: 'string', description: 'what the rows share: where in the render the difference starts (at a note-on, at an automation point, during a steady hold, in the tail), how it scales with block size or rate' },
        },
      },
    },
    artifacts: { type: 'array', items: { type: 'string' }, description: 'repo-relative paths of the files copied to specs/block-rate-audit/probes/' },
  },
}

const CLEANUP_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['tree_clean', 'leftovers', 'summary'],
  properties: {
    tree_clean: { type: 'boolean', description: 'git status --porcelain lists nothing that was not already listed before the lane started' },
    leftovers: { type: 'array', items: { type: 'string' } },
    summary: { type: 'string' },
  },
}

const PROPOSAL_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['name', 'summary', 'components', 'per_plugin', 'sound_impact', 'cpu_impact', 'rulings', 'uncovered'],
  properties: {
    name: { type: 'string' },
    summary: { type: 'string', description: 'the architecture in one paragraph' },
    components: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['name', 'location', 'status', 'api', 'resolves_patterns', 'adopters', 'replaces'],
        properties: {
          name: { type: 'string' },
          location: { type: 'string', description: 'repo-relative path; for dsp/ the layer' },
          status: { type: 'string', enum: ['existing', 'extend-existing', 'new'], description: 'grep before you call something new' },
          api: { type: 'string', description: 'the functions a plugin calls, in a few lines' },
          resolves_patterns: { type: 'array', items: { type: 'string' } },
          adopters: { type: 'array', items: { type: 'string' }, description: 'plugin keys' },
          replaces: { type: 'string', description: 'the plugin-local code it replaces, with paths' },
        },
      },
    },
    per_plugin: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['plugin', 'refactor', 'risk'], properties: { plugin: { type: 'string' }, refactor: { type: 'string', description: 'what changes in this plugin\'s process path' }, risk: { type: 'string' } } } },
    sound_impact: { type: 'string', description: 'what changes in the 44.1 kHz / 512-sample render of each plugin, and how the design keeps it small' },
    cpu_impact: { type: 'string' },
    rulings: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['question', 'options', 'recommendation'], properties: { question: { type: 'string' }, options: { type: 'array', items: { type: 'string' } }, recommendation: { type: 'string' } } } },
    uncovered: { type: 'array', items: { type: 'string' }, description: 'finding ids this design leaves to a plugin-local fix, with the reason after a colon' },
  },
}

const SCORE_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['scores', 'winner'],
  properties: {
    scores: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['proposal', 'score', 'strengths', 'weaknesses', 'graft'], properties: { proposal: { type: 'string' }, score: { type: 'number', description: '0-10 under your lens' }, strengths: { type: 'string' }, weaknesses: { type: 'string' }, graft: { type: 'string', description: 'the idea of this proposal worth keeping whichever wins, or ""' } } } },
    winner: { type: 'string' },
  },
}

const DESIGN_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['written_path', 'summary', 'components', 'rulings', 'plugin_local'],
  properties: {
    written_path: { type: 'string' },
    summary: { type: 'string' },
    components: PROPOSAL_SCHEMA.properties.components,
    rulings: PROPOSAL_SCHEMA.properties.rulings,
    plugin_local: { type: 'array', items: { type: 'string' }, description: 'finding ids that stay plugin-local, with the reason after a colon' },
  },
}

const CHALLENGE_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['ok', 'gaps'],
  properties: {
    ok: { type: 'boolean', description: 'true when nothing must change' },
    gaps: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['kind', 'detail', 'fix'], properties: { kind: { type: 'string', description: 'uncovered-finding | duplicates-existing | wrong-claim | layer-or-rt-violation | sound-risk | missing-ruling' }, detail: { type: 'string', description: 'with file:line or finding ids' }, fix: { type: 'string' } } } },
  },
}

// ---------------------------------------------------------------------------
// Helpers (plain code)
// ---------------------------------------------------------------------------
const firstLine = l => parseInt(String(l).split(/[-,]/)[0], 10) || 0
const norm = s => String(s).toLowerCase().replace(/[^a-z0-9]+/g, ' ').trim()
function isDup(a, b) {
  if (a.file !== b.file) return false
  if (Math.abs(firstLine(a.line) - firstLine(b.line)) <= 3) return true
  return norm(a.title) === norm(b.title)
}
function dedupInto(list, incoming, tag) {
  let added = 0
  for (const f of incoming) {
    const dup = list.find(g => isDup(g, f))
    if (dup) {
      dup.also_flagged_by = (dup.also_flagged_by || []).concat(f.dimension || tag)
      dup.plugins = [...new Set([...(dup.plugins || []), ...(f.plugins || [])])]
    } else {
      list.push(f)
      added++
    }
  }
  return added
}
const sliceBy = (list, size) => { const out = []; for (let i = 0; i < list.length; i += size) out.push(list.slice(i, i + size)); return out }
const pad2 = n => String(n).padStart(2, '0')

// ---------------------------------------------------------------------------
// Measurement lane — ONE heavy job at a time, each capped. Started first and
// NOT awaited until the static findings are in, so it overlaps the reading
// phases. Authoring (no builds) fans out; builds, the probe run and pluginval
// are single commands.
// ---------------------------------------------------------------------------
const LANE_RULES = `LANE RULES: only ONE heavy job (a build, a test run, pluginval) runs on this machine at a time and you are it; readers use the box too, so stay inside the caps named below and never widen them. Every long command runs in the FOREGROUND (Bash timeout 600000) with stdout and stderr captured to a log under ${LOG_DIR}/ on the FIRST run; read the log, never re-run a slow command to see its output. Never use run_in_background, sleep or polling. Never run tools/clean-test-output.js, never run a whole test executable as one serial process, never commit, never stash, never stop or restart WSL. New files with the Write tool (no heredocs). Node.js for any helper script, never Python.`

const PROBE_SPEC = `THE PROBE (what it measures; the bars are B1..B4 above).
A SCENARIO is a deterministic piece of playing, declared in TIME (seconds), so the same scenario can be rendered at any sample rate and cut into any block sizes: an initial state (the default state, or the component chunk of a factory .vstpreset), a duration, note events, parameter automation (steps and ramps, given as points in time), transport (tempo, playing, a tempo change, a start / stop), and for an effect or a sidechain an INPUT SIGNAL given as a function of time (band-limited: sine sweeps below 16 kHz, windowed tone bursts, seeded noise filtered below 16 kHz; never a one-sample impulse, whose energy depends on the rate). The harness converts times to absolute sample positions with llround, and hands each block the events and parameter points that fall inside it at their sample offsets, as a host does.
CHECKS, per scenario:
 determinism  two fresh instances at 44.1 kHz / 512 give the same samples (at or below -120 dB). If not, the plugin is not repeatable: record it, and judge that scenario's block-null rows as "error" (cause unknown), not as bad.
 block-null   at 44.1 kHz: the render at each block size against the 512 render (B1). Block sizes: ${BLOCKS.join(', ')}; "varying" (a seeded sequence of sizes from 1 to 2048, maximum declared 2048); "varying+zero" (the same with zero-length blocks in between); "max>actual" (setupProcessing maximum 8192, blocks of 64). Also at 96 and 192 kHz for the block sizes 32 and 2048 against 512 at that rate. Metrics: residual peak in dB relative to the reference peak, residual RMS in dB, the first sample where the difference exceeds the bar, and what the scenario was doing there (the nearest event or automation point and its distance in samples). ok at or below -80 dB; suspicious between -100 and -80 dB is NOT used: a row is ok or bad; record the number either way.
 event-out    (a plugin with an event output bus) the output events of each block size against the 512 run: same count, same type, pitch and velocity, same absolute sample position.
 contract     at every rate (${RATES.join(', ')}) x block size (1, 32, 512, 8192, 16384): process() returns kResultOk, the output is finite, it is not silent where the 44.1 kHz / 512 render sounds, a zero-length block with a parameter change is accepted and the change is audible afterwards. 16384 is outside the ruled range: record it, verdict suspicious at worst unless it crashes or produces non-finite output.
 rate         at block 512: each rate against 44.1 kHz (B2, B3). Features, each with its bar: fundamental pitch in cents (pitched scenarios; 3 cents); onset time of each note or burst in ms (1 ms); attack, decay and release times and the time to -60 dB after the last note-off or input end (2 % or 1 ms; tail 10 %); dominant modulation rate of the level or the spectral centroid in Hz (2 %); for an effect the delay or echo times in ms (2 % or 1 ms); tempo-synced period (2 %); peak and RMS level in dB (0.5 dB); band distance over 24 log bands 40 Hz .. 16 kHz in dB RMS (1.5 dB); spectral centroid below 16 kHz (5 %); inter-channel correlation (0.05); reported latency in ms (0.1 ms). bad above the bar, suspicious above half of it, ok otherwise. A scenario its hook file marks as stochastic is compared on level, bands, centroid, tail and modulation rate only, over its whole length.
 reconfigure  a LIVE instance: prepared and played at one configuration, then setProcessing(false), setActive(false), setupProcessing(another rate or block size), setActive(true), and the scenario rendered: it must null (B1 bar) against a FRESH instance given the same state at the new configuration. Four moves: 44.1k/512 -> 96k/64, 192k/64 -> 44.1k/512, 44.1k/64 -> 44.1k/8192, 44.1k/8192 -> 44.1k/32.
 state        getState after the scenario's setState is byte-identical at 44.1 kHz and at 192 kHz (a state must not carry the rate or the block size).
ROWS: every measurement is one CSV row  plugin,scenario,check,config,metric,value,unit,bar,verdict,detail  written by the test case itself to ${LOG_DIR}/rows/<plugin>-<case>.csv (one file per TEST_CASE: shards run at the same time), and every non-ok row is also printed as  PROBE <plugin> | <scenario> | <check> | <config> | <metric> = <value> | bar <bar> | <verdict> | <detail> .
A probe case asserts nothing about the plugin (the numbers are the result; a red probe would only hide the rows behind it). It asserts that the harness itself worked: the reference render is finite and not silent unless the scenario says so.`

const PROBE_RULES = `PROBE CODE RULES: every TEST_CASE carries the tags "[.][block-rate-probe]" (hidden: never part of the per-push gate). Split the work over many TEST_CASEs (one per scenario group and check group) so the shards balance; a single case stays under about 60 s on one core. Block sizes 1 and 2 use scenarios of at most 1 s. Heap-allocate render buffers (a huge local array overflows the stack and Catch2 reports "Unknown exception"). NO wall-clock or CPU measurements (the box is shared). Synthesise every signal in the code; never read a file from outside the repository. Comparisons use tolerances; never a bit-exact digest of a render.`

const hookMust = p => ({
  iterum: 'each of the ten delay modes (one scenario per mode with its mode-specific parameters off their defaults), tempo-synced delay times with a tempo change, feedback near its maximum, a delay-time automation ramp, the Freeze mode (PatternFreezeMode) and MultiTap with a custom pattern, the dry / wet mix. The echo times are the timing feature',
  disrumpo: 'band counts and crossover settings, each oversampling factor and a switch between factors mid-render, morph position automation, drive at its extremes, the sweep and its modulation, tempo-synced modulation if present. Read processor_sweep_test.cpp and processor_lifecycle_state_test.cpp for harness patterns',
  ruinae: 'each oscillator / engine type family, the mod matrix with LFO and chaos sources, the arpeggiator running with the transport (event timing inside the plugin), the effects, voice stealing, pitch bend, mono legato. Model the scenario mechanics on tests/integration/block_size_invariance_test.cpp, and say what that existing test already covers',
  innexus: 'SAMPLE mode with an injected analysis (the way innexus_processor_tests.cpp does it; one harmonic source, one with a residual) and SIDECHAIN mode with a synthesised input in both latency modes; freeze, morph, the modulators (free and tempo-synced), evolution with occupied memory slots, the physical-model path (each exciter x resonator), blocks larger than the 8192-sample sidechain buffer. A factory preset alone is silent: load each preset ON TOP of the injected analysis',
  gradus: 'the EVENT OUTPUT is the product: compare event streams (the event-out check) for several arp patterns, rates and note values with the transport playing, a tempo change, swing or humanize if present (a random source must be seeded the same), MidiNoteDelay echoes, held chords changing mid-step, the fixed event-buffer caps under a dense input; and the audition voice as audio. Notes placed at odd sample offsets and on block boundaries',
  membrum: 'every factory kit; several pads hit at different velocities and offsets, rolls faster than the block size, choke groups, voice stealing in the pool, sympathetic coupling, each exciter and body type family, the master section. Read test_layer_level_sample_rate.cpp, test_pitch_env_block_path.cpp and test_renderer_equivalence.cpp: they already compare some paths',
  seraphis: 'long evolving scenarios (at least 8 s) since the life modulators are slow; seeded random processes (find how they are seeded: the same seed must give the same samples across block sizes); mark the scenario stochastic for the rate check when its randomness is consumed per sample; the effects chain; parameter character sweeps. Read preset_render_sweep_test.cpp and effects_chain_test.cpp for harness patterns',
  vorago: 'very slow evolution: scenarios of 10 to 20 s for the rate check (keep block-null scenarios shorter), seeded random processes (the same seed across block sizes; stochastic across rates), the pilot / growth / material controls, the effects. Read param_surface_test.cpp and tests/test_helpers/vorago_fixtures.h',
  profundum: 'low notes (the fundamental is the product: pitch and level at 30 to 80 Hz), drop / note behaviour, mass dynamics, the morph modulation with its rate, the stereo field, the anchor; the render guards in its tests show how to drive it',
}[p.key])

function probeAuthorCommon() {
  return `${PROBE_SPEC}\n\n${PROBE_RULES}`
}

async function runMeasurementLane() {
  const lane = { hooks: [], results: [] }
  const probesWanted = !SKIP.probes && !SKIP.build
  try {
    if (probesWanted) {
      lane.instrument = await agent(`${CONTEXT}\n\nYou are the INSTRUMENT AUTHOR of the measurement lane. You write the shared probe that measures every plugin against the bars, and prove it on one pilot plugin: ${PILOT.name}. You MAY edit files, but ONLY these: create ${PROBE_HEADER}; create plugins/${PILOT.key}/tests/audit/block_rate_probe_${PILOT.key}.cpp and plugins/${PILOT.key}/tests/audit/block_rate_probe_selftest.cpp; append those two TUs to the ${PILOT.exe} source list in the pilot's tests CMakeLists.txt; create files under ${OUT_DIR}/probes/ and ${LOG_DIR}/. All of it except ${OUT_DIR}/probes/ is TEMPORARY: a later step removes it. Never touch plugin or DSP source.\n\n${LANE_RULES}\n\nFIRST, before any edit: mkdir -p ${LOG_DIR}/rows and write the output of  git status --porcelain  to ${LOG_DIR}/status-before.txt (the cleanup step compares against it).\n\n${probeAuthorCommon()}\n\nTHE HEADER ${PROBE_HEADER} (namespace Krate::TestSupport, its own detail namespace BlockRateProbeDetail; header-only; a template over the plugin's Controller and Processor like the allocation probe):\n- Model the host side on tests/test_helpers/process_allocation_probe.h: HostApplication, the fixed-capacity IParameterChanges / IEventList, the SinkConnection, bus buffers from the processor's own bus arrangements, the ProcessContext kept up to date per block (projectTimeMusic, barPositionMusic, projectTimeSamples, tempo, the playing flag), componentChunkOf for a .vstpreset. Include that header and reuse its detail classes where they fit; do not change it. Read tests/test_helpers/vst_event_list.h, vst_param_changes.h, spectral_analysis.h, signal_metrics.h, audio_features.h, octave_band_energy.h, artifact_detection.h and test_signals.h for exact signatures before you write analysis code; reuse them rather than writing a second FFT or band analyser.\n- A hook struct a plugin fills: its scenarios (a small builder API in time units: note(t, pitch, velocity, length), param(t, id, normalized), ramp(t0, t1, id, from, to), tempo(t, bpm), play(t) / stop(t), input(function of time), preset(path) or defaultState(), flags pitched / stochastic / silentAllowed, the fundamental to expect when pitched), an optional prepareInstance callback run on every fresh instance right after initialize (Innexus injects an analysis there), an optional list of parameters and MIDI controllers reached through the controller's IMidiMapping, an eventOutput flag, the preset directory and a preset filter, and a "tier" per scenario: FULL (every block size, every rate, reconfigure, state) or BROAD (block sizes 32, 2048 and "varying"; rates 48, 96, 192; no reconfigure) so that every factory preset can run as a BROAD scenario at an affordable cost.\n- One entry function per check group, so a plugin TU makes one TEST_CASE per group and scenario batch: determinism + block-null, event-out, contract, rate, reconfigure + state. A batch index / batch count pair like the allocation probe's presetBatch splits the preset list over several TEST_CASEs.\n- A parameter RAMP is delivered as a host delivers it: one point per block boundary and at the ramp's ends, each on the line between the ramp's end values; a step is one point at its sample offset.\n- Rows and PROBE lines exactly as specified above.\n\nSELF-TEST (non-vacuity; the probe is worthless until this passes): in block_rate_probe_selftest.cpp define three toy processors derived from Steinberg::Vst::AudioEffect with a matching minimal EditController (one gain parameter, stereo out, an event input): CLEAN (a sine per held note, gain applied per sample from sample-accurate points, phase increment from the sample rate), BLOCKY (the same, but the gain is read once per process() call and the note starts at the block start) and RATEY (the same as CLEAN, but the phase increment assumes 44100 Hz and the release is a fixed number of samples). Run the checks on each with one scenario and REQUIRE: CLEAN has zero non-ok rows; BLOCKY has bad block-null rows and no bad rate rows; RATEY has bad rate rows (pitch and release time) and no bad block-null rows. These cases carry "[.][block-rate-probe][selftest]".\n\nTHE PILOT TU plugins/${PILOT.key}/tests/audit/block_rate_probe_${PILOT.key}.cpp: the hook file for ${PILOT.name} (${PILOT.facts}). It must cover: the default state and a parameter-automation scenario (FULL), a dense-event scenario with notes at odd offsets, on block boundaries and note-on plus note-off inside one block (FULL), a transport scenario if anything is tempo-synced (FULL), every factory preset (BROAD), and for this plugin: ${hookMust(PILOT)}. Model the includes, the namespace and the resources define on plugins/${PILOT.key}/tests/unit/process_allocation_test.cpp.\n\nPROCEDURE:\n a. Write the header, the self-test TU and the pilot TU; append both TUs to the pilot's test source list.\n b. Build (cap TWO nodes; this is the only build on the box):  ${CMAKE} --build ${BUILD_DIR} --config Release --target ${PILOT.exe} -- -m:2  > ${LOG_DIR}/instrument.build.log 2>&1 ; if ${BUILD_DIR} does not exist, configure first with  ${CMAKE} --preset windows-x64-release . Fix YOUR compile errors and warnings (zero warnings).\n c. Run sharded, a quarter of the machine:  node tools/run-gate.js --share 4 --filter ${PROBE_FILTER} --out ${LOG_DIR}/gate-pilot ${PILOT.exe}  > ${LOG_DIR}/instrument.run.log 2>&1 . The self-test cases must pass. Read a sample of the pilot's rows: do the numbers make sense (a null of a render against itself is far below -120 dB; the reference is not silent)? Fix the harness until they do.\n d. Preserve: copy the header to ${OUT_DIR}/probes/block_rate_probe.h.txt and the two TUs to ${OUT_DIR}/probes/ with a .cpp.txt suffix (the suffix keeps repo-wide globs, hooks and clang-tidy away). LEAVE the temporary files in the tree: the other plugins' hook files are compiled against the header next.\n e. Return api_summary: everything the authors of the other eight hook files need (they also read the header and your pilot TU).`, { label: 'lane:instrument', phase: 'Measure', schema: INSTRUMENT_SCHEMA, agentType: 'general-purpose', model: 'opus' })

      if (lane.instrument && lane.instrument.ready) {
        // Hook files: authoring only, no builds, one file set per plugin: safe to write at the same time.
        log(`Measure: probe header ready (pilot ${PILOT.name}); ${OTHERS.length} hook authors writing at the same time, no builds`)
        lane.hooks = await parallel(OTHERS.map(p => () =>
          agent(`${CONTEXT}\n\nYou are the HOOK AUTHOR for ${p.name} in the measurement lane. The shared probe header ${PROBE_HEADER} exists and was proven on ${PILOT.name}; you write the file that drives ${p.name} through it. You MAY edit files, but ONLY these: create plugins/${p.key}/tests/audit/block_rate_probe_${p.key}.cpp and append it to the ${p.exe} source list in the plugin's tests CMakeLists.txt. Do NOT build and do NOT run anything: a later step builds every plugin in one go and returns your compile errors. Do NOT edit the header (if it cannot express something this plugin needs, say so in notes and work with what it has). Never touch plugin or DSP source. Other authors write the other plugins' files right now.\n\n${probeAuthorCommon()}\n\nHOW TO USE THE HEADER (from its author):\n${lane.instrument.api_summary}\nRead ${PROBE_HEADER} itself and the pilot file plugins/${PILOT.key}/tests/audit/block_rate_probe_${PILOT.key}.cpp, and copy the pilot's structure. Model the includes, the namespace and the resources define on plugins/${p.key}/tests/unit/process_allocation_test.cpp (it already drives this plugin's real Processor and Controller), and read the plugin's existing integration tests for how to bring it into a sounding state.\n\n${p.name}: ${p.facts}.\nSCENARIOS, at least: the default state with a parameter-automation scenario (steps at odd sample offsets and ramps on a handful of parameters that together cover every way processParameterChanges handles a parameter: a smoothed continuous one, a switch, a type selector, a tempo-sync toggle) (FULL); ${p.kind === 'effect' ? 'input signals that show timing and level (tone bursts, a sweep, filtered noise) (FULL)' : 'a dense-event scenario: notes at odd offsets, exactly on block boundaries, note-on and note-off inside one block, more notes than voices, pitch bend / mod wheel / sustain through the MIDI mapping (FULL)'}; a transport scenario when anything is tempo-synced: a tempo change mid-render, a stop and a start (FULL); every factory preset (BROAD), each with a short phrase that makes it sound; and for this plugin: ${hookMust(p)}.\nRead the code for sources of non-determinism (a random generator seeded from time or std::random_device, state shared between instances) and report them in notes. List in not_covered every feature no scenario reaches.`, { label: `lane:hooks:${p.key}`, phase: 'Measure', schema: HOOK_SCHEMA, agentType: 'general-purpose', model: 'opus' }),
        ))
        const written = OTHERS.filter((p, i) => lane.hooks[i] && lane.hooks[i].written)
        const unwritten = OTHERS.filter(p => !written.includes(p))
        if (unwritten.length) log(`WARNING: no hook file for ${unwritten.map(p => p.name).join(', ')}: those plugins get NO measurements in this run`)

        // One build of every probe executable; compile errors go back to per-plugin fixers; at most three rounds.
        let toBuild = [PILOT, ...written]
        const built = []
        for (let round = 1; round <= 3 && toBuild.length; round++) {
          const b = await agent(`${CONTEXT}\n\nYou are the BUILD step of the measurement lane (round ${round} of at most 3).\n\n${LANE_RULES}\n\nBuild these test executables in ONE invocation, capped at two MSBuild nodes:\n  ${CMAKE} --build ${BUILD_DIR} --config Release --target ${toBuild.map(p => p.exe).join(' ')} -- -m:2  > ${LOG_DIR}/probes.build.r${round}.log 2>&1\nEach holds a temporary probe file plugins/<plugin>/tests/audit/block_rate_probe_<plugin>.cpp written against ${PROBE_HEADER}. Do NOT edit anything. Read the log and report per target: ok (the executable linked, zero errors) and, when not ok, the first 40 error or warning lines that belong to it, verbatim with file and line. A warning in a probe file counts as not ok (the project builds with zero warnings). A target MSBuild did not reach because another failed is not ok with errors "not attempted". Targets: ${toBuild.map(p => `${p.key} -> ${p.exe}`).join(', ')}.`, { label: `lane:build:r${round}`, phase: 'Measure', schema: BUILD_SCHEMA, agentType: 'build-test-runner', model: 'sonnet' })
          const status = toBuild.map(p => ({ p, t: ((b && b.targets) || []).find(x => x.plugin === p.key || x.target === p.exe) }))
          const good = status.filter(s => s.t && s.t.ok).map(s => s.p)
          const failing = status.filter(s => !(s.t && s.t.ok))
          built.push(...good)
          if (!failing.length || round === 3) {
            if (failing.length) log(`WARNING: probe build still failing after 3 rounds for ${failing.map(s => s.p.name).join(', ')}: those plugins get NO measurements in this run`)
            toBuild = []
            lane.unbuilt = failing.map(s => s.p.key)
            break
          }
          // Fixers edit only their own probe file: file-disjoint, no builds, so they run together.
          await parallel(failing.map(s => () =>
            agent(`${CONTEXT}\n\nThe temporary probe file plugins/${s.p.key}/tests/audit/block_rate_probe_${s.p.key}.cpp (it drives ${s.p.name} through the shared probe header ${PROBE_HEADER}) does not compile. Fix it. You MAY edit ONLY that file and its line in the plugin's tests CMakeLists.txt${s.p === PILOT ? ` (and, as this is the pilot, ${PROBE_HEADER} and the self-test TU beside it)` : ''}; never the header, never plugin or DSP source. Do NOT build: the next round builds every plugin in one go. Read the header for the exact API, and plugins/${s.p.key}/tests/unit/process_allocation_test.cpp for the includes and defines that work in this target. Keep every scenario; never delete coverage to get it to compile.\n\nCOMPILER OUTPUT:\n${s.t ? s.t.errors : 'the build step reported nothing for this target: read ' + LOG_DIR + '/probes.build.r' + round + '.log and find its errors'}`, { label: `lane:fix:${s.p.key}:r${round}`, phase: 'Measure', schema: FIX_SCHEMA, agentType: 'general-purpose', model: 'opus' }),
          ))
          toBuild = failing.map(s => s.p)
        }
        lane.built = built.map(p => p.key)

        if (built.length) {
          lane.run = await agent(`${CONTEXT}\n\nYou are the PROBE RUN step of the measurement lane.\n\n${LANE_RULES}\n\nRun every probe case of every built plugin in ONE sharded command (the executables share one worker pool), a quarter of the machine:\n  node tools/run-gate.js --share 4 --filter ${PROBE_FILTER} --out ${LOG_DIR}/gate ${built.map(p => p.exe).join(' ')}  > ${LOG_DIR}/probes.run.log 2>&1\nRun it ONCE. The cases write their rows to ${LOG_DIR}/rows/<plugin>-<case>.csv. Then report: the last line of the log verbatim in summary (GATE GREEN / GATE RED); the wall clock and the five slowest shards from ${LOG_DIR}/gate/shard-times.tsv; per plugin the number of row files and rows (wc -l); every shard that crashed or timed out as an item kind=probe-crash with the plugin, the case name from its .cases file and the configuration the last PROBE or row line names (a crash at one rate or block size IS a result: a crashing shard leaves a minidump under f:/tmp/crashdumps, name it); every plugin with no row file as kind=probe-not-run. Do not interpret the rows. Do not delete anything.`, { label: 'lane:run', phase: 'Measure', schema: LANE_SCHEMA, agentType: 'build-test-runner', model: 'sonnet' })

          // Reading rows is light work: one reader per plugin, at the same time.
          lane.results = await parallel(built.map(p => () =>
            agent(`${CONTEXT}\n\nYou READ the probe rows of ${p.name}. The measurement probe wrote CSV files ${LOG_DIR}/rows/${p.key}-*.csv (columns plugin,scenario,check,config,metric,value,unit,bar,verdict,detail).\n\n${PROBE_SPEC}\n\nDo this with a small Node.js script you write to ${LOG_DIR}/read-${p.key}.js (Write tool) and run with node; never read tens of thousands of rows into your context: (1) merge the files into ${LOG_DIR}/rows-${p.key}.csv and copy that to ${OUT_DIR}/probes/rows-${p.key}.csv; (2) count rows per check and verdict; (3) build the two matrix tables (block size -> worst null residual and its scenario; sample rate -> worst deviation per feature and its scenario); (4) CLUSTER the non-ok rows: rows of one check that fail the same way (the same metric, the difference starting at the same kind of place in the scenario, the same scaling with block size or rate) are one cluster; print each cluster with its count, the scenarios (up to five names), the configurations, the worst and the median value and three example rows. Then read the clusters and return them as measurements, with a signature that says what the rows share. Also list the scenarios the hook file declares (plugins/${p.key}/tests/audit/block_rate_probe_${p.key}.cpp, or its copy under ${OUT_DIR}/probes/) that have no rows. Edit nothing in the repository except the copy under ${OUT_DIR}/probes/.`, { label: `lane:rows:${p.key}`, phase: 'Measure', schema: PROBE_SCHEMA, agentType: 'general-purpose', model: 'sonnet' }),
          ))
          // Preserve the hook files before cleanup removes them.
          lane.preserve = await agent(`Copy the temporary probe files of the block-rate audit into the audit folder, in f:/projects/iterum. For each of these plugins: ${written.map(p => p.key).join(', ') || '(none)'} copy plugins/<plugin>/tests/audit/block_rate_probe_<plugin>.cpp to ${OUT_DIR}/probes/block_rate_probe_<plugin>.cpp.txt (create the directory; skip a file that does not exist and say so). Also copy ${PROBE_HEADER} to ${OUT_DIR}/probes/block_rate_probe.h.txt again (fixers may have changed it). Use cp, one command per file. Edit nothing else. Return the path of the directory and the list of files copied.`, { label: 'lane:preserve', phase: 'Measure', schema: DOC_SCHEMA, model: 'haiku' })
        }
      } else {
        log(`WARNING: the probe header is not ready (${lane.instrument ? lane.instrument.problem : 'the instrument author returned nothing'}): NO probe measurements in this run`)
      }
    } else {
      log('Measure: probes skipped by args.skip')
    }

    if (!SKIP.pluginval && !SKIP.build) {
      lane.pluginval = await agent(`${CONTEXT}\n\nYou are the PLUGINVAL step of the measurement lane: every plugin's real bundle through pluginval at every sample rate and a spread of block sizes.\n\n${LANE_RULES}\n\n0. HOST CHECK: building a bundle target installs it into the system VST3 folder, and overwriting a module a running host has loaded breaks the installed copy. For each of ${PLUGINS.map(p => p.name).join(', ')} run  tasklist /m <Name>.vst3  (one command each). Leave every plugin a process has loaded OUT of steps 1 and 2 and report it as an item kind=pluginval with text "host has <Name> loaded: bundle build and pluginval deferred to the user".\n1. Build the remaining bundles in ONE invocation, capped at two MSBuild nodes:  ${CMAKE} --build ${BUILD_DIR} --config Release --target <those bundle targets> -- -m:2  > ${LOG_DIR}/bundles.build.log 2>&1 . A post-build copy failure into "C:/Program Files/Common Files/VST3/" is NOT an error (the compile succeeded); a compile or link error is (item kind=build-error).\n2. For each plugin, one after the other (never two at once), capture to ${LOG_DIR}/pluginval-<plugin>.log:\n  tools/pluginval.exe --strictness-level 5 --skip-gui-tests --timeout-ms 600000 --sample-rates ${RATES.join(',')} --block-sizes 1,16,32,64,128,256,441,512,1024,2048,4096,8192 --validate "${BUILD_DIR}/VST3/Release/<Name>.vst3"\nwith <Name> one of ${PLUGINS.map(p => p.name).join(', ')}. The EXIT CODE is the verdict (there is no SUCCESS line): 0 = pass; 0xC0000005 (-1073741819) = crash. Record the wall clock per plugin.\n3. Report every FAIL / error block as an item kind=pluginval with the plugin, the test name, the sample rate and block size the log shows for it (config) and the message; on a crash the last test and configuration that started. ok = every plugin exited 0.`, { label: 'lane:pluginval', phase: 'Measure', schema: LANE_SCHEMA, agentType: 'build-test-runner', model: 'sonnet' })
    } else {
      log('Measure: the pluginval rate x block matrix skipped by args.skip')
    }
  } finally {
    if (probesWanted) {
      lane.cleanup = await agent(`You CLEAN UP after the measurement lane of the block-rate audit in f:/projects/iterum. Temporary probe files were added to the working tree and must go; nothing else may change. One git operation per command; never git stash, never git reset, never git clean.\n1. Delete the file ${PROBE_HEADER} if it exists (rm).\n2. For each plugin directory under plugins/ (not shared): delete plugins/<plugin>/tests/audit/ if it exists (rm -rf), and restore every CMakeLists.txt under plugins/<plugin>/ that git reports as modified AND whose diff only adds lines naming audit/block_rate_probe (read the diff first: git diff -- <file>) with  git checkout -- <file> . A CMakeLists.txt with any other change is NOT yours: leave it and list it in leftovers.\n3. Compare  git status --porcelain  with ${LOG_DIR}/status-before.txt (what was already there before the lane; if that file is missing, say so). Paths under ${OUT_DIR}/ are the audit's own output and are expected. tree_clean = nothing else is new. List anything else in leftovers; do not delete what you cannot attribute to the probe.`, { label: 'lane:cleanup', phase: 'Measure', schema: CLEANUP_SCHEMA, model: 'sonnet' })
      if (!lane.cleanup || !lane.cleanup.tree_clean) log(`WARNING: the probe cleanup did not confirm a clean tree: ${lane.cleanup ? (lane.cleanup.leftovers || []).join(', ') : 'the cleanup agent returned nothing'}. Remove ${PROBE_HEADER} and plugins/*/tests/audit/ by hand and restore the tests CMakeLists.txt files.`)
    }
  }
  return lane
}

phase('Measure')
log('Measurement lane started (one heavy job at a time, capped): it overlaps the reading phases')
const lanePromise = runMeasurementLane()
  .catch(e => ({ error: String(e), hooks: [], results: [] }))
  .then(r => { laneDone = true; return r })

// ---------------------------------------------------------------------------
// Understand — every reader answers the SAME concerns, so the plugins can be
// laid side by side: that table is what shows where shared code belongs.
// ---------------------------------------------------------------------------
const CONCERN_TEXT = `Answer each of these CONCERNS (one entry per concern, more when the area handles it in several ways), with the file:line that decides it and the numbers:
 prepare          what setupProcessing / setActive / prepare() allocate, size and compute from the sample rate and from maxSamplesPerBlock; what is recomputed when the rate changes on a live instance, and what is not.
 block-structure  how process() walks a host block: the whole block at once, fixed internal chunks (their size; does the chunk phase carry over to the next host block or restart?), a per-sample loop, a split at event offsets.
 events           are note and controller events applied at their sampleOffset, or at the start of the block or chunk? What happens to a note-on and a note-off in one block?
 parameters       which points of a parameter queue are read (all, last only), where the value is applied (block start, offset), and how it is smoothed: which smoother, its time constant, and whether it advances per sample, per chunk or per process() call.
 control-rate     LFOs, envelopes, the mod matrix, chaos and random sources: their update period in samples or per block; where random numbers are drawn and how generators are seeded.
 rate-constants   literal sample rates, time constants as sample counts, per-sample coefficients, FFT sizes and hops, table sizes: every quantity that should scale with the rate, and whether it does.
 tempo            how host tempo and musical position become samples (which ProcessContext fields, read how often, converted how).
 buffers          every buffer with a fixed capacity or sized from maxSamplesPerBlock, and what guards a larger request (oversampled lengths, long delays at 192 kHz, a block above the capacity).
 latency-tail     latency and tail reported to the host, lookahead, oversampling: computed from the rate or constant?
 state            anything saved or restored in samples, or otherwise tied to the rate or the block size.
 tests            the existing tests that compare behaviour across block sizes or sample rates (file :: TEST_CASE), and what they leave out.
Set block_dependent / rate_dependent to "yes" only where you read code that makes it so; "unsure" is an honest answer and a lead.`

const READERS = [
  ...PLUGINS.map(p => ({
    key: p.key, plugin: p.key,
    prompt: `Map how ${p.name} (plugins/${p.key}/) handles host block size and sample rate. ${p.facts}. Read plugins/${p.key}/CLAUDE.md, then the processor (setupProcessing, setActive, process, processParameterChanges, processEvents and what they call inside plugins/${p.key}/src), and follow each call into dsp/include/krate/dsp/ and plugins/shared/src far enough to answer.`,
  })),
  { key: 'shared-infra', plugin: 'shared', prompt: `Map the process-side code of plugins/shared/src/ (midi/ with midi_event_dispatcher.h, parameters/, anything else a Processor calls on the audio thread). For each piece: what it does about sample offsets, parameter points, smoothing and the sample rate, and WHICH plugins use it (grep -rl each header under plugins/*/src) versus which plugins carry their own code for the same job. Also read plugins/shared/CMakeLists.txt for how a new shared process-side header would be added and tested (shared_tests).` },
  { key: 'dsp-core-primitives', plugin: 'shared', prompt: `Map the KrateDSP building blocks in dsp/include/krate/dsp/core/ and primitives/ that carry time: smoothers, LFOs, envelopes (adsr_envelope.h and the like), delay lines, oversampler.h, filters (biquad, one-pole, SVF), random.h, note_value.h / tempo helpers, block-processing helpers. For each: how it receives the sample rate (constructor, prepare, setSampleRate), what it recomputes on a rate change, whether its per-sample and its block API give the same output for any block length, any internal chunking or fixed buffer, and which plugins use it (grep -rl under plugins/*/src). First build the list of headers the plugins actually include:  grep -rhoE '#include <krate/dsp/(core|primitives)/[^>]+>' plugins/*/src | sort | uniq -c | sort -rn  and spend your time in that order.` },
  { key: 'dsp-processors', plugin: 'shared', prompt: `Map the KrateDSP layer-2 processors (dsp/include/krate/dsp/processors/) the plugins include: build the list with  grep -rhoE '#include <krate/dsp/processors/[^>]+>' plugins/*/src | sort | uniq -c | sort -rn  and work down it. For each: its prepare(sampleRate, maxBlock) contract, fixed internal block or hop sizes, control-rate decimation constants, buffers with a fixed capacity, anything advanced once per process call, and which plugins use it.` },
  { key: 'dsp-systems-effects', plugin: 'shared', prompt: `Map the KrateDSP layer-3 systems and layer-4 effects (dsp/include/krate/dsp/systems/, effects/) the plugins include: build the list with  grep -rhoE '#include <krate/dsp/(systems|effects)/[^>]+>' plugins/*/src | sort | uniq -c | sort -rn  and work down it (the plugin engines live here: ruinae, seraphis, vorago, profundum engines, the arpeggiator core, the delay modes). For each: how a host block reaches it (processBlock of any length? fixed chunks?), where control-rate work happens and at what period, what is sized from the rate and the block size, and which plugins use it.` },
]

phase('Understand')
log(`Understand: ${READERS.length} readers (${PLUGINS.length} plugins + ${READERS.length - PLUGINS.length} shared-code areas) answering the same ${CONCERNS.length} concerns`)
const maps = await parallel(READERS.map(r => () =>
  agent(`${CONTEXT}\n\nUNDERSTAND (read-only). ${r.prompt}\n\n${CONCERN_TEXT}\n\n${r.key === 'shared-infra' ? `ALSO: list the directories under plugins/ (ls) and report in oddities any plugin directory other than shared that is NOT in the PLUGINS list above: it is missing from this audit.\n\n` : ''}Do not judge severity and do not write findings; put leads in oddities. Cite file:line throughout.`, { label: `map:${r.key}`, phase: 'Understand', schema: MAP_SCHEMA, model: 'sonnet' })
    .then(m => (m ? { ...m, key: r.key, plugin: r.plugin } : null)),
))
const goodMaps = (maps || []).filter(m => m && m.concerns)
if (goodMaps.length < READERS.length) log(`WARNING: only ${goodMaps.length}/${READERS.length} maps completed (${READERS.filter(r => !goodMaps.find(m => m.key === r.key)).map(r => r.key).join(', ')} missing): finders proceed with partial context`)

const mapText = m => `### ${m.key}\n${m.summary}\nKEY FILES:\n${m.key_files.map(k => `- ${k}`).join('\n')}\nCONCERNS:\n${m.concerns.map(c => `- ${c.concern}: ${c.approach} (${c.where}) [block-dependent: ${c.block_dependent}; rate-dependent: ${c.rate_dependent}]`).join('\n')}\nODDITIES:\n${m.oddities.map(o => `- ${o}`).join('\n')}`
const mapOf = key => goodMaps.find(m => m.key === key)
const SHARED_MAPS = goodMaps.filter(m => m.plugin === 'shared').map(mapText).join('\n\n')
const ALL_MAPS = goodMaps.map(mapText).join('\n\n')
// The side-by-side table: one concern, every plugin's way of handling it.
const CROSS_TABLE = CONCERNS.map(c => `## ${c}\n${goodMaps.map(m => {
  const rows = m.concerns.filter(x => x.concern === c)
  return rows.length ? rows.map(x => `- ${m.key}: ${x.approach} (${x.where}) [block: ${x.block_dependent}, rate: ${x.rate_dependent}]`).join('\n') : `- ${m.key}: (not answered)`
}).join('\n')}`).join('\n\n')

// ---------------------------------------------------------------------------
// Find — a block-size finder and a sample-rate finder per plugin, plus the
// cross-cutting dimensions.
// ---------------------------------------------------------------------------
const DIMENSIONS = [
  ...PLUGINS.flatMap(p => [
    { key: `block:${p.key}`, plugin: p.key, prompt: `BLOCK-SIZE DEPENDENCE in ${p.name} (plugins/${p.key}/ and the dsp/ and plugins/shared code its process path calls). Find every place where the output for the same input can depend on how the host cuts the blocks (bar B1) or where a legal block breaks it (B4: a block of 1, of 8192, a zero-length block, a block larger than an internal capacity). Walk process() from the top: parameter changes, events, the control-rate work, each DSP stage, the output stage. For every hazard of the BLOCK SIZE class, either cite the line that has it or move on. Estimate the size of the difference (a 10 ms smoother stepping once per 512-sample block at 44.1 kHz is about an 11.6 ms staircase) and at which block sizes it shows.` },
    { key: `rate:${p.key}`, plugin: p.key, prompt: `SAMPLE-RATE DEPENDENCE in ${p.name} (plugins/${p.key}/ and the dsp/ and plugins/shared code it uses). Find every quantity that should be the same in Hz, ms, dB, cents or musical time at 44.1 .. 192 kHz and is not (bars B2, B3), and every place a supported rate breaks something (B4: a buffer sized for 44.1 kHz, a cutoff above Nyquist, a coefficient that loses precision at 192 kHz, partials above Nyquist at 44.1 kHz). Follow the sample rate from setupProcessing into every object that needs it: who never receives it, who receives it once and is not told when it changes. For every hazard of the SAMPLE RATE class, either cite the line that has it or move on. Give the size of the error at 96 and 192 kHz against 44.1 kHz.` },
  ]),
  { key: 'dsp-primitives', plugin: null, prompt: `SHARED DSP, layers 0-1 (dsp/include/krate/dsp/core/, primitives/): defects in the building blocks themselves that make their consumers depend on block size or sample rate: a block API that does not equal the per-sample API for every block length, a smoother or LFO whose state advance depends on the call granularity, a prepare that sizes for one rate, coefficients not recomputed in setSampleRate / prepare, a fixed internal buffer. Work from the headers the plugins include most. For each defect name every consuming plugin (grep -rl the header under plugins/*/src).` },
  { key: 'dsp-processors', plugin: null, prompt: `SHARED DSP, layer 2 (dsp/include/krate/dsp/processors/): the same hunt as for the primitives, in the processors the plugins include: fixed hop or chunk sizes whose phase restarts per call, control-rate decimation constants in samples, time constants not derived from the rate, capacities. Name every consuming plugin per defect.` },
  { key: 'dsp-systems-effects', plugin: null, prompt: `SHARED DSP, layers 3-4 (dsp/include/krate/dsp/systems/, effects/): the plugin engines and effects: how a host block of any length is carried through (a fixed-chunk loop that restarts its phase each call makes the control rate follow the host block), where modulation and random draws happen, what is sized from the block size and the rate, what a rate change on a live object leaves stale. Name every consuming plugin per defect.` },
  { key: 'shared-infra', plugin: null, prompt: `plugins/shared/src process-side code (midi/midi_event_dispatcher.h, parameters/ and whatever else a Processor calls on the audio thread): does the dispatcher deliver events with their sample offsets, and do its users apply them there; what the shared parameter helpers do with the points of a queue. And the reverse: which plugins do NOT use the shared piece and carry their own event or parameter loop (name file:line of each private copy).` },
  { key: 'reconfigure-state', plugin: null, prompt: `RE-CONFIGURATION AND STATE across all plugins (${PLUGINS.map(p => p.key).join(', ')}): for each plugin read setupProcessing, setActive, setState and the prepare() calls behind them. What happens when a host calls setActive(false), setupProcessing with another rate or block size, setActive(true) on an instance that has played and holds a loaded state: buffers resized? coefficients recomputed from the stored parameter values? smoothers snapped or left mid-ramp at the old rate? voices, delay contents, phase? Is anything derived from the rate at setState time and not refreshed when the rate changes later (state loaded BEFORE setupProcessing is the common host order; some hosts do the reverse)? Does getState write anything that depends on the rate or block size?` },
  { key: 'host-contract', plugin: null, prompt: `HOST CONTRACT at the edges, across all plugins (${PLUGINS.map(p => p.key).join(', ')}): numSamples == 0 (a flush: are the parameter changes still applied, are null buffers dereferenced); data.numInputs / numOutputs of 0 or a bus with null channel buffers; a block larger than the maxSamplesPerBlock of setupProcessing (hosts must not, but does the plugin overrun or guard?); canProcessSampleSize and a 64-bit request; processMode offline; the silence flags (set truthfully? does a silent-input early return skip state so that the output afterwards depends on how the silence was cut?); getLatencySamples and getTailSamples per rate (rescaled? restartComponent(kLatencyChanged) when the latency changes with a parameter or the rate?); setBusArrangements.` },
  { key: 'transport-tempo', plugin: null, prompt: `TRANSPORT AND TEMPO across all plugins that sync to the host (${PLUGINS.map(p => p.key).join(', ')}; grep for tempo, projectTimeMusic, barPositionMusic, kPlaying): how musical time becomes samples; tempo read once per block and a period derived from it; a tempo change, a loop jump or a start / stop in the middle of a block; a step or LFO boundary that falls inside a block (placed at its sample, or at the next block start?); drift between the plugin's own counter and the host position over many blocks of odd sizes; the same musical period in milliseconds at every sample rate. tools/lint-musical-time-truncation.js already gates truncating casts: look for what it cannot see.` },
  { key: 'duplication', plugin: null, prompt: `DUPLICATION, the shared-code view. Using the side-by-side table (one concern, every plugin's way of handling it), find where two or more plugins implement the same block- or rate-related job separately: the loop that splits a host block at events or into chunks, reading parameter queues, smoothing parameters, converting tempo to samples, sizing buffers from the setup, dispatching MIDI. For each job: which plugins have their own code (file:line each), which already use a shared piece, how the private versions differ in behaviour (that difference is usually where one of them is wrong), and what ONE shared component in dsp/ or plugins/shared would replace them (an existing one first). category "duplication", pattern "duplication"; severity by the defect the duplication hides (medium when the copies agree and are right).` },
  { key: 'test-gaps', plugin: null, prompt: `TEST GAPS. For every plugin and for the shared DSP headers the plugins use most: which block-size or sample-rate behaviour has no test at all? List the existing ones first (grep -rniE "block.?size|sample.?rate" over the test directories for cases that actually compare across sizes or rates, not just construct at one rate), then the gaps: a plugin with no cross-block-size render comparison, no test above 96 kHz, no re-configuration test, no zero-length-block test; a shared smoother / LFO / envelope / delay with no block-versus-sample equivalence test and no rate-scaling test. category "test-gap", pattern "test-gap". One finding per plugin or shared area, listing its gaps; severity low or medium.` },
]

phase('Find')
log(`Find: ${DIMENSIONS.length} finders (${PLUGINS.length * 2} per-plugin, ${DIMENSIONS.length - PLUGINS.length * 2} cross-cutting)`)
const found = await parallel(
  DIMENSIONS.map(d => () =>
    agent(`${CONTEXT}\n\nSIDE-BY-SIDE TABLE from the understanding phase (per concern, how every plugin and shared area handles it; "unsure" marks and oddities are leads):\n${CROSS_TABLE}\n\n${d.plugin && mapOf(d.plugin) ? `MAP OF ${d.plugin}:\n${mapText(mapOf(d.plugin))}\n\nMAPS OF THE SHARED CODE:\n${SHARED_MAPS}` : `ALL MAPS:\n${ALL_MAPS}`}\n\nYOUR DIMENSION: ${d.prompt}\n\nRead the actual code before reporting anything. Quality over quantity: a finding without a concrete file:line you personally read is worthless; one real defect beats ten maybes. Before you set "plugins", grep the other plugins for the same pattern: a finding that names every plugin it occurs in is worth far more than nine copies. Severity: critical = crash, non-finite output, stuck notes or unusable at a supported rate or block size; high = clearly audible difference between block sizes or rates in common use (wrong pitch or time, zipper noise, clicks, level error above 1 dB); medium = measurable breach of a bar that most users would not notice, or an edge configuration; low = quality and test gaps.`, {
      label: `find:${d.key}`,
      phase: 'Find',
      schema: FINDING_SCHEMA,
      model: 'opus',
    }).then(r => (r ? r.findings.map(f => ({ ...f, dimension: d.key, source: 'static' })) : null)),
  ),
)
const failedFinders = DIMENSIONS.filter((_, i) => !found[i]).map(d => d.key)
if (failedFinders.length) log(`WARNING: finders failed/skipped: ${failedFinders.join(', ')} — their dimension is UNCOVERED`)

const deduped = []
const rawStatic = found.filter(Boolean).flat()
dedupInto(deduped, rawStatic, 'static')
log(`${rawStatic.length} raw static findings -> ${deduped.length} after dedup`)

// ---------------------------------------------------------------------------
// Verify — three lenses per finding; a finding's verdict is decided by votes.
// Throttled while the measurement lane still runs, so its next step never
// queues behind a full-width fan-out.
// ---------------------------------------------------------------------------
const LENSES = [
  'CORRECTNESS: re-derive the claimed behaviour from source. Is the code really doing what the finding says, on the path a host actually takes? Trace the call path and the values (which smoother, which period, which buffer size).',
  'CONTEXT: is it guarded elsewhere (a split at event offsets upstream, a clamp, a re-prepare in setActive), intended and documented (a spec under specs/, the plugin manual, a code comment that states the choice), already pinned by a test, or unreachable in a real host? Is it inside the bars (a difference below -80 dB, a deviation under the B2 tolerances)? Does it really occur in every plugin the finding lists (check each one)?',
  'IMPACT: assume the defect is real. Does it produce the claimed consequence at the claimed size? Quantify it (residual in dB at block 32 against 512, cents or ms at 96 and 192 kHz against 44.1 kHz, which settings trigger it); downgrade or upgrade accordingly, and refute if it stays inside the bars for every supported configuration.',
]
async function verifyAll(list, tag) {
  const out = []
  for (let i = 0; i < list.length; ) {
    const size = laneDone ? list.length : 4
    const chunk = list.slice(i, i + size)
    i += chunk.length
    out.push(...(await verifyChunk(chunk, tag)))
  }
  return out
}
async function verifyChunk(list, tag) {
  return parallel(
    list.map(f => () =>
      parallel(
        LENSES.map(lens => () =>
          agent(`${CONTEXT}\n\nA reviewer claims this block-size / sample-rate defect. Your job is to REFUTE it if you can. Lens: ${lens}\n\nFINDING:\n${JSON.stringify(f, null, 2)}\n\nRead ${f.file} around line ${f.line} AND every code path the claim depends on (callers, the shared header it uses, the test that covers it). Default to refuted=true if you cannot positively confirm the defect from source or from the quoted measurement.`, {
            label: `verify:${String(f.file).split('/').pop()}:${f.line}`,
            phase: 'Verify',
            schema: VERDICT_SCHEMA,
            model: 'opus',
          }),
        ),
      ).then(votes => {
        const v = votes.filter(Boolean)
        const refutes = v.filter(x => x.refuted).length
        const verdict = v.length === 0 ? 'UNVERIFIED' : refutes === 0 ? 'CONFIRMED' : refutes === 1 ? 'PLAUSIBLE' : 'REFUTED'
        const ups = v.filter(x => x.severity_adjustment === 'upgrade').length
        const downs = v.filter(x => x.severity_adjustment === 'downgrade').length
        const order = ['low', 'medium', 'high', 'critical']
        let sev = f.severity
        if (ups >= 2) sev = order[Math.min(3, order.indexOf(sev) + 1)]
        else if (downs >= 2) sev = order[Math.max(0, order.indexOf(sev) - 1)]
        return { ...f, verdict, final_severity: sev, verifier_notes: v.map(x => x.reasoning), verify_round: tag }
      }),
    ),
  )
}

phase('Verify')
log(`Verifying ${deduped.length} static findings (3 lenses each) while the measurement lane finishes...`)
const [verifiedStaticRaw, lane] = await parallel([
  () => verifyAll(deduped, 'static'),
  () => lanePromise,
])
const verifiedStatic = (verifiedStaticRaw || []).filter(Boolean)
const laneR = lane || { error: 'the lane promise returned nothing', hooks: [], results: [] }
if (laneR.error) log(`WARNING: measurement lane threw: ${laneR.error}`)

// ---------------------------------------------------------------------------
// Measurement interpretation — one interpreter per plugin turns its rows into
// findings localised in code, then they are verified like the others.
// ---------------------------------------------------------------------------
const probeResults = (laneR.results || []).filter(Boolean)
const measuredPlugins = PLUGINS.filter(p => probeResults.find(r => r.plugin === p.key))
const unmeasured = PLUGINS.filter(p => !measuredPlugins.includes(p)).map(p => p.key)
if (unmeasured.length) log(`No probe measurements for: ${unmeasured.join(', ')}`)
const laneItems = [...((laneR.run && laneR.run.items) || []), ...((laneR.pluginval && laneR.pluginval.items) || [])]

let measured = []
if (measuredPlugins.length || laneItems.length) {
  phase('Find')
  const interp = await parallel(PLUGINS.filter(p => measuredPlugins.includes(p) || laneItems.some(i => String(i.plugin).toLowerCase() === p.key)).map(p => () => {
    const r = probeResults.find(x => x.plugin === p.key)
    const items = laneItems.filter(i => String(i.plugin).toLowerCase() === p.key)
    return agent(`${CONTEXT}\n\nMAP OF ${p.key}:\n${mapOf(p.key) ? mapText(mapOf(p.key)) : '(the map failed; read the code)'}\n\nMAPS OF THE SHARED CODE:\n${SHARED_MAPS}\n\n${PROBE_SPEC}\n\nMEASUREMENTS of ${p.name} (facts produced by running the real Processor; the hook file that defined the scenarios is ${OUT_DIR}/probes/block_rate_probe_${p.key}.cpp.txt, the harness ${OUT_DIR}/probes/block_rate_probe.h.txt, every row ${OUT_DIR}/probes/rows-${p.key}.csv):\n${JSON.stringify(r || { ran: false }, null, 1)}\n\nCRASHES AND PLUGINVAL RESULTS for ${p.name}:\n${JSON.stringify(items, null, 1)}\n\nTurn these into FINDINGS, one per CAUSE, not one per row. For each cluster: read the scenario in the hook file (what was playing where the difference starts), then read the plugin code and find the line that produces it; the signature tells you where to look (a difference that starts at an automation point and grows with the block size is a parameter read once per block or a per-block smoother; one that starts at a note-on and is a few samples wide is an event applied at block start; one that runs through a steady hold is control-rate work tied to the block; a rate deviation in one feature points at one time constant). Cite the code file:line as the finding's site and the cluster (name, worst value, configurations) as evidence. Open the rows CSV (grep it, never read it whole) when you need the exact rows. BEFORE blaming the plugin, check the harness and the hook file for that measurement: a scenario that asks for something the plugin does not promise, an automation the header delivers wrongly, a feature measured on a signal that cannot show it (a pitch on a noise preset) is NOT a finding: say so in a finding with category "measured-harness" and severity low, so the report can list it. A determinism failure is a finding of its own (name where the non-repeatable state comes from). A cluster you cannot localise stays a finding with the hook scenario as its site, pattern "other" and the words "not localised" in problem. Crashes and pluginval failures: one finding each, with the configuration. category must start with "measured-" (measured-block, measured-rate, measured-reconfigure, measured-contract, measured-state, measured-event-out, measured-determinism, measured-pluginval, measured-crash, measured-harness). Set plugins to ["${p.key}"] plus any other plugin where you see the same code. Evidence must quote the numbers verbatim.`, {
      label: `find:measured:${p.key}`,
      phase: 'Find',
      schema: FINDING_SCHEMA,
      model: 'opus',
    }).then(x => (x ? x.findings.map(f => ({ ...f, dimension: `measured:${p.key}`, source: 'measured' })) : null))
  }))
  const fresh = (interp || []).filter(Boolean).flat()
  const list = []
  dedupInto(list, fresh, 'measured')
  // A measured finding that repeats a verified static one corroborates it and is not verified twice.
  measured = list.filter(f => {
    const dup = verifiedStatic.find(g => isDup(g, f))
    if (dup) {
      dup.corroborated_by_measurement = (dup.corroborated_by_measurement || []).concat(f.evidence)
      dup.plugins = [...new Set([...(dup.plugins || []), ...(f.plugins || [])])]
    }
    return !dup
  })
  log(`${fresh.length} measured findings -> ${measured.length} new (the others corroborate static findings)`)
}
phase('Verify')
const verifiedMeasured = measured.length ? (await verifyAll(measured, 'measured')).filter(Boolean) : []

// Finding ids are BR-nnn.
let verified = [...verifiedStatic, ...verifiedMeasured]
verified.forEach((f, i) => { f.id = `BR-${String(i + 1).padStart(3, '0')}` })
const tally = list => ({
  confirmed: list.filter(f => f.verdict === 'CONFIRMED').length,
  plausible: list.filter(f => f.verdict === 'PLAUSIBLE').length,
  refuted: list.filter(f => f.verdict === 'REFUTED').length,
  unverified: list.filter(f => f.verdict === 'UNVERIFIED').length,
})
log(`Round 1 verdicts: ${JSON.stringify(tally(verified))}`)

// ---------------------------------------------------------------------------
// Critique — what is missing, then one bounded follow-up round.
// ---------------------------------------------------------------------------
const laneSummary = [
  `instrument: ${laneR.instrument ? (laneR.instrument.ready ? `ready. ${laneR.instrument.self_test}` : `NOT ready: ${laneR.instrument.problem}`) : 'not run'}`,
  `hook files: ${(laneR.hooks || []).filter(Boolean).map(h => `${h.plugin}${h.written ? '' : ' (NOT written)'}: ${(h.scenarios || []).length} scenarios; not covered: ${(h.not_covered || []).join('; ') || 'none'}`).join(' | ') || 'none'}`,
  `built: ${(laneR.built || []).join(', ') || 'none'}; not built: ${(laneR.unbuilt || []).join(', ') || 'none'}`,
  `run: ${laneR.run ? laneR.run.summary : 'not run'}`,
  `rows: ${probeResults.map(r => `${r.plugin}: ${r.summary}`).join(' | ') || 'none'}`,
  `pluginval: ${laneR.pluginval ? laneR.pluginval.summary : 'not run'}`,
].join('\n')

phase('Critique')
const critique = await agent(`${CONTEXT}\n\nYou are the COMPLETENESS CRITIC of this audit. Below is everything it produced so far. Ask: what is missing? Which plugin, shared header or hazard class got no finder attention (compare the dimension list and the maps against the files under each plugin's src/ and the dsp/ headers the plugins include)? Which measurement did not run, or ran without a scenario for a feature a static finder flagged? Which plugin has many measured failures with no static finding that explains them, or the reverse: a confirmed static finding the probe should have shown and did not (then one of the two is wrong: which)? Which REFUTED finding was refuted for a weak reason (a skeptic citing intent without a document or code line, or refuting on severity rather than existence)? Which CONFIRMED finding has verifier notes that disagree with each other? Which finding lists too few plugins (the same code exists elsewhere)?\n\nDIMENSIONS RUN: ${DIMENSIONS.map(d => d.key).join(', ')}${failedFinders.length ? ` (FAILED: ${failedFinders.join(', ')})` : ''}\nPLUGINS WITHOUT MEASUREMENTS: ${unmeasured.join(', ') || 'none'}\n\nMEASUREMENT LANE:\n${laneSummary}\n\nSIDE-BY-SIDE TABLE:\n${CROSS_TABLE}\n\nALL FINDINGS WITH VERDICTS (id, verdict, severity, pattern, plugins, title, file:line, verifier notes):\n${verified.map(f => `${f.id} [${f.verdict}/${f.final_severity}] {${f.pattern}} (${(f.plugins || []).join(',')}) ${f.title} — ${f.file}:${f.line}\n  notes: ${(f.verifier_notes || []).map(n => String(n).slice(0, 300)).join(' || ')}`).join('\n')}\n\nSpot-check the code where you doubt a verdict. Return up to 6 follow-up finder prompts, each naming concrete files and one hazard class, and the IDs of refuted findings that deserve a tie-break.`, {
  label: 'critique:completeness',
  phase: 'Critique',
  schema: CRITIQUE_SCHEMA,
  model: 'fable',
})

let followupAdded = 0
let rejudged = 0
if (critique) {
  log(`Critic: ${critique.gaps.length} gaps, ${critique.followup_finders.length} follow-up finders, ${critique.rejudge_ids.length} re-judgements`)
  if (critique.followup_finders.length > 6) log(`Critic returned ${critique.followup_finders.length} follow-up finders; only the first 6 run`)
  const [followFound, rejudgeVotes] = await parallel([
    () =>
      parallel(
        critique.followup_finders.slice(0, 6).map(d => () =>
          agent(`${CONTEXT}\n\nSIDE-BY-SIDE TABLE:\n${CROSS_TABLE}\n\nALREADY REPORTED (do not repeat these; find what they missed):\n${verified.map(f => `- ${f.title} — ${f.file}:${f.line}`).join('\n')}\n\nYOUR FOLLOW-UP DIMENSION (from the completeness critic): ${d.prompt}\n\nRead the actual code before reporting anything; cite file:line you personally read. This is read-only: no builds, no probe files (the measurement lane is finished and its temporary files are gone; the harness and hook files are preserved as text under ${OUT_DIR}/probes/ and the rows as CSV beside them, which you may read).`, {
            label: `find2:${d.key}`,
            phase: 'Find',
            schema: FINDING_SCHEMA,
            model: 'opus',
          }).then(r => (r ? r.findings.map(f => ({ ...f, dimension: `followup:${d.key}`, source: 'followup' })) : null)),
        ),
      ),
    () =>
      parallel(
        critique.rejudge_ids
          .map(id => verified.find(f => f.id === id && f.verdict === 'REFUTED'))
          .filter(Boolean)
          .map(f => () =>
            agent(`${CONTEXT}\n\nTIE-BREAK. Skeptics refuted this finding; the completeness critic doubts the refutation. Read the code yourself and rule. Set refuted=true only if the code positively shows the defect cannot occur or stays inside the bars.\n\nFINDING:\n${JSON.stringify(f, null, 2)}`, {
              label: `rejudge:${f.id}`,
              phase: 'Verify',
              schema: VERDICT_SCHEMA,
              model: 'fable',
            }).then(v => ({ id: f.id, v })),
          ),
      ),
  ])
  for (const r of (rejudgeVotes || []).filter(Boolean)) {
    const f = verified.find(x => x.id === r.id)
    if (f && r.v && !r.v.refuted) {
      f.verdict = 'PLAUSIBLE'
      f.verifier_notes = (f.verifier_notes || []).concat(`TIE-BREAK upheld: ${r.v.reasoning}`)
      rejudged++
    }
  }
  const freshFollow = []
  const rawFollow = (followFound || []).filter(Boolean).flat()
  dedupInto(freshFollow, rawFollow, 'followup')
  const novel = freshFollow.filter(f => !verified.find(g => isDup(g, f)))
  log(`Follow-up: ${rawFollow.length} raw -> ${novel.length} novel; verifying...`)
  const verifiedFollow = (novel.length ? await verifyAll(novel, 'followup') : []).filter(Boolean)
  verifiedFollow.forEach((f, i) => { f.id = `BR-${String(verified.length + i + 1).padStart(3, '0')}` })
  verified = verified.concat(verifiedFollow)
  followupAdded = verifiedFollow.length
}

const surviving = verified.filter(f => f.verdict === 'CONFIRMED' || f.verdict === 'PLAUSIBLE')
const refuted = verified.filter(f => f.verdict === 'REFUTED')
const unverified = verified.filter(f => f.verdict === 'UNVERIFIED')
log(`Final: ${surviving.length} surviving (${tally(surviving).confirmed} CONFIRMED, ${tally(surviving).plausible} PLAUSIBLE), ${refuted.length} refuted, ${unverified.length} unverified`)

const sevOrder = { critical: 0, high: 1, medium: 2, low: 3 }
const verdictOrder = f => (f.verdict === 'CONFIRMED' ? 0 : 1)
const sortedSurviving = [...surviving].sort((a, b) => (sevOrder[a.final_severity] - sevOrder[b.final_severity]) || (verdictOrder(a) - verdictOrder(b)) || String(a.id).localeCompare(String(b.id)))
const capNotes = (f, n) => ({ ...f, verifier_notes: (f.verifier_notes || []).map(s => (String(s).length > n ? `${String(s).slice(0, n)} [...]` : String(s))) })
const digestOf = f => ({ id: f.id, title: f.title, severity: f.final_severity, verdict: f.verdict, category: f.category, pattern: f.pattern, plugins: f.plugins, at: `${f.file}:${f.line}`, fix: String(f.suggested_fix).slice(0, 400), shared_fix: String(f.shared_fix).slice(0, 300) })
// Pattern x plugin: the mechanical picture of where one fix can serve many plugins.
const patternRows = PATTERNS.map(pt => {
  const fs = sortedSurviving.filter(f => f.pattern === pt)
  const plugs = [...new Set(fs.flatMap(f => f.plugins || []))]
  return { pattern: pt, findings: fs.map(f => f.id), plugins: plugs }
}).filter(r => r.findings.length)
const PATTERN_TABLE = patternRows.map(r => `- ${r.pattern}: ${r.findings.length} finding(s) in ${r.plugins.length} place(s) [${r.plugins.join(', ')}] — ${r.findings.join(' ')}`).join('\n')
log(`Patterns that occur in more than one plugin: ${patternRows.filter(r => r.plugins.filter(x => x !== 'shared').length > 1).map(r => `${r.pattern} (${r.plugins.length})`).join(', ') || 'none'}`)

// ---------------------------------------------------------------------------
// Design — the shared code the fixes are built on. Three independent
// architectures, three judges, one synthesis, one adversarial challenge.
// ---------------------------------------------------------------------------
phase('Design')
const DESIGN_INPUT = `ROOT-CAUSE PATTERNS ACROSS PLUGINS (pattern: findings, where):\n${PATTERN_TABLE || '(no surviving findings)'}\n\nSIDE-BY-SIDE TABLE (how every plugin handles each concern today):\n${CROSS_TABLE}\n\nMAPS OF THE SHARED CODE (what already exists to build on):\n${SHARED_MAPS}\n\nDIGEST OF EVERY SURVIVING FINDING:\n${JSON.stringify(sortedSurviving.map(digestOf), null, 1)}`
const DESIGN_RULES = `DESIGN RULES: (1) Shared code first: every pattern that occurs in more than one plugin gets ONE implementation in dsp/ (the right layer; lower layers only) or plugins/shared/src/, and every affected plugin adopts it, refactored as far as that takes. (2) Reuse before new: grep for an existing component before proposing one (name it with its path and say "existing" or "extend-existing"); a new class name must not exist anywhere in dsp/ or plugins/ (ODR). (3) The 44.1 kHz / 512-sample render of every factory preset should stay as it is wherever the bars allow; where reaching the null bar must change it (a parameter that stepped per block becomes smooth), say so per plugin and make it a ruling for the user with options and your recommendation. (4) Real-time rules: nothing allocates, locks or throws in process(); capacities are reserved in prepare. (5) CPU: say what the design costs per sample or per block and where a plugin with a tight CPU budget needs care; budgets are never relaxed. (6) No added latency unless a ruling asks for it. (7) Every surviving finding is either resolved by a shared component or listed as plugin-local with the reason. (8) The design must be testable by the permanent probe (the promoted form of ${OUT_DIR}/probes/block_rate_probe.h.txt) and by unit tests of each shared component alone.`
const ANGLES = [
  { key: 'host-block-adapter', text: 'ONE process-side layer in plugins/shared/src that normalises what the host hands a plugin: it splits each host block at event offsets and parameter points and at a fixed control tick that keeps its phase across host blocks, and hands the plugin sub-blocks with sample-accurate events and parameter values; each plugin\'s process() is refactored to render such sub-blocks. Push as much as possible into that layer.' },
  { key: 'dsp-building-blocks', text: 'NO plugin-level framework: make every shared DSP building block (smoothers, LFOs, envelopes, modulation sources, random ticks, delay and time helpers) independent of call granularity and correct at every rate, with one API, and have each plugin replace its private code by those blocks. Push as much as possible into dsp/.' },
  { key: 'least-change', text: 'The SMALLEST change that reaches the bars while keeping today\'s 44.1 kHz / 512-sample sound closest: start from whichever plugin or component already passes (the measurements and the side-by-side table show which), lift its approach into shared code, and move the others onto it step by step. Prefer extending existing shared components over new ones.' },
]
const proposals = (await parallel(ANGLES.map(a => () =>
  agent(`${CONTEXT}\n\nYou are an ARCHITECT. Design the shared code on which the fixes of this audit are built, from this angle: ${a.text}\n\n${DESIGN_RULES}\n\nRead the code you build on and the code you replace before you answer; verify every claim of the form "plugin X already does this right" in X's source.\n\n${DESIGN_INPUT}`, { label: `design:${a.key}`, phase: 'Design', schema: PROPOSAL_SCHEMA, model: 'opus' })
    .then(p => (p ? { ...p, angle: a.key } : null)),
))).filter(Boolean)
if (proposals.length < ANGLES.length) log(`WARNING: only ${proposals.length}/${ANGLES.length} design proposals came back`)

const JUDGE_LENSES = [
  'SHARED CODE: how much duplicated plugin-local code does it remove, how many findings does one component resolve, does it reuse what exists, and does anything stay duplicated that need not?',
  'RISK: how much does the 44.1 kHz / 512 render of the factory presets change, what does it cost in CPU on the heaviest plugins, is it real-time safe, and how likely is a regression the probe cannot see?',
  'FEASIBILITY: can it be built as small tasks that run in parallel across plugins, can each shared component be tested alone, how large is the refactor of the largest process() function, and is the migration order clear?',
]
const scores = proposals.length > 1
  ? (await parallel(JUDGE_LENSES.map((lens, i) => () =>
      agent(`${CONTEXT}\n\nYou are a JUDGE of ${proposals.length} shared-code designs for the fixes of this audit. Score each from 0 to 10 under this lens only: ${lens}\nSpot-check the code behind the claims that decide your score. Name the winner under your lens and, for each proposal, the one idea worth keeping whichever wins.\n\n${DESIGN_RULES}\n\nROOT-CAUSE PATTERNS:\n${PATTERN_TABLE}\n\nPROPOSALS:\n${JSON.stringify(proposals, null, 1)}`, { label: `design:judge-${i + 1}`, phase: 'Design', schema: SCORE_SCHEMA, model: 'opus' }),
    ))).filter(Boolean)
  : []

const designPrompt = extra => `${CONTEXT}\n\nYou write the SHARED-CODE DESIGN of this audit: the document the fix plan is built on. Take the best-scored proposal as the base and graft the ideas the judges marked worth keeping; where the judges disagree, decide and say why. Read the code where a decision depends on it.\n\n${DESIGN_RULES}\n\nWrite ${OUT_DIR}/shared-design.md with the Write tool (create the directory):\n# Block size and sample rate: shared-code design — ${DATE}\n## 1. Decision — the architecture in one paragraph, and why this one (the judges' scores in a small table).\n## 2. Shared components — one "### <name>" per component: location (and layer), status (existing / extend-existing / new; for new: the grep that shows the name is free), the API a plugin calls (signatures), the contract (what makes its output independent of block size and correct at every rate; real-time guarantees; capacities reserved where), its own unit tests, the patterns and finding ids it resolves, the plugins that adopt it, the plugin-local code it replaces (paths).\n## 3. Per plugin — one "### <Plugin>" each: what changes in its process path, in order; what stays; its risk; what its 44.1 kHz / 512 render gains or loses.\n## 4. Order of work — which components first, which plugins can adopt in parallel, what must not start before what.\n## 5. Rulings for the user — a table: question, options, recommendation, what the plan assumes until the user answers. Every decision that changes how a factory preset sounds at 44.1 kHz / 512, adds latency, or drops a behaviour goes here.\n## 6. Stays plugin-local — finding id, plugin, why no shared component fits.\n## 7. The permanent guard — how the measurement probe (${OUT_DIR}/probes/block_rate_probe.h.txt) becomes tests/test_helpers/block_rate_probe.h with one entry function every plugin's tests call, a per-plugin baseline of today's failing rows that only shrinks (an unlisted failing row fails the test, and so does a listed row that now passes), a lint tools/lint-block-rate-probe.js (with --self-test) shaped like tools/lint-process-allocation-probe.js, its lines in .github/workflows/ci.yml and tools/hooks/guard-ci-gates.js, and the rule in the root CLAUDE.md.\nReturn the path, a summary, the components, the rulings and the plugin-local list exactly as written in the document.\n\n${extra}`
let design = null
if (sortedSurviving.length) {
  design = await agent(designPrompt(`JUDGES' SCORES:\n${JSON.stringify(scores, null, 1)}\n\nPROPOSALS:\n${JSON.stringify(proposals, null, 1)}\n\n${DESIGN_INPUT}`), { label: 'design:synthesis', phase: 'Design', schema: DESIGN_SCHEMA, model: 'fable' })
  if (design) {
    const challenge = await agent(`${CONTEXT}\n\nYou CHALLENGE the shared-code design ${OUT_DIR}/shared-design.md (read it whole). Try to break it; default to finding a gap. Check: (1) every surviving finding id below is resolved by a named component or listed as plugin-local with a reason that holds: list the ones that are neither; (2) no component marked "new" duplicates something that exists (grep dsp/ and plugins/shared for the job it does, not only its name), and no new class name is taken; (3) every claim about what a plugin or component does today is true in the code; (4) layer rules (a dsp/ component includes only lower layers; nothing in dsp/ includes plugins/) and real-time rules hold; (5) a plugin whose process path cannot adopt a component the way section 3 says (read that plugin's process()); (6) a change to the 44.1 kHz / 512 sound, an added latency or a dropped behaviour that is not in section 5. Edit nothing.\n\nSURVIVING FINDINGS:\n${JSON.stringify(sortedSurviving.map(digestOf), null, 1)}`, { label: 'design:challenge', phase: 'Design', schema: CHALLENGE_SCHEMA, model: 'opus' })
    if (challenge && !challenge.ok && challenge.gaps.length) {
      log(`Design challenge: ${challenge.gaps.length} gap(s); the design is revised once`)
      const revised = await agent(designPrompt(`THIS IS A REVISION. ${OUT_DIR}/shared-design.md exists (read it). A challenger found the gaps below: fix each one in the document (rewrite the file in place; keep what was right), or, where the challenger is wrong, keep the text and add one line under the affected section saying why, with file:line.\n\nGAPS:\n${JSON.stringify(challenge.gaps, null, 1)}\n\n${DESIGN_INPUT}`), { label: 'design:revision', phase: 'Design', schema: DESIGN_SCHEMA, model: 'fable' })
      if (revised) design = { ...revised, challenge_gaps: challenge.gaps }
      else design = { ...design, challenge_gaps: challenge.gaps, revision_failed: true }
    }
  } else {
    log('WARNING: the design synthesis failed; the plan is cut without shared-design.md (the planner falls back to the proposals)')
  }
} else {
  log('No surviving findings: no design, no fix plan')
}

// ---------------------------------------------------------------------------
// Synthesize — report.md and fix-plan.md as part files, one brief per task.
// ---------------------------------------------------------------------------
phase('Synthesize')
const REPORT_PARTS = `${OUT_DIR}/report-parts`
const PLAN_PARTS = `${OUT_DIR}/fix-plan-parts`
const TASKS_DIR = `${OUT_DIR}/tasks`
const sevName = s => s.charAt(0).toUpperCase() + s.slice(1)
const sevCount = s => sortedSurviving.filter(f => f.final_severity === s).length
const PART_RULES = `Write ONLY the part file named below, with the Write tool (it creates the directory). It is one piece of a larger markdown document that is joined from parts in file-name order, so: no document title, no table of contents, no closing remarks, and use exactly the heading levels you are told. If the content is long, write the file in several steps (Write the first portion, then append the rest with Edit) rather than shortening it. Do not touch any other file.`
const STATS_LINE = `plugins audited ${PLUGINS.length} (${PLUGINS.map(p => p.key).join(', ')}), raw static findings ${rawStatic.length}, deduped ${deduped.length}, measured ${measured.length}, follow-up ${followupAdded}, confirmed ${tally(surviving).confirmed}, plausible ${tally(surviving).plausible}, refuted ${refuted.length}, unverified ${unverified.length}, tie-breaks upheld ${rejudged}, finders failed: ${failedFinders.join(', ') || 'none'}, plugins without measurements: ${unmeasured.join(', ') || 'none'}`
const FINDING_FORMAT = `Each finding: heading "#### <id> — <title>", a line with severity / verdict / category / pattern / plugins / dimension(s) incl. also_flagged_by and corroborated_by_measurement when present, then file:line (as a markdown link relative to the repo root), Problem, Why wrong (which bar), Consequence, Evidence, Suggested fix, Shared fix, and "Verifier notes" as a short bullet list (compress each note to its key sentence, keep the file:line citations). Do NOT drop or merge findings; do not soften verdicts; keep the order given.`

const reportJobs = []
reportJobs.push({
  file: '00-summary.md', label: 'synthesize:report-summary', model: 'fable',
  prompt: `You are writing the OPENING of the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT. Audience: the repo owner and coding agents that will fix things; it must stand alone (no reference to "this session").\n\nDATE: ${DATE}. HEAD: run  git rev-parse --short HEAD . Plugin versions: read plugins/<key>/version.json for each audited plugin.\n\nCONTENT:\n1. "# Block size and sample rate audit — ${DATE}", then date, commit, the plugin versions, and "## 1. Executive summary": the bars (B1..B4, the user's rulings of 2026-12-02, in four lines), what was audited and how (${DIMENSIONS.length} static dimensions, a measurement probe through each plugin's real Processor, the pluginval rate x block matrix, 3-lens adversarial verification, a critic round, a judged shared-code design), then the answer the owner wants first: a table with one row per plugin: block-size bar met? (worst null residual and at which block size), every rate works? (worst deviation and at which rate), number of surviving findings by severity. Take the numbers from the measurement summaries below; a plugin without measurements says "not measured". Then the headline defects grouped by root-cause pattern (the pattern table below), with ids, and one paragraph on the shared-code design (${OUT_DIR}/shared-design.md) and the fix plan (fix-plan.md next to this file, one brief per task under tasks/, executed by .claude/workflows/block-rate-fix.js). Then the list of sections: 2 Statistics, 3 Measurements, 4 How each plugin handles block size and sample rate, 5 Findings, Appendices A-D.\n2. "## 2. Statistics": a table of: ${STATS_LINE}; a table of surviving findings by severity (critical ${sevCount('critical')}, high ${sevCount('high')}, medium ${sevCount('medium')}, low ${sevCount('low')}); one by pattern x plugin (from the pattern table).\n\nPATTERN TABLE:\n${PATTERN_TABLE}\n\nMEASUREMENT SUMMARIES:\n${JSON.stringify(probeResults.map(r => ({ plugin: r.plugin, summary: r.summary, matrix: r.matrix })), null, 1)}\n\nDIGEST OF EVERY SURVIVING FINDING:\n${JSON.stringify(sortedSurviving.map(digestOf), null, 1)}`,
})
reportJobs.push({
  file: '10-measure-00-method.md', label: 'synthesize:report-method', model: 'opus',
  prompt: `You are writing the start of section 3 of the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT.\n\n"## 3. Measurements", then "### 3.1 Method": what the probe does, from its specification below and from the preserved sources (${OUT_DIR}/probes/block_rate_probe.h.txt is the harness; block_rate_probe_<plugin>.cpp.txt are the scenarios per plugin; rows-<plugin>.csv hold every row): the checks, the block sizes and rates, the thresholds, what a scenario is, the self-test that proves the probe sees planted defects (quote its result lines). Then "### 3.2 Lane": a table of the lane's steps with their result (instrument, hook files per plugin with their scenario count and what each could NOT cover, build, run with the GATE line and wall clock, pluginval, cleanup with tree_clean), and "### 3.3 pluginval rate x block matrix": per plugin the exit code and every failure with its configuration. A step that did not run gets the line "Not run." and the reason.\n\n${PROBE_SPEC}\n\nLANE:\n${JSON.stringify({ instrument: laneR.instrument || null, hooks: laneR.hooks || [], built: laneR.built || [], unbuilt: laneR.unbuilt || [], run: laneR.run || null, pluginval: laneR.pluginval || null, cleanup: laneR.cleanup || null, error: laneR.error || null }, null, 1)}`,
})
probeResults.forEach((r, i) => {
  reportJobs.push({
    file: `10-measure-${pad2(i + 1)}-${r.plugin}.md`, label: `synthesize:report-measure-${r.plugin}`, model: 'sonnet',
    prompt: `You are writing one subsection of section 3 of the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT: the measurements of ${r.plugin}.\n\n"### 3.${i + 4} ${(ROSTER.find(p => p.key === r.plugin) || { name: r.plugin }).name}": the summary, the two matrix tables as given (block size -> worst null residual; sample rate -> worst deviation per feature), then a table of EVERY non-ok cluster (name, check, scenarios, configurations, metric, value, threshold, verdict, signature) and, per cluster, the BR-id of the finding that explains it (match by the cluster name or its numbers in the finding's evidence; "-" when none). Link the full rows: ${OUT_DIR}/probes/rows-${r.plugin}.csv and the scenario source ${OUT_DIR}/probes/block_rate_probe_${r.plugin}.cpp.txt. These tables are the baseline the fixes are measured against: keep every number.\n\nRESULT:\n${JSON.stringify(r, null, 1)}\n\nMEASURED FINDINGS OF THIS PLUGIN (id, title, evidence):\n${JSON.stringify(sortedSurviving.filter(f => f.dimension === `measured:${r.plugin}` || (f.corroborated_by_measurement && (f.plugins || []).includes(r.plugin))).map(f => ({ id: f.id, title: f.title, evidence: String(f.evidence).slice(0, 600) })), null, 1)}`,
  })
})
reportJobs.push({
  file: '20-side-by-side.md', label: 'synthesize:report-side-by-side', model: 'opus',
  prompt: `You are writing section 4 of the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT: "## 4. How each plugin handles block size and sample rate". One "### 4.n <concern>" per concern below: a table with one row per plugin and shared area (approach, where as a file:line link, block-dependent, rate-dependent), then two or three sentences on what the row comparison shows: which plugins do the same job in different ways, which way meets the bars, and which shared component (see ${OUT_DIR}/shared-design.md if it exists) replaces the private versions. Keep every row.\n\nSIDE-BY-SIDE TABLE:\n${CROSS_TABLE}`,
})
const findingChunks = sliceBy(sortedSurviving, 20)
findingChunks.forEach((chunk, i) => {
  const groupStarts = chunk.filter((f, j) => (j === 0 ? (i === 0 || findingChunks[i - 1][findingChunks[i - 1].length - 1].final_severity !== f.final_severity) : chunk[j - 1].final_severity !== f.final_severity))
  reportJobs.push({
    file: `3${pad2(i)}-findings.md`, label: `synthesize:report-findings-${i + 1}`, model: 'opus',
    prompt: `You are writing part ${i + 1} of ${findingChunks.length} of section 5 (Findings) of the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT. Findings are grouped critical -> high -> medium -> low, CONFIRMED before PLAUSIBLE within a group; the input below is already in that order.\n\nHEADINGS: ${i === 0 ? 'start with "## 5. Findings". ' : ''}${groupStarts.length ? groupStarts.map(f => `immediately before ${f.id} write "### ${sevName(f.final_severity)} (${sevCount(f.final_severity)})"`).join('; ') : 'no group heading in this part (it continues the previous group)'}. Nothing else above the "####" finding headings.\n\n${FINDING_FORMAT}\n\nFINDINGS (${chunk.length}):\n${JSON.stringify(chunk.map(f => capNotes(f, 2500)), null, 1)}`,
  })
})
reportJobs.push({
  file: '90-appendices.md', label: 'synthesize:report-appendices', model: 'sonnet',
  prompt: `You are writing the appendices of the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT.\n"## Appendix A — Refuted findings": a table of id, title, file:line, one-line refutation reason each (so nobody re-finds them; take the reason from the verifier notes).\n"## Appendix B — Unverified findings": a table, or "None." when empty.\n"## Appendix C — Critic gaps": the critic's gap list verbatim (kind, detail).\n"## Appendix D — Rulings for the user": the design's rulings as a table (question, options, recommendation), or "None." when empty; the fix plan repeats the ones that stop a task.\n\nREFUTED:\n${JSON.stringify(refuted.map(f => ({ id: f.id, title: f.title, file: f.file, line: f.line, verifier_notes: capNotes(f, 800).verifier_notes })), null, 1)}\n\nUNVERIFIED:\n${JSON.stringify(unverified.map(f => ({ id: f.id, title: f.title, file: f.file, line: f.line })), null, 1)}\n\nCRITIC GAPS:\n${JSON.stringify(critique ? critique.gaps : [], null, 1)}\n\nDESIGN RULINGS:\n${JSON.stringify(design ? design.rulings : [], null, 1)}`,
})
const runPart = (dir, j) =>
  agent(`${CONTEXT}\n\n${PART_RULES}\nPART FILE: ${dir}/${j.file}\n\n${j.prompt}\n\nReturn the path and a summary.`, { label: j.label, phase: 'Synthesize', schema: DOC_SCHEMA, model: j.model })

// ---- Fix plan: one planner cuts the tasks from the design; brief writers write ONE self-contained brief per task ----
const PLAN_FLAGS = ['CROSS-PLUGIN IMPACT', 'REFERENCE-SOUND', 'CPU', 'BASELINE', 'STATE-COMPAT', 'PRESET-IMPACT', 'THREADING', 'MACOS', 'UI', 'VERIFY-FIRST']
const TARGET_TABLE = ROSTER.map(p => `${p.key}: tests ${p.exe}${p.also ? ` (+ ${p.also.split(' ')[0]} for any DSP / output change)` : ''}, bundle ${p.name}, tidy -Target ${p.key}`).join('; ')
const TOUCH_RULES = `TOUCHES (this decides which tasks may run at the same time, so be exact; re-read the code):
- touches lists every EXISTING file the task edits, each with the symbols it edits: a qualified function or method name ("Processor::process", "ParameterSmoother::prepare"); for a function longer than about 300 lines that several tasks edit, a region name "<Function>:<region>" from the list in the plan head's "## Parallel execution" section (the planner defines them; use exactly those names); "*" when the task changes the file as a whole (moves code, edits most functions, an .uidesc or a generated file); "+" when the task only ADDS lines at a place other tasks also add to (a test file's line in a CMakeLists.txt source list, a new member, a new include, a row removed from a baseline file counts as "+").
- creates lists every NEW file (tests included), repo-relative.
- Two tasks may run in parallel when they share no (file, symbol) pair other than "+" and create no common file. Tasks in different plugins are file-disjoint by nature: keep them that way (one task = one plugin, or one shared component).
- Leave out the generated files specs/_architecture_/symbols.json, specs/_architecture_/repo-map.json and specs/INDEX.md (they are regenerated when tasks are merged) and files under ${OUT_DIR}/.
- Repo-relative paths with forward slashes.`
const PLAN_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['phases', 'tasks'],
  properties: {
    phases: {
      type: 'array',
      items: { type: 'object', additionalProperties: false, required: ['n', 'name', 'goal'], properties: { n: { type: 'integer' }, name: { type: 'string' }, goal: { type: 'string', description: 'one sentence' } } },
    },
    tasks: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['task_id', 'phase', 'title', 'finding_ids', 'prerequisites', 'flags', 'estimate_min', 'model', 'exclusive', 'ruling', 'ruling_question'],
        properties: {
          task_id: { type: 'string', description: 'T<phase>.<n>' },
          phase: { type: 'integer' },
          title: { type: 'string', description: 'starts with the plugin name or "Shared:"' },
          finding_ids: { type: 'array', items: { type: 'string' }, description: 'a finding belongs to exactly ONE task. A finding that spans plugins belongs to the task that builds its shared component; each plugin\'s adoption task then names the finding in its brief text, not here. A task with no finding of its own (a pure adoption, the guard, the lint) takes the id "GUARD" / "ADOPT" followed by its task id, e.g. "ADOPT-T3.4"' },
          prerequisites: { type: 'array', items: { type: 'string' }, description: 'task ids whose CODE this task builds on (the shared component it adopts, the probe it extends); NOT tasks that merely edit the same file' },
          flags: { type: 'array', items: { type: 'string', enum: PLAN_FLAGS } },
          estimate_min: { type: 'integer' },
          model: { type: 'string', enum: ['opus', 'sonnet'], description: 'opus: a shared component, a process-path refactor, anything that changes real-time or DSP behaviour, ruling-driven tasks. sonnet: mechanical tasks (wiring a test, a baseline file, a lint, docs, a test-gap fill)' },
          exclusive: { type: 'boolean', description: 'true when the task must run with no other task beside it: it regenerates factory presets, changes build configuration beyond one added source line, or moves code across a file many tasks touch' },
          ruling: { type: 'string', enum: ['none', 'before', 'after_verification', 'after_result'], description: 'before = the user must choose before any code changes (a design ruling of shared-design.md section 5 the task depends on); after_verification = the VERIFY-FIRST test runs first and the user rules only if the finding is confirmed; after_result = the task is finished and then waits for the user to accept its result (the 44.1 kHz / 512 sound changed beyond the tolerances); none otherwise' },
          ruling_question: { type: 'string', description: 'the question for the user with the option this plan assumes, or "" when ruling is none' },
        },
      },
    },
  },
}
const BRIEF_SCHEMA = {
  type: 'object',
  additionalProperties: false,
  required: ['written_path', 'summary', 'tasks'],
  properties: {
    written_path: { type: 'string', description: 'repo-relative path of the plan part file you wrote' },
    summary: { type: 'string', description: '3-5 lines: the briefs written, counts' },
    tasks: {
      type: 'array',
      items: {
        type: 'object',
        additionalProperties: false,
        required: ['task_id', 'brief_path', 'touches', 'creates'],
        properties: {
          task_id: { type: 'string' },
          brief_path: { type: 'string', description: 'repo-relative path of the brief you wrote' },
          touches: { type: 'array', items: { type: 'object', additionalProperties: false, required: ['file', 'symbols'], properties: { file: { type: 'string' }, symbols: { type: 'array', items: { type: 'string' } } } } },
          creates: { type: 'array', items: { type: 'string' } },
        },
      },
    },
  },
}
const PLAN_RULES = `PLAN REQUIREMENTS:
- THE PLAN FOLLOWS THE DESIGN ${OUT_DIR}/shared-design.md (read it whole first; if it does not exist, derive the shared components yourself by its rules: one implementation per cross-plugin pattern, in dsp/ or plugins/shared, reuse before new). Shared code first: no task fixes in one plugin what the design assigns to a shared component.
- Phases in this order:
  (1) THE GUARD. Promote the measurement probe into the permanent test, so that every later task has a red test to turn green. T1.1 (opus, runs alone): tests/test_helpers/block_rate_probe.h from ${OUT_DIR}/probes/block_rate_probe.h.txt, with one entry function every plugin calls (name it in the brief; the design's section 7 has the shape), real assertions at the bars, the self-test with the three toy processors kept as a real test, a per-plugin BASELINE file of known failing rows (plugins/<key>/tests/block_rate_baseline.txt, one row key per line "<scenario> | <check> | <config>" with the BR-id after a "#"): an unlisted failing row fails the test, and so does a listed row that passes (so a fix must delete its rows); a hidden case per plugin that writes the reference fingerprint of every scenario at 44.1 kHz / 512 (peak, RMS, 24 band levels, centroid, tail time, pitch when pitched) to a CSV, and tools/compare-block-rate-fingerprints.js <before.csv> <after.csv> that prints the rows beyond the B2 tolerances and exits 1 when there are any (a tolerance compare, never a bit-exact digest). Cost: the per-push cases of one plugin stay under about 60 s of single-core time each and carry no wall-clock assertion; the full preset sweep is tagged [long]. Then ONE task PER PLUGIN (sonnet, they run in parallel: each touches only its plugin): the plugin's test file plugins/<key>/tests/unit/block_rate_test.cpp from ${OUT_DIR}/probes/block_rate_probe_<key>.cpp.txt, registered in its CMakeLists.txt, its baseline file filled from ${OUT_DIR}/probes/rows-<key>.csv (the bad rows), green with that baseline. Then one task (sonnet, after all of them): tools/lint-block-rate-probe.js with --self-test, modelled on tools/lint-process-allocation-probe.js (every plugin directory calls the entry function from a registered test; a baseline file may only shrink against the merge base), its two lines in .github/workflows/ci.yml next to the allocation-probe lint and in tools/hooks/guard-ci-gates.js, and the rule in the root CLAUDE.md ("Every plugin is block-size and sample-rate invariant, proven by the probe": the bars, the probe, the baseline ratchet, the lint). Ruinae's own block_size_invariance_test.cpp: fold what it covers into Ruinae's hook file and remove it in Ruinae's task only if the brief shows every assertion is kept.
  (2) SHARED COMPONENTS, one task per component of the design (opus): the component in dsp/ or plugins/shared with its own unit tests (dsp/tests/unit/<layer>/ or plugins/shared/tests/): block-versus-sample equivalence for every block length from 1 to 8192 and a varying sequence, rate scaling at the six rates, real-time safety (no allocation after prepare). No plugin adopts it in this phase, so nothing audible changes yet. A defect in an EXISTING shared header is fixed here too, with CROSS-PLUGIN IMPACT.
  (3) ADOPTION, one task per plugin per component (opus), in the order of the design's section 4: the plugin's process path refactored onto the shared component, the private code it replaces DELETED in the same task, the baseline rows it fixes deleted (flag BASELINE). Tasks of different plugins run in parallel; tasks in one plugin's process() run in task-id order. Flag REFERENCE-SOUND on every adoption and CPU on every task that changes per-sample or per-block work.
  (4) PLUGIN-LOCAL FIXES: the findings the design leaves plugin-local (its section 6), critical and high first.
  (5) SAMPLE-RATE corrections whose reference is the 44.1 kHz voicing (B3): the other rates are brought to the 44.1 kHz behaviour; the 44.1 kHz render must not move (REFERENCE-SOUND proves it).
  (6) HOST CONTRACT, re-configuration and state leftovers; then test-gap fills.
  (7) CLOSE: every baseline file is empty or each remaining row carries a ruling the user recorded (an accepted exception, with the reason in the file); the leaf plugins/<key>/CLAUDE.md files and specs/_architecture_ name the shared components and the probe; a CHANGELOG line under each plugin's unreleased version for every change a user can hear or see (never bump a version: only the changelog text; version.json is not touched).
- CUT TASKS FOR PARALLEL EXECUTION. The fix workflow (.claude/workflows/block-rate-fix.js) runs up to three tasks at the same time, each in its own git worktree, and merges them afterwards. One task = one shared component, or one plugin and one root cause. Never split the change of one function over two tasks. Tasks that edit the same function run one after the other in task-id order, so number them in the order they must land. prerequisites names only tasks whose CODE a task builds on.
- Every task follows this repo's mandatory workflow:
  1. the failing test: for a shared component its new unit test; for a plugin the block-rate test itself: delete the baseline rows the task fixes and the test is red on unchanged code (quote the rows); plus a focused test where the probe is too coarse to pin the cause
  2. implement the fix (exact files, functions, before / after)
  3. build, capped: "C:/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target <the test executables the change reaches: node tools/affected-tests.js lists the test TUs in reach, and their directories name the targets; plus the bundle target of every plugin whose src/ or resources/ changed> -- -m:2   (targets: ${TARGET_TABLE}; dsp tests dsp_<layer>_tests, shared infra shared_tests)
  4. run SHARDED, never serial: node tools/run-gate.js --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' <those executables>   (it runs the cases the change reaches); a [long] case the task adds or whose rows it fixes runs once by its name or tag
  5. pluginval (tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/<Name>.vst3"; the exit code is the verdict) for every plugin whose sources changed, clang-tidy (./tools/run-clang-tidy.ps1 -Target <plugin|dsp|shared> -BuildDir build/windows-ninja -Jobs 4, once per area the diff touches) before the commit, ONE heavy job at a time
  6. commit (git add, then git commit -F <message file>; never --amend; never push)
  (When the fix workflow runs a task, it replaces the paths, the caps and step 6 with those of the task's worktree lane; the steps themselves stay.)
- Flags: CROSS-PLUGIN IMPACT = touches dsp/include/krate/dsp/, plugins/shared/ or tests/test_helpers/: name every consumer (grep -rl of the header under plugins/, dsp/ and tests/), build and gate every executable the change reaches. REFERENCE-SOUND = the task may change what a plugin renders at 44.1 kHz / 512: before the change and after it, run the plugin's reference-fingerprint case and compare with tools/compare-block-rate-fingerprints.js; put the table of rows beyond the tolerances in the report. No row = done. A row beyond the tolerances that is the finding's stated purpose (a parameter that stepped per block is now smooth) is listed and does not stop the task; any other row means ruling "after_result": the task waits for the user. Level-shaping changes also report THD+N against the dry signal at -18 dBFS before and after; a drop of more than 2 dB is a ruling. CPU = the task changes per-sample or per-block work in process(): the timing cases run on an idle machine after the merge (the fix workflow's integrator runs node tools/run-cpu-tests.js --no-long for the plugins of the wave); a budget is never relaxed and a workload never shrunk; a red budget sends the task back. BASELINE = the task deletes the baseline rows it fixes, and only those; it never adds a row and never loosens a bar, a block size list, a rate list or a scenario. STATE-COMPAT = changes the saved state: Processor::getState stays the only writer and setState the only apply path, new fields appended or version-gated, states of released versions keep loading, tests call checkPresetStatePaths, factory presets regenerated through the generator when a default or the layout changes. PRESET-IMPACT = factory preset data changes: through the generator only, never a hand-edited .vstpreset, installed through the build target. THREADING = state crossing threads: a deterministic interleaving test, a transfer object or atomic, never a lock, never a free on the audio thread. MACOS = fast-math-sensitive arithmetic (finiteness, exact values at neutral points, domain edges, musical time): run tools/macos-fastmath-repro.sh and the related lints. UI = an editor change: never remove an interaction; rerun node tools/gen-screenshots.js <plugin>. VERIFY-FIRST = a PLAUSIBLE finding: the failing test doubles as the verification; if it passes on current code the task ends with the finding marked refuted and the test kept.`

const reportPartsP = parallel(reportJobs.map(j => () => runPart(REPORT_PARTS, j)))

let planSkeleton = null
let planPartsR = []
let planJobs = []
let planTasks = []
let planPhases = []
let briefless = []
let parallelism = []
if (sortedSurviving.length) {
  planSkeleton = await agent(`${CONTEXT}\n\nYou are the PLANNER of the block size and sample rate audit FIX PLAN. Coding agents with NO memory of this audit execute it, several tasks at the same time in separate git worktrees. Brief writers will expand each of your tasks afterwards from the full finding data; your job is the structure, and two part files.\n\n1. Return phases and tasks (schema). Every finding id in the digest belongs to exactly one task. Task ids are T<phase>.<n> (T1.1, T1.2, ...), numbered in execution order. Per task also set model, exclusive, ruling and ruling_question as the schema describes. A design ruling (shared-design.md section 5) that a task depends on makes that task ruling "before" with the question and the option the plan assumes.\n2. ${PART_RULES}\nPART FILE A: ${PLAN_PARTS}/00-head.md — "# Block size and sample rate audit fix plan — ${DATE}", a one-paragraph scope (the bars B1..B4 in four lines; companion report ${OUT_DIR}/report.md; the design ${OUT_DIR}/shared-design.md, which this plan follows; one brief per task under ${TASKS_DIR}/, which is what an implementer reads), "## How to execute a task" (the six-step workflow below, ONCE, with the exact commands and the target table), "## Flags" (each flag's meaning and obligations below, ONCE), "## Parallel execution" (how tasks run: the task record at the top of each brief, what touches / creates / exclusive / prerequisites mean, the rule for running two tasks together, the region names of every process() function longer than about 300 lines that more than one task edits (read those functions and name their regions with the comment or code line that starts each), and that  node tools/audit-fix-tasks.js ${TASKS_DIR}  prints and validates the task list), and "## Phases": a table (phase, name, goal, task count, total estimate), then the line "Tasks that stop for the user's ruling" followed by a table with the columns Task | When | Question | Default this plan assumes | Ruling — one row per task whose ruling is not "none" (When = before / after_verification / after_result), the Ruling cell left EMPTY (the user fills it; a filled cell is final). Brief writers refer to these sections instead of repeating them.\nPART FILE B: ${PLAN_PARTS}/99-checklist.md — "## Completion checklist" mirroring the repo's Completion Honesty rules: each fix verified against the original finding with file:line evidence and the test's actual output, every baseline file empty or ruled, no relaxed bar, no dropped block size, rate or scenario, no quietly removed feature, the probe re-run and compared with the measurement baseline in the report, the private code each shared component replaced really deleted (grep).\n\n${PLAN_RULES}\n\nTHE DESIGN'S COMPONENTS AND RULINGS (the document has the detail):\n${JSON.stringify(design ? { components: design.components, rulings: design.rulings, plugin_local: design.plugin_local } : { note: 'no design document; proposals follow', proposals: proposals.map(p => ({ name: p.name, summary: p.summary, components: p.components })) }, null, 1)}\n\nROOT-CAUSE PATTERNS:\n${PATTERN_TABLE}\n\nPLUGINS WITH MEASUREMENTS (their hook file and rows exist under ${OUT_DIR}/probes/): ${measuredPlugins.map(p => p.key).join(', ') || 'none'}. PLUGINS WITHOUT (${unmeasured.join(', ') || 'none'}): their phase-1 task WRITES the hook file first (the brief must say so) and fills the baseline from its first run.\n\nDIGEST OF EVERY VERIFIED FINDING (CONFIRMED = no skeptic refuted; PLAUSIBLE = one did, or a tie-break upheld — flag those VERIFY-FIRST):\n${JSON.stringify(sortedSurviving.map(digestOf), null, 1)}`, {
    label: 'synthesize:plan-skeleton',
    phase: 'Synthesize',
    schema: PLAN_SCHEMA,
    model: 'fable',
  })
  const survivingIds = new Set(sortedSurviving.map(f => f.id))
  const isSynthetic = id => /^(GUARD|ADOPT)-T\d+\.\d+$/.test(String(id))
  planPhases = (planSkeleton && planSkeleton.phases) || []
  planTasks = ((planSkeleton && planSkeleton.tasks) || []).map(t => ({ ...t, finding_ids: t.finding_ids.filter(id => survivingIds.has(id) || isSynthetic(id)) }))
  // tools/audit-fix-tasks.js needs a non-empty finding_ids: a task the planner left without one gets its synthetic id.
  planTasks = planTasks.map(t => (t.finding_ids.length ? t : { ...t, finding_ids: [`${t.phase === 1 ? 'GUARD' : 'ADOPT'}-${t.task_id}`] }))
  // A finding belongs to one task: later claims are dropped.
  const claimed = new Set()
  planTasks = planTasks.map(t => {
    const own = t.finding_ids.filter(id => !claimed.has(id))
    own.forEach(id => claimed.add(id))
    return { ...t, finding_ids: own.length ? own : [`ADOPT-${t.task_id}`] }
  })
  const unassignedFindings = sortedSurviving.filter(f => !claimed.has(f.id))
  if (!planSkeleton) log('WARNING: plan skeleton agent failed; every finding becomes its own task in phase 9')
  if (unassignedFindings.length) {
    log(`WARNING: ${unassignedFindings.length} findings were not assigned by the planner; they become phase 9 tasks`)
    planPhases = planPhases.concat({ n: 9, name: 'Findings the planner left unassigned', goal: 'One task per finding, in severity order.' })
    planTasks = planTasks.concat(unassignedFindings.map((f, i) => ({ task_id: `T9.${i + 1}`, phase: 9, title: f.title, finding_ids: [f.id], prerequisites: [], flags: f.verdict === 'PLAUSIBLE' ? ['VERIFY-FIRST'] : [], estimate_min: 30, model: 'opus', exclusive: false, ruling: 'none', ruling_question: '' })))
  }
  const taskNum = t => parseInt(String(t.task_id).split('.')[1], 10) || 0
  planTasks.sort((a, b) => a.phase - b.phase || taskNum(a) - taskNum(b))
  const planTaskIds = new Set(planTasks.map(t => t.task_id))
  planTasks = planTasks.map(t => ({ ...t, prerequisites: (t.prerequisites || []).filter(p => planTaskIds.has(p) && p !== t.task_id) }))
  const taskBatches = []
  for (const t of planTasks) {
    const lastBatch = taskBatches[taskBatches.length - 1]
    if (lastBatch && lastBatch.length < 8 && lastBatch.reduce((n, x) => n + x.finding_ids.length, 0) + t.finding_ids.length <= 18) lastBatch.push(t)
    else taskBatches.push([t])
  }
  const findingById = new Map(sortedSurviving.map(f => [f.id, f]))
  const firstTaskOfPhase = new Map()
  for (const t of planTasks) if (!firstTaskOfPhase.has(t.phase)) firstTaskOfPhase.set(t.phase, t.task_id)
  const BRIEF_FORMAT = `BRIEF FORMAT (${TASKS_DIR}/<task id>.md, one file per task, Write tool). An implementer reads ONLY this file plus the plan's head sections and the design sections the brief names, in a worktree, while other agents fix other tasks: it must hold everything, and nothing about other tasks.
  # <task id> — <title>
  then ONE fenced json block (three backticks + json), the task record, exactly these keys: task_id, phase, title, finding_ids, prerequisites, flags, model, exclusive, ruling, ruling_question, estimate_min (copy them unchanged from TASKS below), touches, creates (yours: see TOUCHES). No other json block before it.
  ## Findings — per finding id of the task: severity and verdict, Problem, Why wrong (which bar), Consequence, Evidence (quote the code lines and every measured number: the implementer does not open the report), the verifier notes that matter. For a PLAUSIBLE finding say what the dissenting skeptic argued. An adoption task: the findings its shared component resolves IN THIS PLUGIN (by id, with this plugin's code lines and measured rows), although the ids are owned by the component's task. A task with a GUARD- / ADOPT- id and no finding: say what it delivers and why.
  ## Design — the component(s) of ${OUT_DIR}/shared-design.md this task builds or adopts: name the section, and restate the API and the contract the implementer codes against (signatures, what must hold for every block length and rate, real-time guarantees), so the brief stands alone.
  ## Code anchors — each place to edit: file, qualified function (or region), a short quoted snippet to grep for. Line numbers are those of commit <the HEAD you read>; say that they move and the snippet is the anchor. For an adoption: the private code that is DELETED, with its anchors.
  ## 1. Failing test — file to create or extend, exact TEST_CASE name and tags, the assertion and its bar; for a plugin task the baseline rows to delete from plugins/<key>/tests/block_rate_baseline.txt (quote them from ${OUT_DIR}/probes/rows-<key>.csv); which helper from tests/test_helpers/; the existing test to model it on.
  ## 2. Fix — exact files and functions, before / after behaviour, the invariants that must hold (the real-time rules, the bars), what NOT to change. Shared code first: say which shared component carries the logic and that no copy of it may stay or appear in the plugin.
  ## 3. Build and gate — only what differs from the standard workflow: the targets of this task, the consumers for CROSS-PLUGIN IMPACT, the fingerprint compare for REFERENCE-SOUND with the scenarios to look at, the timing cases for CPU.
  ## 4. Acceptance — the measurable check: which rows must now pass (with their baseline numbers), which must not move. Existing tests (user ruling 2026-12-03): never write "no test edited" or "unedited"; write that no existing test ASSERTION may be weakened, removed or changed, and that other test edits keeping every assertion's meaning (test doubles, fixtures, workload sizes a prescribed design change requires) are allowed and reported.
  ## Scope — the functions this task may edit (the touches, in words) and the neighbouring code it must leave alone because another task owns it.`
  planJobs = taskBatches.map((batch, i) => {
    const phaseHeads = batch.filter(t => firstTaskOfPhase.get(t.phase) === t.task_id).map(t => planPhases.find(p => p.n === t.phase) || { n: t.phase, name: `Phase ${t.phase}`, goal: '' })
    return {
      file: `2${pad2(i)}-tasks.md`, label: `synthesize:plan-briefs-${i + 1}`, model: 'opus',
      prompt: `You are writing the task BRIEFS for part ${i + 1} of ${taskBatches.length} of the block size and sample rate audit FIX PLAN, and that part's short index. Coding agents with NO memory of this audit execute the tasks, several at the same time in separate git worktrees, each reading only its own brief. So every brief must be self-contained: never say "fix the issue" — spell out the exact edit intent, the anchors (re-read the code to make sure every anchor is right), the before / after behaviour and the acceptance check. First read ${PLAN_PARTS}/00-head.md (the standard six-step workflow, the flags, the parallel-execution rules and region names: refer to them, do not repeat them) and ${OUT_DIR}/shared-design.md (the components your tasks build or adopt).\n\n${BRIEF_FORMAT}\n\n${TOUCH_RULES}\n\nTHEN write the part file ${PLAN_PARTS}/2${pad2(i)}-tasks.md with the Write tool (it creates the directory). It is one piece of fix-plan.md, which is joined from parts in file-name order, so: no document title, no table of contents, no closing remarks, and exactly the heading levels named here. Touch no file other than your briefs and this part file. HEADINGS:${phaseHeads.length ? phaseHeads.map(p => `immediately before the first task of phase ${p.n} write "## Phase ${p.n} — ${p.name}" and the line "${p.goal}"`).join('; ') : 'no phase heading in this part (it continues the previous phase)'}. Each task gets a SHORT entry: "### <task id> — <title>", then one line each for Findings (ids with severity and verdict), Flags, Prerequisites, Model, Runs alone (yes / no), Ruling (the When, or none), Estimate (minutes), Touches (file: symbols; new files), a two- or three-sentence summary of the fix, and a markdown link to the brief (tasks/<task id>.md). Keep the tasks in the order given, with the given ids, titles, flags and models (add a flag only if the code proves it applies, and say why in the brief).\n\nReturn the part file path, a summary, and for EVERY task its brief path, touches and creates exactly as written in the brief's task record.\n\nTASKS:\n${JSON.stringify(batch, null, 1)}\n\nFINDINGS THESE TASKS OWN:\n${JSON.stringify(batch.flatMap(t => t.finding_ids).map(id => findingById.get(id)).filter(Boolean).map(f => capNotes(f, 1500)), null, 1)}\n\nDIGEST OF ALL SURVIVING FINDINGS (for adoption tasks: pick the ones your task's component resolves in your task's plugin; open ${OUT_DIR}/report.md section 5 for their detail if it exists yet, else read the code):\n${JSON.stringify(sortedSurviving.map(digestOf), null, 1)}`,
    }
  })
  planPartsR = await parallel(planJobs.map(j => () => agent(`${CONTEXT}\n\n${j.prompt}`, { label: j.label, phase: 'Synthesize', schema: BRIEF_SCHEMA, model: j.model })))

  // What the brief writers say each task touches, and which pairs of tasks therefore cannot run together.
  const touchOf = new Map()
  for (const r of planPartsR.filter(Boolean)) for (const t of r.tasks || []) touchOf.set(t.task_id, { touches: t.touches || [], creates: t.creates || [] })
  briefless = planTasks.filter(t => !touchOf.has(t.task_id)).map(t => t.task_id)
  if (briefless.length) log(`WARNING: no brief was reported for ${briefless.join(', ')}`)
  const sharesCode = (a, b) => {
    const X = touchOf.get(a.task_id), Y = touchOf.get(b.task_id)
    if (!X || !Y) return true
    if (X.creates.some(f => Y.creates.includes(f))) return true
    return X.touches.some(x => Y.touches.some(y => y.file === x.file && (x.symbols.includes('*') || y.symbols.includes('*') || x.symbols.some(s => s !== '+' && y.symbols.includes(s)))))
  }
  const parallelPairs = phaseTasks => {
    let free = 0, total = 0
    for (let i = 0; i < phaseTasks.length; i++) for (let j = i + 1; j < phaseTasks.length; j++) {
      total++
      const a = phaseTasks[i], b = phaseTasks[j]
      if (!a.exclusive && !b.exclusive && !sharesCode(a, b) && !a.prerequisites.includes(b.task_id) && !b.prerequisites.includes(a.task_id)) free++
    }
    return { free, total }
  }
  parallelism = planPhases.map(p => ({ phase: p.n, tasks: planTasks.filter(t => t.phase === p.n).length, ...parallelPairs(planTasks.filter(t => t.phase === p.n)) }))
  log(`Parallelism per phase (task pairs that can run together / all pairs): ${parallelism.map(p => `P${p.phase} ${p.free}/${p.total}`).join(', ')}`)
}
const reportPartsR = await reportPartsP

// ---- Join the parts ----
const missingParts = (jobs, results) => jobs.filter((j, i) => !results[i]).map(j => j.file)
const findingsTable = ['## Findings to tasks', '', '| Finding | Title | Severity | Verdict | Pattern | Plugins | Task | Phase |', '|---|---|---|---|---|---|---|---|']
  .concat(sortedSurviving.map(f => {
    const t = planTasks.find(x => x.finding_ids.includes(f.id))
    return `| ${f.id} | ${String(f.title).replace(/\|/g, '\\|').replace(/\n/g, ' ')} | ${f.final_severity} | ${f.verdict} | ${f.pattern} | ${(f.plugins || []).join(', ')} | ${t ? t.task_id : '-'} | ${t ? t.phase : '-'} |`
  }))
  .join('\n')
const JOIN_RULES = (dir, out, headingRe, ids) => `Join the part files: write a small Node.js script (Write tool) to ${LOG_DIR}/join-parts.js that reads every .md file in ${dir} in file-name order, trims each, joins them separated by one blank line, writes the result to ${out}, and prints the part names it joined. Run it with node. Then write a second small Node.js script that reads ${out}, collects every heading matching the regular expression ${headingRe}, and reports any expected id that appears zero times or more than once; the expected ids are: ${ids.join(' ') || '(none)'}. If the check is clean, delete the directory ${dir} (rm -rf) and confirm with  git status --porcelain ${OUT_DIR}  that it is gone. If the check is not clean, keep ${dir} and report the missing and duplicated ids. Edit nothing else. Return the path and a summary with the part count, the id check result and the byte size of ${out}.`
const [report, plan, briefs] = await parallel([
  () => {
    const missing = missingParts(reportJobs, reportPartsR)
    return agent(`${CONTEXT}\n\nYou are ASSEMBLING the BLOCK SIZE AND SAMPLE RATE AUDIT REPORT from part files written by other agents.\n${missing.length ? `These parts failed to be written; FIRST create each one with the Write tool, containing only the line "> PART MISSING: <file name> — the writer agent failed; rerun the synthesis for it.": ${missing.map(f => `${REPORT_PARTS}/${f}`).join(', ')}\n` : ''}${JOIN_RULES(REPORT_PARTS, `${OUT_DIR}/report.md`, '^#### (BR-\\d+) ', sortedSurviving.map(f => f.id))}`, {
      label: 'synthesize:report-join',
      phase: 'Synthesize',
      schema: DOC_SCHEMA,
      model: 'sonnet',
    })
  },
  () => {
    if (!planTasks.length) return Promise.resolve(null)
    const missing = missingParts(planJobs, planPartsR).concat(planSkeleton ? [] : ['00-head.md', '99-checklist.md'])
    return agent(`${CONTEXT}\n\nYou are ASSEMBLING the block size and sample rate audit FIX PLAN from part files written by other agents.\nFIRST write the following text VERBATIM with the Write tool to ${PLAN_PARTS}/10-findings-to-tasks.md:\n\n${findingsTable}\n\n${missing.length ? `These parts failed to be written; create each one with the Write tool, containing only the line "> PART MISSING: <file name> — the writer agent failed; rerun the synthesis for it.": ${missing.map(f => `${PLAN_PARTS}/${f}`).join(', ')}\n` : ''}${JOIN_RULES(PLAN_PARTS, `${OUT_DIR}/fix-plan.md`, '^### (T\\d+\\.\\d+) ', planTasks.map(t => t.task_id))}`, {
      label: 'synthesize:plan-join',
      phase: 'Synthesize',
      schema: DOC_SCHEMA,
      model: 'sonnet',
    })
  },
  // The briefs are what the fix workflow schedules from: check them with the tool it uses.
  () => {
    if (!planTasks.length) return Promise.resolve(null)
    return agent(`${CONTEXT}\n\nYou are CHECKING the task briefs of the block size and sample rate audit fix plan. Each file ${TASKS_DIR}/T<phase>.<n>.md opens with one fenced json block, the task record; the fix workflow schedules parallel work from those records, so they must be complete and consistent.\nRun, capturing the output:  node tools/audit-fix-tasks.js ${TASKS_DIR} --expect ${planTasks.map(t => t.task_id).join(',')}\nExit code 0 = every brief exists and every record is valid. Otherwise it prints one line per problem. Repair what it reports and run it again until it exits 0 (at most five rounds): a json block that does not parse, a missing key, a wrong enum value, a path with backslashes, a prerequisite without a brief, a finding id owned by two tasks (the task in the list below owns it; the other task's record drops it and, when that leaves it empty, takes "ADOPT-<its task id>"). The values of task_id, phase, title, finding_ids, prerequisites, flags, model, exclusive, ruling, ruling_question and estimate_min come from the list below and win over what a brief says; touches and creates are the brief writer's: fix their form, and where they are missing, open the code the brief's "Code anchors" and "2. Fix" sections name and fill them by these rules:\n${TOUCH_RULES}\nA brief that does not exist at all: write one containing the title line, the task record and the line "> BRIEF MISSING: the writer agent failed; rerun the synthesis for this task." with touches [{"file": "CMakeLists.txt", "symbols": ["*"]}] and "exclusive": true (so it runs beside nothing). Edit only files under ${TASKS_DIR}/. In the summary give the final exit code, the tool's last output line, what you repaired and the ids of missing briefs.\n\nTASK RECORDS (planner fields):\n${JSON.stringify(planTasks.map(t => ({ task_id: t.task_id, phase: t.phase, title: t.title, finding_ids: t.finding_ids, prerequisites: t.prerequisites, flags: t.flags, model: t.model, exclusive: t.exclusive, ruling: t.ruling, ruling_question: t.ruling_question, estimate_min: t.estimate_min })), null, 1)}`, {
      label: 'synthesize:briefs-check',
      phase: 'Synthesize',
      schema: DOC_SCHEMA,
      model: 'sonnet',
    })
  },
])

return {
  stats: {
    plugins: PLUGINS.map(p => p.key),
    maps: goodMaps.length,
    finders_failed: failedFinders,
    plugins_measured: measuredPlugins.map(p => p.key),
    plugins_not_measured: unmeasured,
    probe_tree_clean: laneR.cleanup ? laneR.cleanup.tree_clean : null,
    raw_static: rawStatic.length,
    deduped_static: deduped.length,
    measured_new: measured.length,
    followup_added: followupAdded,
    tiebreaks_upheld: rejudged,
    ...tally(verified),
  },
  // The main loop relays these to the user: design decisions first, then the tasks that stop for a ruling.
  rulings_for_the_user: {
    design: design ? design.rulings : [],
    tasks: planTasks.filter(t => t.ruling !== 'none').map(t => ({ task: t.task_id, when: t.ruling, question: t.ruling_question })),
  },
  patterns: patternRows,
  report: report,
  design: design ? { path: design.written_path, summary: design.summary, components: (design.components || []).map(c => `${c.name} (${c.status}) at ${c.location}: adopters ${(c.adopters || []).join(', ')}`), challenge_gaps: design.challenge_gaps || [] } : null,
  fix_plan: plan,
  briefs: briefs,
  plan_tasks: planTasks.length,
  parallelism: parallelism,
  briefs_missing: briefless,
  parts_failed: missingParts(reportJobs, reportPartsR).concat(missingParts(planJobs, planPartsR)),
  lane: { instrument: laneR.instrument || null, hooks: laneR.hooks || [], built: laneR.built || [], unbuilt: laneR.unbuilt || [], run: laneR.run || null, results: probeResults, pluginval: laneR.pluginval || null, cleanup: laneR.cleanup || null, error: laneR.error || null },
  findings: verified,
  critique: critique,
}
