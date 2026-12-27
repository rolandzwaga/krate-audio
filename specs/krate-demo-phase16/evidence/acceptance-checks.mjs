// The checks of the Krate Demo Phase 16 acceptance run (specs/krate-demo-phase16 tasks.md T033; plan section 3.12, "Three
// parts" and "The checks"; spec FR-020 to FR-023): the planned checks, collecting the facts of a finished project, and
// judging them. Exports only, no CLI; acceptance.mjs re-exports them. Collecting reads files and starts nothing; judging
// is pure. A fact that is missing fails its check.
//
// `app` is `await loadApp(APP_MODULES)`.
//
// `inputs`, what a finished project is compared with:
//   data                    the acceptance data file (readAcceptanceData)
//   demoSha256              of the file `data.demoFile`
//   runConfigurationSha256  of the file `data.runConfiguration`
//   trial, v16              the trial's trial.json and lane V16's record.json, parsed
//   bundleSha256            bundleSha256 (src/metadata/bundle-hash.ts) of `data.bundle`
//   hostSha256              of the file `data.host`
//   scriptDir               the folder `narration-script` wrote to
//   traceFile               the record's trace.json, `trace({ kind: 'final-video' })` as JSON, written before collecting
//
// `copies` is { voice, text, segment }, each { before, after, readiness }: projectState before and after the change in the
// copy, and the importer's readiness after it, before the export.
//
// `ran`, what child processes said. Exit codes are numbers, times are milliseconds on one clock:
//   noAi          { selfTest, scripts }: exit codes of tools/lint-demo-no-ai.js --self-test and --root <this folder>
//   dependencies  { base, now }: the dependency maps of the application's package.json, by map name
//   planted       { validate, run, export }: exit codes with the planted error; { runs, hosts }: the entries of
//                 execution/runs and the host processes that were there afterwards and not before
//   restored      { validate, run }: exit codes with the original bytes
//   commands      [{ command, exitCode, startedMs, endedMs }]: every other command on the finished project, in order
//   previewBytes  the size of the preview's video
//   frames        result.json's `frames`; a pair that could not be made is { parameterId, problem }
//   hostRules     exit code of host-source-rules.test.mjs
//   video         { problem, durationMs }: checkVideo's message or null, and the final video's length
//   regen         exit codes in the copy: voice { importVoice, export }, text { validate, importVoice, export },
//                 segment { run, export }, gate { planted, restored } (both of `export`)
//   hosts         { before, after }: hostProcesses() before the first command and after the last one
//   listings      what compareListings gave
import fs from 'node:fs';
import path from 'node:path';
import { isDeepStrictEqual } from 'node:util';

import { errText, readVersioned } from './lane-common.mjs';

/** What `app` holds, for loadApp. */
export const APP_MODULES = Object.freeze({
  'src/engine/execution-log.ts': ['readExecutionLog'],
  'src/engine/jobs.ts': ['readRunRecord'],
  'src/engine/run-configuration.ts': ['readRunConfiguration'],
  'src/metadata/bundle-hash.ts': ['bundleSha256'],
  'src/narration/importer.ts': ['createNarrationImporter'],
  'src/narration/voice-asset.ts': ['readVoiceAsset'],
  'src/project/hash.ts': ['hashFile'],
  'src/project/index.ts': ['openProject'],
  'src/project/kinds.ts': ['expectedPath', 'KIND_RULES', 'PART_SOURCES'],
});

