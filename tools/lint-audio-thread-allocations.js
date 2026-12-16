#!/usr/bin/env node
//
// lint-audio-thread-allocations.js
// =============================================================================
// The audio thread must not allocate, lock, throw or do I/O (root CLAUDE.md, "Real-Time Audio Thread Safety"). This
// lint finds those constructs, by name, in the code the host's audio entry points can reach. It is option 2 of the
// audio-thread allocation guard (user ruling 2026-12-01); option 1 is a runtime probe in the tests.
//
// Audio path: every function reachable by name-based calls from process, processParameterChanges and processEvents,
// across plugins/<p>/src (minus the controller, ui, preset and update trees, which never run on the audio thread),
// plugins/shared/src (same) and dsp/include. Name-based means every function of a called name counts, overloads and
// other classes included: when unsure, a function counts as audio path. Never audio path, whatever calls them:
// setupProcessing, setActive, prepare*, initialize, terminate, setState, getState, notify, connect, disconnect,
// setBusArrangements (the processor's off-audio-thread entry points; containers they size are not audio work).
// Lines are attributed to functions by tools/affected-tests.js' cxxScopes (comments and string contents removed).
//
// Flagged inside an audio-path function (FLAGS below): a new-expression (not placement new), make_unique /
// make_shared, a std:: container / string / function constructed, container growth (push_back, emplace_back,
// insert, resize, reserve, append, assign, ...), string concatenation, std::to_string, throw, a mutex lock, file or
// stream I/O, and thread creation. ALLOW below is a small typed table of receivers known not to allocate.
//
// A line that is fine carries "rt-alloc-ok: <reason>" on itself or on the line above.
//
// Ratchet: tools/lint-audio-thread-allocations-baseline.json lists today's hits as
// "<file> | <function> | <kind> | <code>" entries. An unlisted hit fails; a listed entry that no longer hits is stale
// and fails too (delete it), so the baseline only shrinks.
//
// Usage:
//   node tools/lint-audio-thread-allocations.js                  # lint against the baseline
//   node tools/lint-audio-thread-allocations.js --report         # every hit, grouped by area and kind (no baseline)
//   node tools/lint-audio-thread-allocations.js --print-baseline # today's hits as a baseline (review it)
//   node tools/lint-audio-thread-allocations.js --why <function> # the call chain that puts it on the audio path
//   node tools/lint-audio-thread-allocations.js --self-test      # check every rule on generated fixtures
// Exit codes: 0 = clean, 1 = unlisted hits or stale baseline entries, 2 = internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const path = require('path');
const { cxxScopes } = require('./affected-tests.js');

const ROOT = path.resolve(__dirname, '..');
const BASELINE = path.join(__dirname, 'lint-audio-thread-allocations-baseline.json');
const SRC = /\.(?:h|hpp|cpp|cc|inl)$/i;
const NOT_AUDIO_DIR = /^plugins\/[^/]+\/src\/(?:controller|ui|preset|update)\//;

const AUDIO_ROOTS = ['process', 'processParameterChanges', 'processEvents'];
const NOT_AUDIO = /^(?:setupProcessing|setActive|prepare|initialize|terminate|setState|getState|notify|connect|disconnect|setBusArrangements)$/;
const KEYWORDS = /^(?:if|for|while|switch|catch|return|sizeof|alignof|decltype|static_assert|new|delete|throw|noexcept|alignas|defined|static_cast|reinterpret_cast|const_cast|dynamic_cast)$/;
// A call to one of these from audio-path code is flagged as a "setup call" when a definition it reaches allocates,
// directly or through what it calls (prepare's body is not audio path, so its allocation would otherwise hide:
// Innexus setLatencyMode -> longStft_.prepare). A prepare that only sets coefficients is not flagged.
const SETUP_CALL = /^(?:prepare|setupProcessing|allocate|setMaxBlockSize|setSampleRate)$/;

