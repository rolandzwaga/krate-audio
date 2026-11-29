#!/usr/bin/env node
// windows-cache-probe.js - measure what a compiler cache does to the Windows CI build, before ci.yml adopts one.
//
// WHY: the Windows build is the longest job of every PR run (37 min on #316, 43 min on #319, 2026-11) and the tests
// wait for it. Linux and macOS use ccache; Windows does not. Ninja + sccache was tried in #35 and reverted in #36
// ("VST3 SDK conflicts", not written down). Known obstacles: MSVC precompiled-header compiles cannot be cached (the
// ccache 4.14 manual supports PCH for GCC/Clang only; sccache marks /Yc and /Fp too hard), so the cached build runs
// without the test PCH that cut test compiles ~25 %; and /Zi (VSTGUI adds it to CMAKE_CXX_FLAGS, the SDK to plugin
// targets in Release) writes a shared PDB that a cache cannot store. Whether caching still wins - for a PR that
// touches widely included dsp/ headers too - is a measurement, and this is it.
//
// MODES (one per job of .github/workflows/windows-cache-probe.yml, on windows-2022 like ci.yml):
//   baseline  today's ci.yml configuration (Visual Studio generator, KRATE_TEST_PCH=ON) building the LAST ref once.
//   ccache    Ninja + ccache, precompiled headers off, /FS so parallel /Zi compiles can share a PDB. The refs are
//             built in order on ONE cache, each into a wiped build/ like a fresh runner: the first fills the cache,
//             each next one is measured on what the ones before left (a repeated ref = the identical-rebuild ceiling).
//
// Each phase prints a `windows-cache-probe` notice annotation (readable through the check-runs API without log
// access) and a row in the job summary; full logs go to <work>/probe-logs.
//
// Usage: node windows-cache-probe.js --mode baseline|ccache --refs "<ref> <ref> ..." --work <dir> [--ccache <exe>]
// Run a COPY outside the checkout: the probe checks out other refs, which replace this file.
'use strict';
const { spawnSync } = require('child_process');
const fs = require('fs');
const path = require('path');

const args = process.argv.slice(2);
const opt = (name, dflt) => { const i = args.indexOf(name); return i >= 0 && args[i + 1] !== undefined ? args[i + 1] : dflt; };
const mode = opt('--mode', '');
const refs = opt('--refs', '').split(/\s+/).filter(Boolean);
const work = path.resolve(opt('--work', process.env.RUNNER_TEMP || '.'));
const ccache = opt('--ccache', 'ccache');
const ROOT = process.cwd();
if (!['baseline', 'ccache'].includes(mode) || refs.length === 0) {
    console.error('usage: node windows-cache-probe.js --mode baseline|ccache --refs "<ref> ..." --work <dir> [--ccache <exe>]');
    process.exit(2);
}
const logDir = path.join(work, 'probe-logs');
fs.mkdirSync(logDir, { recursive: true });

// Every target the ci.yml Windows job builds when every area changed (its Build All Targets step).
const TARGETS = [
    'dsp_core_tests', 'dsp_primitives_tests', 'dsp_processors_tests', 'dsp_systems_tests', 'dsp_effects_tests', 'dsp_ieee_tests',
    'shared_tests', 'Iterum', 'plugin_tests', 'approval_tests', 'validator', 'Disrumpo', 'disrumpo_tests', 'Ruinae', 'ruinae_tests',
    'Innexus', 'innexus_tests', 'Gradus', 'gradus_tests', 'Membrum', 'membrum_tests', 'Seraphis', 'seraphis_tests',
    'Vorago', 'vorago_tests', 'Profundum', 'profundum_tests',
];
const fwd = (p) => p.replace(/\\/g, '/');  // CMake -D values: a backslash would read as an escape
const deps = fwd(path.join(work, '_deps'));  // FetchContent sources survive the build/ wipes, as ci.yml's cache keeps them
const env = mode === 'ccache'
    ? { CCACHE_DIR: path.join(work, 'ccache'), CCACHE_MAXSIZE: '20G', CCACHE_BASEDIR: ROOT }
    : {};
const configureArgs = mode === 'baseline'
    ? ['-S', '.', '-B', 'build', '-G', 'Visual Studio 17 2022', '-A', 'x64', '-DKRATE_TEST_PCH=ON', `-DFETCHCONTENT_BASE_DIR=${deps}`]
    : ['-S', '.', '-B', 'build', '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
        `-DCMAKE_C_COMPILER_LAUNCHER=${fwd(ccache)}`, `-DCMAKE_CXX_COMPILER_LAUNCHER=${fwd(ccache)}`,
        '-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON', '-DCMAKE_C_FLAGS_INIT=/FS', '-DCMAKE_CXX_FLAGS_INIT=/FS',
        `-DFETCHCONTENT_BASE_DIR=${deps}`];
const buildArgs = mode === 'baseline'
    ? ['--build', 'build', '--config', 'Release', '--parallel', '--target', ...TARGETS]
    : ['--build', 'build', '--parallel', '--target', ...TARGETS];

// Runs a command with its output in `log` (or captured when no log is given).
function run(cmd, argv, log) {
    const t0 = Date.now();
    let fd = null;
    if (log) { fd = fs.openSync(log, 'a'); fs.writeSync(fd, `$ ${cmd} ${argv.join(' ')}\n`); }
    const r = spawnSync(cmd, argv, {
        cwd: ROOT, env: { ...process.env, ...env }, encoding: 'utf8', maxBuffer: 256 * 1024 * 1024,
        stdio: fd === null ? ['ignore', 'pipe', 'pipe'] : ['ignore', fd, fd],
    });
    if (fd !== null) fs.closeSync(fd);
    return { rc: r.status === null ? 128 : r.status, out: `${r.stdout || ''}${r.stderr || ''}`, secs: Math.round((Date.now() - t0) / 1000), error: r.error ? r.error.message : '' };
}
function must(r, what) {
    if (r.rc !== 0) { console.log(`::error::${what} failed (exit ${r.rc}) ${r.error} ${r.out.slice(-2000)}`); process.exit(1); }
}

