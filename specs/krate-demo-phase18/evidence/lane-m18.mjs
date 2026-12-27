// lane-m18.mjs -- lane M18 of Krate Demo Phase 18: the plugin's metadata snapshot, the opt-in generation test against it, and
// how soon the default sound and each factory preset can be heard (specs/krate-demo-phase18 tasks.md T027, plan 3.9 and 4.2;
// spec FR-008, FR-009, FR-023, FR-024, FR-037). Run by the main loop, alone on the machine; never by an agent, never in a gate.
// Works for any plugin: what is specific to one is in the data files. Opens no window, plays nothing on a sound device, asks
// nothing, opens no socket, installs nothing.
//
// CLI: node specs/krate-demo-phase18/evidence/lane-m18.mjs <data file> [--snapshot]
//
// 1. Everything requireReady asks, and both data files. Nothing is started or written before that holds.
// 2. The application's init and metadata make a project in the scratch folder; the snapshot's bytes and a README go to
//    lane-data.json's snapshotFolder.
// 3. The generation test makes a second snapshot through the real host and compares.
// 4. The onsets, left out with --snapshot: one host session per sound, one after another, in real time, because that is what a
//    take uses. The first sound that cannot be measured ends the lane.
//
// Records, beside the data file: records/onsets.json, and records/lane-m18/result.json with the wall clock and the late blocks
// of each sound. The project, the WAVs and the full logs stay in F:/tmp/krate-demo-phase18/<plugin>/lane-m18/.
//
// Exit codes: 0 passed; 1 a check failed, or the decision is to stop and ask the user; 2 usage or a failed precondition, also a
// snapshot without factory presets, with nothing written outside the scratch folder.
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { setTimeout as delay } from 'node:timers/promises';

import { makeProject } from '../../krate-demo-phase16/evidence/trial.mjs';
import {
  abs, busyMachine, checkList, errText, headCommit, hostProcesses, loadApp, readAcceptanceData, readLaneData, recordsFolder, redactor,
  requireReady, runApp, runChild, SCRATCH_18, writeJson,
} from './lane-common.mjs';

const app = await loadApp({
  'src/capture/configuration.ts': ['FIXED_BARS', 'resolveConfiguration'],
  'src/capture/wav.ts': ['analyseWav', 'readWav'],
  'src/host/index.ts': ['openHostSession'],
  'src/metadata/snapshot.ts': ['parseSnapshot'],
  'src/metadata/views.ts': ['adapterMaps'],
});

const LANE = 'lane-m18';
const SCRIPT = 'specs/krate-demo-phase18/evidence/lane-m18.mjs';
const USAGE = `usage: node ${SCRIPT} <data file>.json [--snapshot]`;
const SNAPSHOT_CHECKS = {
  snapshot: 'the application made the snapshot, and it is in the snapshot folder',
  generation: 'the generation test passes against the snapshot',
};
const ONSET_CHECKS = {
  onsets: 'every sound was recorded and measured',
  decision: 'enough sounds pass the check that is then in use',
};
const CLEANUP_CHECK = { cleanup: 'no host process is left' };

// The one note of a sound (FR-023), and the part of it that today's check asks to be audible.
const NOTE = Object.freeze({ midi: 60, velocity: 100, holdMs: 5000 });
const START_MS = 250;
const SETTLE_MS = 1000; // before the note
const RECORDED_MS = 5100; // from the note-on
const PRESET_BAR = 0.9; // FR-024

const POLL_MS = 100;
const MAX_POLLS = 600; // hang guards, no timing bars
const GENERATION_GUARD_MS = 20 * 60_000;
const SHOWN_LINES = 15; // of the output of a red generation test

/** A failed precondition: exit 2. */
class Refused extends Error {}

const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');

// ---- one sound --------------------------------------------------------------------------------------------------------

/**
 * What the application's own analysis says about a WAV (readWav's `wav`) with the note-on at sample `noteOn`. `app` holds
 * analyseWav, resolveConfiguration, FIXED_BARS and the run configuration's `capture`. Throws when the WAV ends before the note.
 */
