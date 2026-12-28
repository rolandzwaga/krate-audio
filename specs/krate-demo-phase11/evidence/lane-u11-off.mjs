// lane-u11-off.mjs -- lane U11: the published build of Profundum is unchanged (specs/krate-demo-phase11 tasks.md T044;
// plan §10 row U11; SC-027). Run by the main loop, nothing else running, AFTER THE USER HAS UNLOADED PROFUNDUM FROM EVERY
// HOST: the OFF build installs the bundle into the system VST3 folder and the factory presets into ProgramData, as every
// build of that target does. Never run by an agent. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase11/evidence/lane-u11-off.mjs --plugin-unloaded
//   --plugin-unloaded is the main loop's statement that the user has unloaded the plugin; without it nothing starts.
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake and FFmpeg answer; pluginval present;
//     KRATE_PRESENTATION_API not ON in the OFF tree and ON in the phase tree; HEAD and the phase base (records/start.md)
//     readable; no uncommitted source change; lane S11's record passed for the phase base, and its base images are on disk
//     with the recorded hashes;
//   1. capped builds in the normal environment: Profundum and profundum_tests in build/windows-x64-release (OFF), then
//      profundum_tests in build/krate-demo-probes (ON); tools/check-build-warnings.js on both logs;
//   2. tools/check-presentation-absent.js on the OFF bundle must exit 0;
//   3. pluginval at strictness 5 on the OFF bundle by its path in the build tree, behind a test profile;
//   4. tools/gen-screenshots.js --no-build --out for the OFF and the ON build, each behind a test profile, into
//      F:/tmp/krate-demo-phase11/{off,on}; never into plugins/profundum/images/;
//   5. both renders compared with lane S11's base, pixel by pixel, tolerance 0.
// Record: records/lane-u11/result.json (HEAD, phase base, binary hashes, every step, a row per image, passed) and the
// logs. The two renders are removed when the lane passed and kept when it failed; the base is always kept.
//
// Exit codes: 0 passed; 1 a check failed (the last line names which); 2 usage, a busy machine, uncommitted sources or a
// missing input (nothing launched, nothing written).

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { countDiff } from '../../../apps/krate-demo/probes/analysis/image-pair.mjs';
import { toolPath } from '../../../apps/krate-demo/probes/analysis/video.mjs';
import {
  abs, bundleCheck, cacheValue, cappedBuild, CMAKE, exitFailures, hashBinaries, PLUGINVAL, pluginvalRun, profiledFailures,
  readCache, requireCommittedSources, runProfiled, warningCheck,
} from './lane-b11-build.mjs';
import {
  busyMachine, headCommit, PHASE_TREE, phaseBase, RECORDS_DIR, requireTool, sha256File, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase11/evidence/lane-u11-off.mjs';
const FLAG = '--plugin-unloaded';
const TREES = { off: 'build/windows-x64-release', on: PHASE_TREE };
const TARGETS = { off: ['Profundum', 'profundum_tests'], on: ['profundum_tests'] };
const BUNDLE = `${TREES.off}/VST3/Release/Profundum.vst3`; // the build tree's, never the installed copy
const BINARIES = {
  profundumOff: `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`,
  profundumTestsOff: `${TREES.off}/bin/Release/profundum_tests.exe`,
  profundumTestsOn: `${TREES.on}/bin/Release/profundum_tests.exe`,
};
const SCRATCH = 'F:/tmp/krate-demo-phase11';
const BASE_DIR = `${SCRATCH}/base`; // lane S11's render
const S11_RECORD = `${RECORDS_DIR}/lane-s11/result.json`;
const OUT = `${RECORDS_DIR}/lane-u11`;
const SIDES = ['off', 'on'];

/** The reason a command line is refused, or null. */
export function usageError(argv) {
  const other = argv.find((a) => a !== FLAG);
  if (other !== undefined) return `unexpected argument "${other}"`;
  if (argv.length === 0) {
    return `${FLAG} missing: this lane installs into the system VST3 folder, so it starts only when the user has unloaded Profundum from every host`;
  }
  return null;
}

// ---- the base of lane S11 ---------------------------------------------------------------------------------------------

/** Lane S11's record when it passed for the phase base and lists images; throws the reason otherwise. */
export function requireBaseRecord(base, readJson = () => JSON.parse(fs.readFileSync(abs(S11_RECORD), 'utf8'))) {
  let record;
  try {
    record = readJson();
  } catch (err) {
    throw new Error(`no record of lane S11 (${S11_RECORD}: ${err.message})`);
  }
  if (record?.passed !== true || record.phaseBase !== base || !(record.images?.length > 0)) {
    throw new Error(`${S11_RECORD} is not a passed record of lane S11 with images for the phase base ${base}`);
  }
  return record;
}

/** What differs between the recorded and the present images, both [{ file, sha256 }]; empty when nothing does. */
export function baseChanges(recorded, onDisk) {
  const now = new Map(onDisk.map((i) => [i.file, i.sha256]));
  const known = new Set(recorded.map((i) => i.file));
  return [
    ...recorded.filter((i) => now.get(i.file) !== i.sha256).map((i) => `${i.file} ${now.has(i.file) ? 'changed' : 'missing'}`),
    ...onDisk.filter((i) => !known.has(i.file)).map((i) => `${i.file} not recorded`),
  ];
}

const pngNames = (dir) => (fs.existsSync(dir) ? fs.readdirSync(dir).filter((f) => f.endsWith('.png')).sort() : []);
const hashedPngs = (dir) => pngNames(dir).map((file) => ({ file, sha256: sha256File(path.join(dir, file)) }));

// ---- the pixel comparison ---------------------------------------------------------------------------------------------

// { w, h, rgba } of a PNG: the size from its IHDR chunk, the pixels from FFmpeg as raw 8-bit RGBA.
function decodePng(file) {
  const header = fs.readFileSync(file).subarray(0, 24);
  if (header.length < 24 || header.toString('latin1', 12, 16) !== 'IHDR') throw new Error(`${file} is not a PNG file`);
  const w = header.readUInt32BE(16);
  const h = header.readUInt32BE(20);
  const args = ['-hide_banner', '-nostdin', '-loglevel', 'error', '-i', file, '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'rgba', 'pipe:1'];
  const r = spawnSync(toolPath('ffmpeg'), args, { windowsHide: true, maxBuffer: w * h * 4 + (1 << 20) });
  if (r.error || r.status !== 0) throw new Error(`ffmpeg cannot decode ${file}: ${r.error?.message ?? r.stderr.toString('utf8').trim()}`);
  if (r.stdout.length !== w * h * 4) throw new Error(`${file}: ${r.stdout.length} bytes decoded, expected ${w} x ${h} x 4`);
  return { w, h, rgba: r.stdout };
}

/** The number of pixels that differ in any channel; throws when a file cannot be decoded or the sizes differ. */
export function diffPixels(fileA, fileB) {
  return countDiff(decodePng(fileA), decodePng(fileB), undefined, 0);
}

/** One row per PNG name of either folder: { file, inBase, inRender, diff, error }, diff null when not compared. */
export function compareFolders(baseDir, renderDir, diff = diffPixels) {
  const base = new Set(pngNames(baseDir));
  const render = new Set(pngNames(renderDir));
  return [...new Set([...base, ...render])].sort().map((file) => {
    const row = { file, inBase: base.has(file), inRender: render.has(file), diff: null, error: null };
    if (row.inBase && row.inRender) {
      try {
        row.diff = diff(path.join(baseDir, file), path.join(renderDir, file));
      } catch (err) {
        row.error = err.message;
      }
    }
    return row;
  });
}

// ---- the verdict ------------------------------------------------------------------------------------------------------

function rowFailure({ file, inBase, inRender, diff, error }) {
  if (!inRender) return `${file} not rendered`;
  if (!inBase) return `${file} not in the base`;
  if (diff === null) return `${file} not compared: ${error ?? 'no result'}`;
  return diff === 0 ? null : `${file}: ${diff} pixel(s) differ from the base`;
}

/** The verdict on the steps of the lane's record; a step that did not run is null. -> { passed, failures } */
export function judgeU11(r) {
  const redBuild = SIDES.find((side) => r.builds[side]?.exitCode !== 0);
  if (redBuild) {
    const text = `${redBuild.toUpperCase()} build of ${TARGETS[redBuild].join(', ')}: exit ${r.builds[redBuild]?.exitCode ?? null}`;
    return { passed: false, failures: [text] };
  }
  const failures = [
    ...r.missingBinaries.map((file) => `${file} missing after the build`),
    ...exitFailures('bundle check (the OFF bundle must not hold the interface)', r.bundleCheck),
    ...profiledFailures('pluginval', r.pluginval),
  ];
  if (r.baseChanges?.length !== 0) {
    failures.push(`the base of lane S11 changed: ${(r.baseChanges ?? ['not checked']).join(', ')}`);
  }
  for (const side of SIDES) {
    const name = side.toUpperCase();
    const rows = r.comparisons[side] ?? [];
    failures.push(
      ...exitFailures(`${name} build, compiler warning check`, r.warnings[side]),
      ...profiledFailures(`${name} render`, r.renders[side]),
      ...rows.map(rowFailure).filter((f) => f !== null).map((f) => `${name} render, ${f}`),
    );
    if (r.renders[side] && rows.length === 0) failures.push(`${name} render: no image compared`);
  }
  return { passed: failures.length === 0, failures };
}

// ---- the lane ---------------------------------------------------------------------------------------------------------

function renderShots(side) {
  const dir = `${SCRATCH}/${side}`;
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  const args = ['tools/gen-screenshots.js', 'profundum', '--no-build', '--build-dir', TREES[side], '--out', dir];
  return runProfiled(process.execPath, args, `${OUT}/render-${side}.log`);
}

function main(argv) {
  const usage = usageError(argv);
  if (usage) {
    console.error(`lane-u11: ${usage}\nusage: node ${SCRIPT} ${FLAG}`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let head;
  let base;
  let s11;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    requireTool('cmake', [CMAKE, '--version'], 'cmake version');
    requireTool('ffmpeg', [toolPath('ffmpeg'), '-version'], 'ffmpeg version');
    if (!fs.existsSync(abs(PLUGINVAL))) throw new Error(`${PLUGINVAL} missing`);
    if (cacheValue(readCache(TREES.off), 'KRATE_PRESENTATION_API') === 'ON') {
      throw new Error(`${TREES.off} is configured with KRATE_PRESENTATION_API=ON: its bundle would be installed with the interface`);
    }
    if (cacheValue(readCache(TREES.on), 'KRATE_PRESENTATION_API') !== 'ON') {
      throw new Error(`${TREES.on} is not configured with KRATE_PRESENTATION_API=ON`);
    }
    head = headCommit();
    base = phaseBase();
    requireCommittedSources();
    s11 = requireBaseRecord(base);
    const changes = baseChanges(s11.images, hashedPngs(BASE_DIR));
    if (changes.length > 0) throw new Error(`${BASE_DIR} is not lane S11's render: ${changes.join(', ')}`);
  } catch (err) {
    console.log(`lane-u11: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), head, phaseBase: base, baseDir: BASE_DIR,
    builds: { off: null, on: null }, warnings: { off: null, on: null }, binaries: {}, missingBinaries: [],
    bundleCheck: null, pluginval: null, renders: { off: null, on: null }, baseChanges: null,
    comparisons: { off: null, on: null },
  };

  // ---- 1. the capped builds, normal environment ---------------------------------------------------------------------
  for (const side of SIDES) {
    record.builds[side] = cappedBuild(TREES[side], TARGETS[side], `${OUT}/build-${side}.log`);
    if (record.builds[side].exitCode !== 0) break;
    record.warnings[side] = warningCheck(record.builds[side].log, `${OUT}/warnings-${side}.log`);
  }

  if (SIDES.every((side) => record.builds[side]?.exitCode === 0)) {
    const { binaries, missing } = hashBinaries(BINARIES);
    record.binaries = binaries;
    record.missingBinaries = missing;

    // ---- 2. and 3. the OFF bundle ------------------------------------------------------------------------------------
    record.bundleCheck = bundleCheck(BUNDLE, `${OUT}/bundle-check.log`);
    record.pluginval = pluginvalRun(BUNDLE, `${OUT}/pluginval.log`);

    // ---- 4. and 5. the renders and the comparison --------------------------------------------------------------------
    for (const side of SIDES) record.renders[side] = renderShots(side);
    record.baseChanges = baseChanges(s11.images, hashedPngs(BASE_DIR));
    for (const side of SIDES) record.comparisons[side] = compareFolders(BASE_DIR, `${SCRATCH}/${side}`);
  }

  // ---- record -------------------------------------------------------------------------------------------------------
  Object.assign(record, judgeU11(record), { finishedAt: new Date().toISOString() });
  record.lastLine = record.passed
    ? `lane-u11: PASS bundle check exit 0, pluginval exit 0, ${s11.images.length} images OFF and ON equal to the base`
    : `lane-u11: FAIL ${record.failures.join('; ')}`;
  writeJson(`${OUT}/result.json`, record);
  if (record.passed) for (const side of SIDES) fs.rmSync(`${SCRATCH}/${side}`, { recursive: true, force: true });
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return record.passed ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
