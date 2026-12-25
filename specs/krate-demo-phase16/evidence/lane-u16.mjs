// lane-u16.mjs -- lane U16 of Krate Demo Phase 16: the user watches the final video and answers six questions, and gets a
// checked copy of the finished project (specs/krate-demo-phase16 tasks.md T027, plan §3.13; spec SC-016, SC-023, FR-025,
// FR-034). Run by the main loop after lane A16 passed; never by an agent, never in a gate. Asks nothing, starts no player,
// opens no socket.
//
// CLI: node specs/krate-demo-phase16/evidence/lane-u16.mjs <data file>
//      node specs/krate-demo-phase16/evidence/lane-u16.mjs <data file> --keep <folder>
//
// The first form checks that the video is the one lane A16 checked, prints its path and the questions, and writes
// records/lane-u16-<plugin>/record.json with `answers: null`. The main loop writes the user's answers there. PASS says that
// the video is the right one; SC-016 is met by six times "yes" in the record.
// The second form copies the whole finished project to a folder of the user's and compares every file. The folder is an
// absolute path outside the repository and F:/tmp, and empty or not there yet. The record says that a checked copy was made,
// never where: the folder's path is in no output line and in no file.
//
// Lane A16's record names the video by its absolute path. The project is the folder above it that holds project.json.
//
// Exit codes: 0 passed; 1 the copy failed or differs, and the record stays as it was; 2 usage or a failed precondition,
// nothing written.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, checkList, errText, headCommit, laneRecords, readAcceptanceData, readVersioned, RECORDS_DIR, redactor, SCRATCH_DIR, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase16/evidence/lane-u16.mjs';
const LANE = 'lane-u16';
const USAGE = `usage: node ${SCRIPT} <data file>.json [--keep <absolute folder>]`;

const VIDEO_CHECK = { video: 'the video is the one lane A16 checked' };
const COPY_CHECK = { copy: 'the copy holds every file of the project with its size and SHA-256, and no other' };

// SC-016, word for word; every answer must be yes.
const QUESTIONS = [
  'Would someone who does not know the plugin understand what is shown?',
  'Is everything that is said about the plugin correct?',
  'Do picture and sound show what the voice is talking about at that moment?',
  'Is the plugin\'s own interface clearly visible, and its sound clearly audible?',
  'Are the voice and the subtitles easy to follow?',
  'Do you accept this as the first prototype\'s demonstration?',
];

// In pieces, because a recording can be larger than the 2 GiB one read may give.
async function hashOf(file) {
  const hash = crypto.createHash('sha256');
  for await (const chunk of fs.createReadStream(file)) hash.update(chunk);
  return hash.digest('hex');
}

// Every file below `dir`: relative path with "/" to { bytes, sha256 }.
async function listTree(dir) {
  const files = new Map();
  for (const entry of fs.readdirSync(dir, { recursive: true, withFileTypes: true })) {
    if (entry.isDirectory()) continue;
    const file = path.join(entry.parentPath, entry.name);
    files.set(path.relative(dir, file).replaceAll('\\', '/'), { bytes: fs.statSync(file).size, sha256: await hashOf(file) });
  }
  return files;
}

function differences(source, copy) {
  const problems = [];
  for (const [name, { bytes, sha256 }] of source) {
    const found = copy.get(name);
    if (!found) problems.push(`${name}: missing`);
    else if (found.bytes !== bytes) problems.push(`${name}: ${found.bytes} bytes instead of ${bytes}`);
    else if (found.sha256 !== sha256) problems.push(`${name}: another SHA-256`);
  }
  for (const name of copy.keys()) if (!source.has(name)) problems.push(`${name}: not in the project`);
  return problems;
}

// The path without links. The part of it that does not exist yet is added as it is.
function realPath(p) {
  if (fs.lstatSync(p, { throwIfNoEntry: false }) || path.dirname(p) === p) return fs.realpathSync.native(p);
  return path.join(realPath(path.dirname(p)), path.basename(p));
}

function isInside(folder, root) {
  const relative = path.relative(root, folder); // in any letter case on Windows
  return relative.split(path.sep)[0] !== '..' && !path.isAbsolute(relative);
}

// Why the project cannot be kept in `folder`, a real path; null when it can.
function folderProblem(folder, { repoRoot, tmpRoot }) {
  if (isInside(folder, realPath(repoRoot))) return 'the folder to keep the project in is inside the repository';
  if (isInside(folder, realPath(tmpRoot))) return 'the folder to keep the project in is inside the temporary folder F:/tmp';
  const stat = fs.statSync(folder, { throwIfNoEntry: false });
  if (stat && !stat.isDirectory()) return 'the path to keep the project in is no folder';
  if (stat && fs.readdirSync(folder).length > 0) return 'the folder to keep the project in is not empty';
  return null;
}

function projectOf(video) {
  for (let dir = path.dirname(video); ; dir = path.dirname(dir)) {
    if (fs.existsSync(path.join(dir, 'project.json'))) return dir;
    if (path.dirname(dir) === dir) throw new Error(`no folder above ${video} holds project.json`);
  }
}

