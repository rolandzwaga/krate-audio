// The planted finished project of the acceptance tests (specs/krate-demo-phase16 tasks.md T025; plan section 7.7; spec
// SC-011 [R14]). TEST CODE: only *.test.mjs files import it, never a lane script. It builds one finished project of the
// fixture plugin, whose files the application's own readers accept, copies it, and breaks one member of one file in a
// copy. Runs in plain Node and starts nothing: no plugin, host, recorder or FFmpeg. Writes only below the given folder.
//
// `buildAssemblyProject` (apps/krate-demo/tests/helpers/assembly-project.ts) leaves out what no assembly code reads. This
// file adds that: the uploads, the MIDI, the confirmed values and the host's hash in the logs, the run record and its host
// session, the seed, the narration script and the provenance.
import fs from 'node:fs';
import path from 'node:path';

import { validateDemo } from '../../../apps/krate-demo/src/validator/gate.ts';
import { loadValidationInputs } from '../../../apps/krate-demo/src/cli/validation-inputs.ts';
import { compile } from '../../../apps/krate-demo/src/engine/compile.ts';
import { buildExecutionLog } from '../../../apps/krate-demo/src/engine/execution-log.ts';
import { readRunRecord } from '../../../apps/krate-demo/src/engine/jobs.ts';
import { cutPieces } from '../../../apps/krate-demo/src/engine/pieces.ts';
import { readRunConfiguration } from '../../../apps/krate-demo/src/engine/run-configuration.ts';
import { restingValue } from '../../../apps/krate-demo/src/engine/start-values.ts';
import { expandMidi } from '../../../apps/krate-demo/src/host/midi.ts';
import { readSnapshot } from '../../../apps/krate-demo/src/metadata/snapshot.ts';
import { createNarrationImporter } from '../../../apps/krate-demo/src/narration/importer.ts';
import { sha256Hex } from '../../../apps/krate-demo/src/project/hash.ts';
import { openProject } from '../../../apps/krate-demo/src/project/index.ts';
import { ARTIFACT_KINDS, expectedPath } from '../../../apps/krate-demo/src/project/kinds.ts';
import { buildAssemblyProject } from '../../../apps/krate-demo/tests/helpers/assembly-project.ts';

const APP = path.resolve(import.meta.dirname, '../../../apps/krate-demo');
const SNAPSHOT = path.join(APP, 'tests/fixtures/demo-files/fixture-reference/plugin-metadata.json');
const RUN_RECORD = path.join(APP, 'contracts/execution/fixtures/valid/run-record/completed.json');

const MANUAL_SHA256 = sha256Hex('the planted manual');
const MODEL = 'planted model';

const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const writeJson = (file, value) => {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
};

// ---- the demo file ----------------------------------------------------------------------------------------------------

/** The fixture plugin's snapshot with a control for its second parameter, so that both changes can be seen. */
function snapshotWithControls() {
  const snapshot = structuredClone(readSnapshot(SNAPSHOT));
  snapshot.presentation.schema.elements.push({ actions: ['highlight', 'clear_highlight'], id: 'controls.bypass_control',
    label: 'Bypass', parent: 'main.controls_tab', relatedParameters: ['output.bypass'], type: 'control' });
  return snapshot;
}

/** Four seconds: a note with its release, and one change of the parameter one second in. No action cuts the schedule: one upload. */
const actionsOf = (elementId, change) => [
  { type: 'presentation', action: 'highlight', elementId },
  { type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 2000 },
  { type: 'wait', durationMs: 1000 },
  { type: 'set_parameter', ...change },
  { type: 'wait', durationMs: 3000 },
];

const SEGMENTS = [
  { id: 'gain', actions: actionsOf('controls.gain_control', { parameterId: 'output.gain', value: 0.25, rampDurationMs: 1000 }) },
  { id: 'bypass', actions: actionsOf('controls.bypass_control', { parameterId: 'output.bypass', value: 1 }) },
];

// ---- the logs and the run record --------------------------------------------------------------------------------------

/** What the engine would have sent for the project's demo file, by segment ID (src/engine/segment.ts). */
async function compiledSegments(project, configuration) {
  const { sampleRate, blockSize } = configuration.process;
  const { demoBytes, context } = await loadValidationInputs(project.dir, project.io(), { runConfiguration: configuration.process });
  const { validated } = validateDemo(demoBytes, context);
  const { segments } = await compile(validated, { demoFilePath: project.paths.demo, sampleRate, blockSize });
  return new Map(segments.map((s) => [s.id, s]));
}