/** Check ID to title. An ID starts with its step of plan section 19.5 or with its group. */
export const PLANNED = Object.freeze({
  'gate.no_ai': 'no AI inside: the check and its self-test pass, and no dependency was added in this phase',
  'gate.planted': 'validate, run and export refuse the file with one planted error, and no host starts',
  'gate.restored': 'validate and run accept the original file',
  'cmd.all': 'every command of the workflow table ran in the finished project',
  'cmd.preview_first': 'preview made its video before export started',
  's1.manual': 'step 1: the project names the manual the model was given, and the model',
  's2.build': 'step 2: every recording was made with the plugin build and the host of the data file',
  's2.seeds': 'step 2: every host session of every run held every configured seed unchanged',
  's3.parameters': 'step 3: at least two different parameters were changed and confirmed',
  's4.frames': 'step 4: a frame before and one after the change exist for two parameters',
  's4.input': 'step 4: no host source can synthesise input',
  's5.midi': 'step 5: the host accepted the MIDI of every segment that has some, and it was heard',
  's6.capture': 'step 6: every recording is completed and passed all its checks',
  's7.script': 'step 7: the narration script holds the text of every narration entry',
  's8.voice': 'step 8: every narration entry has the user\'s recorded file',
  's9.video': 'step 9: preview and export succeed, and the final video passes its check and is long enough',
  fit: 'every narration fits its recording',
  artifacts: 'the twelve artifact kinds are recorded and current, with hash and inputs',
  trace: 'the trace of the final video is stored',
  'regen.voice': 'a replaced voice: exported again without a new run, session or recording',
  'regen.text': 'a changed narration text: exported again without a new run, session or recording',
  'regen.segment': 'one changed segment: only that segment was recorded again',
  'regen.gate': 'export refuses the planted error in the copy, and accepts the original file',
  cleanup: 'every cleanup step was done and no host is left running',
  system: 'the system folders are as they were',
});

// ---- collecting -------------------------------------------------------------------------------------------------------

const inProject = (projectDir, relative) => path.join(projectDir, ...relative.split('/'));
const nameOf = ({ kind, key }) => (key === undefined ? kind : `${kind}:${key}`);

function namesIn(dir) {
  try {
    return fs.readdirSync(dir).sort();
  } catch (err) {
    if (err.code === 'ENOENT') return [];
    throw err;
  }
}

/** The inputs that the kind's rule asks for and the entry does not name. */
function missingInputs(rule, entry, { PART_SOURCES }) {
  return rule.inputs.flatMap((input) => {
    if (input.type === 'part') {
      const { source, keyed } = PART_SOURCES[input.part];
      const part = keyed ? `${input.part}:${entry.key}` : input.part;
      return entry.inputs.some((r) => r.kind === source && r.part === part) ? [] : [`part ${part}`];
    }
    const isSet = input.type === 'set';
    return entry.inputs.some((r) => r.kind === input.kind && r.part === undefined && (r.set === true) === isSet) ? []
      : [`${input.type} ${input.kind}`];
  });
}

/** One row per artifact the demo file asks for, and one per artifact that is recorded beside those. */
function artifactRows(demo, entries, status, app) {
  const keys = { 'demo-segment': demo.segments.map((s) => s.id), 'narration-segment': demo.narration.map((n) => n.id) };
  // The files of a preset export (Phase 22) are not asked for by the demo file, and an optional kind (Phase 23) may have no
  // entry; one that is recorded comes in through `extra`.
  const wanted = app.KIND_RULES.filter((r) => r.keyedBy !== 'publishing-preset' && r.optional !== true).flatMap(({ kind, keyedBy }) =>
    (keyedBy === null ? [{ kind }] : keys[keyedBy].map((key) => ({ kind, key }))));
  const extra = entries.filter((e) => !wanted.some((w) => nameOf(w) === nameOf(e))).map(({ kind, key }) => ({ kind, key }));
  return [...wanted, ...extra].map((ref) => {
    const id = nameOf(ref);
    const entry = entries.find((e) => nameOf(e) === id);
    const line = status.lines.find((l) => nameOf(l) === id);
    return { id, kind: ref.kind, state: line?.state ?? 'not-recorded', reason: line?.reason, sha256: entry?.sha256 ?? null,
      missingInputs: entry === undefined ? [] : missingInputs(app.KIND_RULES.find((r) => r.kind === ref.kind), entry, app) };
  });
}

const runRecordText = (projectDir, runId) => {
  const file = inProject(projectDir, `execution/runs/${runId}/run-record.json`);
  return fs.existsSync(file) ? fs.readFileSync(file, 'utf8') : null;
};

/**
 * The facts of the finished project in `projectDir`, each read through the application's own reader where there is one.
 * Rejects only when the folder is no project or its demo.json cannot be read: every other fact that cannot be read is null,
 * and `problems` says why.
 */