// `ccache --print-stats`: one "key<TAB>value" per line. Keeps the non-zero counters.
function ccacheStats() {
    const stats = {};
    for (const line of run(ccache, ['--print-stats']).out.split(/\r?\n/)) {
        const [k, v] = line.split('\t');
        if (k && /^\d+$/.test(v || '') && Number(v) !== 0 && !/timestamp/.test(k)) stats[k] = Number(v);
    }
    const hits = (stats.direct_cache_hit || 0) + (stats.preprocessed_cache_hit || 0);
    const misses = stats.cache_miss || 0;
    const known = /^(direct_cache_hit|preprocessed_cache_hit|cache_miss|cache_size_kibibyte|files_in_cache|direct_cache_miss|preprocessed_cache_miss|local_storage_\w+|primary_storage_\w+|cleanups_performed)$/;
    const uncacheable = Object.fromEntries(Object.entries(stats).filter(([k]) => !known.test(k)));
    return { hits, misses, hit_rate: hits + misses > 0 ? Math.round((100 * hits) / (hits + misses)) : 0, uncacheable,
        cache_gb: Number(((stats.cache_size_kibibyte || 0) / 1048576).toFixed(2)), all: stats };
}

function diskFreeGb() {
    try { const s = fs.statfsSync(ROOT); return Number(((s.bavail * s.bsize) / 1e9).toFixed(1)); } catch { return null; }
}

const annotate = (s) => s.replace(/%/g, '%25').replace(/\r/g, '%0D').replace(/\n/g, '%0A');
const summary = process.env.GITHUB_STEP_SUMMARY;
if (summary) {
    fs.appendFileSync(summary, `### Windows cache probe: ${mode}\n\n| phase | configure | build | hit rate | uncacheable | cache | disk free | warning check |\n|---|---|---|---|---|---|---|---|\n`);
}

const phases = mode === 'baseline' ? [refs[refs.length - 1]] : refs;
if (mode === 'ccache') must(run(ccache, ['--version']), 'ccache --version');
for (let i = 0; i < phases.length; ++i) {
    const ref = phases[i];
    const label = mode === 'baseline' ? `VS generator + PCH (today's ci.yml), ${ref}`
        : i === 0 ? `cold cache, ${ref}`
            : ref === phases[i - 1] ? `identical rebuild, ${ref}` : `${ref} on the cache ${phases[i - 1]} left`;
    console.log(`::group::${label}`);
    must(run('git', ['checkout', '--force', '--detach', ref]), `git checkout ${ref}`);
    must(run('git', ['submodule', 'update', '--init', '--recursive', '--force']), `submodule update at ${ref}`);
    fs.rmSync(path.join(ROOT, 'build'), { recursive: true, force: true, maxRetries: 5, retryDelay: 2000 });
    if (mode === 'ccache') run(ccache, ['--zero-stats']);
    const cfgLog = path.join(logDir, `${mode}-${i}-${ref}-configure.log`);
    const buildLog = path.join(logDir, `${mode}-${i}-${ref}-build.log`);
    const cfg = run('cmake', configureArgs, cfgLog);
    const build = cfg.rc === 0 ? run('cmake', buildArgs, buildLog) : { rc: -1, secs: 0 };
    const warn = cfg.rc === 0 ? run('node', ['tools/check-build-warnings.js', buildLog]) : { rc: -1, out: '' };
    const result = {
        mode, phase: i, ref, label, configure_s: cfg.secs, build_s: build.secs,
        configure_rc: cfg.rc, build_rc: build.rc, warning_check_rc: warn.rc,
        warning_check: warn.out.trim().split(/\r?\n/).slice(-3).join(' | '),
        // check-build-warnings.js does not recognise MSVC command-line warnings (D9025 "overriding '/Zi' with
        // '/Z7'" is the one a launcher build can add), so they are counted here.
        cl_command_line_warnings: cfg.rc === 0 ? new Set((fs.readFileSync(buildLog, 'utf8').match(/Command line warning D\d+ : [^\r\n]*/g) || [])).size : 0,
        disk_free_gb: diskFreeGb(),
        ccache: mode === 'ccache' ? ccacheStats() : undefined,
    };
    console.log(JSON.stringify(result, null, 2));
    console.log('::endgroup::');
    console.log(`::notice title=windows-cache-probe::${annotate(JSON.stringify(result))}`);
    if (summary) {
        const c = result.ccache;
        fs.appendFileSync(summary, `| ${label} | ${cfg.secs} s | ${build.rc === 0 ? `${build.secs} s` : `FAILED (exit ${build.rc})`} | `
            + `${c ? `${c.hit_rate} % (${c.hits}/${c.hits + c.misses})` : '-'} | ${c ? Object.entries(c.uncacheable).map(([k, v]) => `${k} ${v}`).join(', ') || 'none' : '-'} | `
            + `${c ? `${c.cache_gb} GB` : '-'} | ${result.disk_free_gb} GB | ${warn.rc === 0 ? 'clean' : `exit ${warn.rc}`}`
            + `${result.cl_command_line_warnings ? `, ${result.cl_command_line_warnings} cl D9xxx` : ''} |\n`);
    }
    if (cfg.rc !== 0 || build.rc !== 0) {
        console.log(`::error::${label}: ${cfg.rc !== 0 ? 'configure' : 'build'} failed - see ${cfg.rc !== 0 ? cfgLog : buildLog} in the probe-logs artifact`);
        process.exit(1);
    }
}
