// v16-voice.mjs -- lane V16 of Krate Demo Phase 16: what the user has to record for the acceptance file, and the check of
// the recorded files (specs/krate-demo-phase16 tasks.md T032, plan §3.11; spec FR-019, FR-029, FR-030, SC-021, SC-022). Run
// by the main loop; never by an agent, never in a gate. Asks nothing, starts no host, opens no socket. The user's folder is
// only listed and read, and its path is in no output line and in no file: `<voices>` stands in its place.
//
// CLI: node specs/krate-demo-phase16/evidence/v16-voice.mjs prepare <data file>
//      node specs/krate-demo-phase16/evidence/v16-voice.mjs check <data file> <folder>
//
// Preconditions of both: the data file complete; the user's confirmation for the last round's demo.json, which the data file
// names; that same file in the trial's project (<scratch>/<plugin>/trial/<attempt>/project), where the application's own
// commands run; an earlier record of this lane readable.
//
// prepare: writes to-record.txt into the scratch folder, the application's narration script with only the entries that need
//   a new file: all of them on the first run, then those whose ID or text is not in this plugin's earlier record.
// check: the folder is outside the repository and F:/tmp by real path. Checks:
//   file.<id>      exactly one file has the narration ID as its stem (letter case kept) and an accepted extension (letter
//                  case ignored). An entry with its recorded ID and text has its recorded file; one whose text changed has
//                  another file than before;
//   files.refused  no file that import-voice would refuse by its name: an accepted extension on another stem, or a narration
//                  ID with another extension. Any other file is ignored;
//   voices         `import-voice` read every file, so the application itself has converted and measured it.
//
// Record: records/lane-v16-<plugin>/record.json (shape: tasks.md "Frozen record shapes"). Only a check that passes writes it.
// A failed one leaves the earlier record, because the next prepare compares with it. To record an unchanged text again, delete
// the record first; check then takes every file of the folder as new.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition, nothing written.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, APP_DIR, checkList, errText, headCommit, laneRecords, loadApp, MAIN_TS, readAcceptanceData, readVersioned, redactor,
  runChild, SCRATCH_DIR, sha256File, writeJson,
} from './lane-common.mjs';
import { confirmationProblem, readTrial } from './trial-record.mjs';

const { INPUT_FORMATS, isInside, readVoiceAsset, renderScriptText } = await loadApp({
  'src/narration/constants.ts': ['INPUT_FORMATS'],
  'src/narration/script.ts': ['renderScriptText'],
  'src/narration/voice-asset.ts': ['readVoiceAsset'],
  'src/project/paths.ts': ['isInside'],
});

const SCRIPT = 'specs/krate-demo-phase16/evidence/v16-voice.mjs';
const LANE = 'lane-v16';
const USAGE = `usage: node ${SCRIPT} prepare <data file>.json | check <data file>.json <folder>`;

/**
 * One command of the application, started in options.cwd. lane-common's runApp always starts in the application's folder;
 * import-voice is started in the user's folder instead, with `--from .`, because it writes its arguments into the project's
 * lock file.
 */
export const runApplication = (label, args, options) => runChild(label, process.execPath, [path.join(APP_DIR, MAIN_TS), ...args],
  options);