export function rowOf(wav, noteOn, { analyseWav, resolveConfiguration, FIXED_BARS, capture }) {
  const at = (ms) => noteOn + Math.round((ms * wav.sampleRate) / 1000);
  const hold = { startSample: noteOn, endSample: at(NOTE.holdMs) };
  if (wav.frames < hold.endSample) throw new Error(`the WAV ends at sample ${wav.frames}, the note at ${hold.endSample}`);
  const { contentWindows, intervalWindows: [start] } = analyseWav(
    wav, resolveConfiguration(capture), hold, [{ startSample: noteOn, endSample: at(START_MS) }]);
  const first = contentWindows.findIndex((w) => w.aboveFloor);
  return {
    passesToday: start.length === START_MS / FIXED_BARS.rmsWindowMs && start.every((w) => w.aboveFloor),
    passesPerSegment: first >= 0,
    firstAudibleMs: first >= 0 ? first * FIXED_BARS.rmsWindowMs : null,
  };
}

/** Waits until the host has processed `sample` samples of the run; gives the stats that say so. */
async function processed(session, sample, sleep) {
  let stats;
  for (let poll = 0; poll < MAX_POLLS; poll += 1) {
    stats = await session.stats();
    if (Number(stats.samples) >= sample) return stats;
    await sleep(POLL_MS);
  }
  throw new Error(`the host is still at sample ${stats.samples}, waited for ${sample}`);
}

/** Runs `work` with this process's temp folder at `dir`: the application makes a session's profile there, and the host accepts it only there. */
async function withTemp(dir, work) {
  const before = ['TEMP', 'TMP'].map((name) => [name, process.env[name]]);
  Object.assign(process.env, { TEMP: dir, TMP: dir });
  try {
    return await work();
  } finally {
    for (const [name, value] of before) {
      if (value === undefined) delete process.env[name];
      else process.env[name] = value;
    }
  }
}

/** Plays and records one sound in a session of its own. -> { row, stats }; throws when there is no row. */
async function measureSound({ presetId, wavPath, options, configuration }, { openHostSession, sleep }) {
  const { sampleRate } = configuration.process;
  const samples = (ms) => Math.round((ms * sampleRate) / 1000);
  for (const dir of [options.recordDir, options.workDir]) fs.mkdirSync(dir, { recursive: true });
  // An open that fails ends the host it started (src/host/adapter.ts, openHostSession).
  const session = await openHostSession(options);
  let noteOn;
  let stats;
  let ended;
  try {
    if (presetId !== null) await session.loadPreset(presetId); // before the recording, as the engine does
    await session.configure({ ...configuration.process, pacing: 'realtime' });
    await session.start(wavPath);
    const now = Number((await processed(session, samples(SETTLE_MS), sleep)).samples);
    // On a whole second at least half a second ahead: a take starts its content on one, too.
    const atSample = Math.ceil((now + sampleRate / 2) / sampleRate) * sampleRate;
    const summary = await session.uploadSchedule(
      [{ kind: 'note', atMs: 0, note: NOTE.midi, velocity: NOTE.velocity, durationMs: NOTE.holdMs }], { atSample });
    noteOn = Number(summary.firstSample);
    stats = await processed(session, noteOn + samples(RECORDED_MS), sleep);
    await session.stop(); // releases the notes first
    ended = await session.shutdown();
  } catch (err) {
    await session.abort(errText(err)).catch(() => {}); // a host that is still there shows in the check `cleanup`
    throw err;
  }
  if (!ended.record.ok) throw new Error(`the host session ended as ${ended.outcome}: ${JSON.stringify(ended.record.failures)}`);
  const read = await app.readWav(wavPath);
  if (!read.ok) throw new Error(read.reason);
  return { row: rowOf(read.wav, noteOn, { ...app, capture: configuration.capture }), stats };
}

// ---- the decision -----------------------------------------------------------------------------------------------------

