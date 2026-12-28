// Krate Demo Phase 27: nothing else moved (specs/krate-demo-phase27 tasks.md T092; FR-032, FR-060, SC-008).
// Run: node specs/krate-demo-phase27/evidence/nothing-moved.mjs
//
// Compares the paths of FR-060 and the approval references with the phase base of records/start.md: the working tree, the
// index (so every commit too) and the untracked files that .gitignore does not name. Three changes are allowed, checked line
// by line:
//   - in preset_manager.cpp one added comment line `// editor-window-ok: <reason>` and nothing else;
//   - in plugins/<plugin>/version.json the one line of the version (user, 2026-12-28; check-phase27.mjs holds the CHANGELOG);
//   - in plugins/shared/src/presentation/ lines that differ only in names that moved-names.md lists.
// Exit 0: nothing moved; 1: something did; 2: nothing could be compared.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';

import { abs, phaseBase, PLUGINS, REPO_ROOT } from './lane-common.mjs';

/** The paths of FR-060 below plugins/<plugin>/. */
export const PLUGIN_PATHS = ['resources', 'src/processor', 'src/engine', 'src/dsp', 'src/voice_pool', 'src/parameters',
  'src/state', 'src/state_codec.h', 'src/preset', 'src/plugin_ids.h', 'version.json', 'images'];
/** The shared paths of FR-060. */
export const SHARED_PATHS = ['dsp', 'plugins/shared/src/processor', 'plugins/shared/src/parameters', 'plugins/shared/src/midi',
  'plugins/shared/src/preset', 'plugins/shared/src/presentation'];
export const APPROVED = 'plugins/iterum/tests/approval/approved';
export const PRESET_MANAGER = 'plugins/shared/src/preset/preset_manager.cpp';
const PRESENTATION = 'plugins/shared/src/presentation/';

// The paths of PLUGIN_PATHS that a plugin does not have at the phase base. They are compared like the others, so one that
// this phase makes is red.
const ABSENT_IN = {
  iterum: ['src/engine', 'src/dsp', 'src/voice_pool', 'src/state', 'src/state_codec.h'],
  disrumpo: ['src/engine', 'src/voice_pool', 'src/parameters'],
  ruinae: ['src/dsp', 'src/voice_pool', 'src/state', 'src/state_codec.h'],
  innexus: ['src/engine', 'src/voice_pool', 'src/state_codec.h'],
  gradus: ['src/engine', 'src/voice_pool', 'src/state', 'src/state_codec.h'],
  membrum: ['src/engine', 'src/parameters', 'src/state_codec.h'],
  seraphis: ['src/dsp', 'src/voice_pool', 'src/state', 'src/state_codec.h'],
  vorago: ['src/dsp', 'src/voice_pool', 'src/state', 'src/state_codec.h'],
  profundum: ['src/dsp', 'src/voice_pool', 'src/state', 'src/state_codec.h'],
};
export const ABSENT = Object.entries(ABSENT_IN).flatMap(([folder, paths]) => paths.map((p) => `plugins/${folder}/${p}`));

export const protectedPaths = () => [
  ...PLUGINS.flatMap(({ folder }) => PLUGIN_PATHS.map((p) => `plugins/${folder}/${p}`)), ...SHARED_PATHS, APPROVED];

// Without the GIT_* variables of a hook, which would name another repository or index than `repo`.
const GIT_ENV = Object.fromEntries(Object.entries(process.env).filter(([name]) => !name.startsWith('GIT_')));

