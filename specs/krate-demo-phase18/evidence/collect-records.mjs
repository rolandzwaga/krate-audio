// collect-records.mjs -- lane C18: takes this phase's lane records out of Phase 16's folder (specs/krate-demo-phase18
// tasks.md T029; plan 3.9; FR-036). Run by the main loop, after lanes U18 and P18 have passed.
//
// CLI: node specs/krate-demo-phase18/evidence/collect-records.mjs
//
// Phase 16's scripts write their records beside Phase 16's own. This script
//   1. copies the seven folders of FOLDERS to records/ of this phase and compares the SHA-256 of every file;
//   2. only when all seven are proven, restores the tracked files of each folder from git and deletes the files that git
//      lists as untracked there, one by one and only those that were copied, then the folders this leaves empty;
//   3. checks that git shows no change in Phase 16's records.
// The local system listings (listing-*.json, ignored by git) are copied and deleted too; the copies are ignored as well.
//
// It never overwrites a copy with other content: after a run that stopped in step 2 that copy is the only new record.
//
// Exit codes: 0 passed; 1 a check failed (the last line names it); 2 usage or a failed precondition (nothing changed).
import fs from 'node:fs';
import path from 'node:path';

import { abs, git, sha256File } from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase18/evidence/collect-records.mjs';
const FROM = 'specs/krate-demo-phase16/evidence/records';
const TO = 'specs/krate-demo-phase18/evidence/records';

export const FOLDERS = Object.freeze(['lane-b16-profundum', 'lane-b16-seraphis', 'lane-v16-profundum', 'lane-v16-seraphis',
  'lane-a16-profundum', 'lane-a16-seraphis', 'lane-u16-seraphis']);

/** The lane that writes a folder. The Profundum voice check is Phase 16's own: this phase does not repeat it (FR-029). */
const LANE_OF = {
  'lane-b16-profundum': 'B18', 'lane-b16-seraphis': 'B18', 'lane-v16-profundum': 'V16', 'lane-v16-seraphis': 'V18',
  'lane-a16-profundum': 'P18', 'lane-a16-seraphis': 'A18', 'lane-u16-seraphis': 'U18',
};

/** The files of the seven folders below `root`: Map of '<folder>/<file>', with forward slashes, to the SHA-256. */
function hashFolders(root) {
  const hashes = new Map();
  for (const folder of FOLDERS) {
    const dir = path.join(root, folder);
    if (!fs.existsSync(dir)) continue;
    for (const entry of fs.readdirSync(dir, { recursive: true, withFileTypes: true })) {
      if (entry.isDirectory()) continue;
      const file = path.join(entry.parentPath, entry.name);
      hashes.set(path.relative(root, file).replaceAll('\\', '/'), sha256File(file));
    }
  }
  return hashes;
}

function gitText(repo, ...args) {
  const { status, stdout } = git(['-C', repo, ...args]);
  if (status !== 0) throw new Error(`git ${args[0]} ended with exit ${status}`);
  return stdout;
}

/** Removes the empty folders below `dir`, and `dir` itself when nothing is left in it. */
function removeEmptyFolders(dir) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (entry.isDirectory()) removeEmptyFolders(path.join(dir, entry.name));
  }
  if (fs.readdirSync(dir).length === 0) fs.rmdirSync(dir);
}

/** Brings one folder back to its committed state; `copied` holds the names whose copies are proven. */
function restoreFolder(repo, folder, copied) {
  const where = `${FROM}/${folder}`;
  if (gitText(repo, 'ls-files', '--', where) !== '') gitText(repo, 'restore', '--', where);
  // Without --exclude-standard git lists the ignored files as well.
  for (const file of gitText(repo, 'ls-files', '--others', '-z', '--', where).split('\0').filter((name) => name !== '')) {
    if (!copied.has(path.posix.relative(FROM, file))) throw new Error(`${file} has no copy, so it was not deleted`);
    fs.rmSync(path.join(repo, file));
  }
  removeEmptyFolders(path.join(repo, where));
}

/** The command line; returns the exit code. `repo`, `say` and `copyFile` are for the tests. */
export function main(argv, { repo = abs('.'), say = console.log, copyFile = fs.copyFileSync } = {}) {
  if (argv.length > 0) {
    say(`usage: node ${SCRIPT}`);
    return 2;
  }
  const [from, to] = [path.join(repo, FROM), path.join(repo, TO)];
  const fail = (problems) => {
    say(`collect-records: FAIL ${problems.join('; ')}`);
    return 1;
  };

  let originals;
  try {
    originals = hashFolders(from);
    const missing = FOLDERS.filter((folder) => ![...originals.keys()].some((file) => file.startsWith(`${folder}/`)));
    if (missing.length > 0) {
      throw new Error(missing.map((folder) => `lane ${LANE_OF[folder]} has no record: ${FROM}/${folder} is missing or empty`).join('; '));
    }
    const other = [...hashFolders(to)].filter(([file, sha256]) => originals.get(file) !== sha256).map(([file]) => `${TO}/${file}`);
    if (other.length > 0) {
      throw new Error(`an earlier copy is not the same as the original: ${other.join(', ')}. After a run that stopped while restoring `
        + 'it is the only new record: finish that restore by hand. A damaged copy: delete it and run again');
    }
  } catch (err) {
    say(`collect-records: refused: ${err.message}`);
    return 2;
  }

  // Until every copy is proven, Phase 16's folder holds the only new records.
  try {
    for (const file of originals.keys()) {
      fs.mkdirSync(path.dirname(path.join(to, file)), { recursive: true });
      try {
        copyFile(path.join(from, file), path.join(to, file));
      } catch (err) {
        throw new Error(`the copy of ${file} failed: ${err.message}`, { cause: err });
      }
    }
    originals = hashFolders(from); // a file may have been written meanwhile
    const copies = hashFolders(to);
    const wrong = [...new Set([...originals.keys(), ...copies.keys()])].filter((file) => originals.get(file) !== copies.get(file));
    if (wrong.length > 0) throw new Error(`the copy is not the original: ${wrong.join(', ')}`);
  } catch (err) {
    return fail([err.message, 'nothing was restored']);
  }
  for (const [file, sha256] of originals) say(`${sha256}  ${file}`);

  const problems = [];
  for (const folder of FOLDERS) {
    try {
      restoreFolder(repo, folder, originals);
    } catch (err) {
      problems.push(`restore ${folder}: ${err.message}`);
    }
  }
  try {
    const changed = gitText(repo, 'status', '--porcelain', '--untracked-files=all', '--', FROM).split('\n').filter((line) => line !== '');
    problems.push(...changed.map((line) => `git still shows "${line}"`));
  } catch (err) {
    problems.push(err.message);
  }
  if (problems.length > 0) return fail([`all ${originals.size} copies are proven, but Phase 16's records are not as committed`, ...problems]);
  say(`collect-records: PASS ${FOLDERS.length} folders, ${originals.size} files copied to ${TO}, Phase 16's records are as committed`);
  return 0;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
