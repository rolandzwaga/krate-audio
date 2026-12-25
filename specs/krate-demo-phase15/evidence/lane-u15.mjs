// lane-u15.mjs -- lane U15 of Krate Demo Phase 15: what the user watches, and the six questions (specs/krate-demo-phase15
// tasks.md T036; plan §10; spec SC-025). Run by the main loop after lane A15 passed; never by an agent, never in a gate.
// Reads only, asks nothing, opens no socket and no player.
//
// CLI: node specs/krate-demo-phase15/evidence/lane-u15.mjs        (no arguments)
//
// It prints the two video paths with their hashes, checks that they are the videos lane A15 measured, and prints the
// questions. The user watches both with sound and answers the main loop, which writes records/lane-u15/record.json in the
// printed form. This script never writes that file, so that a second run cannot replace the answers. Its PASS says that
// the videos are the right ones; SC-025 is met by six times "yes" in the record. A "no" is a ruling in the spec first,
// then a change.
//
// Exit codes: 0 both videos are those of lane A15's record; 1 one is missing or another file; 2 usage, or lane A15 has
// not passed.

import fs from 'node:fs';

import { A15_RECORD, checkList, errText, readRecord, RECORDS_DIR, sha256File } from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase15/evidence/lane-u15.mjs';
const LANE = 'lane-u15';
const RECORD = `${RECORDS_DIR}/lane-u15/record.json`;

const PLANNED = {
  preview: 'the preview is the one lane A15 measured',
  final: 'the final video is the one lane A15 measured',
};

// SC-025's six points; every answer must be yes.
const QUESTIONS = [
  ['speech', 'Is the speech understandable throughout?'],
  ['plugin', 'Is the plugin clearly audible in the pauses?'],
  ['subtitles', 'Are the subtitles readable, and do they match the speech?'],
  ['titles', 'Are the titles complete?'],
  ['joins', 'Is every join free of a click you hear and of a jump you see?'],
  ['colours', 'Do the colours match the plugin?'],
];

function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`${LANE}: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)\n`);
    return 2;
  }
  let videos;
  try {
    const a15 = readRecord(A15_RECORD);
    if (a15.pass !== true) throw new Error(`lane A15 did not pass: ${a15.lastLine ?? 'no last line'}`);
    videos = a15.videos;
  } catch (err) {
    console.log(`${LANE}: refused: run lane A15 first (${errText(err)})`);
    return 2;
  }

  const { check, finish } = checkList(LANE, PLANNED);
  const found = {};
  for (const id of Object.keys(PLANNED)) {
    const { path: file, sha256: expected } = videos[id];
    const sha256 = fs.existsSync(file) ? sha256File(file) : null;
    found[id] = { path: file, sha256 };
    console.log(`${id}: ${file}\n  sha256 ${sha256 ?? 'none: the file is missing'}`);
    check(id, sha256 === expected, { expected, found: sha256 });
  }
  const { pass, lastLine } = finish(null);

  if (pass) {
    console.log('\nWatch both videos with sound, then answer yes or no:');
    QUESTIONS.forEach(([, question], i) => console.log(`  ${i + 1}. ${question}`));
    console.log(`\nThe main loop writes the answers to ${RECORD}, "yes" or "no" for each null:`);
    console.log(JSON.stringify({ schemaVersion: 1, date: null, videos: found,
      answers: QUESTIONS.map(([id, question]) => ({ id, question, answer: null })) }, null, 2));
    console.log('');
  }
  console.log(lastLine);
  return pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
