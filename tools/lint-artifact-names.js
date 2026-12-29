#!/usr/bin/env node
// =============================================================================
// lint-artifact-names.js
// =============================================================================
// An artifact name in a workflow that is called once per plugin must carry the plugin.
//
// WHY. release-all.yml calls release.yml (and through it ci.yml) once per plugin inside ONE workflow run, and artifact
// names are looked up per run. With one name for all plugins, a download can return another plugin's file. On
// 2026-12-29 five of nine releases failed at "Sign assets" because the wrong installer had been downloaded, and worse,
// Membrum 1.1.5 was published with Innexus' factory presets and Seraphis 1.1.4 (2026-12-20) with Ruinae's.
//
// Scanned: every .github/workflows/*.yml that has a `workflow_call` trigger with a `plugin` input. In those, the
// `name:` or `pattern:` of every upload-artifact / download-artifact step must hold an expression that names the plugin
// (`inputs.plugin`, `outputs.plugin`, `outputs.plugin_name`) or a plugin's own name (`Iterum-macOS`). A step without
// either is a hit too: it would upload as "artifact" or download everything in the run.
//
// Usage:
//   node tools/lint-artifact-names.js            # scan the workflows; exit 1 on a hit
//   node tools/lint-artifact-names.js --self-test
// =============================================================================
'use strict';
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const WORKFLOWS = path.join(ROOT, '.github', 'workflows');
const PLUGIN_EXPR = /\$\{\{[^}]*\b(?:inputs\.plugin|outputs\.plugin|outputs\.plugin_name)\b[^}]*\}\}/;

const indentOf = (line) => line.length - line.trimStart().length;

function pluginNames() {
    return fs.readdirSync(path.join(ROOT, 'plugins'))
        .map((p) => path.join(ROOT, 'plugins', p, 'version.json'))
        .filter((f) => fs.existsSync(f))
        .map((f) => JSON.parse(fs.readFileSync(f, 'utf8')).name);
}

/** True when the workflow is reusable and takes a `plugin` input. */
function calledPerPlugin(text) {
    const lines = text.split(/\r?\n/);
    const at = lines.findIndex((l) => /^ {2}workflow_call:/.test(l));
    if (at < 0) return false;
    for (let i = at + 1; i < lines.length; i++) {
        if (lines[i].trim() === '' || lines[i].trimStart().startsWith('#')) continue;
        if (indentOf(lines[i]) <= 2) return false;
        if (/^ {6}plugin:/.test(lines[i])) return true;
    }
    return false;
}

function scanText(text, names) {
    if (!calledPerPlugin(text)) return [];
    const lines = text.split(/\r?\n/);
    const hits = [];
    lines.forEach((line, i) => {
        if (!/^\s*(?:- )?uses:\s*actions\/(?:upload|download)-artifact@/.test(line)) return;
        const step = line.trimStart().startsWith('- ') ? indentOf(line) + 2 : indentOf(line);
        let found = null;
        for (let j = i + 1; j < lines.length; j++) {
            if (lines[j].trim() === '') continue;
            if (indentOf(lines[j]) < step) break;
            const m = /^\s*(?:name|pattern):\s*(.+?)\s*$/.exec(lines[j]);
            if (m && indentOf(lines[j]) > step) { found = { value: m[1], line: j + 1 }; break; }
        }
        if (!found) { hits.push({ line: i + 1, value: '(no name)' }); return; }
        const value = found.value.replace(/\s+#.*$/, '');
        if (PLUGIN_EXPR.test(value) || names.some((n) => value.startsWith(`${n}-`))) return;
        hits.push({ line: found.line, value });
    });
    return hits;
}

function selfTest() {
    const wf = (name, trigger = 'workflow_call') => [
        'on:', `  ${trigger}:`, '    inputs:', '      plugin:', '        type: string', 'jobs:', '  a:', '    steps:',
        '      - name: Up', '        uses: actions/upload-artifact@abc # v7', '        with:',
        ...(name === null ? [] : [`          name: ${name}`]), '          path: x', '      - name: Next', '        run: y',
    ].join('\n');
    const bad = [wf('factory-presets'), wf('test-log-linux-${{ matrix.shard }}'), wf(null)];
    const good = [
        wf('factory-presets-${{ inputs.plugin }}'),
        wf("test-bin-linux-${{ inputs.plugin || 'all' }}"),
        wf('${{ needs.version.outputs.plugin_name }}-macOS'),
        wf('Iterum-macOS'),
        wf('factory-presets', 'push'),
    ];
    let failed = 0;
    bad.forEach((t, i) => { if (scanText(t, ['Iterum']).length !== 1) { failed++; console.error(`self-test: bad[${i}] not flagged`); } });
    good.forEach((t, i) => { if (scanText(t, ['Iterum']).length !== 0) { failed++; console.error(`self-test: good[${i}] flagged`); } });
    // The two workflows this lint exists for must stay in its scope.
    for (const f of ['ci.yml', 'release.yml']) {
        if (!calledPerPlugin(fs.readFileSync(path.join(WORKFLOWS, f), 'utf8'))) { failed++; console.error(`self-test: ${f} is not scanned`); }
    }
    console.log(failed ? `lint-artifact-names: self-test FAILED (${failed})` : 'lint-artifact-names: self-test ok');
    return failed ? 1 : 0;
}

function main() {
    if (process.argv.includes('--self-test')) return selfTest();
    const names = pluginNames();
    let count = 0;
    for (const f of fs.readdirSync(WORKFLOWS).filter((n) => /\.ya?ml$/.test(n))) {
        for (const h of scanText(fs.readFileSync(path.join(WORKFLOWS, f), 'utf8'), names)) {
            count++;
            console.error(`.github/workflows/${f}:${h.line}: artifact name "${h.value}" does not carry the plugin; "Release all" `
                + 'calls this workflow once per plugin in one run (add ${{ inputs.plugin }})');
        }
    }
    console.log(count ? `lint-artifact-names: ${count} hit(s)` : 'lint-artifact-names: clean');
    return count ? 1 : 0;
}

process.exitCode = main();