// Lane A16's video, { file, sha256 }; throws when the lane has not passed or the file is not the one it checked.
async function checkedVideo(plugin, recordsDir) {
  const file = `${laneRecords(plugin, 'a16', recordsDir)}/result.json`;
  if (!fs.existsSync(abs(file))) throw new Error(`run lane A16 first (${file} missing)`);
  const record = readVersioned(file, { what: 'lane A16\'s record' });
  if (record.plugin !== plugin) throw new Error(`${file} is about the plugin ${record.plugin}, the data file about ${plugin}`);
  if (record.pass !== true) throw new Error(`lane A16 has not passed (${file}: ${record.verdict})`);
  const video = abs(record.video.file);
  if (!fs.existsSync(video)) throw new Error(`the video ${record.video.file} is missing; run lane A16 again`);
  const sha256 = await hashOf(video);
  if (sha256 !== record.video.sha256) {
    throw new Error(`the video ${record.video.file} is not the one lane A16 checked: SHA-256 ${sha256}, recorded ${record.video.sha256}`);
  }
  return record.video;
}

/** Resolves the exit code. The seams are for the tests; `beforeCheck` runs between the copy and its check. */
export async function main(argv, {
  say = console.log, recordsDir = RECORDS_DIR, repoRoot = abs('.'), tmpRoot = path.dirname(SCRATCH_DIR), beforeCheck = () => {},
} = {}) {
  const [dataFile, option, folder] = argv;
  const keeps = argv.length === 3 && option === '--keep' && path.isAbsolute(folder);
  // An argument in the wrong place could be the user's folder, so the line repeats none.
  if (!(argv.length === 1 || keeps) || !/\.json$/i.test(dataFile)) {
    say(`${LANE}: refused: ${USAGE}`);
    return 2;
  }

  let clean = (value) => value;
  const print = (line) => say(clean(line));
  let video;
  let recordFile;
  let earlier;
  let target;
  let project;
  let source;
  try {
    if (keeps) {
      const given = redactor(folder, '<keep>');
      clean = given;
      try {
        target = realPath(path.resolve(folder));
      } catch {
        throw new Error('the folder to keep the project in cannot be reached'); // the reason names a part of its path
      }
      const real = redactor(target, '<keep>'); // of a folder that does not exist yet, redactor() knows no real path
      clean = (value) => real(given(value));
    }
    const { plugin } = readAcceptanceData(dataFile, { needsTrial: false });
    video = await checkedVideo(plugin, recordsDir);
    recordFile = `${laneRecords(plugin, 'u16', recordsDir)}/record.json`;
    earlier = fs.existsSync(abs(recordFile)) ? readVersioned(recordFile, { what: 'lane U16\'s record' }) : null;
    const sameVideo = earlier?.videoSha256 === video.sha256;
    if (keeps) {
      if (earlier === null) throw new Error(`run this script without --keep first (${recordFile} missing)`);
      if (!sameVideo) throw new Error(`${recordFile} is about another video; run this script without --keep first`);
      const problem = folderProblem(target, { repoRoot, tmpRoot });
      if (problem !== null) throw new Error(problem);
      project = projectOf(abs(video.file));
      source = await listTree(project);
    } else {
      if (sameVideo && earlier.answers !== null) throw new Error(`${recordFile} already has answers about this video`);
      writeJson(recordFile, { schemaVersion: 1, lane: 'u16', plugin, head: headCommit(), videoSha256: video.sha256,
        questions: QUESTIONS, answers: null, pass: false, keptCopy: sameVideo ? earlier.keptCopy : null });
    }
  } catch (err) {
    print(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const { check, finish } = checkList(LANE, keeps ? { ...VIDEO_CHECK, ...COPY_CHECK } : VIDEO_CHECK, print);
  check('video', true);
  if (keeps) {
    let problems;
    try {
      await fs.promises.cp(project, target, { recursive: true });
      await beforeCheck();
      problems = differences(source, await listTree(target));
    } catch (err) {
      problems = [errText(err)];
    }
    if (check('copy', problems.length === 0, { problems: problems.length, first: problems.slice(0, 20) })) {
      const bytes = [...source.values()].reduce((sum, file) => sum + file.bytes, 0);
      writeJson(recordFile, clean({ ...earlier, keptCopy: { files: source.size, bytes, checkedAt: new Date().toISOString() } }));
      print(`${source.size} files, ${bytes} bytes; recorded in ${recordFile}`);
    }
  } else {
    print(`\nvideo: ${video.file}\n  sha256 ${video.sha256}`);
    print('\nWatch the whole video with sound, then answer yes or no:');
    QUESTIONS.forEach((question, i) => print(`  ${i + 1}. ${question}`));
    print(`\nThe main loop writes the answers to ${recordFile}: "answers", six times "yes" or "no" in this order, and "pass", `
      + 'true only with six times "yes".');
    print(`Then the copy for the user: node ${SCRIPT} <data file> --keep <folder>\n`);
  }
  const { pass, lastLine } = finish(null);
  print(lastLine);
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