/**
 * FR-024 on the measured rows. `slow` holds the presets that fail the check in use after the decision, whichever the
 * application has now (plan 3.9).
 */
export function decide({ presets, defaultSound }) {
  const needed = Math.ceil(PRESET_BAR * presets.length);
  const count = (check) => presets.filter((row) => row[check]).length;
  const passing = count('passesToday');
  const remedy = passing < needed || !defaultSound.passesToday;
  const stop = remedy && (count('passesPerSegment') < needed || !defaultSound.passesPerSegment);
  const inUse = remedy ? 'passesPerSegment' : 'passesToday';
  return { needed, passing, remedy, stop, slow: presets.filter((row) => !row[inUse]).map((row) => row.id) };
}

/** The fixed sentence for the description of a slow preset (plan 3.8). */
export const slowSentence = ({ firstAudibleMs }) => (firstAudibleMs === null
  ? `Not audible in the first ${NOTE.holdMs / 1000} s.`
  : `Slow to start: first audible after about ${firstAudibleMs} ms.`);

// ---- the generation test and the written files ------------------------------------------------------------------------

/** `npm run test:host -- <generationTest>` from the repository root; npm's own script, since Node starts no .cmd without a shell. */
export function generationTestCommand(data, laneData, baseEnv = process.env) {
  return {
    command: process.execPath,
    args: [path.join(path.dirname(process.execPath), 'node_modules', 'npm', 'bin', 'npm-cli.js'), '--prefix', 'apps/krate-demo',
      'run', 'test:host', '--', laneData.generationTest],
    env: {
      ...baseEnv,
      KRATE_DEMO_HOST_EXE: abs(data.host),
      [`KRATE_DEMO_${data.plugin.toUpperCase()}_VST3`]: abs(data.bundle),
    },
  };
}

const readmeText = ({ plugin, digest, head, command }) => `# The plugin metadata snapshot of ${plugin}

\`plugin-metadata.json\` holds the bytes that \`krate-demo metadata\` wrote for the plugin through the real host. Never edit it:
run the command again.

- Snapshot SHA-256: \`${digest}\`
- Commit: \`${head}\`
- Command: \`${command}\`
`;