function git(repo, args) {
  const r = spawnSync('git', args, { cwd: repo, env: GIT_ENV, encoding: 'utf8', windowsHide: true, maxBuffer: 256 << 20 });
  if (r.error || r.status !== 0) throw new Error(`git ${args[0]} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout;
}
const nulList = (text) => text.split('\0').filter((entry) => entry !== '');

/**
 * The renames of a moved-names.md text as [old, new]: of each row whose first and last cell are one C++ name, the last part
 * (`A::b()` -> b). A row with prose in one of them allows nothing.
 */
export function movedNames(text) {
  const nameOf = (cell) => /^`?(?:\w+::)*(\w+)(?:\(\))?`?$/.exec(cell.trim())?.[1];
  return text.split(/\r?\n/).filter((line) => line.startsWith('|')).flatMap((line) => {
    const cells = line.split('|').slice(1, -1);
    const pair = [nameOf(cells[0]), nameOf(cells.at(-1))];
    return cells.length === 4 && pair.every(Boolean) && !/^-+$/.test(cells[0].trim()) ? [pair] : [];
  });
}

// The hunks of a patch without context lines: [{ removed: [line], added: [line] }].
function hunksOf(patch) {
  const hunks = [];
  let last;
  for (const line of patch.split('\n')) {
    if (line.startsWith('@@')) hunks.push({ removed: [], added: [] });
    else if (hunks.length > 0 && /^[-+]/.test(line)) {
      last = line[0] === '-' ? hunks.at(-1).removed : hunks.at(-1).added;
      last.push(line.slice(1));
    } else if (hunks.length > 0 && line.startsWith('\\')) last[last.length - 1] += '\n'; // "\ No newline at end of file"
  }
  return hunks;
}

// A backslash at the end would make the next line part of the comment.
const isMarker = (line) => /^\s*\/\/ editor-window-ok: \S/.test(line) && !/\\\s*$/.test(line);

function isOneMarker(hunks) {
  return hunks.length === 1 && hunks[0].removed.length === 0 && hunks[0].added.length === 1 && isMarker(hunks[0].added[0]);
}

const VERSION_LINE = /^\s*"version": "\d+\.\d+\.\d+",?$/;
const isVersionOnly = (hunks) => hunks.length === 1 && [hunks[0].removed, hunks[0].added]
  .every((lines) => lines.length === 1 && VERSION_LINE.test(lines[0]));

function isRenameOnly(hunks, renames) {
  const words = (line) => line.split(/(\w+)/);
  const sameButNames = (before, after) => {
    const [a, b] = [words(before), words(after)];
    return before !== after && a.length === b.length
      && a.every((word, i) => word === b[i] || renames.some(([from, to]) => word === from && b[i] === to));
  };
  return hunks.length > 0 && hunks.every(({ removed, added }) =>
    removed.length === added.length && removed.every((line, i) => sameButNames(line, added[i])));
}

/**
 * What moved in `repo` since the commit `base`, one line each; empty when nothing did. `moved` is the text of
 * moved-names.md, `absent` the list of the paths that the base does not have.
 */
export function nothingMoved({ repo, base, moved, absent = ABSENT }) {
  const paths = protectedPaths();
  const failures = new Set();

  const baseFiles = nulList(git(repo, ['ls-tree', '-r', '-z', '--name-only', base, '--', ...paths]));
  for (const p of paths) {
    const exists = baseFiles.some((file) => file === p || file.startsWith(`${p}/`));
    if (!exists && !absent.includes(p)) failures.add(`${p}: not in the phase base, and not on the list of the missing paths`);
    if (exists && absent.includes(p)) failures.add(`${p}: on the list of the missing paths, but the phase base has it`);
  }

  const renames = movedNames(moved);
  for (const source of [[], ['--cached']]) {
    const diff = (options, files) => git(repo, ['diff', ...source, '--no-ext-diff', '--no-textconv', '--no-color',
      '--no-renames', ...options, base, '--', ...files]);
    const entries = nulList(diff(['--name-status', '-z'], paths));
    for (let i = 0; i < entries.length; i += 2) {
      const [status, file] = [entries[i], entries[i + 1]];
      const hunks = () => hunksOf(diff(['--unified=0', '--inter-hunk-context=0'], [file]));
      if (status === 'M' && file === PRESET_MANAGER) {
        if (!isOneMarker(hunks())) failures.add(`${file}: more or other than one added "// editor-window-ok: <reason>" line`);
      } else if (status === 'M' && /^plugins\/\w+\/version\.json$/.test(file)) {
        if (!isVersionOnly(hunks())) failures.add(`${file}: a change that is more than the version`);
      } else if (status === 'M' && file.startsWith(PRESENTATION)) {
        if (!isRenameOnly(hunks(), renames)) failures.add(`${file}: a change that is no rename listed in moved-names.md`);
      } else {
        failures.add(`${file}: changed since the phase base (${status})`);
      }
    }
  }
  for (const file of nulList(git(repo, ['ls-files', '-z', '--others', '--exclude-standard', '--', ...paths]))) {
    failures.add(`${file}: new and untracked`);
  }
  return [...failures];
}

/** The command line; returns the exit code. The tests pass their own repository, base and moved names. */
export function main(argv, { repo = REPO_ROOT, base, moved } = {}) {
  if (argv.length > 0) {
    console.error('usage: node specs/krate-demo-phase27/evidence/nothing-moved.mjs');
    return 2;
  }
  let from;
  let failures;
  try {
    from = base ?? phaseBase();
    const names = moved ?? fs.readFileSync(abs('specs/krate-demo-phase27/evidence/moved-names.md'), 'utf8');
    failures = nothingMoved({ repo, base: from, moved: names });
  } catch (error) {
    console.error(`nothing-moved: nothing compared: ${error.message}`);
    return 2;
  }
  for (const p of ABSENT) console.log(`not in the phase base: ${p}`);
  for (const failure of failures) console.log(`moved: ${failure}`);
  console.log(failures.length === 0
    ? `NOTHING MOVED PASS: ${protectedPaths().length - ABSENT.length} paths as at ${from} but for the allowed lines, ${ABSENT.length} still absent`
    : `NOTHING MOVED FAIL: ${failures.length} finding(s) against ${from}`);
  return failures.length === 0 ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
