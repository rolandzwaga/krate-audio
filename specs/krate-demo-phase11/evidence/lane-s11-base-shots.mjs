// lane-s11-base-shots.mjs -- lane S11: the screenshots of the unchanged Profundum editor, the base that lane U11 compares
// the OFF and the ON build with (specs/krate-demo-phase11 tasks.md T003; plan §10 row S11; SC-027). Run by the main loop
// before the first code change of the phase, nothing else running; never by an agent. Builds a test executable only, no
// plugin bundle, so it installs nothing. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase11/evidence/lane-s11-base-shots.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; HEAD and the phase base
//     (records/start.md) readable; SOURCE_PATHS equal to the phase base with nothing untracked in them; the build tree is
//     configured and its cache does not hold KRATE_PRESENTATION_API:BOOL=ON;
//   1. one capped build of profundum_tests in build/windows-x64-release, in the normal environment, never an explicit
//      configure, to records/lane-s11/build.log;
//   2. behind a test profile: node tools/gen-screenshots.js profundum --no-build --out F:/tmp/krate-demo-phase11/base. The
//      folder is emptied first and kept afterwards;
//   3. a SHA-256 per image, compared with plugins/profundum/images/ (reported, never a failure).
// Record: records/lane-s11/result.json (HEAD, phase base, binary hash, images, seed comparison, passed).
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage, a busy machine, a changed source tree or a
// missing input (nothing launched, nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import {
  busyMachine, headCommit, phaseBase, RECORDS_DIR, REPO_ROOT, requireTool, runWithProfile, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase11/evidence/lane-s11-base-shots.mjs';
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TREE = 'build/windows-x64-release';
const BUILD_ARGS = ['--build', TREE, '--config', 'Release', '--target', 'profundum_tests', '--', '-m:2', '/nr:false'];
const BUILD_GUARD_MS = 180 * 60_000; // a hang guard, not a timing bar
const BINARY = `${TREE}/bin/Release/profundum_tests.exe`;
const SOURCE_PATHS = ['plugins', 'dsp', 'cmake', 'CMakeLists.txt'];
const COMMITTED_IMAGES = 'plugins/profundum/images';
const BASE_DIR = 'F:/tmp/krate-demo-phase11/base';
const SHOTS_ARGS = ['tools/gen-screenshots.js', 'profundum', '--no-build', '--out', BASE_DIR];
const OUT = `${RECORDS_DIR}/lane-s11`;

const abs = (p) => path.resolve(REPO_ROOT, p);

/**
 * The verdict on the rendered images. images: [{ file, sha256, committedSha256 }], committedSha256 null when no image of
 * that name is committed. -> { passed, failures, images: [{ file, sha256, equalsCommitted }] }
 */
export function judgeBase(images) {
  const failures = images.length === 0 ? ['no image rendered'] : [];
  for (const { file, sha256 } of images) {
    if (!/^[0-9a-f]{64}$/.test(sha256 ?? '')) failures.push(`${file} has no SHA-256`);
  }
  return {
    passed: failures.length === 0,
    failures,
    images: images.map(({ file, sha256, committedSha256 }) => ({ file, sha256, equalsCommitted: sha256 === committedSha256 })),
  };
}

function gitLines(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) throw new Error(`git ${args[0]} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout.split('\n').filter((l) => l !== '');
}

// The files under SOURCE_PATHS that differ from the phase base in the working tree, and the untracked ones.
function sourceChanges(base) {
  return [
    ...gitLines(['diff', '--name-only', base, '--', ...SOURCE_PATHS]),
    ...gitLines(['ls-files', '--others', '--exclude-standard', '--', ...SOURCE_PATHS]),
  ];
}

function renderedImages() {
  return fs.readdirSync(BASE_DIR).filter((f) => f.endsWith('.png')).sort().map((file) => {
    const committed = abs(`${COMMITTED_IMAGES}/${file}`);
    return {
      file,
      sha256: sha256File(path.join(BASE_DIR, file)),
      committedSha256: fs.existsSync(committed) ? sha256File(committed) : null,
    };
  });
}

function main(argv) {
  if (argv.length !== 0) {
    console.error(`lane-s11: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    head = headCommit();
    base = phaseBase();
    const changed = sourceChanges(base);
    if (changed.length > 0) {
      throw new Error(`${changed.length} file(s) differ from the phase base ${base}, so this is not the unchanged editor: ${changed.slice(0, 10).join(', ')}`);
    }
    if (/^KRATE_PRESENTATION_API:BOOL=ON\s*$/m.test(fs.readFileSync(abs(`${TREE}/CMakeCache.txt`), 'utf8'))) {
      throw new Error(`${TREE} is configured with KRATE_PRESENTATION_API=ON; the base is an OFF render`);
    }
  } catch (err) {
    console.log(`lane-s11: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT,
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    build: null,
    binary: null,
    render: null,
    seedUnchanged: null,
    baseDir: BASE_DIR,
    images: [],
    committedNotRendered: [],
  };
  const failures = [];

  // ---- 1. one capped build, normal environment ----------------------------------------------------------------------
  const log = `${OUT}/build.log`;
  console.log(`build: "${CMAKE}" ${BUILD_ARGS.join(' ')} (log ${log})`);
  const logFd = fs.openSync(abs(log), 'w');
  const build = spawnSync(CMAKE, BUILD_ARGS, {
    cwd: REPO_ROOT, stdio: ['ignore', logFd, logFd], windowsHide: true, timeout: BUILD_GUARD_MS,
  });
  fs.closeSync(logFd);
  record.build = { command: `"${CMAKE}" ${BUILD_ARGS.join(' ')}`, exitCode: build.status, error: build.error?.message ?? null, log };

  if (build.status !== 0) {
    failures.push(`build (exit ${build.status}, see ${log})`);
  } else if (!fs.existsSync(abs(BINARY))) {
    failures.push(`${BINARY} missing after the build`);
  } else {
    record.binary = { path: BINARY, sha256: sha256File(BINARY) };

    // ---- 2. the render, behind a test profile -----------------------------------------------------------------------
    fs.rmSync(BASE_DIR, { recursive: true, force: true });
    fs.mkdirSync(BASE_DIR, { recursive: true });
    const [shotsScript, ...shotsArgs] = SHOTS_ARGS;
    const render = runWithProfile(process.execPath, [abs(shotsScript), ...shotsArgs]);
    record.render = { command: `node ${SHOTS_ARGS.join(' ')}`, exitCode: render.status, error: render.error?.message ?? null };
    record.seedUnchanged = render.seedUnchanged;
    if (render.status !== 0) failures.push(`render (exit ${render.status})`);
    if (!render.seedUnchanged) failures.push('settings: the seeded update_state.json changed (an update check ran)');

    // ---- 3. the images ----------------------------------------------------------------------------------------------
    const verdict = judgeBase(renderedImages());
    failures.push(...verdict.failures);
    record.images = verdict.images;
    record.committedNotRendered = fs.readdirSync(abs(COMMITTED_IMAGES))
      .filter((f) => f.endsWith('.png') && !verdict.images.some((i) => i.file === f));
  }

  // ---- record -------------------------------------------------------------------------------------------------------
  const equal = record.images.filter((i) => i.equalsCommitted).length;
  record.finishedAt = new Date().toISOString();
  record.failures = failures;
  record.passed = failures.length === 0;
  record.lastLine = record.passed
    ? `lane-s11: PASS ${record.images.length} images in ${BASE_DIR}, ${equal} equal to the committed image`
    : `lane-s11: FAIL ${failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