/** onsets.json (plan 4.2): one member per line, and one preset per line, so that a review can cite a line. */
function onsetsText(record) {
  const members = Object.entries(record).map(([name, value]) => {
    const text = name === 'presets' ? `[\n${value.map((row) => `    ${JSON.stringify(row)}`).join(',\n')}\n  ]` : JSON.stringify(value);
    return `  ${JSON.stringify(name)}: ${text}`;
  });
  return `{\n${members.join(',\n')}\n}\n`;
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

const SEAMS = {
  say: console.log, repo: abs('.'), scratch: SCRATCH_18, runApp, runChild, openHostSession: app.openHostSession,
  hosts: hostProcesses, busy: busyMachine, gitDiffQuiet: undefined, head: headCommit, sleep: delay,
};

async function preconditions(argv, { repo, hosts, busy, gitDiffQuiet, head }) {
  const at = (file) => path.resolve(repo, file);
  const [argument, option] = argv;
  if (argv.length < 1 || argv.length > 2 || !/\.json$/i.test(argument) || (argv.length === 2 && option !== '--snapshot')) throw new Error(USAGE);
  const dataFile = path.relative(repo, at(argument)).replaceAll('\\', '/');
  if (dataFile.startsWith('../') || path.isAbsolute(dataFile)) throw new Error('the data file is outside the repository');
  const data = readAcceptanceData(at(dataFile), { needsTrial: false });
  const laneData = readLaneData({ runConfiguration: at(data.runConfiguration) });
  const { configuration } = await requireReady(data, { repo, gitDiffQuiet, hosts, busy });
  return {
    onlySnapshot: option !== undefined, laneData, configuration, head: head(), command: `node ${SCRIPT} ${argv.with(0, dataFile).join(' ')}`,
    records: recordsFolder(at(dataFile)), snapshotFolder: at(laneData.snapshotFolder), configurationBytes: fs.readFileSync(at(data.runConfiguration)),
    data: { ...data, bundle: at(data.bundle), host: at(data.host), sidecar: at(data.sidecar) },
  };
}

async function lane(argv, seams) {
  const { say, repo, scratch, hosts } = seams;
  const started = performance.now();
  let ready;
  try {
    ready = await preconditions(argv, seams);
  } catch (err) {
    throw new Refused(errText(err));
  }
  const { onlySnapshot, data, laneData, configuration, head, command, records, snapshotFolder } = ready;
  const clean = redactor(os.homedir(), '<home>'); // for the records: an error can name a file of the user's profile
  const folder = path.resolve(scratch, data.plugin, LANE);
  const [project, tmp, takes] = ['project', 'tmp', 'onsets'].map((name) => path.join(folder, name));
  const temp = { TEMP: tmp, TMP: tmp };
  const { check, finish } = checkList(LANE, { ...SNAPSHOT_CHECKS, ...(onlySnapshot ? {} : ONSET_CHECKS), ...CLEANUP_CHECK }, say);
  /** Runs `work` as the check `id`, which passes when nothing is thrown; `work` gives the detail. */
  const step = async (id, work) => {
    try {
      return check(id, true, await work());
    } catch (err) {
      if (err instanceof Refused) throw err;
      return check(id, false, { error: errText(err) });
    }
  };

  let snapshot;
  let digest;
  const snapshotStep = async () => {
    for (const dir of [project, tmp]) fs.rmSync(dir, { recursive: true, force: true });
    fs.mkdirSync(tmp, { recursive: true });
    await makeProject(project, {
      module: data.bundle, host: data.host, sidecar: data.sidecar, configuration: ready.configurationBytes, env: temp,
    }, seams.runApp);
    const bytes = fs.readFileSync(path.join(project, 'metadata', 'plugin-metadata.json'));
    snapshot = app.parseSnapshot(bytes, 'of the new project');
    if (snapshot.adapter.presets.length === 0) throw new Refused('the snapshot has no factory preset');
    digest = sha256(bytes);
    fs.mkdirSync(snapshotFolder, { recursive: true });
    fs.writeFileSync(path.join(snapshotFolder, 'plugin-metadata.json'), bytes);
    fs.writeFileSync(path.join(snapshotFolder, 'README.md'), readmeText({ plugin: data.plugin, digest, head, command }));
    return { sha256: digest, presets: snapshot.adapter.presets.length, parameters: snapshot.adapter.parameters.length };
  };

  const generationStep = async () => {
    const test = generationTestCommand(data, laneData);
    const log = path.join(folder, 'generation.log');
    const { exitCode, timedOut, stdout, stderr } = await seams.runChild('generation test', test.command, test.args,
      { cwd: path.resolve(repo), env: { ...test.env, ...temp }, log, guardMs: GENERATION_GUARD_MS });
    if (exitCode === 0 && !timedOut) return { exitCode };
    `${stdout}${stderr}`.split(/\r?\n/).filter((line) => line.trim() !== '').slice(-SHOWN_LINES).forEach((line) => say(`  ${line}`));
    throw new Error(`${laneData.generationTest} ${timedOut ? 'ran into its time limit' : `ended with exit code ${exitCode}`}, log ${log}`);
  };

  const sounds = [];
  const onsetsFile = path.join(records, 'onsets.json');
  let onsets;
  const onsetsStep = async () => {
    fs.rmSync(onsetsFile, { force: true }); // a run that ends early leaves no earlier measurement as its own
    fs.rmSync(takes, { recursive: true, force: true });
    const rows = [];
    for (const presetId of [null, ...snapshot.adapter.presets.map((p) => p.presetId)]) {
      const name = presetId ?? 'default sound';
      const dir = path.join(takes, name.replaceAll(' ', '-'));
      const t0 = performance.now();
      let measured;
      try {
        measured = await withTemp(tmp, () => measureSound({
          presetId, configuration, wavPath: path.join(dir, 'sound.wav'),
          options: {
            hostExe: data.host, modulePath: data.bundle, classId: snapshot.plugin.classId, ...app.adapterMaps(snapshot),
            seeds: configuration.seeds, recordDir: path.join(dir, 'record'), workDir: path.join(dir, 'work'),
            env: { ...process.env },
          },
        }, seams));
      } catch (err) {
        throw new Error(`${name}: ${errText(err)}`);
      }
      const { row, stats } = measured;
      rows.push(row);
      sounds.push({ id: presetId, wallMs: Math.round(performance.now() - t0), lateBlocks: stats.lateBlocks,
        maxLatenessMs: Number(stats.maxLatenessNs) / 1e6 });
      say(`  ${name}, ${row.firstAudibleMs === null ? 'not audible' : `first audible after ${row.firstAudibleMs} ms`}`);
    }
    const [defaultSound, ...rest] = rows;
    const presets = rest.map((row, i) => ({ id: snapshot.adapter.presets[i].presetId, ...row }));
    const { sampleRate, blockSize, channels } = configuration.process;
    onsets = {
      schemaVersion: 1, lane: 'm18', plugin: data.plugin, head, snapshotSha256: digest, note: NOTE,
      process: { sampleRate, blockSize, channels }, floorDbfs: app.resolveConfiguration(configuration.capture).audioFloorDbfs,
      windowMs: app.FIXED_BARS.rmsWindowMs, defaultSound, presets, decision: decide({ presets, defaultSound }),
    };
    fs.mkdirSync(records, { recursive: true });
    fs.writeFileSync(onsetsFile, onsetsText(onsets));
    return { sounds: rows.length, withLateBlocks: sounds.filter((s) => s.lateBlocks > 0).length };
  };

  const measured = await step('snapshot', snapshotStep) && await step('generation', generationStep)
    && !onlySnapshot && await step('onsets', onsetsStep);
  if (measured) {
    const { decision } = onsets;
    check('decision', !decision.stop, { ...decision, ...(decision.stop ? { next: 'ask the user' } : {}) });
  }
  await step('cleanup', async () => {
    const left = hosts();
    if (left.length > 0) throw new Error(`host processes that are still there: ${left.join(', ')}`);
  });

  const { checks, pass, lastLine } = finish(null);
  writeJson(path.join(records, LANE, 'result.json'), clean({
    schemaVersion: 1, lane: 'm18', plugin: data.plugin, head, pass, command, wallMs: Math.round(performance.now() - started), sounds, checks,
  }));
  if (measured) sayDecision(onsets, say);
  else if (pass) say('next: commit the snapshot, its README and the records');
  say(lastLine);
  return pass ? 0 : 1;
}

function sayDecision({ presets, decision }, say) {
  const { needed, passing, remedy, stop, slow } = decision;
  say(`${passing} of ${presets.length} presets pass today's check, ${needed} are needed; remedy: ${remedy ? 'needed' : 'not needed'}`);
  if (slow.length > 0) say('slow presets, each with the sentence to append to its description in the sidecar:');
  for (const id of slow) say(`  ${id}: ${slowSentence(presets.find((row) => row.id === id))}`);
  if (stop) say('next: ask the user. The remedy is not enough either, and no bar is lowered (FR-024)');
  else if (slow.length > 0) {
    say('next: append the sentences, name the presets in exceptions.md, commit, build again (lane B18), then run this lane with --snapshot');
  } else say('next: commit the snapshot, its README and the records');
}

/** Resolves the exit code. The seams are for the tests; repository-relative paths start at `repo`. */
export async function main(argv, seams = {}) {
  const all = { ...SEAMS, ...seams };
  try {
    return await lane(argv, all);
  } catch (err) {
    if (!(err instanceof Refused)) throw err;
    all.say(`${LANE}: refused: ${err.message}`);
    return 2;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
