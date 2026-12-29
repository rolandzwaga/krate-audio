#!/usr/bin/env node
// =============================================================================
// check-preset-owner.js
// =============================================================================
// Stops a release whose factory presets belong to another plugin.
//
// WHY. Membrum 1.1.5 was published with Innexus' 54 presets and Seraphis 1.1.4 with Ruinae's 168: release.yml had
// downloaded another plugin's preset artifact, and nothing looked inside (2026-12-29). A .vstpreset names its plugin:
// bytes 8 to 39 are the processor's class id. The id a plugin's presets must carry is read from the presets committed
// under plugins/<plugin>/resources/presets, and the number of files must match those too.
//
// Usage:
//   node tools/check-preset-owner.js <plugin> <presets dir>   # exit 1 when a preset is not the plugin's
//   node tools/check-preset-owner.js --self-test
// =============================================================================
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const committedDir = (plugin) => path.join(ROOT, 'plugins', plugin, 'resources', 'presets');

function presetFiles(dir) {
    return fs.readdirSync(dir, { withFileTypes: true }).flatMap((e) => {
        const p = path.join(dir, e.name);
        if (e.isDirectory()) return presetFiles(p);
        return e.name.endsWith('.vstpreset') ? [p] : [];
    });
}

/** The class id in a .vstpreset header, or null when the file is not one. */
function classIdOf(file) {
    const head = Buffer.alloc(40);
    const fd = fs.openSync(file, 'r');
    try { fs.readSync(fd, head, 0, 40, 0); } finally { fs.closeSync(fd); }
    return head.subarray(0, 4).toString('latin1') === 'VST3' ? head.subarray(8, 40).toString('latin1') : null;
}

/** The problems found in `dir` as the presets of `plugin`; empty = they are the plugin's. */
function check(plugin, dir) {
    const committed = presetFiles(committedDir(plugin));
    const own = new Set(committed.map(classIdOf));
    if (committed.length === 0 || own.size !== 1 || own.has(null)) {
        return [`${committedDir(plugin)}: expected presets of one class id, found ${own.size} in ${committed.length} files`];
    }
    const files = presetFiles(dir);
    const problems = files.filter((f) => !own.has(classIdOf(f)))
        .map((f) => `${path.relative(dir, f)}: not a ${plugin} preset (class id ${classIdOf(f)})`);
    if (files.length !== committed.length) {
        problems.push(`${dir}: ${files.length} presets, ${plugin} has ${committed.length}`);
    }
    return problems;
}

function selfTest() {
    const plugins = fs.readdirSync(path.join(ROOT, 'plugins'))
        .filter((p) => fs.existsSync(path.join(ROOT, 'plugins', p, 'version.json')));
    let failed = 0;
    plugins.forEach((p, i) => {
        const other = plugins[(i + 1) % plugins.length];
        const own = check(p, committedDir(p));
        if (own.length) { failed++; console.error(`self-test: ${p}'s own presets are refused: ${own[0]}`); }
        if (!check(p, committedDir(other)).length) { failed++; console.error(`self-test: ${other}'s presets pass as ${p}'s`); }
    });
    console.log(failed ? `check-preset-owner: self-test FAILED (${failed})` : `check-preset-owner: self-test ok (${plugins.length} plugins)`);
    return failed ? 1 : 0;
}

function main() {
    const args = process.argv.slice(2);
    if (args.length === 1 && args[0] === '--self-test') return selfTest();
    if (args.length !== 2) { console.error('usage: node tools/check-preset-owner.js <plugin> <presets dir>'); return 2; }
    const [plugin, dir] = args;
    const problems = check(plugin, dir);
    if (problems.length) {
        problems.slice(0, 10).forEach((p) => console.error(p));
        console.error(`::error::${dir} does not hold ${plugin}'s factory presets (${problems.length} problem(s))`);
        return 1;
    }
    console.log(`check-preset-owner: ${dir} holds ${plugin}'s presets`);
    return 0;
}

process.exitCode = main();