export async function collectFacts(projectDir, inputs, app) {
  const problems = {};
  const read = async (name, body) => {
    try {
      return await body();
    } catch (err) {
      problems[name] = errText(err);
      return null;
    }
  };
  const textOf = (relative) => fs.readFileSync(inProject(projectDir, relative), 'utf8');

  const pm = await app.openProject(projectDir);
  const demo = readVersioned(path.resolve(projectDir, 'demo.json'), { what: 'demo file' });
  const status = await pm.status();

  // The demo file gives the list, so a segment without a log is a fact and not a gap.
  const segments = demo.segments.map(({ id }) => {
    try {
      return { id, log: app.readExecutionLog(textOf(app.expectedPath('execution-log', id))) };
    } catch (err) {
      return { id, log: null, problem: errText(err) };
    }
  });

  const voices = [];
  for (const { id } of demo.narration) {
    voices.push({ narrationId: id, record: await read(`voice ${id}`, () => app.readVoiceAsset(textOf(`voice/${id}.json`))) });
  }
  const runs = [];
  for (const runId of namesIn(inProject(projectDir, 'execution/runs'))) {
    runs.push({ runId, record: await read(`run ${runId}`, () => app.readRunRecord(runRecordText(projectDir, runId) ?? '')) });
  }

  return {
    inputs, demo, segments, voices, runs, problems,
    artifacts: artifactRows(demo, pm.entries(), status, app),
    // The demo file's trace: the manifest's provenance does not depend on a final video.
    provenance: await read('provenance', () => pm.trace({ kind: 'demo-file' }).provenance ?? null),
    trace: await read('trace', () => pm.trace({ kind: 'final-video' })),
    storedTrace: await read('stored trace', () => JSON.parse(fs.readFileSync(inputs.traceFile, 'utf8'))),
    runConfiguration: await read('run configuration', async () => {
      const result = await app.readRunConfiguration(projectDir);
      if (!result.ok) throw new Error(result.message);
      return { sha256: result.sha256, seeds: result.configuration.seeds ?? [] };
    }),
    script: await read('narration script', () =>
      readVersioned(path.resolve(inputs.scriptDir, 'narration-script.json'), { what: 'narration script' })),
    readiness: await read('readiness', () => app.createNarrationImporter().readiness({ pm, demo, status })),
  };
}

/**
 * What a regeneration may or may not change: every entry of execution/runs with the hash of its record, every host session
 * in those records, and every replay artifact with the hash in the manifest and the one of the file now.
 */
export async function projectState(projectDir, app) {
  const runs = [];
  const sessions = [];
  for (const runId of namesIn(inProject(projectDir, 'execution/runs'))) {
    const text = runRecordText(projectDir, runId);
    const recordFile = inProject(projectDir, `execution/runs/${runId}/run-record.json`);
    runs.push({ runId, recordSha256: text === null ? null : (await app.hashFile(recordFile)).sha256 });
    if (text !== null) sessions.push(...app.readRunRecord(text).hostSessions.map(({ number }) => `${runId}/host-${number}`));
  }

  const replayKinds = app.KIND_RULES.filter((r) => r.replay).map((r) => r.kind);
  const replay = [];
  for (const { kind, key, path: relative, sha256 } of (await app.openProject(projectDir)).entries()) {
    if (!replayKinds.includes(kind)) continue;
    const file = inProject(projectDir, relative);
    replay.push({ kind, key, recorded: sha256, onDisk: fs.existsSync(file) ? (await app.hashFile(file)).sha256 : null });
  }
  return { runs, sessions, replay };
}

// ---- judging ----------------------------------------------------------------------------------------------------------
// One function per check. It gives { problems, ...what was measured } and may throw on a fact that is missing: `evaluate`
// turns that into a failure. So no function may pass on a list only because it is empty.

const isText = (v) => typeof v === 'string' && v.trim() !== '';
const isSha256 = (v) => typeof v === 'string' && /^[0-9a-f]{64}$/.test(v);
const when = (condition, problem) => (condition ? [problem] : []);
const shown = (v) => (v === undefined || v === null ? 'missing' : String(v));

/** One problem per member of `wanted` whose exit code in `codes` is another one. */
const wrongExits = (codes, wanted) => Object.entries(wanted)
  .filter(([name, code]) => codes[name] !== code)
  .map(([name, code]) => `${name}: exit code ${shown(codes[name])}, expected ${code}`);

/** `body(log, i)` for every segment of the demo file, its problems after the segment's ID; no log is a problem. */
const inEveryLog = ({ segments }, body) => [
  ...when(segments.length === 0, 'the demo file has no segment'),
  ...segments.flatMap(({ id, log, problem }, i) =>
    (log === null ? [`no execution log: ${problem}`] : body(log, i)).map((p) => `segment ${id}: ${p}`)),
];

