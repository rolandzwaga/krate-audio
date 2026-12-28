// u14-record.mjs -- lane U14, step 4: the record of the corrected list and of the user's voice files
// (specs/krate-demo-phase14 tasks.md T022; plan §10.2, binding; spec "Lanes" row U14). Run by the main loop after the
// user corrected plugins/profundum/demo/metadata.json and recorded the three narration segments; never by an agent.
// Reads no stdin, asks nothing, opens no socket, starts no host. The user's folder is only listed and read.
//
// CLI: node specs/krate-demo-phase14/evidence/u14-record.mjs <folder>
//
// Preconditions, before anything is written: apps/krate-demo/node_modules installed; the reference demo.json readable
// (schemaVersion 1) with three narration entries; <folder> an existing directory, outside the repository (no media file
// enters it) and outside the lanes' scratch folder (which is cleared; the user keeps this folder for Phase 16).
//
// Checks:
//   sidecar        plugins/profundum/demo/metadata.json reads through the application's readSidecar and has a list with
//                  at least one entry;
//   file.<id>      exactly one file of the folder has the narration ID as its stem (letter case kept) and an accepted
//                  extension (letter case ignored), as FR-008 matches them;
//   files.refused  no file that import-voice would refuse by its name (FR-009): an accepted extension on another stem,
//                  or a narration ID with another extension. Any other file is ignored and counted.
//
// Record: records/lane-u14/record.json (replaced by each run that passes the preconditions), without the folder:
//   { "schemaVersion": 1, "head": "<40 hex>", "phaseBase": "<hex>", "pass": true | false, "lastLine": "...",
//     "pronunciation": { "entries": <n>, "sha256": "<pronunciationHash>" } | null,
//     "files": [ { "narrationSegmentId", "name", "bytes", "sha256" }, ... ], "ignoredFiles": <n>, "checks": [...] }
// `files` is in the demo file's narration order. On a pass the folder's path goes to U14_FOLDER_FILE (lane-common.mjs), a
// local file in the scratch folder that lane C14 reads; on a failure that file is removed.
//
// Exit codes: 0 every check passed; 1 a check failed (the last line names which); 2 usage or a failed precondition.

import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