/** The log with what the engine writes and `buildAssemblyProject` leaves out. */
function completeLog(log, segment, { configuration, hostSha256, defaults }) {
  const { contentStartSample, sampleRate } = log.take;
  const pieces = cutPieces(segment, [], sampleRate);
  if (pieces.length !== 1) throw new Error(`planted project: segment ${segment.id} has ${pieces.length} uploads, not one`);
  const sent = [...segment.dry.params, ...segment.dry.notes];
  const samples = sent.map((e) => contentStartSample + Number(e.sample));

  return buildExecutionLog({
    ...log,
    host: { ...log.host, exeSha256: hostSha256 },
    runConfiguration: configuration,
    uploads: pieces.map((p) => ({ index: p.index, actionPaths: [...p.actionPaths], baseMs: p.baseMs, atSample: contentStartSample,
      result: { accepted: sent.length, transitionCount: p.transitionPaths.length, firstSample: Math.min(...samples),
        lastSample: Math.max(...samples) } })),
    actions: log.actions.map((a) => {
      const transition = segment.transitions.find((t) => t.path === a.path);
      const midi = segment.midi.find((m) => m.path === a.path);
      const start = defaults.get(transition?.parameter);
      return {
        ...a,
        ...(transition === undefined ? {} : {
          before: { value: start, valueString: String(start), source: 'read_stopped' },
          after: { value: restingValue(transition), valueString: null, source: 'scheduled', confirmed: true },
        }),
        ...(midi === undefined ? {} : { midi: expandMidi([midi], { sampleRate }).map((e) => ({ type: e.kind, note: e.note,
          velocity: e.velocity ?? 0, channel: e.channel, sample: Number(e.sample),
          absoluteSample: contentStartSample + Number(e.sample) })) }),
      };
    }),
    capture: { ...log.capture, checks: log.capture.checks.map((c) => (c.name === 'audio'
      ? { ...c, message: `${c.message}, audible where expected` } : c)) }, // src/capture/verify.ts, verifyAudio
    // With the Presentation API in use the reset is a step like the others.
    cleanup: { ...log.cleanup, presentationReset: { result: 'ok', at: log.endedAt } },
  });
}

/** One completed run of all segments in one host session that held every seed. */
function runRecordOf(logs, project, { configuration, hostSha256 }) {
  const fixture = readJson(RUN_RECORD);
  const [{ runId, demoSha256, runConfigurationSha256 }] = logs;
  const runDir = `execution/runs/${runId}`;
  const [session] = fixture.hostSessions;
  return {
    ...fixture,
    runId, demoSha256, runConfigurationSha256,
    segmentIds: logs.map((l) => l.segment.id),
    commandLine: ['krate-demo', 'run', project.dir],
    segments: logs.map(({ segment: { id, index }, attemptId, attempt }) => ({
      id, index, outcome: 'completed', category: null, reason: null,
      attempts: [{ attemptId, attempt, dir: `${runDir}/${attemptId}`, outcome: 'completed', category: null, reason: null,
        countsAsRetry: false, hostSessionNumber: session.number, logPath: `${runDir}/${attemptId}/execution-log.json` }],
    })),
    hostSessions: [{ ...session, recordDir: `${runDir}/host-${session.number}`,
      record: { ...session.record, hostExe: project.hostExe, hostSha256, modulePath: project.module,
        seeds: configuration.seeds.map(({ relativePath, content }) => ({ relativePath, sha256Before: sha256Hex(content),
          sha256After: sha256Hex(content) })) } }],
    warnings: [],
  };
}

// ---- plant, copy, break -----------------------------------------------------------------------------------------------

/**
 * Builds the finished project below `root` (made when missing). Gives `{ root, dir, scriptDir, env, module, hostExe,
 * manualSha256, model }`: `dir` is the project and `scriptDir` the folder beside it with the narration script, which the
 * application writes outside the project only; `module` and `hostExe` are stub files whose hashes the logs hold.
 */