const failedChecks = (capture) => capture.checks.filter((c) => c.pass !== true).map((c) => `check ${c.name}: ${c.message}`);

function midiProblems({ demo, inputs }, log, i) {
  const paths = demo.segments[i].actions.flatMap((a, j) => (a.type === 'midi' ? [`/segments/${i}/actions/${j}`] : []));
  if (paths.length === 0) return [];
  const action = (at) => log.actions.find((a) => a.path === at);
  // The engine works `midi` out from the demo file, so it proves nothing (FR-020). It only gives the number of events.
  const events = (at) => action(at)?.midi?.length ?? 0;
  const audio = log.capture?.checks.find((c) => c.name === 'audio');
  return [
    ...when(log.demoSha256 !== inputs.demoSha256, 'recorded from another demo file'),
    ...paths.flatMap((at) => [
      ...when(action(at)?.status !== 'ok', `${at}: status ${shown(action(at)?.status)}`),
      ...when(events(at) === 0, `${at}: no note event`),
      ...when(!log.uploads.some((u) => u.actionPaths.includes(at)), `${at}: in no upload`),
    ]),
    ...log.uploads.filter((u) => u.actionPaths.some((at) => paths.includes(at))).flatMap(({ index, actionPaths, result }) => {
      if (typeof result !== 'object' || result.accepted === undefined) return [`upload ${index}: ${JSON.stringify(result)}`];
      const sent = actionPaths.reduce((n, at) => n + events(at), 0);
      return when(!(result.accepted >= sent), `upload ${index}: ${result.accepted} entries accepted, ${sent} note events`);
    }),
    // src/capture/verify.ts, verifyAudio: the end of the message says that sound was asked for and measured.
    ...when(audio?.pass !== true || !audio.message.endsWith('audible where expected'),
      `check audio: ${audio === undefined ? 'missing' : audio.message}`),
  ];
}

/** One entry per narration of the demo file and no other; `problemOf(narration, entry)` is null for a good one. */
function onePerNarration({ demo }, entries, idOf, problemOf) {
  return [
    ...when(demo.narration.length === 0, 'the demo file has no narration'),
    ...demo.narration.flatMap((narration) => {
      const own = entries.filter((e) => idOf(e) === narration.id);
      const problem = own.length === 1 ? problemOf(narration, own[0]) : `${own.length} entries, expected 1`;
      return problem === null ? [] : [`${narration.id}: ${problem}`];
    }),
    ...entries.filter((e) => !demo.narration.some((n) => n.id === idOf(e))).map((e) => `${idOf(e)}: not in the demo file`),
  ];
}

/** The end of the demo file's last segment. Only `wait` takes time (src/narration/fit.ts, fileContentMs). */
function contentLengthMs({ segments }) {
  const { startTimeMs, actions } = segments.at(-1);
  return actions.reduce((ms, a) => (a.type === 'wait' ? ms + a.durationMs : ms), startTimeMs);
}

const notFitting = ({ segments }) => segments.filter((s) => s.result !== 'fits')
  .map((s) => `segment ${s.segmentId}: ${s.result}, ${s.missingMs} ms missing`);

const TOO_LONG = 'the change is too long for the recording, this is no fault of the application';

/** The names of the replay artifacts whose recorded or present hash is another one, or that are in one state only. */
function changedReplay(before, after) {
  const byName = (state) => new Map(state.replay.map((r) => [nameOf(r), r]));
  const [from, to] = [byName(before), byName(after)];
  return [...new Set([...from.keys(), ...to.keys()])].filter((name) => !isDeepStrictEqual(from.get(name), to.get(name)));
}

/** FR-023's first two paths: exported again from the recordings that were there. */
function sameRecordings({ before, after, readiness }, codes, wanted) {
  const changed = changedReplay(before, after);
  return {
    problems: [
      ...wrongExits(codes, wanted),
      ...when(readiness.segments.length === 0, 'no segment was judged'),
      ...notFitting(readiness).map((p) => `${p}: ${TOO_LONG}`),
      ...when(before.replay.length === 0, 'there was no recording before the change'),
      ...when(!isDeepStrictEqual(before.runs, after.runs), 'the run records changed'),
      ...when(!isDeepStrictEqual(before.sessions, after.sessions), 'the host sessions changed'),
      ...changed.map((name) => `${name} changed`),
    ],
    runs: after.runs.length, sessions: after.sessions.length, recordings: after.replay.length,
  };
}