import {
  headCommit, phaseBase, pronunciationHash, REPO_ROOT, SCRATCH_DIR, sha256File, U14_FOLDER_FILE, U14_RECORD, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase14/evidence/u14-record.mjs';
const USAGE = `usage: node ${SCRIPT} <folder>`;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
const REFERENCE_DEMO = 'apps/krate-demo/tests/fixtures/demo-files/profundum-reference/demo.json';
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const NARRATION_COUNT = 3;

const abs = (p) => path.resolve(REPO_ROOT, p);
const errText = (err) => (err instanceof Error ? err.message : String(err));

// The folder's file names sorted out by name alone (FR-008, FR-009): matched (narration ID -> names), refused, ignored.
function matchVoiceFiles(names, narrationIds, extensions) {
  const matched = new Map(narrationIds.map((id) => [id, []]));
  const refused = [];
  let ignored = 0;
  for (const name of names) {
    const { name: stem, ext } = path.parse(name);
    const accepted = extensions.includes(ext.toLowerCase());
    if (accepted && matched.has(stem)) matched.get(stem).push(name);
    else if (accepted) refused.push(`${name}: unknown_narration_segment`);
    else if (matched.has(stem)) refused.push(`${name}: unsupported_format`);
    else ignored += 1;
  }
  return { matched, refused, ignored };
}

async function main(argv) {
  if (argv.length !== 1 || argv[0].startsWith('-')) {
    process.stderr.write(`u14-record: ${argv.length === 0 ? 'missing <folder>' : `unexpected arguments "${argv.join(' ')}"`}\n${USAGE}\n`);
    return 2;
  }

  // ---- preconditions: nothing is written before these hold ----------------------------------------------------------
  let folder;
  let names;
  let narrationIds;
  let extensions;
  let readSidecar;
  let head;
  let base;
  try {
    if (!fs.existsSync(path.join(APP_DIR, 'node_modules', 'ajv', 'package.json'))) {
      throw new Error('apps/krate-demo/node_modules is not installed (run npm ci there first)');
    }
    const app = (p) => import(pathToFileURL(path.join(APP_DIR, p)).href);
    const { isInside } = await app('src/project/paths.ts');
    const { INPUT_FORMATS } = await app('src/narration/constants.ts');
    ({ readSidecar } = await app('src/metadata/sidecar.ts'));
    extensions = Object.keys(INPUT_FORMATS);

    const demo = JSON.parse(fs.readFileSync(abs(REFERENCE_DEMO), 'utf8'));
    if (demo.schemaVersion !== 1) throw new Error(`${REFERENCE_DEMO}: schemaVersion ${demo.schemaVersion}, this lane reads 1`);
    narrationIds = demo.narration.map((n) => n.id);
    if (narrationIds.length !== NARRATION_COUNT) {
      throw new Error(`${REFERENCE_DEMO}: ${narrationIds.length} narration entries, ${NARRATION_COUNT} expected`);
    }

    folder = path.resolve(argv[0]);
    if (!fs.existsSync(folder) || !fs.statSync(folder).isDirectory()) throw new Error(`no such folder: ${folder}`);
    // By real path, so a junction does not hide a folder inside either root.
    const real = fs.realpathSync.native(folder);
    for (const [root, what] of [[REPO_ROOT, 'the repository'], [SCRATCH_DIR, 'the lanes\' scratch folder']]) {
      if (fs.existsSync(root) && isInside(fs.realpathSync.native(root), real)) {
        throw new Error(`${folder} is inside ${what}; keep the recordings in a folder of their own elsewhere`);
      }
    }
    names = fs.readdirSync(folder, { withFileTypes: true }).filter((e) => e.isFile()).map((e) => e.name).sort();
    head = headCommit();
    base = phaseBase();
  } catch (err) {
    console.log(`u14-record: refused: ${errText(err)}`);
    return 2;
  }

  const record = {
    schemaVersion: 1,
    script: SCRIPT,
    command: `node ${SCRIPT} <folder>`,
    task: 'T022 (lane U14; plan §10.2)',
    recordedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    pronunciation: null,
    files: [],
    ignoredFiles: 0,
    checks: [],
  };
  const check = (id, title, pass, detail) => {
    record.checks.push({ id, title, pass, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}${pass ? '' : ` (${JSON.stringify(detail)})`}`);
  };

  // ---- the corrected list -------------------------------------------------------------------------------------------
  let sidecarProblem = null;
  try {
    const list = readSidecar(abs(SIDECAR)).sidecar.pronunciation;
    record.pronunciation = { entries: list?.length ?? 0, sha256: pronunciationHash(list) };
    if (list.length === 0) sidecarProblem = 'the pronunciation list is empty';
  } catch (err) {
    sidecarProblem = errText(err);
  }
  check('sidecar', `${SIDECAR} reads and has a pronunciation list`, sidecarProblem === null,
    sidecarProblem === null ? record.pronunciation : { problem: sidecarProblem });

  // ---- the voice files ----------------------------------------------------------------------------------------------
  const { matched, refused, ignored } = matchVoiceFiles(names, narrationIds, extensions);
  record.ignoredFiles = ignored;
  for (const [id, found] of matched) {
    let problem = found.length === 1 ? null : found.length === 0 ? 'no file' : 'ambiguous_voice_file';
    if (problem === null) {
      const file = path.join(folder, found[0]);
      try {
        record.files.push({ narrationSegmentId: id, name: found[0], bytes: fs.statSync(file).size, sha256: sha256File(file) });
      } catch (err) {
        problem = `unreadable (${err.code ?? 'error'})`;   // the code alone: the message holds the folder
      }
    }
    check(`file.${id}`, `one voice file for ${id}`, problem === null, { names: found, problem });
  }
  check('files.refused', 'no file import-voice would refuse by its name', refused.length === 0, { refused });

  // ---- record -------------------------------------------------------------------------------------------------------
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.pass = failed.length === 0;
  record.lastLine = record.pass
    ? `u14-record: PASS ${record.checks.length}/${record.checks.length} checks`
    : `u14-record: FAIL ${failed.join(', ')} (${record.checks.length - failed.length}/${record.checks.length} checks passed)`;
  writeJson(U14_RECORD, record);
  if (record.pass) writeJson(U14_FOLDER_FILE, { schemaVersion: 1, folder });
  else fs.rmSync(U14_FOLDER_FILE, { force: true });
  console.log(`record ${U14_RECORD}`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
