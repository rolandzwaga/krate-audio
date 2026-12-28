// Lists every JSON path in which two plugin snapshots differ (specs/krate-demo-phase25 tasks.md T022; plan 8.5; FR-052).
//
//   node specs/krate-demo-phase25/evidence/snapshot-diff.mjs <old.json> <new.json>
//
// One line for each path, sorted: a JSON pointer (RFC 6901) and "added", "removed" or "changed". A member or an array item that
// only one file has is one path, whatever it holds. Array items are compared by index. The last line is the count.
// Exit 0: every path lies under /midi or /build, or there is none. Exit 1: a path lies outside them; its line says so.
// Exit 2: wrong arguments or a file that cannot be read as JSON.
import fs from 'node:fs';

const ALLOWED = /^\/(midi|build)(\/|$)/;
const OUTSIDE = 'outside /midi and /build';

const isContainer = (value) => typeof value === 'object' && value !== null;

/** The differing paths below `pointer`, unsorted. */
function differences(before, after, pointer = '') {
  if (!isContainer(before) || !isContainer(after) || Array.isArray(before) !== Array.isArray(after)) {
    return before === after ? [] : [{ pointer, kind: 'changed' }];
  }
  return [...new Set([...Object.keys(before), ...Object.keys(after)])].flatMap((key) => {
    const child = `${pointer}/${key.replaceAll('~', '~0').replaceAll('/', '~1')}`;
    if (!Object.hasOwn(before, key)) return [{ pointer: child, kind: 'added' }];
    if (!Object.hasOwn(after, key)) return [{ pointer: child, kind: 'removed' }];
    return differences(before[key], after[key], child);
  });
}

function readJson(file) {
  try {
    return JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch (e) {
    throw new Error(`cannot read ${file}: ${e.message}`, { cause: e });
  }
}

/** Returns the exit code. */
export function main({ argv = process.argv.slice(2), print = console.log } = {}) {
  if (argv.length !== 2) {
    print('usage: node snapshot-diff.mjs <old.json> <new.json>');
    return 2;
  }
  let documents;
  try {
    documents = argv.map(readJson);
  } catch (e) {
    print(`snapshot-diff: ${e.message}`);
    return 2;
  }
  const paths = differences(...documents).sort((a, b) => (a.pointer < b.pointer ? -1 : 1));
  const outside = paths.filter(({ pointer }) => !ALLOWED.test(pointer));
  for (const entry of paths) {
    print(`${entry.pointer} ${entry.kind}${outside.includes(entry) ? ` (${OUTSIDE})` : ''}`);
  }
  print(`snapshot-diff: ${paths.length} ${paths.length === 1 ? 'path differs' : 'paths differ'}, ${outside.length} ${OUTSIDE}`);
  return outside.length === 0 ? 0 : 1;
}

if (import.meta.main) process.exitCode = main();