/** FR-023's third path: one more run, which recorded the changed segment and no other. */
function oneSegment({ before, after, readiness }, codes, segmentId) {
  const kept = before.runs.filter((r) => after.runs.some((other) => isDeepStrictEqual(r, other)));
  const changed = changedReplay(before, after);
  const own = (name) => name.endsWith(`:${segmentId}`);
  return {
    problems: [
      ...wrongExits(codes, { run: 0, export: 0 }),
      ...when(!isText(segmentId), 'the data file names no changed segment'),
      ...when(readiness.segments.length === 0, 'no segment was judged'),
      ...notFitting(readiness),
      ...when(kept.length !== before.runs.length, 'an earlier run record changed'),
      ...when(after.runs.length !== before.runs.length + 1, `${after.runs.length - before.runs.length} new runs, expected 1`),
      ...changed.filter((name) => !own(name)).map((name) => `${name} changed`),
      // The log holds the run's ID and the picture the take's own slates. The sound of two takes may be the same.
      ...['execution-log', 'screen-recording'].map((kind) => `${kind}:${segmentId}`).filter((name) => !changed.includes(name))
        .map((name) => `${name} did not change`),
    ],
    changed,
  };
}

const isFrame = (f) => isText(f?.file) && isSha256(f.sha256) && Number.isInteger(f.index) && Number.isFinite(f.ms);

// The commands of the workflow table (roadmap Phase 16). `run --segment` is `run`.
const WORKFLOW = ['init', 'export-pack', 'validate', 'run', 'narration-script', 'import-voice', 'preview', 'export'];

