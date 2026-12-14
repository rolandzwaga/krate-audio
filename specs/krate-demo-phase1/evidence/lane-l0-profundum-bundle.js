// Lane L0: the Profundum bundle build, only if the build tree has no Profundum.vst3 (spec SC-025; plan §3.10, §10
// row L0; tasks.md T045; lanes.md "L0").
// Usage (main loop only, after asking the user): node specs/krate-demo-phase1/evidence/lane-l0-profundum-bundle.js
//        [--dry-run]
// - Bundle present: writes evidence/records/l0-profundum-bundle.md with "not needed", the bundle's size and mtime.
// - Bundle absent: plan §3.10's six steps. The user confirms the run and that Profundum is unloaded from every host;
//   the FR-013 listings and Krate module processes are taken; a process that still has Profundum.vst3 loaded stops the
//   lane before the build (a locked install leaves a broken bundle); the Profundum target is built with -m:2 and its log
//   goes to F:/tmp/krate-demo-probes/l0-build.log; tools/check-build-warnings.js runs on that log; the after listings
//   are taken; the record holds the confirmations, the exit codes and the warning count.
// Building the Profundum target installs into the system VST3 folder and ProgramData (cmake/KratePlugin.cmake), so the
// after listings are expected to differ: the record keeps both listings for the reader.
// --dry-run imports every module the lane uses, checks the paths, prints the plan and exits 0; it spawns nothing.
// CommonJS, Node built-ins only (FR-081).
'use strict';

const fs = require('node:fs');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { pathToFileURL } = require('node:url');

const common = require('./lane-common.js');

const { repoRoot } = common;

const BUNDLE = path.join(repoRoot, 'build', 'windows-x64-release', 'VST3', 'Release', 'Profundum.vst3');
const MODULE = path.join(BUNDLE, 'Contents', 'x86_64-win', 'Profundum.vst3');
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const BUILD_ARGS = ['--build', 'build/windows-x64-release', '--config', 'Release', '--target', 'Profundum', '--',
  '-m:2', '/nr:false'];
const BUILD_COMMAND = `"${CMAKE}" ${BUILD_ARGS.join(' ')}`;
const LOG = 'F:/tmp/krate-demo-probes/l0-build.log';
const WARNING_CHECK = path.join(repoRoot, 'tools', 'check-build-warnings.js');
const LAUNCH_ENV = path.join(repoRoot, 'apps', 'krate-demo', 'probes', 'driver', 'launch-env.mjs');
const RECORD = 'specs/krate-demo-phase1/evidence/records/l0-profundum-bundle.md';
const LISTINGS_RECORD = 'specs/krate-demo-phase1/evidence/records/l0-profundum-bundle-listings.json';

/** Size and mtime of the bundle: every file under it summed, and the module binary itself. null when absent. */
function bundleStats() {
  if (!fs.existsSync(BUNDLE)) return null;
  let totalBytes = 0;
  let fileCount = 0;
  const walk = (dir) => {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, e.name);
      if (e.isDirectory()) walk(full);
      else {
        totalBytes += fs.statSync(full).size;
        fileCount += 1;
      }
    }
  };
  walk(BUNDLE);
  const moduleStat = fs.existsSync(MODULE) ? fs.statSync(MODULE) : null;
  return {
    bundle: BUNDLE,
    bundleMtime: fs.statSync(BUNDLE).mtime.toISOString(),
    totalBytes,
    fileCount,
    module: MODULE,
    moduleBytes: moduleStat ? moduleStat.size : null,
    moduleMtime: moduleStat ? moduleStat.mtime.toISOString() : null,
  };
}

function statsLines(stats) {
  if (!stats) return ['- Bundle: absent'];
  return [
    `- Bundle: \`${stats.bundle}\``,
    `- Bundle size: ${stats.totalBytes} bytes in ${stats.fileCount} files; bundle folder mtime ${stats.bundleMtime}`,
    `- Module: \`${stats.module}\`, ${stats.moduleBytes ?? 'absent'} bytes, mtime ${stats.moduleMtime ?? 'n/a'}`,
  ];
}