// What both commands need; throws when a precondition does not hold. An entry's `earlier` is its file in this plugin's last
// record, and `kept` says that the text is still the one of that file.
function laneInputs(dataFile, { repoRoot, scratch }) {
  const data = readAcceptanceData(dataFile, { needsTrial: true });
  const { plugin, trialRecord } = data;
  const trialDir = path.join(repoRoot, trialRecord);
  const problem = confirmationProblem(trialDir);
  if (problem !== null) throw new Error(`${trialRecord}: ${problem}`);
  const trial = readTrial(trialDir);
  if (trial.plugin !== plugin) throw new Error(`${trialRecord} is a trial of ${trial.plugin}, the data file is about ${plugin}`);

  const { demoSha256 } = trial.confirmation;
  const isConfirmed = (file) => fs.existsSync(file) && sha256File(file) === demoSha256;
  const demoFile = path.join(repoRoot, data.demoFile);
  if (!isConfirmed(demoFile)) throw new Error(`${data.demoFile} is not the confirmed demo.json of ${trialRecord}`);
  const project = path.join(scratch, plugin, 'trial', String(trial.attempt), 'project');
  if (!isConfirmed(path.join(project, 'demo.json'))) throw new Error(`the trial's project does not hold the confirmed demo.json: ${project}`);

  const recordFile = path.join(repoRoot, laneRecords(plugin, 'v16'), 'record.json');
  const recorded = fs.existsSync(recordFile) ? readVersioned(recordFile, { what: 'lane V16\'s record' }).files : [];
  const entries = readVersioned(demoFile, { what: 'demo file' }).narration.map(({ id, text }) => {
    const earlier = recorded.find((f) => f.narrationId === id);
    return { id, text, earlier, kept: earlier?.text === text };
  });
  return { plugin, trialRecord, demoSha256, project, recordFile, recorded, entries };
}

// Why the voice files cannot be in `folder`; null when they can. By real path, so a junction hides nothing.
function folderProblem(folder, { repoRoot, scratch }) {
  if (!fs.statSync(folder, { throwIfNoEntry: false })?.isDirectory()) return 'no such folder with voice files';
  const real = fs.realpathSync.native(folder);
  for (const [root, what] of [[repoRoot, 'the repository'], [path.dirname(scratch), 'the temporary folder F:/tmp']]) {
    if (isInside(fs.realpathSync.native(root), real)) return `the folder with the voice files is inside ${what}`;
  }
  return null;
}

// The folder's files sorted out by name alone, as import-voice does (FR-008 and FR-009 of Phase 14).
function matchFiles(folder, ids) {
  const matched = new Map(ids.map((id) => [id, []]));
  const refused = [];
  for (const entry of fs.readdirSync(folder, { withFileTypes: true })) {
    if (entry.isDirectory()) continue;
    const { name: stem, ext } = path.parse(entry.name);
    const accepted = Object.hasOwn(INPUT_FORMATS, ext.toLowerCase());
    if (accepted && matched.has(stem)) matched.get(stem).push(entry.name);
    else if (accepted) refused.push(`${entry.name}: no narration entry has this ID (letter case counts)`);
    else if (matched.has(stem)) refused.push(`${entry.name}: not one of ${Object.keys(INPUT_FORMATS).join(', ')}`);
  }
  return { matched, refused };
}

// The one file of an entry, or why there is none.
function voiceFile(folder, names, { earlier, kept }) {
  if (names.length !== 1) return { problem: names.length === 0 ? 'no file' : 'more than one file' };
  const file = path.join(folder, names[0]);
  let found;
  try {
    found = { name: names[0], bytes: fs.statSync(file).size, sha256: sha256File(file) };
  } catch (err) {
    return { problem: `unreadable (${err.code ?? 'error'})` };
  }
  const same = found.sha256 === earlier?.sha256;
  if (kept && !same) return { problem: 'not the recorded file, and its text has not changed' };
  if (earlier !== undefined && !kept && same) return { problem: 'still the recording of the earlier text' };
  return { found };
}

// The length of the voice the application made from this file for this text, or why there is none. import-voice leaves a file
// out, with exit code 0, when it knows it from another text.
function importedLength(project, id, text, sha256) {
  try {
    const voice = readVoiceAsset(fs.readFileSync(path.join(project, 'voice', `${id}.json`), 'utf8'));
    const textSha256 = crypto.createHash('sha256').update(text).digest('hex');
    if (voice.source.sha256 !== sha256 || voice.textSha256 !== textSha256) return { problem: 'the project has a voice of another file or text' };
    return { durationMs: voice.wav.durationMs };
  } catch (err) {
    return { problem: errText(err) };
  }
}

