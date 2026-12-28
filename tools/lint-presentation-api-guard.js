#!/usr/bin/env node
//
// lint-presentation-api-guard.js
// =============================================================================
// Fails when KRATE_PRESENTATION_API appears anywhere but controller or editor code (FR-113; user ruling R-OPT,
// 2026-12-15). The Presentation API is an optional, Windows-only build (cmake/KratePresentationApi.cmake); a
// presentation block in code the processor compiles would put it on the audio side, so the option may be named only
// under plugins/<p>/src/controller/ and plugins/<p>/src/ui/ (<p> includes shared). Every other file of the audio
// lint's file set (dsp/include and every plugins/<p>/src) fails, preset/ and update/ included: processors include
// them (specs/krate-demo-phase3/plan.md PD17, 3.14).
//
// The match is the whole token on the raw text, comments included: a file outside controller and editor code has no
// reason to name the option. KRATE_PRESENTATION_WIRE_DIR (Phase 2's test define) is another token. No baseline: the
// tree has no hit.
//
// Usage:
//   node tools/lint-presentation-api-guard.js              # report, exit 1 on hits
//   node tools/lint-presentation-api-guard.js --self-test  # check the rule on in-memory fixtures
//
// Exit codes: 0 = clean, 1 = hits found, 2 = internal error.
// =============================================================================
'use strict';

const { repoFiles, NOT_AUDIO_DIR } = require('./lint-audio-thread-allocations.js');   // PD17: one file set
const TOKEN = /\bKRATE_PRESENTATION_API\b/;
const ALLOWED = /^plugins\/[^/]+\/src\/(?:controller|ui)\//;   // FR-113's places, nothing else

/** [{ file, line, text }] for every hit in files ({ path: text }), paths repo-relative with '/'. */
function findHits(files) {
    const hits = [];
    for (const [file, text] of Object.entries(files)) {
        if (ALLOWED.test(file)) continue;
        text.split(/\r?\n/).forEach((line, i) => {
            if (TOKEN.test(line)) hits.push({ file, line: i + 1, text: line });
        });
    }
    return hits;
}

function selfTest() {
    const cases = [
        ['dsp, hit', 'dsp/include/krate/dsp/core/x.h', '#if KRATE_PRESENTATION_API', 1],
        ['dsp, clean', 'dsp/include/krate/dsp/core/x.h', '#if KRATE_SOMETHING_ELSE', 0],
        ['processor, hit', 'plugins/p/src/processor/processor.cpp', '#ifdef KRATE_PRESENTATION_API', 1],
        ['processor, clean', 'plugins/p/src/processor/processor.cpp', 'void Processor::process() {}', 0],
        ['audio-capable, hit (a comment counts)', 'plugins/p/src/engine/voice.h', '// KRATE_PRESENTATION_API', 1],
        ['audio-capable, clean', 'plugins/p/src/engine/voice.h', 'struct Voice {};', 0],
        ['shared, hit', 'plugins/shared/src/presentation/x.cpp', 'KRATE_PRESENTATION_API', 1],
        ['preset, hit', 'plugins/shared/src/preset/preset_state_transport.h', '#if KRATE_PRESENTATION_API', 1],
        ['preset, clean', 'plugins/shared/src/preset/preset_state_transport.h', '#pragma once', 0],
        ['update, hit', 'plugins/p/src/update/p_update_config.h', '#if KRATE_PRESENTATION_API', 1],
        ['controller allowed', 'plugins/p/src/controller/controller.cpp', '#if KRATE_PRESENTATION_API', 0],
        ['editor allowed', 'plugins/p/src/ui/editor.cpp', '#if KRATE_PRESENTATION_API', 0],
        ['shared editor allowed', 'plugins/shared/src/ui/x.h', '#if KRATE_PRESENTATION_API', 0],
        ['other token', 'plugins/p/src/processor/processor.cpp',
            '#ifdef KRATE_PRESENTATION_WIRE_DIR\nint KRATE_PRESENTATION_APIX = 0;\n#endif', 0],
    ];
    const allowedSamples = ['plugins/p/src/controller/controller.cpp', 'plugins/p/src/ui/editor.cpp',
        'plugins/shared/src/ui/x.h'];
    let failed = 0;
    const fail = (msg) => { failed++; console.error(`self-test FAILED: ${msg}`); };
    for (const [name, file, text, expected] of cases) {
        const hits = findHits({ [file]: text });
        if (hits.length !== expected) {
            fail(`${name}: expected ${expected} hit(s), got ${hits.length}`);
        } else if (expected && (hits[0].file !== file || hits[0].line !== 1 || hits[0].text !== text)) {
            fail(`${name}: hit reported as ${JSON.stringify(hits[0])}`);
        }
    }
    // Superset of the audio lint: nothing the audio lint calls audio-capable is ever allowed.
    const own = require('./lint-audio-thread-allocations.js').NOT_AUDIO_DIR;
    if (!(NOT_AUDIO_DIR instanceof RegExp) || NOT_AUDIO_DIR !== own) {
        fail('superset of the audio lint: NOT_AUDIO_DIR is not the audio lint\'s own exported RegExp');
    } else {
        for (const f of allowedSamples) {
            if (!ALLOWED.test(f)) fail(`superset of the audio lint: allowed sample ${f} does not match ALLOWED`);
            if (!NOT_AUDIO_DIR.test(f)) fail(`superset of the audio lint: allowed ${f} is audio-capable to the audio lint`);
        }
    }
    const total = cases.length + 1;
    if (failed > 0) {
        console.error(`lint-presentation-api-guard --self-test: ${failed} check(s) failed over ${total} cases`);
        return 1;
    }
    console.log(`lint-presentation-api-guard --self-test: OK - ${total} cases`);
    return 0;
}

function main() {
    if (process.argv.includes('--self-test')) return selfTest();
    const files = repoFiles();
    const hits = findHits(files);
    for (const h of hits) console.error(`${h.file}:${h.line}: KRATE_PRESENTATION_API outside controller or editor code (FR-113)`);
    if (hits.length) {
        console.error(`lint-presentation-api-guard: ${hits.length} hit(s). The option may be named only under ` +
            'plugins/<p>/src/controller/ and plugins/<p>/src/ui/.');
        return 1;
    }
    console.log(`lint-presentation-api-guard: OK - ${Object.keys(files).length} files, no KRATE_PRESENTATION_API ` +
        'outside controller or editor code');
    return 0;
}

module.exports = { findHits };

if (require.main === module) {
    try { process.exit(main()); } catch (e) { console.error(`lint-presentation-api-guard: internal error: ${e.stack}`); process.exit(2); }
}