/** Runs `cmd args` from the repo root; stdout and stderr go to the console and, when `logPath` is given, to that file. */
function run(cmd, args, { logPath } = {}) {
  return new Promise((resolve, reject) => {
    const log = logPath ? fs.createWriteStream(logPath) : null;
    let output = '';
    const child = spawn(cmd, args, { cwd: repoRoot, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
    const take = (chunk) => {
      output += chunk.toString();
      process.stdout.write(chunk);
      if (log) log.write(chunk);
    };
    child.stdout.on('data', take);
    child.stderr.on('data', take);
    child.on('error', reject);
    child.on('close', (code) => {
      if (log) log.end(() => resolve({ code, output }));
      else resolve({ code, output });
    });
  });
}

/** The distinct-warning count tools/check-build-warnings.js printed: "FAILED, N distinct" -> N, "OK" -> 0, else null. */
function warningCount(output) {
  const failed = /check-build-warnings: FAILED, (\d+) distinct/.exec(output);
  if (failed) return Number(failed[1]);
  return /check-build-warnings: OK/.test(output) ? 0 : null;
}

function printPlan(stats) {
  console.log('Lane L0: Profundum bundle build (SC-025).');
  if (stats) {
    console.log(`- ${BUNDLE} exists: L0 is not needed. The lane writes ${RECORD} with its size and mtime and stops.`);
    return;
  }
  console.log(`- ${BUNDLE} is absent, so the lane:`);
  console.log('  1. asks you to confirm the run, and that Profundum is unloaded from every host;');
  console.log('  2. takes the FR-013 listings and the Krate module processes; a process with Profundum.vst3 loaded stops it;');
  console.log(`  3. runs ${BUILD_COMMAND}`);
  console.log(`     with its log at ${LOG} (this build installs into the system VST3 folder and ProgramData);`);
  console.log(`  4. runs node tools/check-build-warnings.js ${LOG};`);
  console.log('  5. takes the after listings;');
  console.log(`  6. writes ${RECORD} and ${LISTINGS_RECORD}.`);
}

async function dryRun() {
  const stats = bundleStats();
  await import(pathToFileURL(LAUNCH_ENV).href);
  require(WARNING_CHECK);
  const spike = common.spikeExe();
  const checks = [
    { what: 'Profundum bundle', file: BUNDLE, need: false },
    { what: 'host spike (not used by L0)', file: spike, need: false },
    { what: 'CMake', file: CMAKE, need: !stats },
    { what: 'check-build-warnings.js', file: WARNING_CHECK, need: !stats },
  ];
  console.log('Dry run: modules imported (lane-common.js, launch-env.mjs, check-build-warnings.js); no step files.');
  let missing = 0;
  for (const c of checks) {
    const exists = fs.existsSync(c.file);
    if (!exists && c.need) missing += 1;
    console.log(`- ${c.what}: ${exists ? 'present' : 'absent'} (${c.file})${!exists && c.need ? '  <- the lane needs it' : ''}`);
  }
  printPlan(stats);
  console.log('Dry run: nothing spawned, nothing written.');
  return missing ? 1 : 0;
}

async function realRun() {
  const stats = bundleStats();
  printPlan(stats);
  if (stats) {
    common.writeRecord(RECORD, [
      '# L0 — Profundum bundle',
      '',
      `- Written: ${new Date().toISOString()}`,
      '- Outcome: **not needed** (the bundle is present in the build tree; SC-025)',
      ...statsLines(stats),
      '',
    ].join('\n'));
    console.log(`L0 not needed; wrote ${RECORD}.`);
    return 0;
  }

  await common.confirmOrExit('Run lane L0 now (it builds the Profundum target and installs it)?');
  const confirmedRunAt = new Date().toISOString();
  await common.confirmOrExit('Is Profundum unloaded from every host (close it in Plugin Buddy, every DAW and every other host)?');
  const confirmedUnloadedAt = new Date().toISOString();

  const before = await common.listingsBefore();
  const holders = before.processes.filter((p) => p.plugin === 'profundum');
  const header = [
    '# L0 — Profundum bundle',
    '',
    `- Written: ${new Date().toISOString()}`,
    `- User confirmed the run: yes (${confirmedRunAt})`,
    `- User confirmed Profundum is unloaded from every host: yes (${confirmedUnloadedAt})`,
    `- Krate module processes before: ${before.processes.length
      ? before.processes.map((p) => `${p.image} (pid ${p.pid}, ${p.module})`).join(', ') : 'none'}`,
  ];
  if (holders.length) {
    common.writeRecord(LISTINGS_RECORD, { before, after: null });
    common.writeRecord(RECORD, [
      ...header,
      `- Outcome: **stopped before the build**: ${holders.map((p) => `${p.image} (pid ${p.pid})`).join(', ')} still has `
        + 'Profundum.vst3 loaded. Unload it and run the lane again.',
      '',
    ].join('\n'));
    console.log('A process still has Profundum.vst3 loaded; nothing was built. See the record.');
    return 1;
  }

  fs.mkdirSync(path.dirname(LOG), { recursive: true });
  console.log(`Building: ${BUILD_COMMAND}`);
  const build = await run(CMAKE, BUILD_ARGS, { logPath: LOG });
  console.log(`Build exit code: ${build.code}. Checking warnings in ${LOG}.`);
  const check = await run(process.execPath, [WARNING_CHECK, LOG]);
  const warnings = warningCount(check.output);

  const after = await common.listingsAfter(before);
  const built = bundleStats();
  common.writeRecord(LISTINGS_RECORD, { before, after });
  const green = build.code === 0 && check.code === 0 && warnings === 0;
  common.writeRecord(RECORD, [
    ...header,
    `- Build command: \`${BUILD_COMMAND}\``,
    `- Build log: \`${LOG}\``,
    `- Build exit code: ${build.code}`,
    `- \`node tools/check-build-warnings.js ${LOG}\` exit code: ${check.code}`,
    `- Warning count: ${warnings ?? 'not reported (see the check output)'}`,
    `- Krate module processes after: ${after.processes.length
      ? after.processes.map((p) => `${p.image} (pid ${p.pid}, ${p.module})`).join(', ') : 'none'}`,
    `- FR-013 listings: ${after.outcome} (the build installs into the system VST3 folder and ProgramData, so a change `
      + `there is expected); both listings in \`${LISTINGS_RECORD}\``,
    ...statsLines(built),
    `- Outcome: **${green ? 'built, 0 warnings' : 'not green'}** (SC-025)`,
    '',
  ].join('\n'));
  console.log(`Wrote ${RECORD}. ${green ? 'L0 green.' : 'L0 not green: see the record.'}`);
  return green ? 0 : 1;
}

async function main() {
  const { dryRun: isDry } = common.parseLaneArgs(process.argv.slice(2));
  return isDry ? dryRun() : realRun();
}

main().then(
  (code) => { process.exitCode = code; },
  (err) => {
    console.error(`lane-l0-profundum-bundle: ${err.stack || err}`);
    process.exitCode = 2;
  },
);