export async function plantProject(root) {
  fs.mkdirSync(root, { recursive: true });
  const snapshot = snapshotWithControls();
  const project = await buildAssemblyProject(root, { snapshot,
    segments: SEGMENTS.map((s) => ({ ...s, voice: { durationMs: 2500 }, recording: false })) });

  // Before the recordings, whose logs hold the hashes of both files.
  writeJson(project.paths.runConfiguration, { ...readJson(project.paths.runConfiguration),
    seeds: [{ relativePath: `${snapshot.plugin.vendor}/${snapshot.plugin.name}/update_state.json`,
      content: '{"last_check_epoch": 0}\n', sessionStartKeys: ['last_check_epoch'] }] });
  await project.editDemo((demo) => ({ ...demo, demoType: 'short_feature_walkthrough',
    provenance: { manualUrl: 'https://example.com/manual.html', manualSha256: MANUAL_SHA256, model: MODEL } }));

  const { configuration } = await readRunConfiguration(project.dir);
  const facts = { configuration, hostSha256: sha256Hex(fs.readFileSync(project.hostExe)),
    defaults: new Map(snapshot.authoring.parameters.map((p) => [p.id, p.defaultNormalizedValue])) };
  const compiled = await compiledSegments(project, configuration);
  const logs = [];
  for (const { id } of SEGMENTS) {
    // The content's start is the one the helper gives the actions' absolute samples.
    await project.recordSegment(id, { holds: [], startSample: 96_000 });
    const file = expectedPath('execution-log', id);
    const log = completeLog(readJson(path.join(project.dir, file)), compiled.get(id), facts);
    writeJson(path.join(project.dir, file), log);
    await (await project.open()).pm.record({ kind: 'execution-log', key: id, path: file });
    logs.push(log);
  }
  await project.recordAssembled();

  const record = `${JSON.stringify(runRecordOf(logs, project, facts), null, 2)}\n`;
  readRunRecord(record); // throws when the application would refuse it
  const runDir = path.join(project.dir, 'execution', 'runs', logs[0].runId);
  fs.mkdirSync(runDir, { recursive: true });
  fs.writeFileSync(path.join(runDir, 'run-record.json'), record);

  const scriptDir = path.join(root, 'script');
  await createNarrationImporter().writeScript(await project.open(), scriptDir);

  return { root, dir: project.dir, scriptDir, env: project.env, module: project.module, hostExe: project.hostExe,
    manualSha256: MANUAL_SHA256, model: MODEL };
}

/** The project and its narration script in the new folder `root`; the stub bundle and host stay where they are. */
export async function copyProject(planted, root) {
  const copy = { ...planted, root, dir: path.join(root, 'project'), scriptDir: path.join(root, 'script') };
  await fs.promises.cp(planted.dir, copy.dir, { recursive: true, errorOnExist: true, force: false });
  await fs.promises.cp(planted.scriptDir, copy.scriptDir, { recursive: true, errorOnExist: true, force: false });
  return copy;
}

/** Sets the member the JSON pointer `at` names, or takes it away; it must exist and the value must differ. */
function changeMember(document, at, value, file) {
  const tokens = at.split('/').slice(1).map((t) => t.replaceAll('~1', '/').replaceAll('~0', '~'));
  const last = tokens.pop();
  const parent = tokens.reduce((node, token) => node?.[token], document);
  if (last === undefined || typeof parent !== 'object' || parent === null || !Object.hasOwn(parent, last)) {
    throw new Error(`planted project: ${file} has no member ${at}`);
  }
  const old = parent[last];
  const next = typeof value === 'function' ? value(structuredClone(old)) : value;
  if (JSON.stringify(next) === JSON.stringify(old)) throw new Error(`planted project: ${file} ${at}: the edit changes nothing`);
  if (next !== undefined) parent[last] = next;
  else if (Array.isArray(parent)) parent.splice(Number(last), 1);
  else delete parent[last];
}

/**
 * Changes one member of one JSON file of a copy: `edit` is `{ file, at, value }`. `file` is relative to the project
 * folder, `../script/narration-script.json` included; `at` is a JSON pointer; `value` is the new value, a function of the
 * old one, or undefined to take the member away. A file that is an artifact is recorded again, and so is everything made
 * from it, whose own bytes stay as they are: the planted fault is then the only one.
 */
export async function breakProject(copy, { file, at, value }) {
  const target = path.join(copy.dir, ...file.split('/'));
  const document = readJson(target);
  changeMember(document, at, value, file);
  writeJson(target, document);

  const pm = await openProject(copy.dir, { env: copy.env });
  const recordAgain = ({ kind, key }) =>
    pm.record({ kind, ...(key === undefined ? {} : { key }), path: expectedPath(kind, key) });
  const entry = pm.entries().find((e) => e.path === file);
  if (entry === undefined) return;
  await recordAgain(entry);
  // ARTIFACT_KINDS lists what a kind is made from before the kind itself.
  for (const kind of ARTIFACT_KINDS) {
    for (const line of (await pm.status()).lines) {
      if (line.kind === kind && line.state === 'stale') await recordAgain(line);
    }
  }
}