const FLAGS = [
    ['new', /\bnew\b(?!\s*\()/],
    ['make_unique/make_shared', /\bmake_(?:unique|shared)\s*</],
    ['std container constructed', /\bstd::(?:vector|basic_string|string|wstring|map|multimap|unordered_map|unordered_set|set|multiset|deque|list|function)\b(?:\s*<[^;]*>)?\s*(?:[A-Za-z_]\w*\s*)?[({=;]/],
    ['std::to_string', /\bstd::to_string\s*\(/],
    ['container growth', /(?:\.|->)\s*(?:push_back|emplace_back|push_front|emplace_front|insert|emplace|resize|reserve|append|assign)\s*\(/],
    ['string concatenation', /""\s*\+|\+\s*""|\+=\s*""/],
    ['throw', /\bthrow\b/],
    ['lock', /\b(?:lock_guard|unique_lock|scoped_lock|shared_lock)\b|(?:\.|->)\s*lock\s*\(\s*\)/],
    ['I/O', /\b(?:fopen|fprintf|printf|puts|fputs|fwrite|fread|cout|cerr|clog|ofstream|ifstream|fstream)\b/],
    ['thread', /\bstd::(?:async|thread|jthread)\b/],
    // The malloc family: invisible to an operator-new probe, so this lint is its only guard. Not a member call.
    ['malloc family', /(?<![.>\w])(?:malloc|calloc|realloc|free|aligned_alloc|_aligned_malloc|_aligned_free|posix_memalign|pffft_aligned_malloc|pffft_aligned_free)\s*\(|\bAllocateAligned\b/],
    // An IMessage built or sent on the audio thread (the host allocates it).
    ['IMessage', /\b(?:allocateMessage|sendMessage)\s*\(/],
];

// Receivers known not to allocate for a flagged call, by declared type: [kind, type pattern, why].
const ALLOW = [
    ['container growth', /^std::array\b/, 'std::array has no growth calls; a match is a different member'],
];

const MARKER = /rt-alloc-ok:\s*\S/;

// ---- scanning -----------------------------------------------------------------------------------------------------

function walk(dir, out) {
    let entries;
    try { entries = fs.readdirSync(path.join(ROOT, dir), { withFileTypes: true }); } catch { return out; }
    for (const e of entries) {
        const rel = `${dir}/${e.name}`;
        if (e.isDirectory()) walk(rel, out);
        else if (SRC.test(e.name)) out.push(rel);
    }
    return out;
}

/// The repository's files: { path: text } for dsp/include, plugins/shared/src and every plugins/<p>/src.
function repoFiles() {
    const files = {};
    const add = (f) => { files[f] = fs.readFileSync(path.join(ROOT, f), 'utf8'); };
    walk('dsp/include', []).forEach(add);
    for (const p of fs.readdirSync(path.join(ROOT, 'plugins'))) walk(`plugins/${p}/src`, []).forEach(add);
    return files;
}

const areaOf = (f) => (f.startsWith('dsp/') ? 'dsp' : f.split('/')[1]);

/// Every hit in `files`: [{ file, line, fn, kind, code, area }] (line 1-based), unmarked and not allowed.
function scan(allFiles) {
    const files = Object.fromEntries(Object.entries(allFiles).filter(([f]) => !NOT_AUDIO_DIR.test(f)));
    // Per file: its lines with their function; per function name: the lines it owns (all definitions).
    const parsed = {};
    for (const [f, text] of Object.entries(files)) parsed[f] = { raw: text.split(/\r?\n/), ...cxxScopes(text) };
    // Every definition, by function name and then class ('' for a free function): the lines it owns.
    const bodies = new Map();
    for (const [f, p] of Object.entries(parsed)) {
        p.lines.forEach((l, i) => {
            if (!l.fn) return;
            if (!bodies.has(l.fn)) bodies.set(l.fn, new Map());
            const byClass = bodies.get(l.fn);
            const cls = l.cls || '';
            if (!byClass.has(cls)) byClass.set(cls, []);
            byClass.get(cls).push({ f, i });
        });
    }
    // The declared type of a receiver: its declaration in the file, else the first in any scanned file. One pass over
    // every file builds the index ("Type name" followed by ; { = [ ( or the line end).
    const declsIn = new Map();
    const declsAll = new Map();
    for (const f of Object.keys(files)) {
        const local = new Map();
        const text = parsed[f].lines.map((l) => l.code).join('\n');  // comments and string contents removed
        for (const m of text.matchAll(/((?:[A-Za-z_][\w:]*)(?:\s*<[^;{}()\n]*>)?)\s*[*&]*\s+([A-Za-z_]\w*)\s*(?=[;{=[(]|$)/gm)) {
            if (!local.has(m[2])) local.set(m[2], m[1]);
            if (!declsAll.has(m[2])) declsAll.set(m[2], m[1]);
        }
        declsIn.set(f, local);
    }
    const declaredType = (f, receiver) => declsIn.get(f).get(receiver)
        ?? declsIn.get(f.replace(/\.(?:cpp|cc)$/i, '.h'))?.get(receiver)  // a .cpp's own header (its class members)
        ?? declsAll.get(receiver) ?? null;
    // A declared type's class: the element type of a smart pointer / optional / array / vector, without namespaces.
    const classOfType = (t) => {
        if (!t) return null;
        let s = t.replace(/\b(?:const|volatile|mutable|static|inline|constexpr)\b/g, '').trim();
        const wrap = s.match(/^(?:std::)?(?:unique_ptr|shared_ptr|optional|array|vector|reference_wrapper)\s*<\s*([\w:]+)/);
        if (wrap) s = wrap[1];
        const m = s.replace(/<.*$/, '').match(/([A-Za-z_]\w*)\s*$/);
        return m ? m[1] : null;
    };
    // The calls on one line: [name, class | null]. Type::name( and obj.name( / obj->name( resolve to a class; anything
    // else (an unqualified call, an unresolvable receiver) is null: every definition of the name (unsure = audio path).
    const callMemo = new Map();
    const calls = (f, l) => {
        if (callMemo.has(l)) return callMemo.get(l);
        const out = [];
        callMemo.set(l, out);
        for (const m of l.code.matchAll(/\b([A-Za-z_]\w*)\s*(?:<[^;()]*>)?\s*\(/g)) {
            if (KEYWORDS.test(m[1])) continue;
            const before = l.code.slice(0, m.index);
            let cls = null;
            let q;
            if ((q = before.match(/([A-Za-z_]\w*)\s*(?:<[^<>]*>)?\s*::\s*$/))) cls = q[1];
            else if ((q = before.match(/([A-Za-z_]\w*)\s*(?:\[[^\]]*\]|\(\s*\))?\s*(?:\.|->)\s*$/))) {
                // obj. / obj[i]. / getter(). : the declared (or returned) type names the class
                cls = q[1] === 'this' ? l.cls : classOfType(declaredType(f, q[1]));
            } else if (l.cls && bodies.get(m[1])?.has(l.cls)) {
                cls = l.cls;  // an unqualified call in a member finds its own class's method first (and its own signature)
            }
            out.push([m[1], cls]);
        }
        return out;
    };
    // The definitions a call reaches: the named class's, when it has one; else every definition of the name.
    const targets = (name, cls) => {
        const byClass = bodies.get(name);
        if (!byClass) return [];
        return cls && byClass.has(cls) ? [cls] : [...byClass.keys()];
    };
    // The audio path of one area (the plugin's own files plus dsp/ and plugins/shared): a Set of "name|class".
    // `why` records, per reached key, the call site that first reached it (for --why).
    const reachable = (inArea, why) => {
        const seen = new Set();
        const queue = AUDIO_ROOTS.flatMap((r) => targets(r, null).map((c) => [r, c, null]));
        while (queue.length) {
            const [name, cls, from] = queue.pop();
            const key = `${name}|${cls}`;
            if (seen.has(key) || NOT_AUDIO.test(name)) continue;
            seen.add(key);
            why.set(key, from);
            for (const { f, i } of bodies.get(name).get(cls) || []) {
                if (!inArea(f)) continue;
                for (const [c, cc] of calls(f, parsed[f].lines[i])) {
                    for (const t of targets(c, cc)) queue.push([c, t, { key, at: `${f}:${i + 1}` }]);
                }
            }
        }
        return seen;
    };
    const plugins = [...new Set(Object.keys(files).map(areaOf))].filter((a) => a !== 'dsp' && a !== 'shared');
    const shared = (f) => f.startsWith('dsp/') || f.startsWith('plugins/shared/');
    const audio = new Map();  // file -> Set of audio-path "name|class" (union over the plugins that reach them)
    const reach = {};
    const whys = {};
    for (const p of plugins.length ? plugins : ['(none)']) {
        const inArea = (f) => shared(f) || f.startsWith(`plugins/${p}/`);
        whys[p] = new Map();
        const set = reachable(inArea, whys[p]);
        reach[p] = set.size;
        for (const f of Object.keys(files)) {
            if (!inArea(f)) continue;
            if (!audio.has(f)) audio.set(f, new Set());
            for (const n of set) audio.get(f).add(n);
        }
    }
    // A definition that allocates, directly or through the calls it makes that resolve to a class (for the setup
    // calls). An unresolved call is not followed here: every `reset(` of the code base would answer. In progress = no.
    // Returns the evidence (the allocating line, "file:line code"), or null.
    const allocMemo = new Map();
    const allocates = (name, cls) => {
        const key = `${name}|${cls}`;
        if (allocMemo.has(key)) return allocMemo.get(key);
        allocMemo.set(key, null);
        let v = null;
        const defs = bodies.get(name)?.get(cls) || [];
        for (const { f, i } of defs) {
            const l = parsed[f].lines[i];
            if (FLAGS.some(([, re]) => re.test(l.code))) { v = `${f}:${i + 1} ${l.code.slice(0, 60)}`; break; }
        }
        for (const { f, i } of v ? [] : defs) {
            for (const [c, cc] of calls(f, parsed[f].lines[i])) {
                if (!cc || (c === name && cc === cls) || !bodies.get(c)?.has(cc)) continue;
                const deeper = allocates(c, cc);
                if (deeper) { v = `${c}|${cc} -> ${deeper}`; break; }
            }
            if (v) break;
        }
        allocMemo.set(key, v);
        return v;
    };
    const hits = [];
    const outside = new Map();  // function name -> flagged lines outside the audio path (--report)
    for (const [f, p] of Object.entries(parsed)) {
        if (!p.ok) continue;  // braces that do not balance: nothing attributed (counted by --report)
        const fns = audio.get(f) || new Set();
        p.lines.forEach((l, i) => {
            if (!l.code) return;
            if (!l.fn || !fns.has(`${l.fn}|${l.cls || ''}`)) {
                if (FLAGS.some(([, re]) => re.test(l.code))) {
                    const k = l.fn || '(no function)';
                    outside.set(k, (outside.get(k) || 0) + 1);
                }
                return;
            }
            if (MARKER.test(p.raw[i]) || (i > 0 && MARKER.test(p.raw[i - 1]))) return;
            const add = (kind, evidence) => hits.push({ file: f, line: i + 1, fn: l.fn, kind, code: l.code.replace(/\s+/g, ' '), area: areaOf(f), evidence });
            for (const [kind, re] of FLAGS) {
                if (!re.test(l.code)) continue;
                if (kind === 'container growth') {
                    const recv = l.code.match(/([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:\.|->)\s*(?:push_back|emplace_back|push_front|emplace_front|insert|emplace|resize|reserve|append|assign)\s*\(/);
                    const type = recv && declaredType(f, recv[1]);
                    if (type && ALLOW.some(([k, t]) => k === kind && t.test(type))) continue;
                }
                add(kind);
            }
            // A setup call from audio-path code: prepare's body is not audio path, but calling it here is.
            for (const [c, cc] of calls(f, l)) {
                if (!SETUP_CALL.test(c)) continue;
                const t = targets(c, cc).find((x) => allocates(c, x));
                if (t !== undefined) { add('setup call', `${c}|${t}: ${allocates(c, t)}`); break; }
            }
        });
    }
    const unparsed = Object.entries(parsed).filter(([, p]) => !p.ok).map(([f]) => f);
    return { hits, unparsed, reach, functions: bodies.size, outside, whys };
}

// ---- ratchet ------------------------------------------------------------------------------------------------------

const keyOf = (h) => `${h.file} | ${h.fn} | ${h.kind} | ${h.code}`;

/// Hits not in the baseline, and baseline entries no longer hit (each entry is matched once).
function compare(hits, baseline) {
    const left = new Map();
    for (const e of baseline) left.set(e, (left.get(e) || 0) + 1);
    const unlisted = [];
    for (const h of hits) {
        const k = keyOf(h);
        if (left.get(k) > 0) left.set(k, left.get(k) - 1); else unlisted.push(h);
    }
    const stale = [];
    for (const [k, n] of left) for (let j = 0; j < n; ++j) stale.push(k);
    return { unlisted, stale };
}

// ---- self-test ----------------------------------------------------------------------------------------------------

function selfTest() {
    const proc = (body) => ({
        'plugins/zp/src/processor/processor.cpp': [
            '#include "voice.h"',
            'void Processor::setupProcessing() { buffer_.resize(512); }',
            'void Processor::process(Data& d) {',
            '    voice_.render(d);',
            ...body,
            '}',
            'void Processor::offline() { auto* p = new int[4]; }',
        ].join('\n'),
        'plugins/zp/src/processor/voice.h': [
            'struct Voice {',
            '    void render(Data& d) { helper(d); }',
            '    void helper(Data& d) { scratch_.push_back(1); }',
            '    std::array<float, 4> fixed_{};',
            '};',
        ].join('\n'),
        'plugins/zp/src/controller/controller.cpp': 'void Controller::process() { names_.push_back("x"); }',
        'dsp/include/krate/dsp/core/thing.h': 'inline void helperFree() { auto v = std::make_unique<int>(1); }',
    });
    const kinds = (r) => r.hits.map((h) => `${h.fn}:${h.kind}`).sort();
    const cases = [
        ['a growth call two calls deep is found (name-based reach)', [], ['helper:container growth']],
        ['new in process', ['    float* x = new float[8];'], ['helper:container growth', 'process:new']],
        ['placement new is fine', ['    new (slot_) Voice();'], ['helper:container growth']],
        ['the marker on the line', ['    log_.push_back(1);  // rt-alloc-ok: fixed capacity, reserved in setupProcessing'], ['helper:container growth']],
        ['the marker on the line above', ['    // rt-alloc-ok: bounded', '    log_.push_back(1);'], ['helper:container growth']],
        ['setupProcessing and unreached code are not audio path', [], ['helper:container growth']],
        ['a dsp function reached by name', ['    helperFree();'], ['helper:container growth', 'helperFree:make_unique/make_shared']],
        ['a lock', ['    std::lock_guard<std::mutex> g(m_);'], ['helper:container growth', 'process:lock']],
        ['throw, I/O, string concatenation', ['    if (bad) throw Error();', '    printf("x");', '    name_ = "a" + id;'],
            ['helper:container growth', 'process:I/O', 'process:string concatenation', 'process:throw']],
        ['a local std::vector and std::function', ['    std::vector<float> tmp(8);', '    std::function<void()> f = [] {};'],
            ['helper:container growth', 'process:std container constructed', 'process:std container constructed']],
        ['std::array growth-looking call is allowed by type', ['    fixed_.assign(0);'], ['helper:container growth']],
        ['the malloc family (and not a member free())', ['    float* b = static_cast<float*>(malloc(64));', '    pool_.free(slot);', '    free(b);'],
            ['helper:container growth', 'process:malloc family', 'process:malloc family']],
        ['an IMessage built and sent from process', ['    auto* msg = allocateMessage();', '    sendMessage(msg);'],
            ['helper:container growth', 'process:IMessage', 'process:IMessage']],
    ];
    let failed = 0;
    for (const [name, body, want] of cases) {
        const got = kinds(scan(proc(body)));
        if (JSON.stringify(got) !== JSON.stringify([...want].sort())) {
            ++failed;
            console.error(`self-test FAILED: ${name}: got ${JSON.stringify(got)}, want ${JSON.stringify([...want].sort())}`);
        }
    }
    // Qualified calls resolve to that class's method; an unresolvable receiver keeps the wide reach. A setup call
    // (prepare, setupProcessing, ...) made from audio-path code is flagged, though prepare's own body is not audio path.
    const tree = (processBody) => ({
        'plugins/zq/src/processor/processor.h': [
            'class Processor {',
            '    Yin yin_;',
            '    Yin& activeYin() noexcept { return yin_; }',
            '    Pipeline pipeline_;',
            '    unsigned bits_ = 0;',
            '};',
        ].join('\n'),
        'plugins/zq/src/processor/processor.cpp': ['void Processor::process(Data& d) {', ...processBody, '}'].join('\n'),
        'plugins/zq/src/dsp/pipeline.h': [
            'struct Pipeline {',
            '    void prepare(int n) { buf_.resize(n); }',
            '    void setLatencyMode(int m) {',
            '        stft_.prepare(4096);',
            '    }',
            '    void setCutoff(float hz) {',
            '        filt_.prepare(48000.0);',
            '    }',
            '    Filter filt_;',
            '};',
        ].join('\n'),
        'dsp/include/krate/dsp/core/filter.h': 'struct Filter {\n    void prepare(double sr) {\n        a_ = 1.0 / sr;\n    }\n};',
        'dsp/include/krate/dsp/core/window.h':
            'struct Window {\n    static std::vector<float> generate(int n) {\n        return std::vector<float>(n);\n    }\n};',
        'dsp/include/krate/dsp/core/euclid.h': 'struct EuclideanPattern {\n    static unsigned generate(int h) { return 1u; }\n};',
        'dsp/include/krate/dsp/core/envelope.h':
            'struct EnvelopeDetector {\n    float detect(const float* x) {\n        std::vector<float> c(4);\n        return c[0];\n    }\n};',
        'dsp/include/krate/dsp/core/yin.h': 'struct Yin {\n    float detect(const float* x) { return 0.f; }\n};',
        'dsp/include/krate/dsp/core/grain_env.h': 'namespace GrainEnvelope {\ninline void generate(float* t, int n) {\n    t[0] = 1.f;\n}\n}',
    });
    const resolved = [
        ['Type::name( reaches only that class (EuclideanPattern::generate, not Window::generate)',
            ['    bits_ = EuclideanPattern::generate(3);'], []],
        ['Namespace::name( reaches only that namespace\'s free function (GrainEnvelope::generate, not Window::generate)',
            ['    GrainEnvelope::generate(table_, 4);'], []],
        ['obj.name( with obj\'s declared type (yin_.detect, not EnvelopeDetector::detect)',
            ['    float f0 = yin_.detect(d.in);'], []],
        ['getter().name( with the getter\'s return type (activeYin().detect, not EnvelopeDetector::detect)',
            ['    float f0 = activeYin().detect(d.in);'], []],
        ['an unresolvable receiver keeps the wide reach (unsure = audio path)',
            ['    float f0 = mystery_.detect(d.in);'], ['detect:std container constructed']],
        ['a prepare() called from audio-path code (the Innexus setLatencyMode pattern)',
            ['    pipeline_.setLatencyMode(1);'], ['setLatencyMode:setup call']],
        ['a prepare() that only sets coefficients is not a setup call', ['    pipeline_.setCutoff(100.f);'], []],
    ];
    for (const [name, body, want] of resolved) {
        const got = kinds(scan(tree(body)));
        if (JSON.stringify(got) !== JSON.stringify([...want].sort())) {
            ++failed;
            console.error(`self-test FAILED: ${name}: got ${JSON.stringify(got)}, want ${JSON.stringify([...want].sort())}`);
        }
    }
    const h = (code) => ({ file: 'f', fn: 'process', kind: 'new', code });
    const ratchet = [
        ['a listed hit passes', [h('a')], ['f | process | new | a'], 0, 0],
        ['an unlisted hit fails', [h('a')], [], 1, 0],
        ['a stale entry fails', [], ['f | process | new | a'], 0, 1],
        ['two equal hits need two entries', [h('a'), h('a')], ['f | process | new | a'], 1, 0],
    ];
    for (const [name, hits, baseline, unlisted, stale] of ratchet) {
        const r = compare(hits, baseline);
        if (r.unlisted.length !== unlisted || r.stale.length !== stale) {
            ++failed;
            console.error(`self-test FAILED: ${name}: ${r.unlisted.length} unlisted / ${r.stale.length} stale`);
        }
    }
    const total = cases.length + resolved.length + ratchet.length;
    if (failed) { console.error(`lint-audio-thread-allocations --self-test: ${failed} of ${total} case(s) failed`); return 1; }
    console.log(`lint-audio-thread-allocations --self-test: OK - ${total} cases`);
    return 0;
}

// ---- main ---------------------------------------------------------------------------------------------------------

function main() {
    const argv = process.argv.slice(2);
    if (argv.includes('--self-test')) return selfTest();
    const { hits, unparsed, reach, functions, outside, whys } = scan(repoFiles());
    const w = argv.indexOf('--why');
    if (w >= 0) {
        // The call chain from an audio entry point to each definition of the named function, per plugin.
        for (const [p, why] of Object.entries(whys)) {
            for (const key of why.keys()) {
                if (!key.startsWith(`${argv[w + 1]}|`)) continue;
                const chain = [];
                for (let k = key, guard = 0; k && guard < 40; ++guard) {
                    const from = why.get(k);
                    chain.push(from ? `${k} <- ${from.at}` : `${k} (entry point)`);
                    k = from && from.key;
                }
                console.log(`[${p}] ${chain.join('\n    ')}`);
            }
        }
        return 0;
    }
    if (argv.includes('--report')) {
        console.log(`audio-path function names reached, per plugin (of ${functions} named functions): ` +
            Object.entries(reach).map(([p, n]) => `${p} ${n}`).join(', '));
        const out = [...outside].sort((a, b) => b[1] - a[1]);
        console.log(`flagged lines OUTSIDE the audio path: ${out.reduce((s, [, n]) => s + n, 0)}, by function: ` +
            out.slice(0, 40).map(([fn, n]) => `${fn} ${n}`).join(', '));
        const by = new Map();
        for (const x of hits) { const k = `${x.area} | ${x.kind}`; by.set(k, (by.get(k) || 0) + 1); }
        for (const [k, n] of [...by].sort()) console.log(`${String(n).padStart(5)}  ${k}`);
        console.log(`${hits.length} hit(s); ${unparsed.length} file(s) not parsed (braces do not balance): ${unparsed.join(', ')}`);
        for (const x of hits) {
            console.log(`${x.file}:${x.line} [${x.kind}] ${x.fn}: ${x.code.slice(0, 120)}${x.evidence ? `\n      allocates: ${x.evidence}` : ''}`);
        }
        return 0;
    }
    if (argv.includes('--print-baseline')) {
        console.log(JSON.stringify(hits.map(keyOf).sort(), null, 2));
        return 0;
    }
    let baseline = [];
    try { baseline = JSON.parse(fs.readFileSync(BASELINE, 'utf8')); } catch { baseline = []; }
    const { unlisted, stale } = compare(hits, baseline);
    for (const x of unlisted) {
        console.error(`${x.file}:${x.line}: [${x.kind}] in audio-path function ${x.fn}: ${x.code.slice(0, 120)}`);
    }
    for (const k of stale) console.error(`stale baseline entry (no longer hit; delete it): ${k}`);
    if (unlisted.length || stale.length) {
        console.error(`lint-audio-thread-allocations: ${unlisted.length} unlisted hit(s), ${stale.length} stale baseline entr(y/ies). ` +
            'Fix the code, or mark a line that is fine with "rt-alloc-ok: <reason>".');
        return 1;
    }
    console.log(`lint-audio-thread-allocations: OK - ${hits.length} hit(s), all in the baseline`);
    return 0;
}

module.exports = { scan, compare, repoFiles, NOT_AUDIO_DIR };

if (require.main === module) {
    try { process.exit(main()); } catch (e) { console.error(`lint-audio-thread-allocations: internal error: ${e.stack}`); process.exit(2); }
}