const JUDGES = {
  'gate.no_ai': ({ ran: { noAi, dependencies: { base, now } } }) => ({ problems: [
    ...wrongExits(noAi, { selfTest: 0, scripts: 0 }),
    ...when(typeof base.dependencies !== 'object' || !isDeepStrictEqual(base, now),
      `the dependency maps differ from the phase base: ${JSON.stringify(base)} and ${JSON.stringify(now)}`),
  ] }),
  'gate.planted': ({ ran: { planted } }) => ({ problems: [
    ...wrongExits(planted, { validate: 1, run: 1, export: 1 }),
    ...planted.runs.map((name) => `run folder ${name} was made`),
    ...planted.hosts.map((name) => `host process ${name} was started`),
  ] }),
  'gate.restored': ({ ran: { restored } }) => ({ problems: wrongExits(restored, { validate: 0, run: 0 }) }),

  'cmd.all': ({ ran: { commands } }) => ({
    problems: [
      ...WORKFLOW.filter((name) => !commands.some((c) => c.command === name)).map((name) => `${name} did not run`),
      ...commands.filter((c) => c.exitCode !== 0).map((c) => `${c.command}: exit code ${shown(c.exitCode)}`),
    ],
    ran: commands.map((c) => c.command),
  }),
  'cmd.preview_first': ({ ran: { commands, previewBytes } }) => {
    const [preview, exported] = ['preview', 'export'].map((name) => commands.find((c) => c.command === name));
    return { problems: [
      ...when(!(preview.endedMs <= exported.startedMs), 'preview had not ended when export started'),
      ...when(!(previewBytes > 0), 'preview made no video'),
    ], previewBytes };
  },

  's1.manual': ({ project: { provenance, inputs } }) => ({
    problems: [
      ...when(!isSha256(provenance.manualSha256) || provenance.manualSha256 !== inputs.trial.manualSha256,
        `manual ${shown(provenance.manualSha256)}, the trial gave ${shown(inputs.trial.manualSha256)}`),
      ...when(!isText(provenance.model), 'no model is named'),
    ],
    manualSha256: provenance.manualSha256, model: provenance.model,
  }),
  's2.build': ({ project }) => {
    const { bundleSha256, hostSha256 } = project.inputs;
    return {
      problems: inEveryLog(project, (log) => [
        ...when(!isSha256(bundleSha256) || log.pluginBuild.bundleSha256 !== bundleSha256,
          `plugin build ${log.pluginBuild.bundleSha256}, the data file's is ${shown(bundleSha256)}`),
        ...when(!isSha256(hostSha256) || log.host.exeSha256 !== hostSha256,
          `host ${log.host.exeSha256}, the data file's is ${shown(hostSha256)}`),
      ]),
      bundleSha256, hostSha256,
    };
  },
  's2.seeds': ({ project: { runConfiguration, runs, inputs, problems } }) => {
    if (runConfiguration === null) return { problems: [`run configuration: ${problems['run configuration']}`] };
    const { sha256, seeds } = runConfiguration;
    return {
      problems: [
        ...when(sha256 !== inputs.runConfigurationSha256,
          `run configuration ${sha256}, the data file's is ${shown(inputs.runConfigurationSha256)}`),
        ...when(seeds.length === 0, 'the run configuration has no seed'),
        ...when(runs.length === 0, 'no run is recorded'),
        ...runs.flatMap(({ runId, record }) => (record === null ? [`no run record: ${problems[`run ${runId}`]}`] : [
          ...when(record.runConfigurationSha256 !== sha256, 'made under another run configuration'),
          ...when(record.hostSessions.length === 0, 'no host session'),
          ...record.hostSessions.flatMap(({ number, record: session }) => (session === null
            ? [`host session ${number} has no record`]
            : seeds.flatMap(({ relativePath }) => {
              const seed = session.seeds.find((s) => s.relativePath === relativePath);
              if (seed === undefined) return [`host session ${number}: no seed ${relativePath}`];
              return when(seed.sha256Before !== seed.sha256After, `host session ${number}: seed ${relativePath} changed`);
            }))),
        ]).map((p) => `run ${runId}: ${p}`)),
      ],
      runs: runs.length, seeds: seeds.length,
    };
  },
  's3.parameters': ({ project: { demo, segments } }) => {
    const confirmed = new Set(segments.flatMap(({ log }, i) => (log?.actions ?? [])
      .filter((a) => a.status === 'ok' && a.after?.confirmed === true)
      .map((a) => demo.segments[i].actions[Number(a.path.split('/').at(-1))].parameterId)
      .filter((id) => id !== undefined)));
    return { problems: when(confirmed.size < 2, `${confirmed.size} parameters are confirmed, at least 2 are needed`),
      parameters: [...confirmed] };
  },
  's4.frames': ({ ran: { frames } }) => ({
    problems: [
      ...frames.filter((f) => !isFrame(f.before) || !isFrame(f.after))
        .map((f) => `${f.parameterId}: ${f.problem ?? 'a frame is missing'}`),
      ...when(new Set(frames.map((f) => f.parameterId)).size < 2, 'there are no pairs for two different parameters'),
    ],
    pairs: frames.length,
  }),
  's4.input': ({ ran: { hostRules } }) => ({ problems: wrongExits({ hostRules }, { hostRules: 0 }) }),
  's5.midi': ({ project }) => {
    const withMidi = project.demo.segments.filter((s) => s.actions.some((a) => a.type === 'midi')).map((s) => s.id);
    // A segment without MIDI has no log here, so a missing one is not this check's business.
    const relevant = { segments: project.segments.map((s) => (withMidi.includes(s.id) ? s : { id: s.id })) };
    return {
      problems: [
        ...when(withMidi.length === 0, 'no segment has a MIDI action'),
        ...inEveryLog(relevant, (log, i) => (log === undefined ? [] : midiProblems(project, log, i))),
      ],
      segments: withMidi,
    };
  },
  's6.capture': ({ project }) => ({
    problems: inEveryLog(project, ({ capture }) => (capture === null ? ['no capture record'] : [
      ...when(capture.outcome !== 'completed', `the recording is ${capture.outcome} (${shown(capture.category)})`),
      ...when(capture.checks.length === 0, 'the recording was not checked'),
      ...failedChecks(capture),
    ])),
    recordings: project.segments.length,
  }),
  's7.script': ({ project }) => ({
    problems: project.script === null ? [project.problems['narration script']]
      : onePerNarration(project, project.script.segments, (e) => e.narrationSegmentId,
        (narration, entry) => (entry.text === narration.text ? null : 'the script has another text')),
    entries: project.script?.segments.length,
  }),
  's8.voice': ({ project }) => {
    const { voices, inputs: { v16 }, problems } = project;
    return {
      problems: [
        ...onePerNarration(project, v16.files, (f) => f.narrationId, (_, file) => (isSha256(file.sha256) ? null : 'no hash')),
        ...onePerNarration(project, voices, (v) => v.narrationId, ({ id }, { record }) => {
          if (record === null) return problems[`voice ${id}`];
          const { sha256 } = v16.files.find((f) => f.narrationId === id) ?? {};
          return record.source.sha256 === sha256 ? null
            : `imported from a file with SHA-256 ${record.source.sha256}, lane V16 recorded ${shown(sha256)}`;
        }),
      ],
      voices: voices.length,
    };
  },
  's9.video': ({ project, ran: { commands, video } }) => {
    const contentMs = contentLengthMs(project.demo);
    const last = (name) => commands.findLast((c) => c.command === name)?.exitCode;
    return {
      problems: [
        ...wrongExits({ preview: last('preview'), export: last('export') }, { preview: 0, export: 0 }),
        ...when(video.problem !== null, `the final video: ${video.problem ?? 'not checked'}`),
        ...when(!(video.durationMs >= contentMs), `the final video is ${shown(video.durationMs)} ms long, its content ${contentMs} ms`),
      ],
      durationMs: video.durationMs, contentMs,
    };
  },

  fit: ({ project: { readiness, problems } }) => (readiness === null ? { problems: [problems.readiness] } : {
    problems: [...when(readiness.segments.length === 0, 'no segment was judged'), ...notFitting(readiness)],
    segments: readiness.segments.length,
  }),
  artifacts: ({ project: { artifacts } }) => {
    const kinds = new Set(artifacts.map((a) => a.kind)).size;
    return {
      problems: [
        ...when(kinds !== 12, `${kinds} artifact kinds, expected 12`),
        ...artifacts.flatMap((a) => [
          ...when(a.state !== 'current', `${a.state}${a.reason === undefined ? '' : ` (${a.reason})`}`),
          ...when(a.state !== 'not-recorded' && !isSha256(a.sha256), 'no hash'),
          ...a.missingInputs.map((input) => `does not name its input ${input}`),
        ].map((p) => `${a.id}: ${p}`)),
      ],
      kinds, recorded: artifacts.length,
    };
  },
  trace: ({ project: { trace, storedTrace, problems } }) => ({
    problems: [
      ...when(trace === null, problems.trace),
      ...when(storedTrace === null, `no trace is stored: ${problems['stored trace']}`),
      ...when(trace !== null && storedTrace !== null && !isDeepStrictEqual(storedTrace, trace),
        'the stored trace is not the final video\'s'),
      ...when(trace !== null && trace.provenance === undefined, 'the trace has no provenance'),
    ],
    finalVideoSha256: trace?.root.sha256,
  }),

  'regen.voice': ({ copies, ran: { regen } }) => sameRecordings(copies.voice, regen.voice, { importVoice: 0, export: 0 }),
  'regen.text': ({ copies, ran: { regen } }) =>
    sameRecordings(copies.text, regen.text, { validate: 0, importVoice: 0, export: 0 }),
  'regen.segment': ({ project, copies, ran: { regen } }) =>
    oneSegment(copies.segment, regen.segment, project.inputs.data.segmentEdit.segmentId),
  'regen.gate': ({ ran: { regen } }) => ({ problems: wrongExits(regen.gate, { planted: 1, restored: 0 }) }),

  cleanup: ({ project, ran: { hosts: { before, after } } }) => ({
    problems: [
      // A completed take has nothing to clean up: its steps are `not_applicable` (src/engine/cleanup.ts).
      ...inEveryLog(project, ({ cleanup }) => Object.entries(cleanup)
        .map(([name, step]) => [name, typeof step === 'string' ? step : step.result])
        .filter(([, result]) => result !== 'ok' && result !== 'not_applicable')
        .map(([name, result]) => `cleanup step ${name}: ${result}`)),
      ...after.filter((name) => !before.includes(name)).map((name) => `host process ${name} is still running`),
    ],
  }),
  system: ({ ran: { listings } }) => ({ problems: listings.identical === true ? [] : ['the listings differ', ...listings.lines] }),
};

/** Every planned check: [{ id, pass, detail }]. Pure. A check that cannot be made fails. */
export function evaluate({ project, copies, ran }) {
  return Object.keys(PLANNED).map((id) => {
    let judged;
    try {
      judged = JUDGES[id]({ project, copies, ran });
    } catch (err) {
      judged = { problems: [`a fact is missing: ${errText(err)}`] };
    }
    const { problems, ...measured } = judged;
    return { id, pass: problems.length === 0, detail: problems.length === 0 ? measured : { problems, ...measured } };
  });
}