/** Resolves the exit code. The seams are for the tests; repository-relative paths start at `repoRoot`. */
export async function main(argv, { say = console.log, repoRoot = abs('.'), scratch = SCRATCH_DIR, application = runApplication } = {}) {
  const [command, dataFile, givenFolder] = argv;
  // An argument in the wrong place could be the user's folder, so the line repeats none.
  if (argv.length !== { prepare: 2, check: 3 }[command] || !/\.json$/i.test(dataFile)) {
    say(`${LANE}: refused: ${USAGE}`);
    return 2;
  }
  const checks = command === 'check';
  const folder = checks ? path.resolve(givenFolder) : undefined;
  const clean = checks ? redactor(folder, '<voices>') : (value) => value;
  const print = (line) => say(clean(line));

  let inputs;
  let head;
  try {
    inputs = laneInputs(dataFile, { repoRoot, scratch });
    const problem = checks ? folderProblem(folder, { repoRoot, scratch }) : null;
    if (problem !== null) throw new Error(problem);
    head = headCommit();
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }
  const { plugin, trialRecord, demoSha256, project, recordFile, recorded, entries } = inputs;

  const start = async (args, cwd) => {
    const { exitCode, timedOut, stdout, stderr } = await application(args[0], args, { cwd, clean });
    for (const line of `${stdout}${stderr}`.split(/\r?\n/)) if (line.trim() !== '') print(`  ${line}`);
    return exitCode === 0 && !timedOut ? null : { exitCode, timedOut };
  };

  if (!checks) {
    const { check, finish } = checkList(LANE, { script: 'the application wrote the narration script' }, print);
    const out = path.join(scratch, plugin, LANE);
    const wrong = await start(['narration-script', project, '--out', out], APP_DIR);
    if (check('script', wrong === null, wrong)) {
      const script = readVersioned(path.join(out, 'narration-script.json'), { what: 'narration script' });
      const segments = script.segments.filter((s) => !entries.find((e) => e.id === s.narrationSegmentId).kept);
      const target = path.join(out, 'to-record.txt');
      fs.writeFileSync(target, renderScriptText({ ...script, segments }));
      print(`${segments.length} of ${entries.length} entries need a new recording${segments.length > 0 ? `; read them from ${target}` : ''}`);
      for (const s of segments) print(`record ${s.expectedFileName}: ${s.text}`);
      const isKept = (file) => entries.some((e) => e.kept && e.earlier === file);
      for (const file of recorded) {
        print(isKept(file) ? `keep ${file.name}` : `replace or remove ${file.name}: its text has changed or is gone`);
      }
      print(`then: node ${SCRIPT} check <data file> <folder>`);
    }
    const { pass, lastLine } = finish(null);
    print(lastLine);
    return pass ? 0 : 1;
  }

  const { check, finish } = checkList(LANE, {
    ...Object.fromEntries(entries.map(({ id }) => [`file.${id}`, `one voice file for ${id}`])),
    'files.refused': 'no file import-voice would refuse by its name',
    voices: 'the application read every voice file',
  }, print);
  const { matched, refused } = matchFiles(folder, entries.map((e) => e.id));
  const files = [];
  for (const { id, text, earlier, kept } of entries) {
    const names = matched.get(id);
    const { found, problem } = voiceFile(folder, names, { earlier, kept });
    if (check(`file.${id}`, found !== undefined, { names, problem })) files.push({ narrationId: id, text, ...found, durationMs: null, kept });
  }
  check('files.refused', refused.length === 0, refused);

  if (files.length === entries.length && refused.length === 0) {
    const wrong = await start(['import-voice', project, '--from', '.'], folder);
    const problems = [];
    for (const file of wrong === null ? files : []) {
      const { durationMs, problem } = importedLength(project, file.narrationId, file.text, file.sha256);
      if (problem === undefined) file.durationMs = durationMs;
      else problems.push(`${file.name}: ${problem}`);
    }
    check('voices', wrong === null && problems.length === 0, wrong ?? problems);
  }

  const { pass, lastLine } = finish('a voice file is missing or refused');
  if (pass) {
    writeJson(recordFile, clean({ schemaVersion: 1, lane: 'v16', plugin, head, demoSha256, trialRecord, pass, files }));
    print(`record ${path.relative(repoRoot, recordFile).replaceAll('\\', '/')}`);
  }
  print(lastLine);
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
